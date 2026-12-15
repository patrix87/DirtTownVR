// core/settings_io.inl - reading and writing vrprobe.ini.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static std::string iniPath() {
    return std::string(g_dir) + "vrprobe.ini";
}

static std::string vkDisplay(int vk) {
    switch (vk) {
        case 0:
            return "Not set";
        case VK_MEDIA_PLAY_PAUSE:
            return "Media Play/Pause";
        case VK_MEDIA_NEXT_TRACK:
            return "Media Next";
        case VK_MEDIA_PREV_TRACK:
            return "Media Previous";
        case VK_MEDIA_STOP:
            return "Media Stop";
        default:
            break;
    }
    std::string t = vkToText(vk);
    if (t.rfind("0x", 0) == 0) {
        char n[64] = {0};
        const UINT sc = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
        if (GetKeyNameTextA(static_cast<LONG>(sc) << 16, n, sizeof n) > 0) {
            return std::string(n) + " (" + t + ")";
        }
    }
    return t;
}

static float iniF(const char *k, float d) {
    char b[64];
    GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
    return parseFloat(b, d);
}

static int iniKey(const char *k, int d) {
    char b[64];
    GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
    return (b[0] != 0) ? textToVk(b, d) : d;
}

static void iniPut(const char *k, const char *v) {
    WritePrivateProfileStringA("vr", k, v, iniPath().c_str());
}

static void iniPutF(const char *k, float v) {
    char b[32];
    snprintf(b, sizeof b, "%.3f", v);
    iniPut(k, b);
}

static void iniPutI(const char *k, int v) {
    char b[32];
    snprintf(b, sizeof b, "%d", v);
    iniPut(k, b);
}

