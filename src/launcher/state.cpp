// state.cpp - the launcher's state: key rows, environment checks, options read from vrprobe.ini, buttons.
// Part of the launcher; state and helpers shared between its files are declared in launcher_internal.h.
#include "launcher_internal.h"

// ---------------------------------------------------------------- state
KeyRow g_keys[NKEYS] = {
    {L"RECENTER VIEW", "recenter_key", VK_F7, VK_F7},
    {L"VR MENU", "panel_key", VK_F4, VK_F4},
    {L"FIRST PERSON ON FOOT", "fp_key", 0xDC, 0xDC},
    {L"MOUSE BLOCK WHILE DRIVING", "mouse_block_key", VK_F1, VK_F1},
    {L"SCREENSHOT", "screenshot_key", VK_SNAPSHOT, VK_SNAPSHOT},
    {L"VR / FLAT SWITCH", "flat_key", VK_F10, VK_F10},
};

std::vector<Check> g_checks;

HWND g_hwnd;
float g_scale = 1.0f;
std::wstring g_exeDir, g_pkgDir, g_gameDir, g_modDir,
    g_status;  // g_pkgDir: where the mod files of the package are (the mod\ folder next to the launcher, or the
               // launcher folder itself)
std::vector<std::wstring> g_libs;
int g_capture = -1;  // key row waiting for a key press
int g_hover = -1;
bool g_statusRed = false;
bool g_ffbOn = false;                 // vrprobe.ini ffb_on: force feedback straight to the wheel / FFB joystick
int g_ffbStr = 70;                    // vrprobe.ini ffb_strength_pct (wheel)
int g_ffbStr2 = 70;                   // vrprobe.ini ffb_stick_strength_pct (joystick)
std::wstring g_ffbWheel, g_ffbStick;  // vrprobe.ini ffb_wheel / ffb_stick: "" auto, "none", or a device name
bool g_mouseLock = true;   // vrprobe.ini cockpit_mouse_lock: mouse look blocked in the cockpit from the start
std::wstring g_musFolder;  // vrprobe.ini music_folder (v0.9.99 music player); empty = the Windows Music folder
bool g_diagOff = false;    // vrprobe.ini diagnostics=0: no CSV traces or periodic frame reports (the log stays)
bool g_matchFov = false;  // vrprobe.ini match_headset_fov: render with the headset's own projection (for double vision)
bool g_useOvr = false;    // vrprobe.ini backend=openvr: talk to SteamVR through OpenVR instead of OpenXR
bool g_forceXr = true;    // start the game with XR_RUNTIME_JSON = SteamVR's OpenXR runtime
std::wstring g_steamXr;   // steamxr_win64.json of the SteamVR install

#ifdef DT_FLAT
bool g_gameRun = false;
std::vector<std::pair<std::string, std::string>>
    g_live;     // vrprobe_status.txt of the running game (empty: not running the flat edition)
int g_tab = 0;  // 0 SimHub, 1 force feedback, 2 effects

std::string liveVal(const char *k) {
    for (auto const &p : g_live) {
        if (p.first == k) {
            return p.second;
        }
    }
    return std::string();
}
#endif

std::vector<Btn> g_btns;
