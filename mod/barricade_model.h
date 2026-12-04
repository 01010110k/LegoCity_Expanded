// =============================================================================================
//  barricade_model.h - [barricade1] police roadblocks ahead of a wanted driver: the decisions
//  (Notes 113). Pure: numbers and the road table in, places and verdicts out - test\barricade_harness.cpp
//  runs it as is. barricade.h is the engine side (spawning, parking, the officers, removal).
//
//  * The road: barricade_roads.h (generated from the installed roadtraffic.glm, road group 0 - the lanes
//    the city's traffic drives). Locate() finds the road under the driver and which way along it he goes;
//    Walk() follows it ahead, through junctions taking the straightest way on, to a distance along the road.
//  * Where: the first spot between ahead_min and ahead_max along the road that is out of every camera
//    (Hidden: not within view_near of a camera, and beyond hide_dist or outside its cone), at least
//    hide_dist + 10 in a straight line from every player, `spacing` from every other roadblock, and
//    junction_gap from either end of its road (never in a junction: its crossing traffic, its width).
//  * When (Want): wanted at min_level or more, the police have found you (State.seen), driving at
//    min_speed or more, no story mission or foreign pursuit, fewer than max_active out, cooldown over.
//  * What (Layout): police cars ACROSS the road, as many as cover it (car_length each, staggered along
//    the road where they overlap so no two spawn inside each other), up to `cars`; `officers` officers on
//    foot behind them, facing the way you come.
//  * Gone (Verdict): never while a player is in one of its cars; past despawn_far from every player; out of
//    every camera once despawn_behind behind the driver, or once the chase is over; still in view `linger` s
//    after the chase ended and no player within 40 u: faded.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include "barricade_roads.h"

