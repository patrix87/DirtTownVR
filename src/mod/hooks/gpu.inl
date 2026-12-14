// hooks/gpu.inl - SDL GPU hooks: device, textures, passes, pipelines.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
// ---------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------
static void logDevice(SDL_GPUDevice *dev) {
    g_device = dev;
    const char *drv = dev ? g_real.SDL_GetGPUDeviceDriver(dev) : "(null)";
    g_isD3D12 = (drv != nullptr) && strcmp(drv, "direct3d12") == 0;
    logf("GPU device created, driver=%s", drv ? drv : "?");
}

static SDL_GPUDevice *SDLCALL H_SDL_CreateGPUDevice(SDL_GPUShaderFormat a, bool b, const char *c) {
    SDL_GPUDevice *d = g_real.SDL_CreateGPUDevice(a, b, c);
    Lock const l;
    logDevice(d);
    return d;
}

static SDL_GPUDevice *SDLCALL H_SDL_CreateGPUDeviceWithProperties(SDL_PropertiesID a) {
    SDL_GPUDevice *d = g_real.SDL_CreateGPUDeviceWithProperties(a);
    Lock const l;
    logDevice(d);
    return d;
}

static SDL_GPUTexture *SDLCALL H_SDL_CreateGPUTexture(SDL_GPUDevice *a, const SDL_GPUTextureCreateInfo *b) {
    SDL_GPUTexture *t = g_real.SDL_CreateGPUTexture(a, b);
    Lock const l;
    if (t && b) {
        TexInfo const ti{b->width,
                         b->height,
                         b->layer_count_or_depth,
                         b->num_levels,
                         static_cast<Uint32>(b->usage),
                         static_cast<Uint32>(b->sample_count),
                         static_cast<int>(b->format),
                         static_cast<int>(b->type)};
        g_tex[t] = ti;
        g_texCI[t] = *b;
        if (g_texLogged < 250) {
            g_texLogged++;
            logf("texture %p: %ux%u layers/depth=%u mips=%u fmt=%d type=%d usage=0x%x samples=%u",
                 reinterpret_cast<void *>(t), ti.w, ti.h, ti.layers, ti.levels, ti.fmt, ti.type, ti.usage, ti.samples);
        }
    }
    return t;
}

static void SDLCALL H_SDL_ReleaseGPUTexture(SDL_GPUDevice *a, SDL_GPUTexture *b) {
    SDL_GPUTexture *twin = nullptr;
    {
        Lock const l;
        g_tex.erase(b);
        g_texCI.erase(b);
        auto const it = g_clone.find(b);
        if (it != g_clone.end()) {
            twin = it->second;
            g_clone.erase(it);
        }
    }
    if (twin) {
        g_real.SDL_ReleaseGPUTexture(a, twin);
    }
    g_real.SDL_ReleaseGPUTexture(a, b);
}

