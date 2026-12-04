// =============================================================================================
//  stream_model.h - [stream1 2026-11-29] the pure logic of the streaming changes in viewdist.h (Notes 95).
//  No game memory is touched here: the harness (test\stream_harness.cpp) runs all of it on plain data.
//
//    Track / TrackUpdate   one point of interest followed from gather to gather: smoothed velocity, a jump
//                          (teleport, respawn, fast travel) resets it, and a "ground" height that follows the
//                          lowest recent height and rises at most 1 u/s (so height above it = flying / climbing)
//    LeadPoint             where streaming should look ahead to: speed x lead seconds along the velocity, capped
//    CountRing             how many grid slots the game's ring pass will collect for a set of points: it keeps
//                          100 full-detail + 100 far-view slots for ALL points together and drops the rest
//                          silently (Notes 77 section 1.4), so every extra point is checked against this first
//    Grace                 unload hysteresis: an unload the game asks for is held for a few seconds; one that
//                          stops being asked for while held was wanted again (a reload avoided)
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>

namespace stm {

struct Track
{
    float p[3] = { 0, 0, 0 };
    float v[3] = { 0, 0, 0 };
    float ground = 0.0f;       // follows the lowest recent height, rises at most kGroundRise u/s
    double t = 0.0;
    bool ok = false;
};
static const float kGroundRise = 1.0f;

// Returns the smoothed speed (u/s, horizontal + vertical). jump: a move longer than this between two updates is a
// teleport (the track restarts there with no velocity).
static inline float TrackUpdate(Track& k, const float p[3], double t, float jump = 60.0f, float smooth = 0.25f)
{
    const double dt = t - k.t;
    if (k.ok && dt == 0.0) return std::sqrt(k.v[0] * k.v[0] + k.v[1] * k.v[1] + k.v[2] * k.v[2]);   // same clock tick: as before
    if (!k.ok || !(dt > 0.0) || dt > 2.0)
    {
        k.p[0] = p[0]; k.p[1] = p[1]; k.p[2] = p[2]; k.v[0] = k.v[1] = k.v[2] = 0.0f;
        k.ground = p[1]; k.t = t; k.ok = true;
        return 0.0f;
    }
    const float d[3] = { p[0] - k.p[0], p[1] - k.p[1], p[2] - k.p[2] };
    const float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dist > jump)
    {
        k.p[0] = p[0]; k.p[1] = p[1]; k.p[2] = p[2]; k.v[0] = k.v[1] = k.v[2] = 0.0f;
        k.ground = p[1]; k.t = t;
        return 0.0f;
    }
    if (dt >= 0.004)                                   // two updates in the same frame: keep the old velocity
    {
        const float a = smooth;
        for (int j = 0; j < 3; ++j) k.v[j] += a * (d[j] / static_cast<float>(dt) - k.v[j]);
        k.p[0] = p[0]; k.p[1] = p[1]; k.p[2] = p[2];
        // [stream3] the ground reference only creeps up while the point is slow (on foot, parked): a plane cruising for
        // a minute would otherwise drag it up to its own height (no altitude boost, look-ahead rows in the sky)
        const float sp = std::sqrt(k.v[0] * k.v[0] + k.v[1] * k.v[1] + k.v[2] * k.v[2]);
        k.ground = sp < 8.0f ? std::fmin(k.ground + kGroundRise * static_cast<float>(dt), p[1]) : std::fmin(k.ground, p[1]);
        k.t = t;
    }
    return std::sqrt(k.v[0] * k.v[0] + k.v[1] * k.v[1] + k.v[2] * k.v[2]);
}

static inline float Height(const Track& k) { return k.ok ? k.p[1] - k.ground : 0.0f; }

// The point to stream ahead to, or false when the track is too slow. The lead is horizontal (the grid is 2D).
static inline bool LeadPoint(const Track& k, float leadSeconds, float leadMax, float minSpeed, float out[3], float* leadDist = nullptr)
{
    if (!k.ok) return false;
    const float vh = std::sqrt(k.v[0] * k.v[0] + k.v[2] * k.v[2]);
    if (!(vh >= minSpeed) || !(leadSeconds > 0.0f) || !(leadMax > 0.0f)) return false;
    float L = vh * leadSeconds;
    if (L > leadMax) L = leadMax;
    out[0] = k.p[0] + k.v[0] / vh * L; out[1] = k.p[1]; out[2] = k.p[2] + k.v[2] / vh * L;
    if (leadDist) *leadDist = L;
    return true;
}

// The multiplier an altitude asks for: view below `low` u above the ground, fly at `high` and above.
static inline float AltitudeMult(float height, float view, float fly, float low, float high)
{
    if (!(fly > view) || !(high > low)) return view;
    float a = (height - low) / (high - low);
    a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
    return view + a * (fly - view);
}

