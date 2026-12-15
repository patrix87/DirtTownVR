// openxr_end_frame.cpp - endFrame(): copies the eye images and overlays into swapchains and submits the layers.
// Part of the vrxr module (see vrxr.h); state shared between its files is declared in xr_internal.h.
#include "../xr_internal.h"

namespace vrxr {

void quatToMat(const float q[4], float m[9]) {  // row-major rotation matrix of the unit quaternion x,y,z,w
    const float x = q[0];
    const float y = q[1];
    const float z = q[2];
    const float w = q[3];
    m[0] = 1 - 2 * (y * y + z * z);
    m[1] = 2 * (x * y - z * w);
    m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w);
    m[4] = 1 - 2 * (x * x + z * z);
    m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w);
    m[7] = 2 * (y * z + x * w);
    m[8] = 1 - 2 * (x * x + y * y);
}

static Swap g_dbgSw[2], g_vigSw[2];
static ID3D12Resource *g_vigUp[2] = {nullptr, nullptr};
static UINT64 g_vigUpSize[2] = {0, 0}, g_vigFence[2] = {0, 0};
static ID3D12Resource *g_dbgUp[2] = {nullptr, nullptr};
static UINT64 g_dbgUpSize[2] = {0, 0}, g_dbgFence[2] = {0, 0};
static ID3D12Resource *g_panelUpload = nullptr;
static UINT64 g_panelUploadSize = 0, g_panelFenceVal = 0;
static ID3D12Resource *g_hudUpload = nullptr;
static UINT64 g_hudUploadSize = 0, g_hudFenceVal = 0;
static ID3D12Resource *g_musUpload = nullptr;
static UINT64 g_musUploadSize = 0, g_musFenceVal = 0;

