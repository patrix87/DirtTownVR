// hooks/gpu_frame_start.inl - SDL GPU hooks where a frame's rendering starts: the command buffer and the swapchain
// texture (its size, reported to the game at the render scale).
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static SDL_GPUCommandBuffer *SDLCALL H_SDL_AcquireGPUCommandBuffer(SDL_GPUDevice *device) {
    gamecam::beforeRender();  // the game's camera for this frame is built by now: widen its culling FOV
    SDL_GPUCommandBuffer *cmd = g_real.SDL_AcquireGPUCommandBuffer(device);
    Lock const guard;
    g_cmd[cmd] = CmdState{};
    return cmd;
}

static void noteSwap(SDL_GPUCommandBuffer *cmd, SDL_Window *window, SDL_GPUTexture *const *texture, Uint32 const *width,
                     Uint32 const *height) {
    Lock const guard;
    g_window = window;
    g_cmd[cmd].acquiredSwap = true;
    if (texture && *texture) {
        g_swapTex = *texture;
        if (width) {
            g_swapW = *width;
        }
        if (height) {
            g_swapH = *height;
        }
        ensureEyeTextures();
    }
}

// Render scale: tell the game the swapchain is smaller or larger than it is.
static void scaleSwapReport(SDL_GPUTexture *const *texture, Uint32 *width, Uint32 *height) {
    constexpr int kFullScalePct = 100;  // render scale 100 %: the true size
    if (!(texture && *texture)) {
        return;
    }
    if (width) {
        g_realSwapW = *width;
    }
    if (height) {
        g_realSwapH = *height;
    }
    if (g_scaleApplied != kFullScalePct) {
        if (width) {
            *width = scaledDim(*width);
        }
        if (height) {
            *height = scaledDim(*height);
        }
    }
}

static bool SDLCALL H_SDL_AcquireGPUSwapchainTexture(SDL_GPUCommandBuffer *cmd, SDL_Window *window,
                                                     SDL_GPUTexture **texture, Uint32 *width, Uint32 *height) {
    const double start = qpcNow();
    bool const acquired = g_real.SDL_AcquireGPUSwapchainTexture(cmd, window, texture, width, height);
    g_tfAcq += qpcToMs(qpcNow() - start);
    if (acquired) {
        scaleSwapReport(texture, width, height);
        noteSwap(cmd, window, texture, width, height);
        maybeInitXr();
    }
    return acquired;
}

static bool SDLCALL H_SDL_WaitAndAcquireGPUSwapchainTexture(SDL_GPUCommandBuffer *cmd, SDL_Window *window,
                                                            SDL_GPUTexture **texture, Uint32 *width, Uint32 *height) {
    gamecam::beforeRender();
    const double start = qpcNow();
    bool const acquired = g_real.SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, texture, width, height);
    g_tfAcq += qpcToMs(qpcNow() - start);
    if (acquired) {
        scaleSwapReport(texture, width, height);
        noteSwap(cmd, window, texture, width, height);
        maybeInitXr();
    }
    return acquired;
}
