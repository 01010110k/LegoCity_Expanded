// =============================================================================================
//  fleet_model.h - [fleet1] boats as single boats with their own business (2026-11-29, Notes 97).
//  Pure (no engine calls): every decision fleet.h makes, so test\fleet_harness.cpp can run them.
//
//  What replaces the lane traffic (Notes 56 section 8: every stock traffic boat is put on the boat lane
//  nearest the camera, 20..80 u away, mostly AHEAD of it, and follows that lane - the conveyor belt, and
//  the pop-ins):
//    * the water map (fleet_map.h, generated from the city's collision by World\fleet): 4 u cells, sea or
//      not; the clearance of each sea cell (u to the nearest land cell) is rebuilt here at load;
//    * each boat is an agent with a behaviour - cruise between places (docks, shore spots, beaches, the
//      stock channels), fish (go to a spot off a coast, stop, wait, move on), a speedboat (fast legs over
//      open water, now and then a lap round an island), anchored (stays put), a harbour patrol (police
//      boat, legs round where it started), a ferry (back and forth between two docks);
//    * a leg is planned over the water map (A* on the cells, kept `clear` u off land, string-pulled to a
//      few waypoints) and handed to the engine's own DriveTo task (#STRAIGHTLINE waypoints - the shipped
//      boat races' call), which steers and throttles the boat;
//    * boats appear and go ONLY out of every player's view: a new boat at spawn_min..spawn_max u from a
//      player, out of every camera's cone; a boat goes once it has been out of every cone for hidden_s
//      and is farther than `remove` u from every player (or farther than remove_any, beyond the draw
//      distance) - never nearer than `keep` u, never one a player rides;
//    * how many: max_boats in all, per_area round each player, scaled by how much water is round him;
//    * they keep out of each other's way and give players room (the one with the other on its right
//      gives way: slows and steps right; everyone gives way to a player).
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>

