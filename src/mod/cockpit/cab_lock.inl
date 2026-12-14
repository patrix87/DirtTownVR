// cockpit/cab_lock.inl - cockpit lock: picking and tracking the cab each frame (labFrame), and what follows from the
// cab pose. Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.

// v0.9.84: the measured frame's camera in the cab part's frame, and the cab's turn per game step.
static void cabStepState(const RefPose &cur) {
    static float Rprev[9];
    static unsigned long long prevF = 0;
    static bool havePrev = false;
    const float *R = cur.R;
    for (int k = 0; k < 3; k++) {
        g_tkPos[k] = -(R[0 * 3 + k] * cur.t[0] + R[1 * 3 + k] * cur.t[1] + R[2 * 3 + k] * cur.t[2]);
    }
    if (g_tickNow) {  // the measured frame was a game step (g_tickNow still describes it here)
        float fP[3];
        float uP[3];
        for (int k = 0; k < 3; k++) {
            fP[k] = R[0 * 3 + k] * g_tkFwdFrame[0] + R[1 * 3 + k] * g_tkFwdFrame[1] + R[2 * 3 + k] * g_tkFwdFrame[2];
            uP[k] = R[1 * 3 + k];  // world up in the part frame
        }
        const float du = fP[0] * uP[0] + fP[1] * uP[1] + fP[2] * uP[2];
        for (int k = 0; k < 3; k++) {
            fP[k] -= du * uP[k];
        }
        const float l = std::sqrt(fP[0] * fP[0] + fP[1] * fP[1] + fP[2] * fP[2]);
        if (l > 0.2f) {
            for (int k = 0; k < 3; k++) {
                g_tkFwdP[k] = fP[k] / l;
            }
            g_tkFwdOk = true;
        }
        if (havePrev && prevF + 1 == g_frame) {
            float Rt[9];
            float dR[9];
            m3tr(Rprev, Rt);
            m3mul(R, Rt, dR);
            if (matAngle(R, Rprev) < 0.05f) {
                memcpy(g_tkDR, dR, sizeof dR);
                g_tkDROk = true;
            }  // one game step of a sane size (under ~3 deg)
        }
    }
    memcpy(Rprev, R, sizeof Rprev);
    prevF = g_frame;
    havePrev = true;
    g_tkValid = true;
}

// Is the vehicle standing still? (speed and turn rate of the cab, smoothed)
static void cabStillness(bool haveCab) {
    static float prevW[3] = {0, 0, 0};
    static bool havePrevW = false;
    const float dx = g_refWorld[0] - prevW[0];
    const float dy = g_refWorld[1] - prevW[1];
    const float dz = g_refWorld[2] - prevW[2];
    const float v = havePrevW && haveCab ? std::sqrt(dx * dx + dy * dy + dz * dz) * 90.0f : 1.0f;
    const float w = (havePrevW && haveCab ? matAngle(g_refPrev.R, g_refPrev2.R) : 1.0f) * 90.0f;  // rad/s
    g_cabSpdE = 0.9f * g_cabSpdE + 0.1f * (v > 20.0f ? 20.0f : v);
    g_cabTurnE = 0.9f * g_cabTurnE + 0.1f * (w > 5.0f ? 5.0f : w);
    g_cabStillN = (g_cabSpdE < 0.15f && g_cabTurnE < 0.03f) ? g_cabStillN + 1 : 0;
    memcpy(prevW, g_refWorld, sizeof prevW);
    havePrevW = true;
}

