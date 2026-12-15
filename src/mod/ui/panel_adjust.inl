// ui/panel_adjust.inl - VR menu changes: stepping a row's value and running its action (panelAdjust, panelAction).
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
static void panelAdjust(int i, int d) {
    switch (i) {
        case 1:
            g_pitchOff = clampf(g_pitchOff + 1.0f * static_cast<float>(d), -60.0f, 60.0f);
            break;
        case 101:
            g_rollOff = clampf(std::round((g_rollOff + 0.5f * static_cast<float>(d)) * 2.0f) / 2.0f, -15.0f, 15.0f);
            break;
        case 2:
            g_heightOff = clampf(g_heightOff + 0.05f * static_cast<float>(d), -2.0f, 3.0f);
            break;
        case 3:
            g_fpOn = !g_fpOn;
            break;
        case 4:
            g_xrScale = clampf(std::round((g_xrScale + 0.05f * static_cast<float>(d)) * 20.0f) / 20.0f, 0.1f, 10.0f);
            break;
        case 5:
            g_uiWidth = clampf(g_uiWidth + 0.1f * static_cast<float>(d), 0.5f, 6.0f);
            break;
        case 6:
            g_uiDist = clampf(g_uiDist + 0.1f * static_cast<float>(d), 0.4f, 6.0f);
            break;
        case 7:
            g_cursorMode = (g_cursorMode + 3 + d) % 3;
            break;
        case 8:
            g_cursorHide = clampf(g_cursorHide + 0.5f * static_cast<float>(d), 0.3f, 30.0f);
            break;
        case 9:
            g_mirror = (g_mirror + 3 + d) % 3;
            break;
        case 14:
            g_fpUp = clampf(g_fpUp + 0.05f * static_cast<float>(d), -2.0f, 3.0f);
            break;
        case 15:
            g_fpFwd = clampf(g_fpFwd + 0.05f * static_cast<float>(d), -2.0f, 2.0f);
            break;
        case 16:
            g_fpPitch = clampf(g_fpPitch + 1.0f * static_cast<float>(d), -45.0f, 45.0f);
            break;
        case 13:
            g_dualSetting = !g_dualSetting;
            break;
        case 17:
            g_couple = !g_couple;
            break;
        case 20:
            g_autoRecenter = !g_autoRecenter;
            break;
        case 21:
            g_arSecs = clampf(g_arSecs + 1.0f * static_cast<float>(d), 1.0f, 30.0f);
            break;
        case 22:
            g_simOn = !g_simOn;
            break;
        case 81:
            g_ffbOn = !g_ffbOn;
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
            g_fx[g_fxDev][i - 90] =
                static_cast<int>(clampf(static_cast<float>(g_fx[g_fxDev][i - 90] + 10 * d), 0.0f, 300.0f));
            break;
        case 100:
            g_fxDev = 1 - g_fxDev;
            if (g_panelSel >= tabCount(g_panelTab)) {
                g_panelSel = tabCount(g_panelTab) - 1;
            }
            break;
        case 67:
            g_ffbDbgMode = (g_ffbDbgMode + 4 + d) % 4;
            break;
        case 68:
            g_ffbTp = !g_ffbTp;
            break;
        case 102:
            g_perfHud = !g_perfHud;
            break;
        case 103:
            g_vehRecenter = !g_vehRecenter;
            break;
        case 104:
            g_gameClock = !g_gameClock;
            break;
        case 64:
            g_mouseBlock = !g_mouseBlock;
            g_cockpitMouseLock = g_mouseBlock;
            break;
        case 82:
            g_ffbGain = static_cast<int>(clampf(static_cast<float>(g_ffbGain + 10 * d), 0.0f, 200.0f));
            break;
        case 89:
            g_ffbStickPct = static_cast<int>(clampf(static_cast<float>(g_ffbStickPct + 10 * d), 0.0f, 200.0f));
            break;
        case 85:
            g_ffbSpring = static_cast<int>(clampf(static_cast<float>(g_ffbSpring + 10 * d), 0.0f, 200.0f));
            break;
        case 86:
            g_ffbFx = static_cast<int>(clampf(static_cast<float>(g_ffbFx + 10 * d), 0.0f, 200.0f));
            break;
        case 83:
            ffbCycle(g_ffbWheel, sizeof g_ffbWheel, d);
            break;
        case 84:
            ffbCycle(g_ffbStick, sizeof g_ffbStick, d);
            break;
        case 23:
            g_simPort = static_cast<int>(clampf(static_cast<float>(g_simPort + d), 1024.0f, 65535.0f));
            break;
        case 24:
            g_simSmoothMs = clampf(g_simSmoothMs + 10.0f * static_cast<float>(d), 20.0f, 500.0f);
            break;
        case 43:
            g_vehSel = (g_vehSel + kVehN + 1 + d) % (kVehN + 1);
            break;
        case 53:
            g_tpTrack = !g_tpTrack;
            break;
        case 42:
            g_simRampS = clampf(g_simRampS + 0.1f * static_cast<float>(d), 0.1f, 3.0f);
            break;
        case 27:
            g_cplAxes = 1 - g_cplAxes;
            break;
        case 41:
            g_posLock = static_cast<int>(clampf(static_cast<float>(g_posLock + 5 * d), 0.0f, 100.0f));
            break;
        case 80:
            g_rotLock = !g_rotLock;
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
        case 142:
            if (d < 0) {
                bindReset(btnRowBind(i));
            }
            break;
        case 49:
        case 50:
        case 51:
        case 52:
        case 66:
        case 109: {
            float &h = g_bind[holdRowBind(i)].hold;
            h = clampf(std::round((h + 0.5f * static_cast<float>(d)) * 2.0f) / 2.0f, 0.0f, 10.0f);
            break;
        }
        case 133:
        case 134:
        case 135:
        case 136:
        case 137:
            if (d < 0) {
                g_keyMus[i - 133] = 0;
                logf("key %s cleared", kMusKeyName[i - 133]);
            }
            break;
        case 120:
            musicCmd(3);
            break;
        case 125:
            g_musVol = static_cast<int>(clampf(static_cast<float>(g_musVol + 5 * d), 0.0f, 100.0f));
            musicEnsure();
            music::setVolume(g_musVol);
            musicShow();
            break;
        case 126:
            g_musShuffle = !g_musShuffle;
            if (g_musStarted) {
                music::setShuffle(g_musShuffle);
            }
            break;
        case 129:
            g_musPopup = !g_musPopup;
            break;
        case 152:
            g_musAlpha = static_cast<int>(clampf(static_cast<float>(g_musAlpha + 5 * d), 10.0f, 100.0f));
            break;
        case 143:
            g_musCab = (g_musCab + 3 + d) % 3;
            break;
        case 144:
            if (g_musSpotCur >= 0 && g_musSpotCur < static_cast<int>(g_musSpots.size())) {
                float &w = g_musSpots[g_musSpotCur].W;
                w = clampf(std::round(w * 200.0f + static_cast<float>(d)) / 200.0f, 0.04f, 0.60f);
                saveSettings();
            } else {
                g_musCabW = clampf(std::round(g_musCabW * 50.0f + static_cast<float>(d)) / 50.0f, 0.08f, 0.60f);
            }
            break;
        case 146:
        case 147:
        case 148:
        case 149:
        case 150:
        case 151:
            if (g_musSpotCur >= 0 && g_musSpotCur < static_cast<int>(g_musSpots.size())) {
                MusSpot &sp = g_musSpots[g_musSpotCur];
                float Rl[9];
                quatToMat(sp.Q, Rl);  // card -> cab axes: card x right, y up, z out of its face (towards you)
                if (i <= 148) {
                    const int ax = i - 146;
                    const float st = 0.005f * g_xrScale * static_cast<float>(d);  // 0.5 cm in game units
                    for (int k = 0; k < 3; k++) {
                        sp.A[k] += Rl[k * 3 + ax] * st;
                    }
                } else {
                    const int ax = i == 149 ? 1 : (i == 150 ? 0 : 2);  // turn about the card's up axis, tilt about its
                                                                       // right axis, roll about its face normal
                    const float ang = (i == 149 ? -1.0f : 1.0f) * 0.0174533f * static_cast<float>(d);
                    const float s2 = std::sin(ang * 0.5f);
                    float dq[4] = {0, 0, 0, std::cos(ang * 0.5f)};
                    float nq[4];
                    dq[ax] = s2;
                    quatMul(sp.Q, dq, nq);
                    quatNormalize(nq);
                    memcpy(sp.Q, nq, sizeof nq);
                }
                g_musMatchNeed = true;  // the offset from the cab reference part is worked out again
                saveSettings();
            }
            break;
        case 145:
            g_musPlaceD = clampf(std::round(g_musPlaceD * 20.0f + static_cast<float>(d)) / 20.0f, 0.25f, 1.50f);
            break;
        case 132:
            if (d < 0 && g_musSpotCur >= 0 && g_musSpotCur < static_cast<int>(g_musSpots.size())) {
                logf("music: cab %d spot cleared", g_musSpotCur + 1);
                g_musSpots.erase(g_musSpots.begin() + g_musSpotCur);
                g_musSpotCur = -1;
                saveSettings();
            }
            break;
        case 130:
            g_musPopupS = static_cast<int>(clampf(static_cast<float>(g_musPopupS + d), 1.0f, 30.0f));
            break;
        case 131:
            g_musAutoplay = !g_musAutoplay;
            break;
        case 40:
            g_renderScale = static_cast<int>(clampf(static_cast<float>(g_renderScale + 5 * d), 50.0f, 150.0f));
            break;
        case 62:
            g_matchFov = !g_matchFov;
            break;
        case kItemDownscale:
            g_downscale = !g_downscale;
            break;
        case 70:
            g_vigMode = (g_vigMode + 3 + d) % 3;
            break;
        case 79:
            g_msSmoothMs = static_cast<int>(clampf(static_cast<float>(g_msSmoothMs + 5 * d), 0.0f, 100.0f));
            break;
        case 71:
            g_vigPct = static_cast<int>(clampf(static_cast<float>(g_vigPct + 10 * d), 10.0f, 300.0f));
            break;
        case 105: {  // 2 deg/s steps up to 20, then 5, then 10 above 100
            const int st = (d > 0 ? g_vigDeg >= 100 : g_vigDeg > 100) ? 10
                           : (d > 0 ? g_vigDeg >= 20 : g_vigDeg > 20) ? 5
                                                                      : 2;
            g_vigDeg = static_cast<int>(clampf(static_cast<float>(g_vigDeg + st * d), 0.0f, 360.0f));
            break;
        }
        case 72:
            g_dynOn = !g_dynOn;
            if (!g_dynOn) {
                g_dynCur = 0;
                applyRenderScale();
            }
            break;
        case 73:
            g_dynMin = static_cast<int>(clampf(static_cast<float>(g_dynMin + 5 * d), 50.0f, 95.0f));
            break;
        case 74:
            g_simStrength = static_cast<int>(clampf(static_cast<float>(g_simStrength + 10 * d), 0.0f, 200.0f));
            break;
        case 76:
            g_simTiltMax = static_cast<int>(clampf(static_cast<float>(g_simTiltMax + 5 * d), 10.0f, 90.0f));
            break;
        case 54:
            g_fovMode = (g_fovMode + 3 + d) % 3;
            break;
        case 55:
            g_fovInner = static_cast<int>(clampf(static_cast<float>(g_fovInner + 5 * d), 10.0f, 95.0f));
            if (g_fovOuter < g_fovInner + 5) {
                g_fovOuter = g_fovInner + 5;
            }
            break;
        case 56:
            g_fovOuter = static_cast<int>(
                clampf(static_cast<float>(g_fovOuter + 5 * d), static_cast<float>(g_fovInner) + 5.0f, 150.0f));
            break;
        case 57:
            g_fovStrength = (g_fovStrength + 3 + d) % 3;
            break;
        case 63:
            g_fovDebug = 1 - g_fovDebug;
            break;
        case 58:
            g_fovX = static_cast<int>(clampf(static_cast<float>(g_fovX + d), -40.0f, 40.0f));
            break;
        case 59:
            g_fovY = static_cast<int>(clampf(static_cast<float>(g_fovY + d), -40.0f, 40.0f));
            break;
        default:
            break;
    }
    g_panelDirty = true;
}