namespace flm {

static const float kPi = 3.14159265f;
static inline float Clampf(float v, float lo, float hi) { return !(v >= lo) ? lo : v > hi ? hi : v; }
static inline float Hyp(float x, float z) { return std::sqrt(x * x + z * z); }

// ---- parameters ([fleet] in lcudrive.ini) ---------------------------------------------------------
struct Params
{
    int   enable      = 1;        // 0 = the stock boat traffic (and boats.h's [boats] handling of it)
    int   stock       = 0;        // 1 = keep the stock lane traffic too (0: no new stock traffic boats while the fleet runs)
    float stock_fallback = 40.0f; // s: a player with water round him and none of our boats near this long -> the stock lane
                                  //    traffic runs beside the fleet for 90 s (0 = never)
    int   max_boats   = 10;       // in all (1 .. 16)
    int   per_area    = 5;        // round one player, at the most
    float density     = 10.0f;    // boats per 100,000 u2 of sea within area_radius of a player (then capped by per_area)
    float area_radius = 130.0f;   // u: "round a player" - inside the far view (fleet2: 280 put every boat out of sight)
    int   min_area    = 2;        // at least this many round a player with any real water near (>= 8,000 u2)
    float spawn_min   = 55.0f;    // u from every player (out of every view) - inside the streamed / drawn radius
    float spawn_max   = 110.0f;
    float keep        = 50.0f;    // u: never removed nearer than this to a player
    float remove      = 170.0f;   // u: out of every view and farther than this from every player -> removed
    float remove_any  = 260.0f;   // u: removed even in view (past the far view nothing is drawn)
    float reach       = 150.0f;   // u: every goal within this of a player (the boats keep their business round you)
    float hidden_s    = 2.0f;     // s out of every view before it may go
    float view_deg    = 80.0f;    // half-angle of a camera's cone counted as "in view" (generous: wide FOVs, split screen)
    float view_near   = 45.0f;    // u: this close to a camera counts as in view whatever the direction
    float spawn_gap_s = 1.0f;     // s between two spawns
    int   drivers     = 1;        // 1 = a crowd character at the wheel (CreateKrawlieDriver's call)
    float cruise_speed = 6.0f;    // DriveTo speeds, u/s (measured in play: the stock boats top out near 5 u/s;
    float fish_speed   = 5.0f;    //   asked under ~4.5 a boat barely moves - 3.1 / 3.2 / 4.0 gave 0.8 / 0.0 / 0.8 u/s)
    float speedboat_speed = 12.0f;
    float ferry_speed  = 5.5f;
    float patrol_speed = 7.0f;
    int   w_cruise = 34, w_fish = 20, w_speed = 14, w_anchor = 16, w_patrol = 8, w_ferry = 8;   // behaviour weights
    float avoid       = 1.0f;     // 0 = no give-way / player room
    int   log         = 1;
};

static inline void Sanitize(Params& p)
{
    p.max_boats = p.max_boats < 0 ? 0 : p.max_boats > 16 ? 16 : p.max_boats;
    p.per_area = p.per_area < 0 ? 0 : p.per_area > 16 ? 16 : p.per_area;
    p.min_area = p.min_area < 0 ? 0 : p.min_area > p.per_area ? p.per_area : p.min_area;
    p.reach = Clampf(p.reach, 60.0f, 800.0f);
    p.stock_fallback = p.stock_fallback <= 0.0f ? 0.0f : Clampf(p.stock_fallback, 10.0f, 3600.0f);
    p.density = Clampf(p.density, 0.0f, 50.0f);
    p.area_radius = Clampf(p.area_radius, 60.0f, 600.0f);
    p.spawn_min = Clampf(p.spawn_min, 35.0f, 500.0f);
    p.spawn_max = Clampf(p.spawn_max, p.spawn_min + 20.0f, 600.0f);
    p.keep = Clampf(p.keep, 25.0f, 300.0f);
    p.remove = Clampf(p.remove, p.spawn_max + 10.0f, 1200.0f);
    p.remove_any = Clampf(p.remove_any, p.remove + 30.0f, 3000.0f);
    p.hidden_s = Clampf(p.hidden_s, 0.5f, 30.0f);
    p.view_deg = Clampf(p.view_deg, 30.0f, 180.0f);
    p.view_near = Clampf(p.view_near, 0.0f, 150.0f);
    p.spawn_gap_s = Clampf(p.spawn_gap_s, 0.25f, 30.0f);
    p.cruise_speed = Clampf(p.cruise_speed, 4.5f, 30.0f);
    p.fish_speed = Clampf(p.fish_speed, 4.5f, 30.0f);
    p.speedboat_speed = Clampf(p.speedboat_speed, 4.5f, 40.0f);
    p.ferry_speed = Clampf(p.ferry_speed, 4.5f, 30.0f);
    p.patrol_speed = Clampf(p.patrol_speed, 4.5f, 30.0f);
    int* w[] = { &p.w_cruise, &p.w_fish, &p.w_speed, &p.w_anchor, &p.w_patrol, &p.w_ferry };
    for (int* v : w) *v = *v < 0 ? 0 : *v > 1000 ? 1000 : *v;
    p.avoid = Clampf(p.avoid, 0.0f, 2.0f);
}

// ---- a small deterministic random source (the harness replays runs) ---------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    uint32_t Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float U() { return (Next() >> 8) * (1.0f / 16777216.0f); }
    float R(float a, float b) { return a + (b - a) * U(); }
    int I(int n) { return n > 0 ? static_cast<int>(Next() % static_cast<uint32_t>(n)) : 0; }
};

// ---- the water map ------------------------------------------------------------------------------
struct Grid
{
    int nx = 0, nz = 0;
    float x0 = 0, z1 = 0, step = 4;
    std::vector<uint8_t> clear;          // u to the nearest land cell (0 = land / off the map), capped 250
    int Idx(int r, int c) const { return r * nx + c; }
    bool Cell(float x, float z, int& r, int& c) const
    {
        c = static_cast<int>(std::floor((x - x0) / step)); r = static_cast<int>(std::floor((z1 - z) / step));
        return r >= 0 && r < nz && c >= 0 && c < nx;
    }
    float Clear(float x, float z) const { int r, c; return Cell(x, z, r, c) ? clear[Idx(r, c)] : 0.0f; }
    float Cx(int c) const { return x0 + (c + 0.5f) * step; }
    float Cz(int r) const { return z1 - (r + 0.5f) * step; }
    bool Ok() const { return nx > 0 && nz > 0 && clear.size() == static_cast<size_t>(nx) * nz; }
};

