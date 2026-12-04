// =============================================================================================
//  boom_model.h - the explosion pass's pure logic (no game memory): parameters, falloffs, the
//  shove a nearby car gets, the camera shake a player gets, the extra bursts' layout and the
//  chain-reaction budget. boom.h does the engine calls; test\boom_harness.cpp checks this file.
//  Notes 90.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace bmm {

struct Params
{
    int   enable         = 1;      // 0 = the game's own explosions, untouched (nothing patched does anything)
    float intensity      = 1.0f;   // master: 0 = stock, 1 = the defaults below, up to 2
    float fire_scale     = 1.3f;   // the stock fireball prefab's scale at the fuse (1 = stock size; the PATCH layer
                                   // already makes its meshes 1.5x while its LEGO debris stays true scale)
    int   bursts         = 4;      // extra copies of the stock fireball packed round the car at the fuse (0..4)
    float burst_spread   = 0.8f;   // u, how far from the car's centre they sit (0.7 .. 1 x this)
    float burst_scale    = 1.0f;   // their scale
    int   follow         = 3;      // more fireballs right after the fuse's (0..6), close round the car: one big blast
    float follow_spread  = 1.8f;   // u, the farthest of them from the car's centre (the nearest at 0.35 x this)
    float follow_time    = 0.6f;   // s, the last of them after the fuse (the first at 0.06 s)
    float follow_scale   = 0.9f;
    float pop_burst      = 1.2f;   // the stock fireball once more where the car is at the pop (0 = none)
    float puff_spacing   = 0.32f;  // u between the puffs a wreck breaks into (stock 0.5; smaller = more)
    float puff_scale     = 1.25f;  // their scale (stock 1)
    float pop_up         = 1.0f;   // u/s added upward at the pop (stock adds 5; the wreck breaks apart at the top)
    float pop_side       = 0.5f;   // u/s added sideways, random direction
    float pop_spin       = 2.5f;   // rad/s added, random axis
    float shake_amp      = 3.5f;   // camera shake at the centre (the game's own explosion shake is 2 / 1 s / 1)
    float shake_time     = 1.4f;   // s
    float shake_freq     = 1.6f;
    float shake_range    = 40.0f;  // u; linear falloff to 0
    int   game_shock     = 1;      // the game's explosion system (props, people, loose bodies), QueueExplosion
    float shock_radius   = 6.0f;   // u (the game's own blasts use 1 - 2)
    float shock_strength = 1.0f;
    int   shock_flags    = 0x17;   // the ExplosionTrigger flags minus its trigger bit (0x10 = push bodies now)
    float shove_cars     = 9.0f;   // u/s at the centre for nearby cars (traffic + the players' cars)
    float shove_up       = 3.0f;   // u/s upward at the centre
    float shove_radius   = 9.0f;   // u
    float shove_players  = 0.6f;   // the players' own cars get this share
    int   chain          = 1;      // nearby cars catch: the game's own damage, so they go up through the same path
    float chain_radius   = 3.0f;   // u from the blast (car centre to car centre: the next car in a row)
    float chain_min      = 0.2f;   // s, the fuse the game is given (TakeDamage's launch value)
    float chain_max      = 0.5f;
    int   chain_max_cars = 2;      // per window
    float chain_window   = 8.0f;   // s
    int   chain_depth    = 1;      // a chained car's own blast may chain this many generations further
    int   chain_missions = 0;      // 0 = no chain while a story mission runs
    int   boom_layer     = 1;      // a second, bigger explosion sample under the stock one (if the game has it loaded)
    int   log            = 1;
};

