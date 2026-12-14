// render/camera_patch.inl - the camera block patch that rebuilds the game camera from the headset (patchCameraBlockXR).
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.

// First person on foot: the eye offset from the game camera to the character's head (fpP, world axes).
static void firstPersonEye(const float *f, float (&fpP)[3]) {
    if (g_fpAct) {
        g_fpDist = f[27];
        if (g_fpHave) {  // eye = character origin + head height (+ forward offset); the character is tracked in world
                         // space, so it stays right even though the game camera moves with the mouse
            for (int j = 0; j < 3; j++) {
                g_fpPiv[j] = g_fpWorld[j] - f[64 + j];
                fpP[j] = g_fpPiv[j] + g_fpFw[j] * g_fpFwd;
            }
            fpP[1] += g_fpUp;
            g_fpValid = true;
        }
    }
}

// Remove the rotation the game camera took through injected mouse movement, exactly as the game applied it:
// yaw about the WORLD up axis, pitch about the camera's own right axis (V_base = Rx(Ip) * V * Ry(phi)).
// dp: where the eye would have been had the camera not orbited its pivot (world offset from the game camera).
static void removeInjectedTurn(const float *f, float (&Vg)[3][3], float (&dp)[3]) {
    const float *fwv = &Vg[2][0];  // back axis; forward = -back
    const float sgn = (Vg[0][0] * (-fwv[2]) - Vg[0][2] * (-fwv[0])) >= 0.0f
                          ? 1.0f
                          : -1.0f;  // which way a +y rotation turns relative to "right"
    const float ph = g_cplIa[0] * sgn;
    const float cy = std::cos(ph);
    const float sy = std::sin(ph);
    const float Ry[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}};
    {  // the camera orbited a pivot straight ahead of it by the injected yaw: put the eye back where it would have been
        float fx = -Vg[2][0];
        float fz = -Vg[2][2];
        const float hl = std::sqrt(fx * fx + fz * fz);
        if (g_cplMode == 0 && g_fpHave && !g_fpAct) {  // on-foot third person: orbit about the tracked character
            const float dx = f[64] - g_fpWorld[0];
            const float dz = f[66] - g_fpWorld[2];
            dp[0] = (cy * dx - sy * dz) - dx;
            dp[2] = (sy * dx + cy * dz) - dz;
        } else if (hl > 0.2f && g_pivR != 0.0f) {
            fx /= hl;
            fz /= hl;
            const float rx = cy * fx - sy * fz;
            const float rz = sy * fx + cy * fz;  // forward rotated back by the injected yaw
            dp[0] = -g_pivR * (rx - fx);
            dp[2] = -g_pivR * (rz - fz);
        }
    }
    float T[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            float acc = 0;
            for (int k = 0; k < 3; k++) {
                acc += Vg[i][k] * Ry[k][j];
            }
            T[i][j] = acc;
        }
    }
    const float cp = std::cos(g_cplIa[1]);
    const float sp = std::sin(g_cplIa[1]);
    const float Mx[3][3] = {{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            float acc = 0;
            for (int k = 0; k < 3; k++) {
                acc += Mx[i][k] * T[k][j];
            }
            Vg[i][j] = acc;
        }
    }
}

// The pitch and horizon roll offsets of the settings.
static void pitchAndRoll(float (&Vg)[3][3]) {
    {  // pitch offset: tilt the game camera about its own right axis by the pitch offset
        const float alpha = (g_pitchOff + (g_fpValid ? g_fpPitch : 0.0f)) * static_cast<float>(kPi / 180.0) +
                            (g_fpValid ? g_fpOverS : 0.0f);
        if (std::fabs(alpha) > 1e-4f) {
            const float c = std::cos(alpha);
            const float sn = std::sin(alpha);
            for (int j = 0; j < 3; j++) {
                const float r1 = Vg[1][j];
                const float r2 = Vg[2][j];
                Vg[1][j] = c * r1 + sn * r2;
                Vg[2][j] = -sn * r1 + c * r2;
            }
        }
    }
    if (std::fabs(g_rollOff) >
        1e-3f) {  // horizon roll: turn the camera about its own forward axis (positive: the view turns clockwise)
        const float be = g_rollOff * static_cast<float>(kPi / 180.0);
        const float c = std::cos(be);
        const float sn = std::sin(be);
        for (int j = 0; j < 3; j++) {
            const float r0 = Vg[0][j];
            const float r1 = Vg[1][j];
            Vg[0][j] = c * r0 + sn * r1;
            Vg[1][j] = -sn * r0 + c * r1;
        }
    }
}

