// =============================================================================================
//  cam1.h - [cam1] the vehicle / flight follow camera: a free right stick, a drift back only after an idle delay,
//  and a floor under the camera's pitch (Notes 112). Needs (before it): Log, g_base, PtrOk, At, g_unhooked,
//  g_inFlight, hooks.h (CallPatch), engine.h (eng::), jetpack.h (jp::Find, jp::JP_STATE), PlayerVehicle /
//  Player2Vehicle. Pure logic: cam1_model.h.
//
//  The players' chase cameras (0x141C96130 + p * 0x35D0, p = the game's player index 0 / 1) turn themselves in
//  0x1408F27C0(updater, cam, req) - its one call site 0x1408F4DDA is retargeted to Hook_Rot:
//    before the game's call: the live profile's three turn rates ([req+0xF0] +0x44 / +0x4C / +0x50) are swapped for
//      cam1's (cam1_model.h Plan) when the camera follows a vehicle (req+0x49, the vehicle override the vehicle
//      camera 0x1406CAD00 hands over) or the player's jetpack flight;
//    after it: the profile's own values back, then the pitch floor on the request's eye delta (req+0x80..+0x88).
//  Players 3 / 4 (four1) have their own orbit cameras (fourp.h) and are not touched.
//  Cost: one call per player camera per frame; outside a vehicle a cached (100 ms) jetpack check; ~40 loads/stores
//  and one asin when active. No allocation, no thread. Off: [vehcam] enable = 0 (read on every config reload).
// =============================================================================================
#pragma once
#include "cam1_model.h"

