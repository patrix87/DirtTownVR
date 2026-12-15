// launcher_internal.h - state and helpers shared by the launcher's files. Built twice: the VR launcher, and the
// flat edition with DT_FLAT.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>
#include "../common/keys.h"
#include "steam_paths.h"
#include "xr_runtime.h"
using dtvr::textToVk;
using dtvr::vkToText;

using namespace Gdiplus;

#define LAUNCHER_VERSION L"v1.0"
// v0.10.3: built twice. DT_FLAT = "DirtTown SimHub FFB.exe", the flat edition for players without a headset: the same
// mod files, started without VR (DTVR_FLAT=1), and this window is its settings menu for SimHub motion, force feedback
// and the effects (the game reloads vrprobe.ini while it runs).
#ifdef DT_FLAT
#define APP_TITLE L"Dirt Town: Flat Earth Edition"
static const float W = 760.0f, H = 1000.0f;  // logical window size (scaled by the system DPI)
#else
#define APP_TITLE L"Dirt Town VR"
static const float W = 760.0f, H = 1174.0f;  // logical window size (scaled by the system DPI)
#endif

struct KeyRow {
    const wchar_t *label;
    const char *ini;
    int def;
    int vk;
};

struct Check {
    std::wstring label, hint;
    int state;
};  // 0 ok, 1 warning, 2 missing

enum : std::uint8_t {
    B_BROWSE = 1,
    B_INSTALL,
    B_LOG,
    B_LAUNCH,
    B_RESET,
    B_UNINSTALL,
    B_XRFORCE,
    B_COLLECT,
    B_MATCH,
    B_OVR,
    B_NEWS,
    B_SIMDEF,
    B_DIAG,
    B_FFB,
    B_FFBSTR,
    B_FFBWHEEL,
    B_FFBSTICK,
    B_FFBSTR2,
    B_MLOCK,
    B_KEY0 = 22,
    B_MUSDIR = 40,
    B_RADIO
};

struct Btn {
    int id{};
    RectF r;
};

#ifdef DT_FLAT
// flat edition options
enum : std::uint8_t {
    K_TOG,
    K_INT,
    K_F1,
    K_WHEEL,
    K_STICK,
    K_VEH
};

struct FOpt {
    const wchar_t *label, *hint;
    const char *key;
    int kind;
    float def, lo, hi, step;
    const wchar_t *unit;
};

enum : std::uint16_t {
    B_TAB0 = 60,
    B_FFBTEST = 64,
    B_OPT0 = 100,
    B_FX0 = 300
};  // option controls: B_OPT0 + tab * 40 + row * 4 + part; effects: B_FX0 + fx * 8 + column * 4 + part
#endif

// main.cpp
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);

// state.cpp
static const int NKEYS = 6;
extern KeyRow g_keys[NKEYS];
extern std::vector<Check> g_checks;
extern HWND g_hwnd;
extern float g_scale;
extern std::wstring g_exeDir, g_pkgDir, g_gameDir, g_modDir, g_status;
extern std::vector<std::wstring> g_libs;
extern int g_capture;
extern int g_hover;
extern bool g_statusRed;
extern bool g_ffbOn;
extern int g_ffbStr;
extern int g_ffbStr2;
extern std::wstring g_ffbWheel, g_ffbStick;
extern bool g_mouseLock;
extern std::wstring g_musFolder;
extern bool g_diagOff;
extern bool g_matchFov;
extern bool g_useOvr;
extern bool g_forceXr;
extern std::wstring g_steamXr;
#ifdef DT_FLAT
extern bool g_gameRun;
extern std::vector<std::pair<std::string, std::string>> g_live;
extern int g_tab;
std::string liveVal(const char *k);
#endif
extern std::vector<Btn> g_btns;

// helpers.cpp
bool fileExists(const std::wstring &p);
bool dirExists(const std::wstring &p);
std::wstring slash(std::wstring p);
long long fileSize(const std::wstring &p);
std::string narrow(const std::wstring &w);
std::wstring widen(const std::string &s);
std::wstring lower(std::wstring s);
std::wstring launcherIni();
std::wstring elevationReport();
std::wstring workDir();
std::wstring modIni();

// keys.cpp
std::wstring keyName(int vk);
void loadKeys();
void saveKey(const KeyRow &k);

// environment.cpp
bool regString(HKEY root, const wchar_t *sub, const wchar_t *name, REGSAM wow, std::wstring &out);
void findLibraries();
std::wstring findGame();
bool processRunning(const wchar_t *exe);
bool hasModFiles(const std::wstring &d);
void refresh();
// The OpenXR runtime the game will use (vrprobe.ini, FORCE and the system default), and whether it is running
// (true when that cannot be checked).
dtvr::XrRuntimeChoice xrRuntimeInUse();
bool xrRuntimeRunning(const dtvr::XrRuntimeChoice &choice);

// install.cpp
void setStatus(const std::wstring &s, bool red = false);
void saveGameDir();
void doBrowse();
bool copyFile(const std::wstring &from, const std::wstring &to);
void doInstall();
std::wstring steamAppIdFor(const std::wstring &gameDir);
bool removeOurAppId(const std::wstring &gameDir, bool tell);
void doUninstall();

// extras.cpp
void doMusicFolder();
void doRadio();
void doSimDef();

// collect.cpp
void doCollect();

// launch.cpp
void doLog();
void doLaunch();
void doReset();

// draw.cpp
extern Color cPaper, cInk, cGrey, cRed, cDot, cBoard, cGreen, cAmber;
extern FontFamily *g_fam, *g_mono;
void text(Graphics &g, const std::wstring &s, FontFamily const *fam, float px, int style, const Color &c, float x,
          float y, float w, StringAlignment al = StringAlignmentNear, bool path = false);
void hint(Graphics &g, const std::wstring &s, const Color &c, float x, float y, float w, bool bold = false);
void roundRect(GraphicsPath &p, float x, float y, float w, float h, float r);
void stampButton(Graphics &g, int id, const wchar_t *label, float x, float y, float w, float h, bool filled);
void label(Graphics &g, const wchar_t *s, float x, float y);

// flat_options.cpp
#ifdef DT_FLAT
const FOpt *tabOpts(int tab, int &n);
void paintFlatTabs(Graphics &g, float y0);
bool flatClick(int id, int dir);
#endif

// paint.cpp
void paint(HDC hdc);

// news.cpp
std::wstring utf8w(const std::string &s);
void showNews();