// Runs alternate land / sea, land first, row-major. Clearance by a two-pass 8-neighbour chamfer (3-4
// weights, within 8 % of the true distance). False: the runs do not add up to the grid.
static bool BuildGrid(Grid& g, int nx, int nz, float x0, float z1, float step, const uint16_t* runs, int nRuns)
{
    g.nx = nx; g.nz = nz; g.x0 = x0; g.z1 = z1; g.step = step;
    const size_t n = static_cast<size_t>(nx) * nz;
    std::vector<uint8_t> sea(n, 0);
    size_t at = 0; bool s = false;
    for (int i = 0; i < nRuns; ++i)
    {
        if (at + runs[i] > n) return false;
        if (s) std::memset(&sea[at], 1, runs[i]);
        at += runs[i]; s = !s;
    }
    if (at != n) return false;
    std::vector<uint16_t> d(n);
    const uint16_t kBig = 60000;
    for (size_t i = 0; i < n; ++i) d[i] = sea[i] ? kBig : 0;
    auto relax = [&](int r, int c, int dr, int dc, uint16_t w) {
        const int rr = r + dr, cc = c + dc;
        uint16_t& v = d[static_cast<size_t>(r) * nx + c];
        const uint16_t o = (rr < 0 || rr >= nz || cc < 0 || cc >= nx) ? 0 : d[static_cast<size_t>(rr) * nx + cc];
        if (o + w < v) v = static_cast<uint16_t>(o + w);
    };
    for (int r = 0; r < nz; ++r) for (int c = 0; c < nx; ++c)
        if (d[static_cast<size_t>(r) * nx + c]) { relax(r, c, -1, -1, 4); relax(r, c, -1, 0, 3); relax(r, c, -1, 1, 4); relax(r, c, 0, -1, 3); }
    for (int r = nz - 1; r >= 0; --r) for (int c = nx - 1; c >= 0; --c)
        if (d[static_cast<size_t>(r) * nx + c]) { relax(r, c, 1, 1, 4); relax(r, c, 1, 0, 3); relax(r, c, 1, -1, 4); relax(r, c, 0, 1, 3); }
    g.clear.assign(n, 0);
    for (size_t i = 0; i < n; ++i)
    {
        if (!sea[i]) continue;
        // chamfer units of a third of a cell; centre to the nearest land cell's centre, less half a cell
        const float u = d[i] / 3.0f * step - step * 0.5f;
        g.clear[i] = static_cast<uint8_t>(Clampf(u, 1.0f, 250.0f));
    }
    return true;
}

// Every 2 u along a -> b at least minC clear (a sea cell with that clearance).
static bool Los(const Grid& g, float ax, float az, float bx, float bz, float minC)
{
    const float L = Hyp(bx - ax, bz - az);
    const int n = static_cast<int>(L / 2.0f) + 1;
    for (int k = 0; k <= n; ++k)
    {
        const float t = static_cast<float>(k) / n;
        if (g.Clear(ax + (bx - ax) * t, az + (bz - az) * t) < minC) return false;
    }
    return true;
}