void endFrame(int renderedEye, void *eyeResource, uint32_t w, uint32_t h, int dxgiFormat, float renderedTanH,
              float renderedTanV, const Overlay &ov) {
    g_lastActive = GetTickCount64();
    for (int i = 0; i < 5; i++) {
        g_efT[i] = 0;
    }
    const double tEf0 = qms();
    std::lock_guard<std::mutex> const lk(g_mx);

    struct Touch {
        double t0;

        ~Touch() {
            g_lastActive = GetTickCount64();
            g_efT[4] = qms() - t0;
        }
    } touch_{tEf0};

    if (!g_frameBegun) {
        return;
    }
    if (g_ovr) {
        ovrEndFrame(renderedEye, eyeResource, w, h, dxgiFormat, renderedTanH, renderedTanV, ov);
        return;
    }

    auto const copyEye = [&](int e, void *res, float tH, float tV) {
        if (!(g_shouldRender && g_viewsValid && (e == 0 || e == 1) && res)) {
            return;
        }
        auto *const src = static_cast<ID3D12Resource *>(res);
        const bool shrunk = ov.downscale && downscaleEye(g_swap[e], e, src, dxgiFormat, w, h, ov.scalePct);
        if (shrunk || (ensureSwapchain(g_swap[e], e ? "eye 1" : "eye 0", w, h, dxgiFormat, false) &&
                       copyToSwap(g_swap[e], src))) {
            Swap &s = g_swap[e];
            s.pose.orientation = {g_eye[e].q[0], g_eye[e].q[1], g_eye[e].q[2], g_eye[e].q[3]};
            s.pose.position = {g_eye[e].p[0], g_eye[e].p[1], g_eye[e].p[2]};
            s.tanH = tH;
            s.tanV = tV;
            s.exact = ov.exactFov;
            s.tanL = g_eye[e].tanL;
            s.tanR = g_eye[e].tanR;
            s.tanU = g_eye[e].tanU;
            s.tanD = g_eye[e].tanD;
            s.everRendered = true;
        }
    };
    copyEye(renderedEye, eyeResource, renderedTanH, renderedTanV);
    copyEye(ov.eye2, ov.eye2Res, ov.eye2TanH, ov.eye2TanV);

    bool uiOk = false;
    bool curOk = false;
    if (g_shouldRender && ov.uiRes && ensureSwapchain(g_ui, "ui", ov.uiW, ov.uiH, ov.uiFmt, false) &&
        copyToSwap(g_ui, static_cast<ID3D12Resource *>(ov.uiRes))) {
        uiOk = true;
    }
    if (g_shouldRender && uiOk && ov.cursor && ensureSwapchain(g_cur, "cursor", 64, 64, 28, true) &&
        uploadCursor(g_cur)) {
        curOk = true;
    }

    bool panelOk = false;
    if (g_shouldRender && ov.panelPix && (ov.panelW != 0u) && (ov.panelH != 0u) &&
        ensureSwapchain(g_panel, "panel", ov.panelW, ov.panelH, 28, true) &&
        uploadImage(g_panel, g_panelUpload, g_panelUploadSize, g_panelFenceVal, ov.panelPix, ov.panelW, ov.panelH)) {
        panelOk = true;
    }
    bool hudOk = false;
    if (g_shouldRender && ov.hudPix && (ov.hudW != 0u) && (ov.hudH != 0u) &&
        ensureSwapchain(g_hud, "perf hud", ov.hudW, ov.hudH, 28, true) &&
        uploadImage(g_hud, g_hudUpload, g_hudUploadSize, g_hudFenceVal, ov.hudPix, ov.hudW, ov.hudH)) {
        hudOk = true;
    }
    bool musOk = false;
    if (g_shouldRender && ov.musPix && (ov.musW != 0u) && (ov.musH != 0u) &&
        ensureSwapchain(g_mus, "music", ov.musW, ov.musH, 28, true) &&
        uploadImage(g_mus, g_musUpload, g_musUploadSize, g_musFenceVal, ov.musPix, ov.musW, ov.musH)) {
        musOk = true;
    }

    bool dbgOk[2] = {false, false};
    if (g_shouldRender && (ov.dbgW != 0u) && (ov.dbgH != 0u)) {
        for (int i = 0; i < 2; i++) {
            if (ov.dbgPix[i] &&
                ensureSwapchain(g_dbgSw[i], (i != 0) ? "fov debug 1" : "fov debug 0", ov.dbgW, ov.dbgH, 28, true) &&
                uploadImage(g_dbgSw[i], g_dbgUp[i], g_dbgUpSize[i], g_dbgFence[i], ov.dbgPix[i], ov.dbgW, ov.dbgH)) {
                dbgOk[i] = true;
            }
        }
    }

    bool vigOk[2] = {false, false};
    if (g_shouldRender && ov.vigPix && (ov.vigW != 0u) && (ov.vigH != 0u)) {
        for (int i = 0; i < 2; i++) {
            if (ensureSwapchain(g_vigSw[i], (i != 0) ? "vignette 1" : "vignette 0", ov.vigW, ov.vigH, 28, true) &&
                uploadImage(g_vigSw[i], g_vigUp[i], g_vigUpSize[i], g_vigFence[i], ov.vigPix, ov.vigW, ov.vigH)) {
                vigOk[i] = true;
            }
        }
    }

    XrCompositionLayerProjectionView pv[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                              {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    XrCompositionLayerQuad uiLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad curLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad panelLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad hudLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad musLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
    const bool both = g_shouldRender && g_swap[0].everRendered && g_swap[1].everRendered &&
                      g_swap[0].sc != XR_NULL_HANDLE && g_swap[1].sc != XR_NULL_HANDLE;
    XrCompositionLayerQuad dbgLayer[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
    const XrCompositionLayerBaseHeader *layers[12];
    XrCompositionLayerQuad vigLayer[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
    uint32_t nl = 0;
    if (both) {
        for (int i = 0; i < 2; i++) {
            Swap const &s = g_swap[i];
            pv[i].pose = s.pose;
            if (s.exact) {
                pv[i].fov.angleLeft = std::atan(s.tanL);
                pv[i].fov.angleRight = std::atan(s.tanR);
                pv[i].fov.angleUp = std::atan(s.tanU);
                pv[i].fov.angleDown = std::atan(s.tanD);
            } else {
                pv[i].fov.angleLeft = -std::atan(s.tanH);
                pv[i].fov.angleRight = std::atan(s.tanH);
                pv[i].fov.angleUp = std::atan(s.tanV);
                pv[i].fov.angleDown = -std::atan(s.tanV);
            }
            pv[i].subImage.swapchain = s.sc;
            pv[i].subImage.imageRect.offset = {0, 0};
            pv[i].subImage.imageRect.extent = {static_cast<int32_t>(s.w), static_cast<int32_t>(s.h)};
            pv[i].subImage.imageArrayIndex = 0;
        }
        layer.space = g_space;
        layer.viewCount = 2;
        layer.views = pv;
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&layer);
    }
    if (both) {
        for (int i = 0; i < 2; i++) {
            if (!dbgOk[i]) {
                continue;
            }
            const Swap &s = g_swap[i];
            float tl;
            float tr;
            float tu;
            float td;
            if (s.exact) {
                tl = s.tanL;
                tr = s.tanR;
                tu = s.tanU;
                td = s.tanD;
            } else {
                tl = -s.tanH;
                tr = s.tanH;
                tu = s.tanV;
                td = -s.tanV;
            }
            const float D = 1.0f;
            float R[9];
            quatToMat(g_eye[i].q, R);
            const float lx = D * 0.5f * (tr + tl);
            const float ly = D * 0.5f * (tu + td);
            const float lz = -D;
            Quad q{};
            for (int k = 0; k < 4; k++) {
                q.q[k] = g_eye[i].q[k];
            }
            for (std::size_t k = 0; k < 3; k++) {
                q.p[k] = g_eye[i].p[k] + R[3 * k] * lx + R[3 * k + 1] * ly + R[3 * k + 2] * lz;
            }
            q.w = D * (tr - tl);
            q.h = D * (tu - td);
            fillQuad(dbgLayer[i], g_dbgSw[i], q,
                     XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                         XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
            dbgLayer[i].eyeVisibility = (i != 0) ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
            layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&dbgLayer[i]);
        }
    }
    if (both) {
        for (int i = 0; i < 2; i++) {
            if (!vigOk[i]) {
                continue;
            }
            const Swap &s = g_swap[i];
            float tl;
            float tr;
            float tu;
            float td;
            if (s.exact) {
                tl = s.tanL;
                tr = s.tanR;
                tu = s.tanU;
                td = s.tanD;
            } else {
                tl = -s.tanH;
                tr = s.tanH;
                tu = s.tanV;
                td = -s.tanV;
            }
            const float D = 0.9f;  // just in front of the debug zones, same view-filling quad
            float R[9];
            quatToMat(g_eye[i].q, R);
            const float lx = D * 0.5f * (tr + tl);
            const float ly = D * 0.5f * (tu + td);
            const float lz = -D;
            Quad q{};
            for (int k = 0; k < 4; k++) {
                q.q[k] = g_eye[i].q[k];
            }
            for (std::size_t k = 0; k < 3; k++) {
                q.p[k] = g_eye[i].p[k] + R[3 * k] * lx + R[3 * k + 1] * ly + R[3 * k + 2] * lz;
            }
            q.w = D * (tr - tl);
            q.h = D * (tu - td);
            fillQuad(vigLayer[i], g_vigSw[i], q,
                     XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                         XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
            vigLayer[i].eyeVisibility = (i != 0) ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
            layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&vigLayer[i]);
        }
    }
    if (uiOk) {  // premultiplied alpha (ImGui blends SRC_ALPHA / ONE_MINUS_SRC_ALPHA into a cleared target)
        fillQuad(uiLayer, g_ui, ov.ui, XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT);
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&uiLayer);
    }
    if (panelOk) {
        fillQuad(panelLayer, g_panel, ov.panel, 0);
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&panelLayer);
    }
    if (hudOk) {
        fillQuad(hudLayer, g_hud, ov.hud,
                 XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&hudLayer);
    }
    if (musOk) {
        fillQuad(musLayer, g_mus, ov.mus,
                 XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&musLayer);
    }
    if (curOk) {
        fillQuad(curLayer, g_cur, ov.cur,
                 XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
        layers[nl++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&curLayer);
    }
    const XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO,           nullptr, g_displayTime,
                            XR_ENVIRONMENT_BLEND_MODE_OPAQUE, nl,      (nl != 0u) ? layers : nullptr};
    const double tE = qms();
    XrResult const r = xrEndFrame(g_sess, &ei);
    g_efT[3] = qms() - tE;
    if (XR_FAILED(r)) {
        logf("OpenXR: xrEndFrame failed (%d)", static_cast<int>(r));
    }
    g_frameBegun = false;
    g_framesSubmitted++;
    if (g_framesSubmitted == 1 || g_framesSubmitted % 1800 == 0) {
        logf("OpenXR frames submitted: %u (ui layer %s, cursor %s)", g_framesSubmitted, uiOk ? "on" : "off",
             curOk ? "on" : "off");
    }
}

}  // namespace vrxr
