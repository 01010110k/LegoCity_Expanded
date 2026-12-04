// =============================================================================================
//  boom.h - [explosions] more epic car explosions, the game's own way (Notes 90).
//
//  The stock chain (all [P] by disassembly, Notes 90 section 1):
//    TakeDamage (ud vt[25], 0x140191CF0) at health 0, car near (sim LOD 1, class not 3 / 6): a fuse at ud+0x458
//    of `launch` seconds (1.0 for a wall hit), veh+0xFC7 |= 0x20. Far / boats / Hover: straight to Destroy.
//    LCGeneric update 0x140196000, fuse out: stage ud+0x382 0 -> 1, the VEH_GrndExplode prefab at the car
//    (0x1404C2270, scale 1.0, call at 0x1401978C1) and EXP_GroundExplosion_01 (0x1407A5E30, call at 0x140197A78);
//    0.01 s later 1 -> 2: the pop (v.y += 5, spin 5..9 rad/s) and EXP_AirExplosion_01 (the same call site);
//    falling again: Destroy (vt[13] 0x140199C90) -> 0x140199350, a tinted White_Lrg_TINT puff + the VEH_AirExplode
//    prefab every 0.5 u (.data 0x141011108) along the car (call at 0x1401995D2), then the car fades.
//  No camera shake, no shockwave, no chain in stock.
//
//  What this adds, all through the game's own functions:
//    * the fuse's fireball at fire_scale, plus `bursts` more copies around the car (true-scale debris);
//    * the pop: more lift, a sideways kick, more spin, and one more fireball where the car is;
//    * more and bigger break-apart puffs (the spacing float, the puff call's scale);
//    * next PM update (outside the vehicle loop): the players' camera shake (0x1407D57A0, the call
//      LegoExplosions makes for a blast within 5 u, now with a falloff to shake_range), the game's explosion
//      system (QueueExplosion 0x1409FC930: loose bodies pushed at once, people and props hit), a shove for the
//      nearby cars, and the chain: cars in reach get the game's own TakeDamage with a short fuse, so they go up
//      through this same path (a budget per window, a generation depth, never a car a player is in);
//    * a second, bigger sample under the stock boom (ExplodeXXL1/2) when the game has it.
//  Cost outside an explosion: three call patches that forward, one compare per PM update.
// =============================================================================================
#pragma once
#include "boom_model.h"
#include "ragdoll.h"                 // [ragdoll] people thrown by cars and blasts (Notes 90 section 5)

