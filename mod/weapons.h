// =============================================================================================
//  weapons.h - [weapons] blasters, a rocket launcher and a bat on foot, players 1 - 4 (Notes 99).
//
//  Kid-friendly LEGO style: a pedestrian who is hit breaks apart into the game's own death puff and drops studs;
//  nobody bleeds. Everything visible is the game's own: its bolts (projectile, muzzle flash, trail, impact,
//  sounds, the props they smash), its character death, its death debris, its stud spawn, the car fireball and
//  the explosion system from [explosions], the throws from [ragdoll].
//
//  The engine facts (all [P] by disassembly, Notes 99 section 2):
//    * fire a bolt: LegoCityBolts (*0x1417EC7B0) vtable slot 43 (0x14086BF60) (bolts, shooterChar, pos4*, mtx*,
//      u8* boltTypeId, 0x800, nullptr) -> bolt*, as _PaintingShootBolt does (0x140847281); the type id from its
//      name by 0x140870CB0 (bolts, u8* out, name); the matrix from the direction by 0x140964850 (mtx*, dir*).
//      Bolt: +0x20 owner, +0x40 type, +0x128 position, +0x168 age, +0x170 lifetime; the engine ends a bolt by
//      age = lifetime (0x14087217D). A bolt never hits its own side (players: each other).
//    * every step of a live bolt: 0x140873F90 (bolts, bolt, from*, to*, f) -> hit, called at 0x140871F7F (and at
//      launch 0x14086F372). Our CallPatch there tests OUR shots against the crowd / players / cars first.
//    * a character's death: the Kill core 0x14079AD00 (ch, 3, attacker, 1, &deathBlock, 0, 0) - exactly what
//      Damage does at 0x14079D474 - into DeathContext (id at 0x14116A9F8).
//    * the death debris: 0x1408E4AD0 (*0x1417EC778, level, u16* id, pos*, vel*, -1, scale, 0, 0), the ids
//      ExplodeOrange_2B / 2C / 3A and Explode3 resolved at boot into .data 0x141190BB0 / BB4 / BB8 / B0C.
//    * studs: 0x1409A44F0 with SpawnStuds' own arguments (0x14010B428), context = level+0xBB0 (if +0xB18).
//  Not proven until played [U]: the bolts' visuals in the open world (the ray gun's own are used there), how a
//  turned pedestrian's death looks, the shoot animations without a held gun mesh.
//
//  Cost: nothing drawn = one compare per PM update and per bolt step. Firing: one bolt per shot (pool cap
//  max_shots), and per step of each of OUR bolts a crowd / car scan along the step.
// =============================================================================================
#pragma once
#include "weapons_model.h"
#include "weapon_items.h"                // [weapons3] the selected weapon as a model in the hand (Notes 111)

