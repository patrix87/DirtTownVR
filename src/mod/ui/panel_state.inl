// ui/panel_state.inl - VR menu state: tabs, rows, the rows of each tab, row helpers.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
// ---------------------------------------------------------------------------
// In-VR options panel (GDI text -> RGBA -> OpenXR quad). Open with F4 (panel_key). Numpad: 8/2 select, 4/6 change,
// 5 = action. (NumLock must be on.)
// ---------------------------------------------------------------------------
static const int PANEL_W = 780, PANEL_H = 700;

// Mouse in the VR menu: a virtual cursor (the real mouse is captured while the menu is open), clickable tabs, rows and
// arrows.
struct PanelHit {
    float x0, y0, x1, y1;
    int kind;
    int a;
};  // kind: 0 tab, 1 row, 2 left arrow, 3 right arrow, 4 action, 5 toggle

static std::vector<PanelHit> g_panelHits;
static float g_mcx = 390.0f, g_mcy = 350.0f;
static int g_mcClick = 0, g_mcWheel = 0;

// v0.9.99: which binding / key a row of the Bindings and Buttons tabs is for
static int btnRowBind(int id) {  // button rows -> g_bind index
    if (id >= 45 && id <= 48) {
        return id - 45;
    }
    if (id == 65) {
        return 4;
    }
    if (id == 69) {
        return 5;
    }
    if (id == 108) {
        return 6;
    }
    if (id >= 138 && id <= 142) {
        return id - 131;  // music: 7-11
    }
    return -1;
}

static int holdRowBind(int id) {  // hold time rows -> g_bind index
    if (id >= 49 && id <= 52) {
        return id - 49;
    }
    if (id == 66) {
        return 4;
    }
    if (id == 109) {
        return 6;
    }
    return -1;
}

static int *keyRowPtr(int id) {  // key rows -> the key
    switch (id) {
        case 10:
            return &g_keyRecenter;
        case 12:
            return &g_keyFp;
        case 29:
            return &g_keyPanel;
        case 44:
            return &g_keyMouseBlk;
        case 78:
            return &g_keyShot;
        case 107:
            return &g_keyFlat;
        case 133:
        case 134:
        case 135:
        case 136:
        case 137:
            return &g_keyMus[id - 133];
        default:
            return nullptr;
    }
}

static const char *keyName(const int *k) {
    if (k == &g_keyFp) {
        return "first person";
    }
    if (k == &g_keyPanel) {
        return "panel";
    }
    if (k == &g_keyMouseBlk) {
        return "mouse block";
    }
    if (k == &g_keyShot) {
        return "screenshot";
    }
    if (k == &g_keyFlat) {
        return "VR / flat switch";
    }
    if (k >= g_keyMus && k < g_keyMus + 5) {
        return kMusKeyName[k - g_keyMus];
    }
    return "recenter";
}

static bool rowAdjustable(int id) {
    if (keyRowPtr(id) || btnRowBind(id) >= 0) {
        return false;
    }
    switch (id) {
        case 11:
        case 19:
        case 60:
        case 61:
        case 77:
        case 121:
        case 122:
        case 123:
        case 127:
        case 128:
        case 132:
            return false;
        default:
            return true;
    }
}

static std::vector<unsigned char> g_panelPix;
static HDC g_pdc = nullptr;
static HBITMAP g_pbmp = nullptr;
static void *g_pbits = nullptr;
static HFONT g_pfont = nullptr, g_pfontB = nullptr;
static bool g_panelDirty = true, g_rebind = false, g_keyPanelState = false;
static int *g_rebindPtr = nullptr;
static int g_panelSel = 0;  // row within the current tab
static int g_panelTab = 0;
static const int NTAB = 11;
static int g_panelSelTab[NTAB] = {};
static HFONT g_pfontS = nullptr, g_pfontBig = nullptr;
static const char *TAB_NAMES[NTAB] = {"View",   "1st pers.", "Comfort", "UI/input", "SimHub", "FFB",
                                      "FFB fx", "Bindings",  "Buttons", "Foveated", "Music"};
static const int TAB_MAX = 24;        // v0.9.98: rows per tab (tabs with more rows than fit scroll)
static int g_panelScroll[NTAB] = {};  // first row shown, per tab
static int g_panelVis = 99;           // rows that fit on the current tab (set when the panel is drawn)
static int g_panelSelShown = -1,
           g_panelTabShown = -1;     // selection at the last draw: the list follows the selection only when it moves
