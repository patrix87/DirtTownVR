// openxr_swapchain.cpp - OpenXR swapchains, the D3D12 copy command list, image uploads and quad layer setup.
// Part of the vrxr module (see vrxr.h); state shared between its files is declared in xr_internal.h.
#include "../xr_internal.h"

namespace vrxr {

static void destroySwap(Swap &s) {
    if (s.sc != XR_NULL_HANDLE) {
        xrDestroySwapchain(s.sc);
    }
    s = Swap();
}

bool ensureSwapchain(Swap &s, const char *name, uint32_t w, uint32_t h, int dxgiFormat, bool relaxed) {
    if (s.sc != XR_NULL_HANDLE && s.w == w && s.h == h && s.srcFmt == dxgiFormat) {
        return true;
    }
    destroySwap(s);

    uint32_t n = 0;
    CHECK(xrEnumerateSwapchainFormats(g_sess, 0, &n, nullptr));
    std::vector<int64_t> fmts(n);
    CHECK(xrEnumerateSwapchainFormats(g_sess, n, &n, fmts.data()));
    // DXGI: 87 B8G8R8A8_UNORM, 91 B8G8R8A8_UNORM_SRGB, 28 R8G8B8A8_UNORM, 29 R8G8B8A8_UNORM_SRGB.
    // Copies need the same channel order; the game's output is display-encoded, so prefer the sRGB view.
    int64_t prefer[4] = {0, 0, 0, 0};
    if (dxgiFormat == 87 || dxgiFormat == 91) {
        prefer[0] = 91;
        prefer[1] = 87;
    } else if (dxgiFormat == 28 || dxgiFormat == 29) {
        prefer[0] = 29;
        prefer[1] = 28;
    }
    if (relaxed) {
        prefer[2] = 91;
        prefer[3] = 87;
    }  // black/white cursor: channel order does not matter
    int64_t chosen = 0;
    for (int k = 0; k < 4 && (chosen == 0); k++) {
        if (prefer[k] != 0) {
            for (int64_t const f : fmts) {
                if (f == prefer[k]) {
                    chosen = f;
                    break;
                }
            }
        }
    }
    if (chosen == 0) {
        logf("OpenXR: no swapchain format compatible with source DXGI format %d (%s)", dxgiFormat, name);
        return false;
    }

    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    sci.format = chosen;
    sci.sampleCount = 1;
    sci.width = w;
    sci.height = h;
    sci.faceCount = 1;
    sci.arraySize = 1;
    sci.mipCount = 1;
    CHECK(xrCreateSwapchain(g_sess, &sci, &s.sc));
    uint32_t cnt = 0;
    CHECK(xrEnumerateSwapchainImages(s.sc, 0, &cnt, nullptr));
    std::vector<XrSwapchainImageD3D12KHR> imgs(cnt, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    CHECK(xrEnumerateSwapchainImages(s.sc, cnt, &cnt, (XrSwapchainImageBaseHeader *)imgs.data()));
    for (auto const &im : imgs) {
        s.images.push_back(im.texture);
    }
    s.w = w;
    s.h = h;
    s.srcFmt = dxgiFormat;
    s.bgra = (chosen == 87 || chosen == 91);
    logf("OpenXR %s swapchain %ux%u format %lld, %u images", name, w, h, static_cast<long long>(chosen), cnt);
    return true;
}

D3D12_RESOURCE_BARRIER transition(ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x;
    memset(&x, 0, sizeof x);
    x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition.pResource = r;
    x.Transition.StateBefore = a;
    x.Transition.StateAfter = b;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return x;
}

int beginList() {  // returns the allocator index in use
    const int a = g_allocIdx;
    g_allocIdx = (g_allocIdx + 1) % 3;
    if (g_fence->GetCompletedValue() < g_allocFence[a]) {
        const double t0 = qms();
        g_fence->SetEventOnCompletion(g_allocFence[a], g_fenceEvent);
        WaitForSingleObject(g_fenceEvent, 2000);
        g_efT[1] += qms() - t0;
    }
    g_alloc[a]->Reset();
    g_list->Reset(g_alloc[a], nullptr);
    return a;
}

void endList(int a) {
    g_list->Close();
    ID3D12CommandList *const lists[1] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence, ++g_fenceValue);
    g_allocFence[a] = g_fenceValue;
}

bool acquire(Swap &s, ID3D12Resource **dst) {
    XrSwapchainImageAcquireInfo const ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    uint32_t idx = 0;
    const double t0 = qms();
    CHECK(xrAcquireSwapchainImage(s.sc, &ai, &idx));
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    const XrResult wr = xrWaitSwapchainImage(s.sc, &wi);
    g_efT[0] += qms() - t0;
    if (XR_FAILED(wr)) {
        logf("OpenXR: xrWaitSwapchainImage failed (result %d)", static_cast<int>(wr));
        return false;
    }
    if (idx >= s.images.size()) {
        return false;
    }
    *dst = s.images[idx];
    return true;
}

bool release(Swap const &s) {
    XrSwapchainImageReleaseInfo const ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    const double t0 = qms();
    const XrResult rr = xrReleaseSwapchainImage(s.sc, &ri);
    g_efT[2] += qms() - t0;
    if (XR_FAILED(rr)) {
        logf("OpenXR: xrReleaseSwapchainImage failed (result %d)", static_cast<int>(rr));
        return false;
    }
    return true;
}

bool copyToSwap(Swap &s, ID3D12Resource *src) {
    ID3D12Resource *dst = nullptr;
    if (!acquire(s, &dst)) {
        return false;
    }
    const int a = beginList();
    const D3D12_RESOURCE_STATES SRV =
        static_cast<D3D12_RESOURCE_STATES>(0xC0);  // ALL_SHADER_RESOURCE: SDL_GPU's default for sampled textures
    D3D12_RESOURCE_BARRIER pre[2] = {
        transition(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST),
        transition(src, SRV, D3D12_RESOURCE_STATE_COPY_SOURCE)};
    g_list->ResourceBarrier(2, pre);
    g_list->CopyResource(dst, src);
    D3D12_RESOURCE_BARRIER post[2] = {
        transition(dst, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET),
        transition(src, D3D12_RESOURCE_STATE_COPY_SOURCE, SRV)};
    g_list->ResourceBarrier(2, post);
    endList(a);
    return release(s);
}

bool uploadImage(Swap &s, ID3D12Resource *&up, UINT64 &upSize, UINT64 &upFence, const uint8_t *pix, uint32_t pw,
                 uint32_t ph) {
    ID3D12Resource *dst = nullptr;
    if (!acquire(s, &dst)) {
        return false;
    }

    const D3D12_RESOURCE_DESC desc = dst->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
    UINT rows = 0;
    UINT64 rowSize = 0;
    UINT64 total = 0;
    g_dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, &rows, &rowSize, &total);

