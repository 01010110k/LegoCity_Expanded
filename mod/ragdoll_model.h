// =============================================================================================
//  ragdoll_model.h - [ragdoll] the pure logic (no game memory): parameters, the launch a car hit or a
//  blast gives, the car-hit test, the phase machine with its watchdog, and the budget. ragdoll.h does
//  the engine calls; test\ragdoll_harness.cpp checks this file. Notes 90 section 5.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>

namespace rgm {

static const int kMaxThrows = 32;   // people in the air / lying at once, at most (the arrays' size)

struct Params
{
    int   enable        = 1;
    float strength      = 1.0f;   // master, 0 .. 2 (0 = the stock reactions)
    int   car_hits      = 1;      // a moving car hitting someone on foot throws them
    int   blasts        = 1;      // a car explosion throws people near it ([explosions] radius)
    int   pedestrians   = 1;      // crowd pedestrians: turned into characters for the throw, then let go
    int   players       = 1;      // players 1 .. 4 too
    float min_speed     = 4.0f;   // u/s of the car toward the person before it throws them
    float transfer      = 0.75f;  // share of the car's speed the person takes
    float lift          = 3.5f;   // u/s up at full_speed and above (scaled down to 35 % for a slow car) ...
    float lift_per      = 0.25f;  // ... plus this share of the car's speed
    float full_speed    = 12.0f;  // u/s: a car at this speed or more gives the whole `lift`
    float blast_speed   = 12.0f;  // u/s outward at the blast's centre (falloff 1 - (d/R)^2 to its radius)
    float blast_lift    = 9.0f;   // u/s up at the centre
    float blast_radius  = 8.0f;   // u
    float player_boost  = 1.35f;  // a player's blast throw is this much stronger (reads as a flight, not a stumble)
    float player_min    = 0.45f;  // a player anywhere inside the radius gets at least this share of the centre's throw
    float max_speed     = 32.0f;  // u/s, any throw (a car hit: also at most 1.3 x the car's speed + 1)
    float spin          = 720.0f; // deg/s of heading spin in the air, at full strength
    float tumble_every  = 0.45f;  // s: the knock-over anim is forced again this often while in the air (0 = once)
    float down_npc      = 1.5f;   // s lying before the stock get-up
    float down_player   = 1.2f;   // s (JUMP gets a player up sooner, stock)
    float car_box       = 0.05f;  // u: the players' car-hit test fires at this gap (+ one frame's closing) from the car's real box
    int   max_active    = 24;     // people being thrown at once (rigid bodies; the rest of a crowd: overflow leaps)
    int   max_converts  = 24;     // pedestrians turned into characters per window
    float convert_window = 4.0f;  // s
    float cooldown      = 2.5f;   // s before the same player can be thrown again
    int   in_missions   = 0;      // 0 = off while a story mission runs
    int   log           = 1;
    // physics = 1: the rigid-body ragdoll (ragdoll_phys.h, Notes 90 section 7); 0 = the anim throw above
    int   physics       = 1;
    float gravity       = 0.0f;   // u/s^2 (0 = the character's own, ch+0x200)
    float drag          = 0.15f;  // 1/s, linear
    float ang_drag      = 0.3f;   // 1/s, the tumble in the air
    float restitution   = 0.3f;   // the ground's bounce
    float friction      = 0.6f;   // the ground's (Coulomb) friction
    float wall_restitution = 0.25f;
    float car_restitution = 0.15f;
    float car_friction  = 0.5f;   // the car's bonnet / roof dragging him along
    float body_width    = 0.6f;   // u, the minifigure's box
    float body_height   = 1.1f;
    float body_depth    = 0.36f;
    float spin_k        = 0.35f;  // share of the rigid-body spin a hit gives (capped at `spin` deg/s)
    float roll_damp     = 1.5f;   // 1/s, the tumble on the ground
    float rest_speed    = 0.9f;   // u/s and ...
    float rest_spin     = 2.5f;   // ... rad/s below which, on the ground for 0.25 s, he lies down
    float max_air       = 3.0f;   // s, then he lies down wherever he is
    float max_air_player = 2.0f;
    float hold          = 0.5f;   // s lying flat (the body's own pose) before the stock knockdown / get-up
    float hold_player   = 0.25f;
    float carry         = 1.1f;   // a car hit: ahead of the car at this x its speed (it never catches him)
    float side_k        = 0.35f;  // sideways share for a glancing hit
    int   vault         = 1;      // the bonnet roll for a low centred hit at vault_min .. vault_max u/s
    float vault_min     = 5.0f;
    float vault_max     = 15.0f;
    float vault_along   = 0.45f;  // his speed along the car (it passes under him)
    float vault_chance  = 0.6f;   // 0 .. 1 of those hits
    float bumper_dy     = -0.3f;  // u from the car's centre to where its bumper strikes
    int   limbs         = 1;      // legs, arms and head as damped hinges on the torso
    float limb_damp     = 2.5f;   // 1/s
    float limb_gain     = 1.0f;
    float leg_fwd       = 85.0f;  // deg
    float leg_back      = 35.0f;
    float head_max      = 60.0f;
    int   limb_order    = 0;      // 0: rotation in the parent's frame (r x q), 1: in the joint's (q x r) - see the log's joint lines
    int   limb_sign     = 1;      // 1 / -1: the hinges' direction
    float lie_yaw       = 0.0f;   // deg added to the heading the get-up gets after lying flat
    float max_up        = 6.5f;   // u/s: the most any throw goes up (a car hit, a blast, a push off the car)
    float arc_min       = 0.5f;   // u: a car hit's peak at 6 u/s (slower: a topple, down to a quarter) ...
    float arc_max       = 2.8f;   // ... and at 25 u/s and more
    float getup_time    = 1.0f;   // s of the get-up anim (people: no knockdown context - it would make them arrestable)
    float max_deflect   = 30.0f;  // deg: the most a car hit's throw turns away from the car's heading (a glancing hit)
    float car_height    = 1.5f;   // u: the car's box height above its tyres' feet (the footprint comes from its wheels)
    // the crowd's dive away from a car (the Jump context): only if he can see it coming
    int   dodge_gate    = 1;      // 0 = stock (every pedestrian dives as the game decides)
    float dodge_view_deg = 100.0f; // deg either side of his facing he notices a car (behind him = unaware)
    float dodge_chance  = 0.7f;   // share of the aware ones that dive
    float dodge_distance_scale = 0.8f; // dive only when the car is this many seconds (at its closing speed) away or less
    int   heap_min_mb   = 3;      // MB: no pedestrian is turned into a character with less in the engine heap's largest block
                                  // (a turn allocates kilobytes; 32 refused 9 in 10 turns on 11-30 with the streaming at x2.5;
                                  // 8 refused whole minutes at 5 MB on 12-02 / 12-03: 8 -> 3, with the tight band below)
    int   heap_soft_mb  = 8;      // MB: under this (and at heap_min_mb or more) at most heap_tight_peds turned pedestrians at once
    int   heap_tight_peds = 6;    // turned pedestrians held at once while the largest block is under heap_soft_mb
    int   avoid_reserve = 12;     // places of the 64-place AI avoidance table a turn leaves free (ragdollfix 12-03: the
                                  // [traffic] avoid_reserve 16 refused 9 in 10 turns; 6 let the table fill: ragdollfix2)
    int   max_turned    = 8;      // our turned pedestrians in the game at once: thrown / lying + walking off after the get-up
                                  // (each keeps his avoidance place until the game turns him back into the crowd)
    float walk_max      = 45.0f;  // s a released one is counted while walking off; after that he no longer counts
    int   turn_fail     = 0;      // a hit person who could not be turned: 0 = the stock knock-down (falls over), 1 = the leap
    int   overflow      = 1;      // beyond max_active / the budget: a leap (the crowd's Jump context along the car), not the flatten
    float overflow_yaw  = 0.0f;   // deg added to the leap's heading (if they leap back toward the car, try 180)
    int   busy_at       = 12;     // this many in the air: lying / holds halve, and 4 more: no limbs for new throws
    int   sweep_hits    = 1;      // the players' cars: our own swept-box run-over test as well as the stock one
    float recheck       = 3.0f;   // s: a person our sweep has dealt with (thrown, leapt, refused) is not tested again
    int   leap_slide    = 1;      // the overflow leap also gets the car's speed as the krawlie's slide (+0xC0 / +0xC8)
    float ghost_time    = 0.2f;   // s a car-hit body moves without the engine's collision (off the car's hull; up to 2x while overlapping)
};

static inline float Clampf(float v, float lo, float hi) { return !(v == v) ? lo : (v < lo ? lo : (v > hi ? hi : v)); }
static inline int   Clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline Params Sanitize(Params p)
{
    p.enable = p.enable ? 1 : 0; p.car_hits = p.car_hits ? 1 : 0; p.blasts = p.blasts ? 1 : 0;
    p.pedestrians = p.pedestrians ? 1 : 0; p.players = p.players ? 1 : 0; p.in_missions = p.in_missions ? 1 : 0;
    p.strength = Clampf(p.strength, 0.0f, 2.0f);
    p.min_speed = Clampf(p.min_speed, 2.0f, 40.0f);
    p.transfer = Clampf(p.transfer, 0.0f, 1.5f);
    p.lift = Clampf(p.lift, 0.0f, 12.0f);
    p.lift_per = Clampf(p.lift_per, 0.0f, 1.0f);
    p.full_speed = Clampf(p.full_speed, 2.0f, 40.0f);
    p.blast_speed = Clampf(p.blast_speed, 0.0f, 25.0f);
    p.blast_lift = Clampf(p.blast_lift, 0.0f, 15.0f);
    p.blast_radius = Clampf(p.blast_radius, 1.0f, 15.0f);
    p.player_boost = Clampf(p.player_boost, 0.5f, 2.0f);
    p.player_min = Clampf(p.player_min, 0.0f, 1.0f);
    p.max_speed = Clampf(p.max_speed, 2.0f, 40.0f);
    p.spin = Clampf(p.spin, 0.0f, 1440.0f);
    p.tumble_every = (p.tumble_every <= 0.0f || !(p.tumble_every == p.tumble_every)) ? 0.0f : Clampf(p.tumble_every, 0.15f, 3.0f);
    p.down_npc = Clampf(p.down_npc, 0.3f, 8.0f);
    p.down_player = Clampf(p.down_player, 0.3f, 4.0f);
    p.car_box = Clampf(p.car_box, 0.0f, 2.0f);
    p.max_active = Clampi(p.max_active, 0, kMaxThrows);
    p.max_converts = Clampi(p.max_converts, 0, kMaxThrows);
    p.convert_window = Clampf(p.convert_window, 1.0f, 120.0f);
    p.cooldown = Clampf(p.cooldown, 0.0f, 30.0f);
    p.physics = p.physics ? 1 : 0; p.vault = p.vault ? 1 : 0; p.limbs = p.limbs ? 1 : 0;
    p.limb_order = p.limb_order ? 1 : 0; p.limb_sign = p.limb_sign < 0 ? -1 : 1;
    p.gravity = (p.gravity <= 0.0f || !(p.gravity == p.gravity)) ? 0.0f : Clampf(p.gravity, 5.0f, 80.0f);
    p.drag = Clampf(p.drag, 0.0f, 2.0f);           p.ang_drag = Clampf(p.ang_drag, 0.0f, 5.0f);
    p.restitution = Clampf(p.restitution, 0.0f, 0.9f); p.friction = Clampf(p.friction, 0.0f, 2.0f);
    p.wall_restitution = Clampf(p.wall_restitution, 0.0f, 0.9f);
    p.car_restitution = Clampf(p.car_restitution, 0.0f, 0.9f); p.car_friction = Clampf(p.car_friction, 0.0f, 2.0f);
    p.body_width = Clampf(p.body_width, 0.2f, 2.0f); p.body_height = Clampf(p.body_height, 0.4f, 3.0f);
    p.body_depth = Clampf(p.body_depth, 0.1f, 1.5f);
    p.spin_k = Clampf(p.spin_k, 0.0f, 1.0f);       p.roll_damp = Clampf(p.roll_damp, 0.0f, 10.0f);
    p.rest_speed = Clampf(p.rest_speed, 0.05f, 3.0f); p.rest_spin = Clampf(p.rest_spin, 0.1f, 6.0f);
    p.max_air = Clampf(p.max_air, 1.0f, 8.0f);     p.max_air_player = Clampf(p.max_air_player, 0.5f, 8.0f);
    p.hold = Clampf(p.hold, 0.0f, 4.0f);           p.hold_player = Clampf(p.hold_player, 0.0f, 2.0f);
    p.carry = Clampf(p.carry, 0.5f, 1.6f);         p.side_k = Clampf(p.side_k, 0.0f, 1.0f);
    p.vault_min = Clampf(p.vault_min, 2.0f, 30.0f); p.vault_max = Clampf(p.vault_max, p.vault_min, 40.0f);
    p.vault_along = Clampf(p.vault_along, 0.0f, 0.9f); p.vault_chance = Clampf(p.vault_chance, 0.0f, 1.0f);
    p.bumper_dy = Clampf(p.bumper_dy, -2.0f, 1.0f);
    p.limb_damp = Clampf(p.limb_damp, 0.0f, 20.0f); p.limb_gain = Clampf(p.limb_gain, 0.0f, 3.0f);
    p.leg_fwd = Clampf(p.leg_fwd, 0.0f, 120.0f);    p.leg_back = Clampf(p.leg_back, 0.0f, 90.0f);
    p.head_max = Clampf(p.head_max, 0.0f, 90.0f);   p.lie_yaw = Clampf(p.lie_yaw, -360.0f, 360.0f);
    p.max_up = Clampf(p.max_up, 1.0f, 15.0f);
    p.arc_min = Clampf(p.arc_min, 0.0f, 5.0f);     p.arc_max = Clampf(p.arc_max, p.arc_min, 8.0f);
    p.getup_time = Clampf(p.getup_time, 0.0f, 4.0f);
    p.max_deflect = Clampf(p.max_deflect, 0.0f, 80.0f); p.car_height = Clampf(p.car_height, 0.5f, 4.0f);
    p.dodge_gate = p.dodge_gate ? 1 : 0; p.dodge_view_deg = Clampf(p.dodge_view_deg, 0.0f, 180.0f);
    p.dodge_chance = Clampf(p.dodge_chance, 0.0f, 1.0f); p.dodge_distance_scale = Clampf(p.dodge_distance_scale, 0.1f, 5.0f);
    p.heap_min_mb = Clampi(p.heap_min_mb, 0, 512); p.heap_soft_mb = Clampi(p.heap_soft_mb, p.heap_min_mb, 512);
    p.heap_tight_peds = Clampi(p.heap_tight_peds, 0, kMaxThrows);
    p.avoid_reserve = Clampi(p.avoid_reserve, 0, 48); p.turn_fail = p.turn_fail ? 1 : 0;
    p.max_turned = Clampi(p.max_turned, 0, 2 * kMaxThrows); p.walk_max = Clampf(p.walk_max, 5.0f, 300.0f);
    p.overflow = p.overflow ? 1 : 0; p.overflow_yaw = Clampf(p.overflow_yaw, -360.0f, 360.0f);
    p.busy_at = Clampi(p.busy_at, 1, kMaxThrows);
    p.sweep_hits = p.sweep_hits ? 1 : 0; p.ghost_time = Clampf(p.ghost_time, 0.0f, 1.0f);
    p.recheck = Clampf(p.recheck, 0.0f, 30.0f); p.leap_slide = p.leap_slide ? 1 : 0;
    return p;
}

inline bool On(const Params& p) { return p.enable && p.strength > 0.0f; }

struct V3 { float x, y, z; };
static inline float Len(V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

static inline V3 Cap(V3 v, float m)
{
    const float l = Len(v);
    if (!(l == l)) return V3{ 0, 0, 0 };
    if (l > m && l > 0.0f) { const float s = m / l; v.x *= s; v.y *= s; v.z *= s; }
    return v;
}

// The throw a car gives: its horizontal velocity (times transfer), pushed a little away from the car's line
// (so the person clears the bonnet), and a lift that grows with the speed: a slow car (min_speed) gives a toss,
// full_speed and more the whole lift. Strength scales it, capped.
inline V3 FromCar(V3 carVel, V3 carToPerson, const Params& p)
{
    const float k = p.strength;
    V3 v{ carVel.x * p.transfer, 0.0f, carVel.z * p.transfer };
    const float hs0 = std::sqrt(carVel.x * carVel.x + carVel.z * carVel.z);
    const float hs = hs0 == hs0 ? hs0 : 0.0f;
    const float dh = std::sqrt(carToPerson.x * carToPerson.x + carToPerson.z * carToPerson.z);
    if (dh > 0.05f && hs > 0.1f)
    {
        const float side = 0.25f * hs * p.transfer;                       // away from the car, sideways share
        v.x += carToPerson.x / dh * side; v.z += carToPerson.z / dh * side;
    }
    v.y = p.lift * Clampf(hs / p.full_speed, 0.35f, 1.0f) + p.lift_per * hs;
    v.x *= k; v.y *= k; v.z *= k;
    return Cap(v, p.max_speed);
}

// The share of the centre's throw at distance d: 1 - (d/R)^2 (full near the blast, gone at R). A player gets
// at least player_min inside the radius, times player_boost.
inline float BlastShare(float d, const Params& p, bool player)
{
    if (!(d == d) || d >= p.blast_radius) return 0.0f;
    const float q = d > 0.0f ? d / p.blast_radius : 0.0f;
    float f = 1.0f - q * q;
    if (player) { if (f < p.player_min) f = p.player_min; f *= p.player_boost; }
    return f;
}

// The throw a blast gives at offset (from the blast to the person): outward + up, BlastShare of the centre's.
// Right on the centre (a driver bailing from his own car), the way out is `fallbackAngle` (radians).
inline V3 FromBlast(V3 off, const Params& p, bool player = false, float fallbackAngle = 0.0f)
{
    const float d = Len(off);
    const float f = BlastShare(d, p, player);
    if (f <= 0.0f) return V3{ 0, 0, 0 };
    const float k = p.strength * f;
    const float dh = std::sqrt(off.x * off.x + off.z * off.z);
    float nx = std::cos(fallbackAngle), nz = std::sin(fallbackAngle);
    if (dh > 0.3f) { nx = off.x / dh; nz = off.z / dh; }
    return Cap(V3{ nx * p.blast_speed * k, p.blast_lift * k, nz * p.blast_speed * k }, p.max_speed);
}

// Is a person at `rel` (person minus car centre, world) hit by a car with the given axes (right, up, back:
// the instance rows, unit) and velocity? Inside the box (half extents hx, hy, hz plus margin) and closing
// at min_speed or more along the car's motion.
inline bool CarHits(V3 rel, V3 right, V3 up, V3 back, V3 vel, float hx, float hy, float hz, const Params& p, float* closing)
{
    const float lx = rel.x * right.x + rel.y * right.y + rel.z * right.z;
    const float ly = rel.x * up.x + rel.y * up.y + rel.z * up.z;
    const float lz = rel.x * back.x + rel.y * back.y + rel.z * back.z;
    const float m = p.car_box;
    if (std::fabs(lx) > hx + m || std::fabs(ly) > hy + m || std::fabs(lz) > hz + m) return false;
    const float d = Len(rel);
    const float c = d > 0.05f ? (vel.x * rel.x + vel.y * rel.y + vel.z * rel.z) / d : Len(vel);
    if (closing) *closing = c;
    return c >= p.min_speed;
}

// The phases of one throw. Every exit path ends in Done; the watchdog makes Done certain.
enum Phase : uint8_t { kAir = 0, kDown = 1, kDone = 2 };
enum Act : uint8_t { aNone = 0, aSpin = 1, aKnockdown = 2, aStand = 4, aRelease = 8, aForce = 16 };

struct In { float t, phaseT; bool onGround, inAir, inKnockdown, dead, gone, takenOver; float down; };

// One step: what to do now. inAir = still in the Jumping / Falling context we put them in; takenOver =
// something else owns them (a cut-scene, a bust, swimming). 12 s after the throw at the latest: forced up.
inline uint8_t Step(Phase& ph, const In& in)
{
    if (ph == kDone) return aNone;
    if (in.gone) { ph = kDone; return aRelease; }                         // destroyed: only our books
    if (in.dead) { ph = kDone; return aRelease; }                         // the game's death runs as it would
    if (in.t > 12.0f) { ph = kDone; return aForce | aRelease; }           // the watchdog
    if (in.takenOver) { ph = kDone; return aRelease; }                    // someone else's now: hands off
    if (ph == kAir)
    {
        if ((in.phaseT > 0.15f && (in.onGround || !in.inAir)) || in.phaseT > 5.0f) { ph = kDown; return aKnockdown; }
        return aSpin;
    }
    // kDown: the stock get-up ends the knockdown; if it never started or overstays, stand them up
    if (!in.inKnockdown && in.phaseT > 0.2f) { ph = kDone; return aStand | aRelease; }
    if (in.phaseT > in.down + 3.0f) { ph = kDone; return aForce | aRelease; }
    return aNone;
}

// The conversion budget: at most n per window.
struct Budget { double t[kMaxThrows]; int n; };
inline int Room(const Budget& b, double now, const Params& p)
{
    int used = 0;
    for (int i = 0; i < b.n; ++i) if (now - b.t[i] < p.convert_window) ++used;
    const int r = p.max_converts - used;
    return r > 0 ? r : 0;
}
inline void Note(Budget& b, double now, const Params& p)
{
    int w = 0;
    for (int i = 0; i < b.n; ++i) if (now - b.t[i] < p.convert_window) b.t[w++] = b.t[i];
    b.n = w;
    if (b.n < kMaxThrows) b.t[b.n++] = now;
}

// Why the crowd run-over hook leaves a hit to the stock knock-back (nullptr = take it). In the order the
// hook tests, so the first failing test is the one named.
struct HookIn
{
    bool off, fault, mission, carHits, peds, carOk, kGoing, convertible, listFull;
    int room, active;
    float speed;
    bool kDeleting;      // krawlie +0xD2 bit 0: already being turned / removed (a second contact with someone just thrown)
};
// Why a run-over is not taken - the kinds, for the counters and for the overflow leap.
enum Refusal : uint8_t { rTaken = 0, rOff, rMission, rSwitch, rNoCar, rBudget, rActive, rDupe, rRiding, rNotConv, rSlow, rListFull,
                         rType, rHeap, rKinds };
static const char* const kRefusalName[rKinds] = { "taken", "off", "mission", "switched off", "no car", "budget", "max_active",
                                                  "already thrown", "riding", "not convertible", "slow", "list full", "type", "turn failed" };
inline const char* HookRefusal(const HookIn& h, const Params& p, uint8_t* kind = nullptr)
{
    uint8_t dummy; uint8_t& k = kind ? *kind : dummy; k = rTaken;
    if (h.off) { k = rOff; return "[ragdoll] off"; }
    if (h.fault) { k = rOff; return "after a fault"; }
    if (h.mission) { k = rMission; return "a story mission runs (in_missions = 0)"; }
    if (!h.carHits || !h.peds) { k = rSwitch; return "car_hits / pedestrians off"; }
    if (!h.carOk) { k = rNoCar; return "no car"; }
    if (h.kDeleting) { k = rDupe; return "the pedestrian is already being thrown (krawlie +0xD2 bit 0)"; }
    if (!(h.speed >= p.min_speed)) { k = rSlow; return "the car is slower than min_speed"; }
    if (h.kGoing) { k = rRiding; return "the pedestrian is going / riding (krawlie +0xD2)"; }
    if (h.room <= 0) { k = rBudget; return "conversion budget full (max_converts per convert_window)"; }
    if (h.active >= p.max_active) { k = rActive; return "max_active people already in the air"; }
    if (!h.convertible) { k = rNotConv; return "the pedestrian can't be turned into a character"; }
    if (h.listFull) { k = rListFull; return "the hit list is full"; }
    return nullptr;
}
// Beyond the rigid bodies' capacity a hit person still leaps (the crowd's own Jump context along the car) instead
// of the flatten, if `overflow` is on; slow bumps, riders, animals, a mission stay stock; a second contact with
// someone already thrown is left alone (no swap at all).
inline bool LeapFor(uint8_t kind, const Params& p)
{
    if (!p.overflow) return false;
    return kind == rBudget || kind == rActive || kind == rNotConv || kind == rListFull || kind == rHeap;
}
// The engine heap's room for a turn (MEM1's largest block, MB; the turned pedestrians held now):
// 0 = turn, 1 = tight (under heap_soft_mb with heap_tight_peds already held), 2 = under heap_min_mb.
inline int HeapGate(unsigned long long largestMB, int turnedPeds, const Params& p)
{
    if (largestMB < static_cast<unsigned long long>(p.heap_min_mb)) return 2;
    if (largestMB < static_cast<unsigned long long>(p.heap_soft_mb) && turnedPeds >= p.heap_tight_peds) return 1;
    return 0;
}
// ragdollfix2: may one more pedestrian be turned, with `held` of ours thrown / lying and `walking` released but still
// characters (each holds a place in the 64-place avoidance table until the game turns him back into the crowd)?
inline bool TurnCapOk(int held, int walking, const Params& p) { return held + walking < p.max_turned; }
// Under load: more people at once lie shorter, the limbs go first.
inline float LoadScale(int active, const Params& p) { return active >= p.busy_at ? 0.5f : 1.0f; }
inline bool LimbsUnderLoad(int active, const Params& p) { return active < p.busy_at + 4; }

// The crowd's dive from a car: does this pedestrian (at pos, facing fwd: unit, horizontal) dive from a car at
// carPos moving at carVel? nullptr = he dives (stock); else why not. Only a car closing at 4 u/s or more within
// 20 u counts as a car coming at him (anything else: stock). rnd in [0, 1) is his roll.
inline const char* DodgeRefusal(const Params& p, float px, float pz, float fx, float fz, float cx, float cz, float vx, float vz, float rnd)
{
    if (!p.dodge_gate) return nullptr;
    const float dx = cx - px, dz = cz - pz, d = std::sqrt(dx * dx + dz * dz);
    if (!(d > 0.01f) || d > 20.0f) return nullptr;
    const float closing = -(vx * dx + vz * dz) / d;                       // > 0: the car comes at him
    if (!(closing >= 4.0f)) return nullptr;
    const float fl = std::sqrt(fx * fx + fz * fz);
    if (fl > 0.1f)
    {
        const float c = (fx * dx + fz * dz) / (fl * d);
        const float lim = std::cos(Clampf(p.dodge_view_deg, 0.0f, 180.0f) * 0.0174532925f);
        if (c < lim) return "the car is behind him (outside his view)";
    }
    if (d / closing > p.dodge_distance_scale) return "the car is still too far off to react";
    if (!(rnd < p.dodge_chance)) return "he didn't react in time (dodge_chance)";
    return nullptr;
}

// A player caught by a blast waits until he can be thrown: the stock ejects a driver just before his wreck blows
// (the exit anim, not in Default, maybe still seated) - so the throw is held until he is out, `window` s at most.
enum PendAct : uint8_t { kPendWait = 0, kPendGo = 1, kPendDrop = 2 };
inline PendAct PendStep(double now, double due, double deadline, bool throwable, bool blocked)
{
    if (blocked) return kPendDrop;
    if (now < due) return kPendWait;
    if (throwable) return kPendGo;
    return now >= deadline ? kPendDrop : kPendWait;
}
// The offset a player in / bailing from the exploding car is thrown with: his own, but never past 95 % of the
// radius (he was in it: the full throw, not a nudge at the edge).
inline V3 OwnCarOffset(V3 off, const Params& p)
{
    const float d = Len(off), m = 0.95f * p.blast_radius;
    if (!(d == d)) return V3{ 0, 0, 0 };
    if (d > m && d > 0.0f) { const float s = m / d; off.x *= s; off.y *= s; off.z *= s; }
    return off;
}

// The sweep's memory: a person it has dealt with is left alone for `recheck` s (not re-tested, re-leapt or
// re-refused every frame - 11-30: 1,522 - 2,467 "type" refusals a minute for the same few). A small ring.
struct Seen { const void* k[64]; double until[64]; int next; };
inline bool SeenRecently(const Seen& s, const void* k, double now)
{
    for (int i = 0; i < 64; ++i) if (s.k[i] == k && now < s.until[i]) return true;
    return false;
}
inline void Remember(Seen& s, const void* k, double now, double forS)
{
    for (int i = 0; i < 64; ++i) if (s.k[i] == k) { s.until[i] = now + forS; return; }
    int w = s.next;
    for (int i = 0; i < 64; ++i) { const int j = (s.next + i) % 64; if (!s.k[j] || now >= s.until[j]) { w = j; break; } }
    s.k[w] = k; s.until[w] = now + forS; s.next = (w + 1) % 64;
}

// A log budget: the first `cap` lines of a kind, then one "no more" and silence.
struct Diag { int n, cap; };
enum DiagSay : uint8_t { kSilent = 0, kSay = 1, kSayLast = 2 };
inline DiagSay DiagTake(Diag& d)
{
    if (d.n >= d.cap) return kSilent;
    ++d.n;
    return d.n == d.cap ? kSayLast : kSay;
}

// ------------------------------------------------------------------------------------------ who in the crowd
// A crowd pedestrian's KrawlieType record (krawlietypes.txt, parser table 0x14116B560 [P]): +0x08 the type name,
// +0x10 the CharDef name, +0x20 the MechCharDef name (null but for Miner_Pickaxe), +0x158 the flag bits
// Male 1, Female 2, Goodie 4, Baddie 8, Creature 0x10, Ranged 0x40.
enum : uint16_t { kTMale = 1, kTFemale = 2, kTGoodie = 4, kTBaddie = 8, kTCreature = 0x10, kTRanged = 0x40 };

static inline bool HasI(const char* s, const char* sub)
{
    if (!s || !sub) return false;
    for (int i = 0; s[i] && i < 96; ++i)
    {
        int j = 0;
        for (; sub[j]; ++j)
        {
            char a = s[i + j], b = sub[j];
            if (!a) return false;
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
        }
        if (!sub[j]) return true;
    }
    return false;
}

// Why a crowd pedestrian is not thrown (nullptr = a person: throw him). Every person is thrown - civilians,
// crooks and prisoners, gangs, the police and guards alike; never an animal (Creature), a mission prop person,
// a silhouette or the corn.
inline const char* CrowdRefusal(bool haveType, uint16_t flags, const char* charDef, const char* typeName)
{
    if (!haveType) return "no krawlie type record";
    if (flags & kTCreature) return "an animal (a Creature type)";
    if (!(flags & (kTMale | kTFemale | kTGoodie | kTBaddie))) return "not a person type (no Male / Female / Goodie / Baddie flag)";
    static const char* const deny[] = { "mission", "silhouette", "krawly", "buddy_" };
    for (const char* d : deny)
        if (HasI(charDef, d) || HasI(typeName, d)) return "not a person to throw (mission prop, silhouette ...)";
    return nullptr;
}

// The next knock-over anim to force while tumbling: the one after `last` in the list that the character has.
inline int NextTumble(int last, const bool has[4])
{
    for (int i = 1; i <= 4; ++i) { const int j = ((last < 0 ? -1 : last) + i + 4) % 4; if (has[j]) return j; }
    return -1;
}

// The heading after dt of spin (65536ths of a turn), direction by sign.
inline uint16_t SpinHeading(uint16_t h, float degPerS, float dt, int sign)
{
    const float d = degPerS * dt / 360.0f * 65536.0f * (sign < 0 ? -1.0f : 1.0f);
    return static_cast<uint16_t>(static_cast<int32_t>(h) + static_cast<int32_t>(d));
}

} // namespace rgm