// A* over the cells (8 neighbours) from a to b, only through cells >= minC clear - except near the two
// ends (within `endR` u), where >= 2 u is enough (a dock, a fishing spot close in). The cost of a step
// grows as the water narrows (open water is preferred). The window is the two ends' box + `margin`.
// The path is string-pulled to at most maxN waypoints (b is the last). Returns the count, 0 = no way.
struct PlanOut { float x[32], z[32]; int n = 0; int expanded = 0; };
static int Plan(const Grid& g, float ax, float az, float bx, float bz, float minC, PlanOut& out, int maxN = 24,
                float margin = 160.0f, float endR = 24.0f)
{
    out.n = 0; out.expanded = 0;
    if (!g.Ok()) return 0;
    if (maxN > 32) maxN = 32;
    int ar, ac, br, bc;
    if (!g.Cell(ax, az, ar, ac) || !g.Cell(bx, bz, br, bc)) return 0;
    const int m = static_cast<int>(margin / g.step) + 2;
    const int r0 = std::max(0, std::min(ar, br) - m), r1 = std::min(g.nz - 1, std::max(ar, br) + m);
    const int c0 = std::max(0, std::min(ac, bc) - m), c1 = std::min(g.nx - 1, std::max(ac, bc) + m);
    const int W = c1 - c0 + 1, H = r1 - r0 + 1;
    if (W * H > 260 * 260) return 0;                                   // a leg is never that long (the callers keep to ~500 u)
    const float endR2 = endR * endR;
    auto pass = [&](int r, int c) -> bool {
        const float cl = g.clear[g.Idx(r, c)];
        if (cl >= minC) return true;
        if (cl < 2.0f) return false;
        const float x = g.Cx(c), z = g.Cz(r);
        return (x - ax) * (x - ax) + (z - az) * (z - az) < endR2 || (x - bx) * (x - bx) + (z - bz) * (z - bz) < endR2;
    };
    if (!pass(ar, ac) || !pass(br, bc)) return 0;
    std::vector<float> cost(static_cast<size_t>(W) * H, 1e30f);
    std::vector<int> from(static_cast<size_t>(W) * H, -1);
    std::vector<uint8_t> done(static_cast<size_t>(W) * H, 0);
    struct Node { float f; int i; bool operator<(const Node& o) const { return f > o.f; } };
    std::vector<Node> heap;
    auto L = [&](int r, int c) { return (r - r0) * W + (c - c0); };
    auto hcost = [&](int r, int c) { return Hyp(static_cast<float>(r - br), static_cast<float>(c - bc)) * g.step; };
    const int s = L(ar, ac), t = L(br, bc);
    cost[s] = 0; heap.push_back({ hcost(ar, ac), s });
    static const int dr[8] = { -1, -1, -1, 0, 0, 1, 1, 1 }, dc[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };
    bool found = false;
    while (!heap.empty())
    {
        std::pop_heap(heap.begin(), heap.end()); const Node nd = heap.back(); heap.pop_back();
        if (done[nd.i]) continue;
        done[nd.i] = 1; ++out.expanded;
        if (nd.i == t) { found = true; break; }
        const int r = nd.i / W + r0, c = nd.i % W + c0;
        for (int k = 0; k < 8; ++k)
        {
            const int rr = r + dr[k], cc = c + dc[k];
            if (rr < r0 || rr > r1 || cc < c0 || cc > c1 || !pass(rr, cc)) continue;
            if (dr[k] && dc[k] && (!pass(r, cc) || !pass(rr, c))) continue;          // no corner cutting
            const int j = L(rr, cc);
            if (done[j]) continue;
            const float cl = g.clear[g.Idx(rr, cc)];
            const float narrow = cl < 24.0f ? 1.0f + (24.0f - cl) / 12.0f : 1.0f;
            const float nc = cost[nd.i] + ((dr[k] && dc[k]) ? 1.4142f : 1.0f) * g.step * narrow;
            if (nc < cost[j]) { cost[j] = nc; from[j] = nd.i; heap.push_back({ nc + hcost(rr, cc), j }); std::push_heap(heap.begin(), heap.end()); }
        }
    }
    if (!found) return 0;
    std::vector<int> cells;
    for (int i = t; i >= 0; i = from[i]) { cells.push_back(i); if (i == s) break; }
    std::reverse(cells.begin(), cells.end());
    // string-pull: from each kept point, the farthest cell still in sight (sampled with `pass`)
    auto px = [&](int i) { return g.Cx(i % W + c0); };
    auto pz = [&](int i) { return g.Cz(i / W + r0); };
    auto sight = [&](float x0_, float z0_, float x1_, float z1_) {
        const float Ln = Hyp(x1_ - x0_, z1_ - z0_);
        const int n = static_cast<int>(Ln / 2.0f) + 1;
        for (int k = 0; k <= n; ++k)
        {
            const float tt = static_cast<float>(k) / n;
            int r, c;
            if (!g.Cell(x0_ + (x1_ - x0_) * tt, z0_ + (z1_ - z0_) * tt, r, c) || !pass(r, c)) return false;
        }
        return true;
    };
    float cx = ax, cz = az;
    size_t at = 0;
    while (at + 1 < cells.size() && out.n < maxN)
    {
        size_t best = at + 1;
        for (size_t j = cells.size() - 1; j > at + 1; --j)
            if (sight(cx, cz, px(cells[j]), pz(cells[j]))) { best = j; break; }
        at = best;
        cx = (at == cells.size() - 1) ? bx : px(cells[at]);
        cz = (at == cells.size() - 1) ? bz : pz(cells[at]);
        out.x[out.n] = cx; out.z[out.n] = cz; ++out.n;
    }
    if (out.n == 0 || out.x[out.n - 1] != bx || out.z[out.n - 1] != bz)
    {
        if (out.n == maxN) return 0;                                    // too winding to hand over whole
        out.x[out.n] = bx; out.z[out.n] = bz; ++out.n;
    }
    return out.n;
}