    if (g_fence->GetCompletedValue() < upFence) {  // previous copy still reading the upload buffer
        g_fence->SetEventOnCompletion(upFence, g_fenceEvent);
        WaitForSingleObject(g_fenceEvent, 2000);
    }
    if (!up || upSize < total) {
        if (up) {
            up->Release();
            up = nullptr;
        }
        D3D12_HEAP_PROPERTIES hp;
        memset(&hp, 0, sizeof hp);
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC bd;
        memset(&bd, 0, sizeof bd);
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = total;
        bd.Height = 1;
        bd.DepthOrArraySize = 1;
        bd.MipLevels = 1;
        bd.Format = DXGI_FORMAT_UNKNOWN;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                  nullptr, IID_PPV_ARGS(&up)))) {
            logf("OpenXR: cursor upload buffer failed");
            release(s);
            return false;
        }
        upSize = total;
    }
    uint8_t *mapped = nullptr;
    D3D12_RANGE const none{0, 0};
    if (FAILED(up->Map(0, &none, (void **)&mapped))) {
        release(s);
        return false;
    }
    for (UINT y = 0; y < rows && y < ph; y++) {
        uint8_t *dstRow = mapped + fp.Offset + static_cast<size_t>(y) * fp.Footprint.RowPitch;
        const uint8_t *srcRow = pix + static_cast<size_t>(y) * pw * 4;
        if (!s.bgra) {
            memcpy(dstRow, srcRow, static_cast<size_t>(pw) * 4);
        } else {
            for (uint32_t x = 0; x < pw; x++) {
                dstRow[4 * x + 0] = srcRow[4 * x + 2];
                dstRow[4 * x + 1] = srcRow[4 * x + 1];
                dstRow[4 * x + 2] = srcRow[4 * x + 0];
                dstRow[4 * x + 3] = srcRow[4 * x + 3];
            }
        }
    }
    up->Unmap(0, nullptr);

    const int a = beginList();
    D3D12_RESOURCE_BARRIER const pre =
        transition(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    g_list->ResourceBarrier(1, &pre);
    D3D12_TEXTURE_COPY_LOCATION dl;
    D3D12_TEXTURE_COPY_LOCATION sl;
    memset(&dl, 0, sizeof dl);
    memset(&sl, 0, sizeof sl);
    dl.pResource = dst;
    dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dl.SubresourceIndex = 0;
    sl.pResource = up;
    sl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    sl.PlacedFootprint = fp;
    g_list->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
    D3D12_RESOURCE_BARRIER const post =
        transition(dst, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
    g_list->ResourceBarrier(1, &post);
    endList(a);
    upFence = g_fenceValue;
    return release(s);
}

void fillQuad(XrCompositionLayerQuad &l, const Swap &s, const Quad &q, XrCompositionLayerFlags flags, XrSpace sp) {
    l.layerFlags = flags;
    l.space = sp != XR_NULL_HANDLE ? sp : g_space;
    l.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    l.subImage.swapchain = s.sc;
    l.subImage.imageRect.offset = {0, 0};
    l.subImage.imageRect.extent = {static_cast<int32_t>(s.w), static_cast<int32_t>(s.h)};
    l.subImage.imageArrayIndex = 0;
    l.pose.orientation = {q.q[0], q.q[1], q.q[2], q.q[3]};
    l.pose.position = {q.p[0], q.p[1], q.p[2]};
    l.size = {q.w, q.h};
}

}  // namespace vrxr