static SDL_GPURenderPass *SDLCALL H_SDL_BeginGPURenderPass(SDL_GPUCommandBuffer *a, const SDL_GPUColorTargetInfo *b,
                                                           Uint32 c, const SDL_GPUDepthStencilTargetInfo *d) {
    bool uiRedirect = false;
    SDL_GPUColorTargetInfo redirected[8];
    const SDL_GPUColorTargetInfo *use = b;
    if (g_stereo && g_eyeTex[0] && b && c > 0 && c <= 8 && g_eyeW == g_swapW && g_eyeH == g_swapH) {
        memcpy(redirected, b, c * sizeof redirected[0]);
        bool hit = false;
        // Headset mode: the game's final swapchain pass (load = LOAD, no depth) is the ImGui overlay. Draw it into its
        // own cleared texture so it can be shown as a floating panel instead of being stretched over the eye image.
        if (g_xrOk && g_xrFrameValid && g_uiTex && c == 1 && !d && redirected[0].texture == g_swapTex &&
            redirected[0].load_op == SDL_GPU_LOADOP_LOAD) {
            redirected[0].texture = g_uiTex;
            redirected[0].load_op = SDL_GPU_LOADOP_CLEAR;
            redirected[0].clear_color.r = redirected[0].clear_color.g = redirected[0].clear_color.b = 0.0f;
            redirected[0].clear_color.a = 0.0f;
            redirected[0].cycle = false;
            hit = true;
            uiRedirect = true;
        } else {
            for (Uint32 i = 0; i < c; i++) {
                if (redirected[i].texture == g_swapTex) {
                    redirected[i].texture = g_eyeTex[g_eye];
                    hit = true;
                }
            }
        }
        if (hit) {
            use = redirected;
        }
    }
    SDL_GPURenderPass *p = g_real.SDL_BeginGPURenderPass(a, use, c, d);
    Lock const l;
    if (uiRedirect) {
        g_uiPassesThisFrame++;
        g_uiPassPtr = p;
        g_hudN = 0;
        g_uiScis = SDL_Rect{0, 0, static_cast<int>(g_swapW), static_cast<int>(g_swapH)};
    } else if (observeOnly() && b && c == 1 && !d && b[0].texture == g_swapTex &&
               b[0].load_op ==
                   SDL_GPU_LOADOP_LOAD) {  // flat edition: watch the HUD (vehicle panel), leave it on screen
        g_uiPassPtr = p;
        g_hudN = 0;
        g_uiScis = SDL_Rect{0, 0, static_cast<int>(g_swapW), static_cast<int>(g_swapH)};
    }
    PassRec rec;
    rec.cmd = a;
    rec.index = static_cast<int>(g_passes.size());
    rec.ncolor = c;
    if (c > 0 && b) {
        rec.swapTarget = (b[0].texture == g_swapTex);
        rec.loadOp = static_cast<int>(b[0].load_op);
        auto const it = g_tex.find(b[0].texture);
        if (it != g_tex.end()) {
            rec.w = it->second.w;
            rec.h = it->second.h;
            rec.fmt = it->second.fmt;
        } else if (rec.swapTarget) {
            rec.w = g_swapW;
            rec.h = g_swapH;
        }
    }
    if (d) {
        rec.hasDepth = true;
        auto const it = g_tex.find(d->texture);
        if (it != g_tex.end()) {
            rec.depthFmt = it->second.fmt;
        }
    }
    g_passes.push_back(rec);
    g_passByPtr[p] = rec.index;
    g_cmd[a].curPass = rec.index;
    g_cmd[a].pipeline = nullptr;
    g_cmd[a].recIdx = -1;
    g_fpSkip = false;
    if (g_dual && p && b && c <= 8 && !uiRedirect && !rec.swapTarget && passIsSceneSized(rec)) {
        RecPass rp;
        rp.ncol = c;
        memcpy(rp.col, b, c * sizeof(SDL_GPUColorTargetInfo));
        if (d) {
            rp.hasDepth = true;
            rp.ds = *d;
        }
        CmdState &cs = g_cmd[a];
        for (int st = 0; st < 2; st++) {  // uniform state the pass starts with
            for (int sl = 0; sl < 4; sl++) {
                if (!cs.last[st][sl].empty()) {
                    RecOp &o = recOp(rp, (st != 0) ? OP_PUSH_F : OP_PUSH_V);
                    o.a = sl;
                    o.n = static_cast<uint32_t>(cs.last[st][sl].size());
                    o.off = arenaPut(rp, cs.last[st][sl].data(), o.n);
                }
            }
        }
        g_replay.push_back(std::move(rp));
        g_recByPass[p] = static_cast<int>(g_replay.size()) - 1;
        cs.recIdx = static_cast<int>(g_replay.size()) - 1;
    }
    if (p && vrsActive() && !g_flat && !uiRedirect && !rec.swapTarget && rec.hasDepth && passIsSceneSized(rec) &&
        vrxr::vrsImage(g_eye & 1) && (g_vrsSet(a, vrxr::vrsImage(g_eye & 1)) != 0)) {
        g_vrsPass[p] = a;
    }
    if (traceOn()) {
        tracef("BEGIN_PASS %d cmd=%p color0=%ux%u fmt=%d%s ncolor=%u load=%d depth=%d", rec.index,
               reinterpret_cast<void *>(a), rec.w, rec.h, rec.fmt, rec.swapTarget ? " [SWAPCHAIN]" : "", c, rec.loadOp,
               static_cast<int>(rec.hasDepth));
    }
    return p;
}