// Plan, and when there is no way that wide, narrower (a harbour mouth, a channel between islands) and
// through a wider window (a way round a long island), down to 3 u off land.
static int PlanRelaxed(const Grid& g, float ax, float az, float bx, float bz, float minC, PlanOut& out, int maxN = 24)
{
    const float tries[][2] = { { minC, 160.0f }, { minC, 320.0f }, { std::min(minC, 5.0f), 320.0f }, { 3.0f, 400.0f } };
    for (const auto& t : tries)
        if (Plan(g, ax, az, bx, bz, t[0], out, maxN, t[1])) return out.n;
    return 0;
}

// ---- the cameras -----------------------------------------------------------------------------------
struct Cam { float p[3], f[3]; };       // position, unit forward

static inline bool InCam(const Cam& c, float x, float y, float z, const Params& p)
{
    const float dx = x - c.p[0], dy = y - c.p[1], dz = z - c.p[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d < p.view_near) return true;
    const float cosA = std::cos(p.view_deg * kPi / 180.0f);
    return (dx * c.f[0] + dy * c.f[1] + dz * c.f[2]) > cosA * d;
}
static inline bool InAnyView(const Cam* cams, int n, float x, float y, float z, const Params& p)
{
    for (int i = 0; i < n; ++i) if (InCam(cams[i], x, y, z, p)) return true;
    return false;
}

// ---- behaviours ---------------------------------------------------------------------------------------
enum Beh : int { kCruise = 0, kFish, kSpeed, kAnchor, kPatrol, kFerry, kBehs };
static inline const char* BehName(int b)
{
    static const char* n[] = { "cruiser", "fishing boat", "speedboat", "anchored boat", "harbour patrol", "ferry" };
    return b >= 0 && b < kBehs ? n[b] : "?";
}
static inline float BehSpeed(int b, const Params& p)
{
    switch (b)
    {
    case kFish: return p.fish_speed;
    case kSpeed: return p.speedboat_speed;
    case kPatrol: return p.patrol_speed;
    case kFerry: return p.ferry_speed;
    default: return p.cruise_speed;
    }
}
static inline float BehClear(int b) { return b == kFerry ? 12.0f : b == kSpeed ? 10.0f : 7.0f; }   // u off land on a leg

// The behaviour of a new boat. `ferryUp` / `patrolUp`: one of them is already out (one of each at a time).
static int PickBeh(Rng& rng, const Params& p, bool ferryUp, bool patrolUp, bool docksNear)
{
    int w[kBehs] = { p.w_cruise, p.w_fish, p.w_speed, p.w_anchor, ferryUp ? 0 : p.w_patrol, (ferryUp || !docksNear) ? 0 : p.w_ferry };
    if (patrolUp) w[kPatrol] = 0;
    int sum = 0; for (int v : w) sum += v;
    if (sum <= 0) return kCruise;
    int k = rng.I(sum);
    for (int b = 0; b < kBehs; ++b) { if (k < w[b]) return b; k -= w[b]; }
    return kCruise;
}

// The places (fleet_map.h's Poi, copied so the harness can build its own).
enum : uint8_t { kDock = 0, kShore = 1, kBeach = 2, kOpen = 3, kChannel = 4 };
struct Place { float x, z; uint8_t kind; };

struct Goal { float x, z; float idle; float speed; bool arrive; int ring; };   // idle: s stopped there (0 = pass on)

