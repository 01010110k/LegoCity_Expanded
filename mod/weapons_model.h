// =============================================================================================
//  weapons_model.h - [weapons] the pure logic (no game memory): parameters, the weapon table, the cycle and
//  fire buttons, the melee combo, the hit tests (segment against a sphere / a car's box), the auto-aim, the
//  shot pool and the budgets. weapons.h does the engine calls; test\weapons_harness.cpp checks this file.
//  Notes 99.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace wpnm {

static inline float Clamp(float v, float lo, float hi) { return !(v == v) ? lo : (v < lo ? lo : (v > hi ? hi : v)); }
static inline int   ClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ------------------------------------------------------------------------------------------ the weapons
enum Kind : uint8_t { kNone = 0, kGun = 1, kRocket = 2, kMelee = 3 };
enum Weapon : uint8_t { wNone = 0, wPistol = 1, wRifle = 2, wStud = 3, wRocket = 4, wBat = 5, kWeapons = 6 };

struct Def
{
    const char* name;         // for the log
    Kind  kind;
    float interval;           // s between shots / swings (held fire repeats at this rate)
    int   breakHits;          // hits on one pedestrian that break him apart (1 = every hit)
    float carPush;            // u/s a hit gives a car along the shot
    int   carHitsPerDamage;   // hits on one car per point of the game's own damage (MAXHEALTH is 4 for most)
    float hitRadius;          // u: the shot's own radius against a person (centre 0.7 u above his feet)
};

static const Def kDefs[kWeapons] = {
    { "none",          kNone,   0.0f,  0, 0.0f, 0, 0.0f },
    { "blaster",       kGun,    0.28f, 1, 2.5f, 2, 0.45f },
    { "blaster rifle", kGun,    0.14f, 1, 3.5f, 1, 0.45f },
    { "stud blaster",  kGun,    0.10f, 3, 1.5f, 3, 0.50f },
    { "rocket",        kRocket, 1.10f, 1, 0.0f, 0, 0.80f },
    { "bat",           kMelee,  0.42f, 3, 5.0f, 2, 0.0f  },
};