static void saveSettings() {
    iniPut("recenter_key", vkToText(g_keyRecenter).c_str());
    iniPut("panel_key", vkToText(g_keyPanel).c_str());
    iniPut("fp_key", vkToText(g_keyFp).c_str());
    iniPut("mouse_block_key", vkToText(g_keyMouseBlk).c_str());
    iniPut("screenshot_key", vkToText(g_keyShot).c_str());
    iniPut("flat_key", vkToText(g_keyFlat).c_str());
    iniPutI("screenshot_size_pct", 100 / g_shotDiv);
    for (int m = 0; m < 5; m++) {
        iniPut(kMusKeyIni[m], vkToText(g_keyMus[m]).c_str());
    }
    if (g_musStarted) {
        const music::Info mi = music::info();
        if (music::lastFileIndex() >= 0) {
            g_musLastFile = music::lastFileIndex();
        }
        if (mi.source == music::SRC_RADIO && mi.index >= 0) {
            g_musLastStation = mi.index;
        }
    }
    iniPutI("music_source", g_musSource);
    iniPutI("music_volume", g_musVol);
    iniPutI("music_shuffle", g_musShuffle ? 1 : 0);
    iniPutI("music_popup", g_musPopup ? 1 : 0);
    iniPutI("music_popup_s", g_musPopupS);
    iniPutI("music_autoplay", g_musAutoplay ? 1 : 0);
    iniPutI("music_last_file", g_musLastFile);
    iniPutI("music_last_station", g_musLastStation);
    iniPutI("music_cab_mode", g_musCab);
    iniPutI("music_cab_width_cm", static_cast<int>(std::lround(g_musCabW * 100.0f)));
    iniPutI("music_cab_place_cm", static_cast<int>(std::lround(g_musPlaceD * 100.0f)));
    for (int v = 0; v <= kVehN; v++) {
        WritePrivateProfileStringA("vr", kMusCabOldIni[v], nullptr, iniPath().c_str());  // v0.10.0 per-vehicle spots
    }
    {
        char k[32];
        for (int i = 0; i < 32; i++) {
            snprintf(k, sizeof k, "music_cab_%d", i + 1);
            if (i >= static_cast<int>(g_musSpots.size())) {
                WritePrivateProfileStringA("vr", k, nullptr, iniPath().c_str());
                continue;
            }
            const MusSpot &sp = g_musSpots[i];
            std::string v;
            char b[96];
            snprintf(b, sizeof b, "%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.5f,%.4f", sp.A[0], sp.A[1], sp.A[2], sp.Q[0],
                     sp.Q[1], sp.Q[2], sp.Q[3], sp.W);
            v = b;
            for (size_t j = 0; j < sp.pts.size(); j++) {
                snprintf(b, sizeof b, "%s%.3f", ((j % 3) != 0u) ? "," : ";", sp.pts[j]);
                v += b;
            }
            iniPut(k, v.c_str());
        }
    }
    for (int a = 0; a < kBindN; a++) {
        char k[40];
        char v[96];
        snprintf(k, sizeof k, "bind%d_dev", a);
        iniPut(k, g_bind[a].dev);
        snprintf(k, sizeof k, "bind%d_btn", a);
        snprintf(v, sizeof v, "%d,%d,%d", g_bind[a].nb > 0 ? g_bind[a].btn[0] : -1,
                 g_bind[a].nb > 1 ? g_bind[a].btn[1] : -1, g_bind[a].nb > 2 ? g_bind[a].btn[2] : -1);
        iniPut(k, v);
        snprintf(k, sizeof k, "bind%d_hold_s", a);
        iniPutF(k, g_bind[a].hold);
        snprintf(k, sizeof k, "bind%d_axis", a);
        snprintf(v, sizeof v, "%d,%d,%d", g_bind[a].ax - 1, g_bind[a].axDir, g_bind[a].axRest);
        iniPut(k, v);
    }
    iniPutF("fp_head_m", g_fpUp);
    iniPutI("simhub_on", g_simOn ? 1 : 0);
    iniPutI("ffb_on", g_ffbOn ? 1 : 0);
    iniPutI("ffb_strength_pct", g_ffbGain);
    iniPutI("ffb_spring_pct", g_ffbSpring);
    iniPutI("ffb_effects_pct", g_ffbFx);
    iniPutI("ffb_invert", g_ffbInvert ? 1 : 0);
    iniPutI("ffb_stick_strength_pct", g_ffbStickPct);
    iniPutI("ffb_tool_pct", g_ffbToolPct);
    for (int i = 0; i < FX_N; i++) {
        iniPutI(kFxKey[i], g_fx[0][i]);
        std::string const k = std::string("ffb_stick_") + (kFxKey[i] + 4);
        iniPutI(k.c_str(), g_fx[1][i]);
    }
    iniPutI("ffb_debug_overlay", g_ffbDbgMode);
    iniPutI("ffb_third_person", g_ffbTp ? 1 : 0);
    iniPutI("cockpit_mouse_lock", g_cockpitMouseLock ? 1 : 0);
    iniPut("ffb_wheel", g_ffbWheel);
    iniPut("ffb_stick", g_ffbStick);
    iniPutI("simhub_port", g_simPort);
    iniPutF("simhub_smooth_ms", g_simSmoothMs);
    iniPutF("simhub_ramp_s", g_simRampS);
    iniPutI("simhub_vehicle", g_vehSel);
    iniPutI("simhub_strength_pct", g_simStrength);
    iniPutI("simhub_tilt_max_deg", g_simTiltMax);
    iniPutI("dyn_res", g_dynOn ? 1 : 0);
    iniPutI("diag_joy", g_diagJoy ? 1 : 0);
    iniPutI("dyn_res_min_pct", g_dynMin);
    iniPutI("vignette_mode", g_vigMode);
    iniPutI("vignette_pct", g_vigPct);
    iniPutI("vignette_turn_deg", g_vigDeg);
    iniPutI("mouse_smooth_ms", g_msSmoothMs);
    iniPutI("couple_head", g_couple ? 1 : 0);
    iniPutI("auto_recenter", g_autoRecenter ? 1 : 0);
    iniPutF("auto_recenter_s", g_arSecs);
    {
        auto const putK = [](const char *k, float v) {
            char b[32];
            snprintf(b, sizeof b, "%.7f", v);
            iniPut(k, b);
        };
        putK("couple_k_yaw", g_kY);
        putK("couple_k_pitch", g_kP);
        for (int m = 0; m < 3; m++) {
            char n[48];
            snprintf(n, sizeof n, "couple_k%d_yaw", m);
            putK(n, g_modeK[m][0]);
            snprintf(n, sizeof n, "couple_k%d_pitch", m);
            putK(n, g_modeK[m][1]);
        }
        iniPutF("couple_delay_frames", g_cplLag);
        iniPutI("loading_screen", g_loadScr ? 1 : 0);
        iniPutI("couple_axes", g_cplAxes);
        iniPutI("cab_pos_pct", g_posLock);
        iniPutI("cab_rot_lock", g_rotLock ? 1 : 0);
        iniPutI("settings_rev", kSettingsRev);
        iniPutF("gesture_hold_s", g_holdS);
        iniPutI("render_scale_pct", g_renderScale);
    }
    iniPutI("match_headset_fov", g_matchFov ? 1 : 0);
    iniPutI("aa_downscale", g_downscale ? 1 : 0);
    iniPutI("fov_mode", g_fovMode);
    iniPutI("fov_inner_pct", g_fovInner);
    iniPutI("fov_outer_pct", g_fovOuter);
    iniPutI("fov_strength", g_fovStrength);
    iniPutI("fov_debug", g_fovDebug);
    iniPutI("fov_x_pct", g_fovX);
    iniPutI("fov_y_pct", g_fovY);
    iniPutF("fp_forward_m", g_fpFwd);
    iniPutF("fp_pitch_deg", g_fpPitch);
    iniPutF("fp_hide_radius_m", g_fpHideR);
    iniPutF("pitch_offset_deg", g_pitchOff);
    iniPutI("cab_level_view", g_cabLevel ? 1 : 0);
    iniPutF("roll_offset_deg", g_rollOff);
    iniPutI("perf_overlay", g_perfHud ? 1 : 0);
    iniPutI("game_clock_steady", g_gameClock ? 1 : 0);
    iniPutI("recenter_on_vehicle", g_vehRecenter ? 1 : 0);
    iniPutF("height_offset_m", g_heightOff);
    iniPutI("dual_eye", g_dualSetting ? 1 : 0);
    iniPutI("cursor_mode", g_cursorMode);
    iniPutF("cursor_hide_s", g_cursorHide);
    iniPutI("mirror", g_mirror);
    iniPutF("ui_width_m", g_uiWidth);
    iniPutF("ui_distance_m", g_uiDist);
    iniPutF("menu_offset_x", g_menuX);
    iniPutF("menu_offset_y", g_menuY);
    iniPutI("music_opacity_pct", g_musAlpha);
    iniPutF("world_scale", g_xrScale);
    iniPutI("force_immediate", g_forceImmediate ? 1 : 0);
}

