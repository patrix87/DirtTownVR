// core/settings_state.inl - the settings and the state of every feature.
// Part of vrprobe.cpp, which includes the files of src/mod in order as one translation unit.
// ---------------------------------------------------------------------------
// Settings (vrprobe.ini next to vrprobe.dll; edited by hand or through the in-VR panel)
// ---------------------------------------------------------------------------
static int g_keyRecenter = VK_F7, g_keyPanel = VK_F4;
static bool g_cabLevel =
    true;  // v0.9.86: cockpit view base keeps only the heading of the game camera in the cab (no tilt)
static float g_pitchOff = 0.0f;   // extra pitch in degrees (+ = look up)
static unsigned g_cabRefGen = 0;  // v0.9.93: counts new cab reference parts (each has its own axes, so its own up axis)
static bool g_gameClock =
    true;  // v0.9.88: steady game clock (game time moves in headset frame steps), ini game_clock_steady
static bool g_vehRecenter = false;  // v0.9.88: when getting into a vehicle, face the cab's forward from the seat
                                    // (v0.9.89), ini recenter_on_vehicle
static bool g_seatSnapReq = false;  // v0.9.89: snap the cockpit view to the cab's forward at the next camera block
static bool g_qoffHold =
    false;  // v0.9.89: the snapped view base is kept (no passive learning) until the real mouse turns the camera
static bool g_perfHud = false;     // performance overlay (fps, cpu / gpu load, frame time graph), ini perf_overlay
static float g_rollOff = 0.0f;     // horizon roll in degrees (+ = the view turns clockwise), -15..15
static float g_heightOff = 0.0f;   // extra eye height in metres
static int g_cursorMode = 0;       // 0 = auto-hide, 1 = always, 2 = never
static float g_cursorHide = 2.5f;  // auto mode: seconds of mouse inactivity before the cursor hides
static int g_mirror = 1;           // desktop window in headset mode: 0 = nothing, 1 = current eye, 2 = side by side
static bool g_forceImmediate = true;
static bool g_dualSetting =
    true;  // render both eyes every game frame (record the scene passes and replay them for the right eye)
static bool g_panelOpen = false;
// First person while on foot: eye moves from the chase camera to the character's head, the character mesh is hidden
// v0.8.14/15 settings
static float g_holdS = 2.0f;  // hold time for the gamepad gestures (menu / recenter)
// ---- fixed foveated rendering (variable rate shading) ----
static bool g_downscale = true;  // the mod shrinks eye images rendered above 100 % render scale (ini aa_downscale);
                                 // off: the headset runtime does
static bool g_matchFov =
    false;  // render each eye with the headset's own asymmetric frustum and submit exactly that FOV
static bool g_dumpReq = false,
            g_dumpKeyState = false;  // Shift + the key left of 1: save the eye images and the eye / frustum numbers
static int g_fovMode = 0;            // 0 off, 1 fixed, 2 tracked (follows your eyes, fixed when there is no gaze data)
static int g_fovInner = 40, g_fovOuter = 75;  // sharp zone / blend zone radius, % of half the image
static int g_fovStrength = 1;                 // 0 mild, 1 balanced, 2 aggressive
static int g_fovX = 0, g_fovY = 0;            // sharp zone centre offset, % of half the image
typedef int(SDLCALL *PFN_VrsSet)(SDL_GPUCommandBuffer *, void *);
static PFN_VrsSet g_vrsSet = nullptr;  // SDLVR_D3D12_SetShadingRateImage in the patched SDL3_real.dll
static bool g_vrsBuilt = false;        // per-eye shading-rate images exist (owned by vrxr)
static long long g_vrsKeyE[2] = {0, 0};
static bool g_diagJoy = true;  // diagnostics: log joystick axes / what the game does with force feedback (ini diag_joy)
static unsigned g_diagGameAxisCalls = 0;  // times the game itself asked for a raw joystick axis
static int g_fovDebug = 0;                // tint the foveated zones in the headset
static float g_vrsCx[2] = {0.5f, 0.5f},
             g_vrsCy[2] = {0.5f, 0.5f};  // sharp-zone centre per eye (image 0..1) as last used