// The eye's view (headset rotation Qr on top of the game camera Vg, eye offset ev) written into the camera block, with
// this eye's projection.
static void writeCameraBlock(float *f, int eye, bool patchCamPos, const float (&Vg)[3][3], const float (&ev)[3],
                             const float (&ev0)[3], const float *Qr) {
    float Ve[3][3];
    float t[3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            float acc = 0;
            for (int k = 0; k < 3; k++) {
                acc += Qr[k * 3 + i] * Vg[k][j];
            }
            Ve[i][j] = acc;
        }
    }
    for (int i = 0; i < 3; i++) {
        float acc = 0;
        for (int k = 0; k < 3; k++) {
            acc += Qr[k * 3 + i] * ev[k];
        }
        t[i] = -acc;
    }
    float a;
    float c;
    float sx;
    float sy;
    frustumParams(eye, a, c, sx, sy);
    const float nearP = f[14];

    memcpy(g_M, f, sizeof g_M);  // original M, for validating per-draw MVPs
    float M[16];
    for (int j = 0; j < 3; j++) {
        M[4 * j + 0] = a * Ve[0][j] - sx * Ve[2][j];
        M[4 * j + 1] = c * Ve[1][j] - sy * Ve[2][j];
        M[4 * j + 2] = 0.0f;
        M[4 * j + 3] = -Ve[2][j];
    }
    M[12] = a * t[0] - sx * t[2];
    M[13] = c * t[1] - sy * t[2];
    M[14] = nearP;
    M[15] = -t[2];
    memcpy(g_Mnew, M, sizeof M);

    for (int i = 0; i < 3; i++) {  // camera world position += Vg^T * e
        float acc = 0;
        for (int k = 0; k < 3; k++) {
            acc += Vg[k][i] * ev[k];
        }
        if (patchCamPos && eye == 0) {
            float a2 = 0;
            for (int k = 0; k < 3; k++) {
                a2 += Vg[k][i] * (ev[k] - ev0[k]);
            }
            g_eyeBase[i] = f[64 + i] + a2;
        }
        if (patchCamPos) {
            f[64 + i] += acc;
        }
        if (!patchCamPos) {
            g_eyeOffW[eye & 1][i] = acc;  // depthless passes (post) move camWorld themselves and draw no water
        }
        g_vwOff[eye & 1][i] = acc;  // v0.10.0: for placing things in the game world on compositor layers
    }
    {  // v0.10.0: this eye's view and the headset pose it was rendered for (world <-> headset for the music player in
       // the cab)
        const int e = eye & 1;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                g_vwVe[e][i * 3 + j] = Ve[i][j];
            }
        }
        const vrxr::Eye &xe = vrxr::eye(e);
        memcpy(g_vwEyeP[e], xe.p, sizeof g_vwEyeP[e]);
        memcpy(g_vwEyeQ[e], xe.q, sizeof g_vwEyeQ[e]);
        g_vwFrame[e] = g_frame;
    }
    memcpy(f, M, sizeof M);  // view-projection
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            f[48 + 4 * j + i] = Ve[i][j];  // view rotation
        }
    }
    // Floats 16..31 are the game's invViewProj, but its shaders (water, sky, outlines) only cast rays with columns 0, 1
    // and 3 and divide by their w, which the game's finite far plane keeps non-zero. The exact inverse of this eye's
    // infinite-far matrix has w = 0 there (v0.9.50 wrote it: NaN outlines turned vehicles and trees black), so only the
    // ray basis is replaced.
    for (int j = 0; j < 3; j++) {
        f[28 + j] = -Ve[2][j] - (sx / a) * Ve[0][j] - (sy / c) * Ve[1][j];
        f[16 + j] = Ve[0][j] / a;
        f[20 + j] = Ve[1][j] / c;
    }  // centre ray, ray basis
}

