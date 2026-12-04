// =============================================================================================
//  boatphys.h - [boatphys1] the player's boat physics: the engine side (2026-11-29, Notes 96).
//  The decisions are boatphys_model.h (pure; test\boatphys_harness.cpp). This file hooks, reads, writes, logs.
//
//  WHERE IT RUNS [P, exe TimeDateStamp 0x591B08C3]
//    ApiVehicleBoat::Update = vtable 0x140CE5A08 slot 91 (0x1404ECAC0, (veh, dt)). kbm.h already puts its W / S
//    thunk there; Install chains on whatever the slot holds (kbm's thunk or the stock function), so the order is
//    ours -> kbm -> stock. For EVERY boat: its position / heading / speed go into the wake table (cheap reads).
//    For a boat a PLAYER drives (its user data's driver has ch+0x3E1 set), of a known tier, not path-driven:
//      Pre   the body's linear / angular velocity (body+0x20 / +0x30) and veh+0xFC6 before the stock Update;
//      Post  after it: the water height (0x1404EC400, the stock boat's own query: its ray starts 0.5 u above the
//            origin, 1 u long; FLT_MAX = none; it leaves veh+0x1025 = 0 when the hit is land), the inputs from
//            the working block veh+0x368 (+0x0C throttle, +0x10 reverse, +0x14 brake, +0x18 handbrake, +0x37
//            boost) and the steer from the source block veh+0x360 read in Pre (the stock vslot 0x310,
//            0x1404ECFE0, negates the SOURCE steer in place while reversing; Pre reads it first);
//            bpm::Step -> the two velocities written back = the pre-Update ones + the model's accelerations x dt.
//            That throws away everything the stock Update did to the velocities - its gravity, the height servo
//            0x1404EC940 (vy += (clamp(waterY + 0.25 - y) - vy) * 30 * dt), the attitude servo 0x1404DDBB0
//            (adds to body+0x30), the booster thrust - and nothing else: the Dyno step integrates what we wrote,
//            collisions included (the plane.h recipe, Notes 23 / 28).
//            The drive joint ([veh+0xFE8]+8, a ContactJoint set by 0x1404E2BE0 every frame: side grip + a velocity
//            motor to the drivetrain speed, capped at the def's Max Velocity) is switched off for this step
//            (joint+0x28 = 0; the stock code sets it back to 1 in its next Update, so stock resumes by itself).
//            The stock jump (0x1404A6470: v += up * Jump, sets fc6 bit 2; boats need fc6 bit 3, Notes 23 #7) fired
//            inside the Update is detected by fc6 bit 2 rising and handed to the model (x jump_scale).
//      Drag  the base update's linear drag (0x1404AC080, F = -0.375 m v) is skipped for these boats in Hook_Drag
//            (OwnsDrag), as for the player's car.
//    The model's Max Velocity / chase-camera fields (def+0x174 Max Velocity; +0x188 / +0x18C FollowHeight /
//    Distance; +0x194 / +0x198 their "Max", blended in by (|v| - 4) / (Max Velocity - 4) [P: airplane.h]) are
//    set for the driven model while a player drives one (def_patch) and put back 1.5 s after the last one,
//    on `[`, enable = 0, a fault and unhook. Shared per model: traffic boats of the same model see them too.
//  Camera: CamShake (from Hook_CamCopy, after gfx::Cam) adds the slam shake / the speed buzz to the rendered
//  camera copy of the view nearest the boat - the game's camera object is never written.
//  Fault: any exception here = stock boats for the session (the defs put back, the slot left chaining to the
//  original). Stock switch: [boatphys] enable = 0, or `[` (lcudrive off).
// =============================================================================================
#pragma once
#include "boatphys_model.h"

