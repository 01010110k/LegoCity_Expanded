// =============================================================================================
//  viewdist.h - [viewdist1 2026-11-27] how far the world is loaded in full detail.
//
//  The streaming manager's ring pass 0x140612D90(manager) decides, for every point of interest, which map
//  cells are wanted [P, Notes 77]:
//      R1 = [mgr+0x114] * [mgr+0x118]        cells within R1 load everything they bind (full detail)
//      R2 = 1.5 * R1                          cells within R2 load their far-view layers only
//  +0x114 is the base radius (a cell's half size 15 x 1.11 = 16.65, written by the table builder 0x1406121C4);
//  +0x118 is the game's own ramp (1.0 rising to 1.8 while the loader is idle). So stock full detail reaches
//  16.65 .. 29.97 units: about the 3 x 3 cells around the player.
//
//  [gfx] view_distance = m (1.0 stock .. 3.0) multiplies the base radius: the ring pass's one call site
//  0x140610C47 is hooked and writes stock * m into +0x114 before the pass runs. 1.0 writes the stock value
//  back. The ini value is re-read every 2 s, so it can be tried while playing. Costs: each extra full cell is
//  memory (about 15 MB) and loading work; the pass keeps at most 100 full + 100 far cells for ALL points of
//  interest together and drops the rest silently, which two far-apart players reach near x3.
//
//  [viewdist2] Areas that have no cell in the 38 x 38 grid (the "side list": stock 21, with the mod 56 - the Wilds,
//  the villages, the Outport ...) are handled by 0x140612CD0: such an area is wanted only when a point of interest
//  is within a fixed distance of its box, the float 0x141166B04 = 10.0 (one reader, 0x1406258FD) [P]. That is why
//  those places appear so late. [gfx] area_distance = d (10 stock .. 200 units) is written into that float.
//
//  [four1 cut 32] Players 3 / 4 as points of interest. The wanted set is built round the POI table only (count
//  0x141C6ABC0, ten 0x40-byte matrices from 0x141C6AC20, position row +0x30; the POI event handler copies the game's
//  own points - players 1 / 2 - in and sets the count, 0x140610F90) [P, Notes 77 section 1.1]; the manager's per-POI
//  arrays (+0x128 x 8, +0x178 / +0x1A0 x 4) hold ten. So a guest far from players 1 / 2 stood on cells nobody wanted:
//  no ground, no colliders. g_poi (set by fourp.h) hands the guests' positions over; the ring hook - which runs inside
//  every gather, before the ring pass, the side-list pass and the per-POI cell pass - takes its own rows of the last
//  gather off the table's end and appends the current ones (identity rotation). The count stays raised between
//  gathers, so the manager's other POI loops see the same points the gather used.
//
//  [stream1 2026-11-29, Notes 95] Streaming that keeps up with flying, and fewer hitches at cell borders:
//    - the off-grid pass 0x140612CD0 (one call site 0x140610C69) is replaced. The game's own test "within 10 u of
//      the area" only adds the area's list B - which is EMPTY in every area (top-level levels are Type 3 = list C,
//      their _LD / _ULD are list A): so area_distance never loaded anything, the places only came in once a
//      point of interest was INSIDE the box. Now: inside, or within [gfx] area_distance -> lists A + C (full
//      detail, as inside); within [stream] area_lod_distance -> list A only (the far-view layers come first).
//      The display bits per point (0x140624D30 / 0x140624E10) are set the same way the game sets them inside.
//      The float 0x141166B04 goes back to the game's 10 while this pass runs.
//    - look-ahead points: each fast-moving point of interest (players 1 / 2, the guests) gets one more row ahead
//      along its velocity ([stream] lead_seconds x speed, at most lead_max u), so cells and off-grid places are
//      asked for before you reach them.
//    - altitude: high above the ground (the lowest recent height, rising at most 1 u/s) the grid radius rises
//      toward [stream] fly_view_distance; it comes back down slowly (hysteresis, no in/out flicker).
//    - the 100 + 100 slot cap of the ring pass (all points together) is counted BEFORE each pass: the boost and
//      the look-ahead rows are only used as far as they fit (stream_model.h CountRing), so they never push the
//      game's own cells out.
//    - unload grace: the unload walk 0x1406190C0 asks to unload a level the moment no ring wants it. Its three
//      unload calls (0x1406191F7, 0x140619263, 0x1406192C6) are held for [stream] unload_grace s per level;
//      a level wanted again inside that time was never unloaded and reloaded. Off after a jump (teleport) and
//      while the world is not ticking (loading screens), and when the process is short of commit.
//    - the two load-request calls of the load walk (0x140618E3B all at once, 0x1406190AE one per pass) and the
//      unloads are counted and timed into hitch.h's frame record; [stream] max_loads_per_frame (0 = no limit)
//      can spread a burst of requests over frames.
//
//  [stream3 2026-11-30, Notes 95 section 7] after the 11-30 flights (pop-in under the plane, stutter):
//    - every off-grid area box spans y -110 .. 90 (centre -10, half height 100), and the game's box tests are 3D: from a
//      plane at y 120+ no area is "inside" and the distance carries the altitude, so nothing loaded under the plane until
//      it came down. The tests now use the point with its height clamped to [stream] side_ceiling (80 u).
//    - the full-detail look-ahead row sits at ground height (the track's ground reference), not at the plane's.
//    - a far-view path ahead of fast movers (>= far_min_speed): points every 1.5 x far_radius along the velocity out to
//      far_lead_seconds (at most far_lead_max u). They are NOT points of interest: they add the far-view chain (list A)
//      of every grid cell within far_radius and of off-grid areas within the off-grid far reach, and the full levels of
//      off-grid areas they will reach within full_lead_seconds. The slot cap is untouched (it only counts the ring pass).
//    - airborne, the off-grid far reach rises toward fly_area_lod_distance with the altitude share.
//    - metrics a minute: level load latency (request -> state 6) median / p90 / max, levels not ready after 30 s with
//      their state histogram, and the pop-in count: cells / areas inside the full-detail view of a player whose full
//      levels were not loaded yet, of all that came into view.
//
//  [stream4 2026-11-30, Notes 95 section 8] after the 00:55 flight (stutter better, mod areas still late, 30 fps spell):
//    - the mod's off-grid levels have no far view: every one's _ULD is the same 19,140-byte stub scene and no area binds
//      it, while their full scenes are never distance-culled (instance clip 575 u and more). A resident full level is
//      DRAWN only where a player's display bit says so - set inside the box or within area_distance (60). So the land
//      showed ~1 s before arrival although it was loaded. [stream] area_view_distance: within it the full levels are
//      wanted AND shown (bits), airborne rising toward fly_area_lod_distance with the altitude share.
//    - the far-view path is stable: points snapped to a 45 u lattice, each cell / area it asks for is kept asked for
//      far_hold seconds (no in/out flicker at the edges as the speed changes), at most far_max_cells grid cells.
//    - governor: when the smoothed frame time stays over 1000 / govern_below_fps for 3 s, the altitude boost, the
//      far-view path and the wider off-grid view switch off until it is under 1000 / govern_resume_fps for 10 s.
//  Needs (before it): Log, g_base, g_iniPath, hooks.h, hitch.h.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstdlib>
#include "stream_model.h"
#include <algorithm>
#include <cstring>
#include "hitch.h"