static void SDLCALL H_SDL_EndGPURenderPass(SDL_GPURenderPass *a) {
    int ridx = -1;
    void *rcmd = nullptr;
    if (g_collect || g_dual) {
        Lock const l;
        if (traceOn()) {
            tracef("END_PASS");
        }
        if (g_dual) {
            auto const it = g_recByPass.find(a);
            if (it != g_recByPass.end()) {
                ridx = it->second;
                g_recByPass.erase(it);
                if (g_recPassPtr == a) {
                    g_recPassPtr = nullptr;
                    g_recIdx = -1;
                }
                auto const pi = g_passByPtr.find(a);
                if (pi != g_passByPtr.end() && pi->second < static_cast<int>(g_passes.size())) {
                    rcmd = g_passes[pi->second].cmd;
                    g_cmd[rcmd].recIdx = -1;
                }
            }
        }
    }
    g_real.SDL_EndGPURenderPass(a);
    if (!g_vrsPass.empty()) {
        SDL_GPUCommandBuffer *vc = nullptr;
        {
            Lock const l;
            auto const vi = g_vrsPass.find(a);
            if (vi != g_vrsPass.end()) {
                vc = vi->second;
                g_vrsPass.erase(vi);
            }
        }
        if (vc && g_vrsSet) {
            g_vrsSet(vc, nullptr);
        }
    }
    if (ridx >= 0 && rcmd) {
        Lock const l;
        if (ridx < static_cast<int>(g_replay.size())) {
            const double t0 = qpcNow();
            replayOne(static_cast<SDL_GPUCommandBuffer *>(rcmd), g_replay[ridx]);
            g_tfRep += qpcToMs(qpcNow() - t0);
        }
    }
}

static SDL_GPUShader *SDLCALL H_SDL_CreateGPUShader(SDL_GPUDevice *dev, const SDL_GPUShaderCreateInfo *ci) {
    SDL_GPUShader *sh = g_real.SDL_CreateGPUShader(dev, ci);
    if (!sh || !ci || ci->stage != SDL_GPU_SHADERSTAGE_FRAGMENT || !ci->code || ci->code_size == 0) {
        return sh;
    }
    static const char *kWater[] = {"water_fs", "water_patch_fs", "water_flow_fs", "water_patch_culvert_fs"};
    static std::vector<unsigned char> files[4];
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        char dir[MAX_PATH];
        GetModuleFileNameA(nullptr, dir, MAX_PATH);
        if (char *sl = strrchr(dir, '\\')) {
            sl[1] = 0;
        }
        for (int i = 0; i < 4; i++) {
            char path[MAX_PATH + 64];
            snprintf(path, sizeof path, "%sshaders\\%s.dxil", dir, kWater[i]);
            if (FILE *fp = fopen(path, "rb")) {
                fseek(fp, 0, SEEK_END);
                const long n = ftell(fp);
                fseek(fp, 0, SEEK_SET);
                if (n > 0 && n < (1 << 24)) {
                    files[i].resize(static_cast<size_t>(n));
                    if (fread(files[i].data(), 1, static_cast<size_t>(n), fp) != static_cast<size_t>(n)) {
                        files[i].clear();
                    }
                }
                fclose(fp);
            }
        }
    }
    for (int i = 0; i < 4; i++) {
        if (files[i].size() == ci->code_size && memcmp(files[i].data(), ci->code, ci->code_size) == 0) {
            Lock const l;
            g_waterFs.insert(sh);
            logf("water: shader %s recognised", kWater[i]);
            break;
        }
    }
    return sh;
}

static SDL_GPUGraphicsPipeline *SDLCALL H_SDL_CreateGPUGraphicsPipeline(SDL_GPUDevice *dev,
                                                                        const SDL_GPUGraphicsPipelineCreateInfo *ci) {
    SDL_GPUGraphicsPipeline *pl = g_real.SDL_CreateGPUGraphicsPipeline(dev, ci);
    if (pl && ci) {
        Lock const l;
        if (g_waterFs.count(ci->fragment_shader) != 0u) {
            g_waterPipe.insert(pl);
            logf("water: pipeline %p uses a water shader", reinterpret_cast<void *>(pl));
        }
    }
    return pl;
}

