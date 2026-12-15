// xr_runtime.h - which OpenXR runtime the game will use, and the launcher checklist lines for it.
// With FORCE off and another runtime as the system default (Virtual Desktop, Meta Quest Link, ...), the game uses that
// runtime, so the launcher checks it instead of SteamVR. Ported from Laffer's DirtTownVR v1.0.1.
#pragma once
#include <cstdint>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace dtvr {

struct XrRuntimeName {
    std::wstring name;                 // "SteamVR", "Virtual Desktop", ... or the manifest's file name
    const wchar_t *process = nullptr;  // the process that shows it is running, when known
};

// Names a runtime from its manifest path (the registry's ActiveRuntime), for example
// C:\Program Files\Oculus\Support\oculus-runtime\oculus_openxr_64.json -> Meta Quest Link.
inline XrRuntimeName xrRuntimeName(const std::wstring &manifestPath) {
    struct Known {
        const wchar_t *marker;  // lower case, found anywhere in the path
        const wchar_t *name;
        const wchar_t *process;
    };

    static const Known kKnown[] = {
        {L"steamxr", L"SteamVR", nullptr},
        {L"steamvr", L"SteamVR", nullptr},
        {L"virtualdesktop", L"Virtual Desktop", L"VirtualDesktop.Streamer.exe"},
        {L"virtual desktop", L"Virtual Desktop", L"VirtualDesktop.Streamer.exe"},
        {L"oculus", L"Meta Quest Link", L"OVRServer_x64.exe"},
        {L"pimax", L"Pimax Play", nullptr},
        {L"mixedreality", L"Windows Mixed Reality", nullptr},
        {L"varjo", L"Varjo Base", nullptr},
        {L"vive", L"VIVE", nullptr},
    };
    std::wstring lowered = manifestPath;
    for (wchar_t &letter : lowered) {
        letter = static_cast<wchar_t>(std::towlower(letter));
    }
    for (const Known &known : kKnown) {
        if (lowered.find(known.marker) != std::wstring::npos) {
            return {known.name, known.process};
        }
    }
    const size_t slash = manifestPath.find_last_of(L"\\/");
    const size_t start = slash == std::wstring::npos ? 0 : slash + 1;
    const size_t dot = manifestPath.rfind(L'.');
    const size_t count = dot != std::wstring::npos && dot > start ? dot - start : std::wstring::npos;
    return {manifestPath.substr(start, count), nullptr};
}

struct XrRuntimeChoice {
    bool steamVr = false;              // the game will use SteamVR
    bool systemIsSteamVr = false;      // SteamVR is the system default
    std::wstring name;                 // the runtime the game will use; empty when none is set and none is forced
    std::wstring systemName;           // the system default; empty when none is set
    const wchar_t *process = nullptr;  // shows that `name` is running, when known (not for SteamVR)
};

// openVrBackend: the mod talks to SteamVR directly. forceSteamVr: FORCE is on and SteamVR's manifest was found, so the
// game is started with it. activeRuntime: the system default's manifest path, empty when none is set.
inline XrRuntimeChoice chooseXrRuntime(bool openVrBackend, bool forceSteamVr, const std::wstring &activeRuntime) {
    XrRuntimeChoice choice;
    const wchar_t *systemProcess = nullptr;
    if (!activeRuntime.empty()) {
        XrRuntimeName system = xrRuntimeName(activeRuntime);
        choice.systemName = std::move(system.name);
        systemProcess = system.process;
        choice.systemIsSteamVr = choice.systemName == L"SteamVR";
    }
    choice.steamVr = openVrBackend || forceSteamVr || choice.systemIsSteamVr;
    if (choice.steamVr) {
        choice.name = L"SteamVR";
    } else {
        choice.name = choice.systemName;
        choice.process = systemProcess;
    }
    return choice;
}

// Whether the launcher can tell that the runtime in use is running: SteamVR (also when no runtime is set, as FORCE on
// needs it) and the runtimes with a known process.
inline bool canCheckRunning(const XrRuntimeChoice &choice) {
    return choice.steamVr || choice.name.empty() || choice.process != nullptr;
}

inline std::wstring upperCase(std::wstring text) {
    for (wchar_t &letter : text) {
        letter = static_cast<wchar_t>(std::towupper(letter));
    }
    return text;
}

enum CheckState : std::uint8_t {
    kCheckOk = 0,
    kCheckWarning = 1,
    kCheckMissing = 2
};  // as the launcher's Check::state

struct RuntimeCheck {
    std::wstring label;
    std::wstring hint;
    int state;
};

inline RuntimeCheck steamVrInstalledCheck(const XrRuntimeChoice &choice, bool steamVrInstalled) {
    if (choice.steamVr || steamVrInstalled || choice.name.empty()) {
        return {L"STEAMVR INSTALLED", steamVrInstalled ? L"" : L"Install SteamVR from Steam (Library > Tools).",
                steamVrInstalled ? kCheckOk : kCheckMissing};
    }
    return {L"STEAMVR INSTALLED", L"Not needed: the game uses " + choice.name + L".", kCheckOk};
}

inline RuntimeCheck openXrRuntimeCheck(const XrRuntimeChoice &choice, bool openVrBackend) {
    if (openVrBackend) {
        return {L"OPENXR RUNTIME: NOT USED",
                L"The OpenVR backend is on (USE OPENVR below): the game talks to SteamVR directly.", kCheckOk};
    }
    if (choice.steamVr && choice.systemIsSteamVr) {
        return {L"OPENXR RUNTIME: STEAMVR", L"", kCheckOk};
    }
    if (choice.steamVr) {
        const std::wstring system =
            choice.systemName.empty() ? std::wstring(L"No system default") : L"System default: " + choice.systemName;
        return {L"OPENXR RUNTIME: STEAMVR", system + L". FORCE starts the game with SteamVR's.", kCheckOk};
    }
    if (!choice.name.empty()) {
        return {L"OPENXR RUNTIME: " + upperCase(choice.name),
                L"FORCE is off, so the game uses it. SteamVR is not needed.", kCheckOk};
    }
    return {L"OPENXR RUNTIME",
            L"No OpenXR runtime is set: turn FORCE on to use SteamVR, or make your headset's app the OpenXR runtime.",
            kCheckMissing};
}

// running: the result of the process check for the runtime in use (ignored when !canCheckRunning(choice)).
inline RuntimeCheck runtimeRunningCheck(const XrRuntimeChoice &choice, bool running) {
    if (choice.steamVr || choice.name.empty()) {
        return {L"STEAMVR RUNNING", running ? L"" : L"Start SteamVR and put the headset on before you launch.",
                running ? kCheckOk : kCheckWarning};
    }
    if (choice.process != nullptr) {
        return {upperCase(choice.name) + L" RUNNING",
                running ? L"" : L"Start " + choice.name + L" and connect the headset before you launch.",
                running ? kCheckOk : kCheckWarning};
    }
    return {L"HEADSET READY", L"Start " + choice.name + L" and put the headset on before you launch.", kCheckOk};
}

// The checklist lines about the headset runtime, in display order.
inline std::vector<RuntimeCheck> runtimeChecks(const XrRuntimeChoice &choice, bool openVrBackend, bool steamVrInstalled,
                                               bool running) {
    return {steamVrInstalledCheck(choice, steamVrInstalled), openXrRuntimeCheck(choice, openVrBackend),
            runtimeRunningCheck(choice, running)};
}

}  // namespace dtvr