// ------------------------------------------------------------------------------------------ parameters
struct Params
{
    int   enable          = 1;
    int   friendly_fire   = 0;      // 0: players never hit each other; 1: a hit knocks the other player down, nothing more
    int   in_missions     = 0;      // weapons while a story mission runs (0 = holstered then)
    int   block_pad       = 1;      // hide the cycle button (and the trigger while firing) from the game on foot
    uint32_t pad_cycle    = 0x0002; // XInput bits (DDOWN): tap = next weapon, hold `holster_hold` s = put it away
    int   pad_fire        = 2;      // 1 = LT, 2 = RT (the trigger fires)
    float trigger         = 0.35f;  // trigger travel that counts as pressed (0 .. 1)
    float holster_hold    = 0.5f;   // s
    int   key_cycle       = 'G';    // Ctrl+Alt+<key> cycles for the keyboard player
    int   key_fire        = 'K';    // Ctrl+Alt+<key> held fires for the keyboard player
    int   allowed         = 0x3E;   // bit per weapon (1 << Weapon) in the cycle: all five
    float range           = 45.0f;  // u: a gun shot's reach (the game's bolt also ends on a wall)
    float auto_aim_deg    = 12.0f;  // a target within this cone of your facing is aimed at (0 = straight ahead)
    float auto_aim_range  = 30.0f;  // u
    float muzzle_height   = 0.15f;  // u above the shooter's capsule centre (about the hips; weapons2)
    float muzzle_ahead    = 0.12f;  // u ahead along the facing
    int   muzzle_fix      = 1;      // the game's bolt starts where we say (bolt+0x128 rewritten after the fire call)
    float target_up       = 0.5f;   // u above a pedestrian's feet: his chest, the aim point and the hit sphere's centre
    int   max_shots       = 12;     // live shots of ours, all players (the pool)
    int   max_defeats     = 6;      // pedestrians broken apart per `defeat_window` s (on top of [ragdoll]'s own budget)
    float defeat_window   = 10.0f;
    int   defeat_mode     = 1;      // 1: the game's own character death (Kill, as Damage does it); 0: thrown + bricks + studs, he gets up
    int   brick_burst     = 1;      // the game's death debris (ExplodeOrange / Explode) where someone breaks apart
    float burst_scale     = 1.0f;
    int   studs           = 25;     // stud value dropped where a pedestrian breaks apart (0 = none)
    float stud_spread     = 1.0f;
    float hit_push        = 1.5f;   // u/s: a gun hit that does not break someone (a stumble and a knockdown)
    float defeat_push     = 2.5f;   // u/s: breaking apart - a small pop along the shot (also the cap while he dies)
    float defeat_lift     = 1.0f;   // u/s up when breaking apart (and its cap)
    float bat_push        = 3.5f;   // u/s: a bat hit short of the combo
    float bat_strong_push = 6.5f;   // u/s: a charged swing (a moderate throw)
    float melee_reach     = 1.9f;   // u
    float melee_cone_deg  = 75.0f;  // half-angle
    float melee_delay     = 0.18f;  // s from the swing to the hit
    float combo_window    = 1.2f;   // s between hits that still counts as a combo
    float charge_time     = 0.6f;   // s held before release = a strong swing (breaks at once)
    float rocket_speed    = 22.0f;  // the rocket bolt type's speed while weapons are on (0 = the data's own)
    float rocket_radius   = 6.0f;   // u: people thrown, cars shoved
    float rocket_break    = 3.0f;   // u: people broken apart, cars set off (the game's own fuse)
    float rocket_shake    = 2.5f;
    float rocket_fire     = 0.9f;   // the car fireball prefab's scale at the impact (0 = none)
    int   rocket_shock    = 1;      // the game's explosion system (props / loose bodies) - only when no player is in reach, or friendly_fire
    int   kill_bolt       = 1;      // end the game's bolt where our test hit (its age = its lifetime, the engine's own idiom)
    int   anims           = 1;      // shoot / swing animations on the shooter
    int   log             = 1;
};

inline Params Sanitize(Params p)
{
    p.enable = p.enable ? 1 : 0;           p.friendly_fire = p.friendly_fire ? 1 : 0;
    p.in_missions = p.in_missions ? 1 : 0; p.block_pad = p.block_pad ? 1 : 0;
    p.pad_cycle &= 0xFF3Fu;                if (!p.pad_cycle) p.pad_cycle = 0x0002;   // never LS / RS (sprint, the cheat wheel)
    p.pad_fire = ClampI(p.pad_fire, 1, 2);
    p.trigger = Clamp(p.trigger, 0.05f, 0.95f);
    p.holster_hold = Clamp(p.holster_hold, 0.2f, 3.0f);
    p.key_cycle = ClampI(p.key_cycle, 0, 0xFE); p.key_fire = ClampI(p.key_fire, 0, 0xFE);
    p.allowed &= 0x3E;                     if (!p.allowed) p.allowed = 0x3E;
    p.range = Clamp(p.range, 5.0f, 120.0f);
    p.auto_aim_deg = Clamp(p.auto_aim_deg, 0.0f, 30.0f);
    p.auto_aim_range = Clamp(p.auto_aim_range, 0.0f, 80.0f);
    p.muzzle_height = Clamp(p.muzzle_height, -0.5f, 1.0f); p.muzzle_ahead = Clamp(p.muzzle_ahead, 0.0f, 1.0f);
    p.muzzle_fix = p.muzzle_fix ? 1 : 0;   p.target_up = Clamp(p.target_up, 0.1f, 1.2f);
    p.max_shots = ClampI(p.max_shots, 1, 24);
    p.max_defeats = ClampI(p.max_defeats, 0, 8);
    p.defeat_window = Clamp(p.defeat_window, 1.0f, 60.0f);
    p.defeat_mode = p.defeat_mode ? 1 : 0;
    p.brick_burst = p.brick_burst ? 1 : 0; p.burst_scale = Clamp(p.burst_scale, 0.2f, 3.0f);
    p.studs = ClampI(p.studs, 0, 500);     p.stud_spread = Clamp(p.stud_spread, 0.0f, 5.0f);
    p.hit_push = Clamp(p.hit_push, 0.0f, 6.0f);
    p.defeat_push = Clamp(p.defeat_push, 0.0f, 3.0f); p.defeat_lift = Clamp(p.defeat_lift, 0.0f, 2.0f);
    p.bat_push = Clamp(p.bat_push, 0.0f, 8.0f);   p.bat_strong_push = Clamp(p.bat_strong_push, 0.0f, 12.0f);
    p.melee_reach = Clamp(p.melee_reach, 0.8f, 4.0f);
    p.melee_cone_deg = Clamp(p.melee_cone_deg, 20.0f, 120.0f);
    p.melee_delay = Clamp(p.melee_delay, 0.0f, 0.6f);
    p.combo_window = Clamp(p.combo_window, 0.3f, 3.0f);
    p.charge_time = Clamp(p.charge_time, 0.2f, 3.0f);
    p.rocket_speed = Clamp(p.rocket_speed, 0.0f, 60.0f);
    p.rocket_radius = Clamp(p.rocket_radius, 1.0f, 15.0f);
    p.rocket_break = Clamp(p.rocket_break, 0.0f, p.rocket_radius);
    p.rocket_shake = Clamp(p.rocket_shake, 0.0f, 6.0f);
    p.rocket_fire = Clamp(p.rocket_fire, 0.0f, 2.0f);
    p.rocket_shock = p.rocket_shock ? 1 : 0; p.kill_bolt = p.kill_bolt ? 1 : 0;
    p.anims = p.anims ? 1 : 0;             p.log = p.log ? 1 : 0;
    return p;
}