static void panelAction(int i) {
    if (btnRowBind(i) >= 0) {
        g_padCap = btnRowBind(i);
        g_padCapT0 = GetTickCount64();
        g_padCapArmed = false;
    } else if (keyRowPtr(i)) {
        g_rebindPtr = keyRowPtr(i);
        g_rebind = true;
        for (int k = 1; k < 255; k++) {
            g_rbHeld[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
        }
    } else if (i == 11) {
        g_recenter = true;
    } else if (i == 13) {
        g_dualSetting = !g_dualSetting;
    } else if (i == 120) {
        musicCmd(3);
    } else if (i == 121) {
        musicCmd(0);
    } else if (i == 122) {
        musicCmd(1);
    } else if (i == 123) {
        musicCmd(2);
    } else if (i == 126) {
        g_musShuffle = !g_musShuffle;
        if (g_musStarted) {
            music::setShuffle(g_musShuffle);
        }
    } else if (i == 127) {
        if (g_musStarted) {
            music::rescan(musicFolder());
        } else {
            musicEnsure();
        }
    } else if (i == 128) {
        if (g_musStarted) {
            music::reloadStations();
        } else {
            musicEnsure();
        }
    } else if (i == 129) {
        g_musPopup = !g_musPopup;
    } else if (i == 132) {
        musicPlaceStart();
    } else if (i == 143) {
        g_musCab = (g_musCab + 1) % 3;
    } else if (i == 131) {
        g_musAutoplay = !g_musAutoplay;
    } else if (i == 106) {
        if (g_xrOk) {
            g_flatReq = true;
            logf("flat mode: on requested (VR menu)");
        }
    } else if (i == 3) {
        g_fpOn = !g_fpOn;
    } else if (i == 17) {
        g_couple = !g_couple;
    } else if (i == 19) {  // recalibrate the mouse sensitivity (also forgets the adapted per-mode values)
        g_kY = g_kP = 0.0f;
        memset(g_modeK, 0, sizeof g_modeK);
        g_cplI[0] = g_cplI[1] = 0.0f;
        g_fpOver = 0.0f;
        g_cplRecal = true;
    } else if (i == 20) {
        g_autoRecenter = !g_autoRecenter;
    } else if (i == 22) {
        g_simOn = !g_simOn;
    } else if (i == 81) {
        g_ffbOn = !g_ffbOn;
    } else if (i == 100) {
        g_fxDev = 1 - g_fxDev;
        if (g_panelSel >= tabCount(g_panelTab)) {
            g_panelSel = tabCount(g_panelTab) - 1;
        }
    } else if (i == 67) {
        g_ffbDbgMode = (g_ffbDbgMode + 1) % 4;
    } else if (i == 68) {
        g_ffbTp = !g_ffbTp;
    } else if (i == 102) {
        g_perfHud = !g_perfHud;
    } else if (i == 103) {
        g_vehRecenter = !g_vehRecenter;
    } else if (i == 104) {
        g_gameClock = !g_gameClock;
    } else if (i == 64) {
        g_mouseBlock = !g_mouseBlock;
        g_cockpitMouseLock = g_mouseBlock;
    } else if (i == 87) {
        g_ffbTestMs = (g_ffbTestMs != 0u) ? 0 : (g_ffbOn ? GetTickCount64() : 0);
    } else if (i == 83) {
        ffbCycle(g_ffbWheel, sizeof g_ffbWheel, 1);
    } else if (i == 84) {
        ffbCycle(g_ffbStick, sizeof g_ffbStick, 1);
    } else if (i == 53) {
        g_tpTrack = !g_tpTrack;
    } else if (i == 27) {
        g_cplAxes = 1 - g_cplAxes;
    } else if (i == 40) {
        applyRenderScale();
    } else if (i == 72) {
        g_dynOn = !g_dynOn;
        if (!g_dynOn) {
            g_dynCur = 0;
            applyRenderScale();
        }
    } else if (i == 70) {
        g_vigMode = (g_vigMode + 1) % 3;
    } else if (i == 77) {
        g_simTestMs = (g_simTestMs != 0u) ? 0 : (g_simOn ? GetTickCount64() : 0);
    } else if (i == 54) {
        g_fovMode = (g_fovMode + 1) % 3;
    } else if (i == 63) {
        g_fovDebug = 1 - g_fovDebug;
    } else if (i == 62) {
        g_matchFov = !g_matchFov;
    } else if (i == kItemDownscale) {
        g_downscale = !g_downscale;
    } else if (i == 26) {
        g_loadScr = !g_loadScr;
        vrxr::setLoadingEnabled(g_loadScr || g_flat);
    }
    g_panelDirty = true;
}