static void SDLCALL H_SDL_BindGPUGraphicsPipeline(SDL_GPURenderPass *a, SDL_GPUGraphicsPipeline *b) {
    if (g_collect) {
        Lock const l;
        auto const it = g_passByPtr.find(a);
        if (it != g_passByPtr.end()) {
            g_passes[it->second].pipelineBinds++;
        }
        if (traceOn()) {
            tracef("  PIPELINE %p", reinterpret_cast<void *>(b));
        }
    }
    if (g_dual) {
        Lock const l;
        if (RecPass *rp = recFor(a)) {
            recOp(*rp, OP_PIPE).p = reinterpret_cast<void *>(b);
        }
    }
    g_real.SDL_BindGPUGraphicsPipeline(a, b);
    // First person hides the character by skipping draws after its bone palette until the next draw block arrives.
    // Draws that push no draw block (water, trees, instanced parts) were skipped too when the game drew them right
    // after the character (water vanished at random). A pipeline the character has never been drawn with ends the
    // hiding.
    g_lastPipe = reinterpret_cast<void *>(b);
    if (g_fpSkip && (g_skinPipe.count(reinterpret_cast<void *>(b)) == 0u)) {
        g_fpSkip = false;
    }
    if (g_stereo &&
        (!g_waterPipe
              .empty())) {  // water: rebase the fragment camera block onto the eye while a water pipeline is bound
        Lock const l;
        auto const pit = g_passByPtr.find(a);
        if (pit != g_passByPtr.end() && pit->second < static_cast<int>(g_passes.size())) {
            SDL_GPUCommandBuffer *cmd = static_cast<SDL_GPUCommandBuffer *>(g_passes[pit->second].cmd);
            auto const cit = g_cmd.find(cmd);
            const bool w = g_waterPipe.count(b) != 0;
            const std::vector<float> &fc = g_fragCam[g_eye & 1];
            if (cit != g_cmd.end() && !fc.empty() && g_xrOk && g_xrFrameValid && (w || cit->second.waterOn)) {
                float wb[kCamMax / 4];
                if (w) {
                    waterBlock(fc.data(), fc.size(), g_eye, wb);
                } else {
                    memcpy(wb, fc.data(), fc.size() * sizeof(float));
                }
                g_real.SDL_PushGPUFragmentUniformData(cmd, 0, wb, static_cast<Uint32>(fc.size() * sizeof(float)));
            }
            if (cit != g_cmd.end()) {
                cit->second.waterOn = w && !fc.empty();
            }
        }
    }
    if (!g_waterPipe.empty()) {
        if (g_waterPipe.count(b) != 0u) {
            g_waterPass = a;
            g_fpSkip = false;  // never the character (see above)
        } else if (g_waterPass == a) {
            g_waterPass = nullptr;
        }
    }
}

static void SDLCALL H_SDL_SetGPUViewport(SDL_GPURenderPass *a, const SDL_GPUViewport *b) {
    if (g_collect) {
        Lock const l;
        auto const it = g_passByPtr.find(a);
        if (b && it != g_passByPtr.end()) {
            PassRec &p = g_passes[it->second];
            p.vp[0] = b->x;
            p.vp[1] = b->y;
            p.vp[2] = b->w;
            p.vp[3] = b->h;
            p.vpSet = true;
        }
        if (b && traceOn()) {
            tracef("  VIEWPORT x=%.1f y=%.1f w=%.1f h=%.1f z=[%.3f,%.3f]", b->x, b->y, b->w, b->h, b->min_depth,
                   b->max_depth);
        }
    }
    if (g_scaleApplied < 100 && b &&
        (g_swapW != 0u)) {  // safety net: the game ignored the reported (smaller) size -> back to 100 %
        Lock const l;
        auto const it = g_passByPtr.find(a);
        if (it != g_passByPtr.end() && it->second < static_cast<int>(g_passes.size()) &&
            g_passes[it->second].swapTarget && b->w > static_cast<float>(g_swapW) * 1.05f) {
            if (++g_scaleMiss >= 3) {
                logf(
                    "render scale: the game still renders at %.0f px wide (reported %u) - ignoring the scale, back to 100 %%",
                    b->w, static_cast<unsigned>(g_swapW));
                g_scaleApplied = 100;
                g_renderScale = 100;
                g_dynOn = false;
                g_dynCur = 0;
                g_scaleMiss = 0;
                g_panelDirty = true;
            }
        }
    }
    if (g_dual && b) {
        Lock const l;
        if (RecPass *rp = recFor(a)) {
            RecOp &o = recOp(*rp, OP_VP);
            o.off = arenaPut(*rp, b, sizeof *b);
        }
    }
    g_real.SDL_SetGPUViewport(a, b);
}
