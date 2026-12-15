// openxr_downscale.cpp - shrinks eye images rendered above 100 % render scale to the 100 % size for the headset.
// Two D3D12 compute passes apply a separable Mitchell-Netravali filter (B = C = 1/3) in linear light, instead of
// leaving the large image to the runtime's simple sampling, so supersampling gives a cleaner, steadier picture. The
// headset also receives the smaller image. Any failure leaves the plain copy in place. Ported from Laffer's DirtTownVR
// v1.0.2-v1.0.5. Part of the vrxr module (see vrxr.h); state shared between its files is declared in xr_internal.h.
#include "../xr_internal.h"
#include <d3dcompiler.h>

namespace vrxr {
namespace {

// DownH: source width -> target width, into linear light. DownV: source height -> target height, back to display
// (sRGB) values. An sRGB source is read through an sRGB view, so the hardware decodes it; a UNORM source holds the
// game's display-encoded values and is decoded here (decodeIn = 1).
const char *const kShaderSource = R"HLSL(
cbuffer C : register(b0) { uint sw, sh, dw, dh, decodeIn; };
Texture2D<float4> T0 : register(t0);
RWTexture2D<float4> U0 : register(u0);
float3 dec(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
float3 enc(float3 c) { c = saturate(c); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float mitchell(float x) {
    x = abs(x);
    const float B = 1.0 / 3.0, Cc = 1.0 / 3.0;
    if (x < 1) return ((12 - 9 * B - 6 * Cc) * x * x * x + (-18 + 12 * B + 6 * Cc) * x * x + (6 - 2 * B)) / 6;
    if (x < 2) return ((-B - 6 * Cc) * x * x * x + (6 * B + 30 * Cc) * x * x + (-12 * B - 48 * Cc) * x + (8 * B + 24 * Cc)) / 6;
    return 0;
}
[numthreads(8, 8, 1)] void DownH(uint3 id : SV_DispatchThreadID) {
    if (id.x >= dw || id.y >= sh) return;
    float r = (float)sw / (float)dw, cx = (id.x + 0.5) * r;
    int x0 = (int)floor(cx - 2 * r), x1 = (int)ceil(cx + 2 * r);
    float3 a = 0; float ws = 0;
    [loop] for (int x = x0; x <= x1; x++) {
        float w = mitchell((x + 0.5 - cx) / r);
        float3 c = T0.Load(int3(clamp(x, 0, (int)sw - 1), id.y, 0)).rgb;
        a += w * (decodeIn != 0 ? dec(c) : c); ws += w;
    }
    U0[id.xy] = float4(max(a / ws, 0), 1);
}
[numthreads(8, 8, 1)] void DownV(uint3 id : SV_DispatchThreadID) {
    if (id.x >= dw || id.y >= dh) return;
    float r = (float)sh / (float)dh, cy = (id.y + 0.5) * r;
    int y0 = (int)floor(cy - 2 * r), y1 = (int)ceil(cy + 2 * r);
    float3 a = 0; float ws = 0;
    [loop] for (int y = y0; y <= y1; y++) {
        float w = mitchell((y + 0.5 - cy) / r);
        a += w * T0.Load(int3(id.x, clamp(y, 0, (int)sh - 1), 0)).rgb; ws += w;
    }
    U0[id.xy] = float4(enc(a / ws), 1);
}
)HLSL";

constexpr UINT kGroupSize = 8;      // [numthreads(8, 8, 1)]
constexpr UINT kConstantCount = 5;  // the cbuffer: sw, sh, dw, dh, decodeIn
constexpr int kEyes = 2;
constexpr int kPasses = 2;           // 0 = DownH, 1 = DownV
constexpr UINT kViewsPerPass = 2;    // the input (SRV) and the output (UAV), in this order
constexpr UINT kAllocatorCount = 3;  // beginList() cycles three command allocators
// One descriptor pair per allocator, eye and pass: an allocator is reused only once the GPU has finished its list.
constexpr UINT kDescriptorCount = kAllocatorCount * kEyes * kPasses * kViewsPerPass;

struct Extent {
    uint32_t width = 0;
    uint32_t height = 0;
};

struct EyeBuffers {
    ID3D12Resource *rows = nullptr;  // after DownH: target width x source height, linear light, 16-bit float
    ID3D12Resource *out = nullptr;   // after DownV: the target size, display-encoded RGBA8
    Extent src;
    Extent dst;
};

enum class Readiness : std::uint8_t {
    NotTried,
    Ready,
    Failed
};

struct DownscaleState {
    Readiness readiness = Readiness::NotTried;
    ID3D12RootSignature *rootSignature = nullptr;
    ID3D12PipelineState *pipelines[kPasses] = {};
    ID3D12DescriptorHeap *heap = nullptr;
    UINT descriptorSize = 0;
    EyeBuffers eyes[kEyes];
};

DownscaleState &downscaleState() {
    static DownscaleState instance;
    return instance;
}

bool sameExtent(Extent lhs, Extent rhs) {
    return lhs.width == rhs.width && lhs.height == rhs.height;
}

void releaseBlob(ID3DBlob *blob) {
    if (blob) {
        blob->Release();
    }
}

const char *blobText(ID3DBlob *blob) {
    return blob ? static_cast<const char *>(blob->GetBufferPointer()) : "";
}

bool createRootSignature(DownscaleState &ctx) {
    HMODULE const d3d12 = GetModuleHandleA("d3d12.dll");
    auto const serialize =
        d3d12
            ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d3d12, "D3D12SerializeRootSignature"))
            : nullptr;
    if (!serialize) {
        logf("downscale: D3D12SerializeRootSignature not found, plain copy");
        return false;
    }
    D3D12_DESCRIPTOR_RANGE ranges[kViewsPerPass] = {};
    ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    ranges[0].NumDescriptors = 1;
    ranges[0].OffsetInDescriptorsFromTableStart = 0;
    ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    ranges[1].NumDescriptors = 1;
    ranges[1].OffsetInDescriptorsFromTableStart = 1;
    D3D12_ROOT_PARAMETER params[2] = {};  // the constants, then the descriptor table
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants.Num32BitValues = kConstantCount;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable.NumDescriptorRanges = kViewsPerPass;
    params[1].DescriptorTable.pDescriptorRanges = ranges;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC desc = {};
    desc.NumParameters = 2;
    desc.pParameters = params;
    ID3DBlob *blob = nullptr;
    ID3DBlob *error = nullptr;
    HRESULT result = serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error);
    if (SUCCEEDED(result)) {
        result = g_dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                            IID_PPV_ARGS(&ctx.rootSignature));
    }
    if (FAILED(result)) {
        logf("downscale: root signature failed (0x%08lx) %s", static_cast<unsigned long>(result), blobText(error));
    }
    releaseBlob(blob);
    releaseBlob(error);
    return SUCCEEDED(result);
}