static void
loadSimFfb() {  // v0.10.3: also on a change of vrprobe.ini while the game runs (flat edition: the launcher is the menu)
    g_simOn = iniF("simhub_on", 0.0f) != 0.0f;
    g_ffbOn = iniF("ffb_on", 0.0f) != 0.0f;
    g_ffbGain = static_cast<int>(clampf(iniF("ffb_strength_pct", 70.0f), 0.0f, 200.0f));
    g_ffbSpring = static_cast<int>(clampf(iniF("ffb_spring_pct", 100.0f), 0.0f, 200.0f));
    g_ffbFx = static_cast<int>(clampf(iniF("ffb_effects_pct", 100.0f), 0.0f, 200.0f));
    g_ffbInvert = iniF("ffb_invert", 0.0f) != 0.0f;
    g_ffbStickPct = static_cast<int>(
        clampf(iniF("ffb_stick_strength_pct",
                    static_cast<float>(g_ffbGain) * clampf(iniF("ffb_stick_pct", 100.0f), 0.0f, 300.0f) * 0.01f),
               0.0f,
               200.0f));  // first time: same feel as before
    g_ffbToolPct = static_cast<int>(clampf(iniF("ffb_tool_pct", 100.0f), 0.0f, 300.0f));
    g_ffbDbgMode = static_cast<int>(clampf(iniF("ffb_debug_overlay", 0.0f), 0.0f, 3.0f));
    g_ffbTp = iniF("ffb_third_person", 1.0f) != 0.0f;
    for (int i = 0; i < FX_N; i++) {  // first time: from the older group settings
        const float d = i <= FX_DAMPER
                            ? static_cast<float>(g_ffbSpring)
                            : (i <= FX_RUMBLE ? static_cast<float>(g_ffbFx) : static_cast<float>(g_ffbToolPct));
        g_fx[0][i] = static_cast<int>(clampf(iniF(kFxKey[i], d), 0.0f, 300.0f));
        const std::string k =
            std::string("ffb_stick_") +
            (kFxKey[i] + 4);  // ffb_stick_fx_..._pct; first time: same as the shared value before v0.9.70
        g_fx[1][i] = static_cast<int>(clampf(iniF(k.c_str(), static_cast<float>(g_fx[0][i])), 0.0f, 300.0f));
    }
    GetPrivateProfileStringA("vr", "ffb_wheel", "", g_ffbWheel, sizeof g_ffbWheel, iniPath().c_str());
    GetPrivateProfileStringA("vr", "ffb_stick", "", g_ffbStick, sizeof g_ffbStick, iniPath().c_str());
    g_simPort = static_cast<int>(clampf(iniF("simhub_port", 30777.0f), 1024.0f, 65535.0f));
    g_simSmoothMs = clampf(iniF("simhub_smooth_ms", 100.0f), 20.0f, 500.0f);
    g_simRampS = clampf(iniF("simhub_ramp_s", 0.8f), 0.1f, 3.0f);
    g_vehSel = static_cast<int>(clampf(iniF("simhub_vehicle", 0.0f), 0.0f, static_cast<float>(kVehN)));
    g_simStrength = static_cast<int>(clampf(iniF("simhub_strength_pct", 100.0f), 0.0f, 200.0f));
    g_simTiltMax = static_cast<int>(clampf(iniF("simhub_tilt_max_deg", 60.0f), 10.0f, 90.0f));
}

