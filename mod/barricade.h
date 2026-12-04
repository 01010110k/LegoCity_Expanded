// =============================================================================================
//  barricade.h - [barricade1] police roadblocks ahead of a wanted driver (2026-12-01, Notes 113).
//  The decisions are barricade_model.h's (pure; test\barricade_harness.cpp); the road network is
//  barricade_roads.h (generated from the installed roadtraffic.glm). This is the engine side, run from
//  cPopulationManager::Update after the boats (bk::Run in PMThunk; its own fault switch).
//
//  While [barricade] enable = 1, wanted mode is on, lcudrive is on and no story mission or foreign pursuit
//  runs: a player wanted at min_level or more, found by the police and driving a car or bike at min_speed or
//  more gets a roadblock on the road he is driving along, ahead_min..ahead_max u ahead (following the road
//  through junctions, the straightest way on), at a spot out of every camera (beyond hide_dist, or outside the
//  view cone) and away from every player and other roadblock. A roadblock is:
//    * police cars across the road ([barricade] models, default the chase's own Police_Trooper): SpawnAIVehicle
//      (airport.h's call, script-registered: never culled as traffic), then parked the tick after (SetParked,
//      the script blockers' call). They are ordinary vehicles: rammed, they are pushed, spun and broken the
//      stock way; a player may take one (it is his then: unparked and forgotten);
//    * officers on foot behind them ([barricade] officer_types of class Enforcer, shipped cop characters - no
//      new character definition, Notes 80): CreateAICharacter's core (dino.h's call), script-held, facing the
//      driver (wanted_officers.h OrderFace). A player on foot near one hands them to wanted mode's officers on
//      foot (wd::AddOfficer) - they chase, fight and cuff like the officers who leave their cars.
//  Removed (barricade_model.h Judge): out of every view once despawn_behind behind the driver, or once he took
//  another road (receding) and is past hide_dist, or once the chase is over; past despawn_far whatever; faded in
//  view `linger` s after the chase ended. Never a car a player sits in. On unhook / a fault: everything goes
//  (a car with a player in or beside it stays, ours no longer).
//  Spawning: one piece per world update and only on this spawner's turn (spawn_turn.h, sitem::kTurnBarricade);
//  one preload outstanding; a piece not made within 6 s and the rest of that roadblock is abandoned; if its
//  spot comes into view while it is being built, the rest is not made.
//  Engine facts (Notes 113 section 2; check_barricade1.py checks every one against the exe bytes):
//    [P] CreateAIVehicle 0x140106350 calls SpawnAIVehicle 0x1406FE560 (at 0x140106566) - ap::FN_SPAWN.
//    [P] CreateAICharacter 0x1401066C0 calls 0x1406FE180 (at 0x140106857) - dn::FN_SPAWN.
//    [P] Vehicle_SetParked 0x14011B140 calls 0x140194170 (at 0x14011B24C) - ap::FN_PARK.
//    [P] Vehicle_Destroy 0x1401183B0 calls the user data's vt[13] (call [rax+0x68] at 0x1401184BF).
//    [P in game] all four used the same way by airport.h / sites.h (cars, parked) and dino.h / four1 (characters).
//    [I] Enforcer characters spawn from the DLL like RideableCreature / Player do; parked script cars are pushed
//        when rammed (they are ordinary Dyno bodies, the airport's parked planes were never rammed in a play).
//    [U] until played: that cars 130+ u ahead are not drawn (the far view is ~90 u; vehicles may have their own
//        draw radius); that a character made on a cell not yet streamed in waits for its ground (a fall is caught:
//        a piece 6 u below where it was made is removed); the handover to the officers on foot.
// =============================================================================================
#pragma once
#include "barricade_model.h"
#include "spawn_turn.h"