// ------------------------------------------------------------------------------------------ vectors
struct V { float x, y, z; };
inline V operator+(V a, V b) { return V{ a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V operator-(V a, V b) { return V{ a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V operator*(V a, float s) { return V{ a.x * s, a.y * s, a.z * s }; }
inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(V a) { return std::sqrt(Dot(a, a)); }
inline V Norm(V a, V fallback) { const float l = Len(a); return (l > 1e-6f && l == l) ? a * (1.0f / l) : fallback; }

// The parameter t in [0, 1] of the segment a..b closest to point c, and the squared distance there.
inline float SegPointDist2(V a, V b, V c, float* tOut)
{
    const V ab = b - a;
    const float l2 = Dot(ab, ab);
    float t = l2 > 1e-9f ? Dot(c - a, ab) / l2 : 0.0f;
    t = Clamp(t, 0.0f, 1.0f);
    const V q = a + ab * t - c;
    if (tOut) *tOut = t;
    return Dot(q, q);
}

// Does the segment a..b pass within r of the sphere centre c? t = where along it (first approach).
inline bool SegSphere(V a, V b, V c, float r, float* t)
{
    return SegPointDist2(a, b, c, t) <= r * r;
}

// The segment a..b against a box (centre, unit axes, half extents, plus a margin): slab test in box space.
// t = the entry parameter in [0, 1]. A segment starting inside the box hits at t = 0.
inline bool SegBox(V a, V b, V centre, V ax, V ay, V az, float hx, float hy, float hz, float margin, float* tOut)
{
    const V d = b - a, o = a - centre;
    const float lo[3] = { Dot(o, ax), Dot(o, ay), Dot(o, az) };
    const float ld[3] = { Dot(d, ax), Dot(d, ay), Dot(d, az) };
    const float h[3] = { hx + margin, hy + margin, hz + margin };
    float t0 = 0.0f, t1 = 1.0f;
    for (int i = 0; i < 3; ++i)
    {
        if (std::fabs(ld[i]) < 1e-9f) { if (lo[i] < -h[i] || lo[i] > h[i]) return false; continue; }
        float ta = (-h[i] - lo[i]) / ld[i], tb = (h[i] - lo[i]) / ld[i];
        if (ta > tb) { const float s = ta; ta = tb; tb = s; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return false;
    }
    if (tOut) *tOut = t0;
    return true;
}

// ------------------------------------------------------------------------------------------ aiming
// Is the target at `to` (from the shooter's muzzle) inside the aim cone around `fwd` (unit, horizontal) and in
// range? score = the angle in degrees (smaller is better), -1 = not a candidate.
inline float AimScore(V fwd, V to, float coneDeg, float range)
{
    const float d = Len(to);
    if (!(d > 0.3f) || d > range || coneDeg <= 0.0f) return -1.0f;
    const float c = Clamp(Dot(fwd, to * (1.0f / d)), -1.0f, 1.0f);
    const float deg = std::acos(c) * 57.2957795f;
    return deg <= coneDeg ? deg : -1.0f;
}

// The shot direction: at the chosen target (unit), else the facing tilted level.
inline V AimDir(V fwd, bool haveTarget, V to)
{
    const V level = Norm(V{ fwd.x, 0.0f, fwd.z }, V{ 0, 0, -1 });
    return haveTarget ? Norm(to, level) : level;
}

// Facing from the character's rows: forward = -row Z (the rows are X, Y, Z back, scaled).
inline V FacingFromRowZ(V rowZ) { return Norm(V{ -rowZ.x, 0.0f, -rowZ.z }, V{ 0, 0, -1 }); }

// Melee: is a person at `to` (from the swinger, horizontal) inside the swing's reach and cone?
inline bool InSwing(V fwd, V to, float reach, float coneDeg)
{
    const V h{ to.x, 0.0f, to.z };
    const float d = Len(h);
    if (d > reach || std::fabs(to.y) > 1.6f) return false;
    if (d < 0.35f) return true;
    return Dot(fwd, h * (1.0f / d)) >= std::cos(coneDeg * 0.0174532925f);
}

// ------------------------------------------------------------------------------------------ the buttons
// One player's input step. cycleDown / fireDown = held now. Out: next = cycle one weapon on, holster = put it
// away, fire = a shot / swing starts now, release = a held melee swing let go (strong if held >= charge_time).
struct Buttons { bool cycle, fire; double cycleT, fireT, lastShot; bool holstered; };
struct Press { bool next, holster, fire, charged; };

inline Press ButtonStep(Buttons& b, bool cycleDown, bool fireDown, double now, Weapon w, const Params& p)
{
    Press o{ false, false, false, false };
    if (cycleDown && !b.cycle) { b.cycleT = now; b.holstered = false; }
    if (cycleDown && b.cycle && !b.holstered && now - b.cycleT >= p.holster_hold) { o.holster = true; b.holstered = true; }
    if (!cycleDown && b.cycle && !b.holstered && now - b.cycleT < p.holster_hold) o.next = true;   // a tap: on release
    b.cycle = cycleDown;
    const Def& d = kDefs[w < kWeapons ? w : 0];
    if (d.kind == kMelee)
    {   // a swing on release; held past charge_time = a strong one
        if (fireDown && !b.fire) b.fireT = now;
        if (!fireDown && b.fire && now - b.lastShot >= d.interval)
        {
            o.fire = true; o.charged = now - b.fireT >= p.charge_time; b.lastShot = now;
        }
    }
    else if (d.kind != kNone && fireDown && now - b.lastShot >= d.interval)
    {
        o.fire = true; b.lastShot = now;
    }
    b.fire = fireDown;
    return o;
}

// The next allowed weapon after w (wraps through none).
// The game's own pad block bits for the D-pad (lcudrive.cpp BlockPad: up 1, right 2, down 4, left 8) from XInput bits.
inline uint32_t GameDpadBits(uint32_t x)
{
    return ((x & 0x0001) ? 0x1u : 0u) | ((x & 0x0008) ? 0x2u : 0u) | ((x & 0x0002) ? 0x4u : 0u) | ((x & 0x0004) ? 0x8u : 0u);
}

inline Weapon NextWeapon(Weapon w, int allowed)
{
    for (int i = 1; i <= kWeapons; ++i)
    {
        const int n = (w + i) % kWeapons;
        if (n == wNone || (allowed & (1 << n))) return static_cast<Weapon>(n);
    }
    return wNone;
}

// ------------------------------------------------------------------------------------------ melee combo
// Hits within combo_window count up; the breakHits-th one breaks apart (a charged swing is a moderate throw,
// it does not break: weapons2).
struct Combo { int n; double t; };
inline bool ComboHit(Combo& c, double now, bool charged, int breakHits, const Params& p)
{
    (void)charged;
    if (now - c.t > p.combo_window) c.n = 0;
    c.t = now;
    ++c.n;
    if (c.n >= breakHits) { c.n = 0; return true; }
    return false;
}

// The knock a hit gives someone it does not break: along the shot / swing at `push`, a third of it up; at least
// 1.05 u/s ([ragdoll] refuses a throw under 1 u/s). 0 = no knock.
inline V KnockVel(V dir, float push)
{
    if (!(push > 0.0f)) return V{ 0, 0, 0 };
    const float s = push < 1.05f ? 1.05f : push;
    const V h = Norm(V{ dir.x, 0.0f, dir.z }, V{ 0, 0, -1 });
    return V{ h.x * s, s * 0.35f, h.z * s };
}

// Breaking apart: the small pop, and the cap on his velocity while the death runs (whatever the death itself adds).
inline V DefeatVel(V dir, const Params& p)
{
    const V h = Norm(V{ dir.x, 0.0f, dir.z }, V{ 0, 0, -1 });
    return V{ h.x * p.defeat_push, p.defeat_lift, h.z * p.defeat_push };
}
inline V CapDying(V v, const Params& p)
{
    if (!(v.x == v.x) || !(v.y == v.y) || !(v.z == v.z)) return V{ 0, 0, 0 };
    const float hs = std::sqrt(v.x * v.x + v.z * v.z);
    if (hs > p.defeat_push && hs > 0.0f) { const float k = p.defeat_push / hs; v.x *= k; v.z *= k; }
    if (v.y > p.defeat_lift) v.y = p.defeat_lift;
    return v;
}

// The muzzle: hips height (the capsule centre, -[phys+0x13C] above the feet; 0.45 u if unreadable) plus
// muzzle_height, muzzle_ahead along the facing.
inline V Muzzle(V feet, float capCentre, V fwd, const Params& p)
{
    const float c = (capCentre > 0.1f && capCentre < 1.5f) ? capCentre : 0.45f;
    return V{ feet.x + fwd.x * p.muzzle_ahead, feet.y + c + p.muzzle_height, feet.z + fwd.z * p.muzzle_ahead };
}

// ------------------------------------------------------------------------------------------ the shot pool
// Our live bolts: the game owns them; we remember which are ours (pointer + when + whose + what) for the bolt
// update hook. An entry is forgotten past its lifetime + 1 s, or when we end it.
struct Shot { void* bolt; double t0; float life; int8_t player; uint8_t weapon; bool spent; V last; };
struct Pool { Shot s[24]; };

inline int PoolLive(const Pool& p, double now)
{
    int n = 0;
    for (const Shot& s : p.s) if (s.bolt && now - s.t0 <= s.life + 1.0) ++n;
    return n;
}
inline Shot* PoolFind(Pool& p, const void* bolt, double now)
{
    if (!bolt) return nullptr;
    for (Shot& s : p.s) if (s.bolt == bolt && now - s.t0 <= s.life + 1.0) return &s;
    return nullptr;
}
inline Shot* PoolAdd(Pool& p, void* bolt, double now, float life, int player, Weapon w, V at, int cap)
{
    if (!bolt || PoolLive(p, now) >= cap) return nullptr;
    Shot* slot = nullptr;
    for (Shot& s : p.s) { if (s.bolt == bolt) { slot = &s; break; } }          // a reused bolt object: replace
    if (!slot) for (Shot& s : p.s) if (!s.bolt || now - s.t0 > s.life + 1.0) { slot = &s; break; }
    if (!slot) return nullptr;
    *slot = Shot{ bolt, now, life, static_cast<int8_t>(player), static_cast<uint8_t>(w), false, at };
    return slot;
}

// ------------------------------------------------------------------------------------------ budgets
struct Budget { double t[8]; int n; };
inline int Room(const Budget& b, double now, int maxN, float window)
{
    int used = 0;
    for (int i = 0; i < b.n; ++i) if (now - b.t[i] < window) ++used;
    const int r = maxN - used;
    return r > 0 ? r : 0;
}
inline void Note(Budget& b, double now, float window)
{
    int w = 0;
    for (int i = 0; i < b.n; ++i) if (now - b.t[i] < window) b.t[w++] = b.t[i];
    b.n = w;
    if (b.n < 8) b.t[b.n++] = now;
}

// Hits on one target (a pedestrian or a car), remembered for a few seconds: does this hit break / damage it?
struct Tally { const void* who; int n; double t; };
struct Tallies { Tally a[16]; };
inline int TallyHit(Tallies& ts, const void* who, double now, float keep = 4.0f)
{
    Tally* slot = nullptr; Tally* oldest = &ts.a[0];
    for (Tally& t : ts.a)
    {
        if (t.who == who && now - t.t <= keep) { slot = &t; break; }
        if (t.t < oldest->t) oldest = &t;
    }
    if (!slot) { slot = oldest; *slot = Tally{ who, 0, now }; }
    slot->t = now;
    return ++slot->n;
}

// ------------------------------------------------------------------------------------------ the rocket
// What a rocket does to a pedestrian / car at distance d: 2 = break / set off, 1 = throw / shove, 0 = nothing.
inline int RocketEffect(float d, const Params& p)
{
    if (!(d == d) || d > p.rocket_radius) return 0;
    return d <= p.rocket_break ? 2 : 1;
}

// The throw a rocket gives at offset `off` (from the blast): outward + up, linear falloff, 14 / 8 u/s at the centre.
inline V RocketThrow(V off, const Params& p)
{
    const float d = Len(off);
    if (!(d == d) || d >= p.rocket_radius) return V{ 0, 0, 0 };
    const float f = 1.0f - d / p.rocket_radius;
    const V h = Norm(V{ off.x, 0.0f, off.z }, V{ 1, 0, 0 });
    return V{ h.x * 14.0f * f, 3.0f + 5.0f * f, h.z * 14.0f * f };
}

// The death block Damage hands to the Kill core (0x14079AD00, Notes 99 section 2.4): 0x38 bytes. heading = the
// u16 angle from the attacker to the victim (atan2(dx, dz) * 10430.4, as Damage computes it at 0x14079D3ED).
#pragma pack(push, 1)
struct DeathBlock
{
    uint64_t z0, z1;      // +0x00, +0x08
    int32_t  one0;        // +0x10
    float    f1a, f1b;    // +0x14, +0x18 = 1.0
    int32_t  one1;        // +0x1C
    const int16_t* head;  // +0x20 (Damage: a pointer to its stack word, or null)
    float    g;           // +0x28 = *(float*)0x141C96074
    uint8_t  b1;          // +0x2C = 1
    uint8_t  pad0[3];
    float    f30;         // +0x30 = 30
    uint8_t  b0;          // +0x34 = 0
    uint8_t  pad1[3];
};
#pragma pack(pop)
static_assert(sizeof(DeathBlock) == 0x38, "the Kill core copies 0x38 bytes");

inline DeathBlock MakeDeathBlock(const int16_t* head, float g)
{
    DeathBlock b;
    std::memset(&b, 0, sizeof(b));
    b.one0 = 1; b.f1a = 1.0f; b.f1b = 1.0f; b.one1 = 1; b.head = head; b.g = g; b.b1 = 1; b.f30 = 30.0f; b.b0 = 0;
    return b;
}

inline int16_t HeadingU16(float dx, float dz)
{
    const float a = std::atan2(dx, dz) * 10430.4f;
    return static_cast<int16_t>(static_cast<int32_t>(a));
}

} // namespace wpnm