static void loadSettings() {
    g_keyRecenter = iniKey("recenter_key", VK_F7);
    g_keyPanel = iniKey("panel_key", VK_F4);
    g_keyFp = iniKey("fp_key", VK_OEM_5);
    g_keyMouseBlk = iniKey("mouse_block_key", VK_F1);
    g_keyShot = iniKey("screenshot_key", VK_SNAPSHOT);
    g_keyFlat = iniKey("flat_key", VK_F10);
    for (int m = 0; m < 5; m++) {
        g_keyMus[m] = iniKey(kMusKeyIni[m], g_keyMus[m]);
    }
    g_musSource = iniF("music_source", 0.0f) != 0.0f ? 1 : 0;
    g_musVol = static_cast<int>(clampf(iniF("music_volume", 60.0f), 0.0f, 100.0f));
    g_musShuffle = iniF("music_shuffle", 0.0f) != 0.0f;
    g_musPopup = iniF("music_popup", 1.0f) != 0.0f;
    g_musPopupS = static_cast<int>(clampf(iniF("music_popup_s", 5.0f), 1.0f, 30.0f));
    g_musAutoplay = iniF("music_autoplay", 0.0f) != 0.0f;
    g_musLastFile = static_cast<int>(iniF("music_last_file", -1.0f));
    g_musLastStation = static_cast<int>(clampf(iniF("music_last_station", 0.0f), 0.0f, 9999.0f));
    g_musCab = static_cast<int>(clampf(iniF("music_cab_mode", 2.0f), 0.0f, 2.0f));
    g_musCabW = clampf(iniF("music_cab_width_cm", 20.0f), 8.0f, 60.0f) / 100.0f;
    g_musPlaceD = clampf(iniF("music_cab_place_cm", 60.0f), 25.0f, 150.0f) / 100.0f;
    g_musSpots.clear();
    for (int i = 0; i < 32;
         i++) {  // music_cab_N = spot x,y,z, rotation x,y,z,w[, width m] ; part x,y,z ; part x,y,z ...
        char k[32];
        static char b[8192];
        snprintf(k, sizeof k, "music_cab_%d", i + 1);
        GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
        MusSpot sp;
        float head[8] = {};  // anchor x, y, z, orientation x, y, z, w, card width
        const int nv = parseList(b, ',', head, 8);
        for (int j = 0; j < 3; j++) {
            sp.A[j] = head[j];
        }
        for (int j = 0; j < 4; j++) {
            sp.Q[j] = head[3 + j];
        }
        sp.W = nv >= 8 ? head[7] : 0.0f;
        if (nv < 7) {
            continue;
        }
        if (nv < 8 || !(sp.W >= 0.03f && sp.W <= 0.8f)) {
            sp.W = g_musCabW;
        }
        for (char *c = strchr(b, ';'); c; c = strchr(c + 1, ';')) {
            float xyz[3];
            if (parseList(c + 1, ',', xyz, 3) == 3) {
                sp.pts.insert(sp.pts.end(), xyz, xyz + 3);
            }
        }
        if (sp.pts.size() >= 18) {
            g_musSpots.push_back(sp);
        }
    }
    {  // the folder may have letters outside ASCII: read it with the wide API
        wchar_t ip[MAX_PATH];
        wchar_t b[1024];
        MultiByteToWideChar(CP_ACP, 0, iniPath().c_str(), -1, ip, MAX_PATH);
        GetPrivateProfileStringW(L"vr", L"music_folder", L"", b, 1024, ip);
        g_musFolder = b;
    }
    {
        const int pct = static_cast<int>(iniF("screenshot_size_pct", 50.0f));
        g_shotDiv = pct >= 100 ? 1 : (pct >= 50 ? 2 : 4);
    }
    for (int a = 0; a < kBindN; a++) {
        bindReset(a);
        char k[40];
        char b[96];
        snprintf(k, sizeof k, "bind%d_dev", a);
        GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
        snprintf(g_bind[a].dev, sizeof g_bind[a].dev, "%s", b);
        snprintf(k, sizeof k, "bind%d_btn", a);
        GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
        int v[3] = {-1, -1, -1};
        if (parseList(b, ',', v, 3) >= 1 && (g_bind[a].dev[0] != 0)) {
            for (int j = 0; j < 3; j++) {
                if (v[j] >= 0 && v[j] < 256) {
                    g_bind[a].btn[g_bind[a].nb++] = v[j];
                }
            }
        }
        snprintf(k, sizeof k, "bind%d_axis", a);
        GetPrivateProfileStringA("vr", k, "", b, sizeof b, iniPath().c_str());
        int axis[3] = {-1, 0, 0};  // axis, direction, rest position
        const int &ax = axis[0];
        const int &dir = axis[1];
        const int &rest = axis[2];
        if (parseList(b, ',', axis, 3) == 3 && ax >= 0 && ax < 16 && (dir == 1 || dir == -1) &&
            (g_bind[a].dev[0] != 0)) {
            g_bind[a].ax = ax + 1;
            g_bind[a].axDir = dir;
            g_bind[a].axRest = rest;
        }
        if (g_bind[a].nb == 0 && g_bind[a].ax == 0) {
            g_bind[a].dev[0] = 0;
        }
        snprintf(k, sizeof k, "bind%d_hold_s", a);
        g_bind[a].hold = clampf(iniF(k, (g_bind[a].nb != 0) ? 0.0f : (a < 2 ? 2.0f : 0.0f)), 0.0f, 10.0f);
    }
    g_couple = iniF("couple_head", 1.0f) != 0.0f;
    g_autoRecenter = iniF("auto_recenter", 1.0f) != 0.0f;
    g_arSecs = clampf(iniF("auto_recenter_s", 8.0f), 1.0f, 30.0f);
    {  // sensitivities: older versions saved them rounded to 3 decimals (0.0024 -> 0.002), which made the view jump;
       // those are discarded
        auto const okK = [](float k) {
            if (k == 0.0f || std::fabs(k) < 0.0003f || std::fabs(k) > 0.02f) {
                return 0.0f;
            }
            const float m = k * 1000.0f;
            return std::fabs(m - std::round(m)) < 2e-3f ? 0.0f : k;
        };
        auto const ratioOk = [](float ky, float kp) {
            return ky != 0.0f && kp != 0.0f && std::fabs(kp) / std::fabs(ky) > 0.7f &&
                   std::fabs(kp) / std::fabs(ky) < 1.4f;
        };
        g_kY = okK(iniF("couple_k_yaw", 0.0f));
        g_kP = okK(iniF("couple_k_pitch", 0.0f));
        if (!ratioOk(g_kY, g_kP)) {
            g_kY = g_kP = 0.0f;
        }
        memset(g_modeK, 0, sizeof g_modeK);
        if (g_kY == 0.0f || g_kP == 0.0f) {
            if (iniF("couple_k_yaw", 0.0f) != 0.0f) {
                logf("settings: saved mouse sensitivity was rounded (old version) -> will recalibrate");
            }
            g_kY = g_kP = 0.0f;
        } else {
            for (int m = 0; m < 3; m++) {
                char n[48];
                snprintf(n, sizeof n, "couple_k%d_yaw", m);
                const float ky = okK(iniF(n, 0.0f));
                snprintf(n, sizeof n, "couple_k%d_pitch", m);
                const float kp = okK(iniF(n, 0.0f));
                if (ratioOk(ky, kp)) {
                    g_modeK[m][0] = ky;
                    g_modeK[m][1] = kp;
                }
            }
        }
        g_cplLag = clampf(iniF("couple_delay_frames", 2.0f), 0.0f, 8.0f);
        g_loadScr = iniF("loading_screen", 1.0f) != 0.0f;
        g_cplAxes = iniF("couple_axes", 1.0f) >= 0.5f ? 1 : 0;
        g_posLock = static_cast<int>(clampf(iniF("cab_pos_pct", 100.0f), 0.0f, 100.0f));
        g_rotLock = iniF("cab_rot_lock", 1.0f) != 0.0f;
    }
    g_fpUp = clampf(iniF("fp_head_m", 1.8f), -2.0f, 3.0f);
    loadSimFfb();
    g_cockpitMouseLock = iniF("cockpit_mouse_lock", 1.0f) != 0.0f;
    if (iniF("settings_rev", 0.0f) < static_cast<float>(kSettingsRev)) {
        g_cockpitMouseLock = true;  // settings_rev 95: the cockpit mouse lock is on by default (one-time)
    }
    if (g_cockpitMouseLock) {
        g_mouseBlock = true;
    }
    g_dynOn = iniF("dyn_res", 0.0f) != 0.0f;
    g_diagJoy = iniF("diag_joy", 1.0f) != 0.0f;
    g_dynMin = static_cast<int>(clampf(iniF("dyn_res_min_pct", 70.0f), 50.0f, 95.0f));
    g_dynMin = (g_dynMin / 5) * 5;
    g_vigMode = static_cast<int>(clampf(iniF("vignette_mode", 0.0f), 0.0f, 2.0f));
    g_vigPct = static_cast<int>(clampf(iniF("vignette_pct", 50.0f), 10.0f, 300.0f));
    g_vigDeg = static_cast<int>(clampf(iniF("vignette_turn_deg", 8.0f), 0.0f, 360.0f));
    g_msSmoothMs = static_cast<int>(clampf(iniF("mouse_smooth_ms", 0.0f), 0.0f, 100.0f));
    g_tpTrack = false;  // third person motion tracking is switched off for good (values are held in third person)
    g_fpFwd = clampf(iniF("fp_forward_m", 0.0f), -2.0f, 2.0f);
    g_fpPitch = clampf(iniF("fp_pitch_deg", 0.0f), -45.0f, 45.0f);
    g_diag = iniF("diagnostics", 1.0f) != 0.0f;
    g_fpHideR = clampf(iniF("fp_hide_radius_m", 0.5f), 0.1f, 3.0f);
    g_pitchOff = clampf(iniF("pitch_offset_deg", 0.0f), -60.0f, 60.0f);
    g_cabLevel = iniF("cab_level_view", 1.0f) != 0.0f;
    g_rollOff = clampf(iniF("roll_offset_deg", 0.0f), -15.0f, 15.0f);
    g_perfHud = iniF("perf_overlay", 0.0f) != 0.0f;
    g_gameClock = iniF("game_clock_steady", 1.0f) != 0.0f;
    g_vehRecenter = iniF("recenter_on_vehicle", 0.0f) != 0.0f;
    g_heightOff = clampf(iniF("height_offset_m", 0.0f), -2.0f, 3.0f);
    g_dualSetting = iniF("dual_eye", 1.0f) != 0.0f;
    g_cursorMode = static_cast<int>(clampf(iniF("cursor_mode", 0.0f), 0.0f, 2.0f));
    g_cursorHide = clampf(iniF("cursor_hide_s", 2.5f), 0.3f, 30.0f);
    g_mirror = static_cast<int>(clampf(iniF("mirror", 1.0f), 0.0f, 2.0f));
    g_uiWidth = clampf(iniF("ui_width_m", 1.8f), 0.5f, 6.0f);
    g_uiDist = clampf(iniF("ui_distance_m", 1.5f), 0.4f, 6.0f);
    g_menuX = clampf(iniF("menu_offset_x", 0.0f), -1.2f, 1.2f);
    g_menuY = clampf(iniF("menu_offset_y", 0.0f), -0.9f, 0.9f);
    g_musAlpha = static_cast<int>(clampf(iniF("music_opacity_pct", 100.0f), 10.0f, 100.0f));
    g_xrScale = clampf(iniF("world_scale", 1.0f), 0.1f, 10.0f);
    g_holdS = clampf(iniF("gesture_hold_s", 2.0f), 0.5f, 10.0f);
    g_renderScale = static_cast<int>(clampf(iniF("render_scale_pct", 100.0f), 50.0f, 150.0f));
    g_renderScale = (g_renderScale / 5) * 5;
    g_scaleApplied = g_renderScale;
    g_matchFov = iniF("match_headset_fov", 0.0f) > 0.5f;
    g_downscale = iniF("aa_downscale", 1.0f) > 0.5f;
    g_fovMode = static_cast<int>(clampf(iniF("fov_mode", 0.0f), 0.0f, 2.0f));
    g_fovInner = static_cast<int>(clampf(iniF("fov_inner_pct", 40.0f), 10.0f, 95.0f));
    g_fovOuter = static_cast<int>(clampf(iniF("fov_outer_pct", 75.0f), static_cast<float>(g_fovInner) + 5.0f, 150.0f));
    g_fovStrength = static_cast<int>(clampf(iniF("fov_strength", 1.0f), 0.0f, 2.0f));
    g_fovDebug = static_cast<int>(clampf(iniF("fov_debug", 0.0f), 0.0f, 1.0f));
    g_fovX = static_cast<int>(clampf(iniF("fov_x_pct", 0.0f), -40.0f, 40.0f));
    g_fovY = static_cast<int>(clampf(iniF("fov_y_pct", 0.0f), -40.0f, 40.0f));

    if (iniF("settings_rev", 0.0f) < 93.0f) {
        g_simOn = false;  // v0.8.8: SimHub output is experimental and off by default (one-time)
    }
    if (iniF("settings_rev", 0.0f) < 92.0f) {
        g_posLock = 100;  // v0.8.5: position lock default 100 % (one-time)
    }
    if (iniF("settings_rev", 0.0f) < 91.0f && g_keyRecenter == VK_F8) {
        g_keyRecenter = VK_F7;  // v0.8.15: recenter default is F7 again (one-time)
    }
    if (iniF("settings_rev", 0.0f) <
        90.0f) {  // v0.8.14: recenter key F7 -> F8, countdown 5 s -> 8 s (only if still at the old defaults)
        if (g_keyRecenter == VK_F7) {
            g_keyRecenter = VK_F8;
        }
        if (g_arSecs == 5.0f) {
            g_arSecs = 8.0f;
        }
    }
    if (iniF("settings_rev", 0.0f) < 89.0f) {
        g_couple = true;  // v0.8.11: head coupling on by default (one-time)
    }
    if (iniF("settings_rev", 0.0f) < 88.0f) {  // v8.8 defaults: world scale 1.0, head coupling horizontal only
        g_xrScale = 1.0f;
        g_cplAxes = 1;
    }
    g_forceImmediate = iniF("force_immediate", 1.0f) != 0.0f;
    saveSettings();  // writes defaults for anything missing, so every key is visible in the file
}
