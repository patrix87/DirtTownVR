// xr_internal.h - state and helpers shared by the files of the vrxr module. Not part of the public API (vrxr.h).
#pragma once
#include "vrxr.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D12
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openvr.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace vrxr {

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        XrResult r_ = (x);                                                                                             \
        if (XR_FAILED(r_)) {                                                                                           \
            logf("OpenXR: %s failed (result %d)", #x, (int)r_);                                                        \
            return false;                                                                                              \
        }                                                                                                              \
    } while (0)

struct Swap {
    XrSwapchain sc = XR_NULL_HANDLE;
    std::vector<ID3D12Resource *> images;
    uint32_t w = 0, h = 0;
    int srcFmt = 0;
    bool everRendered = false;
    bool bgra = false;  // chosen format has B,G,R,A channel order
    XrPosef pose{};
    float tanH = 1.0f, tanV = 1.0f;
    bool exact = false;  // submit tanL..tanD (the runtime's own view FOV) instead of the symmetric tanH / tanV
    float tanL = -1.0f, tanR = 1.0f, tanU = 1.0f, tanD = -1.0f;
};

// OpenVR textures and overlays
struct OvrTex {
    ID3D12Resource *res = nullptr;
    uint32_t w = 0, h = 0;
    int fmt = 0;
};

struct OvrOv {
    vr::VROverlayHandle_t h = vr::k_ulOverlayHandleInvalid;
    bool shown = false;
    OvrTex tex;
    ID3D12Resource *up = nullptr;
    UINT64 upSize = 0, upFence = 0;
};

// vrxr.cpp
extern bool g_ovr;
void logf(const char *fmt, ...);
extern XrInstance g_inst;
extern XrSystemId g_sys;
extern XrSession g_sess;
extern XrSpace g_space;
extern bool g_inited, g_running, g_dead, g_frameBegun, g_shouldRender;
extern bool g_viewsValid;
extern XrTime g_displayTime;
extern Eye g_eye[2];
extern Swap g_swap[2];
extern Swap g_ui, g_cur, g_panel, g_load, g_hud, g_mus;
extern XrSpace g_viewSpace;
extern std::mutex g_mx;
extern std::atomic<unsigned long long> g_lastActive;
extern double g_waitMs;
extern double g_periodMs;
extern ID3D12Device *g_dev;
extern ID3D12CommandQueue *g_queue;
extern ID3D12Fence *g_fence;
extern UINT64 g_fenceValue;
extern HANDLE g_fenceEvent;
extern ID3D12CommandAllocator *g_alloc[3];
extern UINT64 g_allocFence[3];
extern ID3D12GraphicsCommandList *g_list;
extern int g_allocIdx;
extern unsigned g_framesSubmitted;
extern double g_efT[5];
double qms();

// openxr/openxr_gaze.cpp
extern bool g_gazeExt, g_gazeSupported, g_gazeReady;
void gazeInit();
void gazePoll();

// vrs.cpp
void gpuIdle();

// diagnostics.cpp
void logHardware();
void logApiLayers();

// openxr/openxr_session.cpp
bool initD3dCopy();
void pollEvents();

// openxr/openxr_swapchain.cpp
bool ensureSwapchain(Swap &s, const char *name, uint32_t w, uint32_t h, int dxgiFormat, bool relaxed);
D3D12_RESOURCE_BARRIER transition(ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b);
int beginList();
void endList(int a);
bool acquire(Swap &swap, ID3D12Resource **dst);  // the swapchain's next image, ready to write
bool release(Swap const &swap);
bool copyToSwap(Swap &s, ID3D12Resource *src);
bool uploadImage(Swap &s, ID3D12Resource *&up, UINT64 &upSize, UINT64 &upFence, const uint8_t *pix, uint32_t pw,
                 uint32_t ph);
void fillQuad(XrCompositionLayerQuad &l, const Swap &s, const Quad &q, XrCompositionLayerFlags flags,
              XrSpace sp = XR_NULL_HANDLE);

// openxr/openxr_downscale.cpp
// Shrinks an eye image rendered above 100 % render scale into the eye's swapchain at the 100 % size. False when it
// does not apply or fails: the caller then copies the image as it is.
bool downscaleEye(Swap &swap, int eye, ID3D12Resource *src, int dxgiFormat, uint32_t width, uint32_t height,
                  int scalePct);

// openxr/openxr_cursor.cpp
extern uint8_t g_curPix[64 * 64 * 4];
extern bool g_curMade;
void makeCursor();
bool uploadCursor(Swap &s);

// openxr/openxr_end_frame.cpp
void quatToMat(const float q[4], float m[9]);

// openvr/openvr_session.cpp
extern vr::IVRSystem *g_vrs;
extern vr::IVRCompositor *g_vrc;
extern vr::IVROverlay *g_vro;
extern OvrTex g_ovrEye[2], g_ovrUi;
extern float g_ovrHead[2][12];
extern float g_ovrHeadNow[12];
extern bool g_ovrRendered[2], g_ovrExact[2];
extern float g_ovrTH[2], g_ovrTV[2];
extern OvrOv g_ovUi, g_ovPanel, g_ovCur, g_ovLoad, g_ovHud, g_ovVig, g_ovMus;
extern std::vector<uint8_t> g_ovVigLast;
extern unsigned g_ovrErrs;
void quadToMat34(const Quad &q, vr::HmdMatrix34_t &o);
bool ovrInit();
bool ovrBeginFrame();

// openvr/openvr_overlays.cpp
bool ovrEnsureTex(OvrTex &t, uint32_t w, uint32_t h, int fmt);
void ovrCopyTex(OvrTex const &t, ID3D12Resource *src);
bool ovrOvEnsure(OvrOv &o, const char *key, const char *name, uint32_t sort);
void ovrOvHide(OvrOv &o);
void ovrOvShow(OvrOv &o, const Quad &q);
void ovrOvImage(OvrOv &o, const uint8_t *pix, uint32_t pw, uint32_t ph);
void ovrVignette(const Overlay &ov);

// openvr/openvr_end_frame.cpp
void ovrEndFrame(int renderedEye, void *eyeResource, uint32_t w, uint32_t h, int dxgiFormat, float tH, float tV,
                 const Overlay &ov);
void ovrLoadingFrame(double t);

// loading_screen.cpp
extern LoadingRenderFn g_loadFn;
static const uint32_t LOAD_W = 640, LOAD_H = 320;
void wdStart();

}  // namespace vrxr