static inline float Clampf(float v, float lo, float hi) { return !(v == v) ? lo : (v < lo ? lo : (v > hi ? hi : v)); }
static inline int   Clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Any value read from the ini is clamped to what the engine is known to take.
inline Params Sanitize(Params p)
{
    p.enable = p.enable ? 1 : 0;
    p.intensity = Clampf(p.intensity, 0.0f, 2.0f);
    p.fire_scale = Clampf(p.fire_scale, 0.5f, 3.0f);
    p.bursts = Clampi(p.bursts, 0, 4);
    p.burst_spread = Clampf(p.burst_spread, 0.0f, 5.0f);
    p.burst_scale = Clampf(p.burst_scale, 0.3f, 2.0f);
    p.follow = Clampi(p.follow, 0, 6);
    p.follow_spread = Clampf(p.follow_spread, 0.2f, 3.0f);
    p.follow_time = Clampf(p.follow_time, 0.1f, 1.5f);
    p.follow_scale = Clampf(p.follow_scale, 0.3f, 2.0f);
    p.pop_burst = Clampf(p.pop_burst, 0.0f, 2.0f);
    p.puff_spacing = Clampf(p.puff_spacing, 0.2f, 1.0f);
    p.puff_scale = Clampf(p.puff_scale, 0.5f, 2.0f);
    p.pop_up = Clampf(p.pop_up, 0.0f, 12.0f);
    p.pop_side = Clampf(p.pop_side, 0.0f, 8.0f);
    p.pop_spin = Clampf(p.pop_spin, 0.0f, 10.0f);
    p.shake_amp = Clampf(p.shake_amp, 0.0f, 6.0f);
    p.shake_time = Clampf(p.shake_time, 0.05f, 4.0f);
    p.shake_freq = Clampf(p.shake_freq, 0.1f, 10.0f);
    p.shake_range = Clampf(p.shake_range, 1.0f, 120.0f);
    p.game_shock = p.game_shock ? 1 : 0;
    p.shock_radius = Clampf(p.shock_radius, 0.5f, 15.0f);
    p.shock_strength = Clampf(p.shock_strength, 0.0f, 3.0f);
    p.shock_flags &= 0x00FFFFFF;
    p.shove_cars = Clampf(p.shove_cars, 0.0f, 25.0f);
    p.shove_up = Clampf(p.shove_up, 0.0f, 12.0f);
    p.shove_radius = Clampf(p.shove_radius, 1.0f, 20.0f);
    p.shove_players = Clampf(p.shove_players, 0.0f, 1.0f);
    p.chain = p.chain ? 1 : 0;
    p.chain_radius = Clampf(p.chain_radius, 0.5f, 10.0f);
    p.chain_min = Clampf(p.chain_min, 0.05f, 5.0f);
    p.chain_max = Clampf(p.chain_max, p.chain_min, 6.0f);
    p.chain_max_cars = Clampi(p.chain_max_cars, 0, 8);
    p.chain_window = Clampf(p.chain_window, 1.0f, 60.0f);
    p.chain_depth = Clampi(p.chain_depth, 0, 4);
    p.chain_missions = p.chain_missions ? 1 : 0;
    p.boom_layer = p.boom_layer ? 1 : 0;
    return p;
}

// The effective values at this intensity: 0 is the stock game (scales 1, nothing added), 1 the defaults.
struct Eff
{
    bool  on;
    float fire, burstScale, followScale, popBurst, puffSpacing, puffScale, popUp, popSide, popSpin, shake, shove, shoveUp, shock;
    int   bursts, follow;
    bool  chain;
};

inline Eff Effective(const Params& p)
{
    Eff e{};
    const float k = p.intensity;
    e.on = p.enable && k > 0.0f;
    if (!e.on) { e.fire = e.puffScale = 1.0f; e.puffSpacing = 0.5f; return e; }
    const float kk = k > 1.0f ? 1.0f : k;                     // counts and sizes saturate at 1, forces scale on to 2
    e.fire = 1.0f + (p.fire_scale - 1.0f) * k;
    e.bursts = static_cast<int>(std::floor(p.bursts * kk + 0.5f));
    e.burstScale = p.burst_scale;
    e.follow = static_cast<int>(std::floor(p.follow * kk + 0.5f));
    e.followScale = p.follow_scale;
    e.popBurst = p.pop_burst * kk;
    e.puffSpacing = 0.5f + (p.puff_spacing - 0.5f) * kk;
    e.puffScale = 1.0f + (p.puff_scale - 1.0f) * kk;
    e.popUp = p.pop_up * k; e.popSide = p.pop_side * k; e.popSpin = p.pop_spin * k;
    e.shake = p.shake_amp * k;
    e.shove = p.shove_cars * k; e.shoveUp = p.shove_up * k;
    e.shock = p.shock_strength * k;
    e.chain = p.chain != 0 && p.chain_max_cars > 0;
    return e;
}

// 1 at the centre, 0 at r and beyond, linear.
inline float Falloff(float d, float r)
{
    if (!(r > 0.0f) || !(d == d) || d >= r) return 0.0f;
    return d <= 0.0f ? 1.0f : 1.0f - d / r;
}

struct V3 { float x, y, z; };

// The velocity a body at offset (dx,dy,dz) from the blast gets: away from it, flattened toward the
// ground plane, plus a lift; both fall off with distance. Capped at 25 u/s overall.
inline V3 Shove(float dx, float dy, float dz, float radius, float k, float up)
{
    V3 v{ 0.0f, 0.0f, 0.0f };
    const float dh = std::sqrt(dx * dx + dz * dz);
    const float f = Falloff(std::sqrt(dx * dx + dy * dy + dz * dz), radius);
    if (f <= 0.0f) return v;
    float nx = 0.0f, nz = 0.0f;
    if (dh > 0.05f) { nx = dx / dh; nz = dz / dh; }
    else { nx = 1.0f; nz = 0.0f; }                            // right on top: any direction, deterministic
    v.x = nx * k * f; v.z = nz * k * f; v.y = up * f;
    const float m = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (m > 25.0f) { const float s = 25.0f / m; v.x *= s; v.y *= s; v.z *= s; }
    return v;
}