static int g_vrsMidRate = 4, g_vrsOutRate = 5;
static std::vector<uint8_t> g_dbgPix[2];
static long long g_dbgKey[2] = {0, 0};
static bool g_vrsTracking = false;  // the images currently follow the gaze
static bool g_gazeHave = false, g_gazeFlipped = false;
static ULONGLONG g_gazeT = 0;
static float g_gazeImg[2][2];                               // smoothed gaze position in each eye image (0..1, y down)
static float g_gazeHeadYaw = 0.0f, g_gazeHeadPitch = 0.0f;  // gaze relative to the head, degrees
static int g_vrsTier = -1, g_vrsTileW = 0, g_vrsTileH = 0, g_vrsAdd = 0;
static std::unordered_map<void *, SDL_GPUCommandBuffer *>
    g_vrsPass;  // render passes that have the shading-rate image set

static bool vrsActive() {
    return g_vrsBuilt && (g_vrsSet != nullptr);
}

// x_clip = a * x + sx * w, y_clip = c * y + sy * w for this eye (symmetric unless "match headset projection" is on)
static void frustumParams(int eye, float &a, float &c, float &sx, float &sy) {
    const XrEyeData &xe = g_xe[eye];
    projectionParams(EyeFrustum{xe.tanH, xe.tanV, xe.tL, xe.tR, xe.tU, xe.tD}, g_matchFov, a, c, sx, sy);
}

static int g_renderScale = 100;                         // saved render scale (percent)
static int g_scaleApplied = vrxr::kFullRenderScalePct;  // render scale in effect: the size reported to the game
static Uint32 g_realSwapW = 0, g_realSwapH = 0;         // the real swapchain size
static int g_scaleMiss = 0;
// Comfort: dynamic resolution and vignette
static bool g_dynOn =
    false;  // dynamic resolution: steps the render scale between the minimum and the Render scale setting
static int g_dynMin = 70;  // lowest render scale (percent) dynamic resolution may use
static int g_dynCur = 0;   // scale chosen by dynamic resolution right now (0 = not active)
static int g_vigMode = 0;  // comfort vignette: 0 off, 1 dynamic (follows how fast the game camera turns), 2 always
static std::vector<uint8_t> g_vigPix;  // vignette image (RGBA, black with an alpha ramp)
static int g_vigKey = -1;
static int g_vigPct = 50;  // vignette strength (percent, 10..300; 100 = the old maximum)
static int g_vigDeg =
    8;  // dynamic vignette: camera turning rate (deg/s, 0..360) where it starts; full 52 deg/s above that

static int effScale() {
    if (g_flat || g_flatOnly) {
        return 100;
    }
    return (g_dynOn && g_dynCur > 0) ? (g_dynCur < g_renderScale ? g_dynCur : g_renderScale) : g_renderScale;
}

// Rig integration (SimHub)
static int g_simStrength = 100;             // percent applied to the tilt and accelerations sent to SimHub
static int g_simTiltMax = 60;               // degrees: pitch / roll are soft-limited to this
static volatile ULONGLONG g_simTestMs = 0;  // GetTickCount64() when the rig test sweep started, 0 = off
static unsigned long long g_padAxisCalls = 0, g_padBtnCalls = 0;
static int g_keyFp =
    VK_OEM_5;  // default: 0xDC (the key left of Enter/backslash on many layouts); rebindable in the panel
static bool g_fpOn = false, g_keyFpState = false;
static bool g_fpAct = false;  // first person actually active: g_fpOn and not inside a vehicle
static int g_vehCount = 0;
static bool g_inVeh = false;
static Uint64 g_vehEnterFrame = 0;
static int g_vehFar = 0, g_onFootCnt = 0, g_fpMiss = 0;  // vehicle-detection counters (frames)
static bool g_fpSeen = false;  // the character has been seen since first person was switched on / resumed
static Uint64 g_vehLastFrame = ~0ull;
static float g_fpUp = 1.8f, g_fpFwd = 0.0f, g_fpPitch = 0.0f, g_fpHideR = 0.5f;
static bool g_fpValid = false, g_fpSkip = false;
static void *g_lastPipe = nullptr;             // pipeline bound last (any pass)
static std::unordered_set<void *> g_skinPipe;  // pipelines first-person hiding skipped a draw with (the character's)
static float g_fpPiv[3] = {0, 0, 0};           // chase-camera pivot (camera-relative world coordinates)
static unsigned g_fpHidden = 0;
static float g_fpDist = 0.0f;
// Character detection: the chase camera keeps the character at a fixed place in camera-relative space,
// so we look for the model origin lying close to the camera's forward axis and then track it.
static float g_fpFw[3] = {0, 0, -1};  // game camera forward (world), from the last eye-0 camera block
static bool g_fpHave = false;         // g_fpChar is valid
static float g_fpWorld[3] = {
    0, 0, 0};  // character model origin in world coordinates (camera position + camera-relative translation)
