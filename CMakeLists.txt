cmake_minimum_required(VERSION 3.20)
project(dirttown_vr CXX C)

set(CMAKE_CXX_STANDARD 17)

include(FetchContent)

# SDL3 is used twice: its headers/procs list define the jump-table layout for the shim, and its shared build becomes
# SDL3_real.dll (the real implementation). It must be >= the SDL version inside dirttown.exe (newer is fine).
FetchContent_Declare(SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG        release-3.4.0
  GIT_SHALLOW    TRUE)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)

# OpenXR loader (static, linked into vrprobe.dll)
FetchContent_Declare(OpenXR
  GIT_REPOSITORY https://github.com/KhronosGroup/OpenXR-SDK.git
  GIT_TAG        release-1.1.63
  GIT_SHALLOW    TRUE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)

# OpenVR (optional second backend, vrprobe.ini backend_openvr=1): header + import lib are used to build, openvr_api.dll ships next to vrprobe.dll
FetchContent_Declare(OpenVR
  GIT_REPOSITORY https://github.com/ValveSoftware/openvr.git
  GIT_TAG        v2.15.6
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  _no_cmake_here)  # only the headers / import lib / dll are used, not its CMake project

# MinHook (BSD 2-clause): hooks the game's renderer (src/gamecam). Built here from its sources, not its CMake project.
FetchContent_Declare(MinHook
  GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
  GIT_TAG        v1.3.4
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  _no_cmake_here)

FetchContent_MakeAvailable(SDL3 OpenXR OpenVR MinHook)