// The shake amplitude a player at distance d gets; 0 below 0.05 (not worth a call).
inline float ShakeAt(float d, float amp, float range)
{
    const float a = amp * Falloff(d, range);
    return a < 0.05f ? 0.0f : a;
}

// Deterministic little generator (the engine's rand is not ours to advance).
struct Rng { uint32_t s; float Next() { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xFFFFFF) / 16777216.0f; } };

// The extra bursts: n points on a ring of radius r around the car, a random start angle, a little
// height each; out must hold 4.
inline int BurstLayout(int n, float r, Rng& g, V3* out)
{
    n = Clampi(n, 0, 4);
    const float a0 = g.Next() * 6.2831853f;
    for (int i = 0; i < n; ++i)
    {
        const float a = a0 + 6.2831853f * i / (n > 0 ? n : 1) + (g.Next() - 0.5f) * 0.6f;
        const float rr = r * (0.7f + 0.3f * g.Next());
        out[i] = V3{ std::cos(a) * rr, 0.2f + 0.6f * g.Next(), std::sin(a) * rr };
    }
    return n;
}

// The follow-up fireballs: n (at most 6) points round the car, from 0.35 x spread out to spread, a little up,
// each with its time after the fuse: the first at 0.06 s, the last at `window`, in order (near ones first).
inline int FollowLayout(int n, float spread, float window, Rng& g, V3* out, float* t)
{
    n = Clampi(n, 0, 6);
    const float a0 = g.Next() * 6.2831853f;
    for (int i = 0; i < n; ++i)
    {
        const float u = n > 1 ? static_cast<float>(i) / (n - 1) : 0.0f;
        const float a = a0 + 2.3999632f * i + (g.Next() - 0.5f) * 0.5f;    // the golden angle: spread all round
        const float rr = spread * (0.35f + 0.65f * (0.5f * u + 0.5f * g.Next()));
        out[i] = V3{ std::cos(a) * rr, 0.3f + 0.9f * g.Next(), std::sin(a) * rr };
        t[i] = 0.06f + (window - 0.06f) * u;
    }
    return n;
}

// The chain budget: at most maxCars catch inside any window, and a blast of generation >= depth
// sets nothing off.
struct ChainMem { double t[8]; int n; };

inline int ChainRoom(const ChainMem& m, double now, const Params& p, int gen)
{
    if (!p.chain || gen >= p.chain_depth) return 0;
    int used = 0;
    for (int i = 0; i < m.n; ++i) if (now - m.t[i] < p.chain_window) ++used;
    const int room = p.chain_max_cars - used;
    return room > 0 ? room : 0;
}

inline void ChainNote(ChainMem& m, double now, const Params& p)
{
    int w = 0;                                                    // drop the expired, then append
    for (int i = 0; i < m.n; ++i) if (now - m.t[i] < p.chain_window) m.t[w++] = m.t[i];
    m.n = w;
    if (m.n < 8) m.t[m.n++] = now;
}

// The fuse a chained car is given: farther cars go later (the blast travels), min..max.
inline float ChainFuse(float d, float radius, float mn, float mx, Rng& g)
{
    const float f = radius > 0.0f ? Clampf(d / radius, 0.0f, 1.0f) : 0.0f;
    return Clampf(mn + (mx - mn) * (0.6f * f + 0.4f * g.Next()), mn, mx);
}

// ------------------------------------------------------------------------------------------ fault text
// What an SEH guard caught, said so the next occurrence can be found in the disassembly: the code, where
// (exe+rva / lcudrive.dll+rva / a raw address) and, for an access violation, what it touched.
struct FaultRec { uint32_t code; uint64_t addr; int avKind; uint64_t avAddr; bool av; };

inline int FormatAddr(char* out, size_t n, uint64_t a, uint64_t exeBase, uint64_t exeSize, uint64_t dllBase, uint64_t dllSize)
{
    if (exeBase && a >= exeBase && a < exeBase + exeSize) return std::snprintf(out, n, "exe+0x%llX", (unsigned long long)(a - exeBase));
    if (dllBase && a >= dllBase && a < dllBase + dllSize) return std::snprintf(out, n, "lcudrive.dll+0x%llX", (unsigned long long)(a - dllBase));
    return std::snprintf(out, n, "0x%llX", (unsigned long long)a);
}

inline void FormatFault(char* out, size_t n, const FaultRec& f, uint64_t exeBase, uint64_t exeSize, uint64_t dllBase, uint64_t dllSize)
{
    if (!out || n == 0) return;
    char where[64];
    FormatAddr(where, sizeof(where), f.addr, exeBase, exeSize, dllBase, dllSize);
    if (f.av)
    {
        const char* kind = f.avKind == 1 ? "writing" : f.avKind == 8 ? "executing" : "reading";
        std::snprintf(out, n, "exception 0x%08X at %s (%s 0x%llX)", f.code, where, kind, (unsigned long long)f.avAddr);
    }
    else std::snprintf(out, n, "exception 0x%08X at %s", f.code, where);
}

} // namespace bmm
