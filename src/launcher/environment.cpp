// environment.cpp - finding Steam, the game and SteamVR, and refreshing the checklist.
// Part of the launcher; state and helpers shared between its files are declared in launcher_internal.h.
#include "launcher_internal.h"

// ---------------------------------------------------------------- environment checks
bool regString(HKEY root, const wchar_t *sub, const wchar_t *name, REGSAM wow, std::wstring &out) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ | wow, &k) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t b[1024];
    DWORD n = sizeof b;
    DWORD t = 0;
    const bool ok = RegQueryValueExW(k, name, nullptr, &t, reinterpret_cast<LPBYTE>(b), &n) == ERROR_SUCCESS &&
                    (t == REG_SZ || t == REG_EXPAND_SZ);
    RegCloseKey(k);
    if (ok) {
        out = b;
    }
    return ok;
}

void findLibraries() {
    g_libs.clear();
    std::wstring steam;
    if (!regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", 0, steam)) {
        regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", 0, steam);
    }
    if (steam.empty()) {
        return;
    }
    for (auto &c : steam) {
        if (c == L'/') {
            c = L'\\';
        }
    }
    steam = slash(steam);
    g_libs.push_back(steam);
    FILE *f = _wfopen((steam + L"steamapps\\libraryfolders.vdf").c_str(), L"rb");
    if (!f) {
        return;
    }
    std::string txt;
    char buf[4096];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        txt.append(buf, n);
    }
    fclose(f);
    for (const std::string &q : dtvr::vdfLibraryPaths(txt)) {
        std::wstring const w = slash(widen(q));
        bool dup = false;
        for (auto const &l : g_libs) {
            if (lower(l) == lower(w)) {
                dup = true;
            }
        }
        if (!dup) {
            g_libs.push_back(w);
        }
    }
}

std::wstring findGame() {
    static const wchar_t *names[] = {L"Dirt Town", L"Dirt Town Demo"};  // the full game first
    for (auto n :
         names) {  // v0.10.3: the full game in any library before the demo (the demo's library was found first)
        for (auto const &l : g_libs) {
            const std::wstring d = l + L"steamapps\\common\\" + n + L"\\";
            if (fileExists(d + L"dirttown.exe")) {
                return d;
            }
        }
    }
    return L"";
}

bool processRunning(const wchar_t *exe) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof pe;
    bool found = false;
    if (Process32FirstW(s, &pe) != 0) {
        do {
            if (_wcsicmp(pe.szExeFile, exe) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(s, &pe) != 0);
    }
    CloseHandle(s);
    return found;
}

// Version of a vrprobe.dll: the build puts "VRPROBE_VERSION=vX.Y.Z" in the file. Empty if the file has no marker (older
// build).
static std::wstring dllVersion(const std::wstring &path) {
    FILE *f = _wfopen(path.c_str(), L"rb");
    if (!f) {
        return L"";
    }
    std::string data;
    char buf[65536];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        data.append(buf, n);
    }
    fclose(f);
    const std::string key = "VRPROBE_VERSION=";
    const size_t p = data.find(key);
    if (p == std::string::npos) {
        return L"";
    }
    std::string v;
    for (size_t i = p + key.size(); i < data.size() && (data[i] != 0) && v.size() < 20; i++) {
        v += data[i];
    }
    return widen(v);
}

bool hasModFiles(const std::wstring &d) {
    return !d.empty() && fileExists(d + L"vrprobe.dll") && fileExists(d + L"SDL3_real.dll");
}

