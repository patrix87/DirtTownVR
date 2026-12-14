// cockpit/head_coupling.inl - the head-coupled camera.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
// ---------------------------------------------------------------------------
// OpenXR frame flow (no lock held while these run; xrWaitFrame blocks)
// ---------------------------------------------------------------------------
// Head-coupled camera controller. Runs once per frame (lock held), after the headset pose is known.
// Debug trace for the head-coupling error: one CSV line per frame while the head is near or beyond the dead zone (and
// for ~1.5 s after). Cumulative columns compare what was injected (model) with the rotation the game really applied, so
// lag and gain error can be told apart.
static void coupleTrace(float hy, float hp, const float tgt[2], const float pxo[2], const float Ib[2],
                        const float dobs[2], const float real[2]) {
    static FILE *f = nullptr;
    static int quiet = 1000;
    static unsigned lines = 0;
    static double cum[3][2];  // observed, injected (model), real-mouse model rotation since the segment started (rad)
    static bool inSeg = false;
    const float dz = g_cplDead * static_cast<float>(kPi / 180.0);
    const bool act = std::fabs(hy) > dz - 0.09f || std::fabs(hp) > dz - 0.09f || std::fabs(g_cplI[0]) > 0.002f ||
                     std::fabs(g_cplI[1]) > 0.002f;
    if (act || (g_inVeh && g_lockUse)) {
        quiet = 0;
    } else if (quiet < 1000) {
        quiet++;  // v0.9.76: always while the cab lock runs
    }
    if (quiet > 90) {
        if (inSeg && f) {
            fprintf(f, "# end of segment\n");
            fflush(f);
        }
        inSeg = false;
        return;
    }
    if (lines > 40000 || !g_diag) {
        return;
    }
    if (!f) {
        char path[MAX_PATH + 40];
        snprintf(path, sizeof path, "%svrprobe_couple_trace.csv", g_dir);
        f = fopen(path, "w");
        if (!f) {
            lines = 99999;
            return;
        }
        fprintf(
            f,
            "frame,mode,fp,head_yaw_deg,head_pitch_deg,target_yaw_deg,target_pitch_deg,inj_px_x,inj_px_y,I_before_yaw_deg,I_before_pitch_deg,I_after_yaw_deg,I_after_pitch_deg,"
            "obs_yaw_deg,obs_pitch_deg,real_px_x,real_px_y,k_yaw,k_pitch,cum_obs_yaw_deg,cum_inj_yaw_deg,cum_real_yaw_deg,cum_obs_pitch_deg,cum_inj_pitch_deg,cum_real_pitch_deg,game_heading_deg,game_elev_deg,game_roll_deg,base_heading_deg,base_elev_deg,base_roll_deg,cam_x,cam_y,cam_z,nblk,"
            "b0_f5,b0_f27,b0_head,b0_elev,b1_f5,b1_f27,b1_head,b1_elev,b2_f5,b2_f27,b2_head,b2_elev,b3_f5,b3_f27,b3_head,b3_elev,lock_use,lock_ang_deg,lock_dx,lock_dy,lock_dz,ref_tx,ref_ty,ref_tz,tp_body_n,tp_body_dist,cab_meas_head,cab_meas_elev,cab_pred_head,cab_pred_elev,cab_parts,view_head,view_elev,rot_lock,cam_off_learnt_deg,eye_off_learnt_m,eye_spot_x,eye_spot_y,eye_spot_z,veh,eye_base_x,eye_base_y,eye_base_z,pivot_r,cab_measured_w,eye_measured_w,step_pred\n");
        logf("couple: writing debug trace to %s", path);
    }
    if (!inSeg) {
        inSeg = true;
        memset(cum, 0, sizeof cum);
        fprintf(f, "# new segment at frame %llu\n", static_cast<unsigned long long>(g_frame));
    }
    const float kk[2] = {curK(0), curK(1)};
    for (int a = 0; a < 2; a++) {
        cum[0][a] += dobs[a];
        cum[1][a] += kk[a] * pxo[a];
        cum[2][a] += kk[a] * real[a];
    }
    const float d = 57.29578f;
    // Camera orientation of the game (with the injected rotation) and of the base (injection removed, what the headset
    // view is built from). With a perfect compensation the base values stay constant while the vehicle stands still,
    // whatever the head does; roll is included.
    auto const orient = [](const float *R, float out[3]) {
        const float fx = -R[6];
        const float fy = -R[7];
        const float fz = -R[8];
        out[0] = std::atan2(fx, -fz) * 57.29578f;
        out[1] = std::asin(clampf(fy, -1.0f, 1.0f)) * 57.29578f;
        out[2] = std::atan2(-R[1], R[4]) * 57.29578f;
    };
    char blkText[400];
    blkText[0] = 0;
    for (int i = 0; i < 4; i++) {
        char one[100];
        if (i < g_blkNPrev) {
            snprintf(one, sizeof one, "%s%.4f,%.2f,%.2f,%.2f", (i != 0) ? "," : "", g_blkPrev[i].f5, g_blkPrev[i].f27,
                     g_blkPrev[i].head, g_blkPrev[i].elev);
        } else {
            snprintf(one, sizeof one, "%s,,,", (i != 0) ? "," : "");
        }
        strncat(blkText, one, sizeof blkText - strlen(blkText) - 1);
    }
    float og[3];
    float ob[3];
    orient(g_cplVg, og);
    orient(g_simVg, ob);
    float cm[3];
    float cp[3];
    float vf[3];
    float tm[9];
    m3tr(g_refPrev.R, tm);
    orient(tm, cm);
    m3tr(g_refPred.R, tm);
    orient(tm, cp);
    orient(g_viewVg, vf);
    fprintf(
        f,
        "%llu,%d,%d,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.1f,%.1f,%.6f,%.6f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%s,%.0f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%.2f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%.2f,%.3f,%.3f,%.3f,%.3f,%d,%.4f,%.4f,%.4f,%.3f,%.2f,%.2f,%.0f\n",
        static_cast<unsigned long long>(g_frame), g_cplMode, g_fpAct ? 1 : 0, hy * d, hp * d, tgt[0] * d, tgt[1] * d,
        pxo[0], pxo[1], Ib[0] * d, Ib[1] * d, g_cplI[0] * d, g_cplI[1] * d, dobs[0] * d, dobs[1] * d, real[0], real[1],
        kk[0], kk[1], cum[0][0] * d, cum[1][0] * d, cum[2][0] * d, cum[0][1] * d, cum[1][1] * d, cum[2][1] * d, og[0],
        og[1], og[2], ob[0], ob[1], ob[2], g_fpCam[0], g_fpCam[1], g_fpCam[2], g_blkNPrev, blkText, g_lockDbg[0],
        g_lockDbg[1], g_lockDbg[2], g_lockDbg[3], g_lockDbg[4], g_refPrev.t[0], g_refPrev.t[1], g_refPrev.t[2],
        g_tpBodyN, g_tpBodyDist, cm[0], cm[1], cp[0], cp[1], g_cabCnt, vf[0], vf[1], g_rotLockOn ? 1 : 0, g_lockDbgQ,
        g_lockDbgO, g_lockO[0], g_lockO[1], g_lockO[2], vehEffective(), g_eyeBase[0], g_eyeBase[1], g_eyeBase[2],
        g_pivR, g_lockDbgW, g_lockDbgP, g_lockDbgT);
    lines++;
    if ((lines & 15) == 0) {
        fflush(f);
    }
}