namespace cam1 {

static const uintptr_t SITE_ROT = 0x8F4DDA, FN_ROT = 0x8F27C0;
static const uintptr_t RVA_PLAYERCAMS = 0x1C96130, PLAYERCAM_STRIDE = 0x35D0;
static const uintptr_t RVA_PADPTRS = 0x1C7B240;              // -> array of the players' pads, indexed by req+0xAC
static const uintptr_t CAM_EYE = 0x3300, CAM_LOOKAT = 0x3380;  // goal positions (vec4) of the eye / look-at springs
static const uintptr_t REQ_DT = 0x4C, REQ_MOVING = 0x48, REQ_OVERRIDE = 0x49, REQ_EYE_D = 0x80, REQ_CARRY = 0x90,
                       REQ_PAD = 0xAC, REQ_PROFILE = 0xF0;
static const uintptr_t PROF_PAN_AUTO = 0x44, PROF_USER = 0x4C, PROF_MOVING = 0x50;
static const uintptr_t PAD_RX = 0x58, PAD_RY = 0x59;

// The code these offsets were read from, checked before the call site is patched [P] (Notes 112 section 2).
static const struct { uintptr_t rva; uint8_t n; uint8_t b[10]; } kSig[] = {
    { 0x8F28DB, 5,  { 0xF3, 0x0F, 0x5C, 0x43, 0x4C } },                         // subss xmm0, [rbx+0x4C]   (dt)
    { 0x8F28EC, 7,  { 0x48, 0x8B, 0x83, 0xF0, 0x00, 0x00, 0x00 } },             // mov rax, [rbx+0xF0]      (profile)
    { 0x8F290A, 6,  { 0xF3, 0x44, 0x0F, 0x10, 0x50, 0x44 } },                   // movss xmm10, [rax+0x44]  pan_auto
    { 0x8F2A49, 3,  { 0x48, 0x8B, 0x05 } },                                     // mov rax, [0x141C7B240]   (pads)
    { 0x8F2A57, 4,  { 0x0F, 0xB6, 0x42, 0x58 } },                               // movzx eax, byte [rdx+0x58]  RX
    { 0x8F2A60, 4,  { 0x0F, 0xB6, 0x42, 0x59 } },                               // movzx eax, byte [rdx+0x59]  RY
    { 0x8F2B5A, 4,  { 0x44, 0x38, 0x6B, 0x48 } },                               // cmp [rbx+0x48], r13b     (moving)
    { 0x8F2B6B, 6,  { 0xF3, 0x44, 0x0F, 0x10, 0x50, 0x50 } },                   // movss xmm10, [rax+0x50]  moving_auto
    { 0x8F2B7A, 5,  { 0xF3, 0x0F, 0x10, 0x40, 0x4C } },                         // movss xmm0, [rax+0x4C]   pan_user (yaw)
    { 0x8F2E93, 5,  { 0xF3, 0x0F, 0x59, 0x48, 0x4C } },                         // mulss xmm1, [rax+0x4C]   pan_user (pitch)
    { 0x8F072F, 4,  { 0xC6, 0x43, 0x49, 0x01 } },                               // mov byte [rbx+0x49], 1   (vehicle)
    { 0x8F05B8, 7,  { 0x48, 0x8D, 0x87, 0x10, 0x35, 0x00, 0x00 } },             // lea rax, [rdi+0x3510]    (live profile)
    { 0x8EF4C6, 8,  { 0xF3, 0x0F, 0x58, 0x95, 0xA0, 0x00, 0x00, 0x00 } },       // addss xmm2, [rbp+0xA0]   eye += req+0x80
};

typedef void(__fastcall* RotFn)(void* upd, void* cam, void* req);
static CallPatch g_rotPatch = { "cam1 turn", SITE_ROT, FN_ROT, nullptr, 0, false };
static RotFn s_rotOrig = nullptr;
static volatile LONG s_fault = 0;
static bool s_on = false;

static cam1m::Cfg s_cfg[2] = { cam1m::Defaults(), cam1m::Defaults() };
static volatile LONG s_cfgIdx = 0;
static const cam1m::Cfg& Cfg() { return s_cfg[s_cfgIdx]; }

static cam1m::Player s_pl[2] = { cam1m::NewPlayer(), cam1m::NewPlayer() };
static DWORD s_jpAt[2] = {};                 // the jetpack check, cached 100 ms
static bool  s_jpOn[2] = {};
static int   s_saidKind[2] = { -1, -1 };
static bool  s_saidFloor[2][3] = {};
static LARGE_INTEGER s_qpf = {};

static void LoadIni(const char* path)
{
    const LONG next = 1 - s_cfgIdx;
    s_cfg[next] = cam1m::Load(path);
    InterlockedExchange(&s_cfgIdx, next);
}

static double NowS()
{
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return s_qpf.QuadPart ? static_cast<double>(t.QuadPart) / static_cast<double>(s_qpf.QuadPart) : GetTickCount() / 1000.0;
}

// The player p's jetpack flight is on: the add-on exists (climbing, hovering, or spent and still in the air: it is
// deleted on landing, Notes 30 section 1.4). Cached 100 ms - jp::Find walks the character's add-ons.
static bool JetpackOn(int p)
{
    const DWORD now = GetTickCount();
    if (now - s_jpAt[p] < 100) return s_jpOn[p];
    s_jpAt[p] = now;
    s_jpOn[p] = false;
    if (!jp::g_find) return false;
    uint8_t* ch = reinterpret_cast<uint8_t**>(g_base + eng::RVA_PLAYERS)[p];
    if (!PtrOk(ch)) return false;
    void* add = jp::Find(ch);
    if (!PtrOk(add)) return false;
    const int32_t st = At<int32_t>(add, jp::JP_STATE);
    s_jpOn[p] = st >= 1 && st <= 3;
    return s_jpOn[p];
}

// The player p sits in a vehicle (lcudrive's PlayerVehicle / Player2Vehicle), cached 250 ms: for a vehicle whose
// camera does not come through the vehicle override (req+0x49 = 0; the helicopter is unproven, Notes 82 section 6).
static DWORD s_vehAt[2] = {};
static bool  s_vehOn[2] = {};
static bool InVehicle(int p)
{
    const DWORD now = GetTickCount();
    if (now - s_vehAt[p] < 250) return s_vehOn[p];
    s_vehAt[p] = now;
    s_vehOn[p] = (p == 0 ? PlayerVehicle() : Player2Vehicle()) != nullptr;
    return s_vehOn[p];
}

struct Saved
{
    uint8_t* prof;
    float    pan, user, moving;
    int      p;
    cam1m::Kind kind;
};

static void SayKind(int p, cam1m::Kind kind, const uint8_t* req, const Saved& sv)
{
    if (!Cfg().log || s_saidKind[p] == static_cast<int>(kind)) return;
    s_saidKind[p] = static_cast<int>(kind);
    const cam1m::Cfg& c = Cfg();
    if (kind == cam1m::kVehicle)
    {
        void* veh = p == 0 ? PlayerVehicle() : Player2Vehicle();
        Log("[cam1] player %d vehicle camera (class %d%s): stick x%.2f (stock %.2f rad/s), drift back after %.2f s at up to %.0f deg/s "
            "(stock %.2f rad/s at once), pitch floor %s%.1f deg\n", p + 1, PtrOk(veh) ? At<int32_t>(veh, eng::VEH_CLASS) : -1,
            At<uint8_t>(const_cast<uint8_t*>(req), REQ_OVERRIDE) ? "" : ", no vehicle override", c.stick_sens, sv.user,
            c.recenter_delay, c.recenter_speed, sv.moving, c.pitch_floor ? "" : "OFF ", c.pitch_min);
    }
    else if (kind == cam1m::kJetpack)
        Log("[cam1] player %d jetpack camera: stick x%.2f, pitch floor %s%.1f deg\n", p + 1, c.stick_sens, c.pitch_floor ? "" : "OFF ", c.pitch_min);
}

// Before the game's turn step. Returns true when it changed the profile (Post must then run).
static bool Pre(uint8_t* cam, uint8_t* req, Saved& sv)
{
    const cam1m::Cfg& c = Cfg();
    if (!c.enable || !s_on) return false;
    const uintptr_t off = reinterpret_cast<uintptr_t>(cam) - (g_base + RVA_PLAYERCAMS);
    if (off % PLAYERCAM_STRIDE != 0 || off / PLAYERCAM_STRIDE >= 2 || !req) return false;
    const int p = static_cast<int>(off / PLAYERCAM_STRIDE);
    __try
    {
        cam1m::Kind kind = cam1m::kNone;
        if (At<uint8_t>(req, REQ_OVERRIDE)) kind = c.vehicles ? cam1m::kVehicle : cam1m::kNone;
        else if (c.vehicles && InVehicle(p)) kind = cam1m::kVehicle;      // no override: the game never drifts it back (req+0x48 stays 0)
        else if (c.jetpack && JetpackOn(p)) kind = cam1m::kJetpack;
        if (kind == cam1m::kNone) { if (s_saidKind[p] > 0) s_saidKind[p] = 0; return false; }
        uint8_t* prof = At<uint8_t*>(req, REQ_PROFILE);
        if (!PtrOk(prof)) return false;
        float sx = 0.0f, sy = 0.0f;
        uint8_t** pads = *reinterpret_cast<uint8_t***>(g_base + RVA_PADPTRS);
        const int32_t pi = At<int32_t>(req, REQ_PAD);
        if (PtrOk(pads) && pi >= 0 && pi < 16)
        {
            uint8_t* pad = pads[pi];
            if (PtrOk(pad)) { sx = cam1m::StickAxis(At<uint8_t>(pad, PAD_RX)); sy = cam1m::StickAxis(At<uint8_t>(pad, PAD_RY)); }
        }
        sv.prof = prof; sv.p = p; sv.kind = kind;
        sv.pan = At<float>(prof, PROF_PAN_AUTO); sv.user = At<float>(prof, PROF_USER); sv.moving = At<float>(prof, PROF_MOVING);
        if (!cam1m::Fin(sv.pan) || !cam1m::Fin(sv.user) || !cam1m::Fin(sv.moving)) return false;
        const cam1m::Gains g = cam1m::Plan(c, s_pl[p], NowS(), sx, sy, kind, sv.user, sv.pan, sv.moving);
        SayKind(p, kind, req, sv);
        At<float>(prof, PROF_USER) = g.user;
        At<float>(prof, PROF_PAN_AUTO) = g.panAuto;
        At<float>(prof, PROF_MOVING) = g.movingAuto;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [cam1] before the camera turn - [vehcam] is off for this session\n");
    }
    return false;
}

// After it: the profile's own values back, then the pitch floor.
static void Post(uint8_t* cam, uint8_t* req, const Saved& sv)
{
    __try
    {
        At<float>(sv.prof, PROF_PAN_AUTO) = sv.pan;
        At<float>(sv.prof, PROF_USER) = sv.user;
        At<float>(sv.prof, PROF_MOVING) = sv.moving;
        const cam1m::Cfg& c = Cfg();
        if (!c.pitch_floor || s_fault) return;
        // where the eye goal goes this frame (0x1408EF4C6..0x1408EF50E: eye += req+0x80, += req+0x90) and the look-at goal
        float e[3], l[3], o[3];
        for (int k = 0; k < 3; ++k)
        {
            e[k] = At<float>(cam, CAM_EYE + 4 * k) + At<float>(req, REQ_EYE_D + 4 * k) + At<float>(req, REQ_CARRY + 4 * k);
            l[k] = At<float>(cam, CAM_LOOKAT + 4 * k);
            if (!cam1m::Fin(e[k]) || !cam1m::Fin(l[k])) return;
        }
        if (!cam1m::PitchFloor(s_pl[sv.p], e, l, c.pitch_min * cam1m::kDeg, o)) return;
        for (int k = 0; k < 3; ++k) At<float>(req, REQ_EYE_D + 4 * k) += o[k] - e[k];
        float elev = 0.0f, len = 0.0f;
        if (c.log && !s_saidFloor[sv.p][sv.kind] && cam1m::Elevation(e, l, elev, len))
        {
            s_saidFloor[sv.p][sv.kind] = true;
            Log("[cam1] player %d %s camera: the pitch floor raised it (it was %.1f deg above its look-at point, %.1f u away)\n",
                sv.p + 1, sv.kind == cam1m::kVehicle ? "vehicle" : "jetpack", elev / cam1m::kDeg, len);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [cam1] after the camera turn - [vehcam] is off for this session\n");
    }
}

static void __fastcall Hook_Rot(void* upd, void* cam, void* req)
{
    InterlockedIncrement(&g_inFlight);
    Saved sv = {};
    const bool did = !g_unhooked && !s_fault && Pre(static_cast<uint8_t*>(cam), static_cast<uint8_t*>(req), sv);
    s_rotOrig(upd, cam, req);
    if (did) Post(static_cast<uint8_t*>(cam), static_cast<uint8_t*>(req), sv);
    InterlockedDecrement(&g_inFlight);
}

static bool SigOk(uintptr_t base)
{
    __try
    {
        for (const auto& s : kSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("[cam1] NOT installed: the code at rva 0x%llX is not what cam1 was written against\n", (unsigned long long)s.rva);
                return false;
            }
        int32_t rel; std::memcpy(&rel, reinterpret_cast<const void*>(base + 0x8F2A49 + 3), 4);
        if (0x8F2A49 + 7 + rel != static_cast<intptr_t>(RVA_PADPTRS)) { Log("[cam1] NOT installed: the pad table moved\n"); return false; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}

static void Install(uintptr_t base, const char* iniPath)
{
    QueryPerformanceFrequency(&s_qpf);
    LoadIni(iniPath);
    if (!SigOk(base)) return;
    s_rotOrig = reinterpret_cast<RotFn>(base + FN_ROT);
    g_rotPatch.replacement = reinterpret_cast<void*>(&Hook_Rot);
    s_on = ApplyPatch(base, g_rotPatch);
    const cam1m::Cfg& c = Cfg();
    Log("[cam1] vehicle / flight camera %s: [vehcam] enable %d, stick x%.2f, drift back after %.2f s at %.0f deg/s (ease %.2f s), "
        "pitch floor %d at %.1f deg, vehicles %d, jetpack %d\n", s_on ? "hooked" : "NOT installed (the call site)", c.enable,
        c.stick_sens, c.recenter_delay, c.recenter_speed, c.recenter_ease, c.pitch_floor, c.pitch_min, c.vehicles, c.jetpack);
}

static void Uninstall(uintptr_t base)
{
    s_on = false;
    RemovePatch(base, g_rotPatch);
}

} // namespace cam1
