// headset/xr_setup.inl - headset start, present mode and dynamic resolution.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static void tfBegin();

static void maybeInitXr() {  // called without the lock, after the eye textures exist
    if (g_flatOnly) {
        return;
    }
    if (g_xrTried || !g_device || !g_eyeTex[0] || !g_realMod) {
        return;
    }
    g_xrTried = true;
    if (!g_isD3D12) {
        logf("xr: game is not using Direct3D 12; OpenXR output disabled");
        return;
    }
    g_vrGetDevice = reinterpret_cast<PFN_VR_Ptr>(GetProcAddress(g_realMod, "SDLVR_D3D12_GetDevice"));
    g_vrGetQueue = reinterpret_cast<PFN_VR_Ptr>(GetProcAddress(g_realMod, "SDLVR_D3D12_GetQueue"));
    g_vrGetTexRes = reinterpret_cast<PFN_VR_Ptr>(GetProcAddress(g_realMod, "SDLVR_D3D12_GetTextureResource"));
    g_vrsSet = reinterpret_cast<PFN_VrsSet>(GetProcAddress(g_realMod, "SDLVR_D3D12_SetShadingRateImage"));
    logf("xr: foveation export SDLVR_D3D12_SetShadingRateImage=%p%s", reinterpret_cast<void *>(g_vrsSet),
         g_vrsSet ? "" : " (SDL3_real.dll is from an older build; foveation unavailable)");
    logf("xr: SDLVR exports in SDL3_real.dll: GetDevice=%p GetQueue=%p GetTextureResource=%p",
         reinterpret_cast<void *>(g_vrGetDevice), reinterpret_cast<void *>(g_vrGetQueue),
         reinterpret_cast<void *>(g_vrGetTexRes));
    if (!g_vrGetDevice || !g_vrGetQueue || !g_vrGetTexRes) {
        logf("xr: SDL3_real.dll lacks the SDLVR_D3D12_* exports (it was not built from the patched SDL); "
             "OpenXR output disabled, side-by-side preview only");
        return;
    }
    vrxr::setLogger(xrLogSink);
    gamecam::setLogger(xrLogSink);
    vrxr::setLoadingScreen(loadingRender, g_loadScr);
    vrxr::setBackend(iniF("backend_openvr", 0.0f) > 0.5f ? 1 : 0);
    logElevation("at VR start");
    logCompat();
    g_xrOk = vrxr::init(g_vrGetDevice(g_device), g_vrGetQueue(g_device));
    if (!g_xrOk) {
        logf("xr: init failed; staying in side-by-side preview mode");
        return;
    }
    logf("xr: backend in use: %s", (vrxr::backend() != 0) ? "OpenVR" : "OpenXR");
    logf("xr: OpenXR bridge initialised. Put on the headset; %s = recenter, %s = VR menu",
         vkToText(g_keyRecenter).c_str(), vkToText(g_keyPanel).c_str());
    xrFrameStart();
    tfBegin();
}

// Called right after the game's swapchain-presenting command buffer was submitted.
static LARGE_INTEGER g_perfT0;
static unsigned g_perfFrames = 0;
static double g_perfWait = 0.0;
static bool g_presetDone = false;

static void setPresentMode(SDL_GPUPresentMode pm, const char *why) {
    if (!g_device || !g_window) {
        return;
    }
    const SDL_GPUTextureFormat f = g_real.SDL_GetGPUSwapchainTextureFormat(g_device, g_window);
    SDL_GPUSwapchainComposition comp = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    if (f == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB || f == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB) {
        comp = SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR;
    } else if (f != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM && f != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) {
        return;
    }
    if (!g_real.SDL_WindowSupportsGPUPresentMode(g_device, g_window, pm)) {
        logf("present mode %d not supported (%s)", static_cast<int>(pm), why);
        return;
    }
    const bool ok = g_real.SDL_SetGPUSwapchainParameters(g_device, g_window, comp, pm);
    logf("present mode %d (%s): %s", static_cast<int>(pm), why, ok ? "ok" : "failed");
}

static void forceImmediatePresent() {  // the headset paces the game; a vsynced mirror window would double-wait
    g_presetDone = true;
    if (!g_forceImmediate || !g_device || !g_window) {
        return;
    }
    const SDL_GPUTextureFormat f = g_real.SDL_GetGPUSwapchainTextureFormat(g_device, g_window);
    SDL_GPUSwapchainComposition comp = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    if (f == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB || f == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB) {
        comp = SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR;
    } else if (f != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM && f != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) {
        logf("present mode: unusual swapchain format %d, leaving it alone", static_cast<int>(f));
        return;
    }
    if (!g_real.SDL_WindowSupportsGPUPresentMode(g_device, g_window, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
        logf("present mode: IMMEDIATE not supported, mirror stays vsynced");
        return;
    }
    const bool ok = g_real.SDL_SetGPUSwapchainParameters(g_device, g_window, comp, SDL_GPU_PRESENTMODE_IMMEDIATE);
    logf("present mode: IMMEDIATE (so the desktop window does not add a second vsync wait): %s", ok ? "ok" : "failed");
}

// Dynamic resolution: once a second, compare the game's frame rate with the headset's refresh rate. Missed frames lower
// the render scale (5 %, or 10 % when far behind); a long stretch with the headset waiting on the game raises it again,
// never above the Render scale setting. Every change resizes the game's render targets, so steps are slow (cooldown)
// and an up-step that backfires locks further up-steps for a while.
static void dynResTick() {
    static int late = 0;
    static int slack = 0;
    static int cool = 0;
    static int upLock = 0;
    static int sinceUp = 999;
    static int warm = 0;
    if (!g_dynOn || !g_xrOk || g_panelOpen || g_flat) {
        late = slack = 0;
        warm = 0;
        return;
    }
    const double P = vrxr::displayPeriodMs();
    if (P <= 1.0 || g_fps <= 1.0f) {
        return;
    }
    if (++warm < 8) {
        return;  // settle after start / the menu closing
    }
    if (upLock > 0) {
        upLock--;
    }
    if (sinceUp < 999) {
        sinceUp++;
    }
    if (cool > 0) {
        cool--;
        late = slack = 0;
        return;
    }
    const double target = 1000.0 / P;
    const bool isLate = static_cast<double>(g_fps) < 0.92 * target;
    const bool hasSlack = !isLate && g_waitAvg >= 0.22 * static_cast<float>(P);
    late = isLate ? late + 1 : 0;
    slack = hasSlack ? slack + 1 : 0;
    const int maxS = g_renderScale;
    const int minS = g_dynMin < maxS ? g_dynMin : maxS;
    const int cur = effScale();
    int next = cur;
    if (late >= 2 && cur > minS) {
        next = cur - (static_cast<double>(g_fps) < 0.7 * target ? 10 : 5);
        if (next < minS) {
            next = minS;
        }
        upLock = (sinceUp < 12) ? 90 : 25;  // went down right after going up: stay down longer
        logf("dynres: %.0f fps vs %.0f Hz, waiting %.1f ms: %d %% -> %d %%", g_fps, target, g_waitAvg, cur, next);
    } else if (slack >= 8 && cur < maxS && upLock <= 0) {
        next = cur + 5;
        if (next > maxS) {
            next = maxS;
        }
        sinceUp = 0;
        logf("dynres: %.0f fps vs %.0f Hz, waiting %.1f ms: %d %% -> %d %%", g_fps, target, g_waitAvg, cur, next);
    }
    if (next != cur) {
        g_dynCur = next;
        cool = 4;
        late = slack = 0;
        applyRenderScale();
        g_panelDirty = true;
    }
}