static void coupleStep() {
    {  // mouse smoothing: release a share of the collected mouse counts each frame (fractions carry over, nothing is
       // lost)
        static LARGE_INTEGER qf = {};
        static LARGE_INTEGER qp = {};
        LARGE_INTEGER qn;
        if (qf.QuadPart == 0) {
            QueryPerformanceFrequency(&qf);
        }
        QueryPerformanceCounter(&qn);
        const float dt =
            (qp.QuadPart != 0)
                ? static_cast<float>(static_cast<double>(qn.QuadPart - qp.QuadPart) / static_cast<double>(qf.QuadPart))
                : 0.011f;
        qp = qn;
        const float tau = static_cast<float>(g_msSmoothMs) * 0.001f;
        const float f = (tau <= 0.0f || dt <= 0.0f) ? 1.0f : 1.0f - std::exp(-std::fmin(dt, 0.1f) / tau);
        if (g_fpAct) {
            g_fpOverS +=
                (g_fpOver - g_fpOverS) *
                (1.0f - std::exp(-std::fmin(dt, 0.1f) /
                                 0.05f));  // first-person extra pitch: ease towards the latest estimate (50 ms)
        } else {
            g_fpOverS = 0.0f;
        }
        for (int a = 0; a < 2; a++) {
            float o = g_msAcc[a] * f;
            if (f >= 1.0f || std::fabs(g_msAcc[a] - o) < 0.05f) {
                o = g_msAcc[a];  // flush the last crumbs
            }
            g_msAcc[a] -= o;
            g_msOut[a] += o;
        }
    }
    fpCommit();
    simUpdate();
    const float *Q = g_xe[0].Q;
    const float headYaw = std::atan2(-Q[2], Q[8]);
    const float headPitch = std::asin(clampf(-Q[5], -1.0f, 1.0f));
    float dobs[2] = {0, 0};
    if (g_cplNew) {
        if (g_cplHavePrev) {  // how far the game camera turned since the last step: yaw about the world up axis, and
                              // change of elevation
            const float *R = g_cplVgPrev;
            const float *Bk = g_cplVgPrev + 6;
            const float fo[3] = {-Bk[0], -Bk[1], -Bk[2]};
            const float fn[3] = {-g_cplVg[6], -g_cplVg[7], -g_cplVg[8]};
            const float hl = std::sqrt(fo[0] * fo[0] + fo[2] * fo[2]);
            const float hn = std::sqrt(fn[0] * fn[0] + fn[2] * fn[2]);
            if (hl > 0.2f && hn > 0.2f) {
                const float crs = fo[2] * fn[0] - fo[0] * fn[2];
                const float dot = fo[0] * fn[0] + fo[2] * fn[2];
                const float sgn = (R[0] * fo[2] - R[2] * fo[0]) >= 0.0f ? 1.0f : -1.0f;
                dobs[0] = std::atan2(crs, dot) * sgn;
            }
            dobs[1] = std::asin(clampf(fn[1], -1.0f, 1.0f)) - std::asin(clampf(fo[1], -1.0f, 1.0f));
        }
        memcpy(g_cplVgPrev, g_cplVg, sizeof g_cplVg);
        g_cplHavePrev = true;
        g_cplNew = false;
    }
    const float real[2] = {g_cplRealPx[0], g_cplRealPx[1]};
    g_cplRealPx[0] = g_cplRealPx[1] = 0;
    if (std::fabs(real[0]) + std::fabs(real[1]) > 0.5f) {
        g_realRecent = 30;
    } else if (g_realRecent > 0) {
        g_realRecent--;
    }
    if (g_kRescale > 0) {
        g_kRescale--;
    }
    {
        static int lastJ = 0;
        if ((g_frame % 600) == 0 && g_camJumpN != lastJ) {
            logf("cab lock: game camera jumped against the cab in %d frames so far (measured cab pose used there)",
                 g_camJumpN);
            lastJ = g_camJumpN;
        }
        static int lastRL = -1;
        if (static_cast<int>(g_rotLockOn) != lastRL) {
            lastRL = static_cast<int>(g_rotLockOn);
            logf("cab rotation lock: %s (frame %llu)",
                 g_rotLockOn ? "ACTIVE, view rotation from the cab part"
                             : "not acting, view rotation from the game camera",
                 static_cast<unsigned long long>(g_frame));
        }
    }
    {  // menu open: leave the mouse alone (injected motion would push the menu cursor around). The camera keeps its
       // rotation, the view stays correct.
        static bool wasMenu = false;
        const bool menu = menuCursorNow();
        if (menu != wasMenu) {
            wasMenu = menu;
            logf("couple: %s", menu ? "menu open, head coupling paused" : "menu closed, head coupling resumed");
        }
        if (menu) {
            g_cplPend[0] = g_cplPend[1] = 0;
            g_cplInjPrev[0] = g_cplInjPrev[1] = 0;
            g_blkPx[0] = g_blkPx[1] = g_blkObs[0] = g_blkObs[1] = 0;
            g_blkN = 0;
            if (g_cplCal >= 0) {
                g_cplCal = -1;
            }
            return;
        }
    }
    // Head coupling in every camera (first person, cab, vehicle chase and on-foot third person; the camera swing is
    // compensated in patchCameraBlockXR), unless the mod points the game camera at the headset view directly
    // (src/gamecam). Then nothing is injected, and a turn injected before is wound back.
    const bool allowed = !gamecam::directControl();
    const bool want = allowed && (g_couple || g_fpAct || g_cplRecal);
    if (g_couple && g_cplCal < 0 && g_kY != 0.0f) {
        g_cplObsSum[0] += dobs[0] - curK(0) * real[0];
        g_cplObsSum[1] += dobs[1] - curK(1) * real[1];
    } else {
        g_cplObsSum[0] = g_cplObsSum[1] = 0;
    }
    static int lastMode = -1;
    static int lastVeh = -1;
    static int stable = 0;
    if (g_cplMode != lastMode || static_cast<int>(g_inVeh) != lastVeh) {
        lastMode = g_cplMode;
        lastVeh = static_cast<int>(g_inVeh);
        stable = 0;
    } else if (stable < 100000) {
        stable++;
    }
    if (!(want && allowed) && g_cplCal >= 0) {
        g_cplCal = -1;
    }
    if (g_cplCal >= 0 && stable < 5) {
        g_cplCal = -1;  // the camera changed under us: start over later
    }
    if (want && allowed && (g_kY == 0.0f || g_kP == 0.0f) && g_cplCal < 0 && g_frame >= g_cplNextCal && stable >= 150) {
        g_cplCal = 0;
        g_cplSumObs[0] = g_cplSumObs[1] = g_cplSumPx[0] = g_cplSumPx[1] = 0;
        g_cplSumReal[0] = g_cplSumReal[1] = 0;
        logf("couple: calibrating mouse sensitivity (the view will wobble for a moment, keep the mouse still)");
    }
    if (g_cplCal >= 0) {
        float const px = (g_cplCal < 10) ? 8.0f : 0.0f;  // small pulse (~11 deg): stays clear of the game's pitch limit
        g_cplPend[0] += px;
        g_cplPend[1] += px;
        for (int a = 0; a < 2; a++) {
            g_cplSumPx[a] += px + real[a];
            g_cplSumReal[a] += real[a];
            g_cplSumObs[a] += dobs[a];
        }
        if (++g_cplCal >= 45) {
            g_cplCal = -1;
            if (std::fabs(g_cplSumReal[0]) > 15.0 ||
                std::fabs(g_cplSumReal[1]) > 15.0) {  // the mouse moved: retry soon
                logf("couple: calibration discarded (mouse moved %.0f / %.0f px), retrying", g_cplSumReal[0],
                     g_cplSumReal[1]);
                g_cplNextCal = g_frame + 120;
                return;
            }
            if (std::fabs(g_cplSumPx[0]) < 40 || std::fabs(g_cplSumPx[1]) < 40) {
                return;
            }
            const float ky = static_cast<float>(g_cplSumObs[0] / g_cplSumPx[0]);
            float kp = static_cast<float>(g_cplSumObs[1] / g_cplSumPx[1]);
            logf(
                "couple: calibration (camera mode %d) yaw %.6f rad/px pitch %.6f rad/px (observed %.4f / %.4f rad for %.0f / %.0f px)",
                g_cplMode, ky, kp, g_cplSumObs[0], g_cplSumObs[1], g_cplSumPx[0], g_cplSumPx[1]);
            g_cplRecal = false;
            if (std::fabs(ky) < 8e-4f || std::fabs(ky) > 8e-3f) {
                logf(
                    "couple: implausible or no response from the game (menu, paused, camera limit?) -> trying again in about 10 s");
                g_cplNextCal = g_frame + 600;
                return;
            }
            // Yaw and pitch sensitivity are equal in this game (opposite sign); a pitch that disagrees was cut short by
            // the pitch limit.
            const float rat = std::fabs(kp) / std::fabs(ky);
            if (!(rat > 0.7f && rat < 1.4f)) {
                logf("couple: pitch sensitivity disagrees with yaw (ratio %.2f, pitch limit?) -> using the yaw value",
                     rat);
                kp = (kp > 0.0f ? 1.0f : -1.0f) * std::fabs(ky);
                if (std::fabs(kp) < 1e-9f) {
                    kp = -std::fabs(ky);
                }
            }
            g_kY = ky;
            g_kP = kp;
            memset(g_modeK, 0, sizeof g_modeK);
            g_modeK[g_cplMode][0] = ky;
            g_modeK[g_cplMode][1] = kp;
            g_cplI[0] = ky * static_cast<float>(g_cplSumPx[0]);
            g_cplI[1] = kp * static_cast<float>(g_cplSumPx[1]);
            histFill(g_cplHist[0], g_cplI[0]);
            histFill(g_cplHist[1], g_cplI[1]);
            g_fpOver = 0.0f;
            saveSettings();
        }
        return;
    }
    if (g_kY == 0.0f || g_kP == 0.0f) {
        return;
    }
    if (!want && std::fabs(g_cplI[0]) < 0.003f && std::fabs(g_cplI[1]) < 0.003f) {
        g_cplI[0] = g_cplI[1] = 0;
        g_fpOver = 0.0f;
        return;
    }
    if (!g_fpAct) {
        g_fpOver = 0.0f;
    }

    // Adaptive sensitivity: the game's mouse-to-rotation gain differs per camera mode. Regress the observed rotation
    // against the mouse pixels delivered (injected + real) over blocks of 3 frames (absorbs the event/camera latency);
    // blocks where the game clearly did not follow (a pitch limit) are not used for the gain, and feed the first-person
    // pitch overflow instead.
    {
        const int m = g_cplMode;
        const float pxRaw[2] = {g_cplInjPrev[0] + real[0], g_cplInjPrev[1] + real[1]};
        histPush(g_pxHist[0], pxRaw[0]);
        histPush(g_pxHist[1], pxRaw[1]);
        // pxRaw already carries last frame's injection, so the game shows it (delay - 1) frames after that
        const float pxIn[2] = {histAt(g_pxHist[0], g_cplLag - 1.0f), histAt(g_pxHist[1], g_cplLag - 1.0f)};
        g_cplInjPrev[0] = g_cplInjPrev[1] = 0;
        for (int a = 0; a < 2; a++) {
            g_blkPx[a] += pxIn[a];
            g_blkObs[a] += dobs[a];
        }
        // in the cockpit the observed camera rotation includes the vehicle's own turn: learn only while the cab is not
        // turning
        const bool cabLocked = m == 2 && g_lockUse;
        if (cabLocked && g_cabDR > 0.0006f) {
            g_blkVeh = true;
        }
        if (++g_blkN >= 3) {
            const bool skipBlk = g_blkVeh;
            g_blkVeh = false;
            for (int a = 0; a < 2; a++) {
                const float kk = curK(a);
                const float e = kk * g_blkPx[a];
                if (!skipBlk && std::fabs(e) > 0.004f) {
                    const float ratio = g_blkObs[a] / e;
                    if (ratio > 0.4f && ratio < 2.5f) {
                        g_modeSxy[m][a] += static_cast<double>(g_blkObs[a]) * g_blkPx[a];
                        g_modeSxx[m][a] += static_cast<double>(g_blkPx[a]) * g_blkPx[a];
                    } else if (a == 1 && g_fpAct && ratio > -0.5f && ratio <= 0.4f) {
                        g_fpOver = clampf(g_fpOver + (e - g_blkObs[a]), -1.2f, 1.2f);
                    }
                }
            }
            g_blkPx[0] = g_blkPx[1] = g_blkObs[0] = g_blkObs[1] = 0;
            g_blkN = 0;
            if (++g_modeBlk[m] >= 40) {
                for (int a = 0; a < 2; a++) {
                    if (g_modeSxx[m][a] > 3000.0) {
                        const float kk = curK(a);
                        const float kn = static_cast<float>(g_modeSxy[m][a] / g_modeSxx[m][a]);
                        if (kn * kk > 0.0f && std::fabs(kn / kk) > 0.5f && std::fabs(kn / kk) < 2.0f) {
                            float knew = kk + 0.5f * (kn - kk);
                            if (a == 1) {
                                const float lo = 0.85f * std::fabs(g_kY);
                                const float hi = 1.15f * std::fabs(g_kY);
                                const float mag = clampf(std::fabs(knew), lo, hi);
                                knew = knew < 0 ? -mag : mag;
                            }
                            if (std::fabs(knew - kk) > 0.02f * std::fabs(kk)) {
                                logf("couple: sensitivity (mode %d, %s) %.6f -> %.6f rad/px", m,
                                     (a != 0) ? "pitch" : "yaw", kk, knew);
                            }
                            // Rescaling the turn already applied makes that estimate jump (3-6 deg with the head
                            // turned), and with the cab lock the view follows the estimate's change from frame to
                            // frame: the cabin jumped. With the lock, only new turns use the new value.
                            if (!cabLocked) {
                                g_cplI[a] *= knew / kk;
                                histScale(g_cplHist[a], knew / kk);
                                if (std::fabs(g_cplI[a] * (1.0f - kk / knew)) > 0.002f) {
                                    g_kRescale = 8;
                                }
                            }
                            g_modeK[m][a] = knew;
                        }
                    }
                    g_modeSxy[m][a] = g_modeSxx[m][a] = 0;
                }
                g_modeBlk[m] = 0;
            }
        }
    }
    const float Ibefore[2] = {g_cplI[0], g_cplI[1]};
    float tgtT[2] = {0, 0};
    float pxT[2] = {0, 0};
    if (g_couple || std::fabs(g_cplI[0]) >= 0.003f || std::fabs(g_cplI[1]) >= 0.003f) {
        const float dz = g_cplDead * static_cast<float>(kPi / 180.0);
        auto const zone = [dz](float h) {
            return h > dz ? h - dz : (h < -dz ? h + dz : 0.0f);
        };
        const bool act = g_couple && allowed;
        // the game stops the cockpit camera at ~91 deg; asking for more makes the turn estimate run ahead of the game
        const float yawLim = g_cplMode == 2 ? 1.536f : 10.0f;
        // Pitch: first person on foot always follows the head. The game culls the ground and water against its own
        // camera, so with "horizontal only" a game camera tilted up (stick / mouse) while the head looked down left
        // most of the view culled. The view removes the injected pitch again (g_cplIa), and the game's pitch limit is
        // covered by the first-person overflow.
        const bool pitchOn =
            act && (g_fpAct || (g_cplAxes == 0 && g_cplMode != 0));  // on-foot third person: horizontal only
        const float target[2] = {act ? clampf(zone(headYaw), -yawLim, yawLim) : 0.0f, pitchOn ? zone(headPitch) : 0.0f};
        for (int a = 0; a < 2; a++) {
            const float k = curK(a);
            const float px = clampf(0.5f * (target[a] - g_cplI[a]) / k, -300.0f, 300.0f);
            g_cplPend[a] += px;
            g_cplI[a] += k * px;
            g_cplInjPrev[a] = px;
            tgtT[a] = target[a];
            pxT[a] = px;
        }
    } else {
        g_cplI[0] = g_cplI[1] = 0;
    }
    if ((g_couple && allowed) || g_fpAct) {
        coupleTrace(headYaw, headPitch, tgtT, pxT, Ibefore, dobs, real);
    }
    if (((g_couple && allowed) || g_fpAct) && (g_frame % 120) == 0) {
        logf(
            "couple: mode %d k=%.5f/%.5f head yaw %.1f pitch %.1f deg, injected rotation %.1f / %.1f deg, game cam pos (%.2f %.2f %.2f), fp pitch overflow %.1f deg",
            g_cplMode, curK(0), curK(1), headYaw * 57.2958f, headPitch * 57.2958f, g_cplI[0] * 57.2958f,
            g_cplI[1] * 57.2958f, g_fpCam[0], g_fpCam[1], g_fpCam[2], g_fpOver * 57.2958f);
    }
}