static float g_fpCam[3] = {0, 0, 0};  // original game camera position of the last eye-0 camera block
static float g_fpLast240[3] = {
    0, 0, 0};  // translation of the last per-draw block (the skinned draw's block precedes its bone palette)
static const float g_cplDead =
    0.0f;  // head-coupling dead zone (degrees): fixed at 0, the game camera follows the head from the first degree
static unsigned g_fpLost = 0;
static bool g_fpCandOk = false;
static float g_fpCandScore = 1e9f, g_fpCand[3] = {0, 0, 0}, g_fpCandAlong = 0, g_fpCandLat = 0;
static unsigned g_fpCandN = 0;
// input diagnostics (how does the game read the mouse?)
// Head-coupled camera: synthetic mouse motion makes the game's own camera follow the head, so its culling matches the
// view.
static bool g_couple = true;
static float g_kY = 0.0f,
             g_kP = 0.0f;         // game view rotation (rad) per mouse pixel (yaw to the right / pitch up), calibrated
static float g_cplI[2] = {0, 0};  // rotation (yaw, pitch) the injection has added to the game camera
static float g_cplIa[2] = {
    0, 0};  // rotation as the game has actually applied it by the time of this frame's camera block (delayed)
static float g_cplLag =
    2.0f;  // frames between the mouse movement injected in a frame and the game's camera showing it (measured ~2.0)
static float g_cplHist[2][HN];  // injected rotation history, [0] = this frame, [1] = previous frame, ...
static float g_pxHist[2][HN];   // mouse pixels (injected last frame + real) history for the sensitivity regression
static int g_cplAxes = 1;       // head coupling axes: 0 = yaw + pitch, 1 = horizontal only

struct BlkRec {
    float f5, f27, head, elev;
};

static BlkRec g_blkRec[6];  // camera blocks seen (eye 0) in the last complete game frame, for the trace
static int g_cbN = 0, g_blkNPrev = 0;
static BlkRec g_blkPrev[6];
static Uint64 g_blkFrame = ~0ull;
static int g_posLock = 100;  // cockpit position lock: percent of the camera shake relative to the cab that is removed
static float g_lockD[3] = {
    0, 0, 0};  // offset (game camera axes) that moves the game camera to its slow-average spot in the cab
static float g_lockRrel[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1},
             g_lockTc[3] = {0, 0,
                            0};  // cab orientation / position relative to the game camera (camera axes), last measured

struct LabCand {
    float R[9]{}, t[3]{}, l{};
    int buf = -1, row = -1;
};  // a rigid-looking draw near the camera: orientation (world<-part), camera-relative position, scale

struct RefPose {
    float R[9], t[3], l;
};

static float g_lockDbg[5] = {0, 0, 0, 0, 0};  // trace: lock active, correction angle (deg), eye offset (m)
static const int kLabMax = 256;               // the full game's part rows add up to ~60 pieces near the camera
static LabCand g_labC[kLabMax];
static LabCand g_tpC[320];  // third person: rigid draws 1.5-25 m from the camera (candidates for the vehicle body)
static int g_tpN = 0, g_tpBodyN = 0;
static float g_tpBodyDist = 0.0f, g_camF27 = 0.0f;
static int g_labN = 0;
static RefPose g_refPrev, g_refPrev2, g_refTrk, g_refPred;

struct CabMember {
    float o[3]{}, l{}, Rm[9]{};
    float bad = 0.0f;
    int seen = 0;
    bool off = false;
    bool inGrp = false;
    float rate = 0.0f;
    int rateN = 0;
    float pc[3] = {0, 0, 0};
    float rel[9]{};
    unsigned long long relFrame = 0;
    float yawP = 0.0f, yawR = 0.0f;
    unsigned long long yawF = 0;
    int yawN = 0;
};  // a part that turns with the cab: its offset in the cab frame and its scale