// ~1.5 s average: keeps the slow relation between camera and vehicle, drops the fast shake. Only while the vehicle
// stands still: when driving, the game's cockpit camera is not rigid in the cab (it lags and smooths over bumps and
// turns, up to 15 degrees of pitch in the full game), and learning from it made the view follow that wobble. q: this
// frame's camera rotation in the cab, o: this frame's eye spot in the cab.
static void cabLearnOffsets(float (&q)[4], const float (&o)[3]) {
    const bool still = g_cabStillN >= 45;
    {
        static int lastStill = -1;
        static int nLog = 0;
        if (static_cast<int>(still) != lastStill) {
            lastStill = static_cast<int>(still);
            if (nLog++ < 20) {
                logf("cab lock: eye-in-cab learning %s (vehicle %s)", still ? "on" : "paused",
                     still ? "standing still" : "moving");
            }
        }
    }
    const float al = still ? 0.0093f : 0.0f;
    // Rotation: the camera rotation here has the head coupling taken out by an estimate that is off by a degree or two
    // while the head turns fast. Do not learn from those frames; follow quickly when the real mouse turned the camera.
    const float dIa = std::fabs(g_cplIa[0] - g_rotLockIaPrev);
    g_rotLockIaPrev = g_cplIa[0];
    float alR = g_realRecent > 0
                    ? 0.15f
                    : ((dIa > 0.0015f || std::fabs(g_cplIa[0]) > 0.09f || std::fabs(g_cplIa[1]) > 0.09f || g_camJump)
                           ? 0.0f
                           : al);  // learn only with the head near straight ahead
    if (g_qoffHold) {  // v0.9.89: snapped to the cab's forward: keep it until the real mouse turns the camera
        if (g_realRecent > 0) {
            g_qoffHold = false;
            logf("cab lock: mouse turned the camera; view follows the game camera again");
        } else {
            alR = 0.0f;
        }
    }
    if (q[0] * g_lockQoff[0] + q[1] * g_lockQoff[1] + q[2] * g_lockQoff[2] + q[3] * g_lockQoff[3] < 0.0f) {
        for (int k = 0; k < 4; k++) {
            q[k] = -q[k];
        }
    }
    if (g_realRecent == 0 && alR > 0.0f) {
        // v0.9.75: the slow learning only absorbs small drift. In the articulated wheel loader the game's cockpit
        // camera does not turn with the cab when steering, so after every turn the camera-in-cab relation was off by
        // the turn and the learning slowly turned the view back (1-2 s after stopping, over ~3 s). Loaders: no passive
        // rotation learning at all; others: only while the difference is under 3 degrees. A real mouse turn is still
        // followed quickly (above).
        const float dq = q[0] * g_lockQoff[0] + q[1] * g_lockQoff[1] + q[2] * g_lockQoff[2] + q[3] * g_lockQoff[3];
        const float dAng = 2.0f * std::acos(dq > 1.0f ? 1.0f : dq);
        const bool loader = vehEffective() == 1;
        g_lockDbgQ = dAng * 57.2958f;
        if (loader || dAng > 0.052f) {
            static int nSkip = 0;
            static unsigned long long lastLog = 0;
            if (dAng > 0.035f && nSkip < 20 && g_frame - lastLog > 900) {
                nSkip++;
                lastLog = g_frame;
                logf("cab lock: view rotation kept with the cab (game camera is %.1f deg off it%s; not learnt)",
                     dAng * 57.2958f, loader ? ", loader" : "");
            }
            alR = 0.0f;
        }
    }
    for (int k = 0; k < 4; k++) {
        g_lockQoff[k] = (1.0f - alR) * g_lockQoff[k] + alR * q[k];
    }
    quatNormalize(g_lockQoff);
    {  // v0.9.76: the eye-spot learning also only absorbs small differences (the loader's game camera shifts in the cab
       // when it bends)
        const float ddx = o[0] - g_lockO[0];
        const float ddy = o[1] - g_lockO[1];
        const float ddz = o[2] - g_lockO[2];
        const float dd = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz);
        float alO = al;
        const bool loaderO =
            vehEffective() == 1;  // v0.9.77: loaders learn no eye spot passively (even a 3 cm ease was felt)
        if (al > 0.0f && (dd > 0.04f || loaderO)) {
            static int nSk = 0;
            static unsigned long long lastL = 0;
            if (dd > 0.01f && nSk < 20 && g_frame - lastL > 900) {
                nSk++;
                lastL = g_frame;
                logf("cab lock: eye spot kept in the cab (game camera is %.2f m off it%s; not learnt)", dd,
                     loaderO ? ", loader" : "");
            }
            alO = 0.0f;
        }
        g_lockDbgO = dd;
        for (int k = 0; k < 3; k++) {
            g_lockO[k] = (1.0f - alO) * g_lockO[k] + alO * o[k];
        }
    }
}