# Expose the raw D3D12 device / queue / texture resource from SDL3_real.dll (idempotent source patch).
set(SDL3_SRC "${sdl3_SOURCE_DIR}")
# Appends three exported helpers to SDL's D3D12 backend so the shim can reach the raw D3D12 device, queue and
# texture resource behind SDL_GPU objects (idempotent; built into SDL3_real.dll).
set(_sdl_d3d12 "${sdl3_SOURCE_DIR}/src/gpu/d3d12/SDL_gpu_d3d12.c")
file(READ "${_sdl_d3d12}" _sdl_d3d12_content)
string(FIND "${_sdl_d3d12_content}" "dirttown-vr v3" _sdl_patch_pos)
if(_sdl_patch_pos EQUAL -1)
  # drop an older (v1 / v2) patch block if present, then append the current one
  string(FIND "${_sdl_d3d12_content}" "#ifdef SDL_GPU_D3D12\n// ---- dirttown-vr" _old_pos)
  if(NOT _old_pos EQUAL -1)
    string(SUBSTRING "${_sdl_d3d12_content}" 0 ${_old_pos} _sdl_d3d12_content)
    file(WRITE "${_sdl_d3d12}" "${_sdl_d3d12_content}")
  endif()
  file(APPEND "${_sdl_d3d12}" "

#ifdef SDL_GPU_D3D12
// ---- dirttown-vr v3: raw handles for the OpenXR bridge, shading-rate (foveation) hooks ----
__declspec(dllexport) void *SDLVR_D3D12_GetDevice(SDL_GPUDevice *device)
{
    return device ? (void *)((D3D12Renderer *)device->driverData)->device : NULL;
}
__declspec(dllexport) void *SDLVR_D3D12_GetQueue(SDL_GPUDevice *device)
{
    return device ? (void *)((D3D12Renderer *)device->driverData)->commandQueue : NULL;
}
__declspec(dllexport) void *SDLVR_D3D12_GetTextureResource(SDL_GPUTexture *texture)
{
    D3D12TextureContainer *c = (D3D12TextureContainer *)texture;
    return (c && c->activeTexture) ? (void *)c->activeTexture->resource : NULL;
}
static const IID SDLVR_IID_CmdList5 = { 0x55050859, 0x4024, 0x474c, { 0x87, 0xf5, 0x64, 0x72, 0xea, 0xee, 0x44, 0xea } };
/* Fixed foveation: apply (or clear, image == NULL) a screen-space shading-rate image on a command buffer. 1 = done. */
__declspec(dllexport) int SDLVR_D3D12_SetShadingRateImage(SDL_GPUCommandBuffer *commandBuffer, void *image)
{
    D3D12CommandBuffer *cb = (D3D12CommandBuffer *)commandBuffer;
    ID3D12GraphicsCommandList5 *l5 = NULL;
    D3D12_SHADING_RATE_COMBINER comb[2];
    if (!cb || !cb->graphicsCommandList) return 0;
    if (FAILED(ID3D12GraphicsCommandList_QueryInterface(cb->graphicsCommandList, &SDLVR_IID_CmdList5, (void **)&l5)) || !l5) return 0;
    comb[0] = D3D12_SHADING_RATE_COMBINER_PASSTHROUGH;
    comb[1] = image ? D3D12_SHADING_RATE_COMBINER_OVERRIDE : D3D12_SHADING_RATE_COMBINER_PASSTHROUGH;
    ID3D12GraphicsCommandList5_RSSetShadingRate(l5, D3D12_SHADING_RATE_1X1, comb);
    ID3D12GraphicsCommandList5_RSSetShadingRateImage(l5, (ID3D12Resource *)image);
    ID3D12GraphicsCommandList5_Release(l5);
    return 1;
}
#endif
")
  message(STATUS "dirttown-vr: patched SDL_gpu_d3d12.c")
else()
  message(STATUS "dirttown-vr: SDL_gpu_d3d12.c already patched")
endif()

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

set_target_properties(SDL3-shared PROPERTIES OUTPUT_NAME "SDL3_real")
# Release layout: only "DirtTown vr launcher.exe" and CHANGELOG.md in the root folder; vrprobe.dll, SDL3_real.dll, openvr_api.dll and simhub\ go into mod\
set_target_properties(SDL3-shared PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/mod")

# Headset backend (src/xr): OpenXR, plus OpenVR as the optional second backend
add_library(dtvr_xr STATIC
    "${SRC}/xr/vrxr.h"
    "${SRC}/xr/xr_internal.h"
    "${SRC}/xr/vrxr.cpp"
    "${SRC}/xr/diagnostics.cpp"
    "${SRC}/xr/loading_screen.cpp"
    "${SRC}/xr/gpu_timing.cpp"
    "${SRC}/xr/vrs.cpp"
    "${SRC}/xr/openxr/openxr_session.cpp"
    "${SRC}/xr/openxr/openxr_swapchain.cpp"
    "${SRC}/xr/openxr/openxr_end_frame.cpp"
    "${SRC}/xr/openxr/openxr_downscale.cpp"
    "${SRC}/xr/openxr/openxr_cursor.cpp"
    "${SRC}/xr/openxr/openxr_gaze.cpp"
    "${SRC}/xr/openvr/openvr_session.cpp"
    "${SRC}/xr/openvr/openvr_overlays.cpp"
    "${SRC}/xr/openvr/openvr_end_frame.cpp")
target_include_directories(dtvr_xr PUBLIC "${SRC}/xr" PRIVATE ${openvr_SOURCE_DIR}/headers)
target_link_libraries(dtvr_xr PUBLIC openxr_loader "${openvr_SOURCE_DIR}/lib/win64/openvr_api.lib")

# v0.9.99 music player (src/music): Media Foundation (decoding), XAudio2 (output), WinHTTP (radio), property store (tags)
add_library(dtvr_music STATIC
    "${SRC}/music/music.h"
    "${SRC}/music/music_internal.h"
    "${SRC}/music/frames.h"
    "${SRC}/music/radio_stream.h"
    "${SRC}/music/player.h"
    "${SRC}/music/music.cpp"
    "${SRC}/music/radio.cpp"
    "${SRC}/music/player.cpp"
    "${SRC}/music/player_library.cpp"
    "${SRC}/music/player_output.cpp"
    "${SRC}/music/player_input.cpp")
target_include_directories(dtvr_music PUBLIC "${SRC}/music")
target_link_libraries(dtvr_music PUBLIC mfplat mfreadwrite mfuuid xaudio2 winhttp propsys ole32 shell32 shlwapi)
add_library(minhook STATIC
    "${minhook_SOURCE_DIR}/src/buffer.c"
    "${minhook_SOURCE_DIR}/src/hook.c"
    "${minhook_SOURCE_DIR}/src/trampoline.c"
    "${minhook_SOURCE_DIR}/src/hde/hde64.c")
target_include_directories(minhook PUBLIC "${minhook_SOURCE_DIR}/include")

# The camera the game renders with (src/gamecam): the renderer is found on the camera upload's call chain and hooked; it
# gets a camera that points where the headset looks. detour_thunks.asm needs MASM (ml64, part of Visual Studio).
enable_language(ASM_MASM)
add_library(dtvr_gamecam STATIC
    "${SRC}/gamecam/gamecam.h"
    "${SRC}/gamecam/gamecam_internal.h"
    "${SRC}/gamecam/camera_match.h"
    "${SRC}/gamecam/culling.h"
    "${SRC}/gamecam/hook_choice.h"
    "${SRC}/gamecam/gamecam.cpp"
    "${SRC}/gamecam/call_chain.cpp"
    "${SRC}/gamecam/detours.cpp"
    "${SRC}/gamecam/camera_swap.cpp"
    "${SRC}/gamecam/detour_thunks.asm")
target_include_directories(dtvr_gamecam PUBLIC "${SRC}/gamecam")
target_link_libraries(dtvr_gamecam PRIVATE minhook)

# The game's own data as it loads (src/gamedata): every driver seat is held still
add_library(dtvr_gamedata STATIC
    "${SRC}/gamedata/gamedata.h"
    "${SRC}/gamedata/settings_reader.h"
    "${SRC}/gamedata/seat_travel.cpp")
target_include_directories(dtvr_gamedata PUBLIC "${SRC}/gamedata")
target_link_libraries(dtvr_gamedata PRIVATE minhook)

# static libraries stay out of the release layout in $<CONFIG>
set_target_properties(dtvr_xr dtvr_music dtvr_gamecam dtvr_gamedata minhook PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# The mod (src/mod): vrprobe.dll, loaded by the game in place of SDL. vrprobe.cpp is the only file compiled: it includes
# the section files (*.inl) in order. They are listed so IDEs show them; they are not compiled on their own.
file(GLOB_RECURSE MOD_SECTIONS CONFIGURE_DEPENDS "${SRC}/mod/*.inl" "${SRC}/mod/*.h" "${SRC}/common/*.h")
set_source_files_properties(${MOD_SECTIONS} PROPERTIES HEADER_FILE_ONLY ON)
add_library(vrprobe SHARED "${SRC}/mod/vrprobe.cpp" ${MOD_SECTIONS})
source_group(TREE "${SRC}" FILES "${SRC}/mod/vrprobe.cpp" ${MOD_SECTIONS})
target_include_directories(vrprobe PRIVATE
  ${sdl3_SOURCE_DIR}/include
  ${sdl3_SOURCE_DIR}/src
  ${sdl3_SOURCE_DIR}/src/dynapi)
target_link_libraries(vrprobe PRIVATE dtvr_xr dtvr_music dtvr_gamecam dtvr_gamedata gdiplus ws2_32 pdh)
if(MSVC)
  # openvr_api.dll is loaded on demand: the mod still starts (OpenXR) when the file is missing
  target_link_libraries(vrprobe PRIVATE delayimp)
  target_link_options(vrprobe PRIVATE /DELAYLOAD:openvr_api.dll)
  # Windows "N" editions have no Media Foundation without the Media Feature Pack: load it on first use so the mod still starts
  target_link_options(vrprobe PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll /DELAYLOAD:xaudio2_9.dll /DELAYLOAD:winhttp.dll /DELAYLOAD:propsys.dll)
endif()
set_target_properties(vrprobe PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/mod")
# The shim never links SDL; it only borrows headers. Keep both DLLs side by side.
add_dependencies(vrprobe SDL3-shared)
add_custom_command(TARGET vrprobe POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy "${openvr_SOURCE_DIR}/bin/win64/openvr_api.dll" $<TARGET_FILE_DIR:vrprobe>)
# MinHook's licence (BSD 2-clause) goes with the binary it is linked into
add_custom_command(TARGET vrprobe POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy "${minhook_SOURCE_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:vrprobe>/MinHook-LICENSE.txt")
# SimHub definition + icon, next to vrprobe.dll (the shim registers simhub/Dirt Town.simdef with SimHub at game start)
add_custom_command(TARGET vrprobe POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/simhub" "$<TARGET_FILE_DIR:vrprobe>/simhub")

# Launcher / setup program (src/launcher, "DirtTown vr launcher.exe"): finds the game, installs the mod files, edits key bindings, starts the game.
set(LAUNCHER_SOURCES  # launcher.rc: the exe / window icon (launcher.ico)
    "${SRC}/launcher/launcher.rc"
    "${SRC}/launcher/launcher_internal.h"
    "${SRC}/launcher/steam_paths.h"
    "${SRC}/launcher/xr_runtime.h"
    "${SRC}/launcher/main.cpp"
    "${SRC}/launcher/state.cpp"
    "${SRC}/launcher/helpers.cpp"
    "${SRC}/launcher/keys.cpp"
    "${SRC}/launcher/environment.cpp"
    "${SRC}/launcher/install.cpp"
    "${SRC}/launcher/extras.cpp"
    "${SRC}/launcher/collect.cpp"
    "${SRC}/launcher/launch.cpp"
    "${SRC}/launcher/draw.cpp"
    "${SRC}/launcher/flat_options.cpp"
    "${SRC}/launcher/paint.cpp"
    "${SRC}/launcher/news.cpp")
set(LAUNCHER_LIBS gdiplus ole32 shell32 shlwapi advapi32 user32 gdi32)
add_executable(DirtTownVR WIN32 ${LAUNCHER_SOURCES})
set_target_properties(DirtTownVR PROPERTIES OUTPUT_NAME "DirtTown vr launcher")
target_link_libraries(DirtTownVR PRIVATE ${LAUNCHER_LIBS})
# the launcher's UPDATE LOG window reads CHANGELOG.md from its own folder
add_custom_command(TARGET DirtTownVR POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md" $<TARGET_FILE_DIR:DirtTownVR>)
# v0.10.3: the flat edition ("DirtTown SimHub FFB.exe"): the same launcher source for players without a headset (SimHub and force feedback)
add_executable(DirtTownFlat WIN32 ${LAUNCHER_SOURCES})
set_target_properties(DirtTownFlat PROPERTIES OUTPUT_NAME "DirtTown SimHub FFB")
target_compile_definitions(DirtTownFlat PRIVATE DT_FLAT=1)
target_link_libraries(DirtTownFlat PRIVATE ${LAUNCHER_LIBS})

# Unit tests (tests/): the pure helpers of the mod, the music player and the launcher. Run with: ctest --test-dir build -C Release
option(DTVR_BUILD_TESTS "Build the unit tests" ON)
if(DTVR_BUILD_TESTS)
  enable_testing()
  file(GLOB DTVR_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
  add_executable(dtvr_tests ${DTVR_TEST_SOURCES})
  target_include_directories(dtvr_tests PRIVATE "${SRC}")
  target_link_libraries(dtvr_tests PRIVATE dtvr_gamecam minhook)  # gamecam_hook_test hooks one of its own functions
  set_target_properties(dtvr_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_test(NAME dtvr_tests COMMAND dtvr_tests)
endif()

# Compiler warnings for the project's own code (not the downloaded dependencies). CMake no longer adds MSVC's default /W3,
# so without this the code is built at /W1. _CRT_SECURE_NO_WARNINGS: the standard C functions (fopen, sscanf, strncpy...) are
# used on purpose; MSVC's *_s replacements are not portable. CI builds with DTVR_WARNINGS_AS_ERRORS=ON.
option(DTVR_WARNINGS_AS_ERRORS "Treat compiler warnings in the project's own code as errors" OFF)
set(DTVR_OWN_TARGETS vrprobe dtvr_xr dtvr_music dtvr_gamecam dtvr_gamedata DirtTownVR DirtTownFlat)
if(TARGET dtvr_tests)
  list(APPEND DTVR_OWN_TARGETS dtvr_tests)
endif()
foreach(t IN LISTS DTVR_OWN_TARGETS)
  # C and C++ only: ml64 (src/gamecam/detour_thunks.asm) has its own warning levels
  target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4 $<$<BOOL:${DTVR_WARNINGS_AS_ERRORS}>:/WX>>)
  target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
endforeach()