constexpr int kItemDownscale = 154;  // View tab: downscale above 100 % render scale
static const int TAB_ITEMS[NTAB][TAB_MAX] = {
    {1, 101, 2, 4, 13, 9, 26, 40, kItemDownscale, 62, 106,
     -1},  // pitch offset, eye height, world scale, both eyes, mirror,
           // loading screen, render scale, downscale, headset projection
    {3, 14, 15, 16, 41, 80, 64, 103, -1, -1,
     -1},  // first person toggle/eye height/forward/pitch, cockpit position lock, cab rotation lock, cockpit mouse
           // lock, face cab forward on entering
    {17, 27, 19, 70, 71, 105, 72, 73, 104, 102,
     -1},  // head coupling on, axes, recalibrate, vignette mode / strength / turn threshold, dynamic resolution on /
           // minimum, steady game clock, performance overlay
    {5, 6, 7, 8, 11, 20, 21, 79, -1, -1,
     -1},  // UI width/distance, cursor, recenter now, auto-recenter, mouse smoothing
    {22, 23, 24, 42, 43, 74, 76, 77, -1, -1,
     -1},  // SimHub output on, port, smoothing, view switch smoothing, vehicle, motion strength, tilt limit, test sweep
    {81, 83, 82, 84, 89, 68, 87, 67, 88, -1, -1},  // force feedback on, third person, wheel device / strength, joystick
                                                   // device / strength, test pulse, debug overlay, status
    {100, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99},  // which device, then its per-effect strengths (wheel: the first 6)
    {10, 29, 12, 44, 78, 107, 133, 134, 135, 136, 137, -1},  // recenter key, panel key, first person key, mouse block
                                                             // key, screenshot key, VR / flat switch key, music keys
    {45, 49, 46, 50, 47, 51, 48, 52, 65, 66, 69, 108, 109, 138, 139, 140, 141, 142,
     -1},  // button bindings and their hold times: VR menu, recenter, first person, mouse block, motion output on/off,
           // bucket dump, VR / flat switch; music buttons
    {54, 55, 56, 57, 58, 59, 63, 60, -1, -1,
     -1},  // foveation: mode, sharp zone, blend zone, strength, centre X/Y, debug zones, status (with gaze)
    {120, 121, 122, 123, 125, 126, 129, 130, 131, 152, 143, 132,
     144, 146, 147, 148, 149, 150, 151, 145, 127, 128, -1},  // music: source, play/pause (now playing), next, previous,
                                                             // volume, shuffle, popup, popup time, autoplay, player in
                                                             // the cab, place it, its size, placing distance, folder,
                                                             // stations
};

static int tabCount(int t) {
    int n = 0;
    while (n < TAB_MAX && TAB_ITEMS[t][n] > 0) {
        n++;
    }
    return (t == 6 && g_fxDev == 0 && n > 7) ? 7 : n;
}  // FFB fx: the wheel has no tool effects. Ends at -1 or 0 (unfilled slots of a row are 0; no item has id 0)

static int panelCurItem() {
    return TAB_ITEMS[g_panelTab][g_panelSel];
}

static bool arActive() {
    return g_autoRecenter && !g_arDone && g_arStartMs != 0;
}

static bool g_rbHeld[256];
static float g_fps = 0.0f, g_waitAvg = 0.0f;

// Steps a device choice through Auto, each force feedback device found, None.
static void ffbCycle(char *sel, size_t n, int d) {
    std::vector<std::string> opt;
    opt.push_back("");
    {
        std::lock_guard<std::mutex> const lk(g_ffbNameMx);
        for (auto const &s : g_ffbNames) {
            opt.push_back(s);
        }
    }
    opt.push_back("none");
    int cur = 0;
    for (int i = 0; i < static_cast<int>(opt.size()); i++) {
        if (opt[i] == sel) {
            cur = i;
            break;
        }
    }
    cur = (cur + static_cast<int>(opt.size()) + (d < 0 ? -1 : 1)) % static_cast<int>(opt.size());
    snprintf(sel, n, "%s", opt[cur].c_str());
}

static void applyRenderScale();
static int musCabSlot();
static bool musCabOk();
static void musicPlaceStart();