bool createPipelines(DownscaleState &ctx) {
    HMODULE const compilerDll = LoadLibraryA("d3dcompiler_47.dll");
    auto const compile =
        compilerDll ? reinterpret_cast<pD3DCompile>(GetProcAddress(compilerDll, "D3DCompile")) : nullptr;
    if (!compile) {
        logf("downscale: d3dcompiler_47.dll not found, plain copy");
        return false;
    }
    const char *const entries[kPasses] = {"DownH", "DownV"};
    for (int pass = 0; pass < kPasses; pass++) {
        ID3DBlob *code = nullptr;
        ID3DBlob *error = nullptr;
        if (FAILED(compile(kShaderSource, strlen(kShaderSource), "downscale", nullptr, nullptr, entries[pass], "cs_5_0",
                           D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &error))) {
            logf("downscale: shader %s failed: %s", entries[pass], blobText(error));
            releaseBlob(code);
            releaseBlob(error);
            return false;
        }
        releaseBlob(error);
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = ctx.rootSignature;
        desc.CS.pShaderBytecode = code->GetBufferPointer();
        desc.CS.BytecodeLength = code->GetBufferSize();
        const HRESULT result = g_dev->CreateComputePipelineState(&desc, IID_PPV_ARGS(&ctx.pipelines[pass]));
        code->Release();
        if (FAILED(result)) {
            logf("downscale: pipeline %s failed (0x%08lx)", entries[pass], static_cast<unsigned long>(result));
            return false;
        }
    }
    return true;
}