// The next place for a boat at (x, z). `pl` / `nPl`: the players (x, z) - a boat keeps its business near
// them (within `reach` u of one; a ferry reach + 250). `home`: where a patrol keeps to. False: nothing fits (the
// caller tries again later, and the boat idles).
static bool PickGoal(const Grid& g, Rng& rng, int beh, float x, float z, const Place* pl_, int nPlace, const float (*pls)[2],
                     int nPl, const float home[2], const Params& p, Goal& out, int legsDone)
{
    out = Goal{}; out.ring = -1;
    out.speed = BehSpeed(beh, p) * rng.R(0.85f, 1.15f);
    const float reach = beh == kFerry ? p.reach + 250.0f : p.reach;
    auto nearPlayer = [&](float px, float pz) {
        for (int i = 0; i < nPl; ++i) if (Hyp(px - pls[i][0], pz - pls[i][1]) < reach) return true;
        return nPl == 0;
    };
    auto pickPlace = [&](unsigned kinds, float dmin, float dmax, const float* centre) -> int {
        int cand[64]; int n = 0;
        const float cx = centre ? centre[0] : x, cz = centre ? centre[1] : z;
        for (int i = 0; i < nPlace; ++i)
        {
            if (!(kinds & (1u << pl_[i].kind))) continue;
            const float d = Hyp(pl_[i].x - cx, pl_[i].z - cz);
            if (d < dmin || d > dmax || !nearPlayer(pl_[i].x, pl_[i].z)) continue;
            if (Hyp(pl_[i].x - x, pl_[i].z - z) < 30.0f) continue;             // not where it is now
            if (n < 64) cand[n++] = i; else cand[rng.I(64)] = i;
        }
        return n ? cand[rng.I(n)] : -1;
    };
    auto randomWater = [&](float dmin, float dmax, float cmin, float cmax) -> bool {
        for (int tries = 0; tries < 24; ++tries)
        {
            const float a = rng.R(0.0f, 2.0f * kPi), d = rng.R(dmin, dmax);
            const float tx = x + d * std::cos(a), tz = z + d * std::sin(a), c = g.Clear(tx, tz);
            if (c >= cmin && c <= cmax && nearPlayer(tx, tz)) { out.x = tx; out.z = tz; return true; }
        }
        return false;
    };
    switch (beh)
    {
    case kCruise:
    {
        const int i = pickPlace((1u << kDock) | (1u << kShore) | (1u << kBeach) | (1u << kChannel) | (1u << kOpen), 70.0f, 240.0f, nullptr);
        if (i < 0) return randomWater(70.0f, 220.0f, 12.0f, 250.0f);
        out.x = pl_[i].x; out.z = pl_[i].z;
        const bool stop = pl_[i].kind == kDock || (pl_[i].kind == kBeach && rng.U() < 0.5f);
        out.arrive = stop; out.idle = stop ? rng.R(6.0f, 20.0f) : 0.0f;
        return true;
    }
    case kFish:
    {
        if (legsDone >= 3) { Goal c; if (!PickGoal(g, rng, kCruise, x, z, pl_, nPlace, pls, nPl, home, p, c, 0)) return false; out = c; out.speed = BehSpeed(kFish, p) * 1.4f; return true; }
        const int i = pickPlace((1u << kShore) | (1u << kBeach) | (1u << kOpen), legsDone ? 25.0f : 40.0f, legsDone ? 90.0f : 160.0f, nullptr);
        if (i < 0) { if (!randomWater(legsDone ? 25.0f : 40.0f, legsDone ? 90.0f : 150.0f, 9.0f, 35.0f)) return false; out.arrive = true; out.idle = rng.R(50.0f, 140.0f); return true; }
        // a spot a little off the place, not on it (several fishing boats never share one point)
        const float a = rng.R(0.0f, 2.0f * kPi), r = rng.R(0.0f, 14.0f);
        out.x = pl_[i].x + r * std::cos(a); out.z = pl_[i].z + r * std::sin(a);
        if (g.Clear(out.x, out.z) < 6.0f || !nearPlayer(out.x, out.z)) { out.x = pl_[i].x; out.z = pl_[i].z; }
        out.arrive = true; out.idle = rng.R(50.0f, 140.0f);
        return true;
    }
    case kSpeed:
    {
        for (int tries = 0; tries < 24; ++tries)
        {
            const float a = rng.R(0.0f, 2.0f * kPi), d = rng.R(60.0f, 170.0f);
            const float tx = x + d * std::cos(a), tz = z + d * std::sin(a);
            if (g.Clear(tx, tz) >= 14.0f && nearPlayer(tx, tz)) { out.x = tx; out.z = tz; return true; }
        }
        return false;
    }
    case kPatrol:
    {
        const int i = pickPlace((1u << kShore) | (1u << kChannel) | (1u << kDock) | (1u << kOpen), 0.0f, 200.0f, home);
        if (i < 0) return randomWater(60.0f, 180.0f, 10.0f, 250.0f);
        out.x = pl_[i].x; out.z = pl_[i].z;
        out.arrive = rng.U() < 0.3f; out.idle = out.arrive ? rng.R(4.0f, 10.0f) : 0.0f;
        return true;
    }
    case kFerry:
    {
        // the dock farthest from where it is, 150..700 u away (it ping-pongs between two)
        int best = -1; float bd = 0;
        for (int i = 0; i < nPlace; ++i)
        {
            if (pl_[i].kind != kDock) continue;
            const float d = Hyp(pl_[i].x - x, pl_[i].z - z);
            if (d >= 100.0f && d <= 500.0f && d > bd && nearPlayer(pl_[i].x, pl_[i].z)) { bd = d; best = i; }
        }
        if (best < 0) return false;
        out.x = pl_[best].x; out.z = pl_[best].z; out.arrive = true; out.idle = rng.R(14.0f, 26.0f);
        return true;
    }
    default: return false;
    }
}