namespace bm {

static const uintptr_t SITE_GRNDFX = 0x1978C1, SITE_BOOMSND = 0x197A78, SITE_PUFFFX = 0x1995D2;
static const uintptr_t FN_PLAYFX = 0x4C2270, FN_PLAYSND = 0x7A5E30;
static const uintptr_t FN_SNDFIND = 0x560680, FN_SNDGET = 0x5605D0, FN_SNDLOAD = 0x561DB0;
static const uintptr_t FN_QUEUEEXPL = 0x9FC930, FN_CAMSHAKE = 0x7D57A0, FN_CHARCAM = 0x7BAEF0;
// 0x1407BAEF0's first argument is the camera manager, not unused: it is handed to 0x1407BC440, which reads
// [mgr+0xC0] / [mgr+0xC8] / [mgr+0xE0..] unchecked. Every stock caller gets it as 0x1407BAF30(*0x1417EBC78)
// (e.g. 0x140A9D7A6..0x140A9D7B8, 0x140081BCC..0x140081BEC) [P].
static const uintptr_t FN_CAMMGR = 0x7BAF30, RVA_CAMMGR_SRC = 0x17EBC78;
static const uintptr_t RVA_PUFFSTEP = 0x1011108;        // float 0.5, read only by 0x140199350
static const uintptr_t RVA_SND_GROUND = 0x1010EE0, RVA_SND_AIR = 0x1010ED0;   // u16 sample ids
static const uintptr_t RVA_REF_GRND = 0x1801F70;        // the VEH_GrndExplode effect ref (ud ctor copies, +0x55 bit 0 = bound)
static const uintptr_t RVA_SNDMGR = 0x17EBC08, RVA_EXPLSYS = 0x17FEE48, RVA_DMGTYPE = 0xFE3044;
static const uintptr_t RVA_DAMAGE_ON = 0x1010EB0;       // byte, 1 = vehicle damage enabled
static const uintptr_t VEH_FXP = 0x330, FXP_LEVEL = 0x20, LVL_B18 = 0xB18, LVL_CTX = 0xBB0, CTX_188 = 0x188;
static const uintptr_t UD_OWNER = 0x38, UD_STAGE = 0x382, UD_HEALTH = 0x70, HP_CUR = 0x18;
static const int       UD_SLOT_TAKEDAMAGE = 25, HP_SLOT_ISINVULN = 4;

typedef void (__fastcall* PlayFxFn)(void* fxp, void* owner, void* ref, const float* pos, int a5, float scale, void* a7, void* a8);
typedef bool (__fastcall* PlaySndFn)(void* sm, void* world, uint16_t id, const float* pos, void* a5, float a6, float a7, uint8_t a8, int a9);
typedef int  (__fastcall* SndFindFn)(const char* name);
typedef void* (__fastcall* SndGetFn)(uint16_t id);
typedef void (__fastcall* SndLoadFn)(void* sample);
typedef void* (__fastcall* QueueExplFn)(void* sys, void* ctx, const float* pos4, float radius, float strength, void* owner,
                                         const uint16_t* dmg, uint32_t flags, int a9, void* a10);
typedef void (__fastcall* CamShakeFn)(void* cam, float amp, float time, float freq, int restart, float k);
typedef void* (__fastcall* CharCamFn)(void* camMgr, void* ch);
typedef void* (__fastcall* CamMgrFn)(void* src);
typedef void (__fastcall* TakeDamageFn)(void* ud, int amount, float launch, bool fxAlt, bool fxArg);
typedef bool (__fastcall* IsInvulnFn)(void* hp, int mask, bool* outOpt);

static CallPatch g_pGrnd = { "boom fuse fx", SITE_GRNDFX, FN_PLAYFX, nullptr, 0, false };
static CallPatch g_pSnd  = { "boom sound", SITE_BOOMSND, FN_PLAYSND, nullptr, 0, false };
static CallPatch g_pPuff = { "boom puffs", SITE_PUFFFX, FN_PLAYFX, nullptr, 0, false };

static bmm::Params    g_par[2];
static volatile LONG  g_parIdx = 0;
static volatile LONG  g_testReq = 0;
static bool           g_fault = false;
static float          g_puffOrig = 0.5f, g_puffSet = -1.0f;
static int            g_layer[2] = { -2, -2 };          // ExplodeXXL1 / 2 sample ids; -2 = not looked up yet
static bmm::ChainMem  g_chain = {};
static bmm::Rng       g_rng = { 0x9E3779B9u };
static uint32_t       g_count = 0;
static const char* volatile g_stage = "";               // what boom was doing (the fault line says it)

struct Ev
{
    bool used, done, popped; int gen; double t; float pos[4]; void* veh; void* ctx;
    void* fxp; void* ud; void* ref; int nFollow, followed; bmm::V3 fo[6]; float ft[6];   // the follow-up fireballs
};
static Ev g_ev[6] = {};
struct Doom { void* veh; int gen; double t; };
static Doom g_doom[8] = {};

static inline const bmm::Params& P() { return g_par[g_parIdx]; }
static inline double Now() { return GetTickCount64() / 1000.0; }
template <class F> static inline F Fn(uintptr_t rva) { return reinterpret_cast<F>(g_base + rva); }
static inline bool InImage(const void* p) { const uintptr_t v = reinterpret_cast<uintptr_t>(p); return v >= g_base && v < g_base + eng::kImageSize; }

// After a caught fault: stock for the session - the hooks forward, the PM step returns at once, and the puff
// step goes back to the game's 0.5 (the PM step that would put it back no longer runs). Only explosions:
// the ragdoll and everything else in the PM update carry on.
static void FaultOff(const char* part)
{
    g_fault = true;
    if (g_puffSet >= 0.0f)
    {
        __try { At<float>(reinterpret_cast<void*>(g_base), RVA_PUFFSTEP) = g_puffOrig; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_puffSet = -1.0f;
    }
    char d[192]; bmf::Describe(d, sizeof(d));
    Log("boom: FAULT in %s (stage: %s): %s - explosions back to stock for the session\n", part, g_stage, d);
}

// ------------------------------------------------------------------------------------------ ini
static void LoadIni(const char* path, bool fromReload)
{
    auto F = [&](const char* k, float d) { char b[64]; GetPrivateProfileStringA("explosions", k, "", b, sizeof(b), path);
                                           return b[0] ? static_cast<float>(atof(b)) : d; };
    auto I = [&](const char* k, int d) { return static_cast<int>(GetPrivateProfileIntA("explosions", k, d, path)); };
    bmm::Params p, d;
    p.enable = I("enable", d.enable);                 p.intensity = F("intensity", d.intensity);
    p.fire_scale = F("fire_scale", d.fire_scale);     p.bursts = I("bursts", d.bursts);
    p.burst_spread = F("burst_spread", d.burst_spread); p.burst_scale = F("burst_scale", d.burst_scale);
    p.follow = I("follow", d.follow);                 p.follow_spread = F("follow_spread", d.follow_spread);
    p.follow_time = F("follow_time", d.follow_time);  p.follow_scale = F("follow_scale", d.follow_scale);
    p.pop_burst = F("pop_burst", d.pop_burst);        p.puff_spacing = F("puff_spacing", d.puff_spacing);
    p.puff_scale = F("puff_scale", d.puff_scale);     p.pop_up = F("pop_up", d.pop_up);
    p.pop_side = F("pop_side", d.pop_side);           p.pop_spin = F("pop_spin", d.pop_spin);
    p.shake_amp = F("shake_amp", d.shake_amp);        p.shake_time = F("shake_time", d.shake_time);
    p.shake_freq = F("shake_freq", d.shake_freq);     p.shake_range = F("shake_range", d.shake_range);
    p.game_shock = I("game_shock", d.game_shock);     p.shock_radius = F("shock_radius", d.shock_radius);
    p.shock_strength = F("shock_strength", d.shock_strength); p.shock_flags = I("shock_flags", d.shock_flags);
    p.shove_cars = F("shove_cars", d.shove_cars);     p.shove_up = F("shove_up", d.shove_up);
    p.shove_radius = F("shove_radius", d.shove_radius); p.shove_players = F("shove_players", d.shove_players);
    p.chain = I("chain", d.chain);                    p.chain_radius = F("chain_radius", d.chain_radius);
    p.chain_min = F("chain_min", d.chain_min);        p.chain_max = F("chain_max", d.chain_max);
    p.chain_max_cars = I("chain_max_cars", d.chain_max_cars); p.chain_window = F("chain_window", d.chain_window);
    p.chain_depth = I("chain_depth", d.chain_depth);  p.chain_missions = I("chain_missions", d.chain_missions);
    p.boom_layer = I("boom_layer", d.boom_layer);     p.log = I("log", d.log);
    const LONG next = 1 - g_parIdx;
    g_par[next] = bmm::Sanitize(p);
    InterlockedExchange(&g_parIdx, next);
    if (fromReload && I("test_blast", 0)) InterlockedExchange(&g_testReq, 1);
    rg::LoadIni(path);                                              // [ragdoll] rides on the same reload
}

// ------------------------------------------------------------------------------------------ helpers
static void* BodyOfVeh(void* veh)
{
    void* inst = PtrOk(veh) ? At<void*>(veh, eng::VEH_INSTANCE) : nullptr;
    void* body = PtrOk(inst) ? At<void*>(inst, eng::INST_BODY) : nullptr;
    return PtrOk(body) ? body : nullptr;
}

// The context the game's explosion system wants: 0x1407EF080's getter (level +0xB18 set, then level +0xBB0), the
// level being the vehicle's fx player +0x20 (the world the stock explosion sample is played in; 0x1407A5E30 reads the
// same +0xB18). [ctx+0x188] is dereferenced unchecked by 0x1409FCA90, and LegoExplosions (0x1409FD338) wants its
// +0xB68 bit 1 before it queues a blast: both checked here. Anything else = no game shock (the rest still runs).
static void* ShockCtx(void* veh)
{
    static bool s_said = false;
    uint8_t* fxp = At<uint8_t*>(veh, VEH_FXP);
    uint8_t* lvl = PtrOk(fxp) ? At<uint8_t*>(fxp, FXP_LEVEL) : nullptr;
    uint8_t* ctx = PtrOk(lvl) && At<void*>(lvl, LVL_B18) ? At<uint8_t*>(lvl, LVL_CTX) : nullptr;
    uint8_t* w = PtrOk(ctx) ? At<uint8_t*>(ctx, CTX_188) : nullptr;
    const bool ok = PtrOk(w) && (At<uint8_t>(w, 0xB68) & 2);
    if (!s_said && P().log)
    {
        s_said = true;
        Log("boom: shock context: fxp %p level %p ctx %p world %p -> %s\n", fxp, lvl, ctx, w, ok ? "ok" : "none (no game shock)");
    }
    return ok ? ctx : nullptr;
}

static bool IsPlayerCar(void* veh, uint8_t* ud)
{
    if (veh == ::PlayerVehicle() || veh == ::Player2Vehicle()) return true;
    uint8_t* drv = UserDataDriver(ud);
    return drv && (drv == wd::RawPlayer(0) || drv == wd::RawPlayer(1));
}

static int GenOf(void* veh)
{
    for (Doom& d : g_doom) if (d.veh == veh) { const int g = d.gen; d.veh = nullptr; return g; }
    return 0;
}

static void LayerResolve()
{
    if (g_layer[0] != -2) return;
    static const char* kName[2] = { "ExplodeXXL1", "ExplodeXXL2" };
    for (int i = 0; i < 2; ++i)
    {
        g_layer[i] = -1;
        const int id = Fn<SndFindFn>(FN_SNDFIND)(kName[i]);
        if (id < 0) continue;
        void* s = Fn<SndGetFn>(FN_SNDGET)(static_cast<uint16_t>(id));
        if (!PtrOk(s)) continue;
        Fn<SndLoadFn>(FN_SNDLOAD)(s);                              // the ud ctor's own sequence for its explosion samples
        g_layer[i] = id;
    }
    if (P().log) Log("boom: layer samples ExplodeXXL1 %d, ExplodeXXL2 %d (-1 = not in the game's table)\n", g_layer[0], g_layer[1]);
}

// ------------------------------------------------------------------------------------------ hooks (vehicle update)
// The fuse's fireball (stage 0 -> 1). Stock scale 1.0; ours times fire_scale, then the extra bursts, then the event.
static void __fastcall Hook_GrndFx(void* fxp, void* owner, void* ref, const float* pos, int a5, float scale, void* a7, void* a8)
{
    const PlayFxFn orig = Fn<PlayFxFn>(FN_PLAYFX);
    const bmm::Eff e = bmm::Effective(P());
    if (!e.on || g_fault) { orig(fxp, owner, ref, pos, a5, scale, a7, a8); return; }
    orig(fxp, owner, ref, pos, a5, scale * e.fire, a7, a8);
    __try
    {
        g_stage = "fuse: bursts";
        const float c[4] = { pos[0], pos[1], pos[2], 1.0f };
        LARGE_INTEGER q; QueryPerformanceCounter(&q); g_rng.s ^= static_cast<uint32_t>(q.QuadPart);
        bmm::V3 off[4];
        const int n = bmm::BurstLayout(e.bursts, P().burst_spread, g_rng, off);
        for (int i = 0; i < n; ++i)
        {
            const float p2[4] = { c[0] + off[i].x, c[1] + off[i].y, c[2] + off[i].z, 1.0f };
            orig(fxp, owner, ref, p2, a5, scale * e.burstScale, a7, a8);
        }
        g_stage = "fuse: the event";
        uint8_t* ud = static_cast<uint8_t*>(owner);
        void* veh = PtrOk(ud) ? At<void*>(ud, UD_OWNER) : nullptr;
        Ev* slot = nullptr; double oldest = 1e30;
        for (Ev& v : g_ev) { if (!v.used) { slot = &v; break; } if (v.t < oldest) { oldest = v.t; slot = &v; } }
        Ev& v = *slot;
        v = Ev{};
        v.used = true; v.t = Now(); v.veh = veh; v.gen = GenOf(veh);
        for (int k = 0; k < 4; ++k) v.pos[k] = c[k];
        v.fxp = fxp; v.ud = ud; v.ref = ref;
        v.nFollow = bmm::FollowLayout(e.follow, P().follow_spread, P().follow_time, g_rng, v.fo, v.ft);
        g_stage = "fuse: shock context";
        v.ctx = PtrOk(veh) ? ShockCtx(veh) : nullptr;
        ++g_count;
        g_stage = "";
    }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the fuse hook"); }
}

// The two stock explosion samples share one call. Ground: the layer under it. Air (the pop has just been
// written): the extra lift / kick / spin, and one more fireball where the car is.
static bool __fastcall Hook_BoomSnd(void* sm, void* world, uint16_t id, const float* pos, void* a5, float a6, float a7, uint8_t a8, int a9)
{
    const PlaySndFn orig = Fn<PlaySndFn>(FN_PLAYSND);
    const bool r = orig(sm, world, id, pos, a5, a6, a7, a8, a9);
    const bmm::Eff e = bmm::Effective(P());
    if (!e.on || g_fault || !pos) return r;
    __try
    {
        const uint16_t idG = At<uint16_t>(reinterpret_cast<void*>(g_base), RVA_SND_GROUND);
        const uint16_t idA = At<uint16_t>(reinterpret_cast<void*>(g_base), RVA_SND_AIR);
        if (id == idG && P().boom_layer)
        {
            g_stage = "sound: layer sample";
            LayerResolve();
            const int k = g_rng.Next() < 0.5f ? 0 : 1;
            const int lid = g_layer[k] >= 0 ? g_layer[k] : g_layer[1 - k];
            if (lid >= 0) orig(sm, world, static_cast<uint16_t>(lid), pos, a5, a6, a7, a8, a9);
        }
        else if (id == idA)
        {
            g_stage = "sound: the pop";
            const double now = Now();
            for (Ev& v : g_ev)
            {
                if (!v.used || v.popped || now - v.t > 3.0 || !PtrOk(v.veh)) continue;
                uint8_t* ud = VehicleUserData(v.veh);
                void* body = BodyOfVeh(v.veh);
                if (!ud || !body || At<uint8_t>(ud, UD_STAGE) != 2) continue;
                const float dx = At<float>(body, eng::BODY_POS) - pos[0], dz = At<float>(body, eng::BODY_POS + 8) - pos[2];
                if (dx * dx + dz * dz > 9.0f) continue;               // the car whose update this is
                v.popped = true;
                const float a = g_rng.Next() * 6.2831853f;
                At<float>(body, eng::BODY_LINVEL + 0) += std::cos(a) * e.popSide;
                At<float>(body, eng::BODY_LINVEL + 4) += e.popUp;
                At<float>(body, eng::BODY_LINVEL + 8) += std::sin(a) * e.popSide;
                for (int k = 0; k < 3; ++k) At<float>(body, eng::BODY_ANGVEL + 4 * k) += (g_rng.Next() - 0.5f) * 2.0f * e.popSpin;
                uint8_t* ref = reinterpret_cast<uint8_t*>(g_base + RVA_REF_GRND);
                void* fxp = At<void*>(v.veh, VEH_FXP);
                if (e.popBurst > 0.05f && PtrOk(fxp) && (At<uint8_t>(ref, 0x55) & 1))
                {
                    const float p2[4] = { pos[0], pos[1], pos[2], 1.0f };
                    Fn<PlayFxFn>(FN_PLAYFX)(fxp, ud, ref, p2, -1, e.popBurst, nullptr, nullptr);
                }
                break;
            }
        }
    }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the sound hook"); }
    g_stage = "";
    return r;
}

// The break-apart puffs (VEH_AirExplode along the car): their scale.
static void __fastcall Hook_PuffFx(void* fxp, void* owner, void* ref, const float* pos, int a5, float scale, void* a7, void* a8)
{
    const bmm::Eff e = bmm::Effective(P());
    Fn<PlayFxFn>(FN_PLAYFX)(fxp, owner, ref, pos, a5, (e.on && !g_fault) ? scale * e.puffScale : scale, a7, a8);
}

// ------------------------------------------------------------------------------------------ the PM update
// The camera manager, the stock callers' way; nullptr = none now (no shake, the rest still runs).
static void* CamMgr()
{
    void* src = *reinterpret_cast<void**>(g_base + RVA_CAMMGR_SRC);
    if (!PtrOk(src)) return nullptr;
    void* mgr = Fn<CamMgrFn>(FN_CAMMGR)(src);
    return PtrOk(mgr) ? mgr : nullptr;
}

static void Shake(const float* c, const bmm::Params& p, const bmm::Eff& e, int& nCam)
{
    void* done[2] = { nullptr, nullptr };
    void* mgr = nullptr; bool mgrTried = false;
    for (int i = 0; i < 2; ++i)
    {
        uint8_t* ch = wd::RawPlayer(i);
        if (!PtrOk(ch)) continue;
        const float dx = At<float>(ch, 0xA8) - c[0], dy = At<float>(ch, 0xAC) - c[1], dz = At<float>(ch, 0xB0) - c[2];
        const float a = bmm::ShakeAt(std::sqrt(dx * dx + dy * dy + dz * dz), e.shake, p.shake_range);
        if (a <= 0.0f) continue;
        if (!mgrTried) { mgrTried = true; mgr = CamMgr(); }
        if (!mgr) return;
        void* cam = Fn<CharCamFn>(FN_CHARCAM)(mgr, ch);
        if (!PtrOk(cam) || cam == done[0]) continue;
        done[i] = cam;
        Fn<CamShakeFn>(FN_CAMSHAKE)(cam, a, p.shake_time, p.shake_freq, 0, 1.0f);
        ++nCam;
    }
}

struct Near { void* veh; uint8_t* ud; void* body; float d, dx, dy, dz; bool player; };

static int Gather(void* pm, const float* c, float r, void* self, Near* out, int cap)
{
    int n = 0;
    auto add = [&](void* v, bool player) {
        if (!PtrOk(v) || v == self || n >= cap) return;
        for (int i = 0; i < n; ++i) if (out[i].veh == v) return;
        if (At<int32_t>(v, eng::VEH_SIMLOD) != 1) return;                 // asleep / not simulated: left alone
        void* body = BodyOfVeh(v);
        uint8_t* ud = VehicleUserData(v);
        if (!body || !ud) return;
        const float dx = At<float>(body, eng::BODY_POS) - c[0], dy = At<float>(body, eng::BODY_POS + 4) - c[1],
                    dz = At<float>(body, eng::BODY_POS + 8) - c[2];
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!IsFin(d) || d > r) return;
        out[n++] = Near{ v, ud, body, d, dx, dy, dz, player || IsPlayerCar(v, ud) };
    };
    add(::PlayerVehicle(), true);
    add(::Player2Vehicle(), true);
    if (PtrOk(pm))
    {
        uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;            // the 0x80 traffic slots {cell*, ctl*}
        for (int i = 0; i < 0x80 && n < cap; ++i)
        {
            uint8_t* cell = At<uint8_t*>(slots, i * 16);
            uint8_t* ctl = At<uint8_t*>(slots, i * 16 + 8);
            if (!PtrOk(cell) || !PtrOk(ctl) || At<int32_t>(ctl, 4) == 0) continue;
            add(At<void*>(cell, 0), false);
        }
    }
    return n;
}

static bool Catch(const Near& x, float fuse)
{
    if (!*reinterpret_cast<const uint8_t*>(g_base + RVA_DAMAGE_ON)) return false;
    const int cls = At<int32_t>(x.veh, eng::VEH_CLASS);
    if (cls == 3 || cls == 6 || x.player) return false;                     // boats / Hover go straight to Destroy
    if (At<uint8_t>(x.ud, UD_STAGE) != 0 || (At<uint8_t>(x.veh, eng::VEH_FLAGS7) & 0x20)) return false;   // already going
    uint8_t* hp = At<uint8_t*>(x.ud, UD_HEALTH);
    if (!PtrOk(hp)) return false;
    const int cur = At<int32_t>(hp, HP_CUR);
    if (cur < 1) return false;
    void** hvt = At<void**>(hp, 0);
    const IsInvulnFn inv = PtrOk(hvt) ? reinterpret_cast<IsInvulnFn>(hvt[HP_SLOT_ISINVULN]) : nullptr;
    if (!InImage(reinterpret_cast<const void*>(inv)) || inv(hp, 0, nullptr)) return false;   // a script made it invulnerable
    void** vt = At<void**>(x.ud, 0);
    const TakeDamageFn take = PtrOk(vt) ? reinterpret_cast<TakeDamageFn>(vt[UD_SLOT_TAKEDAMAGE]) : nullptr;
    if (!InImage(reinterpret_cast<const void*>(take))) return false;
    take(x.ud, cur, fuse, false, true);                                    // the wall hit's arguments, a short fuse
    return At<uint8_t>(x.veh, eng::VEH_FLAGS7) & 0x20 ? true : false;
}

static void Work(void* pm, Ev& v)
{
    LARGE_INTEGER t0, t1, f; QueryPerformanceCounter(&t0);
    const bmm::Params& p = P();
    const bmm::Eff e = bmm::Effective(p);
    int nCam = 0, nShove = 0, nChain = 0; bool shock = false;
    g_stage = "PM: camera shake";
    Shake(v.pos, p, e, nCam);
    g_stage = "PM: game shock";
    if (p.game_shock && e.shock > 0.0f && v.ctx && Now() - v.t < 0.5)
    {
        void* sys = *reinterpret_cast<void**>(g_base + RVA_EXPLSYS);
        if (PtrOk(sys) && PtrOk(At<void*>(v.ctx, CTX_188)))
        {
            Fn<QueueExplFn>(FN_QUEUEEXPL)(sys, v.ctx, v.pos, p.shock_radius, e.shock, nullptr,
                                          reinterpret_cast<const uint16_t*>(g_base + RVA_DMGTYPE),
                                          static_cast<uint32_t>(p.shock_flags), -1, nullptr);
            shock = true;
        }
    }
    g_stage = "PM: ragdoll blast";
    const rg::BlastOut thrown = rg::SafeBlast(v.pos);               // [ragdoll] people near it are thrown (its own fault switch)
    g_stage = "PM: gather cars";
    Near nb[24];
    const float reach = p.shove_radius > p.chain_radius ? p.shove_radius : p.chain_radius;
    const int n = Gather(pm, v.pos, reach, v.veh, nb, 24);
    // the chain first: a car that catches goes up where it stands (no shove), so its blast is next to this one
    g_stage = "PM: chain";
    bool caught[24] = {};
    const double now = Now();
    int room = (e.chain && (p.chain_missions || !wd::MissionRunning())) ? bmm::ChainRoom(g_chain, now, p, v.gen) : 0;
    bool tried[24] = {};
    while (room > 0)
    {
        int best = -1;
        for (int i = 0; i < n; ++i)
            if (!tried[i] && !nb[i].player && nb[i].d <= p.chain_radius && (best < 0 || nb[i].d < nb[best].d)) best = i;
        if (best < 0) break;
        tried[best] = true;
        if (!Catch(nb[best], bmm::ChainFuse(nb[best].d, p.chain_radius, p.chain_min, p.chain_max, g_rng))) continue;
        caught[best] = true;
        bmm::ChainNote(g_chain, now, p);
        for (Doom& d : g_doom) if (!d.veh || now - d.t > 10.0) { d = Doom{ nb[best].veh, v.gen + 1, now }; break; }
        ++nChain; --room;
    }
    g_stage = "PM: shove";
    for (int i = 0; i < n; ++i)
    {
        if (e.shove <= 0.0f && e.shoveUp <= 0.0f) break;
        if (caught[i]) continue;
        const bmm::V3 dv = bmm::Shove(nb[i].dx, nb[i].dy, nb[i].dz, p.shove_radius, e.shove, e.shoveUp);
        const float k = nb[i].player ? p.shove_players : 1.0f;
        if (k <= 0.0f || (dv.x == 0.0f && dv.y == 0.0f && dv.z == 0.0f)) continue;
        At<float>(nb[i].body, eng::BODY_LINVEL + 0) += dv.x * k;
        At<float>(nb[i].body, eng::BODY_LINVEL + 4) += dv.y * k;
        At<float>(nb[i].body, eng::BODY_LINVEL + 8) += dv.z * k;
        At<float>(nb[i].body, eng::BODY_ANGVEL + 0) += (g_rng.Next() - 0.5f) * k * bmm::Falloff(nb[i].d, p.shove_radius);
        At<float>(nb[i].body, eng::BODY_ANGVEL + 8) += (g_rng.Next() - 0.5f) * k * bmm::Falloff(nb[i].d, p.shove_radius);
        ++nShove;
    }
    QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&f);
    if (p.log)
        Log("boom: #%u at (%.1f %.1f %.1f) gen %d: shake %d cam, game shock %s, shoved %d car(s), chain %d, "
            "ragdoll %d player(s) + %d pedestrian(s)%s, %d follow-up fireball(s), %.3f ms\n",
            g_count, v.pos[0], v.pos[1], v.pos[2], v.gen, nCam, shock ? "queued" : "no", nShove, nChain,
            thrown.players, thrown.peds, thrown.note, v.nFollow, (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart);
    g_stage = "";
}

// The test blast ([explosions] test_blast = 1, then the ini reload chord): the nearest traffic car within 30 u of
// either player gets the game's own damage, a 1 s fuse (the wall hit's).
static void TestBlast(void* pm)
{
    float c[3]; bool ok = false;
    for (int i = 0; i < 2 && !ok; ++i)
    {
        uint8_t* ch = wd::RawPlayer(i);
        if (!PtrOk(ch)) continue;
        c[0] = At<float>(ch, 0xA8); c[1] = At<float>(ch, 0xAC); c[2] = At<float>(ch, 0xB0); ok = true;
    }
    if (!ok) { Log("boom: test blast - no player\n"); return; }
    Near nb[24];
    const int n = Gather(pm, c, 30.0f, nullptr, nb, 24);
    int best = -1;
    for (int i = 0; i < n; ++i) if (!nb[i].player && (best < 0 || nb[i].d < nb[best].d)) best = i;
    if (best < 0) { Log("boom: test blast - no traffic car within 30 u\n"); return; }
    const bool lit = Catch(nb[best], 1.0f);
    Log("boom: test blast - the car %.1f u away %s\n", nb[best].d, lit ? "has a 1 s fuse" : "refused the damage (invulnerable, damage off, or already going)");
}

// The follow-up fireballs of one explosion, each at its time: the fuse's own call (fx player, owner, ref), round
// where the fuse went off. Only while the car is still the one that blew (its user data unchanged, not yet faded).
static void Follow(Ev& v, double now, const bmm::Eff& e)
{
    if (v.followed >= v.nFollow) return;
    const PlayFxFn play = Fn<PlayFxFn>(FN_PLAYFX);
    while (v.followed < v.nFollow && now - v.t >= v.ft[v.followed])
    {
        const int i = v.followed++;
        if (!PtrOk(v.veh) || !PtrOk(v.fxp) || VehicleUserData(v.veh) != v.ud || At<void*>(v.veh, VEH_FXP) != v.fxp)
        { v.followed = v.nFollow; return; }                                // the car is gone or reused: no more
        const float p2[4] = { v.pos[0] + v.fo[i].x, v.pos[1] + v.fo[i].y, v.pos[2] + v.fo[i].z, 1.0f };
        play(v.fxp, v.ud, v.ref, p2, -1, e.followScale, nullptr, nullptr);
    }
}

static void TickBoom(void* pm);
static void Tick(void* pm)
{
    TickBoom(pm);
    rg::Tick(pm);                                                    // its own fault switch
}

static void TickBoom(void* pm)
{
    if (g_fault) return;
    const bmm::Params& p = P();
    __try
    {
        g_stage = "PM: puff step";
        const bmm::Eff e = bmm::Effective(p);
        const float want = e.on ? e.puffSpacing : g_puffOrig;
        if (want != g_puffSet) { At<float>(reinterpret_cast<void*>(g_base), RVA_PUFFSTEP) = want; g_puffSet = want; }
        g_stage = "PM: test blast";
        if (g_testReq && InterlockedExchange(&g_testReq, 0)) TestBlast(pm);
        const double now = Now();
        for (Ev& v : g_ev)
        {
            if (!v.used) continue;
            if (!v.done) { v.done = true; if (e.on) Work(pm, v); }
            if (e.on && v.followed < v.nFollow) { g_stage = "PM: follow-up fireballs"; Follow(v, now, e); g_stage = "PM"; }
            if (now - v.t > 3.0) v.used = false;
        }
    }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the PM update"); }
}

// ------------------------------------------------------------------------------------------ install
static void Init(uintptr_t base, const char* iniPath)
{
    LoadIni(iniPath, false);
    rg::Init(base, iniPath);
    __try { g_puffOrig = At<float>(reinterpret_cast<void*>(base), RVA_PUFFSTEP); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_puffOrig = 0.5f; }
    if (!(g_puffOrig > 0.1f && g_puffOrig < 2.0f)) { Log("boom: the puff step reads %.3f, not the stock 0.5 - not patched\n", g_puffOrig); g_fault = true; return; }
    g_pGrnd.replacement = reinterpret_cast<void*>(&Hook_GrndFx);
    g_pSnd.replacement = reinterpret_cast<void*>(&Hook_BoomSnd);
    g_pPuff.replacement = reinterpret_cast<void*>(&Hook_PuffFx);
    const bool a = ApplyPatch(base, g_pGrnd), b = ApplyPatch(base, g_pSnd), c = ApplyPatch(base, g_pPuff);
    Log("boom: [explosions] %s, intensity %.2f; patches fuse %s, sound %s, puffs %s\n", P().enable ? "on" : "off", P().intensity,
        a ? "ok" : "NO", b ? "ok" : "NO", c ? "ok" : "NO");
}

static void Uninstall(uintptr_t base)
{
    rg::Uninstall(base);
    RemovePatch(base, g_pGrnd);
    RemovePatch(base, g_pSnd);
    RemovePatch(base, g_pPuff);
    if (g_puffSet >= 0.0f)
    {
        __try { At<float>(reinterpret_cast<void*>(base), RVA_PUFFSTEP) = g_puffOrig; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_puffSet = -1.0f;
    }
}

} // namespace bm