// The game's own camera (src/gamecam): this frame's camera before the mod changes the block, and the eyes as rendered
// in the last frame, from which it works out the field of view the game must cull with.
static void followGameCamera(const float *block) {
    constexpr unsigned long long kRecentFrames = 2;  // eyes rendered this long ago still describe the view
    gamecam::Observed seen = gamecam::observe(block);
    seen.frame = g_frame;
    seen.inVehicle = g_inVeh;
    seen.cameraMode = g_cplMode;
    gamecam::EyeViews eyes{};
    eyes.valid = true;
    for (std::size_t eye = 0; eye < 2; eye++) {
        memcpy(eyes.view[eye], g_vwVe[eye], sizeof eyes.view[eye]);
        eyes.tanH[eye] = g_xe[eye].tanH;
        eyes.tanV[eye] = g_xe[eye].tanV;
        eyes.valid = eyes.valid && g_vwFrame[eye] != ~0ull && g_frame - g_vwFrame[eye] <= kRecentFrames;
    }
    gamecam::onCameraBlock(seen, eyes, g_xrOk && !g_flat && !g_flatOnly);
}

// With direct control the block shows the direction the mod wrote into the game camera, where the headset looks.
// Everything below builds the view on the game's own direction (which the mouse and stick turn), so that goes back in.
// The view-projection (f[0..15]) stays as the game made it: the per-draw blocks were built with it.
static void restoreGameRotation(float *block) {
    float view[gamecam::kMatrixFloats];
    if (!gamecam::gameRotation(gamecam::observe(block), view)) {
        return;
    }
    for (std::size_t row = 0; row < 3; row++) {
        for (std::size_t col = 0; col < 3; col++) {
            block[gamecam::kBlockViewRotation + gamecam::kBlockColumn * col + row] = view[row * 3 + col];
        }
    }
}