namespace wpn {

static const uintptr_t RVA_BOLTS = 0x17EC7B0, FN_BOLTID = 0x870CB0, FN_MTXDIR = 0x964850;
static const int       SLOT_FIRE = 43;                         // LegoCityBolts vtable: 0x14086BF60
static const uintptr_t SITE_MOVE_STEP = 0x871F7F, SITE_MOVE_LAUNCH = 0x86F372, FN_MOVE = 0x873F90;
static const uintptr_t BOLT_OWNER = 0x20, BOLT_TYPE = 0x40, BOLT_POS = 0x128, BOLT_AGE = 0x168, BOLT_LIFE = 0x170;
static const uintptr_t TYPE_SPEED = 0x1C;                      // BoltType +0x1C = "speed" (parser 0x140869050)
static const uintptr_t FN_KILL = 0x79AD00, RVA_CTX_DEATH = 0x116A9F8, RVA_DEATH_G = 0x1C96074;
static const uintptr_t RVA_DEBRIS = 0x17EC778, FN_DEBRIS = 0x8E4AD0, RVA_DEBRIS_SCALE = 0x1A99CDC;
static const uintptr_t RVA_ID_ORANGE_2B = 0x1190BB0, RVA_ID_ORANGE_2C = 0x1190BB4, RVA_ID_ORANGE_3A = 0x1190BB8,
                       RVA_ID_EXPLODE3 = 0x1190B0C;
static const uintptr_t FN_STUDS = 0x9A44F0;
static const uintptr_t LVL_B18 = 0xB18, LVL_CTX = 0xBB0;

typedef uint8_t* (__fastcall* BoltIdFn)(void* bolts, uint8_t* out, const char* name);
typedef void     (__fastcall* MtxDirFn)(float* mtx, const float* dir);
typedef uint8_t* (__fastcall* FireFn)(void* bolts, void* ch, const float* pos4, const float* mtx, const uint8_t* id, uint32_t flags, void* extra);
typedef int      (__fastcall* MoveFn)(void* bolts, uint8_t* bolt, float* from, float* to, float a5);
typedef int      (__fastcall* KillFn)(uint8_t* ch, int reason, void* killer, int a4, const void* block, int a6, int a7);
typedef void     (__fastcall* DebrisFn)(void* mgr, void* level, const uint16_t* id, const float* pos4, const float* vel4,
                                        int a6, float scale, void* a8, void* a9);
typedef void     (__fastcall* StudsFn)(void* ctx, int64_t value, void* a3, void* a4, int a5, const float* pos, void* a7,
                                       float spread, int a9, float a10, float a11, void* a12, int a13, int a14,
                                       uint8_t a15, uint8_t a16, int a17, uint8_t a18);

static CallPatch g_pStep   = { "weapons step", SITE_MOVE_STEP, FN_MOVE, nullptr, 0, false };
static CallPatch g_pLaunch = { "weapons launch", SITE_MOVE_LAUNCH, FN_MOVE, nullptr, 0, false };

static wpnm::Params  g_par[2];
static volatile LONG g_parIdx = 0;
static bool          g_fault = false;
static const char* volatile g_stage = "";
static wpnm::Pool    g_pool = {};
static wpnm::Budget  g_defeats = {};
static wpnm::Tallies g_tally = {};
static uint32_t      g_rs = 0x6C078965u;
static void* volatile g_pm = nullptr;
static void*         g_owner[24] = {};                          // bolt +0x20 at fire time, per pool slot
static float         g_rocketSpeedOrig = -1.0f;                 // the rocket type's own speed (restored at unhook)
static uint8_t*      g_rocketType = nullptr;
static int           g_count[4] = {};                          // shots / swings, for the log
static int           g_said = 0;

static inline const wpnm::Params& P() { return g_par[g_parIdx]; }
static inline double Now() { return GetTickCount64() / 1000.0; }
template <class F> static inline F Fn(uintptr_t rva) { return reinterpret_cast<F>(g_base + rva); }
static inline float Rnd() { g_rs = g_rs * 1664525u + 1013904223u; return ((g_rs >> 8) & 0xFFFFFF) / 16777216.0f; }
static inline bool InImage(const void* p) { const uintptr_t v = reinterpret_cast<uintptr_t>(p); return v >= g_base && v < g_base + eng::kImageSize; }
static inline wpnm::V Pos(uint8_t* p, uintptr_t o) { return wpnm::V{ At<float>(p, o), At<float>(p, o + 4), At<float>(p, o + 8) }; }

// One capped line ("weapons: ...").
static void Say(const char* fmt, ...)
{
    if (!P().log || g_said > 60) return;
    char b[384];
    va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
    Log("weapons: %s%s\n", b, ++g_said > 60 ? " (no more weapon lines this session)" : "");
}

static void FaultOff(const char* part)
{
    g_fault = true;
    char d[192]; bmf::Describe(d, sizeof(d));
    Log("weapons: FAULT in %s (stage: %s): %s - weapons off for the session\n", part, g_stage, d);
}

// ------------------------------------------------------------------------------------------ ini
static void LoadIni(const char* path)
{
    auto F = [&](const char* k, float d) { char b[64]; GetPrivateProfileStringA("weapons", k, "", b, sizeof(b), path);
                                           return b[0] ? static_cast<float>(atof(b)) : d; };
    auto I = [&](const char* k, int d) { return static_cast<int>(GetPrivateProfileIntA("weapons", k, d, path)); };
    wpnm::Params p, d;
    p.enable = I("enable", d.enable);                 p.friendly_fire = I("friendly_fire", d.friendly_fire);
    p.in_missions = I("in_missions", d.in_missions);  p.block_pad = I("block_pad", d.block_pad);
    {   char b[64]; GetPrivateProfileStringA("weapons", "pad_cycle", "DDOWN", b, sizeof(b), path);
        const uint32_t m = pad::Parse(b); p.pad_cycle = m ? m : d.pad_cycle; }
    {   char b[16]; GetPrivateProfileStringA("weapons", "pad_fire", "RT", b, sizeof(b), path);
        p.pad_fire = (_stricmp(b, "LT") == 0) ? 1 : 2; }
    p.trigger = F("trigger", d.trigger);              p.holster_hold = F("holster_hold", d.holster_hold);
    {   char b[8]; GetPrivateProfileStringA("weapons", "key_cycle", "G", b, sizeof(b), path); p.key_cycle = b[0] ? toupper(static_cast<unsigned char>(b[0])) : 0;
        GetPrivateProfileStringA("weapons", "key_fire", "K", b, sizeof(b), path);  p.key_fire = b[0] ? toupper(static_cast<unsigned char>(b[0])) : 0; }
    p.allowed = I("allowed", d.allowed);              p.range = F("range", d.range);
    p.auto_aim_deg = F("auto_aim_deg", d.auto_aim_deg); p.auto_aim_range = F("auto_aim_range", d.auto_aim_range);
    p.muzzle_height = F("muzzle_height", d.muzzle_height); p.muzzle_ahead = F("muzzle_ahead", d.muzzle_ahead);
    p.muzzle_fix = I("muzzle_fix", d.muzzle_fix);     p.target_up = F("target_up", d.target_up);
    p.max_shots = I("max_shots", d.max_shots);        p.max_defeats = I("max_defeats", d.max_defeats);
    p.defeat_window = F("defeat_window", d.defeat_window); p.defeat_mode = I("defeat_mode", d.defeat_mode);
    p.brick_burst = I("brick_burst", d.brick_burst);  p.burst_scale = F("burst_scale", d.burst_scale);
    p.studs = I("studs", d.studs);                    p.stud_spread = F("stud_spread", d.stud_spread);
    p.hit_push = F("hit_push", d.hit_push);           p.defeat_push = F("defeat_push", d.defeat_push);
    p.defeat_lift = F("defeat_lift", d.defeat_lift);  p.bat_push = F("bat_push", d.bat_push);
    p.bat_strong_push = F("bat_strong_push", d.bat_strong_push);
    p.melee_reach = F("melee_reach", d.melee_reach);  p.melee_cone_deg = F("melee_cone_deg", d.melee_cone_deg);
    p.melee_delay = F("melee_delay", d.melee_delay);  p.combo_window = F("combo_window", d.combo_window);
    p.charge_time = F("charge_time", d.charge_time);
    p.rocket_speed = F("rocket_speed", d.rocket_speed); p.rocket_radius = F("rocket_radius", d.rocket_radius);
    p.rocket_break = F("rocket_break", d.rocket_break); p.rocket_shake = F("rocket_shake", d.rocket_shake);
    p.rocket_fire = F("rocket_fire", d.rocket_fire);  p.rocket_shock = I("rocket_shock", d.rocket_shock);
    p.kill_bolt = I("kill_bolt", d.kill_bolt);        p.anims = I("anims", d.anims);
    p.log = I("log", d.log);
    const LONG next = 1 - g_parIdx;
    g_par[next] = wpnm::Sanitize(p);
    InterlockedExchange(&g_parIdx, next);
}

// The bolt type per weapon ([weapons] pistol_bolt ...), read when a shot is fired (names are short and few).
static char g_boltName[wpnm::kWeapons][32] = { "", "legoBolt", "LaserCannon", "paintball_gold", "piranhabolt", "" };
static void LoadBoltNames(const char* path)
{
    static const char* kKey[wpnm::kWeapons] = { nullptr, "pistol_bolt", "rifle_bolt", "stud_bolt", "rocket_bolt", nullptr };
    static const char* kDef[wpnm::kWeapons] = { "", "legoBolt", "LaserCannon", "paintball_gold", "piranhabolt", "" };
    for (int i = 0; i < wpnm::kWeapons; ++i)
        if (kKey[i]) GetPrivateProfileStringA("weapons", kKey[i], kDef[i], g_boltName[i], sizeof(g_boltName[i]), path);
}

// ------------------------------------------------------------------------------------------ the players
struct Player
{
    wpnm::Weapon w; wpnm::Buttons b; wpnm::Combo combo;
    double swingAt; bool swingCharged; bool swingDue;
    bool blockedT;
};
static Player g_pl[4] = {};

static uint8_t* PlayerChar(int i) { return rg::PlayerChar(i); }

// This player's own XInput port: the game's port table first (as sprint.h), else pad.h's guess (players 1 / 2).
static int PortOf(int i)
{
    bool any = false;
    const int d = pad::GamePort(i, any);
    if (any) return d;
    return i < 2 ? pad::PortFor(i) : -1;
}

static bool OurWindow()
{
    HWND h = GetForegroundWindow();
    DWORD pid = 0;
    if (h) GetWindowThreadProcessId(h, &pid);
    return pid == GetCurrentProcessId();
}

static bool OnFootReady(uint8_t* ch)
{
    if (!PtrOk(ch) || !(At<uint8_t>(ch, 0x320) & 1) || !At<uint8_t>(ch, 0x3E0)) return false;
    if (reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(ch)) return false;
    return !rg::InVehicle(ch);
}

static wpnm::V Facing(uint8_t* ch) { return wpnm::FacingFromRowZ(Pos(ch, 0x1E0)); }

static void PlayAnim(uint8_t* ch, const char* const* names, int n)
{
    if (!P().anims) return;
    for (int i = 0; i < n; ++i)
    {
        const int id = reinterpret_cast<wd::AnimIdFn>(g_base + wd::FN_ANIMID)(names[i]);
        if (id > 0 && id < 0xFFFF && wd::HasAnim(ch, id)) { Fn<rg::ForceAnimFn>(rg::FN_FORCEANIM)(ch, id); return; }
    }
}

// ------------------------------------------------------------------------------------------ the crowd
static uint8_t* CrowdMgr()
{
    uint8_t* p1 = wd::RawPlayer(0);
    if (!PtrOk(p1)) p1 = wd::RawPlayer(1);
    void* level = (PtrOk(p1) && wd::g_getLevel) ? wd::g_getLevel(p1 + 0x10) : nullptr;
    uint8_t* mgr = PtrOk(level) ? Fn<wd::KMgrFn>(wd::FN_KMGR)(level) : nullptr;
    return PtrOk(mgr) ? mgr : nullptr;
}

// Every standing crowd pedestrian (not riding / going): f(k, centre) returns false to stop.
template <class F> static void ForCrowd(uint8_t* mgr, F f)
{
    int zones = 0;
    for (uint8_t* z = At<uint8_t*>(mgr, 0xE0); PtrOk(z) && zones < 64; z = At<uint8_t*>(z, 8), ++zones)
    {
        uint8_t* base = At<uint8_t*>(z, 0x38);
        const int stride = At<int32_t>(z, 0x40), n = At<int32_t>(z, 0x44);
        if (!PtrOk(base) || stride < 0x100 || stride > 0x2000 || n <= 0 || n > 4096) continue;
        for (int i = 0; i < n; ++i)
        {
            uint8_t* k = base + static_cast<size_t>(i) * static_cast<size_t>(stride);
            if (At<uint16_t>(k, 0xD2) & 0xD || !PtrOk(At<void*>(k, 0xF8))) continue;
            const wpnm::V c = Pos(k, 0xB0) + wpnm::V{ 0.0f, P().target_up, 0.0f };   // his chest
            if (!IsFin(c.x) || !IsFin(c.y) || !IsFin(c.z)) continue;
            if (!f(k, c)) return;
        }
    }
}

// ------------------------------------------------------------------------------------------ queues (PM update)
struct Defeat { uint8_t* k; wpnm::V dir, at; int player; double t; bool brk; float push; };
static Defeat g_defQ[8] = {};
struct Boom { bool on; wpnm::V c; int player; double t; };
static Boom g_boomQ[4] = {};
struct CarHit { void* veh; wpnm::V dir; int player; uint8_t weapon; double t; };
static CarHit g_carQ[8] = {};
struct Ff { uint8_t* ch; wpnm::V v; int player; };
static Ff g_ffQ[4] = {};
struct Dying { bool used; uint8_t* ch; wd::SP watch; double t; };
static Dying g_dying[8] = {};
static int16_t g_head[8] = {};                                     // the death blocks' heading words (stable memory)

static bool Queued(const uint8_t* k)
{
    for (const Defeat& d : g_defQ) if (d.k == k) return true;
    for (const rg::Hit& h : rg::g_hits) if (h.k == k) return true;
    return false;
}

static bool QueueDefeat(uint8_t* k, wpnm::V dir, wpnm::V at, int player, bool brk, float push)
{
    if (Queued(k)) return true;
    for (Defeat& d : g_defQ) if (!d.k) { d = Defeat{ k, dir, at, player, Now(), brk, push }; return true; }
    return false;
}

static void QueueBoom(wpnm::V c, int player)
{
    for (Boom& b : g_boomQ) if (!b.on) { b = Boom{ true, c, player, Now() }; return; }
}

static void QueueCar(void* veh, wpnm::V dir, int player, uint8_t weapon)
{
    for (CarHit& h : g_carQ) if (!h.veh) { h = CarHit{ veh, dir, player, weapon, Now() }; return; }
}

// ------------------------------------------------------------------------------------------ the bolt step hook
// What our shot's step a..b meets first: a pedestrian (ordinary people only - [ragdoll]'s own list), another
// player (friendly fire), or a car. Read only; the effects are queued for the PM update.
struct Meet { int kind; float t; uint8_t* k; uint8_t* ch; void* veh; int who; };   // kind 0 none, 1 crowd, 2 player, 3 car, 4 absorbed

static Meet Scan(wpnm::V a, wpnm::V b, const wpnm::Shot& s)
{
    Meet m{ 0, 2.0f, nullptr, nullptr, nullptr, -1 };
    const wpnm::Def& d = wpnm::kDefs[s.weapon];
    const wpnm::Params& p = P();
    g_stage = "step: crowd";
    if (uint8_t* mgr = CrowdMgr())
        ForCrowd(mgr, [&](uint8_t* k, wpnm::V c) {
            float t = 0.0f;
            if (wpnm::SegSphere(a, b, c, d.hitRadius, &t) && t < m.t && !rg::CrowdWhyNot(k)) { m.kind = 1; m.t = t; m.k = k; }
            return true;
        });
    // weapons2: someone already thrown ([ragdoll]) or dying from our hit is no longer a crowd pedestrian, so the game's
    // own bolt would Damage him (TakeHit on top of the rigid-body flight: the "flying like crazy" of the first play).
    // Our shot ends on him instead and does nothing more.
    g_stage = "step: thrown / dying";
    auto absorb = [&](uint8_t* ch) {
        if (!PtrOk(ch)) return;
        float t = 0.0f;
        if (wpnm::SegSphere(a, b, Pos(ch, 0xA8) + wpnm::V{ 0.0f, p.target_up, 0.0f }, 0.65f, &t) && t < m.t)
        { m.kind = 4; m.t = t; m.ch = ch; m.k = nullptr; }
    };
    for (const rg::Throw& th : rg::g_th) if (th.used && th.ped) absorb(th.ch);
    for (const Dying& y : g_dying) if (y.used) absorb(y.ch);
    if (p.friendly_fire)
    {
        g_stage = "step: players";
        for (int i = 0; i < 4; ++i)
        {
            if (i == s.player) continue;
            uint8_t* ch = PlayerChar(i);
            if (!OnFootReady(ch)) continue;
            float t = 0.0f;
            if (wpnm::SegSphere(a, b, Pos(ch, 0xA8) + wpnm::V{ 0.0f, P().target_up, 0.0f }, 0.5f, &t) && t < m.t)
            { m.kind = 2; m.t = t; m.ch = ch; m.who = i; m.k = nullptr; }
        }
    }
    g_stage = "step: cars";
    if (void* pm = g_pm)
    {
        uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;
        auto test = [&](void* v) {
            if (!PtrOk(v)) return;
            void* body = bm::BodyOfVeh(v);
            if (!body) return;
            float t0 = 0.0f;
            if (wpnm::SegPointDist2(a, b, Pos(static_cast<uint8_t*>(body), eng::BODY_POS), &t0) > 16.0f) return;   // 4 u: worth the box
            rg::CarInfo c{};
            if (!rg::CarPose(v, c)) return;
            float t = 0.0f;
            const wpnm::V ax{ c.r.x, c.r.y, c.r.z }, ay{ c.u.x, c.u.y, c.u.z }, az{ c.b.x, c.b.y, c.b.z };
            if (wpnm::SegBox(a, b, wpnm::V{ c.pos.x, c.pos.y, c.pos.z }, ax, ay, az, c.hx, c.hy, c.hz, 0.1f, &t) && t < m.t)
            { m.kind = 3; m.t = t; m.veh = v; m.k = nullptr; m.ch = nullptr; }
        };
        for (int i = 0; i < 0x80; ++i)
        {
            uint8_t* cell = At<uint8_t*>(slots, i * 16), *ctl = At<uint8_t*>(slots, i * 16 + 8);
            if (PtrOk(cell) && PtrOk(ctl) && At<int32_t>(ctl, 4) != 0) test(At<void*>(cell, 0));
        }
        if (p.friendly_fire)
        {
            void* own = s.player == 0 ? ::PlayerVehicle() : s.player == 1 ? ::Player2Vehicle() : nullptr;
            void* other[2] = { ::PlayerVehicle(), ::Player2Vehicle() };
            for (void* v : other) if (v && v != own) test(v);
        }
    }
    return m;
}

static int StepBody(void* bolts, uint8_t* bolt, float* from, float* to, float a5, bool* skip)
{
    (void)bolts; (void)a5;
    *skip = false;
    const double now = Now();
    wpnm::Shot* s = wpnm::PoolFind(g_pool, bolt, now);
    if (!s) return 0;
    const int slot = static_cast<int>(s - g_pool.s);
    if (At<void*>(bolt, BOLT_OWNER) != g_owner[slot]) { s->bolt = nullptr; return 0; }   // a reused bolt object: not ours
    if (s->spent)
    {
        if (P().kill_bolt) At<float>(bolt, BOLT_AGE) = At<float>(bolt, BOLT_LIFE);
        return 0;
    }
    const wpnm::V a{ from[0], from[1], from[2] }, b{ to[0], to[1], to[2] };
    if (!IsFin(a.x) || !IsFin(b.x)) return 0;
    const Meet m = Scan(a, b, *s);
    if (!m.kind) { s->last = b; return 0; }
    g_stage = "step: hit";
    const wpnm::V at = a + (b - a) * m.t, dir = wpnm::Norm(b - a, wpnm::V{ 0, 0, -1 });
    const wpnm::Def& d = wpnm::kDefs[s->weapon];
    s->spent = true; s->last = at;
    if (d.kind == wpnm::kRocket) QueueBoom(at, s->player);
    else if (m.kind == 1)
    {
        const int n = wpnm::TallyHit(g_tally, m.k, now);
        QueueDefeat(m.k, dir, at, s->player, n >= d.breakHits, P().hit_push);
    }
    else if (m.kind == 2) { for (Ff& f : g_ffQ) if (!f.ch) { f = Ff{ m.ch, dir, s->player }; break; } }
    else if (m.kind == 3) QueueCar(m.veh, dir, s->player, s->weapon);
    if (P().kill_bolt) At<float>(bolt, BOLT_AGE) = At<float>(bolt, BOLT_LIFE);
    // a person: the game's own move does not run this step, so the stock bolt reaction (the ray gun's freeze) never
    // meets him; a car: the game's own hit runs too (its impact fx, the wanted vehicle note)
    *skip = m.kind == 1 || m.kind == 2 || m.kind == 4;
    return 0;
}

static int __fastcall Hook_Move(void* bolts, uint8_t* bolt, float* from, float* to, float a5)
{
    const MoveFn orig = Fn<MoveFn>(FN_MOVE);
    if (g_fault || !P().enable || wpnm::PoolLive(g_pool, Now()) == 0) return orig(bolts, bolt, from, to, a5);
    bool skip = false;
    const char* volatile stage = g_stage;
    __try { StepBody(bolts, bolt, from, to, a5, &skip); }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the bolt step"); skip = false; }
    g_stage = stage;
    if (skip) return 0;
    const int r = orig(bolts, bolt, from, to, a5);
    if (r && !g_fault)
    {
        __try
        {   // our rocket met a wall, a character or a vehicle in the game's own test: it goes off where it stopped
            wpnm::Shot* s = wpnm::PoolFind(g_pool, bolt, Now());
            if (s && !s->spent && At<void*>(bolt, BOLT_OWNER) == g_owner[s - g_pool.s])
            {
                s->spent = true;
                const wpnm::V at{ to[0], to[1], to[2] };
                s->last = at;
                if (wpnm::kDefs[s->weapon].kind == wpnm::kRocket && IsFin(at.x)) QueueBoom(at, s->player);
            }
        }
        __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the bolt hit"); }
    }
    return r;
}

// ------------------------------------------------------------------------------------------ firing
static uint8_t* Bolts() { uint8_t* b = *reinterpret_cast<uint8_t**>(g_base + RVA_BOLTS); return PtrOk(b) ? b : nullptr; }

static bool BoltId(const char* name, uint8_t* id)
{
    uint8_t* bolts = Bolts();
    if (!bolts || !name || !name[0]) return false;
    *id = 0xFE;
    Fn<BoltIdFn>(FN_BOLTID)(bolts, id, name);
    return static_cast<int8_t>(*id) >= 0 && static_cast<int8_t>(*id) < At<int8_t>(bolts, 0xE1);
}

static uint8_t* BoltType(uint8_t id)
{
    uint8_t* bolts = Bolts();
    uint8_t* rows = bolts ? At<uint8_t*>(bolts, 0xE8) : nullptr;
    if (!PtrOk(rows)) return nullptr;
    uint8_t* t = At<uint8_t*>(rows, static_cast<uintptr_t>(id) * 16 + 8);
    return PtrOk(t) && t != At<uint8_t*>(bolts, 0xF0) ? t : nullptr;
}

// The rocket's speed: written on its bolt type while weapons are on (restored at unhook / when off).
static void RocketSpeed(bool on)
{
    if (on && P().rocket_speed > 0.0f)
    {
        uint8_t id = 0;
        if (!g_rocketType && BoltId(g_boltName[wpnm::wRocket], &id))
        {
            g_rocketType = BoltType(id);
            if (g_rocketType) g_rocketSpeedOrig = At<float>(g_rocketType, TYPE_SPEED);
        }
        if (g_rocketType && g_rocketSpeedOrig > 0.0f && g_rocketSpeedOrig < 500.0f) At<float>(g_rocketType, TYPE_SPEED) = P().rocket_speed;
    }
    else if (g_rocketType && g_rocketSpeedOrig > 0.0f) At<float>(g_rocketType, TYPE_SPEED) = g_rocketSpeedOrig;
}

// Pick a target in the aim cone: crowd people and cars (any car), nearest angle wins. Returns false = straight on.
static bool AutoAim(int player, wpnm::V muzzle, wpnm::V fwd, wpnm::V* to)
{
    const wpnm::Params& p = P();
    if (p.auto_aim_deg <= 0.0f) return false;
    float best = 1e9f; bool have = false;
    if (uint8_t* mgr = CrowdMgr())
        ForCrowd(mgr, [&](uint8_t*, wpnm::V c) {
            const float s = wpnm::AimScore(fwd, c - muzzle, p.auto_aim_deg, p.auto_aim_range);
            if (s >= 0.0f && s < best) { best = s; *to = c - muzzle; have = true; }
            return true;
        });
    if (void* pm = g_pm)
    {
        uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;
        for (int i = 0; i < 0x80; ++i)
        {
            uint8_t* cell = At<uint8_t*>(slots, i * 16), *ctl = At<uint8_t*>(slots, i * 16 + 8);
            if (!PtrOk(cell) || !PtrOk(ctl) || At<int32_t>(ctl, 4) == 0) continue;
            void* body = bm::BodyOfVeh(At<void*>(cell, 0));
            if (!body) continue;
            const wpnm::V c = Pos(static_cast<uint8_t*>(body), eng::BODY_POS);
            const float s = wpnm::AimScore(fwd, c - muzzle, p.auto_aim_deg, p.auto_aim_range);
            if (s >= 0.0f && s + 2.0f < best) { best = s + 2.0f; *to = c - muzzle; have = true; }   // people first
        }
    }
    (void)player;
    return have;
}

static void Fire(int i, uint8_t* ch, wpnm::Weapon w)
{
    const wpnm::Params& p = P();
    uint8_t* bolts = Bolts();
    uint8_t id = 0;
    if (!bolts || !BoltId(g_boltName[w], &id))
    {
        Say("player %d's %s: no bolt type \"%s\" in this game - no shot", i + 1, wpnm::kDefs[w].name, g_boltName[w]);
        return;
    }
    const double now = Now();
    if (wpnm::PoolLive(g_pool, now) >= p.max_shots) return;          // the pool is full: the trigger waits
    g_stage = "fire: aim";
    const wpnm::V fwd = Facing(ch);
    uint8_t* phys = At<uint8_t*>(ch, rg::CH_PHYS);
    const float capC = PtrOk(phys) ? -At<float>(phys, rg::PH_FEET) : -1.0f;   // the capsule centre above the feet ([ragdoll]'s pivot)
    wpnm::V muzzle = wpnm::Muzzle(Pos(ch, 0xA8), capC, fwd, p);
    { float hm[3]; if (wpi::Muzzle(i, ch, static_cast<int>(w), now, hm)) muzzle = wpnm::V{ hm[0], hm[1], hm[2] }; }   // [weapons3] the barrel of the model in the hand
    wpnm::V to{ 0, 0, 0 };
    const bool aimed = AutoAim(i, muzzle, fwd, &to);
    const wpnm::V dir = wpnm::AimDir(fwd, aimed, to);
    alignas(16) float m[16] = {};
    const float d3[4] = { dir.x, dir.y, dir.z, 0.0f };
    Fn<MtxDirFn>(FN_MTXDIR)(m, d3);
    alignas(16) const float pos[4] = { muzzle.x + dir.x * 0.01f, muzzle.y + dir.y * 0.01f, muzzle.z + dir.z * 0.01f, 1.0f };
    void** vt = At<void**>(bolts, 0);
    const FireFn fire = PtrOk(vt) ? reinterpret_cast<FireFn>(vt[SLOT_FIRE]) : nullptr;
    if (!InImage(reinterpret_cast<const void*>(fire))) { Say("the bolt system's fire slot is not in the game image - no shot"); return; }
    g_stage = "fire: the game's bolt";
    uint8_t* bolt = fire(bolts, ch, pos, m, &id, 0x800, nullptr);
    if (!PtrOk(bolt)) { Say("player %d's %s: the game made no bolt", i + 1, wpnm::kDefs[w].name); return; }
    {   // weapons2: in play the bolt left ~2 ft over the shooter (the game's own launch point, not ours) - put it
        // where we fired it from; the next step starts from +0x128 (lea r8, [rdi+0x128] at 0x140871F6C)
        const wpnm::V got = Pos(bolt, BOLT_POS), off = got - wpnm::V{ pos[0], pos[1], pos[2] };
        static int s_said = 0;
        const bool move = p.muzzle_fix && wpnm::Len(off) > 0.2f;
        if (s_said < 6)
        {
            ++s_said;
            Say("player %d's bolt started %.2f / %.2f / %.2f u from the muzzle (muzzle %.2f u above the feet)%s",
                i + 1, off.x, off.y, off.z, pos[1] - At<float>(ch, 0xAC), move ? " - moved to the muzzle" : "");
        }
        if (move) { At<float>(bolt, BOLT_POS) = pos[0]; At<float>(bolt, BOLT_POS + 4) = pos[1]; At<float>(bolt, BOLT_POS + 8) = pos[2]; }
    }
    float life = At<float>(bolt, BOLT_LIFE);
    if (!(life > 0.05f && life < 60.0f)) life = 3.0f;
    wpnm::Shot* s = wpnm::PoolAdd(g_pool, bolt, now, life, i, w, muzzle, p.max_shots);
    if (s) g_owner[s - g_pool.s] = At<void*>(bolt, BOLT_OWNER);
    ++g_count[i];
    if (g_count[i] <= 3) Say("player %d fires the %s (bolt %s, %.1f s life%s)", i + 1, wpnm::kDefs[w].name, g_boltName[w], life, aimed ? ", auto-aimed" : "");
    static const char* const kGun[] = { "splatgun_shoot", "GrappleGun_shoot" };
    static const char* const kRocket[] = { "pigcannon_shoot", "soaker_shoot", "splatgun_shoot" };
    g_stage = "fire: anim";
    if (w == wpnm::wRocket) PlayAnim(ch, kRocket, 3); else PlayAnim(ch, kGun, 2);
}

// ------------------------------------------------------------------------------------------ effects
static void* LevelOf(uint8_t* ch) { return (PtrOk(ch) && wd::g_getLevel) ? wd::g_getLevel(ch + 0x10) : nullptr; }
static void* AnyLevel()
{
    for (int i = 0; i < 4; ++i) if (void* l = LevelOf(PlayerChar(i))) if (PtrOk(l)) return l;
    return nullptr;
}

// The game's death debris (the puff a minifig breaks apart in) at c, a little outward along dir.
static void BrickBurst(wpnm::V c, wpnm::V dir, float scale)
{
    if (!P().brick_burst) return;
    void* mgr = *reinterpret_cast<void**>(g_base + RVA_DEBRIS);
    void* level = AnyLevel();
    if (!PtrOk(mgr) || !PtrOk(level)) return;
    const float s0 = At<float>(reinterpret_cast<void*>(g_base), RVA_DEBRIS_SCALE);
    const float s = (s0 > 0.05f && s0 < 10.0f ? s0 : 1.0f) * scale * P().burst_scale;
    alignas(16) const float pos[4] = { c.x, c.y, c.z, 1.0f };
    alignas(16) const float vel[4] = { dir.x * 1.5f, 1.5f, dir.z * 1.5f, 0.0f };
    for (uintptr_t rva : { RVA_ID_ORANGE_2B, RVA_ID_EXPLODE3 })
    {
        const uint16_t* id = reinterpret_cast<const uint16_t*>(g_base + rva);
        if (static_cast<int16_t>(*id) < 0) continue;                  // not resolved (the engine skips these too)
        Fn<DebrisFn>(FN_DEBRIS)(mgr, level, id, pos, vel, -1, s, nullptr, nullptr);
    }
}

// Studs where someone broke apart: SpawnStuds' own call (0x14010B428), the level's context.
static void Studs(wpnm::V c)
{
    const int v = P().studs;
    if (v <= 0) return;
    uint8_t* level = static_cast<uint8_t*>(AnyLevel());
    void* ctx = (PtrOk(level) && At<void*>(level, LVL_B18)) ? At<void*>(level, LVL_CTX) : nullptr;
    if (!PtrOk(ctx)) return;
    const float pos[4] = { c.x, c.y + 0.15f, c.z, 1.0f };
    Fn<StudsFn>(FN_STUDS)(ctx, v, nullptr, nullptr, 0, pos, nullptr, P().stud_spread, -1, 1.0f, 2.0e6f, nullptr, 0, 0, 0, 0, 1000, 0);
}

// A pedestrian hit: knocked back (a ragdoll throw through [ragdoll]'s own queue) or broken apart.
static void DoDefeat(const Defeat& d)
{
    const wpnm::Params& p = P();
    const double now = Now();
    if (rgm::Room(rg::g_budget, now, rg::P()) <= 0) return;           // [ragdoll]'s conversion budget is full: the shot just passes
    if (!d.brk || p.max_defeats <= 0 || wpnm::Room(g_defeats, now, p.max_defeats, p.defeat_window) <= 0)
    {   // a knock-back: [ragdoll] turns him, throws him, he gets up and walks on
        const wpnm::V v = wpnm::KnockVel(d.dir, d.push);
        if (wpnm::Len(v) <= 0.0f) return;
        const wpnm::V c = d.at - d.dir;
        for (rg::Hit& h : rg::g_hits)
            if (!h.k) { h = rg::Hit{ d.k, { v.x, v.y, v.z }, 0, now, true, rg::CarInfo{}, { c.x, c.y, c.z } }; break; }
        return;
    }
    g_stage = "defeat: turn";
    wd::SP watch{};
    const char* no = nullptr;
    uint8_t* ch = rg::Turn(d.k, &watch, &no);
    if (!ch) { Say("a pedestrian not broken apart: %s", no ? no : "?"); return; }
    wpnm::Note(g_defeats, now, p.defeat_window);
    const wpnm::V at = Pos(ch, 0xA8) + wpnm::V{ 0.0f, 0.6f, 0.0f };
    g_stage = "defeat: bricks / studs";
    BrickBurst(at, d.dir, 1.0f);
    Studs(Pos(ch, 0xA8));
    if (d.player >= 0 && d.player < 2) { __try { wd::OnCrowdShot(d.player); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    Fn<wd::ClearFlagFn>(wd::FN_CLEARFLAG)(ch, rg::FLAG_TAKENODAMAGE, &wd::kFlagLayer0);
    if (p.defeat_mode)
    {
        g_stage = "defeat: the game's death";
        int slot = -1;
        for (int i = 0; i < 8; ++i) if (!g_dying[i].used) { slot = i; break; }
        if (slot >= 0)
        {
            uint8_t* shooter = PlayerChar(d.player);
            const wpnm::V from = PtrOk(shooter) ? Pos(shooter, 0xA8) : at - d.dir;
            g_head[slot] = wpnm::HeadingU16(at.x - from.x, at.z - from.z);
            const float g = At<float>(reinterpret_cast<void*>(g_base), RVA_DEATH_G);
            const wpnm::DeathBlock blk = wpnm::MakeDeathBlock(&g_head[slot], g);
            Fn<KillFn>(FN_KILL)(ch, 3, PtrOk(shooter) ? shooter : nullptr, 1, &blk, 0, 0);
            const bool dying = wd::IsIn(ch, RVA_CTX_DEATH) || reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(ch);
            if (dying)
            {
                const wpnm::V pop = wpnm::DefeatVel(d.dir, p);
                alignas(16) const float v4[4] = { pop.x, pop.y, pop.z, 0.0f };
                Fn<rg::SetVelFn>(rg::FN_SETVEL)(ch, v4);                    // weapons2: a small pop in place, not a launch
                g_dying[slot] = Dying{ true, ch, watch, now };
                Say("a pedestrian broke apart (the game's death) - player %d", d.player + 1);
                return;
            }
            Say("the game's death refused a turned pedestrian - thrown instead");
        }
    }
    g_stage = "defeat: thrown";
    const wpnm::V v = wpnm::KnockVel(d.dir, p.defeat_push);                  // the fallback: a small throw, he gets up
    Fn<rg::SetFlagFn>(rg::FN_SETFLAG)(ch, rg::FLAG_TAKENODAMAGE, true, &wd::kFlagLayer0);
    const char* noL = nullptr;
    const float c[3] = { at.x - d.dir.x, at.y, at.z - d.dir.z };
    if (rg::Launch(ch, rgm::V3{ v.x, v.y, v.z }, true, false, &watch, "weapon", &noL, nullptr, c)) return;
    Fn<wd::ClearFlagFn>(wd::FN_CLEARFLAG)(ch, rg::FLAG_TAKENODAMAGE, &wd::kFlagLayer0);
    wd::OrderRelease(ch); wd::Unwatch(&watch);
}

// The dying: the game's death runs; if one is still standing 8 s on, he walks back into the crowd.
static void StepDying()
{
    const double now = Now();
    for (Dying& y : g_dying)
    {
        if (!y.used) continue;
        if (!wd::StillThere(y.watch)) { wd::Unwatch(&y.watch); y = Dying{}; continue; }
        if (now - y.t < 3.0)
        {   // weapons2: whatever the death adds, he breaks apart where he stood (his physics velocity capped)
            uint8_t* phys = At<uint8_t*>(y.ch, rg::CH_PHYS);
            if (PtrOk(phys))
            {
                const wpnm::V v0 = Pos(phys, rg::PH_VEL), v = wpnm::CapDying(v0, P());
                if (wpnm::Len(v0 - v) > 0.01f)
                {
                    At<float>(phys, rg::PH_VEL) = v.x; At<float>(phys, rg::PH_VEL + 4) = v.y; At<float>(phys, rg::PH_VEL + 8) = v.z;
                    static int s_cap = 0;
                    if (s_cap < 4 && wpnm::Len(v0) > 4.0f) { ++s_cap; Say("a dying pedestrian moved at %.1f u/s (%.1f up) - capped", wpnm::Len(v0), v0.y); }
                }
            }
        }
        if (now - y.t < 8.0) continue;
        if (!reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(y.ch) && !wd::IsIn(y.ch, RVA_CTX_DEATH))
        {
            Say("a broken-apart pedestrian still stands after 8 s - back to the crowd");
            wd::OrderRelease(y.ch);
        }
        wd::Unwatch(&y.watch);
        y = Dying{};
    }
}

static bool CarDamageable(void* veh, uint8_t* ud, bool player)
{
    if (player && !P().friendly_fire) return false;
    if (!*reinterpret_cast<const uint8_t*>(g_base + bm::RVA_DAMAGE_ON)) return false;
    if (At<uint8_t>(ud, bm::UD_STAGE) != 0 || (At<uint8_t>(veh, eng::VEH_FLAGS7) & 0x20)) return false;
    uint8_t* hp = At<uint8_t*>(ud, bm::UD_HEALTH);
    if (!PtrOk(hp) || At<int32_t>(hp, bm::HP_CUR) < 1) return false;
    void** hvt = At<void**>(hp, 0);
    const bm::IsInvulnFn inv = PtrOk(hvt) ? reinterpret_cast<bm::IsInvulnFn>(hvt[bm::HP_SLOT_ISINVULN]) : nullptr;
    return InImage(reinterpret_cast<const void*>(inv)) && !inv(hp, 0, nullptr);
}

// A car hit by a shot or a swing: pushed along it, and every Nth hit one point of the game's own damage (the
// last point lights the game's own fuse: [explosions] takes it from there).
static void DoCar(const CarHit& h)
{
    void* pm = g_pm;
    if (!rg::CarLive(pm, h.veh)) return;
    uint8_t* ud = VehicleUserData(h.veh);
    void* body = bm::BodyOfVeh(h.veh);
    if (!ud || !body) return;
    const wpnm::Def& d = wpnm::kDefs[h.weapon];
    const bool player = bm::IsPlayerCar(h.veh, ud);
    const float k = player ? 0.5f : 1.0f;
    At<float>(body, eng::BODY_LINVEL + 0) += h.dir.x * d.carPush * k;
    At<float>(body, eng::BODY_LINVEL + 4) += 0.6f * k;
    At<float>(body, eng::BODY_LINVEL + 8) += h.dir.z * d.carPush * k;
    if (d.carHitsPerDamage <= 0) return;
    const int n = wpnm::TallyHit(g_tally, h.veh, Now(), 6.0f);
    if (n % d.carHitsPerDamage != 0 || !CarDamageable(h.veh, ud, player)) return;
    void** vt = At<void**>(ud, 0);
    const bm::TakeDamageFn take = PtrOk(vt) ? reinterpret_cast<bm::TakeDamageFn>(vt[bm::UD_SLOT_TAKEDAMAGE]) : nullptr;
    if (!InImage(reinterpret_cast<const void*>(take))) return;
    take(ud, 1, 1.0f, false, true);
    if (At<uint8_t>(h.veh, eng::VEH_FLAGS7) & 0x20)
    {
        Say("player %d's %s set a car going", h.player + 1, d.name);
        if (h.player >= 0 && h.player < 2) { __try { wd::OnPropShot(h.player); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    }
}

// A player hit by another (friendly_fire = 1): knocked down through [ragdoll], nothing more.
static void DoFriendly(const Ff& f)
{
    const wpnm::V v = wpnm::KnockVel(f.v, P().hit_push);
    if (!rg::Throwable(f.ch, false)) return;
    const char* no = nullptr;
    rg::Launch(f.ch, rgm::V3{ v.x, v.y, v.z }, false, true, nullptr, "friendly fire", &no);
}

static void CamShake(wpnm::V c, float amp)
{
    if (amp <= 0.0f) return;
    void* mgr = bm::CamMgr();
    if (!mgr) return;
    void* done[4] = {};
    for (int i = 0; i < 4; ++i)
    {
        uint8_t* ch = PlayerChar(i);
        if (!PtrOk(ch)) continue;
        const float a = bmm::ShakeAt(wpnm::Len(Pos(ch, 0xA8) - c), amp, 30.0f);
        if (a <= 0.0f) continue;
        void* cam = Fn<bm::CharCamFn>(bm::FN_CHARCAM)(mgr, ch);
        bool seen = false;
        for (void* x : done) seen |= x == cam;
        if (!PtrOk(cam) || seen) continue;
        done[i] = cam;
        Fn<bm::CamShakeFn>(bm::FN_CAMSHAKE)(cam, a, 0.8f, 1.6f, 0, 1.0f);
    }
}

// The rocket's explosion at c: the car fireball and boom (when a car's fx player is near to borrow), the death
// debris, the camera shake, the game's explosion system (props, loose bodies), people broken apart / thrown,
// cars set off / shoved. Players: never, unless friendly_fire (then knocked down).
static void DoBoom(const Boom& b)
{
    const wpnm::Params& p = P();
    void* pm = g_pm;
    g_stage = "rocket: fireball";
    bm::Near nb[24];
    const int n = bm::Gather(pm, &b.c.x, 40.0f, nullptr, nb, 24);
    int nearest = -1;
    for (int i = 0; i < n; ++i) if (nearest < 0 || nb[i].d < nb[nearest].d) nearest = i;
    void* fxp = nearest >= 0 ? At<void*>(nb[nearest].veh, bm::VEH_FXP) : nullptr;
    uint8_t* ref = reinterpret_cast<uint8_t*>(g_base + bm::RVA_REF_GRND);
    const float c4[4] = { b.c.x, b.c.y, b.c.z, 1.0f };
    bool fire = false;
    if (p.rocket_fire > 0.0f && PtrOk(fxp) && (At<uint8_t>(ref, 0x55) & 1))
    {
        Fn<bm::PlayFxFn>(bm::FN_PLAYFX)(fxp, nb[nearest].ud, ref, c4, -1, p.rocket_fire, nullptr, nullptr);
        void* world = At<void*>(fxp, bm::FXP_LEVEL);
        const uint16_t idG = At<uint16_t>(reinterpret_cast<void*>(g_base), bm::RVA_SND_GROUND);
        void* sm = *reinterpret_cast<void**>(g_base + bm::RVA_SNDMGR);
        if (PtrOk(sm) && PtrOk(world) && idG != 0xFFFF) Fn<bm::PlaySndFn>(bm::FN_PLAYSND)(sm, world, idG, c4, nullptr, 1.0f, 1.0f, 0, 0);
        fire = true;
    }
    g_stage = "rocket: debris / shake";
    BrickBurst(b.c, wpnm::V{ 0, 1, 0 }, 1.6f);
    CamShake(b.c, p.rocket_shake);
    bool playerNear = false;
    for (int i = 0; i < 4; ++i) { uint8_t* ch = PlayerChar(i); if (PtrOk(ch) && wpnm::Len(Pos(ch, 0xA8) - b.c) < p.rocket_radius) playerNear = true; }
    bool shock = false;
    if (p.rocket_shock && (!playerNear || p.friendly_fire))
    {
        g_stage = "rocket: game shock";
        uint8_t* lvl = static_cast<uint8_t*>(AnyLevel());
        uint8_t* ctx = PtrOk(lvl) && At<void*>(lvl, LVL_B18) ? At<uint8_t*>(lvl, LVL_CTX) : nullptr;
        uint8_t* w = PtrOk(ctx) ? At<uint8_t*>(ctx, bm::CTX_188) : nullptr;
        void* sys = *reinterpret_cast<void**>(g_base + bm::RVA_EXPLSYS);
        if (PtrOk(w) && (At<uint8_t>(w, 0xB68) & 2) && PtrOk(sys))
        {
            Fn<bm::QueueExplFn>(bm::FN_QUEUEEXPL)(sys, ctx, c4, p.rocket_radius * 0.6f, 1.0f, nullptr,
                                                  reinterpret_cast<const uint16_t*>(g_base + bm::RVA_DMGTYPE), 0x17u, -1, nullptr);
            shock = true;
        }
    }
    g_stage = "rocket: people";
    int broke = 0, thrown = 0;
    if (uint8_t* mgr = CrowdMgr())
        ForCrowd(mgr, [&](uint8_t* k, wpnm::V c) {
            const wpnm::V off = c - b.c;
            const int e = wpnm::RocketEffect(wpnm::Len(off), p);
            if (!e || rg::CrowdWhyNot(k) || Queued(k)) return true;
            const wpnm::V dir = wpnm::Norm(wpnm::V{ off.x, 0.0f, off.z }, wpnm::V{ 1, 0, 0 });
            if (e == 2) { if (QueueDefeat(k, dir, c, b.player, true, 0.0f)) ++broke; }
            else if (rgm::Room(rg::g_budget, Now(), rg::P()) > thrown)
            {
                const wpnm::V v = wpnm::RocketThrow(off, p);
                for (rg::Hit& h : rg::g_hits)
                    if (!h.k) { h = rg::Hit{ k, { v.x, v.y, v.z }, 0, Now(), true, rg::CarInfo{}, { b.c.x, b.c.y, b.c.z } }; ++thrown; break; }
            }
            return broke + thrown < 12;
        });
    if (p.friendly_fire)
        for (int i = 0; i < 4; ++i)
        {
            uint8_t* ch = PlayerChar(i);
            if (!OnFootReady(ch)) continue;
            const wpnm::V off = Pos(ch, 0xA8) - b.c;
            if (wpnm::Len(off) < p.rocket_radius) for (Ff& f : g_ffQ) if (!f.ch) { f = Ff{ ch, wpnm::Norm(off, wpnm::V{ 1, 0, 0 }), b.player }; break; }
        }
    g_stage = "rocket: cars";
    int set = 0, shoved = 0;
    for (int i = 0; i < n; ++i)
    {
        const int e = wpnm::RocketEffect(nb[i].d, p);
        if (!e) continue;
        if (e == 2 && !nb[i].player && bm::Catch(nb[i], 0.25f + 0.1f * nb[i].d))
        {
            ++set;
            if (b.player >= 0 && b.player < 2) { __try { wd::OnPropShot(b.player); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
            continue;
        }
        const bmm::V3 dv = bmm::Shove(nb[i].dx, nb[i].dy, nb[i].dz, p.rocket_radius, 9.0f, 3.0f);
        const float k = nb[i].player ? (p.friendly_fire ? 0.6f : 0.25f) : 1.0f;
        At<float>(nb[i].body, eng::BODY_LINVEL + 0) += dv.x * k;
        At<float>(nb[i].body, eng::BODY_LINVEL + 4) += dv.y * k;
        At<float>(nb[i].body, eng::BODY_LINVEL + 8) += dv.z * k;
        ++shoved;
    }
    Say("rocket (player %d) at (%.1f %.1f %.1f): fireball %s, game shock %s, %d broken apart, %d thrown, %d car(s) set off, %d shoved",
        b.player + 1, b.c.x, b.c.y, b.c.z, fire ? "yes" : "no (no car near to lend its fx player)", shock ? "yes" : "no",
        broke, thrown, set, shoved);
}

// ------------------------------------------------------------------------------------------ melee
static void Swing(int i, uint8_t* ch, bool charged)
{
    static const char* const kSwing[3][3] = {
        { "combo_prop_pickaxe_1", "Prop_Punch_Right", "punch_right" },
        { "combo_prop_pickaxe_2", "Prop_Punch_Left", "punch_right_to_left" },
        { "combo_prop_pickaxe_3", "Prop_Punch_Run", "punch_left_to_right" } };
    PlayAnim(ch, kSwing[(g_pl[i].combo.n) % 3], 3);
    g_pl[i].swingDue = true; g_pl[i].swingAt = Now() + P().melee_delay; g_pl[i].swingCharged = charged;
    ++g_count[i];
}

static void SwingHit(int i, uint8_t* ch)
{
    const wpnm::Params& p = P();
    const wpnm::V me = Pos(ch, 0xA8), fwd = Facing(ch);
    const double now = Now();
    int people = 0;
    bool brk = false;
    if (uint8_t* mgr = CrowdMgr())
        ForCrowd(mgr, [&](uint8_t* k, wpnm::V c) {
            const wpnm::V to = c - wpnm::V{ 0.0f, p.target_up, 0.0f } - me;
            if (!wpnm::InSwing(fwd, to, p.melee_reach, p.melee_cone_deg) || rg::CrowdWhyNot(k) || Queued(k)) return true;
            if (people == 0) brk = wpnm::ComboHit(g_pl[i].combo, now, g_pl[i].swingCharged, wpnm::kDefs[wpnm::wBat].breakHits, p);
            const wpnm::V dir = wpnm::Norm(wpnm::V{ to.x, 0.0f, to.z }, fwd);
            QueueDefeat(k, dir, c, i, brk, g_pl[i].swingCharged ? p.bat_strong_push : p.bat_push);
            return ++people < 2;
        });
    if (p.friendly_fire)
        for (int j = 0; j < 4; ++j)
        {
            uint8_t* o = PlayerChar(j);
            if (j == i || !OnFootReady(o)) continue;
            const wpnm::V to = Pos(o, 0xA8) - me;
            if (wpnm::InSwing(fwd, to, p.melee_reach, p.melee_cone_deg))
                for (Ff& f : g_ffQ) if (!f.ch) { f = Ff{ o, wpnm::Norm(wpnm::V{ to.x, 0, to.z }, fwd), i }; break; }
        }
    bm::Near nb[8];
    const float c[3] = { me.x + fwd.x * 1.2f, me.y + 0.6f, me.z + fwd.z * 1.2f };
    const int n = bm::Gather(g_pm, c, p.melee_reach + 1.5f, nullptr, nb, 8);
    for (int k = 0; k < n; ++k) QueueCar(nb[k].veh, fwd, i, wpnm::wBat);
    if (g_count[i] <= 4) Say("player %d swings the bat%s: %d pedestrian(s)%s, %d car(s)", i + 1, g_pl[i].swingCharged ? " (charged)" : "",
                             people, brk ? " - broken apart" : "", n);
}

// ------------------------------------------------------------------------------------------ the PM update
static void InputFor(int i, uint8_t* ch, bool focus, double now)
{
    const wpnm::Params& p = P();
    Player& pl = g_pl[i];
    bool cycle = false, fire = false;
    const int port = PortOf(i);
    XINPUT_STATE st{};
    if (port >= 0 && pad::g_getState && pad::g_getState(static_cast<DWORD>(port), &st) == ERROR_SUCCESS)
    {
        cycle = (st.Gamepad.wButtons & p.pad_cycle) == p.pad_cycle;
        const BYTE t = p.pad_fire == 1 ? st.Gamepad.bLeftTrigger : st.Gamepad.bRightTrigger;
        fire = t >= static_cast<BYTE>(p.trigger * 255.0f);
    }
    if (i == 0 && focus && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000))
    {
        if (p.key_cycle) cycle |= (GetAsyncKeyState(p.key_cycle) & 0x8000) != 0;
        if (p.key_fire) fire |= (GetAsyncKeyState(p.key_fire) & 0x8000) != 0;
    }
    const wpnm::Press pr = wpnm::ButtonStep(pl.b, cycle, fire, now, pl.w, p);
    if (pr.holster && pl.w != wpnm::wNone) { pl.w = wpnm::wNone; Say("player %d puts the weapon away", i + 1); }
    if (pr.next)
    {
        pl.w = wpnm::NextWeapon(pl.w, p.allowed);
        pl.combo = wpnm::Combo{};
        Say("player %d: %s", i + 1, wpnm::kDefs[pl.w].name);
        static const char* const kOut[] = { "GrappleGun_Out", "splatgun_out" };
        if (pl.w != wpnm::wNone && pl.w != wpnm::wBat) PlayAnim(ch, kOut, 2);
    }
    // the cycle button (and the trigger while firing) hidden from the game on foot, the way the radio hides its D-pad
    if (p.block_pad)
    {
        uint8_t* gp = chute::Pad(ch);
        uint32_t bits = wpnm::GameDpadBits(p.pad_cycle);
        if (fire && pl.w != wpnm::wNone) bits |= 0x280;                 // RB | RT in the game's mask [I]
        if (PtrOk(gp) && bits)
        {
            At<uint32_t>(gp, 0x08) |= bits;
            At<uint32_t>(gp, 0x0C) &= ~bits; At<uint32_t>(gp, 0x10) &= ~bits; At<uint32_t>(gp, 0x14) &= ~bits;
        }
    }
    if (!pr.fire || pl.w == wpnm::wNone) return;
    const wpnm::Def& d = wpnm::kDefs[pl.w];
    if (d.kind == wpnm::kMelee) Swing(i, ch, pr.charged);
    else Fire(i, ch, pl.w);
}

static void TickBody(void* pm)
{
    const wpnm::Params& p = P();
    const double now = Now();
    const bool blocked = !p.enable || (!p.in_missions && wd::MissionRunning());
    RocketSpeed(!blocked);
    g_stage = "queues";
    for (Defeat& d : g_defQ) if (d.k) { const Defeat x = d; d = Defeat{}; if (now - x.t < 0.5) DoDefeat(x); }
    for (Boom& b : g_boomQ) if (b.on) { const Boom x = b; b = Boom{}; DoBoom(x); }
    for (CarHit& h : g_carQ) if (h.veh) { const CarHit x = h; h = CarHit{}; if (now - x.t < 0.5) DoCar(x); }
    for (Ff& f : g_ffQ) if (f.ch) { const Ff x = f; f = Ff{}; if (PtrOk(x.ch)) DoFriendly(x); }
    g_stage = "dying";
    StepDying();
    if (blocked) for (int i = 0; i < 4; ++i) { uint8_t* c0 = PlayerChar(i); if (PtrOk(c0)) wpi::Sync(i, c0, 0, now); }   // [weapons3] no weapons now: the models out of the hands
    if (blocked) { for (Player& pl : g_pl) { pl.w = wpnm::wNone; pl.swingDue = false; } return; }
    const bool focus = OurWindow();
    for (int i = 0; i < 4; ++i)
    {
        uint8_t* ch = PlayerChar(i);
        g_stage = "player input";
        if (!OnFootReady(ch)) { g_pl[i].swingDue = false; g_pl[i].b.fire = false; continue; }
        InputFor(i, ch, focus, now);
        wpi::Sync(i, ch, static_cast<int>(g_pl[i].w), now);              // [weapons3] the weapon's model into / out of the hand
        if (g_pl[i].swingDue && now >= g_pl[i].swingAt) { g_pl[i].swingDue = false; g_stage = "swing hit"; SwingHit(i, ch); }
    }
    (void)pm;
}

static void Tick(void* pm)
{
    if (PtrOk(pm)) g_pm = pm;
    if (g_fault) return;
    __try { TickBody(pm); }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the PM update"); }
    g_stage = "";
}

// ------------------------------------------------------------------------------------------ install
static void Init(uintptr_t base, const char* iniPath)
{
    LoadIni(iniPath);
    LoadBoltNames(iniPath);
    wpi::Init(base, iniPath);                                        // [weapons3] the item calls, checked against the game's bytes
    g_pStep.replacement = reinterpret_cast<void*>(&Hook_Move);
    g_pLaunch.replacement = reinterpret_cast<void*>(&Hook_Move);
    const bool a = ApplyPatch(base, g_pStep), b = ApplyPatch(base, g_pLaunch);
    if (!a) g_fault = true;                                          // no step hook: no weapons (they would hit nothing of ours)
    Log("weapons: [weapons] %s, friendly_fire %d, defeat_mode %d; patches step %s, launch %s; bolts %s / %s / %s / %s\n",
        P().enable ? "on" : "off", P().friendly_fire, P().defeat_mode, a ? "ok" : "NO (weapons off)", b ? "ok" : "NO",
        g_boltName[1], g_boltName[2], g_boltName[3], g_boltName[4]);
}

static void Reload(const char* iniPath) { LoadIni(iniPath); LoadBoltNames(iniPath); wpi::LoadIni(iniPath); }   // [weapons3]

static void Uninstall(uintptr_t base)
{
    __try { RocketSpeed(false); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    RemovePatch(base, g_pStep);
    RemovePatch(base, g_pLaunch);
}

} // namespace wpn