bool createHeap(DownscaleState &ctx) {
    D3D12_DESCRIPTOR_HEAP_DESC desc = {};
    desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    desc.NumDescriptors = kDescriptorCount;
    desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_dev->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&ctx.heap)))) {
        logf("downscale: descriptor heap failed, plain copy");
        return false;
    }
    ctx.descriptorSize = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    return true;
}

bool ready() {
    DownscaleState &ctx = downscaleState();
    if (ctx.readiness != Readiness::NotTried) {
        return ctx.readiness == Readiness::Ready;
    }
    ctx.readiness = Readiness::Failed;  // tried once per session
    if (!createRootSignature(ctx) || !createPipelines(ctx) || !createHeap(ctx)) {
        return false;
    }
    ctx.readiness = Readiness::Ready;
    logf("downscale: compute passes ready (Mitchell filter in linear light)");
    return true;
}

ID3D12Resource *createTexture(Extent size, DXGI_FORMAT format) {
    const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                     D3D12_MEMORY_POOL_UNKNOWN, 0, 0};
    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = size.width;
    desc.Height = size.height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ID3D12Resource *texture = nullptr;
    if (FAILED(g_dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                              nullptr, IID_PPV_ARGS(&texture)))) {
        return nullptr;
    }
    return texture;
}

void releaseBuffers(EyeBuffers &buffers) {
    if (buffers.rows) {
        buffers.rows->Release();
    }
    if (buffers.out) {
        buffers.out->Release();
    }
    buffers = EyeBuffers();
}

bool ensureBuffers(EyeBuffers &buffers, Extent src, Extent dst) {
    if (buffers.out && sameExtent(buffers.src, src) && sameExtent(buffers.dst, dst)) {
        return true;
    }
    gpuIdle();  // the old buffers may still be in use by the GPU
    releaseBuffers(buffers);
    buffers.rows = createTexture(Extent{dst.width, src.height}, DXGI_FORMAT_R16G16B16A16_FLOAT);
    buffers.out = createTexture(dst, DXGI_FORMAT_R8G8B8A8_UNORM);
    if (!buffers.rows || !buffers.out) {
        logf("downscale: out of video memory for %ux%u -> %ux%u, plain copy from now on", src.width, src.height,
             dst.width, dst.height);
        releaseBuffers(buffers);
        downscaleState().readiness = Readiness::Failed;
        return false;
    }
    buffers.src = src;
    buffers.dst = dst;
    logf("downscale: eye buffers %ux%u -> %ux%u", src.width, src.height, dst.width, dst.height);
    return true;
}

// The view the first pass reads the eye image through: its own format, so an sRGB image is decoded by the hardware.
// UNKNOWN for formats the passes do not handle.
DXGI_FORMAT inputView(int dxgiFormat) {
    switch (dxgiFormat) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            return static_cast<DXGI_FORMAT>(dxgiFormat);
        default:
            return DXGI_FORMAT_UNKNOWN;
    }
}

