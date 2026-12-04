// =============================================================================================
//  kbm.h - [kbm1] keyboard-and-mouse controls (Notes 82). Needs (before it): Log, g_base, PtrOk, At,
//  g_cfgBuf / g_cfgIdx, g_unhooked, g_inFlight, PlayerVehicle / Player2Vehicle, mdl::KeyDownInGame,
//  pad::g_gamePorts, rd::g_gameSeen, hooks.h (CallPatch), engine.h (eng::), UpdateFn.
//
//  1. W / S DRIVE. The keyboard player's vehicle gets W = throttle, S = the brake / reverse key, raised into
//     its SOURCE input block before its Update (the game rewrites that block every frame from its own
//     controls; bike.h BrakeNotSlide does the same). Cars and motorbikes from lcudrive's own Update thunks
//     (kbm::WsVehicle), boats from ApiVehicleBoat::Update (vt 0x140CE5A08 slot 91 = 0x1404ECAC0), hooked
//     here. Aircraft are left alone: the heli flies forward on W / S already (the move stick) and the
//     aeroplane (airplane.h) pitches with them. J / K keep working (fields are only ever raised).
//  2. MOUSE CAMERA. The game has no mouse camera: the mouse is read every frame (its own DirectInput device,
//     exclusive + foreground) for the menu cursor and the KeyboardMouse1 mouse buttons, and the keyboard's
//     right stick is the arrow keys; pcconfig's MouseSensitivity / InvertY are parsed and never read [P].
//     The input manager (*0x141C2D438) keeps the mouse position words at +0x63B0 / +0x63B2 [P 0x1404438A5];
//     each frame the engine post-processes every input device's pad (0x1402E7F70, one call site 0x1402E8EEE,
//     pads *0x141A97F90 stride 0xA0, device index = slot) - the call is retargeted: the game's routine first,
//     then for the mouse's device (10 = KeyboardMouse1) the mouse's motion since the last frame is written
//     as that pad's right stick (kbm_model.h LookStep / Combine). No second mouse reader, no cursor tricks.
//     Live only with the game in front, not paused (the game's paused byte), and the world updating (the
//     population manager ran in the last 300 ms: menus, the map, loading screens stop it).
//  3. CAMERA DISTANCE CYCLE. V (cam_key) for the keyboard player, D-pad Up held 0.5 s (cam_pad) for any player:
//     the game's own -> 1 over the shoulder -> 2 further -> 3 further still -> 4 far -> the game's own. Each player keeps
//     their own. Distance / height through the game's own camera request (section 3 below), the side offset on the
//     rendered copy, players 3 / 4 on four1's orbit cameras.
//  Cost: one compare per device pad per frame; the mouse pad does ~20 loads / stores. No allocation.
//  Off: [controls] ws_drive = 0 / mouse_look = 0. Unhook restores the call site and the boat slot.
// =============================================================================================
#pragma once
#include "kbm_model.h"