static CabMember g_mem[48];
static int g_memN = 0, g_cabCnt = 0;
static int g_refCnt = 0, g_refLost = 0;
static bool g_refTrkOk = false, g_lockInit = false, g_lockUse = false;
static float g_lockQoff[4] = {0, 0, 0, 1}, g_lockO[3] = {0, 0, 0};
static float g_lockDbgO = 0.0f, g_lockDbgQ = 0.0f,
             g_lockDbgW = 0.0f;  // trace: how far the game camera is from the learnt eye spot (m) / rotation (deg)  //
                                 // slow average of the camera pose in the reference part's frame
static float g_dpW[3] = {0, 0, 0};  // last frame's orbit swing-back (world offset added to the game camera), so the
                                    // lock learns the corrected eye spot
static float g_eyeBase[3] = {
    0, 0, 0};  // v0.9.80 trace: eye 0 in the world without the headset's own position (game camera + swing-back + lock)
static bool g_rotLock =
    true;  // cab rotation lock: in the cockpit the view rotation comes from the cab part, not from the game camera
static int g_realRecent = 0;                 // frames since the real mouse moved the game camera (counts down)
static unsigned g_tfDraws = 0, g_tfOps = 0;  // draws patched / right-eye replay ops of the frame (timing log)
static float g_refExt[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // measured cab orientation carried one frame on (backup)
static int g_camJumpN = 0;  // frames where the game camera jumped against the cab (backup used)
static bool g_camJump = false;
static int g_kRescale = 0;
static float g_cabSpdE = 1.0f, g_cabTurnE = 1.0f;  // cab speed (m/s) and turn rate (rad/s), smoothed
static float g_cabMeasT[3] = {0, 0, 0},
             g_cabMeasR[9] = {1, 0, 0, 0, 1,
                              0, 0, 0, 1};  // v0.9.82: last measured cab pose in the world (position, world <- part)
static float g_lockDbgP =
    0.0f;  // trace: weight of the measured eye spot (0 = carried by the game camera, 1 = measured)
// v0.9.84 game-step aware cab prediction. The game moves its camera position, the vehicle and its parts at 60 Hz (every
// 6th frame at 72 Hz repeats them), while the camera rotation (mouse / head coupling) changes every frame.
static bool g_tickNow = false;  // this frame's game camera position differs from the last frame's (a game step)
static float g_tkFwdFrame[3] = {0, 0, -1};  // this frame's raw game camera forward (world)
static float g_tkPos[3] = {0, 0, 0};        // game camera position in the cab part's frame, last measured frame
static float g_tkFwdP[3] = {0, 0,
                            -1};  // game camera forward in the cab part's frame at the last game step (horizontal)
static float g_tkDR[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // cab rotation per game step (world)
static bool g_tkValid = false, g_tkFwdOk = false, g_tkDROk = false;
static float g_lockDbgT =
    0.0f;  // trace: 1 = step prediction used, + 2 on a game-step frame, + 4 this frame's cab parts used

// v0.9.85: the cab group's parts as rows of the part buffers (filled by labFrame), so the camera patch can solve the
// cab from THIS frame's rows (the game uploads them before it draws) instead of predicting it from the last frame.
struct CabRow {
    int buf, row, m;
};

static CabRow g_cfRows[48];
static int g_cfN = 0;
static int g_labBuf = -1, g_labRow = -1;  // part buffer / row of the candidate labSample is given (-1 = not a part row)
static unsigned long long g_cfHit = 0,
                          g_cfMiss = 0;  // frames with / without this frame's cab rows while the lock is on
static bool cabNowSolve(float R[9], float g[3], int &nUsed);
static float g_cabNowR[9],
    g_cabNowG[3];  // v0.10.1: the cab of the frame being rendered (world <- part; part origin from the game camera)
static unsigned long long g_cabNowF = ~0ull;  // frame it is for
static int g_cabStillN = 0;                   // frames the vehicle has been standing still
static float g_cabDR = -1.0f;                 // cab rotation between the last two measured frames (rad), -1 = unknown
static bool g_blkVeh = false;     // the vehicle turned during the current sensitivity block                          //
                                  // frames left after a head-coupling sensitivity change (its turn estimate jumped)
static float g_viewVg[9];         // final view rotation of eye 0 (trace)
static bool g_rotLockOn = false;  // the cab rotation lock acted on this frame's camera (trace / log)
static float g_rotLockIaPrev = 0.0f;  // injected yaw at the previous lock update (skip averaging while it changes fast)
static double g_regSxy[3] = {0, 0, 0},
              g_regSxx[3] = {
                  0, 0,
                  0};  // per camera mode: how far the game camera swings sideways per radian of turn (orbit radius)
static float g_regPos[3] = {0, 0, 0}, g_regFwd[2] = {0, 1}, g_regIaPrev = 0.0f, g_pivR = 0.0f;
static int g_regMode = -1;
static bool g_regHave = false;
static bool g_loadScr = true;  // loading-screen watchdog (keeps the headset alive while the game is not rendering)
static int g_msSmoothMs = 0;  // mouse smoothing time constant (ms, 0 = off): mouse counts arrive in whole steps that do
                              // not line up with the frames
static float g_msAcc[2] = {0, 0},
             g_msOut[2] = {0, 0};         // counts waiting to be released / released and waiting to go to the game
static float g_cplPend[2] = {0, 0};       // pixels waiting to be injected
static float g_cplVg[9], g_cplVgPrev[9];  // last / previous original game view rotation (rows right, up, back)
static bool g_cplNew = false, g_cplHavePrev = false;
static int g_cplCal = -1;  // calibration frame counter (-1 = not calibrating)
static double g_cplSumObs[2], g_cplSumPx[2];
static float g_cplRealPx[2] = {0, 0};  // real mouse pixels seen since the last controller step
static bool g_autoRecenter = true;     // countdown + recenter when the headset first tracks
static float g_arSecs = 5.0f;
static unsigned long long g_arStartMs = 0;
static bool g_arDone = false;
static int g_arShown = -1;
static bool g_cplRecal = false;  // panel: redo the mouse sensitivity calibration
static float g_fpOverS = 0.0f;   // g_fpOver as shown: eased every frame (g_fpOver itself only changes every 3rd frame,
                                 // which made the view step)
static float g_fpOver = 0.0f;    // first person: extra pitch (rad, up positive) beyond the game's own pitch limit
static int g_cplMode = 0;    // camera mode (cameraMode): 0 = on foot or a vehicle's chase camera, 1 = mid, 2 = cockpit
static float g_modeK[3][2];  // adaptive sensitivity per camera mode (0 = unset: use the calibrated value)
static double g_modeSxy[3][2], g_modeSxx[3][2];
static int g_modeBlk[3];
static float g_blkPx[2], g_blkObs[2];
static int g_blkN = 0;
static float g_cplInjPrev[2] = {0, 0};

static float curK(int a) {
    const float k = g_modeK[g_cplMode][a];
    return k != 0.0f ? k : ((a != 0) ? g_kP : g_kY);
}

static double g_cplObsSum[2] = {0, 0};  // diagnostic: observed game camera rotation minus the user's real mouse part
static Uint64 g_cplNextCal = 0;
static double g_cplSumReal[2] = {0, 0};  // real mouse pixels during the calibration (must stay ~0) // do not (re)start
                                         // the mouse calibration before this frame
// Direct force feedback (SDL haptics) for wheels and FFB joysticks, driven by the same vehicle motion as the SimHub
// output
static bool g_ffbOn = false;
static int g_ffbGain = 70;                  // wheel strength %
static int g_ffbSpring = 100;               // centring spring / damper %
static int g_ffbFx = 100;                   // effects (slope pull, jolts, vibration) %
static int g_ffbStickPct = 70;              // joystick strength % (v0.9.68: separate from the wheel)
static bool g_ffbInvert = false;            // flip the direction of the pushing forces (slope, jolts, test)
static char g_ffbWheel[96] = "";            // device used as the wheel: "" auto, "none", or the device name
static char g_ffbStick[96] = "";            // device used as the joystick (2 axes): "" auto, "none", or the device name
static volatile ULONGLONG g_ffbTestMs = 0;  // test pulse running since (tick ms)
static volatile bool g_ffbHapReady = false;  // haptic subsystem started (game thread)
static char g_ffbStatus[96] = "Off";
static int g_ffbToolPct =
    100;  // joystick: tool contact (bucket / blade in the soil) strength % (old setting, default for the tool effects)

// per-effect strength % (v0.9.69), VR menu tab "FFB fx"
enum : std::uint8_t {
    FX_SPRING,
    FX_DAMPER,
    FX_SLOPE,
    FX_LOAD,
    FX_JOLT,
    FX_RUMBLE,
    FX_TSTIFF,
    FX_TGRIND,
    FX_TTHUD,
    FX_DUMP,
    FX_N
};

static int g_fx[2][FX_N] = {{100, 100, 100, 100, 100, 100, 100, 100, 100, 100},
                            {100, 100, 100, 100, 100, 100, 100, 100, 100, 100}};  // [0] wheel, [1] joystick
static int g_fxDev = 1;  // VR menu: which device the FFB fx tab adjusts
static bool g_ffbTp =
    true;  // force feedback in third person (v0.9.71): tool effects live, held driving effects fade out
static int g_ffbDbgMode = 0;  // force feedback debug overlay: 0 off, 1 wheel, 2 joystick, 3 both

struct FfbDbg {
    bool on, live, test, tp;
    char name[48];
    float spring, damper, x, y, rumble, hz, slope, load, jolt, tool, grind, thud, dump, entries;
};

static FfbDbg g_ffbDbg[2];  // written by the FFB thread, drawn by the overlay
// The settings revision written to vrprobe.ini: older files get the one-time default changes in loadSettings.
constexpr int kSettingsRev = 95;
// ini cockpit_mouse_lock: mouse look blocked in the cockpit from the start (the mouse block, kept on). On by default:
// with the camera hook the mouse turns the game's cockpit camera freely, which only moves the character's head in the
// seat.
static bool g_cockpitMouseLock = true;
static const char *kFxKey[FX_N] = {"ffb_fx_centring_pct",       "ffb_fx_damper_pct",     "ffb_fx_slope_pct",
                                   "ffb_fx_load_pct",           "ffb_fx_jolts_pct",      "ffb_fx_rumble_pct",
                                   "ffb_fx_tool_stiffness_pct", "ffb_fx_tool_grind_pct", "ffb_fx_tool_thud_pct",
                                   "ffb_fx_bucket_empty_pct"};
static const char *kFxName[FX_N] = {"Centring spring",
                                    "Damper",
                                    "Slope pull",
                                    "Sideways / braking load",
                                    "Jolts (bumps, hits)",
                                    "Rumble (engine, road, tracks)",
                                    "Tool: stiffness in the soil",
                                    "Tool: grinding",
                                    "Tool: thud on contact",
                                    "Bucket emptying"};
static volatile float g_toolSlots =
    0.0f;  // tool contact: non-zero force entries in the game's tool force readback (0 = tool free)
static volatile double g_toolT = 0.0;  // when it was last read
static std::mutex g_ffbNameMx;
static std::vector<std::string> g_ffbNames;  // force feedback devices seen in the last scan
// SimHub external-sim telemetry
static bool g_simOn = false;
static int g_simPort = 30777;
static float g_simSmoothMs = 100.0f;
static float g_simRampS = 0.8f;  // SimHub: how long the output eases after switching between cockpit / third person
static float g_refWorld[3] = {0, 0, 0};  // world position of the tracked cab part
// vehicle identity for SimHub (VehicleId / VehicleName): detected from the game's HUD panel (vehDetect) or chosen by
// hand
static const int kVehN = 5;
static const char *kVehId[kVehN] = {"truck", "loaders", "hauler", "dozer", "excavator"};
static const char *kVehName[kVehN] = {"Truck", "Loaders", "Hauler", "Dozer", "Excavator"};
static int g_vehSel = 0;        // 0 = auto (HUD panel), 1..4 = the vehicle chosen by hand
static bool g_tpTrack = false;  // SimHub motion in third person from the camera orbit pivot (experimental)
static float g_liveSpeed = 0.0f, g_livePitch = 0.0f, g_liveRoll = 0.0f;  // what is being sent to SimHub (for the panel)
static bool g_excavSeen = false;  // this vehicle swings its whole cab against its tracks: an excavator
static int vehEffective();
static int g_vehDet = -1;   // vehicle detected from the HUD panel (0..3), -1 = not decided yet
static int g_vehCand = -2;  // candidate seen in the recent frames (-1 = no panel)
static ULONGLONG g_vehCandT = 0, g_vehEnterT = 0;
static int g_panelW = 0, g_panelH = 0;

// button bindings (joysticks, gamepads, wheels, button boxes) and the mouse-motion block
struct PadBind {
    char dev[64];
    int nb;
    int btn[3];
    float hold;
    int ax, axDir, axRest;
};  // ax = axis index + 1 (0 = buttons only)

static const int kBindN = 12;
static PadBind g_bind[kBindN];  // 0 VR menu, 1 recenter, 2 first person, 3 mouse block, 4 motion output, 5 bucket dump
                                // (held, for the FFB), 6 VR / flat switch
static const char *kBindName[kBindN] = {"VR menu",
                                        "Recenter",
                                        "First person",
                                        "Mouse block while driving",
                                        "Motion output on/off",
                                        "Bucket dump control",
                                        "VR / flat switch",
                                        "Music play / pause",
                                        "Music next",
                                        "Music previous",
                                        "Music source switch",
                                        "Music player show / hide"};  // v0.9.99: 7-11 music
static volatile bool g_dumpCtl = false;  // the bucket dump control is held / deflected (bind 5)
static int g_keyMouseBlk = VK_F1;
static int g_keyFlat = VK_F10;  // v0.9.98: VR / flat switch key (rebindable; was fixed F10)
static bool g_keyFlatState = false;
static int g_keyShot = VK_SNAPSHOT;  // screenshot key (rebindable in the VR menu, Bindings tab)
// v0.9.99: music player (local files + internet radio, music.cpp). Keys: play/pause, next, previous, source switch,
// show player.
static int g_keyMus[5] = {VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK, VK_MEDIA_PREV_TRACK, 0, 0};
static bool g_keyMusState[5];
static const char *kMusKeyIni[5] = {"music_play_key", "music_next_key", "music_prev_key", "music_source_key",
                                    "music_show_key"};
static const char *kMusKeyName[5] = {"Music play / pause", "Music next", "Music previous", "Music source switch",
                                     "Music player show / hide"};
static int g_musSource = 0, g_musVol = 60, g_musPopupS = 5, g_musLastFile = -1, g_musLastStation = 0;
static bool g_musShuffle = false, g_musPopup = true, g_musAutoplay = false;
static std::wstring g_musFolder;  // vrprobe.ini music_folder (the launcher sets it); empty = the Windows Music folder
static bool g_musStarted = false, g_musPinned = false;
static ULONGLONG g_musShowUntil = 0;
static unsigned long long g_musSeen = 0;
// v0.10.0: the player in the cab. Per vehicle (truck, loaders, hauler, dozer, excavator, other) a spot you choose by
// looking at it: position relative to the game camera and card rotation, both in the cab's axes (the game camera sits
// still in the cab).
static int g_musCab = 2;         // 0 off (popup as before), 1 on changes, 2 always while the player is on
static float g_musCabW = 0.20f;  // card width in the cab (m)
// v0.10.5: the menu can be dragged by its title with the mouse; offset from straight ahead, in units of its distance
// (so it keeps its direction when the distance changes). Right click on the title puts it back.
static float g_menuX = 0.0f, g_menuY = 0.0f;
static bool g_menuDrag = false;
static int g_menuReset = 0;
static int g_musAlpha = 100;       // v0.10.5: music card opacity, %
static float g_musPlaceD = 0.60f;  // how far ahead of your eyes the card is placed (m)

// v0.10.2: a spot per cab, recognised by the layout of the cab's own parts (the HUD vehicle detection called every
// vehicle a truck, and the swing check called some an excavator half way through, so spots were saved under the wrong
// vehicle)
struct MusSpot {
    float A[3]{}, Q[4]{}, W = 0.2f;
    std::vector<float> pts;
};  // v0.10.4: W = card width in this cab (m)  // spot and card rotation (cab axes, from the game camera); cab part
    // positions (same frame)

static std::vector<MusSpot> g_musSpots;
static bool g_musMatchNeed = true;     // recognise the cab (again) on the next frame
static int g_musSpotCur = -1;          // the spot of the cab you sit in (-1 = none recognised)
static ULONGLONG g_musPlaceUntil = 0;  // placing: the card follows your view until then
static int g_musPlaceSlot = -1;
static std::atomic<int> g_musPlaceSec{0};  // seconds left, shown on the card while placing
static const char *kMusCabOldIni[kVehN + 1] = {"music_cab_truck", "music_cab_loaders",   "music_cab_hauler",
                                               "music_cab_dozer", "music_cab_excavator", "music_cab_other"};

static void musicLog(const char *s) {
    logf("%s", s);
}

static std::wstring musicFolder() {
    if (!g_musFolder.empty()) {
        return g_musFolder;
    }
    PWSTR p = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Music, 0, nullptr, &p)) && p) {
        r = p;
    }
    if (p) {
        CoTaskMemFree(p);
    }
    return r;
}

