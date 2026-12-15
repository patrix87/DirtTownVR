// ui/panel_items.inl - VR menu row text: the name and value shown for each row (panelItem).
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static void panelItem(int i, char *name, size_t ns, char *val, size_t vs) {
    static const char *cur[] = {"Auto-hide", "Always", "Never"};
    static const char *mir[] = {"Off", "Current eye", "Side by side"};
    val[0] = 0;
    switch (i) {
        case 1:
            snprintf(name, ns, "Pitch offset");
            snprintf(val, vs, "%+.0f deg", g_pitchOff);
            break;
        case 102:
            snprintf(name, ns, "Performance overlay");
            snprintf(val, vs, "%s", g_perfHud ? "On" : "Off");
            break;
        case 103:
            snprintf(name, ns, "Face cab forward on entering");
            snprintf(val, vs, "%s", g_vehRecenter ? "On" : "Off");
            break;
        case 104:
            snprintf(name, ns, "Steady game clock");
            snprintf(val, vs, "%s", g_gameClock ? "On" : "Off");
            break;
        case 101:
            snprintf(name, ns, "Horizon roll");
            snprintf(val, vs, "%+.1f deg", g_rollOff);
            break;
        case 2:
            snprintf(name, ns, "Eye height offset");
            snprintf(val, vs, "%+.2f m", g_heightOff);
            break;
        case 3:
            snprintf(name, ns, "First person on foot  [5 = toggle]");
            snprintf(val, vs, "%s", g_fpOn ? "On" : "Off");
            break;
        case 4:
            snprintf(name, ns, "World scale");
            snprintf(val, vs, "%.2f x", g_xrScale);
            break;
        case 5:
            snprintf(name, ns, "UI panel width");
            snprintf(val, vs, "%.1f m", g_uiWidth);
            break;
        case 6:
            snprintf(name, ns, "UI panel distance");
            snprintf(val, vs, "%.1f m", g_uiDist);
            break;
        case 7:
            snprintf(name, ns, "Mouse cursor");
            snprintf(val, vs, "%s", cur[g_cursorMode]);
            break;
        case 8:
            snprintf(name, ns, "Cursor hide delay");
            snprintf(val, vs, "%.1f s", g_cursorHide);
            break;
        case 9:
            snprintf(name, ns, "Desktop mirror");
            snprintf(val, vs, "%s", mir[g_mirror]);
            break;
        case 10:
            snprintf(name, ns, "Recenter key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyRecenter) ? "press a key..." : vkDisplay(g_keyRecenter).c_str());
            break;
        case 11:
            snprintf(name, ns, "Recenter now  [5]");
            break;
        case 12:
            snprintf(name, ns, "First person key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyFp) ? "press a key..." : vkDisplay(g_keyFp).c_str());
            break;
        case 13:
            snprintf(name, ns, "Both eyes every frame  [5]");
            snprintf(val, vs, "%s", g_dualSetting ? "On" : "Off (alternate)");
            break;
        case 14:
            snprintf(name, ns, "First person: eye height");
            snprintf(val, vs, "%+.2f m", g_fpUp);
            break;
        case 15:
            snprintf(name, ns, "First person: eye forward");
            snprintf(val, vs, "%+.2f m", g_fpFwd);
            break;
        case 19:
            snprintf(name, ns, "Recalibrate mouse sensitivity  [5]");
            snprintf(val, vs, "%s", g_cplCal >= 0 ? "calibrating..." : (g_kY != 0.0f ? "calibrated" : "pending"));
            break;
        case 20:
            snprintf(name, ns, "Auto-recenter at start  [5]");
            snprintf(val, vs, "%s", g_autoRecenter ? "On" : "Off");
            break;
        case 21:
            snprintf(name, ns, "Auto-recenter countdown");
            snprintf(val, vs, "%.0f s", g_arSecs);
            break;
        case 29:
            snprintf(name, ns, "VR panel key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyPanel) ? "press a key..." : vkDisplay(g_keyPanel).c_str());
            break;
        case 133:
        case 134:
        case 135:
        case 136:
        case 137: {
            const int m = i - 133;
            snprintf(name, ns, "%s key  [5 = rebind, 4 = clear]", kMusKeyName[m]);
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyMus[m]) ? "press a key..." : vkDisplay(g_keyMus[m]).c_str());
            break;
        }
        case 120:
            snprintf(name, ns, "Source");
            snprintf(val, vs, "%s", (g_musSource != 0) ? "Internet radio" : "Local music");
            break;
        case 121:
        case 127:
        case 128: {
            const music::Info mi = g_musStarted ? music::info() : music::Info();
            auto const u8 = [](const std::wstring &w) {
                char b[200];
                const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, b, sizeof b, nullptr, nullptr);
                if (n <= 0) {
                    b[0] = 0;
                }
                b[sizeof b - 1] = 0;
                return std::string(b);
            };
            if (i == 121) {
                snprintf(name, ns, "Play / pause  [5]");
                static const char *st[] = {"Stopped", "Playing", "Paused", "Connecting...", "Error"};
                std::string what = mi.source == music::SRC_RADIO ? u8(mi.station) : u8(mi.title);
                if (mi.source == music::SRC_RADIO && !mi.title.empty()) {
                    what = u8(mi.title);
                }
                if (!g_musStarted) {
                    what = "press 5 to start";
                } else if (mi.state == music::ST_ERROR) {
                    what = u8(mi.error);
                }
                if (what.size() > 34) {
                    size_t k = 31;
                    while (k > 0 && (static_cast<unsigned char>(what[k]) & 0xC0) == 0x80) {
                        k--;
                    }
                    what = what.substr(0, k) + "...";
                }
                snprintf(val, vs, "%s%s%s", g_musStarted ? st[mi.state < 0 || mi.state > 4 ? 0 : mi.state] : "Off",
                         what.empty() ? "" : ": ", what.c_str());
            } else if (i == 127) {
                snprintf(name, ns, "Music folder  [5 = rescan]");
                std::wstring f = musicFolder();
                while (!f.empty() && (f.back() == L'\\' || f.back() == L'/')) {
                    f.pop_back();
                }
                const size_t sl = f.find_last_of(L"\\/");
                std::string v = u8(sl == std::wstring::npos ? f : f.substr(sl + 1));
                if (g_musStarted && mi.source == music::SRC_LOCAL) {
                    char c[32];
                    snprintf(c, sizeof c, " (%d files)", mi.count);
                    v += c;
                }
                snprintf(val, vs, "%s", v.c_str());
            } else {
                snprintf(name, ns, "Radio stations  [5 = reload]");
                if (g_musStarted && mi.source == music::SRC_RADIO) {
                    snprintf(val, vs, "%d in radio.txt", mi.count);
                } else {
                    snprintf(val, vs, "radio.txt");
                }
            }
            break;
        }
        case 122:
            snprintf(name, ns, "Next track / station  [5]");
            break;
        case 143: {
            static const char *m[] = {"Off", "On changes", "Always"};
            snprintf(name, ns, "Player in the cab");
            snprintf(val, vs, "%s", m[g_musCab < 0 || g_musCab > 2 ? 0 : g_musCab]);
            break;
        }
        case 132: {
            snprintf(name, ns, "Place player in this cab  [5, 4 = clear]");
            if (g_musPlaceSlot >= 0) {
                snprintf(val, vs, "look at the spot...");
            } else if (!musCabOk()) {
                snprintf(val, vs, "get in a vehicle first");
            } else if (g_musSpotCur >= 0) {
                snprintf(val, vs, "cab %d of %d: placed", g_musSpotCur + 1, static_cast<int>(g_musSpots.size()));
            } else {
                snprintf(val, vs, "not placed (%d cabs saved)", static_cast<int>(g_musSpots.size()));
            }
            break;
        }
        case 144:
            if (g_musSpotCur >= 0 && g_musSpotCur < static_cast<int>(g_musSpots.size())) {
                snprintf(name, ns, "Cab player size (this cab)");
                snprintf(val, vs, "%.1f cm", g_musSpots[g_musSpotCur].W * 100.0f);
            } else {
                snprintf(name, ns, "Cab player size (new spots)");
                snprintf(val, vs, "%.0f cm", g_musCabW * 100.0f);
            }
            break;
        case 146:
        case 147:
        case 148:
        case 149:
        case 150:
        case 151: {  // v0.10.4: fine adjustment of this cab's spot, in the card's own axes
            static const char *nm[] = {"Move left / right", "Move down / up",      "Move away / nearer",
                                       "Turn left / right", "Tilt back / forward", "Roll left / right"};
            snprintf(name, ns, "  %s", nm[i - 146]);
            if (g_musSpotCur >= 0 && g_musSpotCur < static_cast<int>(g_musSpots.size())) {
                snprintf(val, vs, i <= 148 ? "4 / 6: 0.5 cm" : "4 / 6: 1 deg");
            } else {
                snprintf(val, vs, "place it first");
            }
            break;
        }
        case 145:
            snprintf(name, ns, "Placing distance");
            snprintf(val, vs, "%.0f cm", g_musPlaceD * 100.0f);
            break;
        case 123:
            snprintf(name, ns, "Previous track / station  [5]");
            break;
        case 125:
            snprintf(name, ns, "Volume");
            snprintf(val, vs, "%d %%", g_musVol);
            break;
        case 126:
            snprintf(name, ns, "Shuffle  [5]");
            snprintf(val, vs, "%s", g_musShuffle ? "On" : "Off");
            break;
        case 152:
            snprintf(name, ns, "Player opacity");
            snprintf(val, vs, "%d %%", g_musAlpha);
            break;
        case 129:
            snprintf(name, ns, "Player popup on changes  [5]");
            snprintf(val, vs, "%s", g_musPopup ? "On" : "Off");
            break;
        case 130:
            snprintf(name, ns, "Popup time");
            snprintf(val, vs, "%d s", g_musPopupS);
            break;
        case 131:
            snprintf(name, ns, "Play music when the game starts  [5]");
            snprintf(val, vs, "%s", g_musAutoplay ? "On" : "Off");
            break;
        case 107:
            snprintf(name, ns, "VR / flat switch key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyFlat) ? "press a key..." : vkDisplay(g_keyFlat).c_str());
            break;
        case 78:
            snprintf(name, ns, "Screenshot key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyShot) ? "press a key..." : vkDisplay(g_keyShot).c_str());
            break;
        case 44:
            snprintf(name, ns, "Mouse block while driving key  [5 = rebind]");
            snprintf(val, vs, "%s",
                     (g_rebind && g_rebindPtr == &g_keyMouseBlk) ? "press a key..." : vkDisplay(g_keyMouseBlk).c_str());
            break;
        case 45:
        case 46:
        case 47:
        case 48:
        case 65:
        case 69:
        case 108:
        case 138:
        case 139:
        case 140:
        case 141:
        case 142: {
            const int a = btnRowBind(i);
            snprintf(name, ns, "%s button  [5 = set, 4 = clear]", kBindName[a]);
            if (g_padCap == a) {
                snprintf(val, vs, a == 5 ? "press it / move the axis..." : "press a button...");
            } else if (g_bind[a].ax > 0) {
                char d[20];
                snprintf(d, sizeof d, "%.17s", g_bind[a].dev);
                snprintf(val, vs, "%s axis %d %c", d, g_bind[a].ax - 1, g_bind[a].axDir > 0 ? '+' : '-');
            } else if (g_bind[a].nb > 0) {
                char b[48] = "";
                for (int j = 0; j < g_bind[a].nb; j++) {
                    char t[8];
                    snprintf(t, sizeof t, "%s%d", (j != 0) ? "+" : "", g_bind[a].btn[j]);
                    strncat(b, t, sizeof b - strlen(b) - 1);
                }
                char d[20];
                snprintf(d, sizeof d, "%.17s", g_bind[a].dev);
                snprintf(val, vs, "%s #%s", d, b);
            } else {
                snprintf(val, vs, "%s",
                         a == 0 ? "LB+RB (default)"
                                : (a == 1 ? "LB (default)" : (a == 5 ? "None (guessed from the soil)" : "None")));
            }
            break;
        }
        case 49:
        case 50:
        case 51:
        case 52:
        case 66:
        case 109: {
            const int a = holdRowBind(i);
            snprintf(name, ns, "%s hold time", kBindName[a]);
            if (g_bind[a].hold <= 0.0f) {
                snprintf(val, vs, "Instant");
            } else {
                snprintf(val, vs, "%.1f s", g_bind[a].hold);
            }
            break;
        }
        case kItemDownscale:
            static_cast<void>(snprintf(name, ns, "Downscale above 100 %% render scale  [5]"));
            static_cast<void>(snprintf(
                val, vs, "%s",
                g_downscale ? (g_scaleApplied > vrxr::kFullRenderScalePct ? "Mod (sharp)" : "Mod (not needed now)")
                            : "Headset runtime"));
            break;
        case 62:
            snprintf(name, ns, "Match headset projection  [5]");
            snprintf(val, vs, "%s", g_matchFov ? "On" : "Off (symmetric)");
            break;
        case 54:
            snprintf(name, ns, "Foveated rendering  [5]");
            snprintf(val, vs, "%s", g_fovMode == 0 ? "Off" : (g_fovMode == 1 ? "Fixed" : "Tracked (eyes)"));
            break;
        case 55:
            snprintf(name, ns, "Sharp zone");
            snprintf(val, vs, "%d %%", g_fovInner);
            break;
        case 56:
            snprintf(name, ns, "Blend zone ends at");
            snprintf(val, vs, "%d %%", g_fovOuter);
            break;
        case 57: {
            static const char *st[] = {"Mild", "Balanced", "Aggressive"};
            snprintf(name, ns, "Strength");
            snprintf(val, vs, "%s", st[g_fovStrength]);
            break;
        }
        case 63:
            snprintf(name, ns, "Show foveated zones (debug)  [5]");
            snprintf(val, vs, "%s", (g_fovDebug != 0) ? "On" : "Off");
            break;
        case 58:
            snprintf(name, ns, "Sharp zone centre X");
            snprintf(val, vs, "%+d %%", g_fovX);
            break;
        case 59:
            snprintf(name, ns, "Sharp zone centre Y");
            snprintf(val, vs, "%+d %%", g_fovY);
            break;
        case 60:
            snprintf(name, ns, "Foveated status");
            if (g_fovMode == 0) {
                snprintf(val, vs, "off");
            } else if (!g_xrOk) {
                snprintf(val, vs, "waiting for the headset");
            } else if (!g_vrsSet) {
                snprintf(val, vs, "SDL3_real.dll is old, rebuild");
            } else if (g_vrsTier >= 0 && g_vrsTier < 2) {
                snprintf(val, vs, "GPU lacks VRS tier 2");
            } else if (g_vrsBuilt) {
                snprintf(val, vs, "%s",
                         g_fovMode == 2 ? (g_vrsTracking ? "following your eyes" : "no gaze data, fixed") : "active");
            }
            if (g_vrsBuilt && g_fovMode == 2 && g_vrsTracking) {
                snprintf(val, vs, "eyes %+.0f / %+.0f deg", g_gazeHeadYaw, g_gazeHeadPitch);
            } else {
                snprintf(val, vs, "starting...");
            }
            break;
        case 61: {
            snprintf(name, ns, "Eye tracking");
            const int gs = vrxr::gazeStatus();
            if (gs == 2) {
                snprintf(val, vs, "live %+.0f / %+.0f deg", g_gazeHeadYaw, g_gazeHeadPitch);
            } else {
                snprintf(val, vs, "%s", gs == 0 ? "not offered" : "no data");
            }
            break;
        }
        case 40:
            snprintf(name, ns, g_dynOn ? "Render scale (maximum)  [5 = apply now]" : "Render scale  [5 = apply now]");
            snprintf(val, vs, "%d %%%s", g_renderScale, effScale() != g_scaleApplied ? " *" : "");
            break;
        case 70: {
            static const char *vm[] = {"Off", "Dynamic", "Always"};
            snprintf(name, ns, "Comfort vignette");
            snprintf(val, vs, "%s", vm[g_vigMode]);
            break;
        }
        case 79:
            snprintf(name, ns, "Mouse smoothing");
            if (g_msSmoothMs != 0) {
                snprintf(val, vs, "%d ms", g_msSmoothMs);
            } else {
                snprintf(val, vs, "Off");
            }
            break;
        case 71:
            snprintf(name, ns, "Vignette strength");
            snprintf(val, vs, "%d %%", g_vigPct);
            break;
        case 105:
            snprintf(name, ns, "Vignette turn threshold (dynamic)");
            snprintf(val, vs, "%d deg/s", g_vigDeg);
            break;
        case 72:
            snprintf(name, ns, "Dynamic resolution  [5]");
            snprintf(val, vs, "%s", g_dynOn ? "On" : "Off");
            break;
        case 73:
            snprintf(name, ns, "Dynamic resolution minimum");
            if (g_dynOn && g_dynCur > 0) {
                snprintf(val, vs, "%d %%  (now %d %%)", g_dynMin, effScale());
            } else {
                snprintf(val, vs, "%d %%", g_dynMin);
            }
            break;
        case 74:
            snprintf(name, ns, "Motion strength");
            snprintf(val, vs, "%d %%", g_simStrength);
            break;
        case 76:
            snprintf(name, ns, "Tilt limit");
            snprintf(val, vs, "%d deg", g_simTiltMax);
            break;
        case 77:
            snprintf(name, ns, (g_simTestMs != 0u) ? "Rig test: RUNNING (5 = stop)" : "Rig test sweep, 12 s  [5]");
            break;
        case 27:
            snprintf(name, ns, "Head coupling axes  [5]");
            snprintf(val, vs, "%s", (g_cplAxes != 0) ? "Horizontal only" : "Both");
            break;
        case 41:
            snprintf(name, ns, "Cockpit position lock (sway)");
            snprintf(val, vs, "%d %%", g_posLock);
            break;
        case 80:
            snprintf(name, ns, "Cockpit rotation lock  [5]");
            snprintf(val, vs, "%s", g_rotLock ? (g_rotLockOn ? "On (active)" : "On") : "Off");
            break;
        case 106:
            snprintf(name, ns, "Play flat on the monitor  [5]");
            snprintf(val, vs, "%s = back to VR", vkDisplay(g_keyFlat).c_str());
            break;
        case 26:
            snprintf(name, ns, "Loading screen  [5]");
            snprintf(val, vs, "%s", g_loadScr ? "On" : "Off");
            break;
        case 90:
        case 91:
        case 92:
        case 93:
        case 94:
        case 95:
        case 96:
        case 97:
        case 98:
        case 99:
            snprintf(name, ns, "%s", kFxName[i - 90]);
            snprintf(val, vs, "%d %%", g_fx[g_fxDev][i - 90]);
            break;
        case 100:
            snprintf(name, ns, "Adjusting  [5 = switch]");
            snprintf(val, vs, "%s", (g_fxDev != 0) ? "Joystick" : "Wheel");
            break;
        case 68:
            snprintf(name, ns, "Force feedback in third person  [5]");
            snprintf(val, vs, "%s", g_ffbTp ? "On (tool effects)" : "Off (light centring)");
            break;
        case 67: {
            static const char *dm[] = {"Off", "Wheel", "Joystick", "Both"};
            snprintf(name, ns, "Debug overlay");
            snprintf(val, vs, "%s", dm[g_ffbDbgMode & 3]);
            break;
        }
        case 64:
            snprintf(name, ns, "Lock mouse look in the cockpit  [5]");
            snprintf(val, vs, "%s", g_mouseBlock ? "On" : "Off");
            break;
        case 81:
            snprintf(name, ns, "Force feedback  [5]");
            snprintf(val, vs, "%s", g_ffbOn ? "On" : "Off");
            break;
        case 82:
            snprintf(name, ns, "Wheel strength");
            snprintf(val, vs, "%d %%", g_ffbGain);
            break;
        case 89:
            snprintf(name, ns, "Joystick strength");
            snprintf(val, vs, "%d %%", g_ffbStickPct);
            break;
        case 85:
            snprintf(name, ns, "Centring spring / damper");
            snprintf(val, vs, "%d %%", g_ffbSpring);
            break;
        case 86:
            snprintf(name, ns, "Effects (slope, jolts, rumble)");
            snprintf(val, vs, "%d %%", g_ffbFx);
            break;
        case 83:
            snprintf(name, ns, "Wheel");
            snprintf(val, vs, "%.40s",
                     (g_ffbWheel[0] == 0) ? "Auto" : ((strcmp(g_ffbWheel, "none") == 0) ? "None" : g_ffbWheel));
            break;
        case 84:
            snprintf(name, ns, "Joystick (2 axes)");
            snprintf(val, vs, "%.40s",
                     (g_ffbStick[0] == 0) ? "Auto" : ((strcmp(g_ffbStick, "none") == 0) ? "None" : g_ffbStick));
            break;
        case 87:
            snprintf(name, ns,
                     (g_ffbTestMs != 0u) ? "Test: RUNNING (5 = stop)" : "Test: push right, left, rumble  [5]");
            break;
        case 88:
            snprintf(name, ns, "Status");
            snprintf(val, vs, "%.60s", g_ffbStatus);
            break;
        case 22:
            snprintf(name, ns, "SimHub motion output  [5]");
            snprintf(val, vs, "%s", g_simOn ? "On" : "Off");
            break;
        case 23:
            snprintf(name, ns, "SimHub UDP port");
            snprintf(val, vs, "%d", g_simPort);
            break;
        case 43: {
            snprintf(name, ns, "Vehicle for SimHub profile");
            if (g_vehSel > 0) {
                snprintf(val, vs, "%s", kVehName[g_vehSel - 1]);
            } else if (g_vehDet >= 0) {
                snprintf(val, vs, "Auto: %s", kVehName[g_vehDet]);
            } else {
                snprintf(val, vs, "Auto");
            }
            break;
        }
        case 53:
            snprintf(name, ns, "Third person motion (experimental)  [5]");
            snprintf(val, vs, "%s", g_tpTrack ? "On" : "Off (held)");
            break;
        case 42:
            snprintf(name, ns, "View switch smoothing");
            snprintf(val, vs, "%.1f s", g_simRampS);
            break;
        case 24:
            snprintf(name, ns, "Motion smoothing");
            snprintf(val, vs, "%.0f ms", g_simSmoothMs);
            break;
        case 25:
            snprintf(name, ns, "Status");
            snprintf(val, vs, "%s",
                     g_simStatus == 0 ? "Disabled" : (g_simStatus == 1 ? "Idle, not in a vehicle" : "Sending motion"));
            break;
        case 17:
            snprintf(name, ns, "Head-coupled camera (culling)  [5]");
            snprintf(val, vs, "%s", g_couple ? "On" : "Off");
            break;
        default:
            snprintf(name, ns, "First person: pitch");
            snprintf(val, vs, "%+.0f deg", g_fpPitch);
            break;
    }
}