bool decodedByView(DXGI_FORMAT view) {
    return view == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || view == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

uint32_t scaledDown(uint32_t size, int scalePct) {
    return static_cast<uint32_t>(std::lround(static_cast<double>(size) * kFullRenderScalePct / scalePct));
}

struct PassIo {
    ID3D12Resource *input = nullptr;
    DXGI_FORMAT inputFormat = DXGI_FORMAT_UNKNOWN;
    ID3D12Resource *output = nullptr;
    DXGI_FORMAT outputFormat = DXGI_FORMAT_UNKNOWN;
    Extent threads;  // one thread per output pixel
};

void dispatchPass(const DownscaleState &ctx, int pass, UINT slot, const PassIo &views,
                  const UINT (&constants)[kConstantCount]) {
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = ctx.heap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE gpu = ctx.heap->GetGPUDescriptorHandleForHeapStart();
    cpu.ptr += static_cast<SIZE_T>(slot) * ctx.descriptorSize;
    gpu.ptr += static_cast<UINT64>(slot) * ctx.descriptorSize;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
    srv.Format = views.inputFormat;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    g_dev->CreateShaderResourceView(views.input, &srv, cpu);
    D3D12_UNORDERED_ACCESS_VIEW_DESC uav = {};
    uav.Format = views.outputFormat;
    uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    cpu.ptr += ctx.descriptorSize;
    g_dev->CreateUnorderedAccessView(views.output, nullptr, &uav, cpu);
    g_list->SetPipelineState(ctx.pipelines[pass]);
    g_list->SetComputeRoot32BitConstants(0, kConstantCount, constants, 0);
    g_list->SetComputeRootDescriptorTable(1, gpu);
    g_list->Dispatch((views.threads.width + kGroupSize - 1) / kGroupSize,
                     (views.threads.height + kGroupSize - 1) / kGroupSize, 1);
}

void barrier(ID3D12Resource *resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    const D3D12_RESOURCE_BARRIER transitionBarrier = transition(resource, before, after);
    g_list->ResourceBarrier(1, &transitionBarrier);
}

// Records both passes and the copy into the swapchain image. The eye image is in ALL_SHADER_RESOURCE (SDL_GPU's state
// for sampled textures), which compute shaders can read as it is.
void recordDownscale(const DownscaleState &ctx, int eye, int allocator, ID3D12Resource *src, DXGI_FORMAT view,
                     ID3D12Resource *dst) {
    const EyeBuffers &buffers = ctx.eyes[eye];
    const UINT constants[kConstantCount] = {buffers.src.width, buffers.src.height, buffers.dst.width,
                                            buffers.dst.height, decodedByView(view) ? 0U : 1U};
    const UINT firstSlot = (static_cast<UINT>(allocator) * kEyes + static_cast<UINT>(eye)) * kPasses;
    ID3D12DescriptorHeap *const heaps[1] = {ctx.heap};
    g_list->SetDescriptorHeaps(1, heaps);
    g_list->SetComputeRootSignature(ctx.rootSignature);
    const D3D12_RESOURCE_STATES readable = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    const D3D12_RESOURCE_STATES writable = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    dispatchPass(
        ctx, 0, firstSlot * kViewsPerPass,
        PassIo{src, view, buffers.rows, DXGI_FORMAT_R16G16B16A16_FLOAT, Extent{buffers.dst.width, buffers.src.height}},
        constants);
    barrier(buffers.rows, writable, readable);
    dispatchPass(
        ctx, 1, (firstSlot + 1) * kViewsPerPass,
        PassIo{buffers.rows, DXGI_FORMAT_R16G16B16A16_FLOAT, buffers.out, DXGI_FORMAT_R8G8B8A8_UNORM, buffers.dst},
        constants);
    barrier(buffers.rows, readable, writable);
    barrier(buffers.out, writable, D3D12_RESOURCE_STATE_COPY_SOURCE);
    barrier(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    g_list->CopyResource(dst, buffers.out);  // RGBA8 into the swapchain's R8G8B8A8 (sRGB) image: same bytes
    barrier(dst, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
    barrier(buffers.out, D3D12_RESOURCE_STATE_COPY_SOURCE, writable);
}

}  // namespace

bool downscaleEye(Swap &swap, int eye, ID3D12Resource *src, int dxgiFormat, uint32_t width, uint32_t height,
                  int scalePct) {
    const DXGI_FORMAT view = inputView(dxgiFormat);
    if (scalePct <= kFullRenderScalePct || eye < 0 || eye >= kEyes || view == DXGI_FORMAT_UNKNOWN || !ready()) {
        return false;
    }
    DownscaleState &ctx = downscaleState();
    const Extent target{scaledDown(width, scalePct), scaledDown(height, scalePct)};
    if (!ensureBuffers(ctx.eyes[eye], Extent{width, height}, target)) {
        return false;
    }
    if (!ensureSwapchain(swap, eye != 0 ? "eye 1 (downscaled)" : "eye 0 (downscaled)", target.width, target.height,
                         DXGI_FORMAT_R8G8B8A8_UNORM, false)) {
        // Stop for the session: retrying would rebuild the eye's swapchain every frame against the plain copy's.
        logf("downscale: no RGBA swapchain from the runtime, plain copy from now on");
        ctx.readiness = Readiness::Failed;
        return false;
    }
    ID3D12Resource *dst = nullptr;
    if (!acquire(swap, &dst)) {
        return false;
    }
    const int allocator = beginList();
    recordDownscale(ctx, eye, allocator, src, view, dst);
    endList(allocator);
    return release(swap);
}

}  // namespace vrxr