namespace bp {

static const uintptr_t RVA_VT_BOAT = 0xCE5A08, SLOT_UPDATE = 91, FN_BOAT_UPDATE = 0x4ECAC0;
static const uintptr_t FN_WATER  = 0x4EC400;    // float (veh): the water height under the hull, FLT_MAX = none [P]
// boatphys3: how a stock boat REALLY floats [P]: the engine's Dyno water volumes. ApiVehicleDynoListener (vtable 0x140CDD048,
// RTTI) slot 16 = 0x1404A31D0 (this, water, vehicle instance, float* buoyancy, float* drag) is called for a body in a water
// volume: it writes the buoyancy Remap3(lerp(BuoyancyMin, Max, speed / Max Velocity); 0.1, 4, 16) and the water drag
// Remap3(def+0x1BC; 0.005, 0.05, 1) for the caller to apply, sets fc6 |= 8 (in water) and veh+0xF58 = how deep (from the
// volume's bounds 0x140AB9C20: its max y is the surface). The float servo 0x1404EC940 / its ray found nothing in the
// open sea (2026-11-29 23:32 log: 1024 = 1 on every boat).
static const uintptr_t RVA_FLUID_SLOT = 0xCDD0C8, FN_FLUID = 0x4A31D0;
// boatphys6: the stock sea boundary [P]. ApiVehicleUserData_Boat (vtable 0x140C614F8) slot 3 = 0x1401A9E20 (ud, char, seat),
// for a player in seat 1: when the boat's tile (the 30 u grid: A = (x + 450) / 30, B = -(z - 450) / 30, id A*100 + B;
// 0x140612850 / 0x140609F40) is a ZONE 0 'Boundary Limits' tile (0x140190530 -> 0; LegoCityVehicleSettings.txt), or it is
// inside a TurnAround zone, or within 40 u of (-79, 41) on tiles 11..13 x 12..14, it sets ud+0x12A0 = 1: the input lock
// [char+0x340]+0xB0 |= 8, a forced 4 u/s (veh vt 0x270) and a yaw target from its OWN heading copy ud+0x12C0 turning
// at 10000 BAM/s (veh vt 0x268), until that copy crosses the push direction ud+0x12B0 / +0x12B8; then 0, and again at
// once while still on a boundary tile. Our velocities ignore the forced speed and yaw, so a fast boat that ran deep into
// the ring sat there with the input locked (log 2026-11-30 01:41: 3.7 u/s for 70 s). FireBoat's slot 3 (0x1401A4060)
// calls it at 0x1401A42D4.
static const uintptr_t RVA_BOATUD_SLOT = 0xC61510, FN_BOATUD = 0x1A9E20, SITE_FIREBOATUD = 0x1A42D4;
static const uintptr_t FN_LEVELS = 0x606BE0, FN_GRIDOF = 0x47C0, FN_TILEZONE = 0x190530;
static const uintptr_t UD_STATE = 0x12A0, UD_PUSHX = 0x12B0, UD_PUSHZ = 0x12B8, CH_CTL = 0x340, CTL_FLAGS = 0xB0;
static const uintptr_t SITE_WATER = 0x4EC961;   // the stock float servo 0x1404EC940's call to it (its only use in the Update) [P]
static const uintptr_t FN_BOUNDS = 0xAB9C20;    // (instance, vec4* a, vec4* b): the body's bounds via vt[4] [P]
static const uintptr_t VEH_DRIVE = 0xFE8;       // -> boat drive (+8 = its ContactJoint) [P 0x1404EC891, 0x1404E2A30]
static const uintptr_t JNT_ON    = 0x28;        // byte: BuildRows skips the joint when 0 [P Notes 20]
static const uintptr_t VEH_FC6   = 0xFC6;       // bit 2 = a jump in progress [P Notes 23]
static const uintptr_t VEH_LAND  = 0x1025;      // 0 = land under the hull (0x1404EC6A4) [P]
static const uintptr_t VEH_ATTACH = 0x4C8;      // non-null: posed on a parent object (0x1404ADDD0); logged, not gated
static const uintptr_t DRV_BOOSTING = 0x1190;   // drivetrain byte: the booster is active [P Notes 23 #4]
static const uintptr_t CTRL_BOOST = 0x37;       // input byte: the boost button [P Notes 21]
static const uintptr_t CTRL_HORN = 0x35, CTRL_HORN_B = 0x36;   // input bytes: the horn held (LB / L3) [P airplane.h, Notes 37]
static const uintptr_t DEF_JUMP   = 0x1A70;     // VehicleDefBoat Jump [P registration 0x1404CEB71]
static const uintptr_t DEF_MAXV = 0x174, DEF_CAMH = 0x188, DEF_CAMD = 0x18C, DEF_CAMHM = 0x194, DEF_CAMDM = 0x198;
static const uintptr_t PLAYERS = 0x1C74920;     // MechCharacter* [4]

typedef void (__fastcall* UpdateFn)(void* veh, float dt);
typedef float (__fastcall* WaterFn)(void* veh);
typedef void (__fastcall* BoundsFn)(void* inst, float* a, float* b);

static UpdateFn s_orig = nullptr;
static void**   s_slot = nullptr;
static volatile bool g_fault = false;
// boatphys2: the water height the STOCK servo got this Update (its call site redirected). boatphys1 called the query
// again after the Update and never wrote a frame in play (11-29 log: top seen 0.0 on every boat).
static CallPatch s_waterPatch = { "boat water", SITE_WATER, FN_WATER, nullptr, 0, false };
static void*  s_curVeh = nullptr;
static float  s_curWater = 0.0f;
static bool   s_curHave = false;
static float __fastcall WaterHook(void* veh)
{
    const float w = reinterpret_cast<WaterFn>(g_base + FN_WATER)(veh);
    if (veh == s_curVeh) { s_curWater = w; s_curHave = true; }
    return w;
}

// ---- the wake table: every boat's last update --------------------------------------------------------------
struct WakeRec { void* veh; float x, z, fx, fz, spd; DWORD at; };
static WakeRec s_wake[32] = {};

static void WakeNote(void* veh, const float* pos, const float* f, const float* v)
{
    const DWORD now = GetTickCount();
    float fx = f[0], fz = f[2]; const float l = std::sqrt(fx * fx + fz * fz);
    if (!(l > 0.1f)) return;
    fx /= l; fz /= l;
    WakeRec* slot = nullptr;
    for (WakeRec& w : s_wake) if (w.veh == veh) { slot = &w; break; }
    if (!slot) for (WakeRec& w : s_wake) if (!w.veh || now - w.at > 1500) { slot = &w; break; }
    if (!slot) return;
    *slot = { veh, pos[0], pos[2], fx, fz, v[0] * fx + v[2] * fz, now };
}

static int WakeGather(bpm::Src* out, int cap, const float* pos, float radius)
{
    const DWORD now = GetTickCount();
    int n = 0;
    for (const WakeRec& w : s_wake)
    {
        if (!w.veh || now - w.at > 300 || n >= cap) continue;
        const float dx = w.x - pos[0], dz = w.z - pos[2];
        if (dx * dx + dz * dz > radius * radius) continue;
        out[n++] = { w.veh, w.x, w.z, w.fx, w.fz, w.spd, 0.7f };
    }
    return n;
}

// ---- the defs we patched -------------------------------------------------------------------------------------
struct DefRec { void* def; float maxv, h, d, hm, dm; float want; DWORD seen; };
static DefRec s_def[4] = {};

static void DefPut(DefRec& r, const char* why)
{
    __try
    {
        if (r.def && PtrOk(r.def))
        {
            At<float>(r.def, DEF_MAXV) = r.maxv; At<float>(r.def, DEF_CAMHM) = r.hm; At<float>(r.def, DEF_CAMDM) = r.dm;
            Log(">>> boatphys: def %p back to stock (Max Velocity %.2f, camera max %.2f / %.2f) - %s\n", r.def, r.maxv, r.hm, r.dm, why);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    r = DefRec{};
}

static void DefRestoreAll(const char* why) { for (DefRec& r : s_def) if (r.def) DefPut(r, why); }

static DefRec* DefFind(void* def) { for (DefRec& r : s_def) if (r.def == def) return &r; return nullptr; }

// The stock Max Velocity of a model: from our record if we patched it.
static float StockMaxV(void* def) { DefRec* r = DefFind(def); return r ? r->maxv : At<float>(def, DEF_MAXV); }

static void DefApply(void* def, float top, const bpm::Params& p)
{
    const DWORD now = GetTickCount();
    DefRec* r = DefFind(def);
    if (!r)
    {
        const float mv = At<float>(def, DEF_MAXV);
        if (!(mv > 0.3f && mv < 15.0f)) return;                                 // not a value we know: left alone
        for (DefRec& c : s_def) if (!c.def) { r = &c; break; }
        if (!r) return;
        *r = { def, mv, At<float>(def, DEF_CAMH), At<float>(def, DEF_CAMD), At<float>(def, DEF_CAMHM), At<float>(def, DEF_CAMDM), top, now };
        At<float>(def, DEF_MAXV) = top;
        At<float>(def, DEF_CAMDM) = std::fmax(r->dm, r->d * p.cam_far);
        At<float>(def, DEF_CAMHM) = std::fmax(r->hm, r->h * (1.0f + 0.35f * (p.cam_far - 1.0f)));
        Log(">>> boatphys: def %p Max Velocity %.2f -> %.1f, chase camera at speed %.2f / %.2f -> %.2f / %.2f\n", def, mv, top,
            r->hm, r->dm, At<float>(def, DEF_CAMHM), At<float>(def, DEF_CAMDM));
    }
    r->seen = now;
}

static void DefTick()
{
    const DWORD now = GetTickCount();
    for (DefRec& r : s_def) if (r.def && now - r.seen > 1500) DefPut(r, "no player boat of this model for 1.5 s");
}


// ---- per player ---------------------------------------------------------------------------------------------
struct Ctx
{
    void* veh = nullptr; void* def = nullptr;
    bpm::Tier tier = bpm::kNone; bpm::TierP tp = {};
    bpm::State st;
    float L = 3.0f, B = 1.4f;
    char  name[48] = {};
    DWORD seen = 0, sumAt = 0;
    float pv[3] = {}, pw[3] = {}; uint8_t fc6 = 0; float steer = 0.0f; bool pre = false;
    float shake = 0.0f, buzz = 0.0f, pos[3] = {};
    float telAcc = 0.0f;
    int   faults = 0;
    int   nOurs = 0, nWhy[6] = {}, nStockW = 0, nOwnW = 0; bool diag = false; DWORD boardAt = 0;
    volatile float wTop = 0.0f; volatile DWORD wAt = 0; volatile bool wrote = false;   // the water volume's surface (FluidHook)
    float buoy0 = -1.0f, drag0 = -1.0f;                                              // the engine's values, as it computed them
    int   nFluid = 0, nSea = 0, nMeasure = 0, calN = 0; float calSum = 0.0f, ride = 0.0f; bool calDone = false;
    int   nAi = 0, nPad = 0; bool aiLogged = false;                                     // frames an AI / script fed the inputs
    volatile bool turnBack = false; volatile DWORD tbAt = 0, tbStart = 0; volatile float pushX = 0.0f, pushZ = 0.0f;
    DWORD wallLogAt = 0; int nWall = 0, nTurnBack = 0, nCancel = 0;
    float revT = 0.0f; bool revLogged = false;                                       // boatphys11: time astern
    int   nSkip = 0;                                                                   // boatphys10: stock zone checks skipped
    int   nEdge = 0; float edgeMax = 0.0f; DWORD edgeLogAt = 0; float goodX = 0.0f, goodZ = 0.0f; DWORD goodAt = 0; int nDry = 0;
    volatile int trace = 0; const char* traceWhy = ""; char wsrc = '?'; int traces = 0;    // the frame trace (boatphys9)
};
static Ctx s_ctx[4];

typedef bool (__fastcall* FluidFn)(void* self, void* water, void* inst, float* buoy, float* drag);
static FluidFn s_fluidOrig = nullptr;
static void**  s_fluidSlot = nullptr;

// The engine's water-volume callback for a vehicle: the surface for a player's boat; and for a boat whose frame we wrote,
// the engine's buoyancy and water drag set to 0 (our hull model is the only float; both would push on top of it).
// ---- the sea boundary --------------------------------------------------------------------------------------
typedef void* (__fastcall* PtrFn)();
typedef void* (__fastcall* GridOfFn)(void* holder);
typedef int   (__fastcall* TileZoneFn)(uint16_t tile);
typedef void  (__fastcall* BoatUdFn)(void* ud, void* ch, int seat);
static BoatUdFn s_udOrig = nullptr;
static void** s_udSlot = nullptr;
static CallPatch s_fireUdPatch = { "fireboat bounds", SITE_FIREBOATUD, FN_BOATUD, nullptr, 0, false };
static bool s_gridLogged = false;

static void* Grid()
{
    void* lv = reinterpret_cast<PtrFn>(g_base + FN_LEVELS)();
    if (!PtrOk(lv)) return nullptr;
    void* a = At<void*>(lv, 0x178);
    if (!PtrOk(a)) return nullptr;
    void* h = At<void*>(a, 0x98);
    if (!PtrOk(h)) return nullptr;
    void* g = reinterpret_cast<GridOfFn>(g_base + FN_GRIDOF)(h);
    return PtrOk(g) ? g : nullptr;
}

// The tile id the stock code uses for (x, z) and its zone (-1 none, 0 boundary).
static int TileAt(void* grid, float x, float z, int* zone)
{
    const float cs = At<float>(grid, 0x110);
    *zone = -1;
    if (!(cs > 0.01f)) return -1;
    const float gx = (x - At<float>(grid, 0x100)) / cs, gz = -(z - At<float>(grid, 0x108)) / cs;
    if (!IsFin(gx) || !IsFin(gz) || std::fabs(gx) > 1e6f || std::fabs(gz) > 1e6f) return -1;
    const uint8_t a = static_cast<uint8_t>(static_cast<int>(gx)), b = static_cast<uint8_t>(static_cast<int>(gz));
    const int tile = a * 100 + b;
    *zone = reinterpret_cast<TileZoneFn>(g_base + FN_TILEZONE)(static_cast<uint16_t>(tile));
    return tile;
}

// Would the stock code turn a boat back here? (a boundary tile not listed open, or the circle of the pillar case)
static bool Blocked(void* grid, const bpm::Params& p, float x, float z, int* tileOut)
{
    int zone; const int tile = TileAt(grid, x, z, &zone);
    if (tileOut) *tileOut = tile;
    if (zone == 0 && !bpm::TileOpen(p, tile)) return true;
    const int a = tile / 100, b = tile % 100;
    if (a >= 11 && a <= 13 && b >= 12 && b <= 14) { const float dx = x + 79.0f, dz = z - 41.0f; if (dx * dx + dz * dz < 1600.0f) return true; }
    return false;
}

static Ctx* CtxOfVeh(void* veh) { for (Ctx& c : s_ctx) if (c.veh && c.veh == veh) return &c; return nullptr; }

// After the stock boat user-data update: follow its turn-back state for a player's boat; cancel it where the sea is
// open (sea_limit 0, an open tile) or after 8 s; else the model drives the turn (Post).
static void UdAfter(void* ud, void* ch)
{
    const bpm::Params& p = g_cfgBuf[g_cfgIdx].boatphys;
    if (g_fault || g_unhooked || !g_enabled || !p.enable || p.sea_limit == 3) return;
    void* veh = At<void*>(ud, 0x38);
    Ctx* c = PtrOk(veh) ? CtxOfVeh(veh) : nullptr;
    if (!c || c->tier == bpm::kNone) return;
    const DWORD now = GetTickCount();
    const int state = At<int32_t>(ud, UD_STATE);
    const int player = static_cast<int>(c - s_ctx);
    void* inst = At<void*>(veh, eng::VEH_INSTANCE);
    const float x = PtrOk(inst) ? At<float>(inst, eng::INST_POS) : 0.0f, z = PtrOk(inst) ? At<float>(inst, eng::INST_POS + 8) : 0.0f;
    int tile = -1, zone = -1; void* grid = Grid();
    if (grid) tile = TileAt(grid, x, z, &zone);
    if (state == 1)
    {
        const bool open = p.sea_limit != 2 || (zone == 0 && bpm::TileOpen(p, tile));     // boatphys8: the ring is off unless sea_limit 2
        const bool held = c->turnBack && now - c->tbStart > 8000;
        if (open || held)
        {
            At<int32_t>(ud, UD_STATE) = 0;
            if (uint8_t* ctl = At<uint8_t*>(ch, CH_CTL); PtrOk(ctl)) At<uint32_t>(ctl, CTL_FLAGS) &= ~8u;   // the input lock off
            if (c->traces < 3 && c->trace <= 0) { c->trace = 45; c->traceWhy = "stock turn-back cancelled"; ++c->traces; }
            if (c->nCancel++ == 0 || held)
                Log(">>> boatphys: player %d - the stock sea-boundary turn-back cancelled (%s; tile %04d zone %d at %.0f, %.0f)\n", player + 1,
                    held ? "it held the boat 8 s" : p.sea_limit != 2 ? "the stock ring is off - the world edge is ours" : "an open tile", tile, zone, x, z);
            c->turnBack = false;
            return;
        }
        if (!c->turnBack)
        {
            c->turnBack = true; c->tbStart = now; ++c->nTurnBack;
            if (p.log) Log(">>> boatphys: player %d reached the sea boundary (tile %04d zone %d at %.0f, %.0f) - turning back toward (%.2f, %.2f)\n",
                           player + 1, tile, zone, x, z, At<float>(ud, UD_PUSHX), At<float>(ud, UD_PUSHZ));
        }
        c->pushX = At<float>(ud, UD_PUSHX); c->pushZ = At<float>(ud, UD_PUSHZ); c->tbAt = now;
    }
    else if (c->turnBack)
    {
        c->turnBack = false;
        if (p.log) Log(">>> boatphys: player %d back inside the sea boundary after %.1f s (at %.0f, %.0f) - steering is yours\n", player + 1,
                       (now - c->tbStart) / 1000.0f, x, z);
    }
}

// boatphys10: with sea_limit 0 / 1 a player's boat runs only the first part of the stock update, 0x14019BFE0 (ud, char,
// seat) - the shared vehicle user-data update, called first with the same arguments [P 0x1401A9E49] - and NONE of the
// zone logic after it. Cancelling the turn-back afterwards (boatphys8 / 9) was too late: in the same call its state-1
// handler had already called the vehicle's vt 0x270 (4 u/s: drivetrain +0x11AC = 4, +0x11B0 |= 1), and the drivetrain's
// cruise step (0x1404D5AF0, Notes 27) then held the throttle to 4 u/s - the 2026-11-30 20:45 trace: throttle 0.00 at
// 5.6 u/s, decaying to 3.9 = the rubber band, 1,622 frames in one ride, all over the sea.
static const uintptr_t FN_UD_BASE = 0x19BFE0;
static bool SkipZones(void* ud)
{
    const bpm::Params& p = g_cfgBuf[g_cfgIdx].boatphys;
    if (g_fault || g_unhooked || !g_enabled || !p.enable || p.sea_limit >= 2) return false;
    void* veh = At<void*>(ud, 0x38);
    Ctx* c = PtrOk(veh) ? CtxOfVeh(veh) : nullptr;
    return c && c->tier != bpm::kNone;
}

static void __fastcall UdHook(void* ud, void* ch, int seat)
{
    bool skip = false;
    __try { skip = PtrOk(ud) && SkipZones(ud); } __except (EXCEPTION_EXECUTE_HANDLER) { skip = false; }
    if (skip)
    {
        reinterpret_cast<BoatUdFn>(g_base + FN_UD_BASE)(ud, ch, seat);
        __try
        {
            if (At<int32_t>(ud, UD_STATE) != 0)                       // a turn-back from before: off, and its leftovers
            {
                At<int32_t>(ud, UD_STATE) = 0;
                if (uint8_t* ctl = At<uint8_t*>(ch, CH_CTL); PtrOk(ctl)) At<uint32_t>(ctl, CTL_FLAGS) &= ~8u;
                void* veh = At<void*>(ud, 0x38);
                if (void* dtn = PtrOk(veh) ? At<void*>(veh, eng::VEH_DRIVETRAIN) : nullptr; PtrOk(dtn)) At<uint8_t>(dtn, 0x11B0) &= static_cast<uint8_t>(~1u);
            }
            void* veh = At<void*>(ud, 0x38);
            if (Ctx* c = PtrOk(veh) ? CtxOfVeh(veh) : nullptr) ++c->nSkip;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        return;
    }
    s_udOrig(ud, ch, seat);
    __try { if (PtrOk(ud) && PtrOk(ch)) UdAfter(ud, ch); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool __fastcall FluidHook(void* self, void* water, void* inst, float* buoy, float* drag)
{
    const bool r = s_fluidOrig(self, water, inst, buoy, drag);
    if (g_fault || g_unhooked) return r;
    __try
    {
        for (Ctx& c : s_ctx)
        {
            if (!c.veh || At<void*>(c.veh, eng::VEH_INSTANCE) != inst) continue;
            float a[4] = {}, b[4] = {};
            reinterpret_cast<BoundsFn>(g_base + FN_BOUNDS)(water, a, b);
            if (IsFin(b[1]) && b[1] > a[1]) { c.wTop = b[1]; c.wAt = GetTickCount(); }
            if (PtrOk(buoy)) c.buoy0 = *buoy;
            if (PtrOk(drag)) c.drag0 = *drag;
            if (c.wrote) { if (PtrOk(buoy)) *buoy = 0.0f; if (PtrOk(drag)) *drag = 0.0f; }
            break;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}

// A player's boat = that player's own vehicle reference (ch+0x428 / +0x430, as PlayerVehicle) AND that player in its
// driver's seat. boatphys2 used the driver seat alone; a boat left behind kept the player there, and two boats flapped
// "takes" / "leaves" in the same millisecond (11-29 23:32 log).
static int PlayerOf(void* veh)
{
    uint8_t* drv = UserDataDriver(VehicleUserData(veh));
    if (!drv || !At<uint8_t>(drv, 0x3E1)) return -1;                            // not a player at the wheel
    void** pl = reinterpret_cast<void**>(g_base + PLAYERS);
    for (int i = 0; i < 4; ++i)
    {
        uint8_t* ch = static_cast<uint8_t*>(pl[i]);
        if (ch != drv || !PtrOk(ch)) continue;
        void* blk = At<void*>(ch, eng::MC_VEHBLK);
        if (!PtrOk(blk) || At<uint32_t>(blk, 4) == 0) return -1;
        void* h = At<void*>(ch, eng::MC_VEHREF);
        return PtrOk(h) && *reinterpret_cast<void**>(h) == veh ? i : -1;
    }
    return -1;
}

static void Release(Ctx& c, const char* why)
{
    if (c.veh && g_cfgBuf[g_cfgIdx].boatphys.log)
        Log(">>> boatphys: player %d leaves the %s (%s): top seen %.1f u/s, %d jumps (longest %.2f s, highest %.2f u), %d slams "
            "(hardest %.1f u/s down); %d frames AI-fed (%d from the pad); sea: stock zone check skipped %d frames; %d soft-wall frames, %d turn-backs, %d stock turn-backs cancelled, %d world-edge frames (deepest %.2f)\n",
            static_cast<int>(&c - s_ctx) + 1, c.name, why, c.st.topSeen, c.st.jumps,
            c.st.bestAir, c.st.bestH, c.st.slams, c.st.hardSlam, c.nAi, c.nPad, c.nSkip, c.nWall, c.nTurnBack, c.nCancel, c.nEdge, c.edgeMax);
    c = Ctx{};
}

static void Board(Ctx& c, void* veh, int player, const bpm::Params& p)
{
    Release(c, "boarded another boat");
    c.veh = veh;
    c.def = At<void*>(veh, eng::VEH_DEF);
    if (!ReadModelName(c.def, c.name, sizeof(c.name))) strcpy_s(c.name, "boat");
    c.tier = bpm::TierOf(p, c.name);
    const float stockMax = PtrOk(c.def) ? StockMaxV(c.def) : 5.0f;
    c.tp = bpm::ForModel(p, c.tier, stockMax);
    // the hull from the body's bounds and its heading
    void* inst = At<void*>(veh, eng::VEH_INSTANCE);
    float a[4] = {}, b[4] = {};
    reinterpret_cast<BoundsFn>(g_base + FN_BOUNDS)(inst, a, b);
    const float ex = std::fabs(a[0] - b[0]), ez = std::fabs(a[2] - b[2]), ey = std::fabs(a[1] - b[1]);
    const float fx = -At<float>(inst, eng::INST_ROW2 + 0), fz = -At<float>(inst, eng::INST_ROW2 + 8);
    const float fl = std::sqrt(fx * fx + fz * fz);
    if (IsFin(ex) && IsFin(ez) && ex > 0.2f && ez > 0.2f && fl > 0.1f)
    {
        bpm::HullFromBounds(ex, ez, fx / fl, fz / fl, &c.L, &c.B);
        if (c.L > 1.6f * std::fmax(ex, ez) || c.B < 0.3f) { c.L = std::fmax(ex, ez); c.B = std::fmin(ex, ez); }
    }
    c.seen = GetTickCount(); c.sumAt = c.seen; c.boardAt = c.seen;
    if (p.log)
        Log(">>> boatphys: player %d takes the %s - %s class: top %.1f u/s (boost %.1f; stock Max Velocity %.2f), accel %.1f, turn %.2f, "
            "bank %.0f, trim %.1f deg; hull %.2f x %.2f u (bounds %.2f / %.2f / %.2f)\n", player + 1, c.name,
            c.tier >= 0 ? bpm::kTierName[c.tier] : "skipped", c.tp.top, c.tp.boost_top, stockMax, c.tp.accel, c.tp.turn, c.tp.bank, c.tp.trim,
            c.L, c.B, ex, ey, ez);
}

static int Fault(EXCEPTION_POINTERS* ep, const char* where)
{
    if (!g_fault)
    {
        g_fault = true;
        Log(">>> boatphys: FAULT %08lX at %p in %s - stock boats for the rest of the session\n", ep->ExceptionRecord->ExceptionCode,
            ep->ExceptionRecord->ExceptionAddress, where);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool Live(const bpm::Params& p) { return !g_fault && !g_unhooked && g_enabled && p.enable; }

// Pre: every boat into the wake table; a player's boat snapshotted.
static Ctx* Pre(void* veh)
{
    const bpm::Params& p = g_cfgBuf[g_cfgIdx].boatphys;
    void* inst = At<void*>(veh, eng::VEH_INSTANCE);
    if (!PtrOk(inst)) return nullptr;
    void* body = At<void*>(inst, eng::INST_BODY);
    if (!PtrOk(body)) return nullptr;
    float pos[3], f[3], v[3];
    for (int k = 0; k < 3; ++k)
    {
        pos[k] = At<float>(body, eng::BODY_POS + 4 * k);
        f[k] = -At<float>(inst, eng::INST_ROW2 + 4 * k);
        v[k] = At<float>(body, eng::BODY_LINVEL + 4 * k);
    }
    WakeNote(veh, pos, f, v);
    const int pl = PlayerOf(veh);
    if (pl < 0)
    {
        for (Ctx& c : s_ctx) if (c.veh == veh) Release(c, "out of the driver's seat");
        return nullptr;
    }
    Ctx& c = s_ctx[pl];
    if (c.veh != veh) Board(c, veh, pl, p);
    c.seen = GetTickCount();
    if (c.tier < 0) return nullptr;
    for (int k = 0; k < 3; ++k) { c.pv[k] = v[k]; c.pw[k] = At<float>(body, eng::BODY_ANGVEL + 4 * k); c.pos[k] = pos[k]; }
    c.fc6 = At<uint8_t>(veh, VEH_FC6);
    c.wrote = false;
    uint8_t* src = At<uint8_t*>(veh, eng::VEH_SRCCTRL);
    c.steer = PtrOk(src) ? At<float>(src, eng::CTRL_STEER) : 0.0f;
    c.pre = true;
    return &c;
}

static void Telemetry(const Ctx& c, int player, const bpm::In& in, const bpm::Out& o, float dt)
{
    static FILE* s_f = nullptr; static bool s_tried = false;
    if (!s_tried)
    {
        s_tried = true;
        char path[MAX_PATH];
        sprintf_s(path, "%slcudrive_telemetry_boat.csv", g_dir);
        if (fopen_s(&s_f, path, "w") == 0 && s_f)
            fprintf(s_f, "tick,player,dt,x,y,z,waterY,vf,s,vy,wet,trim,roll,thr,rev,brk,hb,steer,boost,slide,air,plane,shake\n");
    }
    if (!s_f) return;
    fprintf(s_f, "%lu,%d,%.4f,%.2f,%.3f,%.2f,%.3f,%.2f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%.2f,%.2f\n",
            GetTickCount(), player + 1, dt, in.pos[0], in.pos[1], in.pos[2], o.waterY, o.spd, o.s, o.v[1], o.wet, o.trimDeg, o.rollDeg,
            in.throttle, in.reverse, in.brake, in.handbrake, in.steer, o.boosting ? 1 : 0, o.sliding ? 1 : 0, c.st.air ? 1 : 0, c.st.plane,
            c.st.shake);
    fflush(s_f);
}

// The player's XInput pad straight into the model's inputs (players 1 / 2: pad.h's port map). Left stick X steers (the
// game's steer + = left), RT throttle, LT brake / reverse (and with steer at speed the slide), LB / L3 boost.
static bool PadInputs(int player, bpm::In& in, float vf)
{
    if (player > 1 || !pad::g_getState) return false;
    const int port = pad::PortFor(player);
    if (port < 0 || port > 3) return false;
    XINPUT_STATE s = {};
    if (pad::g_getState(static_cast<DWORD>(port), &s) != ERROR_SUCCESS) return false;
    float lx = pad::StickAxis(s.Gamepad.sThumbLX);
    if (std::fabs(lx) < 0.12f) lx = 0.0f;
    const float rt = s.Gamepad.bRightTrigger / 255.0f, lt = s.Gamepad.bLeftTrigger / 255.0f;
    in.steer = -lx;
    in.throttle = rt > 0.08f ? rt : 0.0f;
    in.brake = vf > 1.5f && lt > 0.08f ? lt : 0.0f;
    in.reverse = vf <= 1.5f && lt > 0.08f ? lt : 0.0f;
    in.handbrake = 0.0f;
    if (s.Gamepad.wButtons & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_LEFT_THUMB)) in.boost = true;
    return true;
}

// boatphys8: the edge of the whole mod world (sea_limit 1): the box (ini edge_*) and where the engine's water ends (no
// water-volume answer while the hull is down = past the sea: a current back toward the last point that had water).
static void WorldEdge(Ctx& c, const bpm::Params& p, bpm::In& in, int player)
{
    float rh[2] = { in.r[0], in.r[2] }, fh[2] = { in.f[0], in.f[2] };
    const float rl = std::sqrt(rh[0] * rh[0] + rh[1] * rh[1]), fl = std::sqrt(fh[0] * fh[0] + fh[1] * fh[1]);
    if (!(rl > 0.1f) || !(fl > 0.1f)) return;
    rh[0] /= rl; rh[1] /= rl; fh[0] /= fl; fh[1] /= fl;
    const DWORD now = GetTickCount();
    const float vx = c.pv[0], vz = c.pv[2];
    const bpm::EdgeOut e = bpm::Edge(p, in.pos[0], in.pos[2], vx, vz, fh[0], fh[1], rh[0], rh[1], in.pos[0] + vx * 1.2f, in.pos[2] + vz * 1.2f);
    float px = e.pushX, pz = e.pushZ, w = e.w, st = e.steer, br = e.brake;
    // boatphys9: NO force where the engine's water volume goes quiet. boatphys8 pushed back toward the last spot the volume
    // answered after 1.5 s of silence - that was the "rubber band" (log 2026-11-30 20:27: at -52,-29 / -35,405 / -59,731, all
    // inside the world, open water the sea-level fallback floats correctly). Only logged now, once per boat, as a map of
    // where the volumes have gaps.
    const bool vol = now - c.wAt < 250;
    if (!vol && !c.st.air && c.wAt && now - c.wAt > 1500 && c.nDry++ == 0 && p.log)
        Log(">>> boatphys: player %d - no water volume here (%.0f, %.0f) for 1.5 s; afloat on the sea level, nothing pushes back\n",
            player + 1, in.pos[0], in.pos[2]);
    if (px == 0.0f && pz == 0.0f && w == 0.0f) return;
    in.pushX = px; in.pushZ = pz; in.wallSteer = st; in.wallW = w; in.wallBrake = br;
    if (c.nEdge == 0 && c.traces < 3 && c.trace <= 0) { c.trace = 45; c.traceWhy = "world edge"; ++c.traces; }
    ++c.nEdge; if (e.u > c.edgeMax) c.edgeMax = e.u;
    if (p.log && e.u > 0.0f && now - c.edgeLogAt > 5000)
    {
        c.edgeLogAt = now;
        Log(">>> boatphys: player %d at the world edge (%.0f, %.0f; %.0f u %s the line) - a current of %.1f u/s^2 and a %.0f %% steer bias inward\n",
            player + 1, in.pos[0], in.pos[2], std::fabs(p.edge_margin * (1.0f - e.u)), e.u > 1.0f ? "past" : "inside",
            std::sqrt(e.pushX * e.pushX + e.pushZ * e.pushZ), 100.0f * e.w);
    }
}

static void Post(void* veh, Ctx& c, float dtArg)
{
    c.pre = false;
    const bpm::Params& p = g_cfgBuf[g_cfgIdx].boatphys;
    const int player = static_cast<int>(&c - s_ctx);
    void* inst = At<void*>(veh, eng::VEH_INSTANCE);
    void* body = PtrOk(inst) ? At<void*>(inst, eng::INST_BODY) : nullptr;
    if (!PtrOk(body)) return;
    // the water: the engine's water volume this body is in (FluidHook, the last 0.25 s), else the stock servo's ray, else
    // our own ray, else the sea level when the hull is near it and the engine says it is in water (fc6 bit 3)
    const float oy = At<float>(inst, eng::INST_POS + 4);
    float wy = 3.4e38f;
    c.wsrc = 'n';
    if (GetTickCount() - c.wAt < 250 && IsFin(c.wTop)) { wy = c.wTop; ++c.nFluid; c.wsrc = 'V'; }
    else if (s_curHave && s_curVeh == veh && IsFin(s_curWater) && s_curWater < 1e30f) { wy = s_curWater; ++c.nStockW; c.wsrc = 'S'; }
    else
    {
        const float q = reinterpret_cast<WaterFn>(g_base + FN_WATER)(veh);
        if (IsFin(q) && q < 1e30f) { wy = q; ++c.nOwnW; c.wsrc = 'Q'; }
        else if (std::fabs(oy - p.sea_y) < 1.5f && ((At<uint8_t>(veh, VEH_FC6) & 8) || [&] { float nx, nz;
                     return bpm::EdgeDist(p, At<float>(inst, eng::INST_POS), At<float>(inst, eng::INST_POS + 8), &nx, &nz) < 0.0f; }()))   // past the mod world: open sea
            { wy = p.sea_y; ++c.nSea; c.wsrc = 'L'; }
    }
    bpm::In in = {};
    float dt = At<float>(veh, eng::VEH_DT);
    if (!IsFin(dt) || dt <= 0.0f || dt > 0.25f) dt = dtArg;
    in.dt = dt;
    in.g = At<float>(veh, eng::VEH_GRAVITY);
    for (int k = 0; k < 3; ++k)
    {
        in.pos[k] = At<float>(inst, eng::INST_POS + 4 * k);             // the origin: the stock float line is measured from it
        in.v[k] = c.pv[k]; in.w[k] = c.pw[k];
        in.r[k] = At<float>(inst, eng::INST_ROW0 + 4 * k);
        in.u[k] = At<float>(inst, eng::INST_ROW1 + 4 * k);
        in.f[k] = -At<float>(inst, eng::INST_ROW2 + 4 * k);
    }
    in.water = IsFin(wy) && wy < 1e30f;
    in.waterY = in.water ? wy : 0.0f;
    in.ground = !in.water && At<uint8_t>(veh, VEH_LAND) == 0;
    uint8_t* ctl = At<uint8_t*>(veh, eng::VEH_CTRL);
    uint8_t* src = At<uint8_t*>(veh, eng::VEH_SRCCTRL);
    if (PtrOk(ctl))
    {
        in.throttle = At<float>(ctl, eng::CTRL_THROTTLE); in.reverse = At<float>(ctl, eng::CTRL_REVERSE);
        in.brake = At<float>(ctl, eng::CTRL_BRAKE);       in.handbrake = At<float>(ctl, eng::CTRL_HANDBRAKE);
        in.boost = At<uint8_t>(ctl, CTRL_BOOST) != 0 || (p.boost_horn && (At<uint8_t>(ctl, CTRL_HORN) || At<uint8_t>(ctl, CTRL_HORN_B)));
    }
    if (PtrOk(src) && (At<uint8_t>(src, CTRL_BOOST) || (p.boost_horn && (At<uint8_t>(src, CTRL_HORN) || At<uint8_t>(src, CTRL_HORN_B))))) in.boost = true;
    if (void* dtn = At<void*>(veh, eng::VEH_DRIVETRAIN); PtrOk(dtn) && At<uint8_t>(dtn, DRV_BOOSTING)) in.boost = true;
    in.steer = c.steer;
    // a boat that was an AI's a moment ago (a fleet boat, a script): its driver task may still feed the input blocks (the
    // source block's direct-steer byte +0x3B is set by AI / script driving). Then the player's own pad drives it.
    if (PtrOk(src) && At<uint8_t>(src, eng::CTRL_DIRECT))
    {
        ++c.nAi;
        float fh[2] = { in.f[0], in.f[2] }; const float fl = std::sqrt(fh[0] * fh[0] + fh[1] * fh[1]);
        const float vf = fl > 0.1f ? (c.pv[0] * fh[0] + c.pv[2] * fh[1]) / fl : 0.0f;
        const bool padOk = PadInputs(player, in, vf);
        if (padOk) ++c.nPad;
        if (!c.aiLogged && p.log)
        {
            c.aiLogged = true;
            Log(">>> boatphys: player %d's %s is still fed by an AI / script driver (direct steer) - %s\n", player + 1, c.name,
                padOk ? "the player's controller drives it" : "no controller to read (players 3 / 4 or the keyboard): the AI's inputs");
        }
    }
    const uint8_t fc6 = At<uint8_t>(veh, VEH_FC6);
    in.jump = (!(c.fc6 & 4) && (fc6 & 4) && PtrOk(c.def)) ? At<float>(c.def, DEF_JUMP) * (c.tier == bpm::kSpeed ? 1.25f : 1.0f) : 0.0f;
    in.L = c.L; in.B = c.B;
    // the sea boundary: turning back (the stock state is on: the model steers to its push direction), else a soft wall
    if (p.sea_limit == 1) WorldEdge(c, p, in, player);
    if (p.sea_limit == 2)
    {
        float rh[2] = { in.r[0], in.r[2] }, fh[2] = { in.f[0], in.f[2] };
        const float rl = std::sqrt(rh[0] * rh[0] + rh[1] * rh[1]), fl = std::sqrt(fh[0] * fh[0] + fh[1] * fh[1]);
        if (rl > 0.1f && fl > 0.1f)
        {
            rh[0] /= rl; rh[1] /= rl; fh[0] /= fl; fh[1] /= fl;
            const DWORD now = GetTickCount();
            if (c.turnBack && now - c.tbAt < 400)
            {
                float px = c.pushX, pz = c.pushZ; const float pl = std::sqrt(px * px + pz * pz);
                if (pl > 0.1f)
                {
                    px /= pl; pz /= pl;
                    const float lr = px * rh[0] + pz * rh[1], fw = px * fh[0] + pz * fh[1];
                    in.wallSteer = (lr < 0.0f ? 1.0f : -1.0f) * (fw < 0.8f ? 1.0f : bpm::Clamp(std::fabs(lr) * 3.0f, 0.0f, 1.0f));
                    in.wallW = 1.0f; in.wallBrake = 0.0f;
                    in.throttle = 0.65f; in.reverse = in.brake = in.handbrake = 0.0f; in.boost = false;
                }
            }
            else if (void* grid = Grid())
            {
                const float vx = c.pv[0], vz = c.pv[2], sp = std::sqrt(vx * vx + vz * vz);
                const float dx = sp > 2.0f ? vx / sp : fh[0], dz = sp > 2.0f ? vz / sp : fh[1];
                const float look = bpm::Clamp(sp * 1.8f, 12.0f, 70.0f);
                float D = -1.0f; int tile = -1;
                for (int k = 1; k <= 5 && D < 0.0f; ++k)
                {
                    const float s = look * 0.2f * k;
                    if (Blocked(grid, p, in.pos[0] + dx * s, in.pos[2] + dz * s, &tile)) D = s;
                }
                if (D >= 0.0f)
                {
                    const float u = 1.0f - D / look;                                    // 0 far .. 0.8 close
                    const float cs = 0.5f, sn = 0.866f, r = std::fmax(D, 10.0f);      // probes 60 deg either side
                    const float lx = dx * cs - rh[0] * sn, lz = dz * cs - rh[1] * sn, qx = dx * cs + rh[0] * sn, qz = dz * cs + rh[1] * sn;
                    const bool freeL = !Blocked(grid, p, in.pos[0] + lx * r, in.pos[2] + lz * r, nullptr);
                    const bool freeR = !Blocked(grid, p, in.pos[0] + qx * r, in.pos[2] + qz * r, nullptr);
                    const float own = in.steer * p.steer_sign;
                    const float side = freeL && !freeR ? 1.0f : freeR && !freeL ? -1.0f : (own < -0.1f ? -1.0f : 1.0f);
                    in.wallSteer = side;
                    in.wallW = bpm::Clamp(0.2f + 1.3f * u, 0.0f, 1.0f);
                    in.wallBrake = bpm::Clamp(1.5f * u * u + (!freeL && !freeR ? 0.3f : 0.0f), 0.0f, 0.9f);
                    ++c.nWall;
                    if (p.log && now - c.wallLogAt > 5000)
                    {
                        c.wallLogAt = now;
                        Log(">>> boatphys: player %d nears the sea boundary (tile %04d, %.0f u ahead at %.1f u/s, at %.0f, %.0f) - the soft wall turns %s%s\n",
                            player + 1, tile, D, sp, in.pos[0], in.pos[2], side > 0.0f ? "left" : "right", !freeL && !freeR ? " and brakes" : "");
                    }
                }
                if (!s_gridLogged)
                {
                    s_gridLogged = true;
                    Log("[boatphys] the boundary grid: origin %.1f / %.1f, cell %.1f u (0x140612850)\n", At<float>(grid, 0x100), At<float>(grid, 0x108), At<float>(grid, 0x110));
                }
            }
        }
    }
    // how high this boat floats: measured from the engine's own float on boarding (20 calm frames), stock until then
    if (!c.calDone)
    {
        if (in.water && std::fabs(c.pv[1]) < 0.5f && std::fabs(oy - in.waterY) < 1.0f) { c.calSum += oy - in.waterY; ++c.calN; }
        const bool timeUp = GetTickCount() - c.boardAt > 1500;
        if (c.calN >= 20 || timeUp)
        {
            c.calDone = true;
            c.ride = c.calN >= 5 ? bpm::Clamp(c.calSum / c.calN, -0.6f, 0.6f) : p.ride;
            if (p.log) Log(">>> boatphys: player %d %s floats %+.2f u off the water (%s; water y %.2f)" "\n", player + 1, c.name, c.ride,
                           c.calN >= 5 ? "measured" : "not measured afloat: [boatphys] ride", in.water ? in.waterY : -999.0f);
        }
        else { ++c.nMeasure; return; }
    }
    in.ride = c.ride;

    bpm::Src srcs[bpm::kMaxSrc];
    const int ns = WakeGather(srcs, bpm::kMaxSrc, in.pos, p.wake_len + 10.0f);
    const bpm::Out o = bpm::Step(c.st, in, c.tp, p, srcs, ns, veh);
    c.shake = c.st.shake; c.buzz = c.st.buzz;
    if (o.write) ++c.nOurs; else ++c.nWhy[o.why >= 0 && o.why < 6 ? o.why : 0];
    // astern for 3 s: what the inputs are (the game may hand the throttle in as the brake while moving backwards)
    c.revT = o.write && o.spd < -1.0f ? c.revT + dt : 0.0f;
    if (c.revT > 3.0f && !c.revLogged && p.log)
    {
        c.revLogged = true;
        Log(">>> boatphys: player %d %s astern %.1f u/s for 3 s - inputs throttle %.2f reverse %.2f brake %.2f handbrake %.2f (only reverse keeps it going astern)\n",
            player + 1, c.name, o.spd, in.throttle, in.reverse, in.brake, in.handbrake);
    }
    // a short trace when a stock zone or the world edge starts acting: every 3rd frame for 45 frames (3 traces per boat)
    if (c.trace > 0)
    {
        if (c.trace % 3 == 0)
            Log(">>> boatphys: trace P%d (%s) at %.0f, %.0f: v %.2f -> %.2f u/s along the heading, vy %+.2f, throttle %.2f rev %.2f brk %.2f, "
                "edge push %.2f / %.2f bias %.2f brake %.2f, water %c %.2f, wet %.2f, fc6 %02X, written %d\n", player + 1, c.traceWhy, in.pos[0], in.pos[2],
                (c.pv[0] * in.f[0] + c.pv[2] * in.f[2]), (o.v[0] * in.f[0] + o.v[2] * in.f[2]), o.v[1], in.throttle, in.reverse, in.brake,
                in.pushX, in.pushZ, in.wallW, in.wallBrake, c.wsrc, in.waterY, o.wet, fc6, o.write ? 1 : 0);
        --c.trace;
    }
    if (!c.diag && GetTickCount() - c.boardAt > 3000)
    {
        c.diag = true;
        Log(">>> boatphys: player %d %s first 3 s: %d frames ours; stock frames %d land, %d no water, %d other (%d/%d/%d); water from the volume %d, the stock "
            "query %d, our own %d, sea level %d; measuring %d; engine buoyancy %.2f drag %.3f; now water %.2f y %.2f fc6 %02X 1024=%d 1025=%d attached %p\n", player + 1, c.name, c.nOurs, c.nWhy[2], c.nWhy[4],
            c.nWhy[0], c.nWhy[1], c.nWhy[3], c.nWhy[5], c.nFluid, c.nStockW, c.nOwnW, c.nSea, c.nMeasure, c.buoy0, c.drag0, wy < 1e30f ? wy : -999.0f, in.pos[1], fc6,
            At<uint8_t>(veh, 0x1024), At<uint8_t>(veh, VEH_LAND), At<void*>(veh, VEH_ATTACH));
    }
    if (!o.write) return;                                                    // stock frame (land, no water known)
    c.wrote = true;                                                          // FluidHook: the engine's buoyancy / water drag off this step

    for (int k = 0; k < 3; ++k)
    {
        At<float>(body, eng::BODY_LINVEL + 4 * k) = o.v[k];
        At<float>(body, eng::BODY_ANGVEL + 4 * k) = o.w[k];
    }
    if (uint8_t* drv = At<uint8_t*>(veh, VEH_DRIVE); PtrOk(drv))
        if (uint8_t* j = At<uint8_t*>(drv, 8); PtrOk(j)) At<uint8_t>(j, JNT_ON) = 0;
    if (p.def_patch && PtrOk(c.def) && c.tier != bpm::kNone) DefApply(c.def, std::fmax(c.tp.top, 5.0f), p);

    if (p.log)
    {
        if (o.ev == bpm::kEvSlam || (o.ev == bpm::kEvLand && o.evAirT > 0.35f))
            Log(">>> boatphys: player %d %s - %.2f s in the air, %.2f u above the float line, %.1f u/s down%s\n", player + 1,
                o.ev == bpm::kEvSlam ? "SLAMS back down" : "lands", o.evAirT, o.evH, o.evImpact, o.ev == bpm::kEvSlam ? " (shake)" : "");
        if (in.jump > 0.0f) Log(">>> boatphys: player %d jumps (the game's jump, %.1f u/s up)\n", player + 1, in.jump);
        const DWORD now = GetTickCount();
        if (now - c.sumAt > 10000)
        {
            c.sumAt = now;
            Log(">>> boatphys: player %d %s %.1f u/s (top %.1f), planing %.2f, trim %+.1f roll %+.1f deg, wet %.2f, water y %.2f, %d wakes near, "
                "%d jumps / %d slams so far%s%s\n", player + 1, c.name, o.spd, c.tp.top, c.st.plane, o.trimDeg, o.rollDeg, o.wet, o.waterY, ns - 1,
                c.st.jumps, c.st.slams, o.boosting ? ", BOOST" : "", o.sliding ? ", sliding" : "");
        }
    }
    if (p.telemetry) { c.telAcc += dt; if (c.telAcc >= 0.1f) { c.telAcc = 0.0f; Telemetry(c, player, in, o, dt); } }
}

// a boat that stopped updating (destroyed, streamed out, the player teleported away): forgotten after 2 s
static void CtxTick()
{
    const DWORD now = GetTickCount();
    for (Ctx& c : s_ctx) if (c.veh && now - c.seen > 2000) Release(c, "the boat is gone");
}

static void __fastcall Thunk(void* veh, float dt)
{
    InterlockedIncrement(&g_inFlight);
    Ctx* c = nullptr;
    const bool live = Live(g_cfgBuf[g_cfgIdx].boatphys);
    if (!live) for (Ctx& x : s_ctx) x.wrote = false;
    if (live)
    {
        __try { c = Pre(veh); }
        __except (Fault(GetExceptionInformation(), "boat pre")) { c = nullptr; }
    }
    s_curVeh = veh; s_curHave = false;
    s_orig(veh, dt);
    s_curVeh = nullptr;
    if (c && !g_fault)
    {
        __try { Post(veh, *c, dt); }
        __except (Fault(GetExceptionInformation(), "boat post")) {}
    }
    if (live) { __try { DefTick(); CtxTick(); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    else if (s_def[0].def || s_def[1].def || s_def[2].def || s_def[3].def)
        DefRestoreAll(g_fault ? "the boat code faulted" : !g_enabled ? "lcudrive off ([)" : "[boatphys] enable = 0");
    InterlockedDecrement(&g_inFlight);
}

// Hook_Drag: the stock linear drag is ours to replace for a player's boat this model drives.
static bool OwnsDrag(void* veh)
{
    if (g_fault || !veh) return false;
    for (const Ctx& c : s_ctx) if (c.veh == veh && c.tier != bpm::kNone && c.pre) return true;
    return false;
}

// Hook_CamCopy: the slam shake + the speed buzz on the rendered copy of the camera nearest a driven boat.
static void CamShake(void* dst)
{
    if (g_fault || g_unhooked) return;
    const bpm::Params& p = g_cfgBuf[g_cfgIdx].boatphys;
    if (!p.enable || !g_enabled || (p.shake <= 0.0f && p.speed_shake <= 0.0f)) return;
    __try
    {
        uint8_t* cam = static_cast<uint8_t*>(dst);
        if (!PtrOk(cam)) return;
        const float e[3] = { At<float>(cam, 0x30), At<float>(cam, 0x34), At<float>(cam, 0x38) };
        if (!IsFin(e[0]) || !IsFin(e[1]) || !IsFin(e[2])) return;
        const Ctx* best = nullptr; float bd = 30.0f * 30.0f;
        const DWORD now = GetTickCount();
        for (const Ctx& c : s_ctx)
        {
            if (!c.veh || c.tier == bpm::kNone || now - c.seen > 300 || (c.shake < 0.003f && c.buzz < 0.003f)) continue;
            const float dx = e[0] - c.pos[0], dy = e[1] - c.pos[1], dz = e[2] - c.pos[2], d = dx * dx + dy * dy + dz * dz;
            if (d < bd) { bd = d; best = &c; }
        }
        if (!best) return;
        const float t = now * 0.001f;
        const float a = 0.14f * best->shake + 0.025f * best->buzz;
        At<float>(cam, 0x30) += a * (std::sin(t * 53.0f) * 0.6f + std::sin(t * 31.0f + 1.3f) * 0.4f);
        At<float>(cam, 0x34) += a * (std::sin(t * 67.0f + 0.7f) * 0.7f + std::sin(t * 23.0f) * 0.3f);
        At<float>(cam, 0x38) += a * (std::sin(t * 47.0f + 2.1f) * 0.6f + std::sin(t * 29.0f + 0.4f) * 0.4f);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// After kbm::Install (it checks the slot for the stock function; ours then chains on its thunk).
static void Install(uintptr_t base)
{
    void** slot = reinterpret_cast<void**>(base + RVA_VT_BOAT) + SLOT_UPDATE;
    void* cur = *slot;
    const uintptr_t c = reinterpret_cast<uintptr_t>(cur);
    const bool stock = c == base + FN_BOAT_UPDATE;
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&Install), &self);
    HMODULE owner = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(cur), &owner);
    if (!stock && owner != self)
    {
        Log("[boatphys] boat hook NOT installed: vtable slot 91 holds %p (neither ApiVehicleBoat::Update nor ours) - stock boats\n", cur);
        return;
    }
    DWORD old;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) { Log("[boatphys] boat hook NOT installed: VirtualProtect failed\n"); return; }
    s_orig = reinterpret_cast<UpdateFn>(cur);
    s_slot = slot;
    *slot = reinterpret_cast<void*>(&Thunk);
    VirtualProtect(slot, sizeof(void*), old, &old);
    Log("[boatphys] hooked ApiVehicleBoat::Update (slot 91, chaining on %s)\n", stock ? "the stock function" : "kbm's W / S thunk");
    {
        void** fs = reinterpret_cast<void**>(base + RVA_FLUID_SLOT);
        if (reinterpret_cast<uintptr_t>(*fs) == base + FN_FLUID && VirtualProtect(fs, sizeof(void*), PAGE_READWRITE, &old))
        {
            s_fluidOrig = reinterpret_cast<FluidFn>(*fs); s_fluidSlot = fs; *fs = reinterpret_cast<void*>(&FluidHook);
            VirtualProtect(fs, sizeof(void*), old, &old);
            Log("[boatphys] hooked the vehicles' water-volume callback (ApiVehicleDynoListener slot 16)\n");
        }
        else Log("[boatphys] water-volume callback NOT hooked (slot holds %p) - the water comes from the ray / sea level\n", *fs);
    }
    {
        void** us = reinterpret_cast<void**>(base + RVA_BOATUD_SLOT);
        if (reinterpret_cast<uintptr_t>(*us) == base + FN_BOATUD && VirtualProtect(us, sizeof(void*), PAGE_READWRITE, &old))
        {
            s_udOrig = reinterpret_cast<BoatUdFn>(*us); s_udSlot = us; *us = reinterpret_cast<void*>(&UdHook);
            VirtualProtect(us, sizeof(void*), old, &old);
            s_fireUdPatch.replacement = reinterpret_cast<void*>(&UdHook);
            const bool fire = ApplyPatch(base, s_fireUdPatch);
            Log("[boatphys] hooked the boats' sea-boundary update (ApiVehicleUserData_Boat slot 3%s)\n", fire ? " + the fire boat's call" : "; NOT the fire boat's call");
        }
        else Log("[boatphys] sea-boundary update NOT hooked (slot holds %p) - the stock turn-back is left as it is\n", *us);
    }
    s_waterPatch.replacement = reinterpret_cast<void*>(&WaterHook);
    Log("[boatphys] the stock float servo's water query %s\n", ApplyPatch(base, s_waterPatch) ? "redirected (0x1404EC961)" : "NOT redirected - our own query after the Update");
}

// Before kbm::Uninstall (so kbm finds its own thunk back in the slot).
static void Uninstall()
{
    DefRestoreAll("unhook");
    RemovePatch(g_base, s_waterPatch);
    RemovePatch(g_base, s_fireUdPatch);
    if (s_udSlot)
    {
        DWORD old;
        if (VirtualProtect(s_udSlot, sizeof(void*), PAGE_READWRITE, &old))
        {
            if (*s_udSlot == reinterpret_cast<void*>(&UdHook)) *s_udSlot = reinterpret_cast<void*>(s_udOrig);
            VirtualProtect(s_udSlot, sizeof(void*), old, &old);
        }
        s_udSlot = nullptr;
    }
    if (s_fluidSlot)
    {
        DWORD old;
        if (VirtualProtect(s_fluidSlot, sizeof(void*), PAGE_READWRITE, &old))
        {
            if (*s_fluidSlot == reinterpret_cast<void*>(&FluidHook)) *s_fluidSlot = reinterpret_cast<void*>(s_fluidOrig);
            VirtualProtect(s_fluidSlot, sizeof(void*), old, &old);
        }
        s_fluidSlot = nullptr;
    }
    if (!s_slot) return;
    DWORD old;
    if (VirtualProtect(s_slot, sizeof(void*), PAGE_READWRITE, &old))
    {
        if (*s_slot == reinterpret_cast<void*>(&Thunk)) *s_slot = reinterpret_cast<void*>(s_orig);
        VirtualProtect(s_slot, sizeof(void*), old, &old);
    }
    s_slot = nullptr;
}

} // namespace bp