// OpenXR mode: rebuild the whole camera from the headset pose.
//   V_eye = Q^T * V_game, eye offset in view space e (recentered head frame), M' = P_sym * [V_eye | -Q^T e].
// P_sym is the same reversed-Z infinite projection the game uses (near kept), with the headset's symmetric frustum.
// Water: water_fs (and its patch / flow / culvert variants) casts a ray from camWorld through the ray basis, intersects
// the water plane and writes its own depth through viewProj. camWorld is the game camera, which in first person is the
// chase camera metres from the eye, so the surface landed at the wrong depth and vanished behind the ground. Only for
// those pipelines the fragment camera block is rebased onto the eye: camWorld += eye offset and viewProj takes
// positions relative to the eye. Everything else keeps the game camera as its origin (the game draws much of the world
// relative to it).
static bool patchCameraBlockXR(float *f, int eye, bool patchCamPos) {
    if (!isCameraBlock(f)) {
        return false;
    }
    if (eye == 0) {
        followGameCamera(f);  // the block as the game rendered with it
    }
    restoreGameRotation(f);
    const XrEyeData &xe = g_xe[eye];
    g_obsF5 = f[5];
    g_obsF0 = f[0];
    g_obsStamp = g_frame;  // what FOV the game itself used this frame
    if (eye == 0) {
        recordCameraBlock(f);  // diagnostics: every camera block of the frame (the trace shows whether they all agree)
    }
    if (eye == 0) {
        detectGameStep(f);
        g_fpCam[0] = f[64];
        g_fpCam[1] = f[65];
        g_fpCam[2] = f[66];
        detectVehicle(f);
        g_fpAct = g_fpOn && !g_inVeh;
        learnOrbitRadius(f);
    }
    float Vg[3][3];
    float ev[3] = {xe.ev[0], xe.ev[1] + g_heightOff, xe.ev[2]};
    const float ev0[3] = {ev[0], ev[1], ev[2]};
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Vg[i][j] = f[48 + 4 * j + i];
        }
    }
    const float *Qr = xe.Q;
    float fpP[3] = {0, 0, 0};
    float dp[3] = {0, 0, 0};  // world offset of the eye from the game camera (orbit swing-back, vertical smoothing)
    g_fpValid = false;
    if (eye == 0) {
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                g_cplVg[i * 3 + j] = Vg[i][j];
            }
        }
        g_cplNew = true;
        g_cplMode = f[27] < 6.0f ? 0 : (f[27] < 15.0f ? 1 : 2);
        g_camF27 = f[27];
    }
    if (eye == 0) {
        for (int j = 0; j < 3; j++) {
            g_fpFw[j] = -Vg[2][j];
        }
    }
    firstPersonEye(f, fpP);
    if (g_cplIa[0] != 0.0f || g_cplIa[1] != 0.0f) {
        removeInjectedTurn(f, Vg, dp);
    }
    if (eye == 0) {
        for (int j = 0; j < 3; j++) {
            g_dpW[j] = g_fpValid ? 0.0f : dp[j];
        }
    }
    if (eye == 0) {  // vehicle pose for the SimHub output (game rotation without the head-coupling injection)
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                g_simVg[i * 3 + j] = Vg[i][j];
            }
        }
        g_simNew = true;
        g_rotLockOn = false;
    }
    float Rcb[9];  // this frame's game camera (head coupling removed), world <- camera
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Rcb[i * 3 + j] = Vg[j][i];
        }
    }
    float Rcb0[9];
    float tkR[9];
    float tkD[3] = {0, 0, 0};  // v0.9.84: carried pose, step-predicted cab and eye offset
    memcpy(Rcb0, Rcb, sizeof Rcb0);
    bool tkOk = false;
    bool cfUsed = false;  // v0.9.85: tkR / tkD are this frame's measured cab (not a prediction)
    if (g_posLock > 0 && g_inVeh && g_lockUse) {
        // The head-coupling estimate can be wrong by many degrees for a few frames (the game stops turning its cockpit
        // camera at about 91 degrees; after the VR menu closes the coupling catches up a large turn). Then the game
        // camera jumps against the cab; use the measured cab pose instead and treat the camera as where the cab says it
        // is.
        const bool jump = cabCameraJump(eye, Rcb);
        memcpy(Rcb0, Rcb, sizeof Rcb0);
        // v0.9.84: predict the cab for this frame from the game steps instead of carrying it on the game camera minus
        // the head-coupling estimate. On a repeated frame the cab has not moved (last measured pose exact); on a game
        // step it moved one step (the last step's turn). The game camera's place in the cab follows from its real turn
        // against the cab (orbit about its pivot), so neither the coupling estimate nor the 60/72 Hz pattern enters the
        // eye position or the view rotation.
        cabFromThisFramesParts(jump, Rcb, Rcb0, tkR, tkD, tkOk, cfUsed);
        cabFromStepPrediction(jump, Rcb, Rcb0, tkR, tkD, tkOk);
        cabMeasuredBlend(eye, jump, cfUsed, Rcb);
    }
    if (g_rotLock && g_posLock > 0 && g_inVeh && g_lockUse && g_cplMode == 2) {
        cabRotationLock(eye, Rcb, Vg);
    }
    if (eye == 0) {
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                g_viewVg[i * 3 + j] = Vg[i][j];
            }
        }
    }
    if (g_posLock > 0 && g_inVeh && g_lockUse) {
        cabPositionLock(eye, f, Vg, Rcb0, tkD, tkOk, cfUsed, dp, ev);
    }
    pitchAndRoll(Vg);
    if (!g_fpValid && (dp[0] != 0.0f || dp[1] != 0.0f || dp[2] != 0.0f)) {
        for (int i = 0; i < 3; i++) {
            float acc = 0;
            for (int j = 0; j < 3; j++) {
                acc += Vg[i][j] * dp[j];
            }
            ev[i] += acc;
        }
    }
    if (g_fpValid) {  // move the eye from the chase camera to the head: world offset fpP, in the (levelled) camera
                      // frame
        for (int i = 0; i < 3; i++) {
            float acc = 0;
            for (int j = 0; j < 3; j++) {
                acc += Vg[i][j] * fpP[j];
            }
            ev[i] += acc;
        }
    }
    writeCameraBlock(f, eye, patchCamPos, Vg, ev, ev0, Qr);
    g_haveM = true;
    return true;
}
