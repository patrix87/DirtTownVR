// render/camera_frame.inl - once per frame from eye 0's camera block: game steps, vehicle detection, camera orbit
// radius. Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.

// Diagnostics: every camera block of the frame (the trace shows whether they all agree).
static void recordCameraBlock(const float *f) {
    if (g_blkFrame != g_frame) {
        g_blkFrame = g_frame;
        memcpy(g_blkPrev, g_blkRec, sizeof g_blkRec);
        g_blkNPrev = g_cbN;
        g_cbN = 0;
    }
    if (g_cbN < 6) {
        const float bx = f[48 + 2];
        const float by = f[48 + 6];
        const float bz = f[48 + 10];  // back axis of the view rotation
        g_blkRec[g_cbN++] = {f[5], f[27], std::atan2(-bx, bz) * 57.29578f,
                             std::asin(clampf(by, -1.0f, 1.0f)) * -57.29578f};
    }
}

// v0.9.84: game step detection, once per frame (the camera position only changes on the game's 60 Hz steps).
static void detectGameStep(const float *f) {
    static unsigned long long tkF = ~0ull;
    static float prevC[3] = {0, 0, 0};
    if (tkF != g_frame) {
        tkF = g_frame;
        g_tickNow = f[64] != prevC[0] || f[65] != prevC[1] || f[66] != prevC[2];
        prevC[0] = f[64];
        prevC[1] = f[65];
        prevC[2] = f[66];
        for (int j = 0; j < 3; j++) {
            g_tkFwdFrame[j] = -f[48 + 4 * j + 2];
        }
    }
}

// Vehicle detection, once per game frame. The chase-camera parameter f[27] is ~3.33 on foot and ~20 in vehicles, but it
// lags the camera flight, so two more signals are used: the camera being far from the tracked character, and the
// character no longer being drawn. First person is suspended in vehicles and comes back on foot.
static void detectVehicle(const float *f) {
    if (g_vehLastFrame != g_frame) {
        g_vehLastFrame = g_frame;
        float dist = 0.0f;
        if (g_fpHave) {
            float d2 = 0;
            for (int j = 0; j < 3; j++) {
                const float d = g_fpWorld[j] - f[64 + j];
                d2 += d * d;
            }
            dist = std::sqrt(d2);
        }
        const bool hi = f[27] > 6.0f;
        g_vehCount = hi ? (g_vehCount < 1000 ? g_vehCount + 1 : g_vehCount) : 0;
        g_onFootCnt = hi ? 0 : (g_onFootCnt < 1000 ? g_onFootCnt + 1 : g_onFootCnt);
        g_vehFar = (g_fpHave && dist > 9.0f) ? (g_vehFar < 1000 ? g_vehFar + 1 : g_vehFar) : 0;
        bool inVeh = g_inVeh;
        const char *why = "";
        if (!inVeh) {
            if (g_vehCount >= 4) {
                inVeh = true;
                why = "chase camera parameter";
            } else if (g_vehFar >= 6) {
                inVeh = true;
                why = "camera far from the character";
            } else if (g_fpSeen && g_fpMiss >= 30) {
                inVeh = true;
                why = "character no longer drawn";
            }
        } else if (g_onFootCnt >= 10 && g_fpHave && g_fpMiss <= 5 && dist < 8.0f) {
            inVeh = false;
        }
        if (inVeh != g_inVeh) {
            g_inVeh = inVeh;
            if (inVeh) {
                g_vehEnterFrame = g_frame;
            }
            g_simDisc++;
            if (inVeh) {
                g_fpHave = false;
                g_fpSeen = false;
                g_fpMiss = 0;
            }
            logf("vehicle: %s (%s, camera f[27]=%.2f, character distance %.1f m)", inVeh ? "entered" : "left",
                 inVeh ? why : "back on foot", f[27], dist);
        }
    }
}

