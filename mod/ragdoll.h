// =============================================================================================
//  ragdoll.h - [ragdoll] people thrown by cars and blasts, tumbling, landing, getting up (Notes 90 section 5).
//
//  The engine has no free ragdoll for minifigures [P]: DynoRagDoll / RagDollState are animation-authored
//  (a RagDoll trigger inside an anim), the Lego PhysicsLaunch context is registered with a handler that
//  only returns 1 and nothing enters it, ThrownContext belongs to a grab-throw (it reads the thrower), and
//  the crowd's run-over reaction is an animation (anim set 0x10, 2 s, slide zeroed). So the throw is made
//  of the game's own character states, the way the jetpack / parachute code already moves people:
//    launch   ChangeContext(Jumping) 0x14066FCB0, SetVel 0x140670030 (clears the on-ground bit), a knock-over
//             hit anim (Knockdown_Flikflak / flipover / spin / Rollover, the first the character's set has)
//             through ForceAnim 0x14066E6A0, and a heading spin (0x14066F720) while in the air;
//    land     the city Knockdown context with a duration (city data +0x29C, the lying pose 0xF9) - the stock
//             lying + get-up; a player gets up sooner with JUMP (stock);
//    always   a watchdog: a throw that overstays is stood up (ForceDefault), at 12 s at the latest.
//  Crowd pedestrians (krawlies) hit by a car or near a blast are turned into characters for the throw (the
//  car-jack's turn 0x1406A3F60, as life / the officers do), kept from damage (flag 0x39), and let go after the
//  get-up ("Convert To Pedestrian"). Players 1 and 2 here; players 3 / 4 through g_guest (four1).
//  Never: a character flagged invulnerable (0x59: mod spawns, scripted moments) unless it is our own turned
//  pedestrian, anyone dead / in a vehicle / not standing in Default, anything during a story mission (default).
//
//  physics = 1 (Notes 90 section 7): the flight is a rigid body (ragdoll_phys.h), three places per frame, all in
//  the character's own update (MechCharacter slot 65 -> tail 0x14049FCF0) [P static]:
//    the sweep  0x14049F5B5 `call 0x140AB7A00` (lcudrive's Hook_CharSweep, shared with ptero.h): our velocity
//               into phys+0xF0 right before the swept move (the world's collision), the shortfall read after;
//    the pose   0x14049F65C `call 0x1404A1010` (obj = ch+0x10, after the sweep and after 0x140AB7870 copied the
//               capsule's position into the translation row obj+0x1E0): our rows obj+0x1B0..0x1D0 (= ch+0x1C0)
//               and a translation that turns the box about its centre, then the stock copy to the render
//               instance (0x14049FF30 -> anim instance +0x1C0) - so the model tumbles end over end;
//    the limbs  0x14046C2CF `call 0x140470710` (the anim instance [obj+0x60] = ch+0x70, pose = inst+0x100, right
//               after the joint modifiers 0x14046FA30 and the engine's own ragdoll step 0x140470710): our hinge
//               angles on the hips / shoulders / neck, written with the game's own SetLocal 0x140ACF290.
//  The hand-back puts the rows upright (heading from the body) and starts the stock knockdown / get-up.
// =============================================================================================
#pragma once
#include "ragdoll_phys.h"
#include "boom_model.h"              // bmm::FaultRec / FormatFault (pure)

// ------------------------------------------------------------------------------------------ fault capture
// Shared by boom.h and this file: the SEH filter records what was caught, the handler says it.
namespace bmf {
static bmm::FaultRec g_last = {};
static int Capture(EXCEPTION_POINTERS* ep)
{
    g_last = bmm::FaultRec{};
    if (ep && ep->ExceptionRecord)
    {
        const EXCEPTION_RECORD* r = ep->ExceptionRecord;
        g_last.code = r->ExceptionCode;
        g_last.addr = reinterpret_cast<uint64_t>(r->ExceptionAddress);
        if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
        {
            g_last.av = true;
            g_last.avKind = static_cast<int>(r->ExceptionInformation[0]);
            g_last.avAddr = r->ExceptionInformation[1];
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
static void Describe(char* out, size_t n)
{
    HMODULE self = nullptr;
    uint64_t dllBase = 0, dllSize = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&Capture), &self) && self)
    {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(self);
        const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(b + reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew);
        dllBase = reinterpret_cast<uint64_t>(self); dllSize = nt->OptionalHeader.SizeOfImage;
    }
    bmm::FormatFault(out, n, g_last, g_base, eng::kImageSize, dllBase, dllSize);
}
} // namespace bmf