void refresh() {
    g_useOvr = GetPrivateProfileIntW(L"vr", L"backend_openvr", 0,
                                     ((g_modDir.empty() ? g_pkgDir : g_modDir) + L"vrprobe.ini").c_str()) != 0;
    g_matchFov = GetPrivateProfileIntW(L"vr", L"match_headset_fov", 0,
                                       ((g_modDir.empty() ? g_pkgDir : g_modDir) + L"vrprobe.ini").c_str()) != 0;
    g_diagOff = GetPrivateProfileIntW(L"vr", L"diagnostics", 1,
                                      ((g_modDir.empty() ? g_pkgDir : g_modDir) + L"vrprobe.ini").c_str()) == 0;
    {
        const std::wstring ini = (g_modDir.empty() ? g_pkgDir : g_modDir) + L"vrprobe.ini";
        g_ffbOn = GetPrivateProfileIntW(L"vr", L"ffb_on", 0, ini.c_str()) != 0;
        g_mouseLock = GetPrivateProfileIntW(L"vr", L"cockpit_mouse_lock", 1, ini.c_str()) != 0;
        {
            wchar_t mf[1024] = L"";
            GetPrivateProfileStringW(L"vr", L"music_folder", L"", mf, 1024, ini.c_str());
            g_musFolder = mf;
        }
        g_ffbStr = static_cast<int>(GetPrivateProfileIntW(L"vr", L"ffb_strength_pct", 70, ini.c_str()));
        g_ffbStr2 = static_cast<int>(GetPrivateProfileIntW(
            L"vr", L"ffb_stick_strength_pct",
            g_ffbStr * static_cast<int>(GetPrivateProfileIntW(L"vr", L"ffb_stick_pct", 100, ini.c_str())) / 100,
            ini.c_str()));
        wchar_t b[128];
        GetPrivateProfileStringW(L"vr", L"ffb_wheel", L"", b, 128, ini.c_str());
        g_ffbWheel = b;
        GetPrivateProfileStringW(L"vr", L"ffb_stick", L"", b, 128, ini.c_str());
        g_ffbStick = b;
    }
    // where is the mod: the game folder if installed there, otherwise next to the launcher
    g_modDir.clear();
    if (hasModFiles(g_gameDir)) {
        g_modDir = g_gameDir;
    } else if (hasModFiles(g_pkgDir)) {
        g_modDir = g_pkgDir;
    }

    g_checks.clear();
    const bool game = !g_gameDir.empty() && fileExists(g_gameDir + L"dirttown.exe");
    g_checks.push_back({L"DIRT TOWN FOUND", game ? L"" : L"Press BROWSE and pick the Dirt Town folder.", game ? 0 : 2});

    {
        const std::wstring pkgVer = hasModFiles(g_pkgDir) ? dllVersion(g_pkgDir + L"vrprobe.dll") : L"";
        const std::wstring package = pkgVer.empty() ? std::wstring(LAUNCHER_VERSION) : pkgVer;
        if (g_modDir.empty() ||
            g_modDir != g_gameDir) {  // the copy next to the launcher is only the package, not an installation
            g_checks.push_back({L"MOD FILES",
                                hasModFiles(g_pkgDir) ? L"Not installed in the game folder yet (package " + package +
                                                            L" is ready): press INSTALL AND UPDATE."
                                                      : L"vrprobe.dll / SDL3_real.dll not found next to this launcher.",
                                2});
        } else {
            std::wstring const inst = dllVersion(g_modDir + L"vrprobe.dll");
            const bool differs = g_modDir == g_gameDir && lower(g_gameDir) != lower(g_pkgDir) &&
                                 hasModFiles(g_pkgDir) &&
                                 (fileSize(g_pkgDir + L"vrprobe.dll") != fileSize(g_gameDir + L"vrprobe.dll") ||
                                  fileSize(g_pkgDir + L"SDL3_real.dll") != fileSize(g_gameDir + L"SDL3_real.dll"));
            const std::wstring label = L"MOD FILES  " + (inst.empty() ? std::wstring(L"(older version)") : inst);
            if (differs || (!inst.empty() && inst != package && g_modDir == g_gameDir)) {
                g_checks.push_back({label,
                                    L"Installed " + (inst.empty() ? std::wstring(L"an older version") : inst) +
                                        L", this package is " + package + L": press INSTALL AND UPDATE.",
                                    1});
            } else {
                g_checks.push_back({label, L"", 0});
            }
        }
    }

#ifdef DT_FLAT
    {
        const std::wstring ini = modIni();
        if (GetPrivateProfileIntW(L"vr", L"simhub_on", 0, ini.c_str()) != 0u) {
            const bool sh = processRunning(L"SimHubWPF.exe");
            g_checks.push_back(
                {L"SIMHUB RUNNING",
                 sh ? L"" : L"Start SimHub and pick Dirt Town (the definition: SIMHUB tab, INSTALL SIMHUB DEFINITION).",
                 sh ? 0 : 1});
        }
        if (GetPrivateProfileIntW(L"vr", L"ffb_on", 0, ini.c_str()) != 0u) {
            const bool dl = fileExists(workDir() + L"vrprobe_ffb_devices.txt");
            g_checks.push_back(
                {L"FORCE FEEDBACK DEVICES",
                 dl ? L""
                    : L"Start the game once: the mod lists your devices, then pick them on the FORCE FEEDBACK tab.",
                 dl ? 0 : 1});
        }
        g_gameRun = processRunning(L"dirttown.exe");
        g_live.clear();
        WIN32_FILE_ATTRIBUTE_DATA ad;
        const std::wstring st = workDir() + L"vrprobe_status.txt";
        if (g_gameRun && (GetFileAttributesExW(st.c_str(), GetFileExInfoStandard, &ad) != 0)) {
            FILETIME now;
            GetSystemTimeAsFileTime(&now);
            const ULONGLONG a =
                (static_cast<ULONGLONG>(ad.ftLastWriteTime.dwHighDateTime) << 32) | ad.ftLastWriteTime.dwLowDateTime;
            const ULONGLONG n = (static_cast<ULONGLONG>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
            if (n - a < 50000000ull) {  // written in the last 5 s: the game runs the flat edition
                if (FILE *f = _wfopen(st.c_str(), L"rb")) {
                    char line[256];
                    while (fgets(line, sizeof line, f)) {
                        std::string l = line;
                        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) {
                            l.pop_back();
                        }
                        const size_t e = l.find('=');
                        if (e != std::string::npos) {
                            g_live.push_back({l.substr(0, e), l.substr(e + 1)});
                        }
                    }
                    fclose(f);
                }
            }
        }
    }
#else
    bool vrInstalled = false;
    g_steamXr.clear();
    for (auto const &l : g_libs) {
        if (fileExists(l + L"steamapps\\common\\SteamVR\\bin\\win64\\vrserver.exe")) {
            vrInstalled = true;
        }
        if (g_steamXr.empty() && fileExists(l + L"steamapps\\common\\SteamVR\\steamxr_win64.json")) {
            g_steamXr = l + L"steamapps\\common\\SteamVR\\steamxr_win64.json";
        }
    }
    g_checks.push_back({L"STEAMVR INSTALLED", vrInstalled ? L"" : L"Install SteamVR from Steam (Library > Tools).",
                        vrInstalled ? 0 : 2});

    std::wstring rt;
    bool xrOk = false;
    if (regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime", KEY_WOW64_64KEY, rt)) {
        const std::wstring l = lower(rt);
        xrOk = l.find(L"steamvr") != std::wstring::npos || l.find(L"steamxr") != std::wstring::npos;
    }
    if (xrOk) {
        g_checks.push_back({L"STEAMVR IS THE OPENXR RUNTIME", L"", 0});
    } else if (g_forceXr && !g_steamXr.empty()) {
        g_checks.push_back({L"STEAMVR IS THE OPENXR RUNTIME",
                            L"Another runtime is the default: the game is started with SteamVR's (FORCE is on).", 0});
    } else {
        g_checks.push_back({L"STEAMVR IS THE OPENXR RUNTIME",
                            L"Turn FORCE on, or in SteamVR: Settings > OpenXR > Set SteamVR as OpenXR runtime.", 1});
    }

    const bool run = processRunning(L"vrserver.exe") || processRunning(L"vrmonitor.exe");
    g_checks.push_back(
        {L"STEAMVR RUNNING", run ? L"" : L"Start SteamVR and put the headset on before you launch.", run ? 0 : 1});
#endif
}
