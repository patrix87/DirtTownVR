// vrxr.h - minimal OpenXR (D3D12) bridge for the Dirt Town VR shim.
#pragma once
#include <cstdint>

namespace vrxr {

// Pose and field of view of one eye, in OpenXR LOCAL space (x right, y up, -z forward, metres).
struct Eye {
    float q[4];                    // orientation x,y,z,w (eye -> LOCAL)
    float p[3];                    // position
    float tanL, tanR, tanU, tanD;  // tangents of the half angles as reported by the runtime (L, D are negative)
};

void setLogger(void (*fn)(const char *));

// d3d12Device / d3d12Queue: the ID3D12Device* and the direct ID3D12CommandQueue* that SDL_GPU renders with.
bool init(void *d3d12Device, void *d3d12Queue);

// Backend: 0 = OpenXR (default), 1 = OpenVR (openvr_api.dll). Call before init(); init() falls back to OpenXR if OpenVR
// cannot start.
void setBackend(int b);
int backend();  // the backend actually in use after init()

bool running();     // session is running and frames can be submitted
bool beginFrame();  // poll events, xrWaitFrame (blocks to the headset cadence), xrBeginFrame, xrLocateViews
const Eye &eye(int i);

// Finish the frame started by beginFrame(). If renderedEye is 0 or 1, eyeResource (an ID3D12Resource* in the
// default "shader resource" state, same size/format family as given) is copied into that eye's OpenXR swapchain
// and the eye is marked as rendered with the pose/FOV located at beginFrame(). Both eyes' latest images are
// submitted every frame. renderedTanH/V describe the symmetric frustum that the image was rendered with.
// A flat panel in OpenXR LOCAL space: orientation q (x,y,z,w), centre p, size w x h metres (faces +z of the pose).
struct Quad {
    float q[4];
    float p[3];
    float w, h;
};

// UI panel + mouse cursor drawn as separate compositor layers on top of the stereo scene.
//  uiRes: ID3D12Resource* (shader-resource state) holding the UI with premultiplied alpha, or nullptr for no UI.
constexpr int kFullRenderScalePct = 100;  // render scale 100 %: the eye images at the true size

struct Overlay {
    void *uiRes = nullptr;
    uint32_t uiW = 0, uiH = 0;
    int uiFmt = 0;
    Quad ui{};
    bool cursor = false;
    Quad cur{};
    bool downscale = false;  // shrink eye images rendered above 100 % render scale with the mod's filter (OpenXR)
    int scalePct = kFullRenderScalePct;  // the render scale the eye images were made with
    bool exactFov = false;  // submit each eye with the FOV the runtime reported (asymmetric), not the symmetric frustum
    int eye2 = -1;          // optional second eye image submitted in the same call (both eyes rendered this frame)
    void *eye2Res = nullptr;
    float eye2TanH = 1.0f, eye2TanV = 1.0f;
    const uint8_t *panelPix = nullptr;  // optional options panel: RGBA8, straight, opaque; shown as its own layer
    uint32_t panelW = 0, panelH = 0;
    Quad panel{};
    const uint8_t *hudPix = nullptr;  // optional performance HUD: RGBA8, straight alpha; its own layer above the panel
    uint32_t hudW = 0, hudH = 0;
    Quad hud{};
    const uint8_t *musPix = nullptr;  // optional music player popup: RGBA8, straight alpha; its own layer above the HUD
    uint32_t musW = 0, musH = 0;
    Quad mus{};
    // Foveation debug: one RGBA8 (straight alpha) image per eye covering that eye's whole image; drawn as a quad layer
    // at 1 m that maps 1:1 onto the eye image, visible to that eye only.
    const uint8_t *dbgPix[2] = {nullptr, nullptr};
    uint32_t dbgW = 0, dbgH = 0;
    // Comfort vignette: one RGBA8 straight-alpha image shared by both eyes, covering each eye's whole field of view
    // (OpenVR: one head-locked overlay over both eyes) (dark edges, clear centre), drawn per eye above the scene and
    // below the UI / menu layers. nullptr = no vignette.
    const uint8_t *vigPix = nullptr;
    uint32_t vigW = 0, vigH = 0;
};

// Loading screen: when the game stops submitting frames (level load, hitch) a watchdog thread keeps the headset alive
// with its own frames (head-locked panel drawn by renderFn: RGBA8, straight alpha ignored, w x h = 640 x 320) until the
// game renders again. The thread never touches the headset while the game is inside beginFrame()/endFrame().
typedef void (*LoadingRenderFn)(double seconds, uint8_t *rgba, uint32_t w, uint32_t h);
void setLoadingScreen(LoadingRenderFn fn, bool enabled);
void setLoadingEnabled(bool enabled);

// Variable rate shading (fixed foveation). The shading-rate image is an R8_UINT texture, one texel per tile, that the
// patched SDL applies to the game's scene passes. Rates are D3D12_SHADING_RATE values (0 = 1x1, 5 = 2x2, 10 = 4x4 ...).
struct VrsParams {
    uint32_t w = 0, h = 0;       // render target size in pixels
    float cx = 0.5f, cy = 0.5f;  // centre of the sharp zone (0..1 of the image)
    float inner = 0.4f;          // radius of the full-rate zone, 1.0 = the image edge midpoint (ellipse)
    float outer = 0.75f;         // radius where the outer rate starts
    int midRate = 5, outRate = 5;
};

int vrsSupport(int *tileW, int *tileH, int *additionalRates);  // VRS tier (0 none, 1, 2); needs init()
// Per-eye persistent shading-rate image (R8_UINT, one texel per tile, SHADING_RATE_SOURCE state). The first call for an
// eye creates it, later calls rewrite it in place from the GPU queue (cheap enough to call every frame, for gaze
// tracking). nullptr on failure.
void *vrsBuild(int eye, const VrsParams &p);
void *vrsImage(int eye);  // the image built for this eye, or nullptr
void vrsRelease();        // waits for the GPU, then frees both images

// Eye gaze (XR_EXT_eye_gaze_interaction), logging only for now. 0 = extension missing, 1 = available but no data yet, 2
// = live.
int gazeStatus();
bool gazeAngles(float *yawDeg, float *pitchDeg);  // latest gaze direction in OpenXR LOCAL space (yaw, pitch in degrees)
bool gazeDir(float d[3]);  // latest gaze direction as a unit vector in OpenXR LOCAL space; false if no live data

long long displayTimeNs();  // v0.9.88: predicted display time of the current frame (OpenXR, ns; 0 = unknown)
double displayPeriodMs();   // display refresh period reported by the runtime (0 until known), in milliseconds
double waitMs();            // how long the last xrWaitFrame blocked (headset pacing), in milliseconds

void endFrame(int renderedEye, void *eyeResource, uint32_t w, uint32_t h, int dxgiFormat, float renderedTanH,
              float renderedTanV, const Overlay &ov);

// GPU frame timing: D3D12 timestamps written on SDL's queue. gpuMark(0, n) at the start of game frame n (before its GPU
// work is submitted), gpuMark(1, n) after its last submission. gpuPoll returns finished frames (oldest first), times as
// QueryPerformanceCounter values so they can be compared with CPU times.
struct GpuTime {
    unsigned long long frame = 0;
    double startQpc = 0, endQpc = 0;
    double markQpc[2] = {0, 0};
};

void gpuMark(int slot, unsigned long long frame);
// Time spent in the last endFrame (ms): [0] swapchain acquire + wait, [1] waiting for a free command allocator (GPU),
// [2] swapchain release, [3] xrEndFrame, [4] the whole endFrame.
void endFrameTimes(double out[5]);
bool gpuPoll(GpuTime &out);

}  // namespace vrxr