static std::wstring musicStations() {
    wchar_t w[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, g_dir, -1, w, MAX_PATH);
    return std::wstring(w) + L"radio.txt";
}

static void
musicEnsure() {  // the player starts on first use (or at start with autoplay), so an unused player costs nothing
    if (g_musStarted) {
        return;
    }
    g_musStarted = true;
    music::setLogger(musicLog);
    music::start(musicFolder(), musicStations(), g_musSource, g_musVol, g_musShuffle, g_musLastFile, g_musLastStation,
                 g_musAutoplay);
}

static void musicShow() {
    if (g_musPopup) {
        g_musShowUntil = GetTickCount64() + static_cast<ULONGLONG>(g_musPopupS) * 1000;
    }
}

static void musicCmd(int c) {  // 0 play/pause, 1 next, 2 previous, 3 source switch, 4 show / hide the player
    if (c == 4) {
        const bool shown = g_musPinned || GetTickCount64() < g_musShowUntil;
        if (shown) {
            g_musPinned = false;
            g_musShowUntil = 0;
        } else {
            musicEnsure();
            g_musPinned = true;
        }
        logf("music: player %s", shown ? "hidden" : "shown");
        return;
    }
    const bool wasStarted = g_musStarted;
    musicEnsure();
    switch (c) {
        case 0:
            if (wasStarted || !g_musAutoplay) {
                music::playPause();
            }
            break;
        case 1:
            music::next();
            break;
        case 2:
            music::prev();
            break;
        case 3:
            g_musSource = 1 - g_musSource;
            music::setSource(g_musSource);
            break;
        default:
            break;
    }
    musicShow();
}

