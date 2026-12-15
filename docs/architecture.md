# Dirt Town VR: how the code works

This is a map of the source for contributors. The player documentation is in `README.md`, and the full version history
is in `CHANGELOG.md`.

## The pieces

The repository builds four things. Each part has its own folder under `src`, and `src/xr`, `src/music`, `src/gamecam`
and `src/gamedata` are static libraries linked into the mod:

| Output | Source | What it is |
| --- | --- | --- |
| `mod\vrprobe.dll` | `src/mod`, `src/xr`, `src/music`, `src/gamecam`, `src/gamedata` | The mod. The game loads it in place of SDL. |
| `mod\SDL3_real.dll` | SDL 3.4.0 (fetched), plus a small patch from `CMakeLists.txt` | The real SDL, which the mod forwards to. |
| `DirtTown vr launcher.exe` | `src/launcher` | The installer and launcher for VR. |
| `DirtTown SimHub FFB.exe` | the same `src/launcher`, built with `DT_FLAT=1` | The launcher and settings window for the flat (no headset) edition. |

`mod\openvr_api.dll` (copied from the OpenVR SDK) and the `simhub\` folder (SimHub game definition) ship next to
`vrprobe.dll`.

## How the mod gets into the game

`dirttown.exe` links SDL3 statically, with SDL's *dynamic API* left on. When the environment variable `SDL3_DYNAMIC_API`
names a DLL, SDL calls that DLL's `SDL_DYNAPI_entry` to fill the game's table of SDL functions. The launcher sets the
variable and starts the game. Nothing is injected and no game file is changed.

`SDL_DYNAPI_entry` (end of `src/mod/vrprobe.cpp`):

1. Loads `SDL3_real.dll` from the mod's folder and lets it fill the table.
2. Keeps a copy of the real function pointers in `g_real`, a struct generated from SDL's own `SDL_dynapi_procs.h`
   X-macro list, so its layout always matches the SDL version being built.
3. Replaces 73 entries with the mod's `H_SDL_*` functions (the `HOOK(...)` list).
4. Reads `vrprobe.ini`, then starts the SimHub and force-feedback threads.

`SDL3_real.dll` must be the same or a newer SDL version than the one inside `dirttown.exe`. `CMakeLists.txt` appends
four exported functions to SDL's D3D12 backend: `SDLVR_D3D12_GetDevice`, `GetQueue`, `GetTextureResource` and
`SetShadingRateImage`. They give the mod the raw D3D12 objects behind SDL_GPU, which OpenXR and variable rate shading
need.

## One game frame

The game renders with SDL_GPU on Direct3D 12. The mod follows its calls:

1. **Swapchain acquire** (`H_SDL_AcquireGPUSwapchainTexture`). The command buffer that took the swapchain is marked as
   the frame's last one. With a render scale set, the game is told the swapchain has a different size.
2. **Render passes** (`H_SDL_BeginGPURenderPass`). Passes that target the swapchain are redirected to the current eye's
   texture (`g_eyeTex[eye]`). The game's last pass, its ImGui interface, is redirected to `g_uiTex` (transparent) so it
   can be shown as a floating panel.
3. **Uniform pushes** (`H_SDL_PushGPUVertexUniformData` / `Fragment`, then `maybePatch`). The game's scene-constants
   block (1744 bytes in the demo, 2128 in the full game) is recognised by its layout (`isCameraBlock`).
   `patchCameraBlockXR` then rebuilds its view and projection from the headset pose. The same function applies the head
   coupling, the cockpit position and rotation lock, first person, and the level view. Per-draw blocks are patched to
   match (`patchDrawBlockXR`, `patchPartBlockXR`).
4. **Both eyes every frame** (the "record / replay" section). Scene-sized passes are recorded: every state and draw
   call, deep-copied. At submit they are replayed into the other eye's texture with that eye's camera block
   (`replayOne`). With this off, the eyes alternate between frames.
5. **Submit** (`H_SDL_SubmitGPUCommandBuffer`, then `onFrameSubmitted`). When the swapchain command buffer is submitted,
   `xrFrameEnd` sends both eye images and all layers to the headset (`vrxr::endFrame`). Then `endFrame` does the
   per-frame bookkeeping and `xrFrameStart` waits for the headset's next frame (`vrxr::beginFrame`). It also reads the
   new head pose (`updateXrEyeData`), tracks the cab (`labFrame`), and runs the head coupling (`coupleStep`) and the
   controllers.

The headset therefore paces the game. `xrWaitFrame` blocks inside the game's submit call.

### Camera and coordinate conventions

- OpenXR LOCAL space: x right, y up, -z forward, metres. `vrxr::Eye` holds each eye's pose and FOV tangents.
- `g_qref` / `g_pref`: the recentred head reference. `XrEyeData::Q` / `ev`: each eye's rotation and position relative to
  it (`ev` scaled by world scale).
- Rendering uses a symmetric frustum per eye (`tanH` / `tanV`, the larger tangent of each side). With "Match headset
  projection" on (`match_headset_fov`), it uses the runtime's asymmetric tangents instead (`frustumParams`).
- Above 100 % render scale, OpenXR gets each eye image shrunk to the 100 % size by the mod (`downscaleEye`, setting
  `aa_downscale`): a Mitchell filter in linear light, sharper than the runtime's own sampling. If the passes cannot
  start, the image is copied as it is.
- The game culls with its own camera. With direct control (`src/gamecam`) the game's renderer gets a copy of it that
  points where the headset looks, with a wide enough FOV. Without it (the camera was not found), the *head-coupled
  camera* (`coupleStep`) feeds small mouse movements into the game
  (`H_SDL_GetRelativeMouseState`, `H_SDL_PollEvent`) so the game camera follows the head and culls what you see. That
  injected turn is then removed again from the view.
- Matrices in the mod are row-major 3x3 (`m3mul`, `m3tr`). Quaternions are x, y, z, w.

### Cockpit lock ("lab" code)

The game draws vehicle parts as rigid instances. `labSample`, `partFeed` and `labFrame` find the rigid draws near the
camera, group the ones that move together (`CabMember`, the "cab"), and solve the cab's pose every frame
(`cabNowSolve`). It runs in the cockpit camera mode (`cameraMode`: the game's 0.05 m near plane, kept while the
reference part stays within reach of the camera). The cockpit position lock pins the eye to the cab. The rotation lock
takes the view rotation from the cab. The level view (`cab_level_view`) keeps only the game camera's heading and levels
the view against the cab's own up axis, so the view still tilts with the vehicle.

## Threads

| Thread | Started in | Does |
| --- | --- | --- |
| Game thread | the game | All SDL hooks, the camera patching, and the OpenXR frame calls. Most of the mod's state is guarded by one `SRWLOCK` (`Lock`). |
| `simThread` | `SDL_DYNAPI_entry` | Sends SimHub UDP packets at about 100 Hz from `SimShared`. |
| `ffbThread` | `SDL_DYNAPI_entry` | Runs the force-feedback effects on the wheel and joystick (SDL haptic). |
| `hudLoadThread` | `xrFrameEnd` | Draws the performance overlay image (GDI+). |
| `musThread` | `xrFrameEnd` | Draws the music popup card (GDI+). |
| Loading watchdog | `src/xr/loading_screen.cpp` `wdStart` | Keeps the headset fed with a loading panel when the game stops submitting frames. |
| Music player and radio | `src/music` | Decoding (Media Foundation), output (XAudio2), and HTTP streams (WinHTTP). |

## Source map

### `src/mod`: the mod

`vrprobe.cpp` is the only file compiled for the mod. It holds the includes and `SDL_DYNAPI_entry`, and includes the
section files below in this order, as one translation unit. The sections share about 560 file-level `g_*` variables and
many helpers declared in earlier sections, so a section file only compiles in its place in that list (an IDE opening one
on its own will report errors). Turning sections into separately compiled modules with their own interfaces is the next
step of the cleanup.

| Folder | Files (`.inl`) | What |
| --- | --- | --- |
| `core/` | `jump_table`, `log`, `frame_state` | the SDL function table (`g_real`), the lock and log, per-frame pass state |
| `core/` | `settings_state`, `settings_io` | every setting and feature's state; `vrprobe.ini` read and write |
| `core/` | `frame_end`, `frame_flow` | vehicle detection from the HUD, `endFrame`; flat mode, `onFrameSubmitted` |
| `headset/` | `xr_state`, `xr_frame_start`, `xr_frame_end`, `xr_setup` | per-eye data, head pose at frame start, submitting layers, headset start, present mode, dynamic resolution |
| `render/` | `camera_setup`, `water`, `camera_frame`, `camera_cab`, `camera_patch` | eye textures, the water fix, per-frame detection (game steps, vehicle), the cab pose and locks in the camera, the camera block patch (`patchCameraBlockXR`) |
| `render/` | `draw_blocks` | per-draw and vehicle part blocks |
| `render/` | `stereo_replay`, `foveation`, `capture` | both eyes every frame, first-person hiding, side-by-side mirror; gaze and VRS; image dump and screenshots |
| `cockpit/` | `cab_tracking`, `cab_parts`, `cab_lock_in`, `cab_lock` | lock candidates and third person tracking; tracking the cab from its parts; finding it; `labFrame` and the camera-in-cab calibration |
| `cockpit/` | `head_coupling` | the head-coupled camera (`coupleStep`) |
| `ui/` | `panel_state`, `panel_items`, `panel_adjust`, `loading_screen`, `options_panel` | the VR menu: tabs and rows, row text, changing values, the loading screen image, drawing the menu |
| `ui/` | `perf_overlay`, `music_card`, `panel_input`, `music_cab` | the performance overlay, the music card, the menu's keys, the music card's place in the cab |
| `input/` | `controllers` | gamepad gestures, joystick and button bindings, menu cursor |
| `telemetry/` | `simhub`, `ffb_devices`, `force_feedback` | SimHub motion output; force feedback devices and effects, and its thread |
| `hooks/` | `gpu`, `gpu_frame_start`, `gpu_bindings`, `draw_submit`, `game_clock`, `gamepad`, `ffb_diagnostics`, `input`, `render_path_diagnostics` | the `H_SDL_*` functions that replace SDL's |
| `diagnostics/` | `frame_trace`, `elevation`, `frame_timing`, `tool_probe` | one-frame trace (F9), administrator checks, frame timing, tool probe |

The pure helpers (maths, camera block, projection, SimHub packet) are headers in `src/mod`, see "Shared and pure code"
below.

### `src/xr`: the headset backend

A small C-style interface, `vrxr.h` (`namespace vrxr`), over OpenXR with D3D12 and an optional OpenVR backend
(`backend_openvr=1`, `openvr_api.dll` delay-loaded). Each file is compiled on its own. The state and helpers that the
files share are declared in `xr_internal.h`, which is not part of the public interface; anything used by one file only
stays `static` in that file.

| File | What |
| --- | --- |
| `vrxr.cpp` | backend choice, logging, the shared state, the small public getters |
| `openxr/openxr_session.cpp` | `init()` for both backends, OpenXR instance and session, event polling, `beginFrame()` |
| `openxr/openxr_swapchain.cpp` | swapchains, the D3D12 copy command list, image uploads, quad layer setup |
| `openxr/openxr_end_frame.cpp` | `endFrame()`: eye images and the overlay layers (UI, panel, HUD, music, foveation debug, vignette) |
| `openxr/openxr_downscale.cpp` | eye images above 100 % render scale shrunk to the 100 % size (Mitchell filter, two compute passes) |
| `openxr/openxr_cursor.cpp` | the mouse cursor image |
| `openxr/openxr_gaze.cpp` | eye gaze (`XR_EXT_eye_gaze_interaction`) |
| `openvr/openvr_session.cpp` | OpenVR state, start-up, per-frame pose wait |
| `openvr/openvr_overlays.cpp` | eye textures, `IVROverlay` overlays, the vignette |
| `openvr/openvr_end_frame.cpp` | frame submission and the loading-screen frame |
| `vrs.cpp` | variable-rate-shading images (foveation) |
| `gpu_timing.cpp` | GPU frame timing from D3D12 timestamps |
| `loading_screen.cpp` | the watchdog that keeps the headset alive while the game is not rendering |
| `diagnostics.cpp` | hardware and API layer summary in the log |

### `src/music`: the music player

Local files and internet radio behind `music.h` (`namespace music`). Commands go through a queue to the player thread;
`music::info()` returns a copy of the state. Shared helpers and state are declared in `music_internal.h`.

| File | What |
| --- | --- |
| `music.cpp` | logging and text helpers, the state shared with the player thread, the public API |
| `player.h` | the `Player` class (runs on the music thread) and the XAudio2 callbacks |
| `player.cpp` | command handling, play state, the main loop |
| `player_library.cpp` | folder scan, shuffle order, tags, the station list |
| `player_output.cpp` | XAudio2 output |
| `player_input.cpp` | Media Foundation for local files, the MP3 / AAC decoder for radio |
| `radio.cpp`, `radio_stream.h` | HTTP helpers, playlists, the download thread with ICY titles, the stream Media Foundation reads |
| `frames.h` | MP3 / ADTS frame parsing (unit tested) |

### `src/gamecam`: the camera the game renders with

The game culls with its own camera (55 degrees vertical on foot, 80 in the cockpit), so what lies outside it went
missing at the edges of the headset view, and wherever that camera pointed elsewhere than the headset (the mouse, the
stick, the head coupling's lag). This module hooks the game's scene renderer and hands it a copy of the game's camera
that points where the headset looks, with a field of view that covers both eyes (direct control). The game's own
camera, which it keeps between frames and turns with the mouse and stick, is never changed. The head-coupled camera's
mouse injection is off while this works; it is the fallback when the renderer is not found.

The renderer takes the camera (position as four doubles, then yaw, pitch, FOV, near and far) through a pointer, a
layout found by the dirttown-vr-mod project, which hooked the renderer at code signatures of known game builds. This
module finds it at run time instead, so a game update does not break it:

1. `patchCameraBlockXR` hands it every frame's camera block as uploaded and the eyes as last rendered
   (`followGameCamera`).
2. After 300 frames of play, inside a camera upload, the game functions on the call chain (`call_chain.cpp`) are hooked
   with MinHook. For 120 frames each call is checked: which argument register points at a struct that is the game camera
   (`detours.cpp`)?
3. The deepest function that gets the camera in the same argument on nearly every call, at most four times a frame, is
   the renderer (`hook_choice.h`); the other hooks go. In build 27366926 that is game+0xc5b4a0, camera in r9.
4. At every call of the renderer whose argument is the game camera (not a preview or mirror camera), that argument is
   pointed at the copy (`camera_swap.cpp`). Nothing is swapped in flat mode. If the renderer is not found (a game update
   changed it), the log says what was seen and the head coupling stays in use until the module is fixed.
5. `restoreGameRotation` puts the rotation of the game's own camera back into each camera block that shows one of the
   last two swaps, so the mouse and stick turn the view as a body turn and the rest of the mod works as before.

The hooks run through `detour_thunks.asm`, which saves the argument registers, calls `gamecam_on_call` and jumps to the
original function with the stack untouched, whatever its signature. Everything is logged as `gamecam:` lines in
`vrprobe.log`. MinHook (BSD 2-clause) is fetched at configure time; its licence ships as `mod\MinHook-LICENSE.txt`.

| File | What |
| --- | --- |
| `gamecam.h` | the public API: the observed camera and eyes, `onCameraBlock`, `directControl`, `gameRotation`, `observe` |
| `gamecam_internal.h` | what the files share: the saved registers, the call chain, the functions of each file |
| `camera_match.h` | the camera struct, the tests it must pass, rotations from yaw and pitch (unit tested) |
| `culling.h` | the FOV that contains both eyes' frusta, seen from the camera (unit tested) |
| `hook_choice.h` | which hooked function is the renderer (unit tested) |
| `gamecam.cpp` | the public API, the steps from looking for the renderer to swapping its camera, the log |
| `call_chain.cpp` | the game functions on the call chain of the camera upload |
| `detours.cpp` | the MinHook hooks and what a hooked call does: inspect its arguments, or swap the camera |
| `detour_thunks.asm` | the hooks' entry points: save the argument registers, call C++, jump to the original |
| `camera_swap.cpp` | the copy the renderer gets, the game's rotation for the camera blocks, direct control |

### `src/gamedata`: the game's data as it loads

Driver seats ride on a spring (about 3 cm at 1.6 Hz) and the game's cockpit camera rides the seat, so the view bounced
while driving. At startup, before the game loads its vehicles, the mod finds the game's machine data reader and hooks it
with MinHook: every vehicle's `seat_travel` reads 0, so the seat, and the view with it, stays still in the cab. The
reader is the function the game calls with the names `seat_hz`, `seat_damping` and `seat_travel` (`lea rdx, [name]`
followed by a `call`), which works for any game build that keeps those names; the method is the dirttown-vr-mod
project's. `vrprobe.log` says where the reader was found and each seat value it replaced (`game data:` lines).

| File | What |
| --- | --- |
| `gamedata.h` | the public API: `holdSeatsStill` |
| `settings_reader.h` | finding a settings reader from the names it is called with (unit tested) |
| `seat_travel.cpp` | the machine data reader hook |

### `src/launcher`: the launcher

A Win32 + GDI+ window, built twice: VR, and flat with `DT_FLAT`. It finds the game through Steam's registry and
`libraryfolders.vdf`, installs and uninstalls the mod files, and shows the checklist (SteamVR, OpenXR runtime). It also
edits keys and options in `vrprobe.ini`, collects logs into a zip, shows `CHANGELOG.md`, and starts the game with
`SDL3_DYNAMIC_API` (and `XR_RUNTIME_JSON` when FORCE is on). The flat edition adds the SimHub, force-feedback and
effects tabs, and reads the running game's `vrprobe_status.txt`.

Shared state and helpers are declared in `launcher_internal.h`; the flat-edition parts are inside `#ifdef DT_FLAT`.

