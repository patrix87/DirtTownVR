// hooks/gpu_bindings.inl - SDL GPU hooks that pass render state through: scissor, blend and stencil, buffer, sampler
// and storage bindings. While both eyes are rendered every frame, each is also recorded for the second eye's replay.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static void SDLCALL H_SDL_SetGPUScissor(SDL_GPURenderPass *pass, const SDL_Rect *rect) {
    if (pass == g_uiPassPtr && rect) {
        g_uiScis = *rect;
    }
    if (g_dual && rect) {
        Lock const guard;
        if (RecPass *rec = recFor(pass)) {
            RecOp &recorded = recOp(*rec, OP_SCISSOR);
            recorded.off = arenaPut(*rec, rect, sizeof *rect);
        }
    }
    g_real.SDL_SetGPUScissor(pass, rect);
}

static void SDLCALL H_SDL_SetGPUBlendConstants(SDL_GPURenderPass *pass, SDL_FColor color) {
    if (g_dual) {
        Lock const guard;
        if (RecPass *rec = recFor(pass)) {
            RecOp &recorded = recOp(*rec, OP_BLEND);
            recorded.off = arenaPut(*rec, &color, sizeof color);
        }
    }
    g_real.SDL_SetGPUBlendConstants(pass, color);
}

static void SDLCALL H_SDL_SetGPUStencilReference(SDL_GPURenderPass *pass, Uint8 reference) {
    if (g_dual) {
        Lock const guard;
        if (RecPass *rec = recFor(pass)) {
            recOp(*rec, OP_STENCIL).a = reference;
        }
    }
    g_real.SDL_SetGPUStencilReference(pass, reference);
}

static void SDLCALL H_SDL_BindGPUVertexBuffers(SDL_GPURenderPass *pass, Uint32 first,
                                               const SDL_GPUBufferBinding *bindings, Uint32 count) {
    recArr(pass, OP_VBUF, first, static_cast<const void *>(bindings), count, sizeof *bindings);
    g_real.SDL_BindGPUVertexBuffers(pass, first, bindings, count);
}

static void SDLCALL H_SDL_BindGPUIndexBuffer(SDL_GPURenderPass *pass, const SDL_GPUBufferBinding *binding,
                                             SDL_GPUIndexElementSize elementSize) {
    if (g_dual && binding) {
        Lock const guard;
        if (RecPass *rec = recFor(pass)) {
            RecOp &recorded = recOp(*rec, OP_IBUF);
            recorded.a = static_cast<uint32_t>(elementSize);
            recorded.off = arenaPut(*rec, binding, sizeof *binding);
        }
    }
    g_real.SDL_BindGPUIndexBuffer(pass, binding, elementSize);
}

static void SDLCALL H_SDL_BindGPUVertexSamplers(SDL_GPURenderPass *pass, Uint32 first,
                                                const SDL_GPUTextureSamplerBinding *bindings, Uint32 count) {
    recArr(pass, OP_SAMP_V, first, static_cast<const void *>(bindings), count, sizeof *bindings);
    g_real.SDL_BindGPUVertexSamplers(pass, first, bindings, count);
}

static void SDLCALL H_SDL_BindGPUFragmentSamplers(SDL_GPURenderPass *pass, Uint32 first,
                                                  const SDL_GPUTextureSamplerBinding *bindings, Uint32 count) {
    recArr(pass, OP_SAMP_F, first, static_cast<const void *>(bindings), count, sizeof *bindings);
    g_real.SDL_BindGPUFragmentSamplers(pass, first, bindings, count);
}

static void SDLCALL H_SDL_BindGPUVertexStorageTextures(SDL_GPURenderPass *pass, Uint32 first,
                                                       SDL_GPUTexture *const *textures, Uint32 count) {
    recArr(pass, OP_STEX_V, first, static_cast<const void *>(textures), count, sizeof *textures);
    g_real.SDL_BindGPUVertexStorageTextures(pass, first, textures, count);
}

static void SDLCALL H_SDL_BindGPUFragmentStorageTextures(SDL_GPURenderPass *pass, Uint32 first,
                                                         SDL_GPUTexture *const *textures, Uint32 count) {
    recArr(pass, OP_STEX_F, first, static_cast<const void *>(textures), count, sizeof *textures);
    g_real.SDL_BindGPUFragmentStorageTextures(pass, first, textures, count);
}

static void SDLCALL H_SDL_BindGPUVertexStorageBuffers(SDL_GPURenderPass *pass, Uint32 first,
                                                      SDL_GPUBuffer *const *buffers, Uint32 count) {
    recArr(pass, OP_SBUF_V, first, static_cast<const void *>(buffers), count, sizeof *buffers);
    if (first == 0 && count > 0 && buffers) {
        Lock const guard;
        g_lastVsb = buffers[0];
    }
    g_real.SDL_BindGPUVertexStorageBuffers(pass, first, buffers, count);
}