static bool g_keyShotState = false, g_shotReq = false;
static int g_shotDiv = 2;  // screenshots are saved at 1/g_shotDiv size (ini screenshot_size_pct: 100 / 50 / 25)
static bool g_keyMouseBlkState = false;
static bool g_mouseBlock = false;  // real mouse motion / wheel blocked (starts off on every launch)
static int g_padCap = -1;          // binding being captured (-1 none)
static ULONGLONG g_padCapT0 = 0;
static bool g_padCapArmed = false;

static void bindReset(int a) {
    memset(&g_bind[a], 0, sizeof g_bind[a]);
    g_bind[a].hold = (a < 2) ? 2.0f : 0.0f;
}

struct HudDraw {
    SDL_Rect r;
    Uint32 n, first;
};  // a draw of the game UI pass: clip rectangle and index count

static void *g_uiPassPtr = nullptr;
static SDL_Rect g_uiScis = {0, 0, 0, 0};
static HudDraw g_hud[512];
static int g_hudN = 0;
static float g_simVg[9];  // game view rotation without injected head rotation (rows right, up, back)
static bool g_simNew = false;
static float g_simVeh[9],
    g_simC[9];  // vehicle orientation from the cab part (rows right, up, back); calibration: part <- vehicle frame
static bool g_simVehOk = false;
static int g_simStatus = 0;     // 0 = off, 1 = idle (not in a vehicle), 2 = sending motion
static unsigned g_simDisc = 0;  // physics discontinuity counter
static unsigned g_inPoll = 0, g_inMotion = 0, g_inRelCalls = 0, g_inRelNonzero = 0, g_inMouseState = 0;