// ---- no two boats on one line (fleet4) ----------------------------------------------------------------
// The places are sparse: two boats near each other picked the same one and ran the same straight leg - a file.
// So a goal near another boat's goal (or where another boat is) is refused, every goal is moved off its place by
// a random few u, and the middle waypoints of a leg are nudged sideways (each nudge kept in sight of its neighbours).
static bool GoalTaken(float gx, float gz, const float (*others)[2], int n, float r)
{
    for (int i = 0; i < n; ++i) if (Hyp(gx - others[i][0], gz - others[i][1]) < r) return true;
    return false;
}

// Move the goal up to `r` u off where it is, to sea at least `minC` clear (a few tries; unchanged if none fits).
static void JitterGoal(const Grid& g, Rng& rng, Goal& goal, float r, float minC)
{
    for (int k = 0; k < 8; ++k)
    {
        const float a = rng.R(0.0f, 2.0f * kPi), d = rng.R(0.3f * r, r);
        const float x = goal.x + d * std::cos(a), z = goal.z + d * std::sin(a);
        if (g.Clear(x, z) >= minC) { goal.x = x; goal.z = z; return; }
    }
}

// Nudge each middle waypoint of a leg (not the last) up to `amp` u sideways, where it stays `minC` clear and in
// sight (>= 3 u) of the point before and after it. (sx, sz): where the leg starts.
static void JitterPath(const Grid& g, Rng& rng, PlanOut& o, float sx, float sz, float amp, float minC)
{
    for (int i = 0; i + 1 < o.n; ++i)
    {
        const float px = i ? o.x[i - 1] : sx, pz = i ? o.z[i - 1] : sz;
        float dx = o.x[i + 1] - px, dz = o.z[i + 1] - pz; const float l = Hyp(dx, dz);
        if (l < 1.0f) continue;
        dx /= l; dz /= l;
        const float s = rng.R(-amp, amp);
        const float nx = o.x[i] - dz * s, nz = o.z[i] + dx * s;
        if (g.Clear(nx, nz) >= minC && Los(g, px, pz, nx, nz, 3.0f) && Los(g, nx, nz, o.x[i + 1], o.z[i + 1], 3.0f)) { o.x[i] = nx; o.z[i] = nz; }
    }
}

// Is there a dock pair a ferry could work near (x, z)?
static bool DocksNear(const Place* pl_, int n, float x, float z, float reach)
{
    int k = 0;
    for (int i = 0; i < n; ++i) if (pl_[i].kind == kDock && Hyp(pl_[i].x - x, pl_[i].z - z) < reach) ++k;
    return k >= 2;
}

// ---- population ---------------------------------------------------------------------------------------
// How many boats belong round a player at (x, z): the sea within area_radius x density, capped.
static int Wanted(const Grid& g, float x, float z, const Params& p)
{
    if (!g.Ok()) return 0;
    const float R = p.area_radius, st = 16.0f;
    int sea = 0, all = 0;
    for (float dz = -R; dz <= R; dz += st)
        for (float dx = -R; dx <= R; dx += st)
        {
            if (dx * dx + dz * dz > R * R) continue;
            ++all; if (g.Clear(x + dx, z + dz) > 0.0f) ++sea;
        }
    const float area = sea * st * st;
    int n = static_cast<int>(std::floor(area / 100000.0f * p.density + 0.5f));
    if (area >= 8000.0f && n < p.min_area) n = p.min_area;
    return std::min(n, p.per_area);
}