| File | What |
| --- | --- |
| `main.cpp` | `WinMain` and the window procedure (clicks, keys, timers) |
| `state.cpp` | the launcher's state: key rows, checklist, options read from `vrprobe.ini`, buttons |
| `helpers.cpp` | file, path and text helpers, the launcher's own ini, elevation and compatibility checks |
| `keys.cpp` | key names and the key bindings in `vrprobe.ini` |
| `environment.cpp` | finding Steam, the game and SteamVR; refreshing the checklist |
| `install.cpp` | status line, game folder, install and uninstall, `steam_appid.txt` handling |
| `launch.cpp` | open the log, start the game with the mod, reset the settings |
| `extras.cpp` | music folder, radio stations, SimHub definition |
| `collect.cpp` | collect logs and settings into a zip on the desktop |
| `draw.cpp`, `paint.cpp` | drawing helpers (colours, fonts, buttons) and the main window |
| `flat_options.cpp` | flat edition only: the SimHub, force feedback and effects tabs |
| `news.cpp` | the update log window (`CHANGELOG.md`) |
| `steam_paths.h` | library folders from `libraryfolders.vdf` (unit tested) |
| `xr_runtime.h` | the OpenXR runtime the game will use and its checklist lines (unit tested) |

## Settings

All settings live in `[vr]` of `vrprobe.ini`, next to `vrprobe.dll`. About 88 keys are read and 85 written. The VR menu
writes them when it closes. The launcher writes some directly, and the flat-edition launcher's changes are picked up by
the running game within a second (`loadSimFfb`). A `settings_rev` key lets a release reset changed defaults once.