namespace bkm {

static const float kPi = 3.14159265f;
static inline float Clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int   Clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float Hyp(float x, float z) { return std::sqrt(x * x + z * z); }

struct Params
{
    int   enable         = 1;
    int   min_level      = 3;       // wanted level (bricks) from which roadblocks go up
    float min_speed      = 8.0f;    // u/s: you're driving away, not parked
    float ahead_min      = 130.0f;  // u along the road ahead...
    float ahead_max      = 190.0f;  // ...to this far
    float hide_dist      = 110.0f;  // u: farther than this from a camera = not drawn (far view ~90 u, Notes 97 section 9)
    float view_deg       = 80.0f;   // half-angle of a camera's cone
    float view_near      = 45.0f;   // u: this close to a camera = in view whatever the direction
    float spacing        = 220.0f;  // u between two roadblocks
    float cooldown       = 10.0f;   // s after one goes up before the next may
    int   max_active     = 2;       // roadblocks out at once
    int   cars           = 3;       // police cars in one, at most
    float car_length     = 3.0f;    // u a car covers lying across the road (ragdoll log: half length 1.50)
    float stagger        = 1.6f;    // u along the road between two cars that overlap across it (a car is ~1.3 wide)
    int   officers       = 2;       // officers on foot behind the cars
    float officer_back   = 3.2f;    // u behind the line of cars
    float junction_gap   = 10.0f;   // u from a junction at least
    float despawn_behind = 60.0f;   // u behind the driver (and out of view) -> removed
    float despawn_far    = 320.0f;  // u from every player -> removed, whatever
    float linger         = 20.0f;   // s a roadblock still in view may stay after the chase ends
    int   handover       = 1;       // a player on foot near one: its officers join wanted mode's officers on foot
    float handover_range = 25.0f;
    int   log            = 1;
};

inline void Clamp(Params& p)
{
    p.min_level = Clampi(p.min_level, 1, 5);
    p.min_speed = Clampf(p.min_speed, 0.0f, 60.0f);
    p.ahead_min = Clampf(p.ahead_min, 60.0f, 400.0f);
    p.ahead_max = Clampf(p.ahead_max, p.ahead_min, 450.0f);
    p.hide_dist = Clampf(p.hide_dist, 40.0f, 300.0f);
    p.view_deg = Clampf(p.view_deg, 30.0f, 180.0f);
    p.view_near = Clampf(p.view_near, 0.0f, 150.0f);
    p.spacing = Clampf(p.spacing, 30.0f, 2000.0f);
    p.cooldown = Clampf(p.cooldown, 0.0f, 600.0f);
    p.max_active = Clampi(p.max_active, 0, 4);
    p.cars = Clampi(p.cars, 1, 4);
    p.car_length = Clampf(p.car_length, 1.5f, 8.0f);
    p.stagger = Clampf(p.stagger, 1.0f, 6.0f);
    p.officers = Clampi(p.officers, 0, 3);
    p.officer_back = Clampf(p.officer_back, 1.0f, 10.0f);
    p.junction_gap = Clampf(p.junction_gap, 0.0f, 40.0f);
    p.despawn_behind = Clampf(p.despawn_behind, 10.0f, 500.0f);
    p.despawn_far = Clampf(p.despawn_far, p.hide_dist + 20.0f, 3000.0f);
    p.linger = Clampf(p.linger, 0.0f, 600.0f);
    p.handover_range = Clampf(p.handover_range, 3.0f, 80.0f);
}

// ---- the road table ------------------------------------------------------------------------------
struct Net
{
    const int16_t* pts; int nPts;
    const bkr::Road* roads; int nRoads;
    const bkr::Junc* juncs; int nJuncs;
};
inline Net DefaultNet() { return Net{ bkr::kPts, bkr::kNumPts, bkr::kRoads, bkr::kNumRoads, bkr::kJuncs, bkr::kNumJuncs }; }

inline void Pt(const Net& n, int i, float out[3])
{
    for (int k = 0; k < 3; ++k) out[k] = n.pts[3 * i + k] / bkr::kQ;
}
inline float Half(const Net& n, int r) { return n.roads[r].half8 / 8.0f; }

// Where a driver is on the road network: road r, segment k (points k..k+1 of the road), fraction t,
// lateral distance, and which way along the road he travels (+1 = from its first point to its last).
struct Loc { int road, seg; float t, lat; int dir; };

// The road under (px, pz), for a driver heading (hx, hz) (unit). Only segments within maxLat beyond the
// road's half width and lying along the heading (|cos| >= 0.5) count; the nearest wins.
inline bool Locate(const Net& n, float px, float pz, float hx, float hz, float maxLat, Loc& out)
{
    float best = 1e9f; bool ok = false;
    for (int r = 0; r < n.nRoads; ++r)
    {
        const bkr::Road& R = n.roads[r];
        const float half = Half(n, r);
        for (int k = 0; k + 1 < R.n; ++k)
        {
            float a[3], b[3]; Pt(n, R.first + k, a); Pt(n, R.first + k + 1, b);
            const float ex = b[0] - a[0], ez = b[2] - a[2], L = Hyp(ex, ez);
            if (L < 1e-3f) continue;
            // quick reject: the segment's bounding circle
            const float mx = 0.5f * (a[0] + b[0]) - px, mz = 0.5f * (a[2] + b[2]) - pz;
            if (Hyp(mx, mz) > 0.5f * L + half + maxLat) continue;
            float t = ((px - a[0]) * ex + (pz - a[2]) * ez) / (L * L);
            t = Clampf(t, 0.0f, 1.0f);
            const float qx = a[0] + ex * t - px, qz = a[2] + ez * t - pz;
            const float lat = Hyp(qx, qz);
            if (lat > half + maxLat) continue;
            const float c = (ex * hx + ez * hz) / L;
            if (std::fabs(c) < 0.5f) continue;
            if (lat < best) { best = lat; out = Loc{ r, k, t, lat, c >= 0.0f ? 1 : -1 }; ok = true; }
        }
    }
    return ok;
}

// A spot on the road: centre (x, y, z), the road's direction of travel there (unit, x / z), its half width,
// the road, the distance walked along the roads to get there, how many roads were crossed into.
struct Spot { float p[3]; float d[2]; float half; int road; float walked; int hops; float endGap; };   // endGap: u to its road's nearer end

// The road a junction leads on to, for a driver arriving there going (ax, az): the straightest of the others
// (cos >= minCos), and which way along it (+1 = it starts at this junction). The ONLY other road of a junction
// (a bend, a corner) is taken whatever the angle short of a U-turn (cos > -0.5). -1 = none (a dead end, a T or a
// crossing where every way on is a hard turn: which one he takes can't be known).
inline int NextRoad(const Net& n, int junc, int from, float ax, float az, float minCos, int* dirOut, float* costOut = nullptr)
{
    if (junc < 0 || junc >= n.nJuncs) return -1;
    int others = 0;
    for (int s = 0; s < bkr::kJuncSlots; ++s) { const int r = n.juncs[junc].roads[s]; if (r >= 0 && r < n.nRoads && r != from) ++others; }
    if (others == 1) minCos = -0.5f;
    int best = -1, bestDir = 1; float bestC = minCos;
    for (int s = 0; s < bkr::kJuncSlots; ++s)
    {
        const int r = n.juncs[junc].roads[s];
        if (r < 0 || r >= n.nRoads || r == from) continue;
        const bkr::Road& R = n.roads[r];
        if (R.n < 2) continue;
        int dir; float a[3], b[3];
        if (R.ja == junc) { dir = 1; Pt(n, R.first, a); Pt(n, R.first + 1, b); }
        else if (R.jb == junc) { dir = -1; Pt(n, R.first + R.n - 1, a); Pt(n, R.first + R.n - 2, b); }
        else continue;
        const float ex = b[0] - a[0], ez = b[2] - a[2], L = Hyp(ex, ez);
        if (L < 1e-3f) continue;
        const float c = (ex * ax + ez * az) / L;
        if (c > bestC) { bestC = c; best = r; bestDir = dir; }
    }
    if (dirOut) *dirOut = bestDir;
    if (costOut) *costOut = bestC;
    return best;
}

// Follow the road from `at` for `dist` u (along the centre lines; a junction's gap counts as its straight
// distance). False when the road ends (dead end / only hard turns) first or after 60 roads.
inline bool Walk(const Net& n, const Loc& at, float dist, float minCos, Spot& out)
{
    int r = at.road, dir = at.dir;
    const bkr::Road* R = &n.roads[r];
    // the point on the road we start from, and the index of the next point in the direction of travel
    float cur[3];
    {
        float a[3], b[3]; Pt(n, R->first + at.seg, a); Pt(n, R->first + at.seg + 1, b);
        for (int k = 0; k < 3; ++k) cur[k] = a[k] + (b[k] - a[k]) * at.t;
    }
    int next = dir > 0 ? at.seg + 1 : at.seg;          // local index on road r
    float walked = 0.0f;
    int hops = 0;
    float lastD[2] = { 0.0f, 0.0f };
    for (int guard = 0; guard < 4096; ++guard)
    {
        if (next < 0 || next >= R->n)
        {
            // the end of this road: a junction
            const int j = dir > 0 ? R->jb : R->ja;
            int nd = 1;
            const int nr = NextRoad(n, j, r, lastD[0], lastD[1], minCos, &nd);
            if (nr < 0 || ++hops > 60) return false;
            r = nr; dir = nd; R = &n.roads[r];
            next = dir > 0 ? 0 : R->n - 1;
            continue;
        }
        float p[3]; Pt(n, R->first + next, p);
        const float ex = p[0] - cur[0], ez = p[2] - cur[2], L = Hyp(ex, ez);
        if (L > 1e-4f) { lastD[0] = ex / L; lastD[1] = ez / L; }
        if (walked + L >= dist && L > 1e-4f)
        {
            const float t = (dist - walked) / L;
            for (int k = 0; k < 3; ++k) out.p[k] = cur[k] + (p[k] - cur[k]) * t;
            out.d[0] = lastD[0]; out.d[1] = lastD[1];
            out.half = Half(n, r); out.road = r; out.walked = dist; out.hops = hops;
            float e0[3], e1[3]; Pt(n, R->first, e0); Pt(n, R->first + R->n - 1, e1);
            out.endGap = std::fmin(Hyp(out.p[0] - e0[0], out.p[2] - e0[2]), Hyp(out.p[0] - e1[0], out.p[2] - e1[2]));
            if ((dir > 0 && next == 0) || (dir < 0 && next == R->n - 1)) out.endGap = 0.0f;   // in a junction's gap
            return true;
        }
        walked += L;
        for (int k = 0; k < 3; ++k) cur[k] = p[k];
        next += dir;
    }
    return false;
}

// ---- seeing ---------------------------------------------------------------------------------------
struct Cam { float p[3], f[3]; };            // position, unit forward

inline bool InCam(const Cam& c, float x, float y, float z, const Params& p)
{
    const float dx = x - c.p[0], dy = y - c.p[1], dz = z - c.p[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d < p.view_near) return true;
    if (d > p.hide_dist) return false;                       // past the drawn radius
    const float cosA = std::cos(p.view_deg * kPi / 180.0f);
    return (dx * c.f[0] + dy * c.f[1] + dz * c.f[2]) > cosA * d;
}
// A roadblock is seen when any of its corners (centre +- half width across, +- 4 u along) is.
inline bool Seen(const Cam* cams, int nCam, const float c[3], const float d[2], float half, const Params& p)
{
    const float nx = -d[1], nz = d[0];
    const float off[5][2] = { { 0, 0 }, { half, 4 }, { -half, 4 }, { half, -4 }, { -half, -4 } };
    for (int i = 0; i < nCam; ++i)
        for (const auto& o : off)
            if (InCam(cams[i], c[0] + nx * o[0] + d[0] * o[1], c[1] + 0.8f, c[2] + nz * o[0] + d[1] * o[1], p)) return true;
    return false;
}

// ---- when ------------------------------------------------------------------------------------------
struct Driver
{
    bool  here;          // in the game
    int   level;         // wanted level
    bool  seen;          // the police have found him (wanted_model State.seen)
    bool  driving;       // in a vehicle (a car: not a boat / aircraft)
    float speed;         // u/s
    float p[3];          // position
    float v[2];          // velocity x / z
};

enum Block : uint8_t { kGo = 0, kOff, kMission, kLevel, kNotSeen, kOnFoot, kSlow, kFull, kCooling };
inline const char* BlockName(int b)
{
    static const char* n[] = { "go", "off", "mission / foreign pursuit", "level too low", "police haven't found him",
                               "on foot / not a car", "too slow", "max_active out", "cooling down" };
    return b >= 0 && b <= kCooling ? n[b] : "?";
}

// May a roadblock go up for this driver now?
inline int Want(const Params& p, bool on, bool blocked, const Driver& d, int active, float cool)
{
    if (!on || !p.enable || p.max_active <= 0) return kOff;
    if (blocked) return kMission;
    if (!d.here || d.level < p.min_level) return kLevel;
    if (!d.seen) return kNotSeen;
    if (!d.driving) return kOnFoot;
    if (d.speed < p.min_speed) return kSlow;
    if (active >= p.max_active) return kFull;
    if (cool > 0.0f) return kCooling;
    return kGo;
}

struct Other { float p[3]; };                 // an existing roadblock's centre, or another player

// The spot for a new roadblock ahead of driver d, or false. Tries every 5 u from ahead_min to ahead_max.
// Why it failed, for the log: 0 = no road under him, 1 = the road ends, 2 = every spot was seen / too close.
inline bool FindSpot(const Net& n, const Params& p, const Driver& d, const Cam* cams, int nCam,
                     const Other* blocks, int nBlocks, const Other* players, int nPlayers, Spot& out, int* why = nullptr)
{
    if (why) *why = 0;
    const float sp = Hyp(d.v[0], d.v[1]);
    if (sp < 0.5f) return false;
    const float hx = d.v[0] / sp, hz = d.v[1] / sp;
    Loc at;
    if (!Locate(n, d.p[0], d.p[2], hx, hz, 3.0f, at)) return false;
    if (why) *why = 1;
    for (float dist = p.ahead_min; dist <= p.ahead_max + 0.01f; dist += 5.0f)
    {
        Spot s;
        if (!Walk(n, at, dist, 0.35f, s)) return false;      // the road ends before here: nothing farther either
        if (why) *why = 2;
        bool ok = s.endGap >= p.junction_gap;
        for (int i = 0; i < nPlayers && ok; ++i)
            if (Hyp(s.p[0] - players[i].p[0], s.p[2] - players[i].p[2]) < p.hide_dist + 10.0f) ok = false;
        for (int i = 0; i < nBlocks && ok; ++i)
            if (Hyp(s.p[0] - blocks[i].p[0], s.p[2] - blocks[i].p[2]) < p.spacing) ok = false;
        if (ok && Seen(cams, nCam, s.p, s.d, s.half, p)) ok = false;
        if (ok) { out = s; return true; }
    }
    return false;
}

// ---- what --------------------------------------------------------------------------------------------
struct Piece { float p[3]; float f[2]; bool officer; };      // where, facing (unit x / z: a car's nose, an officer's look)
static const int kMaxPieces = 7;                              // 4 cars + 3 officers

// The pieces of a roadblock at s. Cars lie across the road (their noses alternate left / right), spread to cover
// it edge to edge; where they would overlap across the road, every other one stands `stagger` farther along.
// Officers stand officer_back behind the line, facing back down the road (the way the driver comes).
inline int Layout(const Params& p, const Spot& s, Piece out[kMaxPieces])
{
    const float nx = -s.d[1], nz = s.d[0];                    // across the road (left of travel)
    const float usable = std::fmax(2.0f * s.half - 0.3f, p.car_length);
    int nCar = static_cast<int>(std::ceil(usable / p.car_length - 0.05f));
    nCar = Clampi(nCar, 1, p.cars);
    const float span = std::fmin(usable, nCar * p.car_length);
    const float step = nCar > 1 ? (span - p.car_length) / (nCar - 1) : 0.0f;
    const bool overlap = nCar > 1 && step < p.car_length + 0.1f;     // closer than a car's length (+ a hand): staggered
    int k = 0;
    for (int i = 0; i < nCar; ++i)
    {
        const float lat = -span * 0.5f + p.car_length * 0.5f + step * i;
        const float along = overlap && (i & 1) ? p.stagger : 0.0f;
        Piece& c = out[k++];
        c.p[0] = s.p[0] + nx * lat + s.d[0] * along;
        c.p[1] = s.p[1];
        c.p[2] = s.p[2] + nz * lat + s.d[1] * along;
        const float sg = (i & 1) ? -1.0f : 1.0f;
        c.f[0] = nx * sg; c.f[1] = nz * sg;
        c.officer = false;
    }
    const float back = (overlap ? p.stagger : 0.0f) + p.officer_back;
    const float spread = std::fmin(s.half - 0.4f, 1.0f);
    for (int i = 0; i < p.officers && k < kMaxPieces; ++i)
    {
        const float lat = p.officers == 1 ? 0.0f : -spread + 2.0f * spread * i / (p.officers - 1);
        Piece& o = out[k++];
        o.p[0] = s.p[0] + nx * lat + s.d[0] * back;
        o.p[1] = s.p[1];
        o.p[2] = s.p[2] + nz * lat + s.d[1] * back;
        o.f[0] = -s.d[0]; o.f[1] = -s.d[1];
        o.officer = true;
    }
    return k;
}

// ---- gone ----------------------------------------------------------------------------------------------
enum Verdict : uint8_t { kKeep = 0, kRemove, kFade };
// dMin: u to the nearest player; behind: how far behind the driver it lies (along his heading, + = behind);
// inView: seen by a camera now; chaseOn: its driver is still wanted at min_level and nothing blocks;
// endT: s since the chase ended (0 while on); ridden: a player is in one of its cars; receding: the nearest
// player has been getting farther from it (he took another road) - gone once out of view and past hide_dist.
inline uint8_t Judge(const Params& p, float dMin, float behind, bool inView, bool chaseOn, float endT, bool ridden,
                     bool receding = false)
{
    if (ridden) return kKeep;
    if (dMin > p.despawn_far) return kRemove;
    if (!inView && behind > p.despawn_behind) return kRemove;
    if (!inView && receding && dMin > p.hide_dist) return kRemove;
    if (!chaseOn)
    {
        if (!inView && dMin > 40.0f) return kRemove;
        if (inView && endT > p.linger && dMin > 40.0f) return kFade;
    }
    return kKeep;
}

// How far behind the driver a point lies (along his heading; + = behind him). No heading: 0.
inline float Behind(const Driver& d, const float c[3])
{
    const float sp = Hyp(d.v[0], d.v[1]);
    if (sp < 0.5f) return 0.0f;
    return -((c[0] - d.p[0]) * d.v[0] + (c[2] - d.p[2]) * d.v[1]) / sp;
}

} // namespace bkm
