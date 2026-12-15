// launch.cpp - opening the log, starting the game with the mod, resetting the settings.
// Part of the launcher; state and helpers shared between its files are declared in launcher_internal.h.
#include "launcher_internal.h"

void doLog() {
    const std::wstring log = workDir() + L"vrprobe.log";
    if (!fileExists(log)) {
        setStatus(L"No vrprobe.log yet: it is written when the game runs.", true);
        return;
    }
    ShellExecuteW(g_hwnd, L"open", log.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void doLaunch() {
    refresh();
    if (g_gameDir.empty() || !fileExists(g_gameDir + L"dirttown.exe")) {
        setStatus(L"Pick the game folder first (BROWSE).", true);
        return;
    }
    if (g_modDir.empty()) {
        setStatus(L"The mod files are missing: press INSTALL AND UPDATE.", true);
        return;
    }
    if (processRunning(L"dirttown.exe")) {
        setStatus(L"The game is already running.", true);
        return;
    }
#ifdef DT_FLAT
    SetEnvironmentVariableW(L"DTVR_FLAT", L"1");  // the mod starts without VR
    SetEnvironmentVariableW(L"XR_RUNTIME_JSON", nullptr);
#else
    const dtvr::XrRuntimeChoice runtime = xrRuntimeInUse();
    if (!xrRuntimeRunning(runtime)) {  // warn only about the runtime the game will use
        const std::wstring missing = runtime.name.empty() ? std::wstring(L"SteamVR") : runtime.name;
        if (MessageBoxW(
                g_hwnd,
                (missing + L" is not running. The game would start flat on the monitor.\n\nLaunch anyway?").c_str(),
                L"Dirt Town VR", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
    }
#endif
    removeOurAppId(g_gameDir, true);
    {  // as Steam does when it starts a game: the game then stays in this process (with the mod) instead of restarting
       // through Steam
        const std::wstring id = steamAppIdFor(g_gameDir);
        SetEnvironmentVariableW(L"SteamAppId", id.c_str());
        SetEnvironmentVariableW(L"SteamGameId", id.c_str());
    }
    SetEnvironmentVariableW(L"SDL3_DYNAMIC_API", (g_modDir + L"vrprobe.dll").c_str());
#ifndef DT_FLAT
    if (g_forceXr && !g_steamXr.empty()) {
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", g_steamXr.c_str());
    }
#endif
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring const exe = g_gameDir + L"dirttown.exe";
    std::wstring cmd = L"\"" + exe + L"\"";
    if (CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, g_gameDir.c_str(), &si, &pi) != 0) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
#ifdef DT_FLAT
        setStatus(L"Game started (flat, SimHub and force feedback). Settings here apply while it runs. Log: " +
                  g_modDir + L"vrprobe.log");
#else
        const std::wstring how = g_useOvr               ? std::wstring(L" with SteamVR (OpenVR)")
                                 : runtime.name.empty() ? std::wstring()
                                                        : L" with " + runtime.name + L" as the OpenXR runtime";
        setStatus(L"Game started" + how + L". Log: " + g_modDir + L"vrprobe.log");
#endif
    } else {
        setStatus(L"Could not start dirttown.exe (error " + std::to_wstring(GetLastError()) + L").", true);
    }
}

void doReset() {
    for (auto &k : g_keys) {
        k.vk = k.def;
        saveKey(k);
    }
    g_capture = -1;
    setStatus(L"Keys reset to the defaults.");
}