namespace vd {

static const uintptr_t FN_RING = 0x612D90, SITE_RING = 0x610C47;
static CallPatch g_ringPatch = { "view dist", SITE_RING, FN_RING, nullptr, 0, false };
static uintptr_t s_base = 0;
static const char* s_ini = nullptr;
static float s_mult = 1.0f;
static float s_area = 10.0f;
static const uintptr_t RVA_AREA_DIST = 0x1166B04;   // float 10.0: the side-list areas' reach

static const uintptr_t RVA_POI_COUNT = 0x1C6ABC0, RVA_POI_TABLE = 0x1C6AC20;
static const int kPoiMax = 10;
// the guests' positions: fills pos[0 .. cap) given the n points already in the table, returns how many it wrote
static int (*g_poi)(const float (*have)[3], int n, float (*pos)[3], int cap) = nullptr;
static int s_poiTotal = 0, s_poiAdded = 0;          // what the last gather left in the count; how many rows were the mod's
static volatile LONG s_poiFault = 0;
static float s_poiRow[kPoiMax][3] = {};             // the positions written last (to know the rows again)
static int s_poiNow = 0;                            // rows of the mod in the table right now (read by fourp.h's log)
// ---- [stream1] settings ([stream], re-read every 2 s with the rest) and state ------------------------------
struct StreamCfg
{
    float areaLod = 0.0f;                     // off-grid far view reach (0 = off)
    int lead = 0; float leadS = 2.5f, leadMax = 150.0f, leadMin = 8.0f;
    float fly = 1.0f, flyFar = 1.5f, flyLow = 15.0f, flyHigh = 60.0f;
    float grace = 0.0f; int graceCap = 48;
    int budget = 96, maxLoads = 0, maxUnloads = 0, commitFloorMb = 750;
    float sideCeil = 80.0f;                   // [stream3] off-grid box tests: the point's height clamped to this
    int farLead = 0; float farS = 8.0f, farMax = 600.0f, farR = 90.0f, farMin = 20.0f, fullLeadS = 4.0f;
    float flyAreaLod = 0.0f;                  // off-grid far reach while airborne (0 = area_lod_distance)
    float areaView = 0.0f;                    // [stream4] off-grid: full levels wanted and shown within this (0 = area_distance)
    float farHold = 4.0f; int farCells = 48;  // far path: seconds a pick stays asked, most grid cells held
    float govBelow = 0.0f, govResume = 55.0f; // governor: below this many updates/s for 3 s the extras stop (0 = off)
};
static StreamCfg s_sc;
static float s_stock = 0.0f;                         // the game's own base radius (mgr+0x114 as the table builder left it)
static float s_multNow = 1.0f;                       // the multiplier the next ring pass uses (view distance, boost, budget)
static float s_alt = 0.0f;                           // the smoothed altitude share 0 .. 1 (flying: 1)
static float s_farNow = 1.5f, s_farHigh = 1.5f;      // the far-view ring as a multiple of the full ring (the game's 1.5)
static float* s_farSlot = nullptr;                   // the float the ring pass now reads for it (near the exe), or null
static stm::Track s_trk[kPoiMax];
static stm::Grace s_grace;
static double s_noGraceUntil = 0.0;
static float s_fastest = 0.0f;                      // the fastest of the game's own points (u/s), for the grace
static bool s_memLow = false;
static uint32_t s_freeMb = 0, s_freeMinMb = 0xFFFFFFFFu; // free system commit (MB) at the last read, lowest this minute
static uint32_t s_leadGathers = 0, s_unloadsDeferred = 0, s_memLowReads = 0, s_reads = 0;
static ULONGLONG s_nextLeadLog = 0;
static int s_leadsNow = 0, s_capInner = 0, s_capOuter = 0, s_capHighInner = 0, s_capHighOuter = 0, s_leadsMax = 0;
static float s_multHigh = 1.0f;
static uint32_t s_capCut = 0, s_capDropped = 0, s_leadsRefused = 0, s_teleports = 0, s_loadsDeferred = 0;
static const uintptr_t RVA_GRID_W = 0x1165910, RVA_GRID_H = 0x1165914;
// [stream3] the far-view path (not points of interest) and the metrics
static const int kFarMax = 16;
static float s_farPt[kFarMax][3], s_farPtT[kFarMax];  // point, seconds until the mover reaches it
static int s_nFarPt = 0, s_gameRows = 0;
static uint32_t s_aheadCells = 0, s_aheadAreas = 0, s_aheadAreasFull = 0, s_farGathers = 0;
struct PtrSet                                         // a per-minute set of pointers (open addressing)
{
    static const int N = 2048;
    const void* k[N];
    int n;
    bool Add(const void* p)                           // true = new
    {
        if (!p || n >= N * 3 / 4) return false;
        uint32_t h = static_cast<uint32_t>((reinterpret_cast<uintptr_t>(p) >> 4) * 2654435761u) & (N - 1);
        for (;; h = (h + 1) & (N - 1)) { if (k[h] == p) return false; if (!k[h]) { k[h] = p; ++n; return true; } }
    }
    void Clear() { std::memset(k, 0, sizeof k); n = 0; }
};
static PtrSet s_viewSeen, s_viewPopped;
static const uint8_t kReady = 6;                      // [I] level state 6 = resident (the value the engine tests most)
struct Pending { const void* lvl; double t; };
static Pending s_pend[256]; static int s_nPend = 0;
static float s_lat[1024]; static int s_nLat = 0;
static uint32_t s_notReady = 0, s_notReadyState[16];
// [stream4] the far path's picks, kept for far_hold seconds; the governor
struct FarHold { const void* p; double until; uint8_t kind; };          // kind 0 = grid far view, 1 = off-grid far view, 2 = off-grid full
static FarHold s_farHold[160]; static int s_nFarHold = 0;
static bool s_govern = false; static double s_govSince = 0.0, s_govOkSince = 0.0;
static uint32_t s_govOn = 0; static double s_govSeconds = 0.0, s_govLastT = 0.0; static ULONGLONG s_govNextLog = 0;
static double s_fmsSumOn = 0, s_fmsSumOff = 0; static uint32_t s_fmsNOn = 0, s_fmsNOff = 0;
static void FarKeep(const void* p, uint8_t kind, double now, double hold)
{
    for (int i = 0; i < s_nFarHold; ++i) if (s_farHold[i].p == p && s_farHold[i].kind == kind) { s_farHold[i].until = now + hold; return; }
    if (kind == 0) { int g = 0; for (int i = 0; i < s_nFarHold; ++i) g += s_farHold[i].kind == 0; if (g >= s_sc.farCells) return; }
    if (s_nFarHold < 160) s_farHold[s_nFarHold++] = { p, now + hold, kind };
}
static inline double NowS() { return hz::s_freq.QuadPart ? hz::NowMs() / 1000.0 : GetTickCount64() / 1000.0; }

static bool GridOf(const uint8_t* mgr, stm::Grid& g)
{
    __try
    {
        g.table = *reinterpret_cast<const void* const* const*>(mgr + 0xF0);
        g.W = *reinterpret_cast<const int*>(s_base + RVA_GRID_W); g.H = *reinterpret_cast<const int*>(s_base + RVA_GRID_H);
        g.ox = *reinterpret_cast<const float*>(mgr + 0x100); g.oz = *reinterpret_cast<const float*>(mgr + 0x108);
        g.cell = *reinterpret_cast<const float*>(mgr + 0x110);
        return g.table && g.W > 0 && g.W <= 256 && g.H > 0 && g.H <= 256 && g.cell > 1.0f && g.cell < 1000.0f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Rows to add after the game's n points: the guests (fourp.h), then the look-ahead points. With mgr: the boost
// and the look-ahead rows are fitted under the ring pass's slot cap; s_multNow is set for the pass.
static int ExtraRows(uint8_t* mgr, const float (*have)[3], int n, float (*pos)[3], int cap)
{
    int add = g_poi ? g_poi(have, n, pos, cap) : 0;
    if (add < 0) add = 0;
    if (add > cap) add = cap;
    if (!mgr) return add;
    float all[kPoiMax][3]; int na = 0;
    for (int i = 0; i < n && na < kPoiMax; ++i, ++na) { all[na][0] = have[i][0]; all[na][1] = have[i][1]; all[na][2] = have[i][2]; }
    for (int k = 0; k < add && na < kPoiMax; ++k, ++na) { all[na][0] = pos[k][0]; all[na][1] = pos[k][1]; all[na][2] = pos[k][2]; }
    const double t = NowS();
    static double s_lastT = 0.0;
    const float dt = s_lastT > 0.0 ? static_cast<float>(t - s_lastT < 1.0 ? t - s_lastT : 1.0) : 0.0f;
    s_lastT = t;
    float speed[kPoiMax] = {}; float altWant = 0.0f;
    for (int r = 0; r < na; ++r)
    {
        const bool wasOk = s_trk[r].ok; const float px = s_trk[r].p[0], pz = s_trk[r].p[2];
        speed[r] = stm::TrackUpdate(s_trk[r], all[r], t);
        if (r == 0) s_fastest = 0.0f;
        if (r < n && speed[r] > s_fastest) s_fastest = speed[r];
        if (wasOk && r < n && std::fabs(s_trk[r].p[0] - px) + std::fabs(s_trk[r].p[2] - pz) > 60.0f)
        {   // a jump of one of the game's own points: no held unloads now, nothing to look ahead to
            ++s_teleports; s_noGraceUntil = t + 5.0; stm::GraceClear(s_grace); hz::g_cur.note = "a point of interest jumped";
        }
        const float a = stm::AltitudeMult(stm::Height(s_trk[r]), 0.0f, 1.0f, s_sc.flyLow, s_sc.flyHigh);   // 0 .. 1
        if (a > altWant) altWant = a;
    }
    for (int r = na; r < kPoiMax; ++r) s_trk[r].ok = false;
    {   // [stream4] the governor
        const double fms = hz::g_frameEmaMs;
        if (s_govern) { s_fmsSumOn += fms; ++s_fmsNOn; } else { s_fmsSumOff += fms; ++s_fmsNOff; }
        if (s_sc.govBelow > 1.0f)
        {
            const double slow = 1000.0 / s_sc.govBelow, ok = 1000.0 / s_sc.govResume;
            if (!s_govern)
            {
                if (fms > slow) { if (s_govSince == 0.0) s_govSince = t; } else s_govSince = 0.0;
                if (s_govSince > 0.0 && t - s_govSince >= 3.0)
                {
                    s_govern = true; s_govOkSince = 0.0; ++s_govOn; s_govLastT = t;
                    const ULONGLONG nowMs = GetTickCount64();
                    if (nowMs >= s_govNextLog) { s_govNextLog = nowMs + 15000; Log(">>> streaming governor: %.0f updates/s for 3 s - the flying boost, the far-view path and the wider off-grid view are off until %.0f/s\n", 1000.0 / fms, s_sc.govResume); }
                }
            }
            else
            {
                s_govSeconds += t - s_govLastT; s_govLastT = t;
                if (fms < ok) { if (s_govOkSince == 0.0) s_govOkSince = t; } else s_govOkSince = 0.0;
                if (s_govOkSince > 0.0 && t - s_govOkSince >= 10.0) { s_govern = false; s_govSince = 0.0; }
            }
        }
        else s_govern = false;
    }
    if (s_memLow || s_govern || !(s_sc.fly > s_mult || s_sc.flyFar > 1.5f)) altWant = 0.0f;
    s_alt = stm::Approach(s_alt, altWant, dt, 0.5f, 0.05f);        // up in 2 s, down in 20 s: no flicker at the edge
    auto multAt = [&](float a) { return s_sc.fly > s_mult ? s_mult + a * (s_sc.fly - s_mult) : s_mult; };
    auto farAt = [&](float a) { return s_sc.flyFar > 1.5f ? 1.5f + a * (s_sc.flyFar - 1.5f) : 1.5f; };
    stm::Grid g;
    s_multNow = s_mult; s_farNow = 1.5f;
    if (!GridOf(mgr, g) || !(s_stock > 5.0f && s_stock < 60.0f)) return add;
    float scale = 1.0f;
    __try { scale = *reinterpret_cast<const float*>(mgr + 0x118); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!(scale >= 1.0f && scale <= 4.0f)) scale = 1.0f;
    const int budget = s_sc.budget < 20 ? 20 : (s_sc.budget > 100 ? 100 : s_sc.budget);
    const bool farOk = s_farSlot != nullptr;
    float cut = 0.0f;                                              // > 0: the full ring pulled below view_distance to fit
    auto fits = [&](int rows, float a, int* in, int* out) {
        const float R1 = s_stock * (cut > 0.0f ? cut : multAt(a)) * scale;
        stm::CountRing(g, all, rows, R1, R1 * (farOk ? farAt(a) : 1.5f), in, out);
        return *in <= budget && *out <= budget; };
    // look-ahead candidates, fastest first
    int leads = 0;
    if (s_sc.lead && !s_memLow)
    {
        int order[kPoiMax]; for (int r = 0; r < na; ++r) order[r] = r;
        for (int a = 0; a < na; ++a) for (int b = a + 1; b < na; ++b) if (speed[order[b]] > speed[order[a]]) { int x = order[a]; order[a] = order[b]; order[b] = x; }
        const int na0 = na;
        for (int q = 0; q < na0 && add + leads < cap && na0 + leads < kPoiMax; ++q)
        {
            float lp[3];
            if (!stm::LeadPoint(s_trk[order[q]], s_sc.leadS, s_sc.leadMax, s_sc.leadMin, lp)) break;
            if (lp[1] > s_trk[order[q]].ground + 2.0f) lp[1] = s_trk[order[q]].ground + 2.0f;   // [stream3] at the ground, not the plane
            all[na0 + leads][0] = lp[0]; all[na0 + leads][1] = lp[1]; all[na0 + leads][2] = lp[2];
            ++leads;
        }
    }
    // the cap: the look-ahead rows come before the altitude boost; the boost steps down 0.1 at a time
    int in = 0, out = 0;
    float a = s_alt;
    while (!fits(na + leads, a, &in, &out))
    {
        if (a > 0.001f) { a -= 0.1f; if (a < 0.0f) a = 0.0f; continue; }
        if (leads > 0) { --leads; ++s_leadsRefused; continue; }
        // the game's own points alone are over the budget (players far apart at a big view distance): the ring
        // shrinks toward the game's own size, evenly for everyone, instead of the pass dropping cells in scan order
        cut = cut > 0.0f ? cut - 0.1f : s_mult - 0.1f;
        if (cut < 1.0f) { cut = 1.0f; fits(na, 0.0f, &in, &out); break; }
    }
    if (cut > 0.0f) ++s_capCut;
    if (in > 100 || out > 100) ++s_capDropped;                     // ... or over the cap itself: cells are dropped
    for (int k = 0; k < leads; ++k) { pos[add + k][0] = all[na + k][0]; pos[add + k][1] = all[na + k][1]; pos[add + k][2] = all[na + k][2]; }
    add += leads;
    s_multNow = cut > 0.0f ? cut : multAt(a); s_farNow = farOk ? farAt(a) : 1.5f;
    s_leadsNow = leads; if (leads > s_leadsMax) s_leadsMax = leads;
    if (leads > 0)
    {
        ++s_leadGathers;
        const ULONGLONG now = GetTickCount64();
        if (now >= s_nextLeadLog)
        {
            s_nextLeadLog = now + 10000;
            const float* l = all[na];
            float vmax = 0.0f; for (int r = 0; r < na; ++r) if (speed[r] > vmax) vmax = speed[r];
            Log(">>> streaming: %d look-ahead row(s) added (fastest point %.0f u/s); the first at (%.0f, %.0f, %.0f); full ring x%.2f, far view x%.2f, slots %d / %d of %d\n",
                leads, vmax, l[0], l[1], l[2], s_multNow, s_farNow, in, out, budget);
        }
    }
    s_capInner = in; s_capOuter = out;
    if (in > s_capHighInner) s_capHighInner = in;
    if (out > s_capHighOuter) s_capHighOuter = out;
    if (s_multNow > s_multHigh) s_multHigh = s_multNow;
    if (s_farNow > s_farHigh) s_farHigh = s_farNow;
    // [stream3] the far-view path: from the end of the full-detail look-ahead out to far_lead_seconds, for the two
    // fastest real points (game rows and guests) at far_min_speed or more
    s_gameRows = n; s_nFarPt = 0;
    if (s_sc.farLead && !s_memLow && !s_govern)
    {
        int order2[kPoiMax]; const int nr = na; for (int r = 0; r < nr; ++r) order2[r] = r;
        for (int a2 = 0; a2 < nr; ++a2) for (int b2 = a2 + 1; b2 < nr; ++b2) if (speed[order2[b2]] > speed[order2[a2]]) { int x = order2[a2]; order2[a2] = order2[b2]; order2[b2] = x; }
        for (int q = 0; q < nr && q < 2; ++q)
        {
            const stm::Track& k = s_trk[order2[q]];
            const float vh = std::sqrt(k.v[0] * k.v[0] + k.v[2] * k.v[2]);
            if (!k.ok || !(vh >= s_sc.farMin)) break;
            float farD = vh * s_sc.farS; if (farD > s_sc.farMax) farD = s_sc.farMax;
            const float step = s_sc.farR * 1.5f;
            for (float d = vh * s_sc.leadS + step * 0.5f; d <= farD && s_nFarPt < kFarMax; d += step)
            {
                float* pt = s_farPt[s_nFarPt];
                pt[0] = k.p[0] + k.v[0] / vh * d; pt[1] = k.ground + 2.0f; pt[2] = k.p[2] + k.v[2] / vh * d;
                pt[0] = std::floor(pt[0] / 45.0f + 0.5f) * 45.0f; pt[2] = std::floor(pt[2] / 45.0f + 0.5f) * 45.0f;   // [stream4] no jitter
                s_farPtT[s_nFarPt] = d / vh; ++s_nFarPt;
            }
        }
        if (s_nFarPt) ++s_farGathers;
    }
    return add;
}

static void PoiAppend(uint8_t* mgr = nullptr)
{
    if (s_poiFault) return;
    if (!g_poi && !mgr && s_poiAdded == 0) return;
    __try
    {
        int* cnt = reinterpret_cast<int*>(s_base + RVA_POI_COUNT);
        float* tab = reinterpret_cast<float*>(s_base + RVA_POI_TABLE);
        int n = *cnt;
        if (n < 0 || n > kPoiMax) return;
        if (s_poiAdded > 0 && n == s_poiTotal)                        // the mod's rows of the last gather: off again
        {
            bool mine = true;                                         // (only if they still are its rows: position + identity)
            for (int k = 0; k < s_poiAdded && mine; ++k)
            {
                const float* m = tab + 16 * (n - s_poiAdded + k);
                mine = m[0] == 1.0f && m[1] == 0.0f && m[5] == 1.0f && m[10] == 1.0f &&
                       m[12] == s_poiRow[k][0] && m[13] == s_poiRow[k][1] && m[14] == s_poiRow[k][2];
            }
            if (mine) n -= s_poiAdded;
        }
        if (n < 1) { *cnt = n; s_poiAdded = 0; s_poiTotal = n; s_poiNow = 0; return; }   // no point of the game's own: nothing to add to
        float have[kPoiMax][3], pos[kPoiMax][3];
        for (int i = 0; i < n; ++i) { have[i][0] = tab[16 * i + 12]; have[i][1] = tab[16 * i + 13]; have[i][2] = tab[16 * i + 14]; }
        int add = ExtraRows(mgr, have, n, pos, kPoiMax - n);
        if (add < 0) add = 0;
        if (add > kPoiMax - n) add = kPoiMax - n;
        for (int k = 0; k < add; ++k)
        {
            float* m = tab + 16 * (n + k);
            for (int j = 0; j < 16; ++j) m[j] = (j % 5 == 0) ? 1.0f : 0.0f;
            m[12] = pos[k][0]; m[13] = pos[k][1]; m[14] = pos[k][2];
            s_poiRow[k][0] = pos[k][0]; s_poiRow[k][1] = pos[k][1]; s_poiRow[k][2] = pos[k][2];
        }
        *cnt = n + add; s_poiTotal = n + add; s_poiAdded = add; s_poiNow = add;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&s_poiFault, 1); }
}

static float ReadArea()
{
    char v[32] = "";
    GetPrivateProfileStringA("gfx", "area_distance", "10", v, sizeof v, s_ini);
    float d = static_cast<float>(atof(v));
    if (!(d >= 10.0f)) d = 10.0f;
    if (d > 200.0f) d = 200.0f;
    return d;
}

static float ReadMult()
{
    char v[32] = "";
    GetPrivateProfileStringA("gfx", "view_distance", "1.0", v, sizeof v, s_ini);
    float m = static_cast<float>(atof(v));
    if (!(m >= 1.0f)) m = 1.0f;
    if (m > 3.0f) m = 3.0f;
    return m;
}

static float IniF(const char* key, float def, float lo, float hi)
{
    char d[32], v[32] = "";
    _snprintf_s(d, sizeof d, _TRUNCATE, "%g", def);
    GetPrivateProfileStringA("stream", key, d, v, sizeof v, s_ini);
    float x = static_cast<float>(atof(v));
    if (!(x >= lo)) x = lo;
    if (x > hi) x = hi;
    return x;
}

// [stream] keys; every default is the game's own behaviour (the shipped ini has the recommended values)
static void ReadStream()
{
    StreamCfg c;
    c.areaLod = IniF("area_lod_distance", 0.0f, 0.0f, 400.0f);
    c.lead = GetPrivateProfileIntA("stream", "lead", 0, s_ini) != 0;
    c.leadS = IniF("lead_seconds", 2.5f, 0.0f, 8.0f);
    c.leadMax = IniF("lead_max", 150.0f, 0.0f, 300.0f);
    c.leadMin = IniF("lead_min_speed", 8.0f, 1.0f, 100.0f);
    c.fly = IniF("fly_view_distance", 1.0f, 1.0f, 3.0f);
    c.flyFar = IniF("fly_far_ring", 1.5f, 1.5f, 4.0f);
    c.flyLow = IniF("fly_height_low", 15.0f, 0.0f, 500.0f);
    c.flyHigh = IniF("fly_height_high", 60.0f, 1.0f, 1000.0f);
    c.grace = IniF("unload_grace", 0.0f, 0.0f, 30.0f);
    c.graceCap = static_cast<int>(IniF("unload_grace_max", 48.0f, 0.0f, 96.0f));
    c.budget = static_cast<int>(IniF("cap_budget", 96.0f, 20.0f, 100.0f));
    c.maxLoads = static_cast<int>(IniF("max_loads_per_frame", 0.0f, 0.0f, 100.0f));
    c.maxUnloads = static_cast<int>(IniF("max_unloads_per_frame", 0.0f, 0.0f, 200.0f));
    c.commitFloorMb = static_cast<int>(IniF("commit_floor_mb", 750.0f, 0.0f, 16000.0f));
    c.sideCeil = IniF("side_ceiling", 80.0f, -100.0f, 1000.0f);
    c.farLead = GetPrivateProfileIntA("stream", "far_lead", 0, s_ini) != 0;
    c.farS = IniF("far_lead_seconds", 8.0f, 1.0f, 20.0f);
    c.farMax = IniF("far_lead_max", 600.0f, 50.0f, 1200.0f);
    c.farR = IniF("far_radius", 90.0f, 30.0f, 200.0f);
    c.farMin = IniF("far_min_speed", 20.0f, 5.0f, 200.0f);
    c.fullLeadS = IniF("full_lead_seconds", 4.0f, 0.0f, 20.0f);
    c.flyAreaLod = IniF("fly_area_lod_distance", 0.0f, 0.0f, 800.0f);
    c.areaView = IniF("area_view_distance", 0.0f, 0.0f, 600.0f);
    c.farHold = IniF("far_hold", 4.0f, 0.0f, 20.0f);
    c.farCells = static_cast<int>(IniF("far_max_cells", 48.0f, 0.0f, 150.0f));
    c.govBelow = IniF("govern_below_fps", 0.0f, 0.0f, 60.0f);
    c.govResume = IniF("govern_resume_fps", 55.0f, 1.0f, 120.0f);
    s_sc = c;
    MEMORYSTATUSEX ms = {}; ms.dwLength = sizeof ms;               // commit still available to the process
    if (GlobalMemoryStatusEx(&ms))
    {
        s_freeMb = static_cast<uint32_t>(ms.ullAvailPageFile >> 20);
        if (s_freeMb < s_freeMinMb) s_freeMinMb = s_freeMb;
        s_memLow = s_freeMb < static_cast<uint32_t>(c.commitFloorMb);
        ++s_reads; if (s_memLow) ++s_memLowReads;
    }
}

// ---- [stream1] the off-grid pass, replaced ---------------------------------------------------------------
static const uintptr_t FN_SIDE = 0x612CD0, SITE_SIDE = 0x610C69;
static const uintptr_t FN_AREA_NEAR = 0x625870, FN_AREA_IN = 0x625700;
static const uintptr_t FN_ADD_A = 0x624BA0, FN_ADD_B = 0x624C60, FN_ADD_C = 0x624C00;
static const uintptr_t FN_BIT_A = 0x624D30, FN_BIT_B = 0x624EF0, FN_BIT_C = 0x624E10;
static CallPatch g_sidePatch = { "offgrid pass", SITE_SIDE, FN_SIDE, nullptr, 0, false };
static volatile LONG s_sideFault = 0;
static uint32_t s_sideNear = 0, s_sideLod = 0, s_sideView = 0;                // area x point pairs given full / far view outside the box
typedef void(__fastcall* SideFn)(uint8_t* mgr);
typedef bool(__fastcall* AreaNearFn)(uint8_t* area, int poi, float* d2);
typedef bool(__fastcall* AreaInFn)(uint8_t* area, int poi);
typedef void(__fastcall* AddFn)(uint8_t* set);
typedef void(__fastcall* BitFn)(uint8_t* set, int poi);

typedef float(__fastcall* ShapeDistFn)(uint8_t* area, const float* pos4);   // area vtable +0x1A8: squared distance to the shape
typedef bool(__fastcall* ShapeInFn)(uint8_t* area, const float* pos4);      // area vtable +0x1B0: inside

// [stream3] list C of a bound set (entries at set+0x48, count +0x54; the level at entry+0x10) all at state 6
static bool SetReady(const uint8_t* set)
{
    const uint8_t* const* e = *reinterpret_cast<const uint8_t* const* const*>(set + 0x48);
    const uint32_t n = *reinterpret_cast<const uint32_t*>(set + 0x54);
    if (!e || n > 256) return true;
    for (uint32_t i = 0; i < n; ++i)
    {
        const uint8_t* lvl = e[i] ? *reinterpret_cast<const uint8_t* const*>(e[i] + 0x10) : nullptr;
        if (lvl && lvl[0x2C4] != kReady) return false;
    }
    return true;
}
// [stream5] the approach to an off-grid area, per area: at what distance (to its box, height clamped) its full levels
// were first wanted (display bits set), all resident (state 6), and first SHOWN - any of them the chain chooser's
// current member (level +0x268 non-zero, the field 0x140619340 tests as "shown") [I: +0x268 = shown]. One line per
// approach (at most 10 a minute) when it is shown or the player is inside; a summary in the minute line.
struct Approach { const uint8_t* set; float closest, wantedAt, residentAt, shownAt; float px, pz; bool said; uint32_t waitN, waitBusy; };
static Approach s_appr[64]; static int s_nAppr = 0;
static uint32_t s_viewInLines = 0, s_viewInN = 0, s_viewInLate = 0; static float s_viewInShown[64]; static int s_nViewInShown = 0;
static bool SetShown(const uint8_t* set)
{
    const uint8_t* const* e = *reinterpret_cast<const uint8_t* const* const*>(set + 0x48);
    const uint32_t n = *reinterpret_cast<const uint32_t*>(set + 0x54);
    if (!e || n > 256) return false;
    for (uint32_t i = 0; i < n; ++i)
    {
        const uint8_t* lvl = e[i] ? *reinterpret_cast<const uint8_t* const*>(e[i] + 0x10) : nullptr;
        if (lvl && *reinterpret_cast<const int32_t*>(lvl + 0x268) != 0) return true;
    }
    return false;
}
static bool SetReady(const uint8_t* set);
static void ApproachTrack(const uint8_t* set, float d, bool wanted, float view, const float* pos)
{
    Approach* a = nullptr;
    for (int i = 0; i < s_nAppr; ++i) if (s_appr[i].set == set) { a = &s_appr[i]; break; }
    if (d > view + 80.0f) { if (a) *a = s_appr[--s_nAppr]; return; }      // left: the next approach starts afresh
    if (!a)
    {
        if (s_nAppr >= 64) return;
        a = &s_appr[s_nAppr++];
        *a = { set, d, -1.0f, -1.0f, -1.0f, pos[0], pos[2], false, 0, 0 };
    }
    if (d < a->closest) a->closest = d;
    if (wanted && a->wantedAt < 0.0f) a->wantedAt = d;
    if (a->residentAt < 0.0f && SetReady(set)) a->residentAt = d;
    if (a->shownAt < 0.0f && SetShown(set)) { a->shownAt = d; a->px = pos[0]; a->pz = pos[2]; }
    if (a->residentAt >= 0.0f && a->shownAt < 0.0f)                     // resident, not shown: is the collector in its 'wait' mode?
    {
        ++a->waitN;
        const uint8_t* coll = *reinterpret_cast<const uint8_t* const*>(s_base + 0x1C6B490);   // 0x140618B90 = mov rax, [0x141C6B490]; ret
        if (coll && (coll[0] & 1)) ++a->waitBusy;
    }
    if (!a->said && (a->shownAt >= 0.0f || d <= 0.0f))
    {
        a->said = true; ++s_viewInN;
        if (a->shownAt >= 0.0f && s_nViewInShown < 64) s_viewInShown[s_nViewInShown++] = a->shownAt;
        if (a->shownAt < 100.0f) ++s_viewInLate;                            // shown closer than 100 u, or not before inside
        if (s_viewInLines < 10)
        {
            ++s_viewInLines;
            Log("    view-in: off-grid area near (%.0f, %.0f): wanted from %.0f u, all full levels resident from %.0f u, %s (view distance now %.0f u)\n",
                pos[0], pos[2], a->wantedAt, a->residentAt,
                a->shownAt >= 0.0f ? "shown" : "NOT shown yet with the player inside", view);
            if (a->shownAt >= 0.0f) Log("    view-in:   ... first shown at %.0f u; resident-not-shown for %u gathers, %u of them with the loader's wait flag set\n", a->shownAt, a->waitN, a->waitBusy);
            else Log("    view-in:   ... resident-not-shown for %u gathers, %u of them with the loader's wait flag set\n", a->waitN, a->waitBusy);
        }
    }
}

static void ViewCheck(const uint8_t* set)
{
    if (s_viewSeen.Add(set) && !SetReady(set)) s_viewPopped.Add(set);
}

// [stream3] pending loads: request -> state 6
static void PollPending()
{
    const double now = NowS();
    for (int i = 0; i < s_nPend;)
    {
        const uint8_t* lvl = static_cast<const uint8_t*>(s_pend[i].lvl);
        const uint8_t st = lvl[0x2C4];
        const double age = now - s_pend[i].t;
        if (st == kReady || age > 30.0)
        {
            if (st == kReady) { if (s_nLat < 1024) s_lat[s_nLat++] = static_cast<float>(age * 1000.0); }
            else { ++s_notReady; ++s_notReadyState[st & 15]; }
            s_pend[i] = s_pend[--s_nPend];
        }
        else ++i;
    }
}

static void __fastcall Hook_Side(uint8_t* mgr)
{
    const LONGLONG t0 = hz::s_freq.QuadPart ? hz::Qpc() : 0;
    const float full = s_area;
    float lod = s_sc.areaLod;
    if (s_sc.flyAreaLod > lod && !s_govern) lod += s_alt * (s_sc.flyAreaLod - lod);   // [stream3] airborne: further
    float view = s_sc.areaView > full ? s_sc.areaView : full;                     // [stream4] full levels wanted and shown
    if (s_govern) view = full;
    else if (s_sc.flyAreaLod > view) view += s_alt * (s_sc.flyAreaLod - view);
    if (lod < view) lod = view;
    const double nowS = NowS();
    if (s_sideFault || (full <= 10.0f && lod <= 10.0f && !s_nFarPt)) reinterpret_cast<SideFn>(s_base + FN_SIDE)(mgr);
    else
    {
        const AreaNearFn nearFn = reinterpret_cast<AreaNearFn>(s_base + FN_AREA_NEAR);
        const AddFn addA = reinterpret_cast<AddFn>(s_base + FN_ADD_A), addB = reinterpret_cast<AddFn>(s_base + FN_ADD_B), addC = reinterpret_cast<AddFn>(s_base + FN_ADD_C);
        const BitFn bitA = reinterpret_cast<BitFn>(s_base + FN_BIT_A), bitB = reinterpret_cast<BitFn>(s_base + FN_BIT_B), bitC = reinterpret_cast<BitFn>(s_base + FN_BIT_C);
        const float full2 = view > 10.0f ? view * view : -1.0f, lod2 = lod > 10.0f ? lod * lod : -1.0f;
        const float near2 = full > 10.0f ? full * full : -1.0f;
        const int* cnt = reinterpret_cast<const int*>(s_base + RVA_POI_COUNT);
        const float* tab = reinterpret_cast<const float*>(s_base + RVA_POI_TABLE);
        __try
        {
            for (uint8_t* a = *reinterpret_cast<uint8_t**>(mgr + 0xD8); a; a = *reinterpret_cast<uint8_t**>(a + 0x10))
            {
                uint8_t* set = a + 0x18;
                void** vt = *reinterpret_cast<void***>(a);
                const ShapeDistFn dist = reinterpret_cast<ShapeDistFn>(vt[0x1A8 / 8]);
                const ShapeInFn inside = reinterpret_cast<ShapeInFn>(vt[0x1B0 / 8]);
                bool aheadFull = false, aheadLod = false;
                for (int i = 0; i < *cnt && i < kPoiMax; ++i)
                {
                    float d2 = 3.0e38f;
                    if (nearFn(a, i, &d2)) { addB(set); bitB(set, i); }   // the game's own (list B: empty in the data); keeps its prelude
                    const float* m = tab + 16 * i + 12;
                    const float q[4] = { m[0], m[1] < s_sc.sideCeil ? m[1] : s_sc.sideCeil, m[2], 1.0f };   // [stream3] height clamped
                    d2 = dist(a, q);
                    const bool in = inside(a, q);
                    if (in || d2 <= full2)
                    {
                        addA(set); addC(set); bitA(set, i); bitC(set, i);
                        if (d2 > near2) ++s_sideView; else if (d2 > 0.0f) ++s_sideNear;
                        if (in && i < s_gameRows) ViewCheck(set);        // a player is in it: was it there in time?
                    }
                    else if (d2 <= lod2) { addA(set); bitA(set, i); ++s_sideLod; }
                    if (i < s_gameRows && i < 2) ApproachTrack(set, in ? 0.0f : std::sqrt(d2 > 0.0f ? d2 : 0.0f), in || d2 <= full2, view, m);   // [stream5]
                }
                for (int f = 0; f < s_nFarPt; ++f)                    // [stream3] the far-view path (no display bits)
                {
                    const float q[4] = { s_farPt[f][0], s_farPt[f][1], s_farPt[f][2], 1.0f };
                    const float d2 = dist(a, q);
                    const bool in = inside(a, q);
                    if ((in || d2 <= full2) && s_farPtT[f] <= s_sc.fullLeadS) aheadFull = true;
                    else if (in || d2 <= lod2 || d2 <= full2) aheadLod = true;
                }
                if (aheadFull) { FarKeep(set, 2, nowS, s_sc.farHold); ++s_aheadAreasFull; }
                else if (aheadLod) { FarKeep(set, 1, nowS, s_sc.farHold); ++s_aheadAreas; }
            }
            // [stream3] grid cells: far view along the path; the pop-in check round each player
            stm::Grid g;
            if (GridOf(mgr, g))
            {
                const void* added[512]; int nAdded = 0;
                const float h = g.cell * 0.5f;
                auto cellsNear = [&](const float* p, float R, auto&& fn) {
                    const int pcx = static_cast<int>(std::floor((p[0] - g.ox) / g.cell)), pcz = static_cast<int>(std::floor((g.oz - p[2]) / g.cell));
                    const int span = static_cast<int>(R / g.cell) + 1;
                    for (int cz = pcz - span; cz <= pcz + span; ++cz)
                        for (int cx = pcx - span; cx <= pcx + span; ++cx)
                        {
                            if (cx < 0 || cz < 0 || cx >= g.W || cz >= g.H) continue;
                            const void* slot = g.table[cz * g.W + cx];
                            if (!slot) continue;
                            const float xc = g.ox + cx * g.cell + h, zc = g.oz - cz * g.cell - h;
                            float ex = std::fabs(p[0] - xc) - h, ez = std::fabs(p[2] - zc) - h;
                            if (ex < 0.0f) ex = 0.0f;
                            if (ez < 0.0f) ez = 0.0f;
                            if (ex * ex + ez * ez <= R * R) fn(slot);
                        } };
                for (int f = 0; f < s_nFarPt; ++f)
                    cellsNear(s_farPt[f], s_sc.farR, [&](const void* slot) {
                        for (int j = 0; j < nAdded; ++j) if (added[j] == slot) return;
                        if (nAdded < 512) added[nAdded++] = slot;
                        FarKeep(slot, 0, nowS, s_sc.farHold); ++s_aheadCells; });
                const float rDisp = s_stock * s_multNow;               // the display pass's full-detail radius
                for (int i = 0; i < s_gameRows && i < *cnt; ++i)
                    if (rDisp > 1.0f) cellsNear(tab + 16 * i + 12, rDisp, [&](const void* slot) { ViewCheck(static_cast<const uint8_t*>(slot)); });
            }
            // [stream4] everything the far path picked in the last far_hold seconds, asked again (no flicker); expired picks drop
            for (int i = 0; i < s_nFarHold;)
            {
                FarHold& h = s_farHold[i];
                if (h.until < nowS || s_govern) { h = s_farHold[--s_nFarHold]; continue; }
                uint8_t* st = static_cast<uint8_t*>(const_cast<void*>(h.p));
                addA(st); if (h.kind == 2) addC(st);
                ++i;
            }
            PollPending();
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            InterlockedExchange(&s_sideFault, 1);
            Log("!!! streaming: the off-grid pass faulted - the game's own pass from now on\n");
        }
    }
    if (t0) hz::g_cur.sideMs += hz::Ms(t0, hz::Qpc());
}

// ---- [stream1] unload grace + load / unload counting -------------------------------------------------------
typedef uint64_t(__fastcall* ReqFn)(void* reqmgr, void* lvl, uint64_t r8, uint64_t r9);
static const uintptr_t FN_UNLOAD_A = 0x607AA0, FN_UNLOAD_B = 0x607CB0, FN_UNLOAD_C = 0x608D00, FN_LOAD = 0x608080;
static CallPatch g_unloadPatch[3] = {
    { "unload hold 1", 0x6191F7, FN_UNLOAD_A, nullptr, 0, false },
    { "unload hold 2", 0x619263, FN_UNLOAD_B, nullptr, 0, false },
    { "unload hold 3", 0x6192C6, FN_UNLOAD_C, nullptr, 0, false } };
static CallPatch g_loadPatch[2] = {
    { "load count 1", 0x618E3B, FN_LOAD, nullptr, 0, false },
    { "load count 2", 0x6190AE, FN_LOAD, nullptr, 0, false } };

static bool MayHold()
{
    if (!(s_sc.grace > 0.0f) || s_memLow) return false;
    const double t = NowS();
    if (t < s_noGraceUntil) return false;
    if (!hz::s_ticking || !hz::s_freq.QuadPart) return false;
    return hz::Ms(hz::s_frameStart, hz::Qpc()) < 250.0;            // the world is updating (not a loading screen)
}

static uint64_t Unload(uintptr_t fn, void* rm, void* lvl, uint64_t r8, uint64_t r9)
{
    // fast and straight, a held level is only a trail behind you: the grace shrinks to a quarter from 20 to 60 u/s
    const float f = s_fastest <= 20.0f ? 1.0f : (s_fastest >= 60.0f ? 0.25f : 1.0f - 0.75f * (s_fastest - 20.0f) / 40.0f);
    // a burst of unloads in one frame (29 / 35 seen on 11-29) is spread: past max_unloads_per_frame the rest wait for
    // the next frame's walk (asked again there). Only while the world ticks - a loading screen unloads at once.
    if (s_sc.maxUnloads > 0 && hz::g_cur.unloads >= s_sc.maxUnloads && hz::s_ticking && hz::s_freq.QuadPart &&
        hz::Ms(hz::s_frameStart, hz::Qpc()) < 250.0) { ++s_unloadsDeferred; ++hz::g_cur.held; return 0; }
    if (MayHold() && stm::GraceAsk(s_grace, lvl, NowS(), s_sc.grace * f, s_sc.graceCap)) { ++hz::g_cur.held; return 0; }
    if (s_sc.grace > 0.0f && !MayHold()) stm::GraceClear(s_grace);
    const LONGLONG t0 = hz::s_freq.QuadPart ? hz::Qpc() : 0;
    const uint64_t r = reinterpret_cast<ReqFn>(s_base + fn)(rm, lvl, r8, r9);
    ++hz::g_cur.unloads;
    if (t0) hz::g_cur.unloadMs += hz::Ms(t0, hz::Qpc());
    return r;
}
static uint64_t __fastcall Hook_UnloadA(void* rm, void* lvl, uint64_t r8, uint64_t r9) { return Unload(FN_UNLOAD_A, rm, lvl, r8, r9); }
static uint64_t __fastcall Hook_UnloadB(void* rm, void* lvl, uint64_t r8, uint64_t r9) { return Unload(FN_UNLOAD_B, rm, lvl, r8, r9); }
static uint64_t __fastcall Hook_UnloadC(void* rm, void* lvl, uint64_t r8, uint64_t r9) { return Unload(FN_UNLOAD_C, rm, lvl, r8, r9); }

static uint64_t __fastcall Hook_Load(void* rm, void* lvl, uint64_t r8, uint64_t r9)
{
    if (s_sc.maxLoads > 0 && hz::g_cur.loads >= s_sc.maxLoads && hz::s_ticking && hz::s_freq.QuadPart && hz::Ms(hz::s_frameStart, hz::Qpc()) < 250.0) { ++s_loadsDeferred; return 0; }   // asked again next pass
    const LONGLONG t0 = hz::s_freq.QuadPart ? hz::Qpc() : 0;
    const uint64_t r = reinterpret_cast<ReqFn>(s_base + FN_LOAD)(rm, lvl, r8, r9);
    ++hz::g_cur.loads;
    if (lvl)                                                         // [stream3] request -> state 6, timed by the gathers
    {
        bool have = false;
        for (int i = 0; i < s_nPend && !have; ++i) have = s_pend[i].lvl == lvl;
        if (!have) { if (s_nPend == 256) s_pend[0] = s_pend[--s_nPend]; s_pend[s_nPend++] = { lvl, NowS() }; }
    }
    if (t0) hz::g_cur.loadMs += hz::Ms(t0, hz::Qpc());
    return r;
}

// once a minute: what the streaming changes did
static void StreamMinute()
{
    Log("    streaming: x%.2f (highest x%.2f), far view x%.2f of the full ring (highest x%.2f), slots full %d / %d far (highest %d / %d of 100)%s; look-ahead rows %d (most %d, %u refused by the cap); "
        "off-grid outside the box: %u full near, %u full shown from further, %u far view; unloads asked %u, held %u, let go %u, wanted again %u (reloads avoided), table full %u; "
        "loads deferred %u, unloads spread to later frames %u; jumps %u; gathers with look-ahead rows %u; free commit %u MB (lowest %u, floor %d)%s\n",
        s_multNow, s_multHigh, s_farNow, s_farHigh, s_capInner, s_capOuter, s_capHighInner, s_capHighOuter, s_capDropped ? " - OVER THE CAP" : "",
        s_leadsNow, s_leadsMax, s_leadsRefused, s_sideNear, s_sideView, s_sideLod, s_grace.asked, s_grace.held, s_grace.passed, s_grace.rewanted, s_grace.full,
        s_loadsDeferred, s_unloadsDeferred, s_teleports, s_leadGathers, s_freeMb, s_freeMinMb == 0xFFFFFFFFu ? 0u : s_freeMinMb, s_sc.commitFloorMb,
        s_memLowReads ? " - LOW COMMIT part of the minute: look-ahead, boost and grace were off then" : "");
    {   // [stream3] look-ahead, load latency, pop-in
        float med = 0, p90 = 0, mx = 0;
        if (s_nLat)
        {
            std::sort(s_lat, s_lat + s_nLat);
            med = s_lat[s_nLat / 2]; p90 = s_lat[s_nLat * 9 / 10]; mx = s_lat[s_nLat - 1];
        }
        char st[160] = ""; int sn = 0;
        for (int i = 0; i < 16; ++i) if (s_notReadyState[i]) sn += _snprintf_s(st + sn, sizeof st - sn, _TRUNCATE, " %d:%u", i, s_notReadyState[i]);
        Log("    streaming ahead: %u gathers with a far-view path, %u grid cells and %u off-grid areas asked ahead for far view, %u off-grid areas for full detail; "
            "loads: %d ready, latency median %.0f ms, 90 %% %.0f ms, max %.0f ms; %u not ready after 30 s (state:count%s); "
            "POP-IN: %d of %d cells / areas that came into a player's full-detail view were not loaded yet\n",
            s_farGathers, s_aheadCells, s_aheadAreas, s_aheadAreasFull, s_nLat, med, p90, mx, s_notReady, sn ? st : " -", s_viewPopped.n, s_viewSeen.n);
        {   // [stream5] the approaches
            float smed = -1.0f;
            if (s_nViewInShown) { std::sort(s_viewInShown, s_viewInShown + s_nViewInShown); smed = s_viewInShown[s_nViewInShown / 2]; }
            Log("    VIEW-IN: %u off-grid approaches, shown at a median %.0f u; %u shown only closer than 100 u (or not before the player was inside)\n",
                s_viewInN, smed, s_viewInLate);
            s_viewInN = s_viewInLate = 0; s_nViewInShown = 0; s_viewInLines = 0;
        }
        s_farGathers = s_aheadCells = s_aheadAreas = s_aheadAreasFull = 0; s_nLat = 0; s_notReady = 0;
        Log("    streaming governor: %s now, switched on %u times this minute, %.0f s governed; frame time %.1f ms with the extras, %.1f ms governed; far picks held now %d\n",
            s_govern ? "ON" : "off", s_govOn, s_govSeconds, s_fmsNOff ? s_fmsSumOff / s_fmsNOff : 0.0, s_fmsNOn ? s_fmsSumOn / s_fmsNOn : 0.0, s_nFarHold);
        s_govOn = 0; s_govSeconds = 0; s_fmsSumOn = s_fmsSumOff = 0; s_fmsNOn = s_fmsNOff = 0;
        std::memset(s_notReadyState, 0, sizeof s_notReadyState); s_viewSeen.Clear(); s_viewPopped.Clear();
    }
    if (s_memLowReads && s_memLowReads == s_reads)
        Log("!!! streaming: free system commit stayed under %d MB all minute - the look-ahead, the flying boost and the unload grace did nothing (other programs hold the commit; the pagefile is fixed-size)\n", s_sc.commitFloorMb);
    if (s_capCut) Log("    streaming: the players were too far apart for view distance x%.2f: %u gathers used a smaller full-detail ring (the game keeps 100 cells for everyone)\n", s_mult, s_capCut);
    if (s_capDropped) Log("!!! streaming: the points of interest wanted more than the 100 cells the game keeps (%u gathers) - cells were dropped; lower [gfx] view_distance\n", s_capDropped);
    s_multHigh = s_multNow; s_farHigh = s_farNow; s_capHighInner = s_capHighOuter = 0; s_leadsMax = 0; s_leadsRefused = 0; s_sideNear = s_sideLod = s_sideView = 0;
    s_grace.asked = s_grace.held = s_grace.passed = s_grace.rewanted = s_grace.full = 0; s_loadsDeferred = 0; s_teleports = 0; s_capDropped = 0; s_capCut = 0;
    s_unloadsDeferred = 0; s_leadGathers = 0; s_memLowReads = 0; s_reads = 0; s_freeMinMb = 0xFFFFFFFFu;
}

typedef uint64_t(__fastcall* RingFn)(uint8_t* mgr, uint64_t b, uint64_t c, uint64_t d);
static uint64_t __fastcall Hook_Ring(uint8_t* mgr, uint64_t b, uint64_t c, uint64_t d)
{
    static float s_written = 0.0f, s_said = 0.0f;
    static ULONGLONG s_nextRead = 0, s_nextMinute = 0;
    const LONGLONG t0 = hz::s_freq.QuadPart ? hz::Qpc() : 0;
    float* r = nullptr;
    __try
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= s_nextRead)
        {
            s_nextRead = now + 2000; s_mult = ReadMult(); s_area = ReadArea(); ReadStream();
            static float s_areaSaid = 10.0f; static bool s_areaOk = true;
            float* ad = reinterpret_cast<float*>(s_base + RVA_AREA_DIST);
            const float wantGlobal = g_sidePatch.applied && !s_sideFault ? 10.0f : s_area;   // [stream1] the own pass reads its own reach
            if (s_areaOk && *ad != wantGlobal)
            {
                if (*ad != s_areaSaid) { s_areaOk = false; Log("view distance: the off-grid areas' reach is %.2f, not the expected value - left alone\n", *ad); }
                else { *ad = wantGlobal; s_areaSaid = wantGlobal; }
            }
            static float s_areaLogged = -1.0f, s_lodLogged = -1.0f;
            if (s_area != s_areaLogged || s_sc.areaLod != s_lodLogged)
            {
                s_areaLogged = s_area; s_lodLogged = s_sc.areaLod;
                if (g_sidePatch.applied && !s_sideFault)
                    Log(">>> view distance: off-grid areas (the Wilds, the villages ...): full detail loaded and shown from %.0f u away (airborne up to %.0f), near full detail from %.0f u, far view from %.0f u (stock: only inside the area)\n",
                        s_sc.areaView > s_area ? s_sc.areaView : s_area, s_sc.flyAreaLod, s_area, s_sc.areaLod > s_area ? s_sc.areaLod : s_area);
                else Log(">>> view distance: off-grid areas: the game's own test reads %.0f u (it adds nothing outside the box)\n", s_area);
            }
            if (now >= s_nextMinute) { if (s_nextMinute) StreamMinute(); s_nextMinute = now + 60000; }
        }
        r = reinterpret_cast<float*>(mgr + 0x114);
        const float cur = *r;
        if (cur != s_written) s_stock = cur;                 // first time, or the table was rebuilt: this is the game's value
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { r = nullptr; }
    stm::GraceSweep(s_grace, NowS());
    s_multNow = s_mult;
    PoiAppend(mgr);                                  // [four1 cut 32] players 3 / 4; [stream1] look-ahead rows, the boost under the cap
    __try
    {
        if (r && s_stock > 5.0f && s_stock < 60.0f)
        {
            const float want = s_stock * s_multNow;
            if (*r != want) *r = want;
            if (s_farSlot) *s_farSlot = s_farNow;          // [stream1] the far-view ring's factor for this pass
            s_written = want;
            if (s_mult != s_said)
            {
                s_said = s_mult;
                const float w = s_stock * s_mult;
                Log(">>> view distance x%.2f: full detail within %.1f u of each player (rising to %.1f while loading is idle), far view to %.1f u; stock %.1f / %.1f / %.1f\n",
                    s_mult, w, w * 1.8f, w * 1.8f * 1.5f, s_stock, s_stock * 1.8f, s_stock * 1.8f * 1.5f);
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    const uint64_t res = reinterpret_cast<RingFn>(s_base + FN_RING)(mgr, b, c, d);
    if (t0) { ++hz::g_cur.gathers; hz::g_cur.ringMs += hz::Ms(t0, hz::Qpc()); }
    return res;
}

static void Init(uintptr_t base, const char* iniPath)
{
    s_base = base; s_ini = iniPath; s_mult = ReadMult(); s_area = ReadArea(); ReadStream();
    g_ringPatch.replacement = reinterpret_cast<void*>(&Hook_Ring);
    if (ApplyPatch(base, g_ringPatch)) Log("view distance: [gfx] view_distance = %.2f (1.0 = the game's own; re-read every 2 s)\n", s_mult);
    else { Log("view distance: NOT available (the streaming ring pass is not where it is expected)\n"); return; }
    // [stream1] Notes 95
    // the ring pass's far-view factor: mulss xmm5, [rip + disp] at 0x140612DE8 reads the shared 1.5 at 0x140C1B588;
    // the displacement is pointed at a float of ours (near the exe, so a 32-bit displacement reaches it)
    {
        uint8_t* ins = reinterpret_cast<uint8_t*>(base + 0x612DE8);
        int32_t disp = 0; std::memcpy(&disp, ins + 4, 4);
        const uint8_t kMul[4] = { 0xF3, 0x0F, 0x59, 0x2D };
        if (std::memcmp(ins, kMul, 4) == 0 && 0x612DF0 + static_cast<intptr_t>(disp) == 0xC1B588)
        {
            uint8_t* page = AllocNear(base + 0x612DE8);
            const intptr_t rel = page ? reinterpret_cast<intptr_t>(page) - reinterpret_cast<intptr_t>(ins + 8) : 0;
            DWORD old = 0;
            if (page && rel > INT32_MIN && rel < INT32_MAX && VirtualProtect(ins + 4, 4, PAGE_EXECUTE_READWRITE, &old))
            {
                s_farSlot = reinterpret_cast<float*>(page); *s_farSlot = 1.5f;
                const int32_t nd = static_cast<int32_t>(rel);
                std::memcpy(ins + 4, &nd, 4);
                VirtualProtect(ins + 4, 4, old, &old);
                FlushInstructionCache(GetCurrentProcess(), ins, 8);
            }
        }
        if (!s_farSlot) Log("streaming: the far-view ring factor is not where expected - it stays the game's 1.5\n");
    }
    g_sidePatch.replacement = reinterpret_cast<void*>(&Hook_Side);
    const bool side = ApplyPatch(base, g_sidePatch);
    int un = 0, ld = 0;
    g_unloadPatch[0].replacement = reinterpret_cast<void*>(&Hook_UnloadA);
    g_unloadPatch[1].replacement = reinterpret_cast<void*>(&Hook_UnloadB);
    g_unloadPatch[2].replacement = reinterpret_cast<void*>(&Hook_UnloadC);
    for (CallPatch& p : g_unloadPatch) if (ApplyPatch(base, p)) ++un;
    for (CallPatch& p : g_loadPatch) { p.replacement = reinterpret_cast<void*>(&Hook_Load); if (ApplyPatch(base, p)) ++ld; }
    Log("streaming: off-grid pass %s; unload calls hooked %d / 3, load calls %d / 2; [stream] look-ahead %s (%.1f s, at most %.0f u, from %.0f u/s), "
        "flying x%.2f, far view x%.2f (from %.0f to %.0f u up), unload grace %.1f s (at most %d), cap budget %d, max loads a frame %d, max unloads a frame %d, extras off below %d MB free commit (%u MB free now)\n",
        side ? "replaced" : "NOT replaced (the game's own)", un, ld, s_sc.lead ? "on" : "off", s_sc.leadS, s_sc.leadMax, s_sc.leadMin,
        s_sc.fly, s_sc.flyFar, s_sc.flyLow, s_sc.flyHigh, s_sc.grace, s_sc.graceCap, s_sc.budget, s_sc.maxLoads, s_sc.maxUnloads, s_sc.commitFloorMb, s_freeMb);
}

} // namespace vd