namespace bk {

template <class F> static F Fn(uintptr_t rva) { return reinterpret_cast<F>(g_base + rva); }

// ---- ini ([barricade]) -----------------------------------------------------------------------------------
static bkm::Params g_p;
static char g_models[256] = "Police_Trooper";
static char g_offTypes[256] = "CopA,CopB,CopC,CopD,OfficerMale,FemaleOfficer";
static char g_offClass[64] = "Enforcer";
static volatile LONG g_iniGen = 0;

static float IniF(const char* path, const char* key, float def)
{
    char b[64], d[64];
    _snprintf_s(d, sizeof(d), _TRUNCATE, "%g", def);
    GetPrivateProfileStringA("barricade", key, d, b, sizeof(b), path);
    char* e = nullptr;
    const double v = strtod(b, &e);
    return e != b && IsFin(static_cast<float>(v)) ? static_cast<float>(v) : def;
}
static int IniI(const char* path, const char* key, int def) { return static_cast<int>(GetPrivateProfileIntA("barricade", key, def, path)); }

static void LoadIni(const char* path)
{
    bkm::Params p;                                                       // the defaults, then the ini over them
    p.enable = IniI(path, "enable", p.enable);
    p.min_level = IniI(path, "min_level", p.min_level);
    p.min_speed = IniF(path, "min_speed", p.min_speed);
    p.ahead_min = IniF(path, "ahead_min", p.ahead_min);
    p.ahead_max = IniF(path, "ahead_max", p.ahead_max);
    p.hide_dist = IniF(path, "hide_dist", p.hide_dist);
    p.view_deg = IniF(path, "view_deg", p.view_deg);
    p.view_near = IniF(path, "view_near", p.view_near);
    p.spacing = IniF(path, "spacing", p.spacing);
    p.cooldown = IniF(path, "cooldown", p.cooldown);
    p.max_active = IniI(path, "max_active", p.max_active);
    p.cars = IniI(path, "cars", p.cars);
    p.car_length = IniF(path, "car_length", p.car_length);
    p.stagger = IniF(path, "stagger", p.stagger);
    p.officers = IniI(path, "officers", p.officers);
    p.officer_back = IniF(path, "officer_back", p.officer_back);
    p.despawn_behind = IniF(path, "despawn_behind", p.despawn_behind);
    p.despawn_far = IniF(path, "despawn_far", p.despawn_far);
    p.linger = IniF(path, "linger", p.linger);
    p.handover = IniI(path, "handover", p.handover);
    p.handover_range = IniF(path, "handover_range", p.handover_range);
    p.log = IniI(path, "log", p.log);
    bkm::Clamp(p);
    g_p = p;
    GetPrivateProfileStringA("barricade", "models", "Police_Trooper", g_models, sizeof(g_models), path);
    GetPrivateProfileStringA("barricade", "officer_types", "CopA,CopB,CopC,CopD,OfficerMale,FemaleOfficer", g_offTypes, sizeof(g_offTypes), path);
    GetPrivateProfileStringA("barricade", "officer_class", "Enforcer", g_offClass, sizeof(g_offClass), path);
    InterlockedIncrement(&g_iniGen);                                     // the names are resolved again on the game thread
    Log(">>> barricade: [barricade] enable %d, from level %d at %.0f u/s, %.0f..%.0f u ahead, hidden past %.0f u, spacing %.0f, "
        "max %d out, %d car(s) of %s, %d officer(s) (%s %s), handover %d\n", p.enable, p.min_level, p.min_speed, p.ahead_min,
        p.ahead_max, p.hide_dist, p.spacing, p.max_active, p.cars, g_models, p.officers, g_offClass, g_offTypes, p.handover);
}

// ---- the kinds (resolved on the game thread) -------------------------------------------------------------
struct Kind { char name[48]; int model, cls, type, def; };
static Kind g_car[6] = {}, g_off[8] = {};
static int  g_nCar = 0, g_nOff = 0;
static LONG g_kindGen = -1;
static uint32_t g_owner = 0;

static int Split(const char* list, char out[][48], int cap)
{
    int n = 0; const char* s = list;
    while (*s && n < cap)
    {
        while (*s == ' ' || *s == ',' || *s == '\t') ++s;
        int k = 0;
        while (*s && *s != ',' && k < 47) { if (*s != ' ' && *s != '\t') out[n][k++] = *s; ++s; }
        out[n][k] = 0;
        if (k) ++n;
        while (*s && *s != ',') ++s;
    }
    return n;
}

static void Resolve()
{
    const LONG gen = g_iniGen;
    if (gen == g_kindGen) return;
    g_kindGen = gen;
    g_owner = wd::H("lcudrive_barricade");
    char names[8][48];
    g_nCar = 0;
    const int nc = Split(g_models, names, 6);
    for (int i = 0; i < nc; ++i)
    {
        Kind k = {}; strcpy_s(k.name, names[i]);
        k.model = wd::g_modelId ? wd::g_modelId(*reinterpret_cast<void**>(g_base + wd::RVA_MODEL_REG), k.name) : -1;
        if (k.model < 0 || !wd::g_classType || !wd::g_classType(wd::H(k.name), &k.cls, &k.type))
        { Log(">>> barricade: %s is not a vehicle this game knows - left out of [barricade] models\n", k.name); continue; }
        g_car[g_nCar++] = k;
    }
    g_nOff = 0;
    uint8_t* table = *reinterpret_cast<uint8_t**>(g_base + dn::RVA_CHAR_CLASSES);
    const int nCls = *reinterpret_cast<int*>(g_base + dn::RVA_CHAR_CLASS_COUNT);
    const int cls = PtrOk(table) ? Fn<dn::ClassIdxFn>(dn::FN_CLASSIDX)(wd::H(g_offClass), true) : -1;
    if (cls < 0 || cls >= nCls) Log(">>> barricade: the game has no character class %s (%d of %d) - roadblocks without officers\n", g_offClass, cls, nCls);
    else
    {
        void* entry = table + static_cast<size_t>(cls) * 0x40;
        const int no = Split(g_offTypes, names, 8);
        for (int i = 0; i < no; ++i)
        {
            Kind k = {}; strcpy_s(k.name, names[i]);
            k.cls = cls;
            k.type = Fn<dn::TypeIdxFn>(dn::FN_TYPEIDX)(entry, wd::H(k.name));
            k.def = k.type >= 0 ? Fn<dn::DefIdxFn>(dn::FN_DEFIDX)(entry, k.type) : -1;
            if (k.type < 0 || k.def < 0) { Log(">>> barricade: %s is not a %s the game knows - left out\n", k.name, g_offClass); continue; }
            g_off[g_nOff++] = k;
        }
    }
    Log(">>> barricade: %d car model(s), %d officer type(s) usable\n", g_nCar, g_nOff);
}

// ---- state ------------------------------------------------------------------------------------------------
struct PieceSt
{
    bkm::Piece  at;
    int         kind;            // index into g_car / g_off
    bool        made, failed, parked, faced, handed;
    ap::WeakRef ref;             // a car
    uint8_t*    ch;              // an officer...
    void*       def;             // ...his ch+0x650 when made
    wd::SP      watch;
};
struct BlockSt
{
    bool    used;
    int     id, target, n, cars, offs;
    float   c[3], d[2], half;
    PieceSt pc[bkm::kMaxPieces];
    bool    building;
    float   buildT, age, endT, lastD, recedeT;
};
static const int kMaxBlocks = 4;
static BlockSt  g_b[kMaxBlocks] = {};
static float    g_cool = 0.0f, g_planT = 0.0f, g_logT = 0.0f;
static int      g_nextId = 1, g_made = 0, g_removed = 0, g_tried = 0, g_lastWhy = -1, g_lastSpotWhy = -1, g_handed = 0;
static int      g_preKind = -1;          // a preload outstanding: 0 = vehicle model g_preVal, 1 = character def g_preVal
static int      g_preVal = -1;
static bool     g_fault = false;
static volatile bool g_stopReq = false;
static bool     g_released = false;
static void*    g_lastPm = nullptr;
static uint32_t g_rng = 2654435769u;          // (any odd seed)
static double   g_costSum = 0.0, g_costMax = 0.0; static int g_costN = 0;
static uint32_t Rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

static void FreePreload()
{
    if (g_preKind < 0) return;
    void* scm = *reinterpret_cast<void**>(g_base + ap::RVA_SCM);
    if (PtrOk(scm) && g_preVal >= 0 && g_owner) Fn<ap::PreloadFreeFn>(ap::FN_PRELOAD_FREE)(scm, g_preVal, g_owner);
    g_preKind = -1; g_preVal = -1;
}

static void* Car(const PieceSt& s)
{
    if (s.at.officer || !PtrOk(s.ref.ctl) || !PtrOk(s.ref.cell) || s.ref.ctl[1] <= 0) return nullptr;
    void* v = *s.ref.cell;
    return PtrOk(v) ? v : nullptr;
}
static uint8_t* Officer(const PieceSt& s)                     // dino.h Char's test
{
    if (!s.at.officer || !PtrOk(s.ch) || !wd::StillThere(s.watch)) return nullptr;
    if (!(At<uint8_t>(s.ch, 0x320) & 1) || At<void*>(s.ch, 0x650) != s.def) return nullptr;
    return s.ch;
}
static bool CarPos(void* v, float out[3])
{
    void* inst = At<void*>(v, eng::VEH_INSTANCE);
    void* body = PtrOk(inst) ? At<void*>(inst, eng::INST_BODY) : nullptr;
    if (!PtrOk(body)) return false;
    for (int k = 0; k < 3; ++k) out[k] = At<float>(body, eng::BODY_POS + 4 * k);
    return IsFin(out[0]) && IsFin(out[1]) && IsFin(out[2]);
}
static bool ChPos(uint8_t* ch, float out[3])
{
    for (int k = 0; k < 3; ++k) out[k] = At<float>(ch, 0xA8 + 4 * k);
    return IsFin(out[0]) && IsFin(out[1]) && IsFin(out[2]);
}
static void Park(void* v, bool on)
{
    if (uint8_t* ud = VehicleUserData(v)) Fn<ap::ParkFn>(ap::FN_PARK)(ud, on, 0.0f, 0.0f, -1.0f);   // airport.h's call
}
static void DestroyCar(void* v, bool fade)
{
    if (uint8_t* ud = VehicleUserData(v))
    {
        struct { uint32_t a; uint8_t flags; } o = { 0, static_cast<uint8_t>(fade ? 4 : 0) };   // VehicleAction_Destroy (#FadeOut = 4)
        reinterpret_cast<ap::DestroyFn>((*reinterpret_cast<void***>(ud))[13])(ud, &o);
    }
}
static void KillOfficer(uint8_t* ch)                              // dino.h Kill: the script's own Kill for an NPC
{
    Fn<dn::ClearFlagFn>(dn::FN_CLEARFLAG)(ch, dn::FLAG_REMOVING, &dn::kLayer0);
    Fn<dn::KillFn>(dn::FN_KILL)(reinterpret_cast<void*>(g_base + dn::RVA_KILL_LIST), ch, dn::KILL_SCRIPT, nullptr, false);
}
static void ReleaseHold(uint8_t* ch)
{
    if (At<int32_t>(ch, dn::CH_SCRIPT_HOLD) > 0) Fn<dn::ChFn>(dn::FN_SCRIPT_RELEASE)(ch);
}

// One piece goes. inView: a car fades, an officer walks off (the game's Convert To Pedestrian) instead of vanishing.
// A car with a player in it or within 8 u is never removed: it is let go (unparked), ours no longer.
static void DropPiece(PieceSt& s, bool inView, const fl::Pl pl[2])
{
    if (!s.at.officer)
    {
        if (void* v = Car(s))
        {
            float cp[3]; bool byPlayer = false;
            if (CarPos(v, cp)) for (int i = 0; i < 2; ++i) if (pl[i].ok && bkm::Hyp(cp[0] - pl[i].p[0], cp[2] - pl[i].p[2]) < 8.0f) byPlayer = true;
            if (fl::PlayerAtWheel(v) >= 0 || byPlayer) Park(v, false);
            else { DestroyCar(v, inView); ++g_removed; }
        }
        ap::DropRef(s.ref);
    }
    else
    {
        if (uint8_t* ch = Officer(s))
        {
            if (inView) { ReleaseHold(ch); wd::OrderRelease(ch); }
            else KillOfficer(ch);
            ++g_removed;
        }
        wd::Unwatch(&s.watch);
        s.ch = nullptr;
    }
    s.made = false;
}

static void DropBlock(BlockSt& b, bool inView, const fl::Pl pl[2], const char* why)
{
    int cars = 0, offs = 0;
    for (int i = 0; i < b.n; ++i)
    {
        if (b.pc[i].made) (b.pc[i].at.officer ? offs : cars)++;
        DropPiece(b.pc[i], inView, pl);
    }
    if (g_p.log) Log(">>> barricade: roadblock #%d at (%.0f, %.0f) goes (%d car(s), %d officer(s)%s) - %s\n", b.id, b.c[0], b.c[2], cars, offs,
                     inView ? ", faded / walking off: in view" : "", why);
    b = BlockSt{};
}

// Forget without touching anything: the world changed (a level load) - the pointers mean nothing now.
static void ForgetAll(const char* why)
{
    bool any = false;
    for (BlockSt& b : g_b) if (b.used) { any = true; b = BlockSt{}; }
    g_preKind = -1; g_preVal = -1;
    if (any) Log(">>> barricade: %s - the roadblocks are forgotten\n", why);
}

// Everything goes (unhook, a fault, or off).
static void ReleaseAll(const char* why, bool final)
{
    fl::Pl pl[2]; fl::Players(pl);
    for (BlockSt& b : g_b) if (b.used) DropBlock(b, false, pl, why);
    FreePreload();
    if (final) g_released = true;
}

// ---- the cameras: weather.h's views (fl::Cameras); none known -> one behind each driving player ------------
static int Cameras(bkm::Cam* out, int cap, const fl::Pl pl[2])
{
    flm::Cam c[6];
    int n = fl::Cameras(c, 6, pl), k = 0;
    for (int i = 0; i < n && k < cap; ++i) { bkm::Cam& o = out[k++]; for (int j = 0; j < 3; ++j) { o.p[j] = c[i].p[j]; o.f[j] = c[i].f[j]; } }
    if (k) return k;
    for (int i = 0; i < 2 && k < cap; ++i)
    {
        if (!pl[i].ok) continue;
        float hx = pl[i].v[0], hz = pl[i].v[1]; const float l = bkm::Hyp(hx, hz);
        if (l < 0.5f) { hx = 0.0f; hz = 1.0f; } else { hx /= l; hz /= l; }
        bkm::Cam& o = out[k++];
        o.p[0] = pl[i].p[0] - 8.0f * hx; o.p[1] = pl[i].p[1] + 3.0f; o.p[2] = pl[i].p[2] - 8.0f * hz;
        o.f[0] = hx; o.f[1] = 0.0f; o.f[2] = hz;
    }
    return k;
}

static bkm::Driver DriverOf(int i, const fl::Pl pl[2])
{
    bkm::Driver d = {};
    d.here = pl[i].ok;
    if (!d.here) return d;
    d.level = wd::g_pl[i].st.level;
    d.seen = wd::g_pl[i].st.seen;
    const int cls = pl[i].veh ? At<int32_t>(pl[i].veh, 0x340) : 0;     // 1 car, 2 bike, 3 boat, 4 aircraft
    d.driving = pl[i].veh && (cls == 1 || cls == 2);
    d.v[0] = pl[i].v[0]; d.v[1] = pl[i].v[1];
    d.speed = d.driving ? bkm::Hyp(d.v[0], d.v[1]) : 0.0f;
    for (int k = 0; k < 3; ++k) d.p[k] = pl[i].p[k];
    return d;
}

// ---- building: one spawner call, on this spawner's turn --------------------------------------------------
// 0 = made, 1 = again next tick, -1 = failed for good.
static int MakePiece(void* pm, void* lvl, BlockSt& b, PieceSt& s)
{
    alignas(16) float pos[4] = { s.at.p[0], s.at.p[1] + (s.at.officer ? 0.1f : 0.5f), s.at.p[2], 1.0f };
    alignas(16) float fac[4] = { s.at.f[0], 0.0f, s.at.f[1], 0.0f };
    int st = -1;
    if (!s.at.officer)
    {
        const Kind& k = g_car[s.kind];
        ap::WeakRef out = {};
        Fn<ap::SpawnFn>(ap::FN_SPAWN)(pm, &out, lvl, k.cls, k.type, pos, fac, &st, true, g_owner);
        if (st == 0 && PtrOk(out.ctl) && out.ctl[1] > 0)
        {
            s.ref = out; s.made = true; g_preKind = -1; g_preVal = -1;   // a successful spawn gives its preload back itself [P]
            return 0;
        }
        if (PtrOk(out.ctl)) ap::DropRef(out);
        if (st == 1) { g_preKind = 0; g_preVal = k.model; return 1; }
        if (st == 2 || st == 8) return 1;
        if (g_p.log) Log(">>> barricade: #%d: a %s failed (status %d)\n", b.id, k.name, st);
        return -1;
    }
    const Kind& k = g_off[s.kind];
    uint8_t* ch = Fn<dn::SpawnFn>(dn::FN_SPAWN)(pm, lvl, k.cls, k.type, pos, fac, &st, true, false, g_owner);
    if (st == 0 && PtrOk(ch))
    {
        g_preKind = -1; g_preVal = -1;
        if (!wd::Watch(ch, &s.watch)) { KillOfficer(ch); if (g_p.log) Log(">>> barricade: #%d: no watch on a %s - removed again\n", b.id, k.name); return -1; }
        s.ch = ch; s.def = At<void*>(ch, 0x650); s.made = true;
        return 0;
    }
    if (st == 1) { g_preKind = 1; g_preVal = k.def; return 1; }
    if (st == 2 || st == 8) return 1;
    if (g_p.log) Log(">>> barricade: #%d: a %s failed (status %d)\n", b.id, k.name, st);
    return -1;
}

static void Build(void* pm, void* lvl, BlockSt& b, float dt, bool seen, bool stop)
{
    b.buildT += dt;
    int next = -1;
    for (int i = 0; i < b.n; ++i) if (!b.pc[i].made && !b.pc[i].failed) { next = i; break; }
    if (next < 0 || seen || stop || b.buildT > 6.0f)
    {
        b.building = false;
        FreePreload();
        b.cars = b.offs = 0;
        for (int i = 0; i < b.n; ++i) if (b.pc[i].made) (b.pc[i].at.officer ? b.offs : b.cars)++;
        if (g_p.log)
            Log(">>> barricade: roadblock #%d up at (%.1f, %.1f, %.1f), %d car(s) + %d officer(s) of %d piece(s)%s, after %.1f s\n", b.id, b.c[0], b.c[1],
                b.c[2], b.cars, b.offs, b.n, next < 0 ? "" : stop ? " - the chase ended, the rest not made" : seen ? " - its spot came into view, the rest not made" : " - the rest did not stream in",
                b.buildT);
        return;
    }
    if (!spt::Mine(sitem::kTurnBarricade)) return;                     // not this update's spawner
    const int r = MakePiece(pm, lvl, b, b.pc[next]);
    if (r < 0) b.pc[next].failed = true;
    else if (r == 0) ++g_made;
}

// ---- the tick ------------------------------------------------------------------------------------------------
static void Tick(void* pm, float dt, const Config& cfg, bool on)
{
    LARGE_INTEGER t0, t1, fq; QueryPerformanceCounter(&t0);
    if (g_released) return;
    fl::Pl pl[2]; fl::Players(pl);
    if (g_stopReq) { ReleaseAll("lcudrive is letting go", true); return; }
    wd::World w = wd::GetWorld();
    if (!w.ok || pm != w.pm) return;                                   // only the player's world, once a frame
    if (w.pm != g_lastPm) { if (g_lastPm) ForgetAll("a new world"); g_lastPm = w.pm; }
    const bool live = on && cfg.wanted_enable != 0 && g_p.enable;
    bool any = false; for (const BlockSt& b : g_b) any = any || b.used;
    if (!live && !any) return;
    Resolve();

    bkm::Cam cams[6];
    const int nCam = Cameras(cams, 6, pl);
    const bool blocked = wd::MissionRunning() || wd::Foreign(w);
    bkm::Driver dr[2] = { DriverOf(0, pl), DriverOf(1, pl) };

    // ---- the roadblocks out there ----
    for (BlockSt& b : g_b)
    {
        if (!b.used) continue;
        b.age += dt;
        const bool seen = bkm::Seen(cams, nCam, b.c, b.d, b.half, g_p);
        if (b.building)
        {
            // the cars made so far are parked the tick after they were made (airport.h's order), not when all are up
            for (int i = 0; i < b.n; ++i)
                if (b.pc[i].made && !b.pc[i].at.officer && !b.pc[i].parked) if (void* v = Car(b.pc[i])) { Park(v, true); b.pc[i].parked = true; }
            Build(pm, w.lvl, b, dt, seen, !live || blocked);
            if (b.building) continue;
            if (!b.cars) { DropBlock(b, seen, pl, "no car of it was made"); continue; }
        }
        bool ridden = false;
        int alive = 0;
        for (int i = 0; i < b.n; ++i)
        {
            PieceSt& s = b.pc[i];
            if (!s.made) continue;
            float pp[3];
            if (!s.at.officer)
            {
                void* v = Car(s);
                if (!v) { ap::DropRef(s.ref); s.made = false; continue; }               // wrecked / removed by the game
                if (fl::PlayerAtWheel(v) >= 0)
                {
                    Park(v, false); ap::DropRef(s.ref); s.made = false; ridden = true;
                    if (g_p.log) Log(">>> barricade: #%d: a player took one of its police cars - his now\n", b.id);
                    continue;
                }
                if (!s.parked) { Park(v, true); s.parked = true; }
                if (CarPos(v, pp) && pp[1] < s.at.p[1] - 6.0f)
                {
                    if (g_p.log) Log(">>> barricade: #%d: a car fell through (y %.1f, made at %.1f) - removed\n", b.id, pp[1], s.at.p[1]);
                    DropPiece(s, false, pl); continue;
                }
            }
            else
            {
                uint8_t* ch = Officer(s);
                if (!ch) { wd::Unwatch(&s.watch); s.ch = nullptr; s.made = false; continue; }   // beaten, run over, gone
                if (ChPos(ch, pp) && pp[1] < s.at.p[1] - 6.0f)
                {
                    if (g_p.log) Log(">>> barricade: #%d: an officer fell through (y %.1f) - removed\n", b.id, pp[1]);
                    DropPiece(s, false, pl); continue;
                }
                if (!s.faced)
                {
                    uint8_t* you = wd::RawPlayer(b.target);
                    if (!PtrOk(you)) you = wd::RawPlayer(0);
                    if (PtrOk(you)) s.faced = wd::OrderFace(ch, you);
                }
                // a player on foot near him, wanted: he joins wanted mode's officers on foot
                if (g_p.handover && cfg.wanted_officers)
                    for (int k = 0; k < 2; ++k)
                    {
                        if (!dr[k].here || dr[k].driving || pl[k].veh || dr[k].level < 1) continue;
                        if (bkm::Hyp(pp[0] - dr[k].p[0], pp[2] - dr[k].p[2]) > g_p.handover_range) continue;
                        if (wd::AddOfficer(ch, nullptr, false))
                        {
                            ReleaseHold(ch);                                 // his like the officers who leave their cars
                            wd::Unwatch(&s.watch); s.ch = nullptr; s.made = false; s.handed = true; ++g_handed;
                            if (g_p.log) Log(">>> barricade: #%d: an officer joins the officers on foot (P%d on foot %.0f u away)\n", b.id, k + 1,
                                             bkm::Hyp(pp[0] - dr[k].p[0], pp[2] - dr[k].p[2]));
                        }
                        break;
                    }
                if (!s.made) continue;
            }
            ++alive;
        }
        if (!alive && !ridden) { DropBlock(b, seen, pl, "nothing of it is left"); continue; }
        // the verdict
        float dMin = 1e9f;
        for (int k = 0; k < 2; ++k) if (pl[k].ok) dMin = std::fmin(dMin, bkm::Hyp(b.c[0] - pl[k].p[0], b.c[2] - pl[k].p[2]));
        const bkm::Driver& t = dr[b.target & 1];
        const bool chaseOn = live && !blocked && t.here && t.level >= g_p.min_level;
        b.endT = chaseOn ? 0.0f : b.endT + dt;
        b.recedeT = (b.lastD > 0.0f && dMin > b.lastD + 0.01f) ? b.recedeT + dt : 0.0f;
        b.lastD = dMin;
        const uint8_t v = bkm::Judge(g_p, dMin, bkm::Behind(t, b.c), seen, chaseOn, b.endT, ridden, b.recedeT > 2.0f);
        if (v != bkm::kKeep)
            DropBlock(b, v == bkm::kFade, pl, dMin > g_p.despawn_far ? "far from everyone" : !chaseOn ? "the chase is over"
                                             : b.recedeT > 2.0f ? "the driver took another road" : "left behind");
    }

    // ---- a new one ----
    g_cool -= dt;
    g_planT -= dt;
    int active = 0; bool building = false;
    for (const BlockSt& b : g_b) { active += b.used; building = building || (b.used && b.building); }
    if (live && !building && g_planT <= 0.0f && g_nCar > 0)
    {
        g_planT = 0.25f;
        int who = -1, why = bkm::kLevel, whyLv = -1;
        for (int k = 0; k < 2; ++k)
        {
            const int r = bkm::Want(g_p, live, blocked, dr[k], active, g_cool);
            if (r == bkm::kGo) { if (who < 0 || dr[k].level > dr[who].level || (dr[k].level == dr[who].level && k == (wd::g_sus & 1))) who = k; }
            else if (dr[k].here && dr[k].level > whyLv) { whyLv = dr[k].level; why = r; }   // the reason of the most wanted one
        }
        if (who < 0)
        {
            if (why != g_lastWhy && g_p.log && why != bkm::kLevel && why != bkm::kOff)
                Log(">>> barricade: no roadblock now - %s\n", bkm::BlockName(why));
            g_lastWhy = why;
        }
        else
        {
            g_lastWhy = bkm::kGo;
            bkm::Other ob[kMaxBlocks], op[2]; int nOb = 0, nOp = 0;
            for (const BlockSt& b : g_b) if (b.used) { for (int k = 0; k < 3; ++k) ob[nOb].p[k] = b.c[k]; ++nOb; }
            for (int k = 0; k < 2; ++k) if (pl[k].ok) { for (int j = 0; j < 3; ++j) op[nOp].p[j] = pl[k].p[j]; ++nOp; }
            const bkm::Net net = bkm::DefaultNet();
            bkm::Spot s; int sw = -1;
            ++g_tried;
            if (bkm::FindSpot(net, g_p, dr[who], cams, nCam, ob, nOb, op, nOp, s, &sw))
            {
                int slot = -1;
                for (int i = 0; i < kMaxBlocks; ++i) if (!g_b[i].used) { slot = i; break; }
                if (slot >= 0)
                {
                    BlockSt& b = g_b[slot];
                    b = BlockSt{};
                    b.used = true; b.building = true; b.id = g_nextId++; b.target = who;
                    for (int k = 0; k < 3; ++k) b.c[k] = s.p[k];
                    b.d[0] = s.d[0]; b.d[1] = s.d[1]; b.half = s.half;
                    bkm::Piece pcs[bkm::kMaxPieces];
                    const int n = bkm::Layout(g_p, s, pcs);
                    const int carKind = static_cast<int>(Rnd() % static_cast<uint32_t>(g_nCar));
                    for (int i = 0; i < n; ++i)
                    {
                        if (pcs[i].officer && g_nOff <= 0) continue;
                        PieceSt& ps = b.pc[b.n++];
                        ps.at = pcs[i];
                        ps.kind = pcs[i].officer ? static_cast<int>(Rnd() % static_cast<uint32_t>(g_nOff)) : carKind;
                    }
                    g_cool = g_p.cooldown;
                    g_lastSpotWhy = -1;
                    if (g_p.log)
                        Log(">>> barricade: roadblock #%d for P%d (level %d, %.0f u/s): road %d, %.0f u ahead along it (%d junction(s)), "
                            "%.0f u in a straight line, half width %.1f, %d piece(s); %d camera(s)\n", b.id, who + 1, dr[who].level, dr[who].speed,
                            s.road, s.walked, s.hops, bkm::Hyp(s.p[0] - dr[who].p[0], s.p[2] - dr[who].p[2]), s.half, b.n, nCam);
                }
            }
            else if (sw != g_lastSpotWhy)
            {
                g_lastSpotWhy = sw;
                if (g_p.log) Log(">>> barricade: P%d wanted %d at %.0f u/s - no spot: %s\n", who + 1, dr[who].level, dr[who].speed,
                                 sw == 0 ? "no road of the traffic map under him" : sw == 1 ? "the road ends (or only hard turns) ahead"
                                                                                 : "every spot ahead is in view or too near");
            }
        }
    }

    QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&fq);
    const double us = 1e6 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(fq.QuadPart);
    g_costSum += us; ++g_costN; if (us > g_costMax) g_costMax = us;
    g_logT += dt;
    if (g_logT >= 30.0f)
    {
        g_logT = 0.0f;
        int nb = 0, nc = 0, no = 0;
        for (const BlockSt& b : g_b) if (b.used) { ++nb; for (int i = 0; i < b.n; ++i) if (b.pc[i].made) (b.pc[i].at.officer ? no : nc)++; }
        if (g_p.log && (nb || g_made))
            Log("    barricade: %d out (%d cars, %d officers); %d pieces made, %d removed, %d officers handed over, %d placements tried; "
                "tick %.0f us avg, %.0f us max\n", nb, nc, no, g_made, g_removed, g_handed, g_tried, g_costN ? g_costSum / g_costN : 0.0, g_costMax);
        g_costSum = 0.0; g_costN = 0; g_costMax = 0.0;
    }
}

// ---- the fault switch (lcudrive.cpp PMThunk calls this) ---------------------------------------------------
static int Fault(EXCEPTION_POINTERS* ep)
{
    if (!g_fault)
    {
        g_fault = true;
        Log("!!! EXCEPTION 0x%08lX in the roadblock code at %p - no roadblocks for this session ([barricade] enable = 0 keeps them off).\n",
            ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
static void ReleaseGuarded(const char* why)
{
    __try { ReleaseAll(why, true); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_released = true; }
}
static void Run(void* pm, void* info, const Config& cfg, bool on)
{
    if (g_released) return;
    if (g_fault) { ReleaseGuarded("the roadblock code faulted"); return; }
    __try
    {
        float dt = PtrOk(info) ? At<float>(info, 0x18) : 0.0f;
        if (!IsFin(dt) || dt <= 0.0f || dt > 0.25f) dt = 1.0f / 60.0f;
        Tick(pm, dt, cfg, on);
    }
    __except (Fault(GetExceptionInformation())) {}
}

} // namespace bk