namespace kbm {

static const uintptr_t SITE_PADPOST = 0x2E8EEE, FN_PADPOST = 0x2E7F70;
static const uintptr_t RVA_PADS = 0x1A97F90, RVA_NPADS = 0x1A97F9C, PAD_STRIDE = 0xA0;
static const uintptr_t RVA_INPUTMGR = 0x1C2D438, MGR_MOUSE_X = 0x63B0, MGR_MOUSE_Y = 0x63B2;
static const uintptr_t RVA_PAUSED_BYTE = 0x1A99B95;          // the game's paused byte (wanted_heli.h, the radio)
static const uintptr_t RVA_VT_BOAT = 0xCE5A08, FN_BOAT_UPDATE = 0x4ECAC0;
static const uintptr_t PAD_RX = 0x58, PAD_RY = 0x59, PAD_IRX = 0x50, PAD_IRY = 0x54, PAD_FRX = 0x30, PAD_FRY = 0x34;
static const uintptr_t PAD_CONNECTED = 0x70, PAD_PORT = 0x74;

// the code the offsets above were read from: checked before anything is patched [P]
static const struct { uintptr_t rva; uint8_t n; uint8_t b[16]; } kSig[] = {
    { 0x4438A5, 7,  { 0x66, 0x89, 0x83, 0xB0, 0x63, 0x00, 0x00 } },                         // mov [rbx+0x63B0], ax
    { 0x4438B1, 7,  { 0x66, 0x89, 0x83, 0xB2, 0x63, 0x00, 0x00 } },                         // mov [rbx+0x63B2], ax
    { 0x43CF74, 3,  { 0x48, 0x89, 0x05 } },                                                 // mov [0x141C2D438], rax
    { 0x2E80DD, 10, { 0x66, 0x0F, 0x6E, 0x5B, 0x50, 0x66, 0x0F, 0x6E, 0x53, 0x54 } },       // movd xmm3,[rbx+0x50]; movd xmm2,[rbx+0x54]
    { 0x2E80F8, 5,  { 0xF3, 0x0F, 0x11, 0x5B, 0x30 } },                                     // movss [rbx+0x30], xmm3
    { 0x2E8EE4, 7,  { 0x48, 0x8B, 0x0D, 0xA5, 0xF0, 0x7A, 0x01 } },                         // mov rcx, [0x141A97F90]
};

typedef void(__fastcall* PadPostFn)(void* pad);
typedef void(__fastcall* CtrlCopyFn)(void* veh);
static const uintptr_t FN_CTRLCOPY = 0x4AC720, SITE_COPY_CAR = 0x4E08B9, SITE_COPY_BIKE = 0x4EB2C9, SITE_COPY_BOAT = 0x4ED054;
static const uintptr_t RVA_TILT_LIMIT = 0xCA0DB4;            // the copy's tilt cut constant (comiss at 0x1404AC92B)
static CallPatch g_copyPatch[3] = { { "kbm copy car", SITE_COPY_CAR, FN_CTRLCOPY, nullptr, 0, false },
                                    { "kbm copy bike", SITE_COPY_BIKE, FN_CTRLCOPY, nullptr, 0, false },
                                    { "kbm copy boat", SITE_COPY_BOAT, FN_CTRLCOPY, nullptr, 0, false } };
static CtrlCopyFn s_copyOrig = nullptr;
static void* volatile s_wsVeh = nullptr;                    // the vehicle W asked throttle for this frame
static DWORD s_wsAt = 0;
static bool  s_saidPost = false;
static CallPatch g_padPatch = { "kbm pad", SITE_PADPOST, FN_PADPOST, nullptr, 0, false };
static PadPostFn s_padOrig = nullptr;
static UpdateFn  s_boatOrig = nullptr;
static void**    s_boatSlot = nullptr;
static volatile LONG s_fault = 0;
static kbmm::Look s_look = {};
static LARGE_INTEGER s_qpf = {}, s_last = {};
static bool s_clipped = false, s_saidLive = false, s_saidPads = false;
static int   s_dev = -1, s_devCfg = -999;                   // the pad the mouse feeds (fix 2)
static DWORD s_devAt = 0;
static int  s_lastWsLog = -1;

static bool SigOk(uintptr_t base)
{
    __try
    {
        for (const auto& s : kSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("[kbm] mouse camera NOT installed: the code at rva 0x%llX is not what kbm1 was written against\n",
                    (unsigned long long)s.rva);
                return false;
            }
        // the global the input manager pointer is stored to must be the one we read
        int32_t rel; std::memcpy(&rel, reinterpret_cast<const void*>(base + 0x43CF74 + 3), 4);
        if (0x43CF74 + 7 + rel != static_cast<intptr_t>(RVA_INPUTMGR)) { Log("[kbm] mouse camera NOT installed: input manager global moved\n"); return false; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}

static int KeyboardPlayer()
{
    kbmm::Port ports[4] = {};
    __try
    {
        if (pad::g_gamePorts)
            for (int p = 0; p < 4; ++p)
            {
                ports[p].dev = *reinterpret_cast<const int*>(pad::g_gamePorts + 0x0C * p);
                ports[p].en = *reinterpret_cast<const uint8_t*>(pad::g_gamePorts + 0x0C * p + 4) != 0;
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    const bool hasPad[2] = { pad::PortFor(0) >= 0, pad::PortFor(1) >= 0 };
    return kbmm::KeyboardPlayer(ports, 4, hasPad, pad::g_p2Here);
}

static bool Chord() { return (GetAsyncKeyState(VK_CONTROL) & 0x8000) || (GetAsyncKeyState(VK_MENU) & 0x8000); }

// ---- 1. W / S --------------------------------------------------------------------------------------
// From a vehicle Update thunk, before the game's Update. player = the vehicle's driver (0 / 1).
static void WsVehicle(void* veh, kbmm::Kind kind, int player)
{
    const KbmConfig& c = g_cfgBuf[g_cfgIdx].kbm;
    if (!c.ws_drive || s_fault || g_unhooked) return;
    if (player != KeyboardPlayer()) return;                  // the controller player's car: their pad, not W / S
    __try
    {
        void* src = At<void*>(veh, eng::VEH_SRCCTRL);
        if (!PtrOk(src)) return;
        kbmm::WsIn in = {};
        in.fwdKey = mdl::KeyDownInGame(c.ws_fwd_key);
        in.backKey = mdl::KeyDownInGame(c.ws_back_key);
        if (!in.fwdKey && !in.backKey) return;
        in.chord = Chord();
        in.active = At<uint8_t>(src, eng::CTRL_ACTIVE) != 0;
        in.kind = kind;
        void* inst = At<void*>(veh, eng::VEH_INSTANCE);
        void* body = PtrOk(inst) ? At<void*>(inst, eng::INST_BODY) : nullptr;
        if (PtrOk(body))
            for (int k = 0; k < 3; ++k) in.vFwd -= At<float>(body, eng::BODY_LINVEL + 4 * k) * At<float>(inst, eng::INST_ROW2 + 4 * k);
        kbmm::Pedals p = { At<float>(src, eng::CTRL_THROTTLE), At<float>(src, eng::CTRL_REVERSE),
                           At<float>(src, eng::CTRL_BRAKE), At<float>(src, eng::CTRL_HANDBRAKE) };
        if (in.fwdKey && !in.chord && in.active && (in.kind != kbmm::kBoat || c.ws_boat) && (in.kind != kbmm::kBike || c.ws_bike))
        { s_wsVeh = veh; s_wsAt = GetTickCount(); }                // the copy hook raises the working throttle too (fix 2)
        if (!kbmm::WsApply(c, in, p)) return;
        At<float>(src, eng::CTRL_THROTTLE) = p.thr;
        At<float>(src, eng::CTRL_REVERSE) = p.rev;
        At<float>(src, eng::CTRL_BRAKE) = p.brk;
        At<float>(src, eng::CTRL_HANDBRAKE) = p.slide;
        if (s_lastWsLog != static_cast<int>(kind))
        {
            s_lastWsLog = static_cast<int>(kind);
            Log("[kbm] W / S drive the %s (player %d on the keyboard)\n", kind == kbmm::kBoat ? "boat" : kind == kbmm::kBike ? "motorbike" : "car", player + 1);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [kbm] W / S drive - W / S and the mouse camera are off for this session\n");
    }
}

// [fix 2] After the game's control copy (src -> working, 0x1404AC720) of the vehicle WsVehicle just served: W in the
// working block too (the copy drops a source throttle in the stick-direction drive mode). Three call sites: the car's,
// the bike's and the boat's vslot 0x310 (0x1404E08B9, 0x1404EB2C9, 0x1404ED054).
static void __fastcall Hook_CtrlCopy(void* veh)
{
    InterlockedIncrement(&g_inFlight);
    s_copyOrig(veh);
    if (veh && veh == s_wsVeh && !g_unhooked && !s_fault)
    {
        s_wsVeh = nullptr;
        __try
        {
            if (GetTickCount() - s_wsAt < 200)
            {
                void* work = At<void*>(veh, eng::VEH_CTRL);
                void* inst = At<void*>(veh, eng::VEH_INSTANCE);
                if (PtrOk(work) && PtrOk(inst))
                {
                    float d = 0.0f;
                    for (int k = 0; k < 3; ++k) d -= At<float>(inst, 0x70 + 4 * k) * At<float>(veh, 0x2E0 + 4 * k);
                    const float lim = *reinterpret_cast<const float*>(g_base + RVA_TILT_LIMIT);
                    if (kbmm::WsPostCopy(true, d, lim, At<float>(work, eng::CTRL_THROTTLE)) && !s_saidPost)
                    {
                        s_saidPost = true;
                        Log("[kbm] W raised the working throttle after the game's control copy (stick-direction mode %d)\n",
                            PtrOk(At<void*>(veh, eng::VEH_SRCCTRL)) ? At<uint8_t>(At<void*>(veh, eng::VEH_SRCCTRL), 0x38) : -1);
                    }
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [kbm] the control copy - [kbm] is off for this session\n");
        }
    }
    InterlockedDecrement(&g_inFlight);
}

static void __fastcall BoatThunk(void* veh, float dt)
{
    InterlockedIncrement(&g_inFlight);
    if (!g_unhooked && !s_fault)
    {
        const bool b1 = PlayerVehicle() == veh;
        const bool b2 = !b1 && Player2Vehicle() == veh;
        if (b1 || b2) WsVehicle(veh, kbmm::kBoat, b2 ? 1 : 0);
    }
    s_boatOrig(veh, dt);
    InterlockedDecrement(&g_inFlight);
}

// ---- 2. the mouse camera ---------------------------------------------------------------------------
static bool WorldLive()
{
    if (*reinterpret_cast<const volatile uint8_t*>(g_base + RVA_PAUSED_BYTE) != 0) return false;
    return static_cast<LONG>(GetTickCount() - static_cast<uint32_t>(rd::g_gameSeen)) < 300;
}

static void Clip(bool on)
{
    if (on == s_clipped) return;
    s_clipped = on;
    if (!on) { ClipCursor(nullptr); return; }
    HWND w = GetForegroundWindow();
    RECT r;
    if (w && GetClientRect(w, &r))
    {
        POINT a = { r.left, r.top }, b = { r.right, r.bottom };
        ClientToScreen(w, &a); ClientToScreen(w, &b);
        RECT s = { a.x, a.y, b.x, b.y };
        ClipCursor(&s);
    }
}

static bool KbVehicle()
{
    return (KeyboardPlayer() == 1 ? Player2Vehicle() : PlayerVehicle()) != nullptr;
}

static void MousePad(uint8_t* pad)
{
    const KbmConfig& c = g_cfgBuf[g_cfgIdx].kbm;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    const float dt = s_last.QuadPart && s_qpf.QuadPart ? static_cast<float>(now.QuadPart - s_last.QuadPart) / s_qpf.QuadPart : 1.0f / 60.0f;
    s_last = now;
    uint8_t* mgr = *reinterpret_cast<uint8_t**>(g_base + RVA_INPUTMGR);
    if (!PtrOk(mgr)) return;
    kbmm::LookIn in = {};
    in.live = c.mouse_look && mdl::KeyDownInGame(-1) && WorldLive();
    in.rawX = At<uint16_t>(mgr, MGR_MOUSE_X);
    in.rawY = At<uint16_t>(mgr, MGR_MOUSE_Y);
    in.dt = dt;
    in.inVehicle = in.live && KbVehicle();
    if (c.mouse_clip) Clip(in.live); else Clip(false);
    const kbmm::LookOut o = kbmm::LookStep(s_look, c, in);
    if (in.live && !s_saidLive)
    {
        s_saidLive = true;
        Log("[kbm] mouse camera live on input device %d (port %d, connected %d), sens %.2f / y %.2f, invert %d, hold %.1f s in vehicles\n",
            s_dev, At<int32_t>(pad, PAD_PORT), At<uint8_t>(pad, PAD_CONNECTED), c.mouse_sens, c.mouse_sens_y,
            c.mouse_invert_y, c.mouse_hold_veh);
    }
    if (!o.write) return;
    kbmm::RStick g = { At<uint8_t>(pad, PAD_RX), At<uint8_t>(pad, PAD_RY), At<int32_t>(pad, PAD_IRX), At<int32_t>(pad, PAD_IRY),
                       At<float>(pad, PAD_FRX), At<float>(pad, PAD_FRY) };
    const kbmm::RStick r = kbmm::Combine(g, o.x, o.y);
    At<uint8_t>(pad, PAD_RX) = r.bx; At<uint8_t>(pad, PAD_RY) = r.by;
    At<int32_t>(pad, PAD_IRX) = r.ix; At<int32_t>(pad, PAD_IRY) = r.iy;
    At<float>(pad, PAD_FRX) = r.fx; At<float>(pad, PAD_FRY) = r.fy;
}

// once, the first time the mouse's pad comes by: every device pad's port and connected flag (the test plan reads it)
static void SayPads()
{
    s_saidPads = true;
    uint8_t* pads = *reinterpret_cast<uint8_t**>(g_base + RVA_PADS);
    const uint32_t n = *reinterpret_cast<const uint32_t*>(g_base + RVA_NPADS);
    char line[512]; int k = 0;
    k += _snprintf_s(line + k, sizeof(line) - k, _TRUNCATE, "[kbm] input devices (%u):", n);
    for (uint32_t i = 0; PtrOk(pads) && i < n && i < 32 && k < 480; ++i)
    {
        uint8_t* p = pads + i * PAD_STRIDE;
        if (At<uint8_t>(p, PAD_CONNECTED) || At<int32_t>(p, PAD_PORT) >= 0)
            k += _snprintf_s(line + k, sizeof(line) - k, _TRUNCATE, " %u=port %d%s", i, At<int32_t>(p, PAD_PORT), At<uint8_t>(p, PAD_CONNECTED) ? "" : " (off)");
    }
    Log("%s\n", line);
}

// ---- 3. the camera distance cycle ------------------------------------------------------------------
// Each player picks the game's own camera or one of four presets (the key / the held buttons cycle). Players 1 / 2:
// the chase camera's per-frame request (both calls of 0x1408F0530 retargeted: the game's builder first, then the
// player's blend on req+0xA0 distance / +0xA4 height) - before the game's camera solves it, so its own wall handling
// applies - and the side offset on the rendered camera copy (Hook_CamCopy -> CamCopyShift). Players 3 / 4: four1's
// orbit cameras (fourp.h GuestCamWrite -> GuestCam).
static const uintptr_t FN_CAMREQ = 0x8F0530, SITE_CAMREQ_A = 0x8EF118, SITE_CAMREQ_B = 0x8F37B0;
static const uintptr_t RVA_PLAYERCAMS = 0x1C96130, PLAYERCAM_STRIDE = 0x35D0, REQ_DIST = 0xA0, REQ_HEIGHT = 0xA4;
static const uintptr_t RVA_PORTS = 0x1A97FA0, RVA_GPLAYERS = 0x1C74920;
static const struct { uintptr_t rva; uint8_t n; uint8_t b[12]; } kCamSig[] = {
    { 0x8F5EAB, 12, { 0x8B, 0x86, 0xC0, 0x34, 0x00, 0x00, 0x89, 0x83, 0xA4, 0x00, 0x00, 0x00 } },   // req+0xA4 = cam+0x34C0
    { 0x8F5EB7, 6,  { 0x8B, 0x86, 0xC4, 0x34, 0x00, 0x00 } },                                       // ... +0xA0 = cam+0x34C4
    { 0x8F0733, 12, { 0x8B, 0x87, 0xAC, 0x32, 0x00, 0x00, 0x89, 0x83, 0xA4, 0x00, 0x00, 0x00 } },   // the vehicle override
    { 0x8F0530, 9,  { 0x48, 0x85, 0xD2, 0x0F, 0x84, 0xCD, 0x03, 0x00, 0x00 } },                     // the builder's entry
    { 0x6CB227, 7,  { 0x48, 0x69, 0xC9, 0xD0, 0x35, 0x00, 0x00 } },                                 // imul rcx, rcx, 0x35D0
};
typedef uint64_t(__fastcall* CamReqFn)(void* cam, void* req);
static CallPatch g_camReqA = { "kbm cam A", SITE_CAMREQ_A, FN_CAMREQ, nullptr, 0, false };
static CallPatch g_camReqB = { "kbm cam B", SITE_CAMREQ_B, FN_CAMREQ, nullptr, 0, false };
static CamReqFn s_camReqOrig = nullptr;
static int  s_camMode[4] = {};                       // 0 = the game's own, 1 .. 4 a preset
static kbmm::CamBlend s_camCur[4] = { { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 } };
static double s_camAt[4] = {};                       // when each blend last stepped (QPC s)
static DWORD  s_camReqSeen[2] = {};                  // GetTickCount: player p's chase camera made a request
static bool   s_camNoDist[2] = {};                   // its last request had no distance (fix 2: moved on the view copy)
static int    s_camKindSaid[2] = {};
static kbmm::Hold s_camHold[4] = {};
static bool   s_camKeyWas = false;
static DWORD  s_padSkip[4] = {};                     // a port whose XInput read failed: not again for 2 s
static bool   s_camOn = false;

static double NowS() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return s_qpf.QuadPart ? static_cast<double>(t.QuadPart) / s_qpf.QuadPart : GetTickCount() / 1000.0; }

static const kbmm::CamBlend& CamBlendFor(int p)
{
    const KbmConfig& c = g_cfgBuf[g_cfgIdx].kbm;
    const double now = NowS();
    const float dt = s_camAt[p] > 0.0 ? static_cast<float>(now - s_camAt[p]) : 0.0f;
    s_camAt[p] = now;
    s_camCur[p] = kbmm::CamStep(s_camCur[p], kbmm::CamTarget(c, s_camMode[p]), dt, c.cam_smooth);
    return s_camCur[p];
}

static void CamCycle(int p, const char* by)
{
    s_camMode[p] = kbmm::CamNext(s_camMode[p]);
    Log("[kbm] player %d camera: %s (%s)\n", p + 1, s_camMode[p] ? (s_camMode[p] == 1 ? "1 over the shoulder" : s_camMode[p] == 2 ? "2 further" :
        s_camMode[p] == 3 ? "3 further still" : "4 far") : "the game's own", by);
}

// once a frame (the mouse's pad post-process): the key for the keyboard player, the held buttons for every player
static void CamInput(float dt)
{
    const KbmConfig& c = g_cfgBuf[g_cfgIdx].kbm;
    if (!c.cam_cycle || !s_camOn) return;
    if (!mdl::KeyDownInGame(-1) || !WorldLive()) { s_camKeyWas = false; for (auto& h : s_camHold) h = kbmm::Hold{}; return; }
    const bool key = c.cam_key > 0 && c.cam_key < 256 && (GetAsyncKeyState(c.cam_key) & 0x8000) && !Chord();
    if (key && !s_camKeyWas) CamCycle(KeyboardPlayer(), "key");
    s_camKeyWas = key;
    if (!c.cam_pad || !pad::g_getState) return;
    const DWORD now = GetTickCount();
    for (int p = 0; p < 4; ++p)
    {
        const int dev = At<int32_t>(reinterpret_cast<void*>(g_base + RVA_PORTS), 0x0C * p);
        const bool en = At<uint8_t>(reinterpret_cast<void*>(g_base + RVA_PORTS), 0x0C * p + 4) != 0;
        bool down = false;
        if (en && dev >= 0 && dev < 4 && static_cast<LONG>(now - s_padSkip[p]) >= 0)
        {
            XINPUT_STATE st;
            if (pad::g_getState(static_cast<DWORD>(dev), &st) == ERROR_SUCCESS)
            {
                uint32_t have = st.Gamepad.wButtons;
                if (st.Gamepad.bLeftTrigger > 128) have |= pad::kLT;
                if (st.Gamepad.bRightTrigger > 128) have |= pad::kRT;
                down = (have & c.cam_pad) == c.cam_pad;
            }
            else s_padSkip[p] = now + 2000;
        }
        if (kbmm::HoldStep(s_camHold[p], down, dt, c.cam_pad_hold)) CamCycle(p, "controller");
    }
}

static uint64_t __fastcall Hook_CamReq(void* cam, void* req)
{
    InterlockedIncrement(&g_inFlight);
    const uint64_t r = s_camReqOrig(cam, req);
    if (!g_unhooked && !s_fault && g_cfgBuf[g_cfgIdx].kbm.cam_cycle)
    {
        __try
        {
            const uintptr_t off = reinterpret_cast<uintptr_t>(cam) - (g_base + RVA_PLAYERCAMS);
            if (req && off % PLAYERCAM_STRIDE == 0 && off / PLAYERCAM_STRIDE < 2)
            {
                const int p = static_cast<int>(off / PLAYERCAM_STRIDE);
                s_camReqSeen[p] = GetTickCount();
                const kbmm::CamBlend& b = CamBlendFor(p);
                const float d0 = At<float>(req, REQ_DIST);
                s_camNoDist[p] = !(d0 > 0.0f);                       // fix 2: no distance of its own -> the view fallback
                if (s_camMode[p] && s_camKindSaid[p] != (s_camNoDist[p] ? 2 : 1))
                {
                    s_camKindSaid[p] = s_camNoDist[p] ? 2 : 1;
                    Log("[kbm] player %d camera request: distance %.2f height %.2f%s\n", p + 1, d0, At<float>(req, REQ_HEIGHT),
                        s_camNoDist[p] ? " - no distance of its own: the preset moves the picture instead" : "");
                }
                kbmm::CamApply(b, At<float>(req, REQ_DIST), At<float>(req, REQ_HEIGHT));
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [kbm] the camera cycle - [kbm] is off for this session\n");
        }
    }
    InterlockedDecrement(&g_inFlight);
    return r;
}

// The view camera copy (rows right / up / forward at +0x00 / +0x10 / +0x20, eye +0x30): the side offset of the player
// whose camera it is - the nearest of the players within 25 u, if that is player 1 or 2, and only while that player's
// chase camera is making requests (no cut-scene, no other camera). From lcudrive.cpp Hook_CamCopy, after the copy.
static void CamCopyShift(void* dst)
{
    if (g_unhooked || s_fault || !s_camOn || !g_cfgBuf[g_cfgIdx].kbm.cam_cycle) return;
    __try
    {
        uint8_t* c = static_cast<uint8_t*>(dst);
        if (!PtrOk(c)) return;
        const float e[3] = { At<float>(c, 0x30), At<float>(c, 0x34), At<float>(c, 0x38) };
        if (!kbmm::Fin(e[0]) || !kbmm::Fin(e[1]) || !kbmm::Fin(e[2])) return;
        int best = -1; float bd = 25.0f * 25.0f;
        uint8_t** players = reinterpret_cast<uint8_t**>(g_base + RVA_GPLAYERS);
        for (int i = 0; i < 4; ++i)
        {
            uint8_t* ch = players[i];
            if (!PtrOk(ch)) continue;
            const float dx = e[0] - At<float>(ch, 0xA8), dy = e[1] - At<float>(ch, 0xAC), dz = e[2] - At<float>(ch, 0xB0);
            const float d = dx * dx + dy * dy + dz * dz;
            if (d < bd) { bd = d; best = i; }
        }
        if (best < 0 || best > 1) return;                      // players 3 / 4: four1's cameras carry their own offset
        if (GetTickCount() - s_camReqSeen[best] > 150) return;
        const kbmm::CamBlend& b = s_camCur[best];               // (stepped by the request hook this frame)
        const float r[3] = { At<float>(c, 0x00), At<float>(c, 0x04), At<float>(c, 0x08) };
        const float u[3] = { At<float>(c, 0x10), At<float>(c, 0x14), At<float>(c, 0x18) };
        const float len = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (!(len > 0.9f && len < 1.1f)) return;                 // not a rotation: left alone
        const float rn[3] = { r[0] / len, r[1] / len, r[2] / len };
        float eye[3] = { e[0], e[1], e[2] };
        if (s_camNoDist[best])
        {
            // a request with no distance of its own (fix 2): the whole preset about the player
            if (b.scale == 1.0f && b.height == 0.0f && b.side == 0.0f) return;
            uint8_t* ch = players[best];
            const float f[3] = { At<float>(ch, 0xA8), At<float>(ch, 0xAC) + 1.0f, At<float>(ch, 0xB0) };
            const float up[3] = { 0.0f, 1.0f, 0.0f };
            kbmm::CamEye(b, eye, f, up, rn);
        }
        else
        {
            if (b.side == 0.0f) return;
            for (int i = 0; i < 3; ++i) eye[i] += rn[i] * b.side;
        }
        (void)u;
        for (int i = 0; i < 3; ++i) At<float>(c, 0x30 + 4 * i) = eye[i];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [kbm] the camera side offset - [kbm] is off for this session\n");
    }
}

// Players 3 / 4 (party slots 2 / 3): four1's orbit camera, just written into m (rows right / up / forward / eye),
// around the character position t (the orbit's focus is 1.2 above it).
static void GuestCam(int player, float* m, const float t[3])
{
    if (g_unhooked || s_fault || player < 2 || player > 3 || !g_cfgBuf[g_cfgIdx].kbm.cam_cycle) return;
    const float focus[3] = { t[0], t[1] + 1.2f, t[2] };
    kbmm::CamMatrix(CamBlendFor(player), m, focus);
}

static bool CamSigOk(uintptr_t base)
{
    __try
    {
        for (const auto& s : kCamSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("[kbm] camera cycle NOT installed: the code at rva 0x%llX is not what kbm1 was written against\n", (unsigned long long)s.rva);
                return false;
            }
        int32_t rel; std::memcpy(&rel, reinterpret_cast<const void*>(base + 0x6CB1F9 + 3), 4);   // lea rax, [0x141C96130]
        if (0x6CB1F9 + 7 + rel != static_cast<intptr_t>(RVA_PLAYERCAMS)) { Log("[kbm] camera cycle NOT installed: the player cameras moved\n"); return false; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}


static void __fastcall Hook_PadPost(void* pad)
{
    InterlockedIncrement(&g_inFlight);
    s_padOrig(pad);
    if (!g_unhooked && !s_fault)
    {
        __try
        {
            const KbmConfig& c = g_cfgBuf[g_cfgIdx].kbm;
            uint8_t* pads = *reinterpret_cast<uint8_t**>(g_base + RVA_PADS);
            // which pad (fix 2): re-picked once a second from the connected flags, logged when it changes
            const DWORD tk = GetTickCount();
            if (tk - s_devAt > 1000 || s_devCfg != c.mouse_device)
            {
                s_devAt = tk; s_devCfg = c.mouse_device;
                bool conn[32] = {};
                const uint32_t n = *reinterpret_cast<const uint32_t*>(g_base + RVA_NPADS);
                for (uint32_t i = 0; PtrOk(pads) && i < n && i < 32; ++i) conn[i] = At<uint8_t>(pads + i * PAD_STRIDE, PAD_CONNECTED) != 0;
                const int d = kbmm::MouseDevice(c.mouse_device, conn, static_cast<int>(n < 32 ? n : 32));
                if (d != s_dev) { s_dev = d; Log("[kbm] the mouse feeds input device %d (configured %d)\n", d, c.mouse_device); }
            }
            if (s_dev >= 0 && s_dev < 32 && pad == pads + s_dev * PAD_STRIDE)
            {
                if (!s_saidPads) SayPads();
                MousePad(static_cast<uint8_t*>(pad));
                static double s_inAt = 0.0;
                const double now = NowS();
                CamInput(s_inAt > 0.0 ? static_cast<float>(now - s_inAt) : 0.0f);
                s_inAt = now;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [kbm] the mouse camera - W / S and the mouse camera are off for this session\n");
            Clip(false);
        }
    }
    InterlockedDecrement(&g_inFlight);
}

static void Install(uintptr_t base)
{
    QueryPerformanceFrequency(&s_qpf);
    if (SigOk(base))
    {
        s_padOrig = reinterpret_cast<PadPostFn>(base + FN_PADPOST);
        g_padPatch.replacement = reinterpret_cast<void*>(&Hook_PadPost);
        if (!ApplyPatch(base, g_padPatch)) Log("[kbm] mouse camera NOT installed (the pad call site)\n");
    }
    // fix 2: the three control-copy calls (all must resolve to 0x1404AC720; the tilt constant must be where we read it)
    {
        static const uint8_t kTilt[7] = { 0x0F, 0x2F, 0x1D, 0x82, 0x44, 0x7F, 0x00 };   // comiss xmm3, [0x140CA0DB4]
        bool ok = std::memcmp(reinterpret_cast<const void*>(base + 0x4AC92B), kTilt, 7) == 0;
        s_copyOrig = reinterpret_cast<CtrlCopyFn>(base + FN_CTRLCOPY);
        for (CallPatch& cp : g_copyPatch) { cp.replacement = reinterpret_cast<void*>(&Hook_CtrlCopy); if (ok) ok = ApplyPatch(base, cp); }
        if (!ok) { for (CallPatch& cp : g_copyPatch) RemovePatch(base, cp); Log("[kbm] control-copy hook NOT installed: W may not drive cars in the stick-direction mode\n"); }
    }
    if (CamSigOk(base))
    {
        s_camReqOrig = reinterpret_cast<CamReqFn>(base + FN_CAMREQ);
        g_camReqA.replacement = g_camReqB.replacement = reinterpret_cast<void*>(&Hook_CamReq);
        const bool a = ApplyPatch(base, g_camReqA), b = ApplyPatch(base, g_camReqB);
        s_camOn = a && b && g_padPatch.applied;              // the input step rides on the pad hook
        if (!s_camOn) { RemovePatch(base, g_camReqA); RemovePatch(base, g_camReqB); Log("[kbm] camera cycle NOT installed\n"); }
    }
    void** vt = reinterpret_cast<void**>(base + RVA_VT_BOAT);
    void** slot = &vt[eng::SLOT_UPDATE];
    if (reinterpret_cast<uintptr_t>(*slot) != base + FN_BOAT_UPDATE)
    {
        Log("[kbm] boat hook NOT installed: boat vtable slot 91 holds %p, not ApiVehicleBoat::Update - W / S drive cars only\n", *slot);
        return;
    }
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return;
    s_boatOrig = reinterpret_cast<UpdateFn>(*slot);
    s_boatSlot = slot;
    *slot = reinterpret_cast<void*>(&BoatThunk);
    VirtualProtect(slot, sizeof(void*), old, &old);
    Log("[kbm] hooked ApiVehicleBoat::Update (W / S on boats)\n");
}

static void Uninstall(uintptr_t base)
{
    s_camOn = false;
    for (CallPatch& cp : g_copyPatch) RemovePatch(base, cp);
    RemovePatch(base, g_camReqA);
    RemovePatch(base, g_camReqB);
    RemovePatch(base, g_padPatch);
    if (s_boatSlot)
    {
        DWORD old = 0;
        if (VirtualProtect(s_boatSlot, sizeof(void*), PAGE_READWRITE, &old))
        {
            if (*s_boatSlot == reinterpret_cast<void*>(&BoatThunk)) *s_boatSlot = reinterpret_cast<void*>(s_boatOrig);
            VirtualProtect(s_boatSlot, sizeof(void*), old, &old);
        }
        s_boatSlot = nullptr;
    }
    if (s_clipped) { s_clipped = false; ClipCursor(nullptr); }
}

} // namespace kbm