struct Obstacle { float x, z; float r; };      // boats, berths, players: no new boat this close

// A spawn point round the player at (px, pz): sea >= minClear (anchored boats: maxClear too), spawn_min ..
// spawn_max from EVERY player, out of every camera's cone, clear of every obstacle. 40 tries.
static bool SpawnPoint(const Grid& g, Rng& rng, float px, float pz, const float (*pls)[2], int nPl, const Cam* cams, int nCam,
                       const Obstacle* ob, int nOb, float minClear, float maxClear, const Params& p, float out[2])
{
    for (int k = 0; k < 40; ++k)
    {
        const float a = rng.R(0.0f, 2.0f * kPi);
        const float d = std::sqrt(rng.R(p.spawn_min * p.spawn_min, p.spawn_max * p.spawn_max));
        const float x = px + d * std::cos(a), z = pz + d * std::sin(a);
        const float c = g.Clear(x, z);
        if (c < minClear || c > maxClear) continue;
        bool ok = true;
        for (int i = 0; i < nPl && ok; ++i) { const float e = Hyp(x - pls[i][0], z - pls[i][1]); if (e < p.spawn_min || e > p.remove) ok = false; }
        for (int i = 0; i < nOb && ok; ++i) if (Hyp(x - ob[i].x, z - ob[i].z) < ob[i].r) ok = false;
        if (!ok || InAnyView(cams, nCam, x, 0.6f, z, p)) continue;
        out[0] = x; out[1] = z;
        return true;
    }
    return false;
}

// May this boat go now? dMin: u to the nearest player; hiddenFor: s out of every view; ridden: a player in it.
static inline bool MayRemove(float dMin, float hiddenFor, bool inView, bool ridden, const Params& p)
{
    if (ridden || dMin < p.keep) return false;
    if (dMin > p.remove_any) return true;
    return !inView && hiddenFor >= p.hidden_s && dMin > p.remove;
}

// ---- right of way ---------------------------------------------------------------------------------
// The right of a heading (hx, hz): the world is left-handed in plan (a viewer facing +z has +x on his right,
// Notes 56 section 3 [I]), so right = (hz, -hx). A mirrored guess would only swap which of two boats yields.
static inline void Right(float hx, float hz, float& rx, float& rz) { rx = hz; rz = -hx; }

// Self at (x, z) heading (hx, hz) (unit) at speed v; the other at (ox, oz) moving (ovx, ovz). Within
// `look` s, do they pass closer than `room` u? Then: does self give way (the other on its right half, or
// head-on, or the other is a player)? Out: the closest approach and when.
struct Way { bool conflict = false, giveWay = false; float tmin = 0, dmin = 1e9f; };
static Way RightOfWay(float x, float z, float hx, float hz, float v, float ox, float oz, float ovx, float ovz, bool otherPlayer,
                      float room, float look)
{
    Way w;
    const float rvx = ovx - hx * v, rvz = ovz - hz * v;          // the other's motion relative to self
    const float rx = ox - x, rz = oz - z;
    const float rv2 = rvx * rvx + rvz * rvz;
    float t = rv2 > 1e-4f ? -(rx * rvx + rz * rvz) / rv2 : 0.0f;
    t = Clampf(t, 0.0f, look);
    const float cx = rx + rvx * t, cz = rz + rvz * t;
    w.tmin = t; w.dmin = Hyp(cx, cz);
    if (w.dmin >= room) return w;
    const float ahead = rx * hx + rz * hz;
    if (ahead < -6.0f && !otherPlayer) return w;                     // it is behind: its business
    w.conflict = true;
    float sx, sz; Right(hx, hz, sx, sz);
    const float right = rx * sx + rz * sz;                           // > 0: on self's right
    const float ovl = Hyp(ovx, ovz);
    const bool headOn = ovl > 0.5f && (ovx * hx + ovz * hz) < -0.8f * ovl;
    w.giveWay = otherPlayer || right > 0.0f || headOn;
    return w;
}

} // namespace flm
