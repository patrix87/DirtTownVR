// headset/xr_frame_end.inl - sending the frame and its layers to the headset.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static void xrFrameEnd(int renderedEye) {
    void *res = nullptr;
    float tH = 1.0f;
    float tV = 1.0f;
    if (g_xrFrameValid && renderedEye >= 0 && g_eyeTex[renderedEye] && g_vrGetTexRes) {
        res = g_vrGetTexRes(g_eyeTex[renderedEye]);
        tH = g_xe[renderedEye].tanH;
        tV = g_xe[renderedEye].tanV;
    }

    vrxr::Overlay ov;
    ov.exactFov = g_matchFov;
    ov.downscale = g_downscale;
    ov.scalePct = g_scaleApplied;
    if ((g_fovDebug != 0) && g_vrsBuilt) {
        const int N = 256;
        for (int e = 0; e < 2; e++) {
            const long long key = (static_cast<long long>(std::lround(g_vrsCx[e] * 128.0f)) * 1000003LL +
                                   std::lround(g_vrsCy[e] * 128.0f)) *
                                      1000003LL +
                                  g_fovInner * 10007LL + g_fovOuter * 101LL + g_fovStrength * 7LL + g_vrsAdd + 1;
            if (g_dbgPix[e].size() != static_cast<size_t>(N) * N * 4 || key != g_dbgKey[e]) {
                g_dbgKey[e] = key;
                g_dbgPix[e].assign(static_cast<size_t>(N) * N * 4, 0);
                const float in = static_cast<float>(g_fovInner) / 100.0f;
                const float out = static_cast<float>(g_fovOuter) / 100.0f;
                for (int y = 0; y < N; y++) {
                    for (int x = 0; x < N; x++) {
                        const float nx = ((static_cast<float>(x) + 0.5f) / static_cast<float>(N) - g_vrsCx[e]) * 2.0f;
                        const float ny = ((static_cast<float>(y) + 0.5f) / static_cast<float>(N) - g_vrsCy[e]) * 2.0f;
                        const float r = std::sqrt(nx * nx + ny * ny);
                        uint8_t *px = &g_dbgPix[e][(static_cast<size_t>(y) * N + x) * 4];
                        const float lw = 0.012f;  // ring line half width
                        int R = 0;
                        int G = 0;
                        int B = 0;
                        int A = 0;
                        if (std::fabs(r - in) < lw || std::fabs(r - out) < lw) {
                            R = G = B = 255;
                            A = 110;
                        }  // zone borders: white
                        else if (r < in) {
                            G = 255;
                            A = 0;
                        }  // full rate: green
                        else if (r < out) {
                            R = 255;
                            G = 200;
                            A = 26;
                        }  // mid rate: yellow
                        else {
                            R = 255;
                            G = g_vrsOutRate >= 9 ? 0 : 90;
                            B = g_vrsOutRate >= 9 ? 40 : 0;
                            A = g_vrsOutRate == 10 ? 62 : 46;
                        }  // outer: orange / red
                        if ((std::fabs(nx) < 0.006f && std::fabs(ny) < 0.06f) ||
                            (std::fabs(ny) < 0.006f && std::fabs(nx) < 0.06f)) {
                            R = G = B = 255;
                            A = 120;
                        }  // centre cross
                        px[0] = static_cast<uint8_t>(R);
                        px[1] = static_cast<uint8_t>(G);
                        px[2] = static_cast<uint8_t>(B);
                        px[3] = static_cast<uint8_t>(A);
                    }
                }
            }
            ov.dbgPix[e] = g_dbgPix[e].data();
        }
        ov.dbgW = ov.dbgH = N;
    }
    if (g_vigMode > 0 && !g_panelOpen) {  // v0.9.96: not while the VR menu is open (it covered the menu)
        static float Rp[9];
        static float omegaS = 0.0f;
        static float lvl = 0.0f;
        static bool haveR = false;
        static bool haveT = false;
        static LARGE_INTEGER tp;
        LARGE_INTEGER nowQ;
        LARGE_INTEGER fq;
        QueryPerformanceCounter(&nowQ);
        QueryPerformanceFrequency(&fq);
        const float dt = haveT ? static_cast<float>(static_cast<double>(nowQ.QuadPart - tp.QuadPart) /
                                                    static_cast<double>(fq.QuadPart))
                               : 0.0f;
        haveT = true;
        tp = nowQ;
        float target = 1.0f;
        if (g_vigMode == 1) {  // turning rate of the game camera (head movement does not count)
            if (haveR && dt > 0.001f && dt < 0.25f) {
                float tr = 0.0f;
                for (int i = 0; i < 9; i++) {
                    tr += Rp[i] * g_simVg[i];
                }
                const float ang = std::acos(clampf((tr - 1.0f) * 0.5f, -1.0f, 1.0f)) * 57.29578f;
                omegaS += (ang / dt - omegaS) * (1.0f - std::exp(-dt / 0.12f));
            }
            memcpy(Rp, g_simVg, sizeof Rp);
            haveR = true;
            target = clampf((omegaS - static_cast<float>(g_vigDeg)) / 52.0f, 0.0f,
                            1.0f);  // starts at the threshold (default 8 deg/s), full 52 deg/s above it
        } else {
            haveR = false;
        }
        if (dt > 0.0f && dt < 0.5f) {
            lvl += (target - lvl) * (1.0f - std::exp(-dt / (target > lvl ? 0.15f : 0.8f)));
        } else if (dt >= 0.5f) {
            lvl = target;
        }
        const float amt = lvl * static_cast<float>(g_vigPct) * 0.01f;
        const int key = static_cast<int>(std::lround(amt * 32.0f));
        static int lastKey = 0;
        if ((key > 0) != (lastKey > 0)) {
            logf("vignette: %s (mode %d, strength %d %%, threshold %d deg/s, turning %.0f deg/s)",
                 key > 0 ? "on" : "off", g_vigMode, g_vigPct, g_vigDeg, omegaS);
        }
        lastKey = key;
        if (key > 0) {
            const int N = 128;
            if (g_vigPix.size() != static_cast<size_t>(N) * N * 4 || key != g_vigKey) {
                g_vigKey = key;
                g_vigPix.assign(static_cast<size_t>(N) * N * 4, 0);
                const float a = static_cast<float>(key) /
                                32.0f;  // 1 = 100 %; clear radius 1.05 -> 0.35 up to 100 %, 0.10 at 200 %, 0 at 300 %
                const float ri = a <= 1.0f ? 1.05f - 0.7f * a : a <= 2.0f ? 0.6f - 0.25f * a : 0.3f - 0.1f * a;
                const float ro =
                    ri + (a <= 2.0f ? 0.45f : 0.85f - 0.2f * a);  // soft edge 0.45, narrowing to 0.25 at 300 %
                for (int y = 0; y < N; y++) {
                    for (int x = 0; x < N; x++) {
                        const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
                        const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
                        const float r = std::sqrt(nx * nx + ny * ny);
                        const float t = clampf((r - ri) / (ro - ri), 0.0f, 1.0f);
                        const float sm = t * t * (3.0f - 2.0f * t);
                        g_vigPix[(static_cast<size_t>(y) * N + x) * 4 + 3] = static_cast<uint8_t>(255.0f * 0.97f * sm);
                    }
                }
            }
            ov.vigPix = g_vigPix.data();
            ov.vigW = ov.vigH = N;
        }
    }
    if (g_dual && g_replayOk && g_xrFrameValid && g_vrGetTexRes && g_eyeTex[0] &&
        g_eyeTex[1]) {  // both eyes were rendered this frame
        renderedEye = 0;
        res = g_vrGetTexRes(g_eyeTex[0]);
        tH = g_xe[0].tanH;
        tV = g_xe[0].tanV;
        ov.eye2 = 1;
        ov.eye2Res = g_vrGetTexRes(g_eyeTex[1]);
        ov.eye2TanH = g_xe[1].tanH;
        ov.eye2TanV = g_xe[1].tanV;
    }
    if (g_xrFrameValid && g_vrGetTexRes && (g_eyeW != 0u) && (g_eyeH != 0u)) {
        const float W = g_uiWidth;
        const float H = W * static_cast<float>(g_eyeH) / static_cast<float>(g_eyeW);
        const bool uiShown = (g_uiTex != nullptr) && g_uiPassesThisFrame > 0;
        if (uiShown) {
            ov.uiRes = g_vrGetTexRes(g_uiTex);
            ov.uiW = g_eyeW;
            ov.uiH = g_eyeH;
            ov.uiFmt = dxgiFromSdl(g_eyeFmt);
            for (int k = 0; k < 4; k++) {
                ov.ui.q[k] = g_qref[k];
            }
            placeInHeadFrame(0.0f, 0.0f, -g_uiDist, ov.ui.p);
            ov.ui.w = W;
            ov.ui.h = H;
        }
        {  // v0.9.88: recenter once when getting into a vehicle (after the game camera has settled in the cab)
            static bool wasVeh = false;
            static unsigned long long entT = 0;
            const unsigned long long now = GetTickCount64();
            if (g_inVeh && !wasVeh) {
                entT = now;
                g_qoffHold = false;
            }
            if (!g_inVeh) {
                entT = 0;
            }
            wasVeh = g_inVeh;
            // v0.9.89: not a head recenter (that made wherever the head pointed the new forward): the cockpit view is
            // turned to the cab's forward from the seat; the physical forward of the last recenter stays.
            if (g_vehRecenter && (entT != 0u) && now - entT > 1500 && !g_panelOpen && g_lockUse && g_rotLock &&
                g_cplMode == 2) {
                entT = 0;
                g_seatSnapReq = true;
            }
        }
        if (g_autoRecenter && !g_arDone) {  // countdown after the headset first tracks, then recenter once
            const unsigned long long now = GetTickCount64();
            if (g_arStartMs == 0u) {
                g_arStartMs = now;
                logf("auto-recenter: countdown %.0f s started", g_arSecs);
            }
            const double rem = static_cast<double>(g_arSecs) - static_cast<double>(now - g_arStartMs) / 1000.0;
            if (rem <= 0.0) {
                g_recenter = true;
                g_arDone = true;
                g_panelDirty = true;
                logf("auto-recenter: done");
            } else {
                g_arShown = static_cast<int>(std::ceil(rem));
                g_arFrac = static_cast<float>(rem / static_cast<double>(g_arSecs));
                g_panelDirty = true;  // the ring empties smoothly
            }
        }
        const bool dbgOv = !g_panelOpen && !arActive() && ffbOverlayOn();
        if (dbgOv && (g_frame % 4) == 0) {
            g_panelDirty = true;  // live values, ~20 updates a second
        }
        if (g_panelOpen || arActive() || dbgOv) {
            if (g_panelDirty || g_panelPix.empty()) {
                drawPanel();
            }
            if (!g_panelPix.empty()) {
                const float pd = std::fmax(0.6f, g_uiDist - 0.4f);
                const float pw = (dbgOv ? 0.38f : 0.8f) * pd;
                ov.panelPix = g_panelPix.data();
                ov.panelW = PANEL_W;
                ov.panelH = PANEL_H;
                if (!g_panelOpen) {
                    g_menuDrag = false;
                }
                if (g_menuReset != 0) {
                    if (g_menuReset == 1) {
                        g_menuX = g_menuY = 0.0f;
                        logf("menu: back to the centre");
                    } else {
                        logf("menu: moved to %.2f %.2f (of its distance)", g_menuX, g_menuY);
                    }
                    g_menuReset = 0;
                    saveSettings();
                }
                const float mx = dbgOv ? 0.32f : g_menuX;
                const float my = dbgOv ? -0.3f : g_menuY - 0.02f / pd;
                {  // turned to face you where it was dragged (yaw about up, then pitch about its right axis)
                    const float yaw = -std::atan2(mx, 1.0f);
                    const float pit = std::atan2(my, std::sqrt(1.0f + mx * mx));
                    const float qy[4] = {0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)};
                    const float qx[4] = {std::sin(pit * 0.5f), 0.0f, 0.0f, std::cos(pit * 0.5f)};
                    float t[4];
                    quatMul(g_qref, qy, t);
                    quatMul(t, qx, ov.panel.q);
                    quatNormalize(ov.panel.q);
                }
                placeInHeadFrame(mx * pd, my * pd, -pd, ov.panel.p);  // overlay: small, low right
                ov.panel.w = pw;
                ov.panel.h = pw * static_cast<float>(PANEL_H) / static_cast<float>(PANEL_W);
            }
        }
        if (g_perfHud) {         // performance overlay: upper left, or above the menu while it is open
            if (!g_hudThread) {  // GDI+ is started here on the game thread, then the overlay thread draws the card
                ensureGdip();
                g_hudThread = true;
                HANDLE th = CreateThread(nullptr, 0, hudLoadThread, nullptr, 0, nullptr);
                if (th) {
                    CloseHandle(th);
                }
            }
            {
                std::lock_guard<std::mutex> const lk(g_hudMx);
                if (g_hudNew) {
                    g_hudPix.swap(g_hudNext);
                    g_hudNew = false;
                }
            }
            if (!g_hudPix.empty()) {
                const float pd = std::fmax(0.6f, g_uiDist - 0.4f);
                const float hw = 0.30f * pd;
                ov.hudPix = g_hudPix.data();
                ov.hudW = HUD_W;
                ov.hudH = HUD_H;
                for (int k = 0; k < 4; k++) {
                    ov.hud.q[k] = g_qref[k];
                }
                if (g_panelOpen) {
                    placeInHeadFrame(g_menuX * pd, (g_menuY + 0.44f) * pd, -pd + 0.01f, ov.hud.p);
                } else {
                    placeInHeadFrame(-0.30f * pd, 0.20f * pd, -pd, ov.hud.p);
                }
                ov.hud.w = hw;
                ov.hud.h = hw * static_cast<float>(HUD_H) / static_cast<float>(HUD_W);
            }
        }
        {  // v0.9.99: music player popup, below the view centre. v0.10.0: or at its spot in the cab
            const bool timed = musicPopupWanted();
            float cX[3];
            float cQ[4];
            float cW = 0.2f;
            const int where = musCardPose(cX, cQ, cW);
            const int selRow = g_panelOpen ? panelCurItem() : 0;
            const bool adjusting =
                selRow == 144 ||
                (selRow >= 146 &&
                 selRow <= 152);  // v0.10.4: the card stays up in the cab while its size / place is adjusted
            if (adjusting && where == 2 && !g_musStarted) {
                musicEnsure();
            }
            const bool want =
                where == 1 ||
                (where == 2 ? ((!g_panelOpen || adjusting) && g_musStarted && (g_musCab == 2 || timed || adjusting))
                            : timed);
            if (want && !g_musThreadOn) {
                ensureGdip();
                g_musThreadOn = true;
                HANDLE th = CreateThread(nullptr, 0, musThread, nullptr, 0, nullptr);
                if (th) {
                    CloseHandle(th);
                }
            }
            if (want != g_musVisible.load()) {
                g_musVisible = want;
                if (!want) {
                    std::lock_guard<std::mutex> const lk(g_musMx);
                    g_musPix.clear();
                    g_musNew = false;
                }  // no stale card when it shows again
            }
            if (want) {
                {
                    std::lock_guard<std::mutex> const lk(g_musMx);
                    if (g_musNew) {
                        g_musPix.swap(g_musNext);
                        g_musNew = false;
                    }
                }
                if (!g_musPix.empty()) {
                    ov.musPix = g_musPix.data();
                    ov.musW = MUS_W;
                    ov.musH = MUS_H;
                    if (where != 0) {
                        memcpy(ov.mus.p, cX, sizeof cX);
                        memcpy(ov.mus.q, cQ, sizeof cQ);
                        ov.mus.w = cW;
                    } else {
                        const float pd = std::fmax(0.6f, g_uiDist - 0.4f);
                        for (int k = 0; k < 4; k++) {
                            ov.mus.q[k] = g_qref[k];
                        }
                        placeInHeadFrame(0.0f, -0.30f * pd, -pd + 0.02f, ov.mus.p);
                        ov.mus.w = 0.36f * pd;
                    }
                    ov.mus.h = ov.mus.w * static_cast<float>(MUS_H) / static_cast<float>(MUS_W);
                }
            }
        }
        // Mouse cursor: the OS cursor is not part of the rendered image, so draw it as a small panel on the UI.
        if (uiShown) {
            if (!g_hwnd && g_window) {
                SDL_PropertiesID const pr = g_real.SDL_GetWindowProperties(g_window);
                g_hwnd =
                    static_cast<HWND>(g_real.SDL_GetPointerProperty(pr, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            }
            POINT pt;
            RECT rc;
            if (g_hwnd && (GetCursorPos(&pt) != 0) && (ScreenToClient(g_hwnd, &pt) != 0) &&
                (GetClientRect(g_hwnd, &rc) != 0) && rc.right > 0 && rc.bottom > 0 && cursorWanted(pt) &&
                !g_panelOpen) {
                const float u = static_cast<float>(pt.x) / static_cast<float>(rc.right);
                const float v = static_cast<float>(pt.y) / static_cast<float>(rc.bottom);
                if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f) {
                    const float cw = 0.05f * W;  // cursor panel size; the arrow tip sits at its top-left corner
                    for (int k = 0; k < 4; k++) {
                        ov.cur.q[k] = g_qref[k];
                    }
                    placeInHeadFrame((u - 0.5f) * W + cw * 0.5f, (0.5f - v) * H - cw * 0.5f, -g_uiDist + 0.004f,
                                     ov.cur.p);
                    ov.cur.w = ov.cur.h = cw;
                    ov.cursor = true;
                }
            }
        }
    }
    vrxr::endFrame(res ? renderedEye : -1, res, g_eyeW, g_eyeH, dxgiFromSdl(g_eyeFmt), tH, tV, ov);
}