namespace rg {

static const uintptr_t SITE_KRAWLIE_KNOCK = 0x0ACC1C, FN_KCTXSWAP = 0x6A3990, FN_KKNOCK = 0x0AC5B0;
static const uintptr_t RVA_KHIT_ANGLE = 0x116BD84;                 // u32: the hit heading + flags the knock-back ctor reads
static const uintptr_t FN_SETVEL = 0x670030, FN_FORCEANIM = 0x66E6A0, FN_HEADING = 0x66F720, FN_ONGROUND = 0x66BD20;
static const uintptr_t FN_TESTFLAG = 0x66B8E0, FN_SETFLAG = 0x66F6C0;
static const uintptr_t ID_JUMPING = 0x116AD34, ID_FALLING = 0x116AD80, ID_SWIMMING = 0x116ACFC;
static const uintptr_t ID_TAKEHIT = 0x117DB74, ID_TAKEHIT_CITY = 0x100E5B8;   // the hit reaction a blast / punch starts (Notes 32 2.2)
static const int FLAG_TAKENODAMAGE = 0x39;
static const char* const kTumble[] = { "Knockdown_Flikflak", "Knockdown_flipover", "Knockdown_spin", "Knockdown_Rollover" };

typedef void (__fastcall* KSwapFn)(uint8_t* k, uintptr_t creator);
typedef void (__fastcall* SetVelFn)(uint8_t* ch, const float* v4);
typedef void (__fastcall* ForceAnimFn)(uint8_t* ch, int id);
typedef void (__fastcall* HeadingFn)(uint8_t* ch, uint16_t h, bool apply);
typedef bool (__fastcall* ChBoolFn)(uint8_t* ch);
typedef bool (__fastcall* TestFlagFn)(uint8_t* ch, int id);
typedef void (__fastcall* SetFlagFn)(uint8_t* ch, int id, bool on, const int* layer);
typedef void (__fastcall* SetCtxFn)(uint8_t* ch, int id, int a, int b, int c);

static CallPatch g_pKnock = { "ragdoll crowd", SITE_KRAWLIE_KNOCK, FN_KCTXSWAP, nullptr, 0, false };
static rgm::Params   g_par[2];
static volatile LONG g_parIdx = 0;
static bool          g_fault = false;
static rgm::Budget   g_budget = {};
static uint32_t      g_rs = 0x2545F491u;
static int           g_anim[4] = { -2, -2, -2, -2 };
static uint32_t      g_thrown = 0;
// players 3 / 4 (four1): the main session points this at its guests once four1 is merged; nullptr = none
static uint8_t* (*g_guest)(int i) = nullptr;
static const char* volatile g_stage = "";                           // what the PM update was doing (the fault line says it)
static rgm::Diag     g_diag = { 0, 12 };                             // refusals / take-overs said, the first 12 of the session

// One capped diagnostic line ("ragdoll: ..."), only with [ragdoll] log on.
static void Say(const char* fmt, ...)
{
    if (!g_par[g_parIdx].log) return;
    const rgm::DiagSay s = rgm::DiagTake(g_diag);
    if (s == rgm::kSilent) return;
    char b[384];
    va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
    Log("ragdoll: %s%s\n", b, s == rgm::kSayLast ? " (no more of these lines this session)" : "");
}

static void FaultOff(const char* part)
{
    g_fault = true;
    char d[192]; bmf::Describe(d, sizeof(d));
    Log("ragdoll: FAULT in %s (stage: %s): %s - stock reactions for the session\n", part, g_stage, d);
}

static inline const rgm::Params& P() { return g_par[g_parIdx]; }
static inline double Now() { return GetTickCount64() / 1000.0; }
template <class F> static inline F Fn(uintptr_t rva) { return reinterpret_cast<F>(g_base + rva); }
static inline float Rnd() { g_rs = g_rs * 1664525u + 1013904223u; return ((g_rs >> 8) & 0xFFFFFF) / 16777216.0f; }

// ---- physics = 1: the rigid-body flight (see the top) ---------------------------------------------
static const uintptr_t SITE_POSE_PROP = 0x49F65C, FN_POSE_PROP = 0x4A1010;   // after the sweep: rows -> render
static const uintptr_t SITE_LIMBS = 0x46C2CF, FN_LIMBS_ORIG = 0x470710;      // after the joint modifiers / engine ragdoll
static const uintptr_t FN_SETJOINT = 0xACF290;                               // (pose, joint, const quat+pos*)
static const uintptr_t CH_ROWS = 0x1C0, CH_YAW = 0x218, CH_PHYS = 0x210, CH_GRAV = 0x200, CH_ANIM = 0x70;
static const uintptr_t PH_POS = 0x90, PH_VEL = 0xF0, PH_FLAGS = 0x100, PH_GROUND = 0x158, PH_FEET = 0x13C;   // feet y = pos y + [+0x13C] (0x140AB7870)
static const uint32_t  PH_STICK = 0x4, PH_WALK = 0x8;   // 0x8 + a ground body: the move follows the ground (0x140AB7AC8 -> 0x140AB8960)
typedef void (__fastcall* PropFn)(uint8_t* obj, bool a, bool b);
typedef void (__fastcall* LimbsOrigFn)(uint8_t* inst, float dt, uint8_t* pose);
typedef void (__fastcall* SetJointFn)(uint8_t* pose, uint8_t joint, const float* qp);
static CallPatch g_pProp  = { "ragdoll pose", SITE_POSE_PROP, FN_POSE_PROP, nullptr, 0, false };
static CallPatch g_pLimbs = { "ragdoll limbs", SITE_LIMBS, FN_LIMBS_ORIG, nullptr, 0, false };
static volatile bool g_sweepHooked = false;      // lcudrive's Hook_CharSweep is in (it calls SweepPre / SweepPost)
static volatile bool g_physFault = false;        // a fault in the physics hooks: the anim throw for the session
static void* volatile g_physOf[rgm::kMaxThrows] = {};          // per throw slot: its phys object (the sweep hook's match), else null
static uint8_t* volatile g_objOf[rgm::kMaxThrows] = {};        // ch+0x10 (the pose hook's match)
static uint8_t* volatile g_animOf[rgm::kMaxThrows] = {};       // [ch+0x70] (the limbs hook's match)
static volatile LONG g_nPhys = 0;
static bool g_jointsLogged = false;

static uint32_t g_leaps = 0, g_cRigid = 0, g_cAnim = 0;                 // the minute line's counters
struct CarInfo { bool on; void* veh; rgp::V pos, r, u, b, vel; float hx, hy, hz; bool fromWheels; };   // pos = the box's centre
struct Throw
{
    bool used; rgm::Phase ph; uint8_t* ch; wd::SP watch; bool ped, player, knocked;
    double t0, tp; float down; int spinSign; float spin; uint16_t head;
    double tAnim; int animIdx;                                       // the tumble: last forced knock-over anim (kTumble index)
    // physics = 1
    bool phys; rgp::Body body; rgp::Limbs limbs; rgp::PP pp; float rowScale; uint32_t phFlags0;
    rgp::V pre, vP; bool wrote; int sweeps, poses, limbWrites; double tCtx; uint8_t mode;
    void* car; uint8_t* skel; int8_t joint[rgp::kLimbs]; bool jointsDone;
    float topY, startY;
    uint8_t lie; double tLie, tFlat; bool idleLocked; bool driftSaid;   // people: our own lying / get-up (never Knockdown)
    int ghosts;                                                          // steps moved without the engine's collision (off the car)
    bool ext;                                                            // another system's character (spots.h's people): own watch, handed back standing
};
static Throw g_th[rgm::kMaxThrows] = {};
struct Hit { uint8_t* k; float v[3]; uint32_t angle; double t; bool blast; CarInfo car; float c[3]; };
static Hit g_hits[rgm::kMaxThrows] = {};
static double g_cool[4] = { 0, 0, 0, 0 };
struct Pend { bool on; float v[3]; double due; float c[3]; double deadline; bool own; };   // own = in / bailing from the blown car
static Pend g_pend[4] = {};                                          // a blast's player throws, after the game's own hit reaction

// ---- spots.h's people (the villages, 2026-11-30, Notes 51 §10) --------------------------------------------
//  Thrown by cars and blasts as the players are (no turn: they are characters already), lying / getting up as a
//  pedestrian does, then handed back standing - spots.h gives them no orders meanwhile (sp::g_heldElsewhere =
//  Managed) and walks them back to their point after. Each throw holds its own watch (spots may remove him).
//  Gated by [ragdoll] pedestrians.
static double g_coolX[spm::kMaxPeople] = {};
struct PendX { bool on; uint8_t* ch; wd::SP w; float v[3]; double due, deadline; float c[3]; };
static PendX g_pendX[4] = {};
static uint8_t* SpotChar(int i) { return i >= 0 && i < spm::kMaxPeople ? sp::Char(sp::g_slot[i]) : nullptr; }

static void LoadIni(const char* path)
{
    auto F = [&](const char* k, float d) { char b[64]; GetPrivateProfileStringA("ragdoll", k, "", b, sizeof(b), path);
                                           return b[0] ? static_cast<float>(atof(b)) : d; };
    auto I = [&](const char* k, int d) { return static_cast<int>(GetPrivateProfileIntA("ragdoll", k, d, path)); };
    rgm::Params p, d;
    p.enable = I("enable", d.enable);           p.strength = F("strength", d.strength);
    p.car_hits = I("car_hits", d.car_hits);     p.blasts = I("blasts", d.blasts);
    p.pedestrians = I("pedestrians", d.pedestrians); p.players = I("players", d.players);
    p.min_speed = F("min_speed", d.min_speed);  p.transfer = F("transfer", d.transfer);
    p.lift = F("lift", d.lift);                 p.lift_per = F("lift_per", d.lift_per);
    p.full_speed = F("full_speed", d.full_speed);
    p.blast_speed = F("blast_speed", d.blast_speed); p.blast_lift = F("blast_lift", d.blast_lift);
    p.blast_radius = F("blast_radius", d.blast_radius); p.max_speed = F("max_speed", d.max_speed);
    p.player_boost = F("player_boost", d.player_boost); p.player_min = F("player_min", d.player_min);
    p.tumble_every = F("tumble_every", d.tumble_every);
    p.spin = F("spin", d.spin);                 p.down_npc = F("down_npc", d.down_npc);
    p.down_player = F("down_player", d.down_player); p.car_box = F("car_box", d.car_box);
    p.max_active = I("max_active", d.max_active); p.max_converts = I("max_converts", d.max_converts);
    p.convert_window = F("convert_window", d.convert_window); p.cooldown = F("cooldown", d.cooldown);
    p.in_missions = I("in_missions", d.in_missions); p.log = I("log", d.log);
    p.physics = I("physics", d.physics);         p.gravity = F("gravity", d.gravity);
    p.drag = F("drag", d.drag);                 p.ang_drag = F("ang_drag", d.ang_drag);
    p.restitution = F("restitution", d.restitution); p.friction = F("friction", d.friction);
    p.wall_restitution = F("wall_restitution", d.wall_restitution);
    p.car_restitution = F("car_restitution", d.car_restitution); p.car_friction = F("car_friction", d.car_friction);
    p.body_width = F("body_width", d.body_width); p.body_height = F("body_height", d.body_height); p.body_depth = F("body_depth", d.body_depth);
    p.spin_k = F("spin_k", d.spin_k);           p.roll_damp = F("roll_damp", d.roll_damp);
    p.rest_speed = F("rest_speed", d.rest_speed); p.rest_spin = F("rest_spin", d.rest_spin);
    p.max_air = F("max_air", d.max_air);        p.max_air_player = F("max_air_player", d.max_air_player);
    p.hold = F("hold", d.hold);                 p.hold_player = F("hold_player", d.hold_player);
    p.carry = F("carry", d.carry);              p.side_k = F("side_k", d.side_k);
    p.vault = I("vault", d.vault);              p.vault_min = F("vault_min", d.vault_min); p.vault_max = F("vault_max", d.vault_max);
    p.vault_along = F("vault_along", d.vault_along); p.vault_chance = F("vault_chance", d.vault_chance);
    p.bumper_dy = F("bumper_dy", d.bumper_dy);
    p.limbs = I("limbs", d.limbs);              p.limb_damp = F("limb_damp", d.limb_damp); p.limb_gain = F("limb_gain", d.limb_gain);
    p.leg_fwd = F("leg_fwd", d.leg_fwd);        p.leg_back = F("leg_back", d.leg_back); p.head_max = F("head_max", d.head_max);
    p.limb_order = I("limb_order", d.limb_order); p.limb_sign = I("limb_sign", d.limb_sign); p.lie_yaw = F("lie_yaw", d.lie_yaw);
    p.max_up = F("max_up", d.max_up); p.arc_min = F("arc_min", d.arc_min); p.arc_max = F("arc_max", d.arc_max);
    p.getup_time = F("getup_time", d.getup_time); p.max_deflect = F("max_deflect", d.max_deflect); p.car_height = F("car_height", d.car_height);
    p.dodge_gate = I("dodge_gate", d.dodge_gate); p.dodge_view_deg = F("dodge_view_deg", d.dodge_view_deg);
    p.dodge_chance = F("dodge_chance", d.dodge_chance); p.dodge_distance_scale = F("dodge_distance_scale", d.dodge_distance_scale);
    p.heap_min_mb = I("heap_min_mb", d.heap_min_mb); p.heap_soft_mb = I("heap_soft_mb", d.heap_soft_mb);
    p.heap_tight_peds = I("heap_tight_peds", d.heap_tight_peds); p.avoid_reserve = I("avoid_reserve", d.avoid_reserve);
    p.turn_fail = I("turn_fail", d.turn_fail);
    p.max_turned = I("max_turned", d.max_turned); p.walk_max = F("walk_max", d.walk_max);
    p.overflow = I("overflow", d.overflow); p.overflow_yaw = F("overflow_yaw", d.overflow_yaw); p.busy_at = I("busy_at", d.busy_at);
    p.sweep_hits = I("sweep_hits", d.sweep_hits); p.ghost_time = F("ghost_time", d.ghost_time);
    p.recheck = F("recheck", d.recheck); p.leap_slide = I("leap_slide", d.leap_slide);
    const LONG next = 1 - g_parIdx;
    g_par[next] = rgm::Sanitize(p);
    InterlockedExchange(&g_parIdx, next);
}

// ------------------------------------------------------------------------------------------ checks
static bool Blocked() { const rgm::Params& p = P(); return !rgm::On(p) || g_fault || (!p.in_missions && wd::MissionRunning()); }

static int Active() { int n = 0; for (const Throw& t : g_th) n += t.used; return n; }
static bool Managed(uint8_t* ch) { for (const Throw& t : g_th) if (t.used && t.ch == ch) return true; return false; }

static bool InVehicle(uint8_t* ch)
{
    void** h = At<void**>(ch, eng::MC_VEHREF);
    uint8_t* blk = At<uint8_t*>(ch, eng::MC_VEHBLK);
    return PtrOk(h) && PtrOk(blk) && At<int32_t>(blk, 4) != 0 && PtrOk(*h);
}

static bool InTakeHit(uint8_t* ch) { return wd::IsIn(ch, ID_TAKEHIT) || wd::IsIn(ch, ID_TAKEHIT_CITY); }

// Standing on foot in Default (or in the hit reaction, for a blast), alive, in the world, not flagged
// invulnerable (unless ours), not already thrown.
static bool Throwable(uint8_t* ch, bool ours, bool hitOk = false)
{
    if (!PtrOk(ch) || !(At<uint8_t>(ch, 0x320) & 1) || !At<uint8_t>(ch, 0x3E0)) return false;
    if (reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(ch)) return false;
    if (!ours && Fn<TestFlagFn>(FN_TESTFLAG)(ch, wd::FLAG_INVULNERABLE)) return false;
    if (InVehicle(ch) || Managed(ch)) return false;
    if (!PtrOk(At<void*>(ch, 0x210)) || !PtrOk(At<void*>(ch, 0x640))) return false;
    return wd::IsIn(ch, wd::CTX_DEFAULT) || (hitOk && InTakeHit(ch));
}

// Which of the knock-over anims this character's set has.
static void AnimsOf(uint8_t* ch, bool has[4])
{
    for (int i = 0; i < 4; ++i)
    {
        if (g_anim[i] == -2) { const int id = reinterpret_cast<wd::AnimIdFn>(g_base + wd::FN_ANIMID)(kTumble[i]); g_anim[i] = id > 0 && id < 0xFFFF ? id : -1; }
        has[i] = g_anim[i] > 0 && wd::HasAnim(ch, g_anim[i]);
    }
}

// Force the next knock-over anim of the tumble (kTumble index, -1 = none it has); returns the anim id or -1.
static int Tumble(Throw& t)
{
    bool has[4]; AnimsOf(t.ch, has);
    const int j = rgm::NextTumble(t.animIdx, has);
    t.tAnim = Now();
    if (j < 0) return -1;
    Fn<ForceAnimFn>(FN_FORCEANIM)(t.ch, g_anim[j]);
    t.animIdx = j; t.tAnim = Now();
    return g_anim[j];
}

// ------------------------------------------------------------------------------------------ the throw
// ------------------------------------------------------------------------------------------ physics: the hooks' lists
static void Unregister(int i)
{
    if (i < 0 || i >= rgm::kMaxThrows) return;
    if (g_physOf[i]) InterlockedDecrement(&g_nPhys);
    g_physOf[i] = nullptr; g_objOf[i] = nullptr; g_animOf[i] = nullptr;
}
static void UnregisterAll() { for (int i = 0; i < rgm::kMaxThrows; ++i) Unregister(i); g_nPhys = 0; }
static int SlotOf(const Throw* t) { return static_cast<int>(t - g_th); }

// The car's pose now (its rigid body and instance rows), or false if it is gone / not simulated.
static bool CarPose(void* v, CarInfo& c)
{
    if (!PtrOk(v) || At<int32_t>(v, eng::VEH_SIMLOD) != 1) return false;
    uint8_t* inst = At<uint8_t*>(v, eng::VEH_INSTANCE);
    uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
    if (!PtrOk(body)) return false;
    auto vec = [](uint8_t* b, uintptr_t o) { return rgp::V{ At<float>(b, o), At<float>(b, o + 4), At<float>(b, o + 8) }; };
    c.veh = v; c.vel = vec(body, eng::BODY_LINVEL);
    c.r = rgp::Norm(vec(inst, eng::INST_ROW0), rgp::V{ 1, 0, 0 }); c.u = rgp::Norm(vec(inst, eng::INST_ROW1), rgp::V{ 0, 1, 0 });
    c.b = rgp::Norm(vec(inst, eng::INST_ROW2), rgp::V{ 0, 0, 1 });
    // the real box: the footprint of its wheels (rest positions +0xC0 in model space, radii +0x1A4), placed by the
    // instance matrix (origin inst+0x90); a car with no readable wheels gets a small default box
    rgp::V rest[16]; float rad[16]; int n = 0;
    const int nw = At<int32_t>(v, 0x398);
    uint8_t* w = At<uint8_t*>(v, eng::VEH_WHEELS);
    for (int i = 0; i < nw && i < 16 && PtrOk(w); ++i, w = At<uint8_t*>(w, eng::WHL_NEXT))
    { rest[n] = vec(w, eng::WHL_REST); rad[n] = At<float>(w, eng::WHL_RADIUS); ++n; }
    const rgp::CarBox bx = rgp::BoxFromWheels(rest, rad, n, P().car_height);
    const rgp::V o = vec(inst, 0x90);
    c.pos = o + c.r * bx.c.x + c.u * bx.c.y + c.b * bx.c.z;
    c.hx = bx.hx; c.hy = bx.hy; c.hz = bx.hz; c.fromWheels = bx.fromWheels;
    c.on = rgp::Fin(c.pos) && rgp::Fin(c.vel);
    return c.on;
}

// Is this vehicle still one the game simulates (the players' or a traffic slot)? Then its memory is live.
static bool CarLive(void* pm, void* v)
{
    if (!v) return false;
    if (v == ::PlayerVehicle() || v == ::Player2Vehicle()) return true;
    if (!PtrOk(pm)) return false;
    uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;
    for (int i = 0; i < 0x80; ++i)
    {
        uint8_t* cell = At<uint8_t*>(slots, i * 16), *ctl = At<uint8_t*>(slots, i * 16 + 8);
        if (PtrOk(cell) && PtrOk(ctl) && At<int32_t>(ctl, 4) != 0 && At<void*>(cell, 0) == v) return true;
    }
    return false;
}

static void FindJoints(Throw& t, uint8_t* pose);

// How high the hips are above the feet, in world units: the skeleton's "Hips" joint (the pose's local
// rotations / positions composed from the root) x the model's scale (obj+0x70 = ch+0x80, which 0x14049FF30
// puts on the rows). -1 = not readable.
static float HipHeight(uint8_t* ch, uint8_t* pose)
{
    uint8_t* skel = PtrOk(pose) ? At<uint8_t*>(pose, 0) : nullptr;
    if (!PtrOk(skel)) return -1.0f;
    const int n = At<int32_t>(skel, 0x7A0);
    uint8_t* arr = At<uint8_t*>(skel, 0x7A8), *loc = At<uint8_t*>(pose, 0x60);
    if (n <= 0 || n > 128 || n != At<uint8_t>(pose, 8) || !PtrOk(arr) || !PtrOk(loc)) return -1.0f;
    int hip = -1;
    for (int j = 0; j < n && hip < 0; ++j)
    {
        const char* nm = At<const char*>(arr, j * 0x20 + 0x10);
        if (PtrOk(nm) && (_stricmp(nm, "Hips") == 0 || _stricmp(nm, "Pelvis") == 0 || _stricmp(nm, "Hip") == 0)) hip = j;
    }
    if (hip < 0) return -1.0f;
    int chain[32], nc = 0;
    for (int c = hip, g = 0; c >= 0 && c < n && nc < 32 && g < 32; ++g) { chain[nc++] = c; const int up = At<uint8_t>(arr, c * 0x20 + 0x18); if (up == c) break; c = up; }
    rgp::Q q{ 0, 0, 0, 1 }; rgp::V pos{ 0, 0, 0 };
    for (int m = nc - 1; m >= 0; --m)
    {
        const float* f = reinterpret_cast<const float*>(loc + chain[m] * 0x20);
        pos = pos + rgp::QRot(q, rgp::V{ f[4], f[5], f[6] });
        q = rgp::QNorm(rgp::QMul(q, rgp::Q{ f[0], f[1], f[2], f[3] }));
    }
    float sc = At<float>(ch, 0x80);
    if (!(sc > 0.2f && sc < 5.0f)) sc = 1.0f;
    const float h = pos.y * sc;
    return rgp::Fin(h) ? h : -1.0f;
}

// The physics part of a launch: the body, from the hit. False = no physics for this throw (anim throw).
static bool StartPhysics(Throw& s, rgm::V3 v, const CarInfo* car, const float* blastC)
{
    const rgm::Params& p = P();
    uint8_t* ch = s.ch;
    if (!p.physics || g_physFault || !g_sweepHooked || !g_pProp.applied) return false;
    uint8_t* phys = At<uint8_t*>(ch, CH_PHYS);
    if (!PtrOk(phys)) return false;
    const float gChar = -At<float>(ch, CH_GRAV + 4);
    s.pp = rgp::FromParams(p, gChar, s.player);
    // the pivot: the hips, from the skeleton (the ini's body_* if it can't be read)
    uint8_t* inst = At<uint8_t*>(ch, CH_ANIM);
    uint8_t* pose = PtrOk(inst) ? inst + 0x100 : nullptr;
    // The pivot: the capsule's centre (phys y sits -[phys+0x13C] above the feet: 0x140AB7870 copies y + [+0x13C] as the
    // model origin), else the skeleton's hips (bind pose - read 0.11 u on 11-28: too low), else the ini's body_*.
    const float capC = -At<float>(phys, PH_FEET);
    const float hip = pose ? HipHeight(ch, pose) : -1.0f;
    const bool fromCap = rgp::BodyFromHips(s.pp, capC);
    const bool fromSkel = !fromCap && rgp::BodyFromHips(s.pp, hip);
    static int s_saidHip = 0;
    if (s_saidHip < 3 && p.log)
    {
        ++s_saidHip;
        Log("ragdoll: pivot for a %s: %s %.2f u above the feet (box %.2f x %.2f x %.2f; capsule centre %.2f, skeleton hips %.2f), model scale %.2f\n",
            s.player ? "player" : "person", fromCap ? "the capsule's centre" : fromSkel ? "the skeleton's hips" : "neither - the ini's body_height / 2",
            s.pp.hy, 2 * s.pp.hx, 2 * s.pp.hy, 2 * s.pp.hz, capC, hip, At<float>(ch, 0x80));
    }
    const float heading = At<float>(ch, CH_YAW);
    const rgp::V feet{ At<float>(ch, 0xA8), At<float>(ch, 0xAC), At<float>(ch, 0xB0) };
    rgp::Launch L{};
    if (car && car->on)
    {
        rgp::CarHit h{};
        h.carPos = car->pos; h.carR = car->r; h.carU = car->u; h.carB = car->b; h.carVel = car->vel;
        h.hx = car->hx; h.hy = car->hy; h.hz = car->hz; h.feet = feet; h.heading = rgp::Fin(heading) ? heading : 0.0f;
        L = rgp::FromCarHit(h, p, s.pp, Rnd());
    }
    else
    {
        const rgp::V c = blastC ? rgp::V{ blastC[0], blastC[1], blastC[2] } : feet;
        L = rgp::FromBlastHit(rgp::V{ v.x, v.y, v.z }, c, feet, rgp::Fin(heading) ? heading : 0.0f, s.pp, Rnd());
    }
    if (!L.ok) return false;
    if (car && car->on)
    {
        static int s_saidAng = 0;
        if (s_saidAng < 12 && p.log)
        {
            ++s_saidAng;
            const rgp::V d = rgp::Norm(rgp::V{ car->vel.x, 0, car->vel.z }, rgp::V{ 0, 0, 1 });
            Log("ragdoll: car-hit throw %.0f deg off the car's heading (car %.1f u/s, box %.2f x %.2f x %.2f %s)\n", rgp::AngleToHeading(L.v, d),
                rgp::Len(rgp::V{ car->vel.x, 0, car->vel.z }), 2 * car->hx, 2 * car->hy, 2 * car->hz, car->fromWheels ? "from its wheels" : "default");
        }
    }
    rgp::Init(s.body, L.q, L.v, L.w, s.pp);
    if (car && car->on)
    {
        s.body.car = true; s.body.cPos = car->pos; s.body.cR = car->r; s.body.cU = car->u; s.body.cB = car->b; s.body.cVel = car->vel;
        s.body.cHx = car->hx; s.body.cHy = car->hy; s.body.cHz = car->hz; s.car = car->veh;
    }
    s.limbs = rgp::Limbs{};
    s.mode = L.mode;
    const float r0 = std::sqrt(At<float>(ch, CH_ROWS) * At<float>(ch, CH_ROWS) + At<float>(ch, CH_ROWS + 4) * At<float>(ch, CH_ROWS + 4) +
                               At<float>(ch, CH_ROWS + 8) * At<float>(ch, CH_ROWS + 8));
    s.rowScale = rgp::Fin(r0) && r0 > 0.2f && r0 < 5.0f ? r0 : 1.0f;
    for (int k = 0; k < rgp::kLimbs; ++k) s.joint[k] = -1;
    if (pose) FindJoints(s, pose);                                       // the limbs' joints now (crowd anims skip frames)
    s.startY = s.topY = feet.y;
    s.phys = true;
    s.phFlags0 = At<uint32_t>(phys, PH_FLAGS) & (PH_STICK | PH_WALK);
    // off the car and the ground before the first move: the capsule pinned inside the car can go nowhere
    if (car && car->on)
    {
        const float cc = -At<float>(phys, PH_FEET);
        const float height = (cc > 0.2f && cc < 1.5f) ? 2.0f * cc : 1.2f;
        const rgp::V nf = rgp::NudgeAlongTravel(feet, height, 0.3f, car->pos, car->r, car->u, car->b, car->hx, car->hy, car->hz, car->vel, 0.3f);
        alignas(16) const float p4[4] = { nf.x, nf.y, nf.z, 1.0f };
        typedef int (__fastcall* TeleFn)(uint8_t* ch, const float* pos4);
        reinterpret_cast<TeleFn>(g_base + 0x6709F0)(ch, p4);            // the game's own teleport (backrooms / busted use it)
    }
    const int i = SlotOf(&s);
    g_objOf[i] = ch + 0x10; g_animOf[i] = At<uint8_t*>(ch, CH_ANIM);
    g_physOf[i] = phys; InterlockedIncrement(&g_nPhys);
    return true;
}

static bool Launch(uint8_t* ch, rgm::V3 v, bool ped, bool player, const wd::SP* watch, const char* why, const char** whyNot = nullptr,
                   const CarInfo* car = nullptr, const float* blastC = nullptr, bool ext = false)
{
    const rgm::Params& p = P();
    const char* dummy = nullptr;
    const char*& no = whyNot ? *whyNot : dummy;
    if (rgm::Len(v) < 1.0f) { no = "the throw is under 1 u/s"; return false; }
    Throw* s = nullptr;
    for (Throw& t : g_th) if (!t.used) { s = &t; break; }
    if (!s || Active() >= p.max_active) { no = "max_active people already in the air"; return false; }
    const bool wantPhys = p.physics && !g_physFault && g_sweepHooked && g_pProp.applied;
    g_stage = "launch: Jumping / Falling";
    // the rigid body: Falling first (its own flail pose); the anim throw: Jumping first (as before)
    const uintptr_t first = wantPhys ? ID_FALLING : ID_JUMPING, second = wantPhys ? ID_JUMPING : ID_FALLING;
    Fn<SetCtxFn>(eng::FN_CHAR_SETSTATE)(ch, wd::Ctx(first), -1, 0, 0);
    if (!wd::IsIn(ch, first)) Fn<SetCtxFn>(eng::FN_CHAR_SETSTATE)(ch, wd::Ctx(second), -1, 0, 0);
    if (!wd::IsIn(ch, ID_JUMPING) && !wd::IsIn(ch, ID_FALLING))
    {
        no = wd::IsIn(ch, wd::CTX_DEFAULT) ? "the character refused Jumping and Falling (still in Default)"
                                           : "the character refused Jumping and Falling (not in Default)";
        return false;
    }
    g_stage = "launch: velocity / anim";
    *s = Throw{};
    s->used = true; s->ph = rgm::kAir; s->ch = ch; s->ped = ped; s->player = player; s->ext = ext;
    if (watch) s->watch = *watch;
    s->t0 = s->tp = s->tCtx = Now();
    const float load = rgm::LoadScale(Active(), p);                   // many at once: shorter lying
    s->down = (player ? p.down_player : p.down_npc) * load;
    g_stage = "launch: physics";
    const bool phys = wantPhys && StartPhysics(*s, v, car, blastC);
    if (phys) { s->pp.hold *= load; if (!rgm::LimbsUnderLoad(Active(), p)) s->pp.limbs = 0; ++g_cRigid; } else ++g_cAnim;
    const rgm::V3 vv = phys ? rgm::V3{ s->body.v.x, s->body.v.y, s->body.v.z } : v;
    alignas(16) const float v4[4] = { vv.x, vv.y, vv.z, 0.0f };
    g_stage = "launch: velocity / anim";
    Fn<SetVelFn>(FN_SETVEL)(ch, v4);                                     // after the context: its own take-off is overwritten
    int a = -1;
    if (!phys)
    {
        s->animIdx = static_cast<int>(Rnd() * 4.0f) % 4 - 1;              // a random first one of the four, then in turn
        a = Tumble(*s);
    }
    s->spinSign = Rnd() < 0.5f ? -1 : 1;
    s->spin = p.spin * (p.strength > 1.0f ? 1.0f : p.strength) * rgm::Clampf(rgm::Len(v) / 10.0f, 0.3f, 1.2f);
    s->head = static_cast<uint16_t>(At<float>(ch, 0x218) / 9.5873799e-5f);
    ++g_thrown;
    if (p.log)
    {
        if (phys)
            Log("ragdoll: #%u %s thrown (%s%s) at %.1f u/s, up %.1f, spin %.0f deg/s - rigid body (g %.1f%s)\n", g_thrown,
                player ? "a player" : ped ? "a pedestrian" : "a character", why, s->mode == rgp::kVault ? ", bonnet roll" : "",
                rgp::Len(s->body.v), s->body.v.y, rgp::Len(s->body.w) / rgp::kDeg, s->pp.g, s->body.car ? ", the car is a contact" : "");
        else
            Log("ragdoll: #%u %s thrown (%s) at %.1f u/s, up %.1f, tumble anim %d%s\n", g_thrown, player ? "a player" : ped ? "a pedestrian" : "a character",
                why, rgm::Len(v), v.y, a, !p.physics ? "" : g_physFault ? " - anim throw (physics off after a fault)" :
                !g_sweepHooked || !g_pProp.applied ? " - anim throw (a physics hook is not in)" : " - anim throw (no physics start)");
    }
    return true;
}

// ragdollfix2: our released pedestrians walk off as characters ("Convert To Pedestrian") and keep their place in the AI
// avoidance table until the game turns them back into the crowd - with no limit they crowded traffic out of the table
// (12-03 12:16: 64/64, characters 18 - 27 against 4 - 14 before). Each one is watched until he is gone (or walk_max s),
// and counts against max_turned with the thrown ones.
struct Walker { wd::SP watch; double t0; };
static Walker g_walk[2 * rgm::kMaxThrows] = {};
static uint32_t g_walkGone = 0, g_walkTimeout = 0, g_walkLost = 0; static double g_walkSecs = 0.0;   // the minute line
static int Walking() { int n = 0; for (const Walker& w : g_walk) n += w.watch.obj != nullptr; return n; }
static int TurnedPeds() { int n = 0; for (const Throw& t : g_th) n += t.used && t.ped; return n; }
// Takes over the watch (the caller must not Unwatch it). No free entry: let go of it (counted as lost).
static void AddWalker(wd::SP& w)
{
    for (Walker& x : g_walk) if (!x.watch.obj) { x.watch = w; x.t0 = Now(); w = wd::SP{}; return; }
    ++g_walkLost; wd::Unwatch(&w);
}
// Game thread, each tick: those back in the crowd (the watch's weak ref cleared) or past walk_max are let go.
static void TickWalkers(double now)
{
    for (Walker& x : g_walk)
    {
        if (!x.watch.obj) continue;
        const bool gone = !wd::StillThere(x.watch), late = now - x.t0 > P().walk_max;
        if (!gone && !late) continue;
        if (gone) { ++g_walkGone; g_walkSecs += now - x.t0; } else ++g_walkTimeout;
        wd::Unwatch(&x.watch); x = Walker{};
    }
}

// Is this crowd pedestrian an ordinary person? Read from his KrawlieType record ([[k+0xD8]+0x370], ragdoll_model.h
// CrowdRefusal has the layout): the flags and the CharDef name (+0x10; the MechCharDef +0x20 when set, which is the
// def the game's own turn 0x1406A3D10 uses). nullptr = yes; else why not, with the name.
static const char* CrowdWhyNot(uint8_t* k)
{
    static char s_no[160];
    uint8_t* m = At<uint8_t*>(k, 0xD8);
    uint8_t* x = PtrOk(m) ? At<uint8_t*>(m, 0x370) : nullptr;
    const bool have = PtrOk(x);
    auto str = [&](uintptr_t o) -> const char* { const char* s = have ? At<const char*>(x, o) : nullptr; return PtrOk(s) ? s : nullptr; };
    const char* mech = str(0x20), *def = str(0x10), *type = str(0x08);
    const char* name = mech ? mech : def;
    const char* no = rgm::CrowdRefusal(have, have ? At<uint16_t>(x, 0x158) : 0, name, type);
    if (!no) return nullptr;
    _snprintf_s(s_no, sizeof(s_no), _TRUNCATE, "%s (%.40s / %.40s)", no, type ? type : "?", name ? name : "?");
    return s_no;
}

// The main engine heap MEM1 (exe+0x1A4E5F0): free bytes 0x1402DB1A0 and the largest block 0x1402DB280, the two
// figures its out-of-memory report prints [P, the 11-29 dump]. A pedestrian is turned into a character only with
// heap_min_mb in the largest block, and under heap_soft_mb only while fewer than heap_tight_peds turned pedestrians
// are held (a turn allocates kilobytes: the character object 0xE20 B and small parts). rgm::HeapGate's answer.
static int HeapRoom(uint64_t* largestMB)
{
    typedef uint64_t (__fastcall* MemFn)(void* heap);
    void* heap = reinterpret_cast<void*>(g_base + 0x1A4E5F0);
    const uint64_t lg = reinterpret_cast<MemFn>(g_base + 0x2DB280)(heap);
    if (largestMB) *largestMB = lg >> 20;
    int peds = 0; for (const Throw& t : g_th) peds += t.used && t.ped;
    return rgm::HeapGate(lg >> 20, peds, P());
}

// A crowd pedestrian becomes a character for the throw (the car-jack's own turn), safe from damage while ours.
static uint8_t* Turn(uint8_t* k, wd::SP* watch, const char** whyNot)
{
    g_stage = "turn: heap";
    {
        uint64_t mb = 0; const int hg = HeapRoom(&mb);
        if (hg)
        {
            static char s_h[128];
            _snprintf_s(s_h, sizeof(s_h), _TRUNCATE, hg == 2 ? "the engine heap's largest block is %llu MB (< heap_min_mb)"
                        : "the engine heap's largest block is %llu MB (< heap_soft_mb) and heap_tight_peds are held", static_cast<unsigned long long>(mb));
            *whyNot = s_h; return nullptr;
        }
    }
    if (!rgm::TurnCapOk(TurnedPeds(), Walking(), P())) { *whyNot = "max_turned of ours are characters now (thrown, lying or walking off) - the AI avoidance table's places"; return nullptr; }
    if (!avp::Room(avp::kRagdoll, P().avoid_reserve)) { *whyNot = "the AI avoidance table is nearly full ([ragdoll] avoid_reserve places kept for traffic)"; return nullptr; }
    g_stage = "turn: checks";
    if (!PtrOk(k)) { *whyNot = "no pedestrian"; return nullptr; }
    if (At<uint16_t>(k, 0xD2) & 0xD) { *whyNot = "the pedestrian is going / riding (krawlie +0xD2)"; return nullptr; }
    if (!wd::KrawlieConvertible(k)) { *whyNot = "the pedestrian can't be turned into a character"; return nullptr; }
    if (const char* no = CrowdWhyNot(k)) { *whyNot = no; return nullptr; }
    g_stage = "turn: krawlie -> character";
    uint8_t* ch = Fn<wd::Kr2CharFn>(wd::FN_KR2CHAR)(k);
    if (!PtrOk(ch)) { *whyNot = "the game's turn returned no character"; return nullptr; }
    if (At<uint8_t>(ch, 0x3E1)) { *whyNot = "the turned character is flagged +0x3E1"; return nullptr; }
    g_stage = "turn: default / flags / watch";
    reinterpret_cast<wd::ChFn>(g_base + wd::FN_TODEF)(ch);
    Fn<wd::ClearFlagFn>(wd::FN_CLEARFLAG)(ch, wd::FLAG_INVULNERABLE, &wd::kFlagLayer0);   // Knockdown refuses 0x59
    Fn<SetFlagFn>(FN_SETFLAG)(ch, FLAG_TAKENODAMAGE, true, &wd::kFlagLayer0);              // never killed by the throw
    if (!wd::Watch(ch, watch)) { wd::OrderRelease(ch); *whyNot = "no watch slot for the turned character"; return nullptr; }
    rgm::Note(g_budget, Now(), P());
    return ch;
}

// The body back to the game: our hooks let go of it, its rows upright (the heading from how it lies).
static void HandBack(Throw& t, bool alive)
{
    if (!t.phys) return;
    Unregister(SlotOf(&t));
    t.phys = false;
    if (!alive || !PtrOk(t.ch)) return;
    const rgp::V up = rgp::QRot(t.body.q, rgp::V{ 0, 1, 0 }), fw = rgp::QRot(t.body.q, rgp::V{ 0, 0, -1 });
    // standing: his own forward; lying: the stock pose's forward is taken as away from the head (lie_yaw turns it)
    const rgp::V f = std::fabs(up.y) > 0.7f ? fw : -up;
    float h = rgp::HeadingOfFwd(rgp::Norm(rgp::V{ f.x, 0, f.z }, rgp::V{ 0, 0, -1 })) + P().lie_yaw * rgp::kDeg;
    while (h > rgp::kPi) h -= 2 * rgp::kPi; while (h < -rgp::kPi) h += 2 * rgp::kPi;
    const rgp::Q q = rgp::QHeading(h);
    float* r = reinterpret_cast<float*>(t.ch + CH_ROWS);
    const rgp::V e[3] = { rgp::QRot(q, rgp::V{ 1, 0, 0 }), rgp::QRot(q, rgp::V{ 0, 1, 0 }), rgp::QRot(q, rgp::V{ 0, 0, 1 }) };
    for (int i = 0; i < 3; ++i) { r[4 * i] = e[i].x * t.rowScale; r[4 * i + 1] = e[i].y * t.rowScale; r[4 * i + 2] = e[i].z * t.rowScale; r[4 * i + 3] = 0.0f; }
    At<float>(t.ch, CH_YAW) = h;
    if (uint8_t* phys = At<uint8_t*>(t.ch, CH_PHYS)) if (PtrOk(phys))
    {
        At<float>(phys, PH_VEL) = 0.0f; At<float>(phys, PH_VEL + 4) = 0.0f; At<float>(phys, PH_VEL + 8) = 0.0f;
        At<uint32_t>(phys, PH_FLAGS) |= t.phFlags0;                     // the ground modes it had
    }
}

static void Release(Throw& t, uint8_t acts)
{
    uint8_t* ch = t.ch;
    const bool alive = !(t.ped || t.ext) || wd::StillThere(t.watch);
    HandBack(t, alive && PtrOk(ch));
    if (alive && PtrOk(ch))
    {
        if (uint8_t* cd = At<uint8_t*>(ch, 0x640)) if (PtrOk(cd) && t.knocked) At<float>(cd, 0x29C) = -1.0f;
        if (acts & rgm::aForce) reinterpret_cast<wd::ChFn>(g_base + wd::FN_FORCEDEF)(ch);
        else if (acts & rgm::aStand) { if (!wd::IsIn(ch, wd::CTX_DEFAULT)) reinterpret_cast<wd::ChFn>(g_base + wd::FN_TODEF)(ch); }
        if (t.ped)
        {
            Fn<wd::ClearFlagFn>(wd::FN_CLEARFLAG)(ch, FLAG_TAKENODAMAGE, &wd::kFlagLayer0);
            wd::OrderRelease(ch);                                          // walks off, back into the crowd
            AddWalker(t.watch);                                            // counted until he is (ragdollfix2)
        }
    }
    if (t.ped || t.ext) wd::Unwatch(&t.watch);
    t = Throw{};
}

static void KnockDown(Throw& t)
{
    uint8_t* cd = At<uint8_t*>(t.ch, 0x640);
    if (!PtrOk(cd)) return;
    At<float>(cd, 0x29C) = t.down;                                        // Character_SetArrestTime's field
    uint8_t* kd = reinterpret_cast<wd::SetSubFn>(g_base + wd::FN_SETSUB)(t.ch, wd::Ctx(wd::CTX_KNOCKDOWN), 0);
    if (!PtrOk(kd) || reinterpret_cast<uintptr_t>(kd) == 0xDEADDEAD) { At<float>(cd, 0x29C) = -1.0f; return; }
    reinterpret_cast<wd::KdSetupFn>(g_base + wd::FN_KDSETUP)(kd, Rnd() < 0.5f ? 0xF9 : 0xFA, 0, nullptr);   // stunned / stunned2
    t.knocked = true;
}

// physics: the car contact's pose, once per PM update (the hooks never touch the car's memory)
static void RefreshCar(Throw& t, void* pm)
{
    if (!t.phys || !t.body.car) return;
    CarInfo c{};
    if (!CarLive(pm, t.car) || !CarPose(t.car, c)) { t.body.car = false; return; }
    t.body.cPos = c.pos; t.body.cR = c.r; t.body.cU = c.u; t.body.cB = c.b; t.body.cVel = c.vel;
    t.body.cHx = c.hx; t.body.cHy = c.hy; t.body.cHz = c.hz;
}

// People get up with the get-up anim inside LockInPlace (IdleNoGravity), never through the Knockdown context:
// the arrest prompt is offered for anyone in Knockdown (0x140078317: current action 0x54, or Knockdown, or an
// AnimationTask with cd+0x298) - a run-over passer-by would become a crook to cuff.
static void GetUp(Throw& t)
{
    static const char* const kGet[] = { "Knockdown_Getup", "Knockdown_Get_Up", "GetUp1" };
    const char* use = "idle";
    for (const char* n : kGet)
    {
        const int id = reinterpret_cast<wd::AnimIdFn>(g_base + wd::FN_ANIMID)(n);
        if (id > 0 && id < 0xFFFF && wd::HasAnim(t.ch, id)) { use = n; break; }
    }
    wd::LockInPlace(t.ch, use);
    t.lie = 2; t.tLie = Now();
}

static void StepThrows(float dt, void* pm)
{
    const double now = Now();
    for (Throw& t : g_th)
    {
        if (!t.used) continue;
        rgm::In in{};
        in.t = static_cast<float>(now - t.t0); in.phaseT = static_cast<float>(now - t.tp); in.down = t.down;
        in.gone = (t.ped || t.ext) && !wd::StillThere(t.watch);
        if (t.phys && t.ph == rgm::kAir && !in.gone && in.t > 0.4f && t.sweeps == 0)
        {   // the character's update never ran our sweep (an LOD / a different update path): the anim throw after all
            Say("a thrown %s got no physics step in 0.4 s - the anim throw instead", t.player ? "player" : "person");
            HandBack(t, true);
        }
        if (!in.gone)
        {
            in.dead = reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(t.ch);
            in.inAir = wd::IsIn(t.ch, ID_JUMPING) || wd::IsIn(t.ch, ID_FALLING);
            in.onGround = Fn<ChBoolFn>(FN_ONGROUND)(t.ch);
            in.inKnockdown = wd::IsIn(t.ch, wd::CTX_KNOCKDOWN);
            const bool strong = wd::IsIn(t.ch, ID_SWIMMING) || wd::IsIn(t.ch, wd::CTX_DEATH) || InVehicle(t.ch);
            if (t.phys && t.ph == rgm::kAir)
            {   // the body decides: in the air until it has settled (landing contexts in between are ours to ignore)
                in.inAir = !t.body.settled; in.onGround = t.body.settled;
                in.takenOver = strong;
            }
            else in.takenOver = strong || (t.ph == rgm::kAir && !in.inAir && !wd::IsIn(t.ch, wd::CTX_DEFAULT) && !InTakeHit(t.ch));
        }
        if (t.lie)
        {   // a person lying / getting up in our LockInPlace (not arrestable)
            uint8_t act = 0;
            if (in.gone || in.dead || in.takenOver) act = rgm::aRelease;
            else if (in.t > 14.0f) act = rgm::aForce | rgm::aRelease;
            else if (t.lie == 1 && now - t.tLie >= t.down) GetUp(t);
            else if (t.lie == 2 && now - t.tLie >= P().getup_time) act = rgm::aStand | rgm::aRelease;
            if (act)
            {
                if (P().log) Log("ragdoll: %s back up after %.1f s (%s)\n", t.ped ? "a pedestrian" : "a character", in.t,
                                 in.gone ? "gone" : in.dead ? "died" : (act & rgm::aForce) ? "stood up by the watchdog" : in.takenOver ? "something else took over" : "got up");
                Release(t, act);
            }
            continue;
        }
        if (t.phys && t.ph == rgm::kAir && !in.gone && !in.dead && !in.takenOver)
        {
            g_stage = "the throws: physics";
            RefreshCar(t, pm);
            uint8_t* ph = At<uint8_t*>(t.ch, CH_PHYS);                      // where the engine has him (the feet)
            const float y = PtrOk(ph) ? At<float>(ph, PH_POS + 4) + At<float>(ph, PH_FEET) : At<float>(t.ch, 0xAC);
            if (y > t.topY) t.topY = y;
            if (!t.driftSaid && t.body.drift > 0.5f)
            {
                t.driftSaid = true;
                Say("the engine had a thrown body %.2f u off the model's path (step %d) - put back on it", t.body.drift, t.sweeps);
            }
            if (!t.player && t.body.flat)
            {   // lying as the body: held still by LockInPlace("idle") once on its face, then the get-up
                if (t.tFlat <= 0.0) t.tFlat = now;
                if (!t.idleLocked && now - t.tFlat >= t.pp.flatTime) { wd::LockInPlace(t.ch, "idle"); t.idleLocked = true; }
                if (now - t.tFlat >= t.pp.flatTime + t.pp.hold) { in.inAir = false; in.onGround = true; }
            }
            // airborne again after a bounce and the game landed him: its fall pose (arms and legs out) again
            if (!t.body.grounded && !t.body.flat && t.body.v.y > 1.5f && now - t.tCtx > 0.3 && !wd::IsIn(t.ch, ID_FALLING) && !wd::IsIn(t.ch, ID_JUMPING))
            {
                Fn<SetCtxFn>(eng::FN_CHAR_SETSTATE)(t.ch, wd::Ctx(ID_FALLING), -1, 0, 0);
                t.tCtx = now;
            }
            if (y < t.startY - 80.0f) in.takenOver = true;                // fell off the world: the game's kill plane has him
            g_stage = "the throws";
        }
        const rgm::Phase before = t.ph;
        const uint8_t a = rgm::Step(t.ph, in);
        if ((a & rgm::aSpin) && !t.phys && t.spin > 0.0f)
        {
            t.head = rgm::SpinHeading(t.head, t.spin, dt, t.spinSign);
            Fn<HeadingFn>(FN_HEADING)(t.ch, t.head, true);
        }
        if ((a & rgm::aSpin) && !t.phys && P().tumble_every > 0.0f && now - t.tAnim >= P().tumble_every)
        {   // one knock-over after another while airborne: a tumble, not one stumble
            g_stage = "the throws: tumble";
            Tumble(t);
            g_stage = "the throws";
        }
        if (a & rgm::aKnockdown)
        {
            if (t.phys)
            {
                if (P().log)
                    Log("ragdoll: rigid body down after %.1f s: launched up %.1f u/s, peak %.2f u (model) / %.2f u (engine), %d bounce(s), %d wall(s), "
                        "%d car push(es), drift max %.2f u, %d resync(s), %d physics steps (%d without collision, off the car), %d limb frames%s\n",
                        in.t, t.body.vy0, t.body.peak - t.body.c0y, t.topY - t.startY, t.body.bounces, t.body.walls, t.body.carPushes, t.body.maxDrift,
                        t.body.resyncs, t.sweeps, t.ghosts, t.limbWrites,
                        t.body.settled || t.idleLocked ? "" : " (not settled: handed back anyway)");
                HandBack(t, true);
                if (!t.player) GetUp(t);                                   // the body lay the down time itself
            }
            if (t.player) KnockDown(t);                                    // a player: the stock knockdown (JUMP gets up)
            else if (!t.lie) { wd::LockInPlace(t.ch, "stunned"); t.lie = 1; t.tLie = now; }   // the anim throw: lying, not arrestable
        }
        if (t.ph != before) t.tp = now;
        if (a & rgm::aRelease)
        {
            if (P().log) Log("ragdoll: %s back up after %.1f s (%s)\n", t.player ? "a player" : t.ped ? "a pedestrian" : "a character", in.t,
                             in.gone ? "gone" : in.dead ? "died" : (a & rgm::aForce) ? "stood up by the watchdog" : in.takenOver ? "something else took over" : "got up");
            Release(t, a);
        }
    }
}

// ------------------------------------------------------------------------------------------ players hit by cars
static uint8_t* PlayerChar(int i) { return i < 2 ? wd::RawPlayer(i) : (g_guest ? g_guest(i - 2) : nullptr); }

static void CarHitsPlayers(void* pm, float dt)
{
    const rgm::Params& p = P();
    if (!p.car_hits || (!p.players && !p.pedestrians)) return;
    void* cars[0x82]; int nc = 0;
    cars[nc++] = ::PlayerVehicle(); cars[nc++] = ::Player2Vehicle();
    if (PtrOk(pm))
    {
        uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;
        for (int i = 0; i < 0x80; ++i)
        {
            uint8_t* cell = At<uint8_t*>(slots, i * 16), *ctl = At<uint8_t*>(slots, i * 16 + 8);
            if (PtrOk(cell) && PtrOk(ctl) && At<int32_t>(ctl, 4) != 0) cars[nc++] = At<void*>(cell, 0);
        }
    }
    const double now = Now();
    for (int i = 0; i < 4 + spm::kMaxPeople; ++i)
    {
        const bool ext = i >= 4;                                         // 4.. = spots.h's people (11-30)
        if (ext ? !p.pedestrians : !p.players) continue;
        uint8_t* ch = ext ? SpotChar(i - 4) : PlayerChar(i);
        double& cool = ext ? g_coolX[i - 4] : g_cool[i];
        if (!ch || now < cool || !Throwable(ch, ext)) continue;
        const rgp::V feet{ At<float>(ch, 0xA8), At<float>(ch, 0xAC), At<float>(ch, 0xB0) };
        // the player as his capsule: radius 0.25, the height twice its centre's (else 1.2)
        uint8_t* phys = At<uint8_t*>(ch, CH_PHYS);
        const float cc = PtrOk(phys) ? -At<float>(phys, PH_FEET) : 0.0f;
        const float height = (cc > 0.2f && cc < 1.5f) ? 2.0f * cc : 1.2f, radius = 0.25f;
        for (int c = 0; c < nc; ++c)
        {
            void* v = cars[c];
            if (!PtrOk(v) || At<int32_t>(v, eng::VEH_SIMLOD) != 1) continue;
            uint8_t* inst = At<uint8_t*>(v, eng::VEH_INSTANCE);
            uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
            if (!PtrOk(body)) continue;
            const rgp::V bp{ At<float>(body, eng::BODY_POS), At<float>(body, eng::BODY_POS + 4), At<float>(body, eng::BODY_POS + 8) };
            if ((feet.x - bp.x) * (feet.x - bp.x) + (feet.z - bp.z) * (feet.z - bp.z) > 64.0f) continue;   // 8 u: no car box reaches
            CarInfo ci{};
            if (!CarPose(v, ci)) continue;
            // contact: the car's real box against his capsule, at most one frame's closing ahead
            rgp::V dir{ 0, 0, 0 };
            const float gap = rgp::CapsuleBoxGap(feet, height, radius, ci.pos, ci.r, ci.u, ci.b, ci.hx, ci.hy, ci.hz, &dir);
            const float closing = rgp::Dot(ci.vel, dir);                    // the box surface coming at him
            if (!(closing >= p.min_speed) || gap > p.car_box + closing * dt) continue;
            if (ext)
            {
                const rgm::V3 vel{ ci.vel.x, ci.vel.y, ci.vel.z };
                const rgm::V3 rel{ feet.x - ci.pos.x, feet.y - ci.pos.y, feet.z - ci.pos.z };
                const char* no = nullptr;
                wd::SP w{};
                if (!wd::Watch(ch, &w)) { cool = now + 1.0; break; }
                if (Launch(ch, rgm::FromCar(vel, rel, p), false, false, &w, "a village person hit by a car", &no, &ci, nullptr, true)) cool = now + p.cooldown;
                else { wd::Unwatch(&w); Say("a village person hit by a car at %.1f u/s not thrown: %s", closing, no ? no : "?"); cool = now + 0.5; }
                break;
            }
            static int s_saidGap = 0;
            if (s_saidGap < 12 && p.log)
            {
                ++s_saidGap;
                Log("ragdoll: player %d touched by a car: gap %.2f u from its box (closing %.1f u/s, one frame %.2f u, box %.2f x %.2f x %.2f %s)\n",
                    i + 1, gap, closing, closing * dt, 2 * ci.hx, 2 * ci.hy, 2 * ci.hz, ci.fromWheels ? "from its wheels" : "default");
            }
            const rgm::V3 vel{ ci.vel.x, ci.vel.y, ci.vel.z };
            const rgm::V3 rel{ feet.x - ci.pos.x, feet.y - ci.pos.y, feet.z - ci.pos.z };
            const char* no = nullptr;
            if (Launch(ch, rgm::FromCar(vel, rel, p), false, true, nullptr, "hit by a car", &no, &ci)) g_cool[i] = now + p.cooldown;
            else { Say("player %d hit by a car at %.1f u/s not thrown: %s", i + 1, closing, no ? no : "?"); g_cool[i] = now + 0.5; }
            break;
        }
    }
}

// ------------------------------------------------------------------------------------------ the crowd run-over (hook)
// The call at 0x1400ACC1C swaps a pedestrian a car hit into its knock-back context. Through ApplyPatchRegs it
// arrives as (krawlie, rdi = the car, rsi = the hit direction). Taken: no swap now (the PlayerVehicleHitKrawlie
// event after it still fires: wanted's run-over crime is unchanged); the next PM update turns and throws him.
// ---- the crowd: counters for the minute line, and the overflow leap ----
static uint32_t g_cnt[rgm::rKinds] = {};                              // run-overs by outcome (rTaken = taken)
static LARGE_INTEGER g_qpf = {};
static double g_costMs = 0.0; static uint32_t g_costFrames = 0, g_bodyFrames = 0;
static void AddCostMs(const LARGE_INTEGER& t0)
{
    LARGE_INTEGER t1; QueryPerformanceCounter(&t1); if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
    g_costMs += 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(g_qpf.QuadPart);
}

// The leap: the crowd's own Jump context (ctor 0x1400AC5F0, MechKrawlieMiniFigContextJump), its heading set the
// way 0x1400ACCA0 sets it for action 0x10 (the global 0x141C75F8C = u16 heading | 0x10000) - aimed along the car.
static const uintptr_t FN_KJUMP = 0x0AC5F0, RVA_KJUMP_HEAD = 0x1C75F8C;
static void Leap(uint8_t* k, float vx, float vz)
{
    const float yaw = std::atan2(vx, vz) + P().overflow_yaw * 0.0174532925f;
    const uint16_t h = static_cast<uint16_t>(static_cast<int32_t>(yaw * 10430.378f));
    At<uint32_t>(reinterpret_cast<void*>(g_base), RVA_KJUMP_HEAD) = static_cast<uint32_t>(h) | 0x10000u;
    Fn<KSwapFn>(FN_KCTXSWAP)(k, g_base + FN_KJUMP);
    if (P().leap_slide)
    {   // carried along by the car: the krawlie's slide (the avoidance add-on writes it the same way, 0x1406B0D63) [U: the Jump uses it]
        At<float>(k, 0xC0) = vx * P().transfer; At<float>(k, 0xC8) = vz * P().transfer;
    }
    ++g_leaps;
}

// What became of a run-over, by where it was found: the stock hook (0x1400ACC1C) or our swept box (fast cars).
static uint32_t g_srcStock = 0, g_srcSweep = 0; static float g_srcSweepTop = 0.0f, g_srcStockTop = 0.0f;
static uint32_t g_turnFail[6] = {};   // heap, avoidance table, going / riding, not convertible, other, max_turned
static double g_turnMs = 0.0; static uint32_t g_turns = 0;
static rgm::Seen g_seen = {};

// The run-over decision (the stock hook and our sweep alike): queue him for the throw, leap him, or say no.
// Returns true if taken (the caller must not run the stock knock-back). Game thread.
static bool TakeRunOver(uint8_t* k, void* veh, bool fromSweep)
{
    bool taken = false;
    {
        const rgm::Params& p = P();
        rgm::HookIn in{};
        in.off = !rgm::On(p); in.fault = g_fault; in.mission = !p.in_missions && wd::MissionRunning();
        in.carHits = p.car_hits != 0; in.peds = p.pedestrians != 0; in.carOk = PtrOk(veh);
        const double now = Now();
        in.room = rgm::Room(g_budget, now, p); in.active = Active();
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        if (!in.off && !in.mission && in.carOk)
        {
            in.kGoing = (At<uint16_t>(k, 0xD2) & 0xC) != 0;
            in.kDeleting = (At<uint16_t>(k, 0xD2) & 0x1) != 0;
            in.convertible = !in.kGoing && wd::KrawlieConvertible(k);
            uint8_t* inst = At<uint8_t*>(veh, eng::VEH_INSTANCE);
            uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
            if (PtrOk(body)) { vx = At<float>(body, eng::BODY_LINVEL); vy = At<float>(body, eng::BODY_LINVEL + 4); vz = At<float>(body, eng::BODY_LINVEL + 8); }
            in.speed = std::sqrt(vx * vx + vz * vz);
            in.listFull = true;
            for (const Hit& h : g_hits) if (!h.k || h.k == k) { in.listFull = false; break; }
        }
        uint8_t kind = rgm::rTaken;
        const char* no = rgm::HookRefusal(in, p, &kind);
        if (!no) { g_stage = "crowd hook: who"; no = CrowdWhyNot(k); g_stage = "crowd hook"; if (no) kind = rgm::rType; }   // an animal ...: stock
        if (!in.off) ++g_cnt[kind];
        if (!no)
        {
            for (Hit& h : g_hits)
            {
                if (h.k == k) { taken = true; break; }
                if (h.k) continue;
                h = Hit{ k, { vx, vy, vz }, At<uint32_t>(reinterpret_cast<void*>(g_base), RVA_KHIT_ANGLE), now, false, CarInfo{}, { 0, 0, 0 } };
                CarPose(veh, h.car);                                       // where the car was at the hit (the physics launch)
                taken = true;
                if (fromSweep) { ++g_srcSweep; if (in.speed > g_srcSweepTop) g_srcSweepTop = in.speed; }
                else { ++g_srcStock; if (in.speed > g_srcStockTop) g_srcStockTop = in.speed; }
                break;
            }
            Say("run-over taken%s: car at %.1f u/s - the throw comes next update", fromSweep ? " (our swept box)" : "", in.speed);
        }
        else if (kind == rgm::rDupe)
            taken = true;                                                  // someone just thrown, touched again: leave him be
        else if (rgm::LeapFor(kind, p))
        {
            g_stage = "crowd hook: leap";
            Leap(k, vx, vz);                                               // past capacity: he leaps along the car, not flattened
            taken = true;
        }
        else if (!in.off && !fromSweep)
            Say("run-over left to the stock knock-back: %s (car %.1f u/s, min_speed %.1f)", no, in.speed, p.min_speed);
    }
    return taken;
}

static void __fastcall Hook_KrawlieKnock(uint8_t* k, void* veh, const float* dir)
{
    (void)dir;
    const KSwapFn orig = Fn<KSwapFn>(FN_KCTXSWAP);
    bool taken = false;
    if (g_fault) { orig(k, g_base + FN_KKNOCK); return; }
    const char* volatile stage = g_stage;
    __try { g_stage = "crowd hook"; taken = TakeRunOver(k, veh, false); }
    __except (bmf::Capture(GetExceptionInformation())) { taken = false; FaultOff("the crowd hook"); }
    g_stage = stage;
    if (!taken) orig(k, g_base + FN_KKNOCK);
}

// Our swept-box run-over test for the players' cars (the stock test misses people between frames at speed): each
// PM update, each player car at min_speed or more, its real box from the last update's centre to now + one update
// ahead, against the crowd's krawlies near it (the zones' arrays, as the blast scan). Anyone it touches goes
// through TakeRunOver (the stock hook dedupes against the same list: a second contact = already thrown).
static void SweepCrowd(void* pm, float dt)
{
    (void)pm;
    const rgm::Params& p = P();
    if (!p.car_hits || !p.pedestrians || !p.sweep_hits) return;
    static void* s_veh[2] = {}; static rgp::V s_prev[2] = {};
    for (int i = 0; i < 2; ++i)
    {
        void* v = i == 0 ? ::PlayerVehicle() : ::Player2Vehicle();
        CarInfo ci{};
        if (!PtrOk(v) || !CarPose(v, ci)) { s_veh[i] = nullptr; continue; }
        const rgp::V prev = s_veh[i] == v ? s_prev[i] : ci.pos;
        s_veh[i] = v; s_prev[i] = ci.pos;
        const float speed = std::sqrt(ci.vel.x * ci.vel.x + ci.vel.z * ci.vel.z);
        if (!(speed >= p.min_speed)) continue;
        uint8_t* p1 = wd::RawPlayer(0);
        void* level = (PtrOk(p1) && wd::g_getLevel) ? wd::g_getLevel(p1 + 0x10) : nullptr;
        uint8_t* mgr = PtrOk(level) ? Fn<wd::KMgrFn>(wd::FN_KMGR)(level) : nullptr;
        if (!PtrOk(mgr)) return;
        const float reach = ci.hz + ci.hx + rgp::Len(ci.pos - prev) + speed * dt + 1.0f;
        int zones = 0;
        for (uint8_t* z = At<uint8_t*>(mgr, 0xE0); PtrOk(z) && zones < 64; z = At<uint8_t*>(z, 8), ++zones)
        {
            uint8_t* base = At<uint8_t*>(z, 0x38);
            const int stride = At<int32_t>(z, 0x40), n = At<int32_t>(z, 0x44);
            if (!PtrOk(base) || stride < 0x100 || stride > 0x2000 || n <= 0 || n > 4096) continue;
            for (int j = 0; j < n; ++j)
            {
                uint8_t* k = base + static_cast<size_t>(j) * static_cast<size_t>(stride);
                if (At<uint16_t>(k, 0xD2) & 0xD || !PtrOk(At<void*>(k, 0xF8))) continue;
                const rgp::V f{ At<float>(k, 0xB0), At<float>(k, 0xB4), At<float>(k, 0xB8) };
                const float dx = f.x - ci.pos.x, dz = f.z - ci.pos.z;
                if (dx * dx + dz * dz > reach * reach || std::fabs(f.y - ci.pos.y) > 3.0f) continue;
                float gap = 0.0f;
                if (rgm::SeenRecently(g_seen, k, Now())) continue;               // (cheap first: no box test for the dealt-with)
                if (!rgp::SweptHit(f, 1.0f, 0.3f, prev, ci.pos, ci.vel, dt, ci.r, ci.u, ci.b, ci.hx, ci.hy, ci.hz, 0.05f, &gap)) continue;
                bool listed = false; for (const Hit& h : g_hits) if (h.k == k) { listed = true; break; }
                if (listed) continue;
                const double now = Now();
                if (rgm::SeenRecently(g_seen, k, now)) continue;                  // dealt with: thrown, leapt or refused
                rgm::Remember(g_seen, k, now, p.recheck);
                TakeRunOver(k, v, true);
            }
        }
    }
}

// ------------------------------------------------------------------------------------------ the crowd's dive from a car
// The krawlie event dispatcher 0x1400ADBF0 (msg, krawlie) tail-jumps at 0x1400ADCB4 to 0x1400ACCA0, which maps
// the krawlie's current action (k+0x13B) to its next context: 0x10 / 0x3B = the Jump context (ctor 0x1400AC5F0,
// heading k+0xD0 + 0x8000), 0x0C knock-back, 0x11 / 0x3D / 0x3E others, anything else "no change" (al = 0) [P].
// Retargeted: a jump while a car is coming at him goes ahead only if he can see it (rgm::DodgeRefusal); else
// "no change" - the stock answer for 46 of the 53 actions - and he walks on. Facing: the table 0x141C74EE0
// indexed by k+0xD1 (x +0, z +8), as the avoidance add-on 0x1406B0EE0 reads it [P].
static const uintptr_t SITE_KCTX = 0x0ADCB4, FN_KCTX = 0x0ACCA0, RVA_KFWD = 0x1C74EE0;
struct JmpPatch { const char* name; uintptr_t site, target; int32_t orig; bool applied; };
static JmpPatch g_pDodge = { "ragdoll dodge", SITE_KCTX, FN_KCTX, 0, false };
typedef bool (__fastcall* KCtxFn)(void* msg, uint8_t* k);
static void* volatile g_pmLast = nullptr;
static int g_dodgeSaid = 0, g_dodgeOff = 0, g_dodgeOn = 0;

static bool ApplyJmp(uintptr_t base, JmpPatch& p, void* repl)
{
    uint8_t* site = reinterpret_cast<uint8_t*>(base + p.site);
    int32_t rel = 0;
    __try
    {
        if (site[0] != 0xE9) { Log("  patch %-12s REFUSED: not a jmp at rva 0x%llX\n", p.name, (unsigned long long)p.site); return false; }
        std::memcpy(&rel, site + 1, 4);
        if (reinterpret_cast<uintptr_t>(site) + 5 + rel != base + p.target)
        { Log("  patch %-12s REFUSED: jmp goes elsewhere (another mod?)\n", p.name); return false; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!g_stubPage) g_stubPage = AllocNear(base);
    if (!g_stubPage || g_stubUsed + 16 > 0x1000) { Log("  patch %-12s REFUSED: no stub memory\n", p.name); return false; }
    uint8_t* stub = g_stubPage + g_stubUsed; g_stubUsed += 16;
    const uint64_t fn = reinterpret_cast<uint64_t>(repl);
    stub[0] = 0x48; stub[1] = 0xB8; std::memcpy(stub + 2, &fn, 8); stub[10] = 0xFF; stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 16);
    const intptr_t d = reinterpret_cast<intptr_t>(stub) - (reinterpret_cast<intptr_t>(site) + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    DWORD old;
    if (!VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    const int32_t nr = static_cast<int32_t>(d);
    InterlockedExchange(reinterpret_cast<volatile LONG*>(site + 1), nr);   // (site+1 is not 4-aligned; one store all the same)
    VirtualProtect(site + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    p.orig = rel; p.applied = true;
    Log("  patch %-12s ok: jmp at rva 0x%llX -> stub %p\n", p.name, (unsigned long long)p.site, stub);
    return true;
}
static void RemoveJmp(uintptr_t base, JmpPatch& p)
{
    if (!p.applied) return;
    uint8_t* site = reinterpret_cast<uint8_t*>(base + p.site);
    DWORD old;
    if (VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        InterlockedExchange(reinterpret_cast<volatile LONG*>(site + 1), p.orig);
        VirtualProtect(site + 1, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
    }
    p.applied = false;
}

// nullptr = let him dive; else why not (filled `info`)
static const char* DodgeWhyNot(uint8_t* k, char* info, size_t n)
{
    const rgm::Params& p = P();
    const float px = At<float>(k, 0xB0), pz = At<float>(k, 0xB8);
    const uint8_t* fw = reinterpret_cast<const uint8_t*>(g_base + RVA_KFWD) + 16u * At<uint8_t>(k, 0xD1);
    const float fx = *reinterpret_cast<const float*>(fw), fz = *reinterpret_cast<const float*>(fw + 8);
    void* cars[0x82]; int nc = 0;
    cars[nc++] = ::PlayerVehicle(); cars[nc++] = ::Player2Vehicle();
    if (void* pm = g_pmLast)
    {
        uint8_t* slots = reinterpret_cast<uint8_t*>(pm) + 0x568;
        for (int i = 0; i < 0x80; ++i)
        {
            uint8_t* cell = At<uint8_t*>(slots, i * 16), *ctl = At<uint8_t*>(slots, i * 16 + 8);
            if (PtrOk(cell) && PtrOk(ctl) && At<int32_t>(ctl, 4) != 0) cars[nc++] = At<void*>(cell, 0);
        }
    }
    // the car most surely coming at him (the shortest time to reach him)
    float best = 1e9f, bx = 0, bz = 0, bvx = 0, bvz = 0;
    for (int c = 0; c < nc; ++c)
    {
        void* v = cars[c];
        if (!PtrOk(v) || At<int32_t>(v, eng::VEH_SIMLOD) != 1) continue;
        uint8_t* inst = At<uint8_t*>(v, eng::VEH_INSTANCE);
        uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
        if (!PtrOk(body)) continue;
        const float cx = At<float>(body, eng::BODY_POS), cz = At<float>(body, eng::BODY_POS + 8);
        const float vx = At<float>(body, eng::BODY_LINVEL), vz = At<float>(body, eng::BODY_LINVEL + 8);
        const float dx = cx - px, dz = cz - pz, d = std::sqrt(dx * dx + dz * dz);
        if (!(d > 0.01f) || d > 20.0f) continue;
        const float closing = -(vx * dx + vz * dz) / d;
        if (!(closing >= 4.0f)) continue;
        if (d / closing < best) { best = d / closing; bx = cx; bz = cz; bvx = vx; bvz = vz; }
    }
    if (best > 1e8f) return nullptr;                                     // no car coming: not ours to judge
    // his roll: the same for 3 s (one decision per approach, not one per event)
    uint32_t h = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(k) >> 4) * 2654435761u ^ static_cast<uint32_t>(Now() / 3.0) * 40503u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    const float rnd = (h & 0xFFFFFF) / 16777216.0f;
    const char* no = rgm::DodgeRefusal(p, px, pz, fx, fz, bx, bz, bvx, bvz, rnd);
    const float dx = bx - px, dz = bz - pz, d = std::sqrt(dx * dx + dz * dz);
    const float fl = std::sqrt(fx * fx + fz * fz);
    const float ang = (fl > 0.1f && d > 0.01f) ? std::acos(rgm::Clampf((fx * dx + fz * dz) / (fl * d), -1.0f, 1.0f)) * 57.29578f : -1.0f;
    _snprintf_s(info, n, _TRUNCATE, "car %.1f u away, %.1f s off, %.0f deg off his facing", d, best, ang);
    return no;
}

// ---- the real car dodge (11-29 evening) ----
// The krawlie's handler for a vehicle message (hook type 0x141C75F20, dispatcher 0x1400ADBF0 -> 0x1400AD790)
// measures the distance^2 from the vehicle: < 0.0156 = the run-over 0x1400ACB80 (our crowd hook), 4 .. 6.25 =
// 0x1400AC8B0, > 6.25 = **0x1400AE640** (call at 0x1400AD836): while he walks (contexts 0x1417FDF84 / FDA8 /
// FD90, 0x141C75F90 / FB0) and the car's velocity points at him (dot > 0.97), he runs off with 0x1400ADD40(k,
// &carPos, &carVel, action 5 / 6 / 7) - the dive. No view test of any kind [P]. Retargeted (CallPatch "ragdoll
// approach"): the same rgm::DodgeRefusal as the Jump gate; refused = "handled", he walks on.
static const uintptr_t SITE_APPROACH = 0x0AD836, FN_APPROACH = 0x0AE640;
typedef bool (__fastcall* ApproachFn)(uint8_t* k, void* msg);
typedef void (__fastcall* ObjVecFn)(void* obj, float* out, int a);
static CallPatch g_pApproach = { "ragdoll approach", SITE_APPROACH, FN_APPROACH, nullptr, 0, false };
static int g_apprSaid = 0, g_apprOff = 0, g_apprOn = 0;

static const char* ApproachWhyNot(uint8_t* k, void* msg, char* info, size_t n)
{
    void* obj = At<void*>(msg, 8);
    if (!PtrOk(obj) || !PtrOk(*reinterpret_cast<void**>(obj))) return nullptr;
    void** vt = *reinterpret_cast<void***>(obj);
    alignas(16) float pos[4] = {}, vel[4] = {};
    reinterpret_cast<ObjVecFn>(vt[0x28 / 8])(obj, pos, -1);            // as the handler itself reads them
    reinterpret_cast<ObjVecFn>(vt[0x40 / 8])(obj, vel, 0);
    const float px = At<float>(k, 0xB0), pz = At<float>(k, 0xB8);
    const uint8_t* fw = reinterpret_cast<const uint8_t*>(g_base + RVA_KFWD) + 16u * At<uint8_t>(k, 0xD1);
    const float fx = *reinterpret_cast<const float*>(fw), fz = *reinterpret_cast<const float*>(fw + 8);
    uint32_t h = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(k) >> 4) * 2654435761u ^ static_cast<uint32_t>(Now() / 3.0) * 40503u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    const float rnd = (h & 0xFFFFFF) / 16777216.0f;
    const char* no = rgm::DodgeRefusal(P(), px, pz, fx, fz, pos[0], pos[2], vel[0], vel[2], rnd);
    const float dx = pos[0] - px, dz = pos[2] - pz, d = std::sqrt(dx * dx + dz * dz);
    const float cl = d > 0.01f ? -(vel[0] * dx + vel[2] * dz) / d : 0.0f;
    const float fl = std::sqrt(fx * fx + fz * fz);
    const float ang = (fl > 0.1f && d > 0.01f) ? std::acos(rgm::Clampf((fx * dx + fz * dz) / (fl * d), -1.0f, 1.0f)) * 57.29578f : -1.0f;
    _snprintf_s(info, n, _TRUNCATE, "car %.1f u away closing %.1f u/s (%.1f s), %.0f deg off his facing", d, cl, cl > 0.1f ? d / cl : 99.0f, ang);
    return no;
}

static bool __fastcall Hook_Approach(uint8_t* k, void* msg)
{
    InterlockedIncrement(&g_inFlight);
    bool stop = false;
    if (!g_fault && P().dodge_gate && rgm::On(P()) && PtrOk(k) && PtrOk(msg))
    {
        __try
        {
            char info[160] = "";
            const char* no = ApproachWhyNot(k, msg, info, sizeof(info));
            stop = no != nullptr;
            stop ? ++g_apprOff : ++g_apprOn;
            if (g_apprSaid < 16 && P().log && info[0])
            {
                ++g_apprSaid;
                Log("ragdoll: a pedestrian's dodge from an approaching car (0x1400AE640: %s): %s%s\n", info, no ? "NOT - " : "dodges (stock)", no ? no : "");
            }
        }
        __except (bmf::Capture(GetExceptionInformation())) { stop = false; FaultOff("the approach gate"); }
    }
    const bool r = stop ? true : Fn<ApproachFn>(FN_APPROACH)(k, msg);  // true = handled: he walks on
    InterlockedDecrement(&g_inFlight);
    return r;
}

static bool __fastcall Hook_KrawlieCtx(void* msg, uint8_t* k)
{
    InterlockedIncrement(&g_inFlight);
    bool stop = false;
    const uint8_t act = PtrOk(k) ? At<uint8_t>(k, 0x13B) : 0;
    if ((act == 0x10 || act == 0x3B) && !g_fault && P().dodge_gate && rgm::On(P()))
    {
        __try
        {
            char info[128] = "";
            const char* no = DodgeWhyNot(k, info, sizeof(info));
            if (info[0])
            {
                stop = no != nullptr;
                stop ? ++g_dodgeOff : ++g_dodgeOn;
                if (g_dodgeSaid < 16 && P().log)
                {
                    ++g_dodgeSaid;
                    Log("ragdoll: a pedestrian's dive from a car (action 0x%X, %s): %s%s\n", act, info, no ? "NOT - " : "dives", no ? no : "");
                }
            }
        }
        __except (bmf::Capture(GetExceptionInformation())) { stop = false; FaultOff("the dodge gate"); }
    }
    const bool r = stop ? false : Fn<KCtxFn>(FN_KCTX)(msg, k);
    InterlockedDecrement(&g_inFlight);
    return r;
}

static void TakeHits()
{
    const rgm::Params& p = P();
    const double now = Now();
    for (Hit& h : g_hits)
    {
        if (!h.k) continue;
        Hit x = h; h = Hit{};
        wd::SP w{};
        const char* no = "the hit is over 0.5 s old";
        LARGE_INTEGER tq0; QueryPerformanceCounter(&tq0);
        uint8_t* ch = (now - x.t < 0.5) ? Turn(x.k, &w, &no) : nullptr;
        {   // the turn's own cost (the engine's: a full character), and why it failed
            LARGE_INTEGER tq1; QueryPerformanceCounter(&tq1); if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
            g_turnMs += 1000.0 * static_cast<double>(tq1.QuadPart - tq0.QuadPart) / static_cast<double>(g_qpf.QuadPart); ++g_turns;
            if (!ch && no) ++g_turnFail[std::strstr(no, "heap") ? 0 : std::strstr(no, "max_turned") ? 5 : std::strstr(no, "avoidance") ? 1 : std::strstr(no, "going") ? 2 : std::strstr(no, "can't be turned") ? 3 : 4];
        }
        const char* what = x.blast ? "blast" : "run over";
        if (ch)
        {
            const rgm::V3 dirv = x.blast ? rgm::V3{ x.v[0], x.v[1], x.v[2] } : rgm::FromCar(rgm::V3{ x.v[0], x.v[1], x.v[2] }, rgm::V3{ 0, 0, 0 }, p);
            const char* noL = nullptr;
            if (Launch(ch, dirv, true, false, &w, what, &noL, x.blast ? nullptr : &x.car, x.blast ? x.c : nullptr)) continue;
            Say("a pedestrian (%s) turned but not thrown: %s - let go", what, noL ? noL : "?");
            g_stage = "take hits: let go";
            Fn<wd::ClearFlagFn>(wd::FN_CLEARFLAG)(ch, FLAG_TAKENODAMAGE, &wd::kFlagLayer0);
            wd::OrderRelease(ch); AddWalker(w);
        }
        else
        {
            // turn_fail 0 (ragdollfix 12-03): he falls over (the stock knock-down) rather than hopping over the car
            const bool leap = !x.blast && p.overflow && p.turn_fail && PtrOk(x.k) && !(At<uint16_t>(x.k, 0xD2) & 0xD) && !CrowdWhyNot(x.k);
            Say("a pedestrian (%s) not turned: %s%s", what, no, x.blast ? "" : leap ? " - a leap instead" : " - the stock knock-back after all");
            if (leap) { g_stage = "take hits: leap"; Leap(x.k, x.v[0], x.v[2]); ++g_cnt[rgm::rHeap]; }
            else if (!x.blast && PtrOk(x.k) && !(At<uint16_t>(x.k, 0xD2) & 0xD))
            {   // could not turn him: the stock knock-back after all, with the angle it was hit at
                g_stage = "take hits: stock knock-back";
                At<uint32_t>(reinterpret_cast<void*>(g_base), RVA_KHIT_ANGLE) = x.angle;
                Fn<KSwapFn>(FN_KCTXSWAP)(x.k, g_base + FN_KKNOCK);
            }
        }
    }
}

// ------------------------------------------------------------------------------------------ blasts (called by boom.h)
// What a blast did, for boom's one line per explosion.
struct BlastOut { int players, peds; const char* note; };

static BlastOut Blast(const float* c)
{
    BlastOut o{ 0, 0, "" };
    for (int k = 0; k < 3; ++k) sp::g_blastC[k] = c[k];                // spots.h: the people near it run (even with the ragdoll off)
    sp::g_blastMs = GetTickCount() | 1u;
    const rgm::Params& p = P();
    if (!rgm::On(p)) { o.note = " ([ragdoll] off)"; return o; }
    if (g_fault) { o.note = " (ragdoll off after a fault)"; return o; }
    if (!p.in_missions && wd::MissionRunning()) { o.note = " (a story mission runs)"; return o; }
    if (!p.blasts) { o.note = " (blasts = 0)"; return o; }
    if (p.players)
    {
        g_stage = "blast: players";
        for (int i = 0; i < 4; ++i)
        {
            uint8_t* ch = PlayerChar(i);
            // (11-29: a player in the car, or in the stock bail-out just before the wreck blows, was skipped here -
            //  not standing in Default. Now anyone inside the radius is held until he is out and then thrown.)
            if (!PtrOk(ch) || !(At<uint8_t>(ch, 0x320) & 1) || reinterpret_cast<wd::DeadFn>(g_base + wd::FN_DEAD)(ch) || Managed(ch)) continue;
            const rgm::V3 off{ At<float>(ch, 0xA8) - c[0], At<float>(ch, 0xAC) - c[1], At<float>(ch, 0xB0) - c[2] };
            const bool own = InVehicle(ch) || !wd::IsIn(ch, wd::CTX_DEFAULT);
            if (!own && !Throwable(ch, false)) continue;
            const rgm::V3 v = rgm::FromBlast(own ? rgm::OwnCarOffset(off, p) : off, p, true, Rnd() * 6.2831853f);
            if (rgm::Len(v) > 1.0f)
            {
                const double t = Now();
                g_pend[i] = Pend{ true, { v.x, v.y, v.z }, t + 0.12, { c[0], c[1], c[2] }, t + 0.12 + 0.8, own };
                ++o.players;
            }
        }
    }
    if (!p.pedestrians) return o;
    g_stage = "blast: the village people";
    for (int i = 0; i < spm::kMaxPeople; ++i)
    {
        uint8_t* ch = SpotChar(i);
        if (!ch || Managed(ch) || !Throwable(ch, true, true)) continue;
        const rgm::V3 off{ At<float>(ch, 0xA8) - c[0], At<float>(ch, 0xAC) - c[1], At<float>(ch, 0xB0) - c[2] };
        const rgm::V3 v = rgm::FromBlast(off, p);
        if (rgm::Len(v) < 2.0f) continue;
        for (PendX& q : g_pendX)
            if (!q.on)
            {
                wd::SP w{};
                if (!wd::Watch(ch, &w)) break;
                const double t = Now();
                q = PendX{ true, ch, w, { v.x, v.y, v.z }, t + 0.12, t + 0.12 + 0.8, { c[0], c[1], c[2] } };
                ++o.peds;
                break;
            }
    }
    g_stage = "blast: the crowd";
    uint8_t* p1 = wd::RawPlayer(0);
    void* level = (PtrOk(p1) && wd::g_getLevel) ? wd::g_getLevel(p1 + 0x10) : nullptr;
    uint8_t* mgr = PtrOk(level) ? Fn<wd::KMgrFn>(wd::FN_KMGR)(level) : nullptr;
    if (!PtrOk(mgr)) { o.note = " (no crowd manager)"; return o; }
    int room = rgm::Room(g_budget, Now(), p), zones = 0, skipped = 0;
    static bool s_saidSkip = false;
    if (room <= 0) { o.note = " (conversion budget full)"; return o; }
    for (uint8_t* z = At<uint8_t*>(mgr, 0xE0); PtrOk(z) && zones < 64 && room > 0; z = At<uint8_t*>(z, 8), ++zones)
    {
        uint8_t* base = At<uint8_t*>(z, 0x38);
        const int stride = At<int32_t>(z, 0x40), n = At<int32_t>(z, 0x44);
        if (!PtrOk(base) || stride < 0x100 || stride > 0x2000 || n <= 0 || n > 4096) continue;
        for (int i = 0; i < n && room > 0; ++i)
        {
            uint8_t* k = base + static_cast<size_t>(i) * static_cast<size_t>(stride);
            if (At<uint16_t>(k, 0xD2) & 0xD || !PtrOk(At<void*>(k, 0xF8))) continue;
            const rgm::V3 off{ At<float>(k, 0xB0) - c[0], At<float>(k, 0xB4) - c[1], At<float>(k, 0xB8) - c[2] };
            const rgm::V3 v = rgm::FromBlast(off, p);
            if (rgm::Len(v) < 2.0f) continue;
            if (const char* no = CrowdWhyNot(k)) { ++skipped; if (!s_saidSkip) { s_saidSkip = true; Say("a pedestrian near a blast left to the stock reaction: %s", no); } continue; }
            for (Hit& h : g_hits) if (!h.k) { h = Hit{ k, { v.x, v.y, v.z }, 0, Now(), true, CarInfo{}, { c[0], c[1], c[2] } }; --room; ++o.peds; break; }
        }
    }
    return o;
}

// boom.h's entry: a fault in here switches the ragdoll off, not the explosions.
static BlastOut SafeBlast(const float* c)
{
    BlastOut o{ 0, 0, "" };
    if (g_fault) { o.note = " (ragdoll off after a fault)"; return o; }
    const char* volatile stage = g_stage;
    __try { o = Blast(c); }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("a blast"); o.note = " (ragdoll faulted)"; }
    g_stage = stage;
    return o;
}

// ------------------------------------------------------------------------------------------ the PM update
static void Tick(void* pm)
{
    if (PtrOk(pm)) g_pmLast = pm;
    if (g_fault) return;
    static double s_last = 0.0;
    const double now = Now();
    const float dt = s_last > 0.0 ? static_cast<float>(rgm::Clampf(static_cast<float>(now - s_last), 0.0f, 0.1f)) : 0.016f;
    s_last = now;
    __try
    {
        g_stage = "walkers";
        TickWalkers(now);                                                    // ragdollfix2: who is back in the crowd
        const bool any = Active() > 0;
        bool hits = false; for (const Hit& h : g_hits) hits |= h.k != nullptr;
        bool pend = false; for (const Pend& q : g_pend) pend |= q.on;
        for (const PendX& q : g_pendX) pend |= q.on;
        if (!any && !hits && !pend && Blocked()) return;
        g_stage = "take hits";
        if (hits) TakeHits();
        g_stage = "blast: players' throws";
        for (int i = 0; i < 4; ++i)
            if (g_pend[i].on && now >= g_pend[i].due)
            {
                Pend& q = g_pend[i];
                uint8_t* ch = PlayerChar(i);
                const bool can = Throwable(ch, false, true);
                const rgm::PendAct act = rgm::PendStep(now, q.due, q.deadline, can, Blocked());
                if (act == rgm::kPendWait) continue;                          // still getting out of the car
                q.on = false;
                const char* no = act == rgm::kPendDrop ? (Blocked() ? "blocked since the blast"
                    : "not out of the car / not throwable within 0.8 s (in a vehicle, dead, flagged invulnerable, or not in Default / TakeHit)") : nullptr;
                rgm::V3 v{ q.v[0], q.v[1], q.v[2] };
                if (!no && q.own)
                {   // thrown from where he is now, out of the car: away from the wreck and up
                    const rgm::V3 off{ At<float>(ch, 0xA8) - q.c[0], At<float>(ch, 0xAC) - q.c[1], At<float>(ch, 0xB0) - q.c[2] };
                    v = rgm::FromBlast(rgm::OwnCarOffset(off, P()), P(), true, Rnd() * 6.2831853f);
                }
                if (!no && Launch(ch, v, false, true, nullptr, q.own ? "own car's blast" : "blast", &no, nullptr, q.c))
                    g_cool[i] = now + P().cooldown;
                else Say("player %d near a blast not thrown: %s", i + 1, no ? no : "?");
            }
        g_stage = "blast: the village people's throws";
        for (PendX& q : g_pendX)
            if (q.on && now >= q.due)
            {
                const bool there = wd::StillThere(q.w) && PtrOk(q.ch);
                const bool can = there && Throwable(q.ch, true, true);
                if (there && !can && now < q.deadline && !Blocked()) continue;   // (still in the game's own hit reaction)
                q.on = false;
                const char* no = !there ? "gone" : !can ? "not throwable within 0.8 s" : nullptr;
                if (!no && Launch(q.ch, rgm::V3{ q.v[0], q.v[1], q.v[2] }, false, false, &q.w, "a village person near a blast", &no, nullptr, q.c, true))
                    continue;                                            // the throw keeps the watch
                Say("a village person near a blast not thrown: %s", no ? no : "?");
                wd::Unwatch(&q.w);
            }
        g_stage = "car hits on players";
        if (!Blocked()) CarHitsPlayers(pm, dt);
        g_stage = "the crowd: swept car boxes";
        if (!Blocked()) { LARGE_INTEGER t0; QueryPerformanceCounter(&t0); SweepCrowd(pm, dt); AddCostMs(t0); }
        g_stage = "the throws";
        if (Active() > 0) { LARGE_INTEGER t0; QueryPerformanceCounter(&t0); StepThrows(dt, pm); AddCostMs(t0); }
        ++g_costFrames;
        {   // the minute line: what became of the run-overs, and what it cost
            static double s_next = 0.0;
            uint32_t anyCnt = g_leaps + g_cRigid + g_cAnim; for (uint32_t c : g_cnt) anyCnt += c;
            if (s_next == 0.0) s_next = now + 60.0;
            if (now >= s_next)
            {
                s_next = now + 60.0;
                if (anyCnt && P().log)
                {
                    char b[400]; int n = _snprintf_s(b, sizeof(b), _TRUNCATE, "ragdoll: last 60 s: %u rigid, %u anim throws, %u leaps; run-overs:", g_cRigid, g_cAnim, g_leaps);
                    for (int k = 0; k < rgm::rKinds && n > 0 && n < static_cast<int>(sizeof(b)) - 24; ++k)
                        if (g_cnt[k]) n += _snprintf_s(b + n, sizeof(b) - n, _TRUNCATE, " %s %u", rgm::kRefusalName[k], g_cnt[k]);
                    int held = 0, peds = 0; for (const Throw& t : g_th) { held += t.used; peds += t.used && t.ped; }
                    Log("ragdoll: turns: %u (%.2f ms each), failed: heap %u, max_turned %u, avoidance table %u, going / riding %u, not convertible %u, other %u; "
                        "walking off now %d, back in the crowd %u (after %.1f s on average), still characters at walk_max %u, untracked %u\n", g_turns,
                        g_turns ? g_turnMs / g_turns : 0.0, g_turnFail[0], g_turnFail[5], g_turnFail[1], g_turnFail[2], g_turnFail[3], g_turnFail[4],
                        Walking(), g_walkGone, g_walkGone ? g_walkSecs / g_walkGone : 0.0, g_walkTimeout, g_walkLost);
                    Log("%s; found by the stock hook %u (fastest %.1f u/s), by our swept box %u (fastest %.1f u/s); held now %d (%d turned pedestrians); "
                        "cost %.3f ms / frame, %.1f us / body / frame (%u body-frames)\n", b, g_srcStock, g_srcStockTop, g_srcSweep, g_srcSweepTop, held, peds, g_costFrames ? g_costMs / g_costFrames : 0.0,
                        g_bodyFrames ? 1000.0 * g_costMs / g_bodyFrames : 0.0, g_bodyFrames);
                }
                for (uint32_t& c : g_cnt) c = 0;
                g_leaps = g_cRigid = g_cAnim = 0; g_srcStock = g_srcSweep = 0; g_srcStockTop = g_srcSweepTop = 0.0f;
                for (uint32_t& c : g_turnFail) c = 0; g_turnMs = 0.0; g_turns = 0; g_walkGone = g_walkTimeout = g_walkLost = 0; g_walkSecs = 0.0; g_costMs = 0.0; g_costFrames = g_bodyFrames = 0;
            }
        }
        g_stage = "";
    }
    __except (bmf::Capture(GetExceptionInformation())) { FaultOff("the PM update"); }
}

// ------------------------------------------------------------------------------------------ physics: the hooks (game thread)
static void PhysFaultOff(const char* where)
{
    if (!g_physFault)
    {
        g_physFault = true;
        char d[192]; bmf::Describe(d, sizeof(d));
        Log("ragdoll: FAULT in the physics %s: %s - the anim throw for the session (physics = 0 keeps it so)\n", where, d);
    }
    UnregisterAll();
    for (Throw& t : g_th) t.phys = false;
}

// lcudrive's Hook_CharSweep: one of ours? (a pointer compare per character; nothing when nobody flies)
static int SweepMatch(void* phys)
{
    if (!g_nPhys || g_physFault || !phys) return -1;
    for (int i = 0; i < rgm::kMaxThrows; ++i) if (g_physOf[i] == phys) return i;
    return -1;
}

static void SweepPreBody(int i, void* phys, float dt)
{
    Throw& t = g_th[i];
    t.wrote = false;
    if (!t.used || !t.phys || t.ph != rgm::kAir || At<void*>(t.ch, CH_PHYS) != phys) return;
    uint8_t* ph = reinterpret_cast<uint8_t*>(phys);
    const rgp::V P{ At<float>(ph, PH_POS), At<float>(ph, PH_POS + 4) + At<float>(ph, PH_FEET), At<float>(ph, PH_POS + 8) };   // the feet (= the model origin)
    if (!rgp::Fin(P) || !(dt > 0.0f) || !rgp::Fin(dt)) return;
    const rgp::StepOut o = rgp::Pre(t.body, P, dt, t.pp);
    if (t.pp.limbs) rgp::StepLimbs(t.limbs, t.body, dt, t.pp);
    ++t.sweeps;
    if (!o.write) return;
    At<float>(ph, PH_VEL) = o.vP.x; At<float>(ph, PH_VEL + 4) = o.vP.y; At<float>(ph, PH_VEL + 8) = o.vP.z;
    At<uint32_t>(ph, PH_FLAGS) &= ~(PH_STICK | PH_WALK);                 // no snapping to / walking along the ground while ours
    t.pre = P; t.vP = o.vP; t.wrote = true;
}

static void SweepPostBody(int i, void* phys, float dt)
{
    Throw& t = g_th[i];
    if (!t.wrote || !t.phys) return;
    t.wrote = false;
    uint8_t* ph = reinterpret_cast<uint8_t*>(phys);
    const rgp::V post{ At<float>(ph, PH_POS), At<float>(ph, PH_POS + 4) + At<float>(ph, PH_FEET), At<float>(ph, PH_POS + 8) };
    const bool gb = At<void*>(ph, PH_GROUND) != nullptr;
    const uint8_t hit = rgp::Post(t.body, t.pre, post, t.vP, gb, dt, t.pp);
    static int s_trace = 30;                                             // the first steps of the session: engine vs model
    if (s_trace > 0 && P().log && t.sweeps <= 10)
    {
        --s_trace;
        const rgp::V want = t.pre + t.vP * (dt > 0.05f ? 0.05f : dt);
        Log("ragdoll: step %d (dt %.3f): sent y %.2f -> %.2f, got %.2f (x/z off %.2f), vP.y %+.1f, model centre y %.2f, ground body %d, hit %u, drift %.2f\n",
            t.sweeps, dt, t.pre.y, want.y, post.y, std::sqrt((want.x - post.x) * (want.x - post.x) + (want.z - post.z) * (want.z - post.z)),
            t.vP.y, t.body.c.y, gb ? 1 : 0, hit, t.body.drift);
    }
}

// lcudrive's Hook_CharSweep asks: skip the engine's capsule move for this body this step? Then the body is moved
// exactly as the model sent it (position phys+0x90 .. +0x98, the unsmoothed y +0x150, no ground body), with no
// collision - only while the car's hull would hold him (rgp::GhostStep). True = handled.
static bool SweepOwn(int i, void* phys, float dt)
{
    if (i < 0 || i >= rgm::kMaxThrows) return false;
    Throw& t = g_th[i];
    if (!t.used || !t.phys || !t.wrote || t.ph != rgm::kAir || At<void*>(t.ch, CH_PHYS) != phys || !(dt > 0.0f)) return false;
    bool ghost = false;
    __try
    {
        float depth = 0.0f;
        if (t.body.car) rgp::CarNormal(t.body, t.body.c, &depth, t.pp);
        uint8_t* ph = reinterpret_cast<uint8_t*>(phys);
        const float feetY = At<float>(ph, PH_POS + 4) + At<float>(ph, PH_FEET);
        ghost = rgp::GhostStep(t.body, t.body.t, P().ghost_time, depth > 0.0f, feetY, t.startY);
        if (ghost)
        {
            const float d = dt > 0.05f ? 0.05f : dt;
            At<float>(ph, PH_POS) += t.vP.x * d; At<float>(ph, PH_POS + 4) += t.vP.y * d; At<float>(ph, PH_POS + 8) += t.vP.z * d;
            At<float>(ph, 0x150) = At<float>(ph, PH_POS + 4);
            At<void*>(ph, PH_GROUND) = nullptr;
            ++t.ghosts;
        }
    }
    __except (bmf::Capture(GetExceptionInformation())) { ghost = false; PhysFaultOff("ghost step"); }
    return ghost;
}

static void SweepPre(int i, void* phys, float dt)
{
    LARGE_INTEGER t0; QueryPerformanceCounter(&t0);
    ++g_bodyFrames;
    __try { SweepPreBody(i, phys, dt); }
    __except (bmf::Capture(GetExceptionInformation())) { PhysFaultOff("sweep (before)"); }
    AddCostMs(t0);
}
static void SweepPost(int i, void* phys, float dt)
{
    __try { SweepPostBody(i, phys, dt); }
    __except (bmf::Capture(GetExceptionInformation())) { PhysFaultOff("sweep (after)"); }
}

// 0x14049F65C: the body's rows and the translation that turns it about its centre, then the stock copy on.
static void PoseBody(uint8_t* obj)
{
    for (int i = 0; i < rgm::kMaxThrows; ++i)
    {
        if (g_objOf[i] != obj) continue;
        Throw& t = g_th[i];
        if (!t.used || !t.phys || t.ph != rgm::kAir || t.ch + 0x10 != obj) return;
        const rgp::Q q = t.body.q;
        float* r = reinterpret_cast<float*>(t.ch + CH_ROWS);               // = obj+0x1B0: X, Y, Z rows, then the translation
        const rgp::V P{ r[12], r[13], r[14] };                             // the capsule's position, just copied in
        if (!rgp::Fin(P)) return;
        const rgp::V e[3] = { rgp::QRot(q, rgp::V{ 1, 0, 0 }), rgp::QRot(q, rgp::V{ 0, 1, 0 }), rgp::QRot(q, rgp::V{ 0, 0, 1 }) };
        for (int k = 0; k < 3; ++k) { r[4 * k] = e[k].x * t.rowScale; r[4 * k + 1] = e[k].y * t.rowScale; r[4 * k + 2] = e[k].z * t.rowScale; r[4 * k + 3] = 0.0f; }
        const rgp::V o = rgp::Origin(P, q, t.pp);
        r[12] = o.x; r[13] = o.y; r[14] = o.z; r[15] = 1.0f;
        const float h = rgp::HeadingOfFwd(rgp::Norm(rgp::V{ -e[2].x, 0, -e[2].z }, rgp::V{ 0, 0, -1 }));
        if (rgp::Fin(h)) At<float>(t.ch, CH_YAW) = h;                      // the turning step then has nothing to undo
        ++t.poses;
        return;
    }
}

static void __fastcall Hook_PoseProp(uint8_t* obj, bool a, bool b)
{
    InterlockedIncrement(&g_inFlight);
    if (g_nPhys && !g_physFault)
    {
        __try { PoseBody(obj); }
        __except (bmf::Capture(GetExceptionInformation())) { PhysFaultOff("pose"); }
    }
    Fn<PropFn>(FN_POSE_PROP)(obj, a, b);
    InterlockedDecrement(&g_inFlight);
}

// The skeleton's limbs, by joint name ([pose] = the skeleton: +0x7A0 count, +0x7A8 joints of 0x20: +0x10 name,
// +0x18 parent - 0x14033C650 / 0x140ACF290 read them so [P]). Once per throw; the names are logged once.
static void FindJoints(Throw& t, uint8_t* pose)
{
    t.jointsDone = true;
    uint8_t* skel = At<uint8_t*>(pose, 0);
    if (!PtrOk(skel)) return;
    const int n = At<int32_t>(skel, 0x7A0), np = At<uint8_t>(pose, 8);
    uint8_t* arr = At<uint8_t*>(skel, 0x7A8);
    if (n <= 0 || n > 128 || n != np || !PtrOk(arr)) { Say("limbs: the pose does not read as expected (%d joints, pose %d) - no limbs for this one", n, np); return; }
    t.skel = skel;
    char list[700]; int at = 0; list[0] = 0;
    for (int j = 0; j < n; ++j)
    {
        const char* nm = At<const char*>(arr, j * 0x20 + 0x10);
        if (!PtrOk(nm)) continue;
        const int slot = rgp::LimbOf(rgp::ClassifyJoint(nm));
        if (slot >= 0 && t.joint[slot] < 0) t.joint[slot] = static_cast<int8_t>(j);
        if (!g_jointsLogged && at < 640)
            at += _snprintf_s(list + at, sizeof(list) - at, _TRUNCATE, "%d %.20s(%d)%s ", j, nm, At<uint8_t>(arr, j * 0x20 + 0x18),
                              slot >= 0 ? "*" : "");
    }
    if (!g_jointsLogged && P().log)
    {
        g_jointsLogged = true;
        Log("ragdoll: skeleton %d joints (name(parent), * = a limb we drive): %s\n", n, list);
        Log("ragdoll: limbs: leg L %d R %d, arm L %d R %d, head %d\n", t.joint[0], t.joint[1], t.joint[2], t.joint[3], t.joint[4]);
    }
}

static void LimbsBody(uint8_t* inst, uint8_t* pose)
{
    for (int i = 0; i < rgm::kMaxThrows; ++i)
    {
        if (g_animOf[i] != inst) continue;
        Throw& t = g_th[i];
        if (!t.used || !t.phys || t.ph != rgm::kAir || !t.pp.limbs || !PtrOk(pose)) return;
        if (!t.jointsDone) FindJoints(t, pose);
        uint8_t* skel = At<uint8_t*>(pose, 0);
        if (!t.skel || skel != t.skel) return;
        uint8_t* arr = At<uint8_t*>(skel, 0x7A8);
        uint8_t* loc = At<uint8_t*>(pose, 0x60);
        const int n = At<uint8_t>(pose, 8);
        if (!PtrOk(arr) || !PtrOk(loc)) return;
        auto qOf = [&](int j) { const float* f = reinterpret_cast<const float*>(loc + j * 0x20); return rgp::Q{ f[0], f[1], f[2], f[3] }; };
        const int order = P().limb_order, sign = P().limb_sign;
        for (int k = 0; k < rgp::kLimbs; ++k)
        {
            const int j = t.joint[k];
            if (j < 0 || j >= n) continue;
            // the joint's parent in the model frame: the local rotations up the chain
            rgp::Q par{ 0, 0, 0, 1 };
            int c = At<uint8_t>(arr, j * 0x20 + 0x18), guard = 0;
            int chain[32]; int nc = 0;
            while (c >= 0 && c < n && nc < 32 && guard++ < 32) { chain[nc++] = c; const int up = At<uint8_t>(arr, c * 0x20 + 0x18); if (up == c) break; c = up; }
            for (int m = nc - 1; m >= 0; --m) par = rgp::QMul(par, qOf(chain[m]));
            const rgp::Q ql = qOf(j);
            const rgp::Q rm = rgp::LimbRot(t.limbs, k, t.pp, sign);                       // the hinge, model frame
            const rgp::V axM{ rm.x, rm.y, rm.z };
            rgp::Q nq;
            if (order == 0)
            {
                const rgp::V ax = rgp::QRot(rgp::QConj(par), axM);                     // in the parent's frame
                nq = rgp::QMul(rgp::Q{ ax.x, ax.y, ax.z, rm.w }, ql);
            }
            else
            {
                const rgp::V ax = rgp::QRot(rgp::QConj(rgp::QMul(par, ql)), axM);      // in the joint's own frame
                nq = rgp::QMul(ql, rgp::Q{ ax.x, ax.y, ax.z, rm.w });
            }
            nq = rgp::QNorm(nq);
            alignas(16) float qp[8];
            const float* src = reinterpret_cast<const float*>(loc + j * 0x20);
            qp[0] = nq.x; qp[1] = nq.y; qp[2] = nq.z; qp[3] = nq.w; qp[4] = src[4]; qp[5] = src[5]; qp[6] = src[6]; qp[7] = src[7];
            Fn<SetJointFn>(FN_SETJOINT)(pose, static_cast<uint8_t>(j), qp);
        }
        ++t.limbWrites;
        return;
    }
}

static void __fastcall Hook_Limbs(uint8_t* inst, float dt, uint8_t* pose)
{
    InterlockedIncrement(&g_inFlight);
    Fn<LimbsOrigFn>(FN_LIMBS_ORIG)(inst, dt, pose);                     // the stock step first: ours is the last word
    if (g_nPhys && !g_physFault)
    {
        __try { LimbsBody(inst, pose); }
        __except (bmf::Capture(GetExceptionInformation())) { PhysFaultOff("limbs"); }
    }
    InterlockedDecrement(&g_inFlight);
}

static void Init(uintptr_t base, const char* iniPath)
{
    LoadIni(iniPath);
    sp::g_heldElsewhere = &Managed;                                      // spots.h: no orders to a person being thrown
    g_pKnock.replacement = reinterpret_cast<void*>(&Hook_KrawlieKnock);
    const bool ok = ApplyPatchRegs(base, g_pKnock);
    g_pProp.replacement = reinterpret_cast<void*>(&Hook_PoseProp);
    g_pLimbs.replacement = reinterpret_cast<void*>(&Hook_Limbs);
    const bool okP = ApplyPatch(base, g_pProp);
    const bool okL = okP && ApplyPatch(base, g_pLimbs);
    const bool okD = ApplyJmp(base, g_pDodge, reinterpret_cast<void*>(&Hook_KrawlieCtx));
    g_pApproach.replacement = reinterpret_cast<void*>(&Hook_Approach);
    const bool okA = ApplyPatch(base, g_pApproach);
    Log("ragdoll: [ragdoll] %s, strength %.2f, physics %d; crowd run-over patch %s; rigid-body pose patch %s, limbs patch %s\n",
        P().enable ? "on" : "off", P().strength, P().physics, ok ? "ok" : "NO (pedestrians: stock)", okP ? "ok" : "NO (the anim throw)",
        okL ? "ok" : "NO (no limbs)");
    Log("ragdoll: crowd dodge gates: approaching car %s, jump %s (dodge_gate %d: view %.0f deg, chance %.2f, within %.1f s)\n",
        okA ? "in" : "NOT in (stock dodges)", okD ? "in" : "not in", P().dodge_gate,
        P().dodge_view_deg, P().dodge_chance, P().dodge_distance_scale);
}

static void Uninstall(uintptr_t base)
{
    UnregisterAll();
    RemoveJmp(base, g_pDodge);
    RemovePatch(base, g_pApproach);
    RemovePatch(base, g_pLimbs);
    RemovePatch(base, g_pProp);
    RemovePatch(base, g_pKnock);
    for (Throw& t : g_th)                                                // memory only: no engine calls off the game thread
    {
        const bool alive = t.used && (!(t.ped || t.ext) || wd::StillThere(t.watch)) && PtrOk(t.ch);
        if (t.used && t.phys) HandBack(t, alive);                         // upright rows (a tilt would stay otherwise)
        if (alive && t.knocked)
            if (uint8_t* cd = At<uint8_t*>(t.ch, 0x640)) if (PtrOk(cd)) At<float>(cd, 0x29C) = -1.0f;
    }
}

} // namespace rg
