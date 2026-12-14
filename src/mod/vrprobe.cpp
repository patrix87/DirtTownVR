// vrprobe.cpp - Dirt Town VR, stage 1: SDL3 dynapi probe shim.
//
// dirttown.exe statically links SDL3 with SDL's "dynapi" enabled. Setting
//   SDL3_DYNAMIC_API=<path>\vrprobe.dll
// makes the game call our SDL_DYNAPI_entry() to fill its SDL function table.
// We let a stock SDL3_real.dll fill the table, then wrap the GPU calls we care
// about. Nothing is injected and the game binary is not modified.
//
// This stage does NOT render VR. It records what the engine does each frame
// (render passes, targets, pipelines, uniform pushes, camera-looking matrices)
// so stage 2 (stereo re-render + OpenXR) can be written against real data.
//
// Output (next to the DLL): vrprobe.log, and vrprobe_frame_N.txt when F9 is hit.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <objidl.h>
#include <gdiplus.h>
#include <pdh.h>
#include <pdhmsg.h>
#pragma comment(lib, "pdh.lib")
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>
#include <SDL3/SDL_gpu.h>
// Platform-specific types that SDL_dynapi_procs.h refers to (from the SDL source tree).
#include "core/SDL_core_unsupported.h"
#include "video/SDL_video_unsupported.h"
#include "dynapi/SDL_dynapi_unsupported.h"

#include "vrxr.h"
#include "music.h"
#include "gamecam.h"
#include "gamedata.h"
#include "../common/keys.h"
#include "mathutil.h"
#include "history.h"
#include "camera_block.h"
#include "projection.h"
#include "simhub_packet.h"
#include <shlobj.h>

#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <memory>
#include <mutex>
#include <atomic>
#include <vector>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>

using namespace dtvr;

// The mod is one translation unit. The files below are its sections in their original order: they share the state
// and helpers declared before them, so they are included here rather than compiled on their own.
#include "core/jump_table.inl"
#include "core/log.inl"
#include "core/frame_state.inl"
#include "diagnostics/frame_trace.inl"
#include "headset/xr_state.inl"
#include "core/settings_state.inl"
#include "core/settings_io.inl"
#include "cockpit/cab_tracking.inl"
#include "cockpit/cab_parts.inl"
#include "cockpit/cab_lock_in.inl"
#include "cockpit/cab_lock.inl"
#include "render/camera_setup.inl"
#include "render/water.inl"
#include "render/camera_frame.inl"
#include "render/camera_cab.inl"
#include "render/camera_patch.inl"
#include "render/draw_blocks.inl"
#include "render/stereo_replay.inl"
#include "ui/panel_state.inl"
#include "ui/panel_items.inl"
#include "ui/panel_adjust.inl"
#include "ui/loading_screen.inl"
#include "ui/options_panel.inl"
#include "ui/perf_overlay.inl"
#include "ui/music_card.inl"
#include "ui/panel_input.inl"
#include "input/controllers.inl"
#include "core/frame_end.inl"
#include "telemetry/simhub.inl"
#include "telemetry/ffb_devices.inl"
#include "telemetry/force_feedback.inl"
#include "cockpit/head_coupling.inl"
#include "headset/xr_frame_start.inl"
#include "ui/music_cab.inl"
#include "headset/xr_frame_end.inl"
#include "render/foveation.inl"
#include "render/capture.inl"
#include "diagnostics/elevation.inl"
#include "headset/xr_setup.inl"
#include "diagnostics/frame_timing.inl"
#include "core/frame_flow.inl"
#include "hooks/gpu.inl"
#include "hooks/gpu_frame_start.inl"
#include "hooks/gpu_bindings.inl"
#include "diagnostics/tool_probe.inl"
#include "hooks/draw_submit.inl"
#include "hooks/game_clock.inl"
#include "hooks/gamepad.inl"
#include "hooks/ffb_diagnostics.inl"
#include "hooks/input.inl"
#include "hooks/render_path_diagnostics.inl"