// The game camera in the cab: its pose relative to the cab (carried into the next frame), and the slow camera-in-cab
// calibration (rotation and eye spot), taken at lock-in and learnt from then on.
static void cabCalibration(const RefPose &cur) {
    float Rcam[9];
    float Rrt[9];
    float Roff[9];
    float q[4];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Rcam[i * 3 + j] =
                g_simVg[j * 3 + i];  // camera orientation (world <- camera) = transpose of the view rotation
        }
    }
    m3tr(cur.R, Rrt);
    m3mul(Rrt, Rcam, Roff);
    {  // cab pose relative to the game camera of the same frame (used to carry it into the next frame)
        float Rct[9];
        m3tr(Rcam, Rct);
        m3mul(Rct, cur.R, g_lockRrel);
        for (int i = 0; i < 3; i++) {
            g_lockTc[i] = Rct[i * 3 + 0] * cur.t[0] + Rct[i * 3 + 1] * cur.t[1] + Rct[i * 3 + 2] * cur.t[2];
        }
    }
    matToQuat(Roff, q);
    // eye spot in the part frame: the game camera plus the swing-back the view applied (the game camera itself swings
    // ~10 cm when the head coupling turns it; learning that would make the lock fight the swing-back and the view slide
    // after every head turn)
    const float te[3] = {cur.t[0] - g_dpW[0], cur.t[1] - g_dpW[1], cur.t[2] - g_dpW[2]};
    const float o[3] = {-(Rrt[0] * te[0] + Rrt[1] * te[1] + Rrt[2] * te[2]),
                        -(Rrt[3] * te[0] + Rrt[4] * te[1] + Rrt[5] * te[2]),
                        -(Rrt[6] * te[0] + Rrt[7] * te[1] + Rrt[8] * te[2])};
    if (!g_lockInit) {
        memcpy(g_simC, Roff, sizeof Roff);  // calibration for the SimHub output: the camera frame at lock-in is taken
                                            // as the vehicle frame
        memcpy(g_lockQoff, q, sizeof q);
        memcpy(g_lockO, o, sizeof o);
        g_lockInit = true;
    } else {
        cabLearnOffsets(q, o);
    }
}

// The lock's output for this frame: whether it is in use, the backup cab pose, and the eye spot as an offset from the
// game camera.
static void cabLockOutput() {
    g_lockUse = g_lockInit && g_refTrkOk && g_refCnt >= 2 && g_refLost <= 8;
    g_cabDR = g_lockUse ? matAngle(g_refPrev.R, g_refPrev2.R) : -1.0f;
    g_simVehOk = g_lockUse;
    if (g_lockUse) {  // backup: the measured cab pose carried one frame on (used only when the game camera jumps
                      // against the cab)
        float Rt[9];
        float dR[9];
        m3tr(g_refPrev2.R, Rt);
        m3mul(g_refPrev.R, Rt, dR);
        m3mul(dR, g_refPrev.R, g_refExt);
        if (matAngle(g_refExt, g_refPrev.R) > 0.1f) {
            memcpy(g_refExt, g_refPrev.R, sizeof g_refExt);
        }
    }
    if (g_lockUse) {
        // No prediction. The game moves the vehicle in uneven steps (a 3-frame pattern at 90 Hz), so extrapolating the
        // cab pose from the last two frames shook the cab against the view. The cab pose is kept relative to the game
        // camera (measured last frame) and carried into this frame by the game camera itself, which moves exactly with
        // the cab in this frame's data.
        float dc[3];  // where the eye sits in the cab on average, as an offset from the game camera, in camera axes
        for (int i = 0; i < 3; i++) {
            dc[i] = g_lockRrel[i * 3 + 0] * g_lockO[0] + g_lockRrel[i * 3 + 1] * g_lockO[1] +
                    g_lockRrel[i * 3 + 2] * g_lockO[2] + g_lockTc[i];
        }
        const float dl = std::sqrt(dc[0] * dc[0] + dc[1] * dc[1] + dc[2] * dc[2]);
        if (dl < 0.5f) {
            for (int i = 0; i < 3; i++) {
                g_lockD[i] = 0.5f * g_lockD[i] + 0.5f * dc[i];  // light smoothing against the part-position noise
            }
        }
    } else {
        for (int i = 0; i < 3; i++) {
            g_lockD[i] *= 0.8f;
        }
    }
}