// The camera mode from the game's near plane: f[27] is 1 / near, 3.33 on foot and in a vehicle's chase camera, 20 in
// the cockpit. In the cockpit the game takes the chase camera's near plane for moments (the stick's camera recenter,
// hard bumps); the cab tracking reset and the rotation lock let go, and the view snapped to the game's bouncing seat
// camera. While the cab lock still sees its reference part within reach of the camera, the camera is in the cab,
// whatever its near plane. A real switch to the chase camera puts it metres away.
static int cameraMode(const float *block) {
    constexpr std::size_t kInvNearAt = 27;  // 1 / near: the inverse projection's element in the block
    constexpr float kChaseInvNear = 6.0f;   // below: near plane over 0.17 m
    constexpr float kMidInvNear = 15.0f;
    constexpr float kCabReachM = 2.5f;  // the reference part is 0.7 to 1.5 m from the eye in the cab
    const int byNear = block[kInvNearAt] < kChaseInvNear ? 0 : (block[kInvNearAt] < kMidInvNear ? 1 : 2);
    if (byNear == 2 || g_cplMode != 2 || !g_inVeh || !g_lockUse) {
        return byNear;
    }
    const float *ref = g_refPrev.t;  // camera-relative, world axes, metres
    const float distance = std::sqrt(ref[0] * ref[0] + ref[1] * ref[1] + ref[2] * ref[2]);
    return distance < kCabReachM ? 2 : byNear;
}

// How far does the game camera swing sideways when the injected yaw turns it? (orbit radius around a pivot straight
// ahead of the camera)
static void learnOrbitRadius(const float *f) {
    float fh[2] = {-f[50], -f[58]};
    const float hl = std::sqrt(fh[0] * fh[0] + fh[1] * fh[1]);
    if (hl > 0.2f) {
        fh[0] /= hl;
        fh[1] /= hl;
        const float sg = (f[48] * (-f[58]) - f[56] * (-f[50])) >= 0.0f ? 1.0f : -1.0f;
        const int m = f[27] < 6.0f ? 0 : (f[27] < 15.0f ? 1 : 2);
        if (g_regHave && g_regMode == m) {
            const float dph = (g_cplIa[0] - g_regIaPrev) * sg;
            if (std::fabs(dph) > 1e-4f && std::fabs(dph) < 0.3f) {
                const float cy = std::cos(dph);
                const float sy = std::sin(dph);
                const float ux = -((cy - 1.0f) * g_regFwd[0] + sy * g_regFwd[1]);
                const float uz = -(-sy * g_regFwd[0] + (cy - 1.0f) * g_regFwd[1]);
                const float dx = f[64] - g_regPos[0];
                const float dz = f[66] - g_regPos[2];
                if (std::fabs(dx) < 1.0f && std::fabs(dz) < 1.0f) {
                    g_regSxy[m] = g_regSxy[m] * 0.998 + static_cast<double>(dx * ux + dz * uz);
                    g_regSxx[m] = g_regSxx[m] * 0.998 + static_cast<double>(ux * ux + uz * uz);
                }
            }
        }
        g_regHave = true;
        g_regMode = m;
        g_regIaPrev = g_cplIa[0];
        g_regPos[0] = f[64];
        g_regPos[1] = f[65];
        g_regPos[2] = f[66];
        g_regFwd[0] = fh[0];
        g_regFwd[1] = fh[1];
        g_pivR = clampf(static_cast<float>(g_regSxy[m] / (g_regSxx[m] + 2e-4)), -1.0f,
                        15.0f);  // negative: the pivot is behind the camera (cockpit view: the head turns about a point
                                 // ~10 cm behind the eye)
        static float lastLog = 1e9f;
        if ((g_frame % 240) == 0 && std::fabs(g_cplIa[0]) > 0.05f && std::fabs(g_pivR - lastLog) > 0.05f) {
            lastLog = g_pivR;
            logf("couple: camera orbit radius (mode %d) %.2f m", m, g_pivR);
        }
    }
}
