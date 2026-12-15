// xr_runtime_test.cpp - the launcher's choice of OpenXR runtime and its checklist lines (src/launcher/xr_runtime.h).
#include "test.h"
#include "launcher/xr_runtime.h"

using dtvr::chooseXrRuntime;
using dtvr::runtimeChecks;
using dtvr::xrRuntimeName;

namespace {
const std::wstring kSteamVr = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json";
const std::wstring kQuestLink = L"C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json";
const std::wstring kVirtualDesktop = L"C:\\Program Files\\Virtual Desktop Streamer\\OpenXR\\virtualdesktop-openxr.json";
}  // namespace

TEST(xr_runtime_names) {
    CHECK(xrRuntimeName(kSteamVr).name == L"SteamVR");
    CHECK(xrRuntimeName(kSteamVr).process == nullptr);
    CHECK(xrRuntimeName(kQuestLink).name == L"Meta Quest Link");
    CHECK(std::wstring(xrRuntimeName(kQuestLink).process) == L"OVRServer_x64.exe");
    CHECK(xrRuntimeName(kVirtualDesktop).name == L"Virtual Desktop");
    CHECK(xrRuntimeName(L"C:\\Windows\\system32\\MixedRealityRuntime.json").name == L"Windows Mixed Reality");
    // unknown: the manifest's file name without its extension
    CHECK(xrRuntimeName(L"D:\\Tools\\Acme XR\\acme_openxr.json").name == L"acme_openxr");
    CHECK(xrRuntimeName(L"D:\\Tools\\Acme\\metadata\\acme.json").name == L"acme");  // "meta" alone is not Quest Link
}

TEST(xr_runtime_choice) {
    // FORCE on: SteamVR whatever the system default
    dtvr::XrRuntimeChoice choice = chooseXrRuntime(false, true, kVirtualDesktop);
    CHECK(choice.steamVr && choice.name == L"SteamVR" && choice.systemName == L"Virtual Desktop");
    // FORCE off: the system default
    choice = chooseXrRuntime(false, false, kVirtualDesktop);
    CHECK(!choice.steamVr && choice.name == L"Virtual Desktop" && choice.process != nullptr);
    // SteamVR as the system default
    choice = chooseXrRuntime(false, false, kSteamVr);
    CHECK(choice.steamVr && choice.systemIsSteamVr);
    // the OpenVR backend always talks to SteamVR
    CHECK(chooseXrRuntime(true, false, kQuestLink).steamVr);
    // nothing set and nothing forced
    choice = chooseXrRuntime(false, false, L"");
    CHECK(!choice.steamVr && choice.name.empty() && dtvr::canCheckRunning(choice));
}

TEST(xr_runtime_checklist_other_runtime) {
    const auto lines = runtimeChecks(chooseXrRuntime(false, false, kQuestLink), false, false, false);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[0].label == L"STEAMVR INSTALLED" && lines[0].state == dtvr::kCheckOk);  // not needed
        CHECK(lines[1].label == L"OPENXR RUNTIME: META QUEST LINK" && lines[1].state == dtvr::kCheckOk);
        CHECK(lines[2].label == L"META QUEST LINK RUNNING" && lines[2].state == dtvr::kCheckWarning);
    }
}

TEST(xr_runtime_checklist_steamvr_forced) {
    const auto lines = runtimeChecks(chooseXrRuntime(false, true, kVirtualDesktop), false, true, true);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[0].state == dtvr::kCheckOk);
        CHECK(lines[1].label == L"OPENXR RUNTIME: STEAMVR");
        CHECK(lines[1].hint.find(L"Virtual Desktop") != std::wstring::npos);
        CHECK(lines[2].label == L"STEAMVR RUNNING" && lines[2].state == dtvr::kCheckOk);
    }
}

TEST(xr_runtime_checklist_nothing_set) {
    // no runtime and no SteamVR: SteamVR is still asked for, not "the game uses ."
    const auto lines = runtimeChecks(chooseXrRuntime(false, false, L""), false, false, false);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[0].label == L"STEAMVR INSTALLED" && lines[0].state == dtvr::kCheckMissing);
        CHECK(lines[1].label == L"OPENXR RUNTIME" && lines[1].state == dtvr::kCheckMissing);
        CHECK(lines[2].label == L"STEAMVR RUNNING");
    }
}

TEST(xr_runtime_checklist_unknown_process) {
    const auto lines = runtimeChecks(chooseXrRuntime(false, false, L"C:\\Pimax\\PiOpenXR.json"), false, false, false);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[2].label == L"HEADSET READY" && lines[2].state == dtvr::kCheckOk);
    }
}