// Once per frame, before the new camera: find or track the cab from last frame's candidate parts, then everything that
// follows from its pose (game steps, standing still, the vehicle orientation for SimHub, the camera-in-cab
// calibration).
static void labFrame() {
    tpAnalyse();
    g_cfN = 0;  // set again below from this frame's cab group
    const int n = g_labN;
    g_labN = 0;
    const unsigned nAniso = g_labAniso;
    g_labAniso = 0;
    lockWhy(g_posLock <= 0 ? 0 : (!g_inVeh ? 1 : (g_lockUse ? 4 : (g_refTrkOk ? 3 : 2))));
    if (!((g_posLock > 0) && g_inVeh)) {
        g_lockD[0] = g_lockD[1] = g_lockD[2] = 0.0f;
        g_refTrkOk = false;
        g_refCnt = 0;
        g_lockInit = false;
        g_lockUse = false;
        return;
    }
    int pick = -1;
    bool haveCab = false;  // tracking: cab frame found from the member parts (not from a single draw)
    RefPose cab{};         // set by cabTrack when it finds the cab (haveCab)
    if (g_refTrkOk) {
        pick = cabTrack(n, cab, haveCab);
    } else {
        pick = cabLockIn(n, nAniso);
    }
    if (pick >= 0) {
        g_refLost = 0;
        RefPose cur{};
        if (haveCab) {
            cur = cab;
        } else {
            cabNewReference(n, pick, cur);
        }
        g_refTrk = cur;
        g_refTrkOk = true;
        g_refPrev2 = g_refPrev;
        g_refPrev = cur;
        for (int k = 0; k < 3; k++) {
            g_refWorld[k] =
                g_fpCam[k] +
                cur.t[k];  // world position of the part (camera position of that frame + camera-relative offset)
        }
        memcpy(g_cabMeasT, g_refWorld, sizeof g_cabMeasT);
        memcpy(g_cabMeasR, cur.R, sizeof g_cabMeasR);
        cabStepState(cur);
        cabStillness(haveCab);
        {  // vehicle orientation from the cab part (world <- part) * calibration; mouse look cannot move it
            float Rv[9];
            m3mul(cur.R, g_simC, Rv);
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) {
                    g_simVeh[i * 3 + j] = Rv[j * 3 + i];
                }
            }
        }
        if (g_refCnt < 2) {
            g_refCnt++;
        }
        cabCalibration(cur);
    }
    cabLockOutput();
}

// The cab lock's state in the log: how often the game camera jumped against the cab (every 600 frames, when it changed)
// and when the rotation lock starts or stops acting. Once per frame.
static void logCabLockState() {
    constexpr unsigned long long kJumpLogFrames = 600;
    static int loggedJumps = 0;
    if ((g_frame % kJumpLogFrames) == 0 && g_camJumpN != loggedJumps) {
        logf("cab lock: game camera jumped against the cab in %d frames so far (measured cab pose used there)",
             g_camJumpN);
        loggedJumps = g_camJumpN;
    }
    static int loggedRotationLock = -1;
    if (static_cast<int>(g_rotLockOn) != loggedRotationLock) {
        loggedRotationLock = static_cast<int>(g_rotLockOn);
        logf("cab rotation lock: %s (frame %llu)",
             g_rotLockOn ? "ACTIVE, view rotation from the cab part" : "not acting, view rotation from the game camera",
             static_cast<unsigned long long>(g_frame));
    }
}