// ---------------------------------------------------------------------------
// Entry point called by the game's statically linked SDL
// ---------------------------------------------------------------------------
typedef Sint32(SDLCALL *EntryFn)(Uint32, void *, Uint32);

#define HOOK(fn)                                                                                                       \
    do {                                                                                                               \
        if (offsetof(JumpTable, fn) + sizeof(void *) <= tablesize) {                                                   \
            g_real.fn = t->fn;                                                                                         \
            t->fn = H_##fn;                                                                                            \
            hooked++;                                                                                                  \
        } else {                                                                                                       \
            logf("skip hook %s: not in game's SDL table (game SDL is older)", #fn);                                    \
        }                                                                                                              \
    } while (0)

extern "C" __declspec(dllexport) Sint32 SDLCALL SDL_DYNAPI_entry(Uint32 apiver, void *table, Uint32 tablesize) {
    // The real SDL3 must not try to load this shim again through the env var.
    SetEnvironmentVariableA("SDL3_DYNAMIC_API", nullptr);

    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&SDL_DYNAPI_entry, &self);
    GetModuleFileNameA(self, g_dir, MAX_PATH);
    char *slash = strrchr(g_dir, '\\');
    if (slash) {
        slash[1] = 0;
    }

    char logPath[MAX_PATH + 32];
    snprintf(logPath, sizeof logPath, "%svrprobe.log", g_dir);
    g_log = fopen(logPath, "w");
    logf("vrprobe " VR_VERSION " (built %s %s)", __DATE__, __TIME__);
    logf("vrprobe starting. apiver=%u tablesize=%u (our table=%zu)", apiver, tablesize, sizeof(JumpTable));
    {  // v0.9.90: older versions wrote steam_appid.txt next to the exe so the game would not restart through Steam
       // without the mod.
        // With that file the game takes itself for a developer build and keeps its saves in <game>\out\home instead of
        // %APPDATA%\Dirt Town: players' saves seemed gone. Remove our file (marked by vrprobe_appid.created) and say
        // so; the launcher now starts the game with SteamAppId / SteamGameId set instead, as Steam does.
        char exeDir[MAX_PATH];
        GetModuleFileNameA(nullptr, exeDir, MAX_PATH);
        char *es = strrchr(exeDir, '\\');
        if (es) {
            es[1] = 0;
        }
        char idPath[MAX_PATH + 32];
        char mk[MAX_PATH + 32];
        snprintf(idPath, sizeof idPath, "%ssteam_appid.txt", exeDir);
        snprintf(mk, sizeof mk, "%svrprobe_appid.created", exeDir);
        // Nothing is moved or deleted here: the game may already have picked its save folder for this run, and saves
        // made now would be left behind. The launcher does it (INSTALL AND UPDATE / LAUNCH) while the game is closed.
        if (GetFileAttributesA(mk) != INVALID_FILE_ATTRIBUTES) {
            logf(
                "steam: WARNING: the steam_appid.txt an older version of the mod wrote is still here, so the game keeps its saves in out\\home "
                "instead of %%APPDATA%%\\Dirt Town. Close the game and press INSTALL AND UPDATE in the launcher to move them back.");
        }
        const char *envId = getenv("SteamAppId");
        logf("steam: SteamAppId %s, steam_appid.txt %s", envId && (envId[0] != 0) ? envId : "not set",
             GetFileAttributesA(idPath) != INVALID_FILE_ATTRIBUTES ? "present (the game keeps its saves in out\\home)"
                                                                   : "absent");
    }

    {
        const char *fo = getenv("DTVR_FLAT");
        g_flatOnly = (fo != nullptr) && fo[0] == '1';
        SetEnvironmentVariableA("DTVR_FLAT", nullptr);
    }
    loadSettings();
    if (g_flatOnly) {
        g_stereo = false;
        g_fpOn = false;
        g_mouseBlock = false;
        g_cockpitMouseLock = false;
        if (g_posLock <= 0) {
            g_posLock = 100;  // the cab part tracking feeds the SimHub output
        }
        for (int i = 0; i < 2;
             i++) {  // a still "headset" at the game camera: the shared VR code then reads the game as it is
            XrEyeData &x = g_xe[i];
            memset(&x, 0, sizeof x);
            x.Q[0] = x.Q[4] = x.Q[8] = 1.0f;
            x.tanH = x.tanV = 1.0f;
            x.tL = -1.0f;
            x.tR = 1.0f;
            x.tU = 1.0f;
            x.tD = -1.0f;
        }
        logf(
            "flat edition: no VR. The game draws as it is; the mod reads the vehicle for SimHub (%s) and force feedback (%s). "
            "Changes to vrprobe.ini (the launcher) apply while the game runs.",
            g_simOn ? "on" : "off", g_ffbOn ? "on" : "off");
    }
    logf("settings: diagnostics %s", g_diag ? "on (CSV traces, frame reports)" : "off");
    logf("settings: recenter key=%s panel key=%s pitch_offset=%.0f height=%.2f cursor=%d mirror=%d",
         vkToText(g_keyRecenter).c_str(), vkToText(g_keyPanel).c_str(), g_pitchOff, g_heightOff, g_cursorMode,
         g_mirror);

    InitializeCriticalSection(&g_simCs);
    g_simCsInit = true;
    memset(&g_simSh, 0, sizeof g_simSh);
    simRegister();
    CreateThread(nullptr, 0, simThread, nullptr, 0, nullptr);
    CreateThread(nullptr, 0, ffbThread, nullptr, 0, nullptr);

    char realPath[MAX_PATH + 32];
    snprintf(realPath, sizeof realPath, "%sSDL3_real.dll", g_dir);
    HMODULE real = LoadLibraryA(realPath);
    if (!real) {
        logf("FAILED to load %s (error %lu)", realPath, GetLastError());
        return -1;
    }
    g_realMod = real;
    {
        char dllPath[MAX_PATH] = {0};
        GetModuleFileNameA(real, dllPath, MAX_PATH);
        WIN32_FILE_ATTRIBUTE_DATA fad;
        SYSTEMTIME st;
        if ((GetFileAttributesExA(dllPath, GetFileExInfoStandard, &fad) != 0) &&
            (FileTimeToSystemTime(&fad.ftLastWriteTime, &st) != 0)) {
            logf("loaded %s (%lu bytes, modified %04d-%02d-%02d %02d:%02d UTC)", dllPath,
                 (unsigned long)fad.nFileSizeLow, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
        } else {
            logf("loaded %s", dllPath);
        }
    }
    EntryFn realEntry = (EntryFn)GetProcAddress(real, "SDL_DYNAPI_entry");
    if (!realEntry) {
        logf("SDL3_real.dll has no SDL_DYNAPI_entry");
        return -1;
    }

    Sint32 const rc = realEntry(apiver, table, tablesize);
    if (rc < 0) {
        logf("real SDL_DYNAPI_entry refused (rc=%d). Game's SDL is newer than SDL3_real.dll or API version differs.",
             rc);
        return rc;
    }

    JumpTable *t = (JumpTable *)table;
    memcpy(&g_real, table, tablesize < sizeof(JumpTable) ? tablesize : sizeof(JumpTable));
    int hooked = 0;
    HOOK(SDL_CreateWindow);
    HOOK(SDL_MapGPUTransferBuffer);
    HOOK(SDL_UnmapGPUTransferBuffer);
    HOOK(SDL_UploadToGPUBuffer);
    HOOK(SDL_CreateGPUComputePipeline);
    HOOK(SDL_BeginGPUComputePass);
    HOOK(SDL_BindGPUComputePipeline);
    HOOK(SDL_DownloadFromGPUBuffer);
    HOOK(SDL_CreateWindowWithProperties);
    HOOK(SDL_GL_SetAttribute);
    HOOK(SDL_GL_CreateContext);
    HOOK(SDL_GL_GetProcAddress);
    HOOK(SDL_GL_SwapWindow);
    HOOK(SDL_CreateRenderer);
    HOOK(SDL_CreateRendererWithProperties);
    HOOK(SDL_RenderPresent);
    HOOK(SDL_Vulkan_CreateSurface);
    HOOK(SDL_CreateGPUDevice);
    HOOK(SDL_CreateGPUDeviceWithProperties);
    HOOK(SDL_CreateGPUTexture);
    HOOK(SDL_ReleaseGPUTexture);
    HOOK(SDL_AcquireGPUCommandBuffer);
    HOOK(SDL_AcquireGPUSwapchainTexture);
    HOOK(SDL_WaitAndAcquireGPUSwapchainTexture);
    HOOK(SDL_BeginGPURenderPass);
    HOOK(SDL_EndGPURenderPass);
    HOOK(SDL_BindGPUGraphicsPipeline);
    HOOK(SDL_CreateGPUShader);
    HOOK(SDL_CreateGPUGraphicsPipeline);
    HOOK(SDL_SetGPUViewport);
    HOOK(SDL_GetWindowSizeInPixels);
    HOOK(SDL_OpenGamepad);
    HOOK(SDL_GetTicksNS);
    HOOK(SDL_GetTicks);
    HOOK(SDL_GetPerformanceCounter);
    HOOK(SDL_OpenJoystick);
    HOOK(SDL_GetJoystickAxis);
    HOOK(SDL_RumbleJoystick);
    HOOK(SDL_RumbleGamepad);
    HOOK(SDL_OpenHaptic);
    HOOK(SDL_OpenHapticFromJoystick);
    HOOK(SDL_CreateHapticEffect);
    HOOK(SDL_UpdateHapticEffect);
    HOOK(SDL_RunHapticEffect);
    HOOK(SDL_PlayHapticRumble);
    HOOK(SDL_SetHapticGain);
    HOOK(SDL_GetGamepadAxis);
    HOOK(SDL_GetGamepadButton);
    HOOK(SDL_DrawGPUPrimitives);
    HOOK(SDL_DrawGPUIndexedPrimitives);
    HOOK(SDL_DrawGPUPrimitivesIndirect);
    HOOK(SDL_DrawGPUIndexedPrimitivesIndirect);
    HOOK(SDL_PushGPUVertexUniformData);
    HOOK(SDL_PushGPUFragmentUniformData);
    HOOK(SDL_BlitGPUTexture);
    HOOK(SDL_SubmitGPUCommandBuffer);
    HOOK(SDL_SubmitGPUCommandBufferAndAcquireFence);
    HOOK(SDL_CancelGPUCommandBuffer);
    HOOK(SDL_SetGPUSwapchainParameters);
    HOOK(SDL_PollEvent);
    HOOK(SDL_GetRelativeMouseState);
    HOOK(SDL_GetMouseState);
    HOOK(SDL_SetGPUScissor);
    HOOK(SDL_SetGPUBlendConstants);
    HOOK(SDL_SetGPUStencilReference);
    HOOK(SDL_BindGPUVertexBuffers);
    HOOK(SDL_BindGPUIndexBuffer);
    HOOK(SDL_BindGPUVertexSamplers);
    HOOK(SDL_BindGPUFragmentSamplers);
    HOOK(SDL_BindGPUVertexStorageTextures);
    HOOK(SDL_BindGPUFragmentStorageTextures);
    HOOK(SDL_BindGPUVertexStorageBuffers);
    HOOK(SDL_BindGPUFragmentStorageBuffers);

    int const ver = g_real.SDL_GetVersion ? g_real.SDL_GetVersion() : 0;
    logf(
        "SDL3_real.dll version %d.%d.%d, %d hooks installed. F9 = trace one frame, F10 = VR / flat on the monitor, F11 = swap eyes, recenter and VR menu keys: see vrprobe.ini or the launcher, F5/F6 = UI panel smaller/larger, PgUp/PgDn = IPD preview / headset world scale.",
        ver / 1000000, (ver / 1000) % 1000, ver % 1000, hooked);
    gamedata::setLogger(xrLogSink);
    gamedata::holdSeatsStill();  // before the game loads its vehicles
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}