// Moves cur toward want: up at `up` per second, down at `down` per second (slow down = hysteresis on the radius).
static inline float Approach(float cur, float want, float dt, float up, float down)
{
    if (want > cur) { cur += up * dt; return cur > want ? want : cur; }
    cur -= down * dt; return cur < want ? want : cur;
}

// The game's grid as the ring pass reads it (0x140612D90): slot (cx, cz) = table[cz * W + cx], used when non-null;
// cx = (x - ox) / cell, cz = (z - oz) * -1 / cell; the slot's square is centred at (ox + cx*cell + cell/2,
// oz - cz*cell - cell/2) with half size cell/2; the distance is from the point to that square (2D).
struct Grid
{
    const void* const* table = nullptr;
    int W = 0, H = 0;
    float ox = 0, oz = 0, cell = 30.0f;
};

static inline bool Used(const Grid& g, int cx, int cz)
{
    if (!g.table || cx < 0 || cz < 0 || cx >= g.W || cz >= g.H) return false;
    return g.table[cz * g.W + cx] != nullptr;
}

// Adds the slots one point contributes, as the ring pass counts them (no de-duplication between points; the
// point's own slot is appended to the far list as well).
static inline void CountOne(const Grid& g, const float p[3], float R1, float R2, int* inner, int* outer)
{
    if (!(g.cell > 0.0f) || !g.table) return;
    const float h = g.cell * 0.5f, r1s = R1 * R1, r2s = R2 * R2;
    const int pcx = static_cast<int>(std::floor((p[0] - g.ox) / g.cell));
    const int pcz = static_cast<int>(std::floor((g.oz - p[2]) / g.cell));
    const int span = static_cast<int>(R2 / g.cell) + 2;
    for (int cz = pcz - span; cz <= pcz + span; ++cz)
        for (int cx = pcx - span; cx <= pcx + span; ++cx)
        {
            if (!Used(g, cx, cz)) continue;
            const float xc = g.ox + cx * g.cell + h, zc = g.oz - cz * g.cell - h;
            float ex = std::fabs(p[0] - xc) - h, ez = std::fabs(p[2] - zc) - h;
            if (ex < 0.0f) ex = 0.0f;
            if (ez < 0.0f) ez = 0.0f;
            const float d2 = ex * ex + ez * ez;
            if (d2 <= r1s) ++*inner;
            else if (d2 <= r2s) ++*outer;
        }
    if (Used(g, pcx, pcz)) ++*outer;
}

static inline void CountRing(const Grid& g, const float (*poi)[3], int n, float R1, float R2, int* inner, int* outer)
{
    *inner = 0; *outer = 0;
    for (int i = 0; i < n; ++i) CountOne(g, poi[i], R1, R2, inner, outer);
}

// ---- unload hysteresis ----------------------------------------------------------------------------------
struct Held { const void* lvl; double first, last; };
static const int kGraceMax = 96;
struct Grace
{
    Held h[kGraceMax];
    int n = 0;
    uint32_t asked = 0, held = 0, passed = 0, rewanted = 0, full = 0;
};

// The game asks to unload lvl now. True = hold it (skip the call this time). An entry not asked for in the last
// `gap` seconds is a new departure (the level was wanted again in between).
static inline bool GraceAsk(Grace& g, const void* lvl, double now, double grace, int cap, double gap = 1.0)
{
    ++g.asked;
    if (!(grace > 0.0)) { ++g.passed; return false; }
    if (cap > kGraceMax) cap = kGraceMax;
    for (int i = 0; i < g.n; ++i)
    {
        Held& e = g.h[i];
        if (e.lvl != lvl) continue;
        if (now - e.last > gap) e.first = now;        // it had come back in between: the clock starts again
        e.last = now;
        if (now - e.first < grace) { ++g.held; return true; }
        g.h[i] = g.h[--g.n]; ++g.passed;               // held long enough: let it go
        return false;
    }
    if (g.n >= cap) { ++g.full; ++g.passed; return false; }
    g.h[g.n++] = { lvl, now, now };
    ++g.held;
    return true;
}

// Entries the game stopped asking about: it wants them again (a reload saved). Call once per gather.
static inline void GraceSweep(Grace& g, double now, double gap = 1.0)
{
    for (int i = 0; i < g.n;)
    {
        if (now - g.h[i].last > gap) { ++g.rewanted; g.h[i] = g.h[--g.n]; }
        else ++i;
    }
}

static inline void GraceClear(Grace& g) { g.n = 0; }

} // namespace stm