## Files written at run time (game folder)

`vrprobe.log`, `vrprobe_couple_trace.csv` (head coupling), `vrprobe_perf.csv` (frame times), `vrprobe_frame_N.txt`
(one-frame trace), `vrprobe_dump_*` (image dump), `screenshots\`, `vrprobe_status.txt` and `vrprobe_ffbtest.req` (flat
edition), and `radio.txt`.

## Build

```text
cmake -S . -B build -A x64
cmake --build build --config Release
```

The first configure downloads SDL 3.4.0, the OpenXR SDK 1.1.63 and OpenVR 2.15.6 (FetchContent) and patches SDL in
`build/_deps`. Builds with Visual Studio 2022 or newer (tested with the VS 2026 Build Tools, MSVC 19.52).

## Debug keys and outputs

| Key | Action |
| --- | --- |
| F9 | Trace one frame to `vrprobe_frame_N.txt` (the game also uses F9, to start a recording) |
| F11 | Swap eyes |
| F5 / F6 | UI panel smaller / larger |
| Shift + key left of 1 | Image dump |

## Shared and pure code

Code without game, headset or Windows-window state lives in headers that the unit tests include directly:

| Header | Contents |
| --- | --- |
| `src/common/keys.h` | key names as written in `vrprobe.ini` (mod and launchers) |
| `src/common/parse.h` | number parsing with error checks for settings, HTTP headers and key names |
| `src/mod/mathutil.h` | quaternion and 3x3 matrix helpers, angles, soft limit |
| `src/mod/history.h` | per-frame value histories (head coupling) |
| `src/mod/camera_block.h` | recognising the game's camera block, with its field layout |
| `src/mod/projection.h` | each eye's symmetric and asymmetric frustum, projection scale and shift |
| `src/mod/simhub_packet.h` | the SimHub UDP packet layout |
| `src/music/frames.h` | MP3 / ADTS frame parsing for internet radio |
| `src/launcher/steam_paths.h` | Steam library folders from `libraryfolders.vdf` |
| `src/launcher/xr_runtime.h` | the OpenXR runtime the game will use, and the launcher's checklist lines for it |

## Tests

`tests/` holds unit tests for those headers, with a small built-in harness (`tests/test.h`, no dependencies). They build
with the rest (`DTVR_BUILD_TESTS`, on by default) and run with:

```text
ctest --test-dir build -C Release --output-on-failure
```

## Lint and validation

`python tools/lint.py` runs four checks (install the pinned tools once with `python -m pip install -r
tools/requirements-lint.txt`):

- `tools/check_repo.py`: the mod's include list, CMake source lists, file headers, documentation drift
  (every source file in the source map above, every path the documents name exists), text hygiene;
- `clang-format` (`.clang-format`) on every C++ file;
- `pymarkdown` (`.pymarkdown.json`) on the Markdown documents;
- `clang-tidy` (`.clang-tidy`) on every source file, through a Ninja build in `build-lint/`. Findings the code already
  had are recorded per file and check in `tools/lint_baseline.txt`; a count may only go down.

Editors format on save (`.vscode/settings.json`, `.editorconfig`), Claude Code formats every file it edits
(`.claude/settings.json`, `tools/hooks/format_edited.py`), and the pre-commit hook (`tools/hooks/pre-commit`, installed
with `git config core.hooksPath tools/hooks`) checks formatting and the repository rules before each commit. The
project's own targets build at `/W4`; `-DDTVR_WARNINGS_AS_ERRORS=ON` turns warnings into errors.

CI (`.github/workflows/build.yml`) builds everything with warnings as errors, runs the tests and the lint, and uploads
the release layout on every push and pull request; a failing lint also reports its first problems as annotations.
`.gitattributes` keeps every checkout LF, including on the Windows runners. What needs the game or a headset is checked
by playing. `vrprobe.log` reports what the mod found (camera-block layout, cab lock, coupling calibration) and is the
first thing to read when something breaks.
