// =============================================================================================
//  fourp_model.h - [four1] the four-player probe (stage M0, Notes 75): every decision, no engine access.
//  fourp.h reads the engine and calls in here; test\fourp_harness.cpp runs all of it against fake memory.
//
//  1. Sig / Watch: a small "signature" of the multi-player state (player count, which g_players slots are
//     filled, which render views are live, the split manager's state class, the extra-view list, the four
//     port devices). A full dump is logged when the signature changes and then stays put for kSettle s,
//     at most kMaxDumps per session; between dumps a one-line heartbeat every kHeartbeat s.
//  2. Ports: the claim-loop port count (0x141026B94, stock 2) raised to 4 when [fourp] ports = 4 - only on
//     this exe (code bytes), only from the stock value, and re-applied (capped) if the game writes 2 again.
//  3. Rtti: the class name behind a vtable (MSVC x64: vt[-1] = complete-object locator, signature 1,
//     +0x0C = type descriptor RVA, name at type descriptor + 0x10).
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cmath>

namespace fp4m {

enum : int { kViews = 17, kExtra = 16, kPorts = 4, kSlots = 20, kMaxDumps = 40 };
static const double kSettle = 0.5, kHeartbeat = 120.0, kMinGap = 2.0;

struct Sig
{
    int      count;           // *(int*)0x141C7D410
    uint32_t slots;           // bit i = g_players[i] != null (i < 20)
    uint32_t inGame;          // bit i = status[i].+0xD (i < 20)
    uint32_t views;           // bit i = render view i present
    uint32_t viewsOn;         // bit i = render view i's active byte (+0x144) set
    uint64_t state;           // the split manager's state object vtable (rva, 0 = none)
    int      extra;           // non-null entries in mgr+0xFB8[16]
    int      dyn;             // non-null entries in mgr+0x1038[2]
    int      dev[kPorts];     // port table device per port (-1 = none)
    int      portCount;       // *(int*)0x141026B94
    int      owner[kPorts];   // claim devices 0..3: +0x74 (the port that holds it, -1 none)
    uint32_t en;              // bit p = port p's enabled byte (+0x04)
};

static inline bool SameSig(const Sig& a, const Sig& b)
{
    if (a.count != b.count || a.slots != b.slots || a.inGame != b.inGame || a.views != b.views ||
        a.viewsOn != b.viewsOn || a.state != b.state || a.extra != b.extra || a.dyn != b.dyn || a.portCount != b.portCount ||
        a.en != b.en)
        return false;
    for (int i = 0; i < kPorts; ++i) if (a.dev[i] != b.dev[i] || a.owner[i] != b.owner[i]) return false;
    return true;
}

enum Action : int { kNone = 0, kDump = 1, kBeat = 2 };

// Change detection: a new signature has to hold for kSettle s; dumps are kMinGap apart and capped.
struct Watch
{
    bool   have = false;      // a signature has been dumped (or at least seen)
    Sig    dumped{};          // the last one dumped
    Sig    pending{};         // the candidate
    bool   hasPending = false;
    double pendingAt = 0.0;
    double lastDump = -1e9, lastBeat = -1e9;
    int    dumps = 0;
    bool   capSaid = false;   // the "no more dumps" line logged

    // why: out, "first" / "change" / "cap" (the cap reached: one heartbeat says so)
    Action Step(const Sig& s, double now, const char** why)
    {
        *why = "";
        if (!have)
        {
            if (!hasPending || !SameSig(s, pending)) { pending = s; hasPending = true; pendingAt = now; return kNone; }
            if (now - pendingAt < kSettle) return kNone;
            have = true; hasPending = false;
            return Emit(s, now, "first", why);
        }
        if (SameSig(s, dumped)) { hasPending = false; return Beat(now, why); }
        if (!hasPending || !SameSig(s, pending)) { pending = s; hasPending = true; pendingAt = now; return Beat(now, why); }
        if (now - pendingAt < kSettle || now - lastDump < kMinGap) return Beat(now, why);
        hasPending = false;
        return Emit(s, now, "change", why);
    }
private:
    Action Emit(const Sig& s, double now, const char* reason, const char** why)
    {
        dumped = s;
        if (dumps >= kMaxDumps)
        {
            if (!capSaid) { capSaid = true; *why = "cap"; lastBeat = now; return kBeat; }
            return Beat(now, why);
        }
        ++dumps; lastDump = now; lastBeat = now;
        *why = reason;
        return kDump;
    }
    Action Beat(double now, const char** why)
    {
        if (now - lastBeat < kHeartbeat) return kNone;
        lastBeat = now; *why = "beat";
        return kBeat;
    }
};

// ---- the port count ------------------------------------------------------------------------------
// code: the exe's bytes at the reader, the range check and the setter are the stock ones.
enum PortVerdict : int { kPortLeave = 0, kPortWrite = 1, kPortForeign = 2, kPortNotStock = 3, kPortCapped = 4, kPortDone = 5 };

struct PortCtl
{
    int  want = 2;            // [fourp] ports: 2 = stock (nothing written), 4 = the test
    bool code = false;        // CodeOk() on this exe
    int  writes = 0;          // how many times we wrote (first + re-applies)
    bool refused = false;     // latched: foreign code or a value that is neither 2 nor want
    enum : int { kMaxWrites = 8 };

    // cur = the value read now. Returns what to do (kPortWrite: store want).
    PortVerdict Step(int cur)
    {
        if (want != 4) return kPortLeave;
        if (refused) return kPortLeave;
        if (!code) { refused = true; return kPortForeign; }
        if (cur == want) return kPortDone;
        if (cur != 2) { refused = true; return kPortNotStock; }
        if (writes >= kMaxWrites) { refused = true; return kPortCapped; }
        ++writes;
        return kPortWrite;
    }
};

static inline int ClampPorts(int v) { return v == 4 ? 4 : 2; }   // only 2 and 4 mean anything (the claim loop's range check is 4 wide)

// ---- the join test ([fourp] join3 = 1) ------------------------------------------------------------
// START or A (a tap) on an XInput pad that no port holds gives it the first free guest port (2 = player 3, then 3 =
// player 4) (the game's AssignPort) - only while players 1
// and 2 both hold their ports (ports 0 and 1 enabled), so player 1's pad can never be taken before the game gives it
// port 0;
// BACK alone held kLeaveHold s on the pad in port 2 gives port 2 back (View + Menu together is a Windows / Steam chord). Claim-device index = XInput index
// (devices 0..3; seen so in the two play logs of 2026-11-27).
static const double kJoinHold = 0.0, kLeaveHold = 2.0, kJoinGap = 3.0;   // a tap joins (only a pad no port holds can)
enum JoinAct : int { kJoinNone = 0, kJoinAssign = 1, kJoinRelease = 2 };

struct PadIn { bool here, start, back, a; };   // per XInput port

struct PortView                                // what the port table says now
{
    int  dev[kPorts];                          // device per port
    bool en[kPorts];                           // enabled byte per port
    bool devConnected[kPorts];                 // claim device i: +0x70 == 1
};

struct JoinCtl
{
    bool   on = false;
    double startAt[kPorts] = { -1, -1, -1, -1 }, leaveAt[kPorts] = { -1, -1, -1, -1 }, lastAct = -1e9;
    int    acts = 0;
    int    port = -1;                                  // the guest port of the last action (2 or 3)
    enum : int { kMaxActs = 40, kPort = 2, kGuests = 2 };   // guest ports kPort .. kPort + kGuests - 1

    // returns the action; *dev = the device (kJoinAssign: the pad joining; kJoinRelease: the pad leaving), port = which
    JoinAct Step(double now, const PadIn in[kPorts], const PortView& pv, int* dev)
    {
        *dev = -1;
        if (!on || acts >= kMaxActs) return kJoinNone;
        for (int u = 0; u < kPorts; ++u)
        {
            const bool s = in[u].here && (in[u].start || in[u].a) && !in[u].back;
            if (!s) startAt[u] = -1; else if (startAt[u] < 0) startAt[u] = now;
        }
        // leave: BACK alone held kLeaveHold s on the pad a guest port holds
        for (int p = kPort; p < kPort + kGuests; ++p)
        {
            const bool held = pv.en[p] && pv.dev[p] >= 0 && pv.dev[p] < kPorts;
            if (!held) { leaveAt[p] = -1; continue; }
            const int u = pv.dev[p];
            const bool both = in[u].here && in[u].back && !in[u].start;
            if (!both) leaveAt[p] = -1; else if (leaveAt[p] < 0) leaveAt[p] = now;
            if (both && now - leaveAt[p] >= kLeaveHold && now - lastAct >= kJoinGap)
            { leaveAt[p] = -1; lastAct = now; ++acts; port = p; *dev = u; return kJoinRelease; }
        }
        // a guest port the game enabled with no device of ours: hands off entirely
        for (int p = kPort; p < kPort + kGuests; ++p) if (pv.en[p] && !(pv.dev[p] >= 0 && pv.dev[p] < kPorts)) return kJoinNone;
        if (!pv.en[0] || !pv.en[1]) return kJoinNone;             // co-op not running yet: never take player 1's or 2's pad
        if (now - lastAct < kJoinGap) return kJoinNone;
        int to = -1;
        for (int p = kPort; p < kPort + kGuests && to < 0; ++p) if (!pv.en[p]) to = p;
        if (to < 0) return kJoinNone;                              // players 3 and 4 both in
        for (int u = 0; u < kPorts; ++u)
        {
            if (startAt[u] < 0 || now - startAt[u] < kJoinHold) continue;
            if (!pv.devConnected[u]) continue;
            bool owned = false;
            for (int p = 0; p < kPorts; ++p) if (p != to && pv.en[p] && pv.dev[p] == u) owned = true;
            if (owned) continue;                                    // a player's pad already
            startAt[u] = -1; lastAct = now; ++acts; *dev = u; port = to;
            return kJoinAssign;
        }
        return kJoinNone;
    }
};

// ---- the split-state test ([fourp] split_test = 1) --------------------------------------------------
// Ctrl+Alt+4, or D-pad Up held kCycleHold s on the pad in port 2, cycles the split manager through the engine's own
// states: DynamicCoop (stock co-op) -> ForceHorizontal -> ForceVertical -> DynamicCoop. Only from one of these three
// (never from a cut-scene or single-camera state), at most every kCycleGap s.
enum SplitId : int { kSplitOther = 0, kSplitCoop = 1, kSplitHorz = 2, kSplitVert = 3 };
static const double kCycleHold = 0.5, kCycleGap = 1.0;

static inline SplitId NextSplit(SplitId cur)
{
    switch (cur)
    {
    case kSplitCoop: return kSplitHorz;
    case kSplitHorz: return kSplitVert;
    case kSplitVert: return kSplitCoop;
    default:         return kSplitOther;    // other: no change
    }
}
static inline const char* SplitName(SplitId s)
{
    return s == kSplitCoop ? "DynamicCoop" : s == kSplitHorz ? "ForceHorizontal" : s == kSplitVert ? "ForceVertical" : "other";
}

// key: the keyboard chord's down state; padUp: D-pad Up on the pad in port 2 (false when none).
struct SplitCycle
{
    bool   on = false;
    bool   keyWas = false;
    double padAt = -1, lastAct = -1e9;
    bool   padFired = false;            // one cycle per hold
    int    acts = 0;
    enum : int { kMaxActs = 60 };

    // returns the state to switch to, or kSplitOther for none
    SplitId Step(double now, bool key, bool padUp, SplitId cur)
    {
        bool fire = false;
        if (key && !keyWas) fire = true;
        keyWas = key;
        if (!padUp) { padAt = -1; padFired = false; }
        else
        {
            if (padAt < 0) padAt = now;
            if (!padFired && now - padAt >= kCycleHold) { padFired = true; fire = true; }
        }
        if (!on || !fire || acts >= kMaxActs || now - lastAct < kCycleGap) return kSplitOther;
        const SplitId n = NextSplit(cur);
        if (n == kSplitOther) return kSplitOther;
        lastAct = now; ++acts;
        return n;
    }
};

// ---- the view-rect test ([fourp] view_test = 1) ------------------------------------------------------
// Ctrl+Alt+5 (or D-pad Right held kCycleHold s on the pad in port 2) steps a mod-made LevelView in the split
// manager's extra-view list through these modes; it re-Begins player 2's render view with the mode's rects.
// rect 1 -> render view +0x28 (where the picture goes), rect 2 -> +0x38 (its render size) - the meaning is what
// the test shows.
enum : int { kViewModes = 6 };     // 0 = off
struct ViewMode { const char* name; float r1[4]; float r2[4]; };
static const ViewMode kViewMode[kViewModes] = {
    { "off",                              { 0, 0, 1, 1 },             { 0, 0, 1, 1 } },
    { "both rects = bottom-right quarter", { 0.5f, 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 0.5f, 0.5f } },
    { "rect 2 only = bottom-right quarter", { 0, 0, 1, 1 },           { 0.5f, 0.5f, 0.5f, 0.5f } },
    { "rect 1 only = bottom-right quarter", { 0.5f, 0.5f, 0.5f, 0.5f }, { 0, 0, 1, 1 } },
    // the three-player layout's player 2: the whole frustum shrunk into the bottom-left quarter (projection window
    // 0x140382740: x' = x / w - (2 x0 - 1 + w) / w, y' = y / h - (1 - 2 y0 - h) / h), viewport full
    { "player 2 in the bottom-left quarter (three players)", { 0.0f, -1.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 } },
    { "player 2 in the top-right quarter (four players)", { -1.0f, 0.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 } },
};
static const int kViewP2Quarter = 4, kViewP2TopRight = 5;
// the screen quarters (0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right) and the projection window that shrinks a
// whole frustum into one: r1 = (-2 qx, -2 qy, 2, 2) for the quarter whose top-left corner is (qx, qy) (0..1, y down)
static inline void QuarterWindow(int q, float r1[4])
{
    const float qx = (q & 1) ? 0.5f : 0.0f, qy = (q & 2) ? 0.5f : 0.0f;
    r1[0] = -2.0f * qx; r1[1] = -2.0f * qy; r1[2] = 2.0f; r1[3] = 2.0f;
}
// where a frustum point (NDC x, y; y up) lands on the screen through projection window r1 (the formula above)
static inline void WindowNdc(const float r1[4], float x, float y, float* ox, float* oy)
{
    *ox = x / r1[2] - (2.0f * r1[0] - 1.0f + r1[2]) / r1[2];
    *oy = y / r1[3] - (1.0f - 2.0f * r1[1] - r1[3]) / r1[3];
}
// the early-Z mask polygon (render view +0x31F0 count, +0x3200 points x, y, z, 1; screen NDC, y up; drawn as a fan from
// point 0): everything except the bottom-right quarter - an L, star-shaped from (-1, 1) so the fan covers it exactly
static const int kLMaskPoints = 6;
static const float kLMaskBR[kLMaskPoints][2] = { { -1, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 }, { 0, -1 }, { -1, -1 } };
// the same L for any quarter q: kLMaskBR mirrored, keeping its winding (a mirror in one axis reverses the order)
static inline void MaskAllBut(int q, float out[kLMaskPoints][2])
{
    const float mx = (q & 1) ? 1.0f : -1.0f;     // the bottom-right L has the kept quarter at x > 0, y < 0
    const float my = (q & 2) ? 1.0f : -1.0f;
    const bool flip = (mx * my) < 0;
    for (int i = 0; i < kLMaskPoints; ++i)
    {
        const int k = (i == 0 || !flip) ? i : kLMaskPoints - i;   // point 0 stays the fan origin
        out[i][0] = kLMaskBR[k][0] * mx; out[i][1] = kLMaskBR[k][1] * my;
    }
}
// twice the signed area of a polygon (the winding: < 0 = clockwise with y up)
static inline float Area2(const float (*pts)[2], int n)
{
    float a = 0;
    for (int i = 0; i < n; ++i) { const float* p = pts[i]; const float* r = pts[(i + 1) % n]; a += p[0] * r[1] - r[0] * p[1]; }
    return a;
}
// is (x, y) inside the fan of pts (n points, fan from point 0)?
static inline bool InFan(const float (*pts)[2], int n, float x, float y)
{
    for (int i = 1; i + 1 < n; ++i)
    {
        const float* a = pts[0]; const float* b = pts[i]; const float* c = pts[i + 1];
        const float d1 = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
        const float d2 = (c[0] - b[0]) * (y - b[1]) - (c[1] - b[1]) * (x - b[0]);
        const float d3 = (a[0] - c[0]) * (y - c[1]) - (a[1] - c[1]) * (x - c[0]);
        const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (!(neg && pos)) return true;
    }
    return false;
}
static inline int NextViewMode(int m) { return (m + 1) % kViewModes; }

struct ViewCycle
{
    bool   on = false;
    bool   keyWas = false;
    double padAt = -1, lastAct = -1e9;
    bool   padFired = false;
    int    mode = 0, acts = 0;
    enum : int { kMaxActs = 80 };

    // returns true when the mode changed (to this->mode)
    bool Step(double now, bool key, bool padRight)
    {
        bool fire = false;
        if (key && !keyWas) fire = true;
        keyWas = key;
        if (!padRight) { padAt = -1; padFired = false; }
        else
        {
            if (padAt < 0) padAt = now;
            if (!padFired && now - padAt >= kCycleHold) { padFired = true; fire = true; }
        }
        if (!on || !fire || acts >= kMaxActs || now - lastAct < kCycleGap) return false;
        lastAct = now; ++acts; mode = NextViewMode(mode);
        return true;
    }
};

// ---- the picture-in-picture test ([fourp] pip_test = 1) -----------------------------------------------
// Ctrl+Alt+6 (or D-pad Down held kCycleHold s on the pad in port 2) steps: off -> player 1's picture (side 0) as a
// bottom-right quarter -> player 2's picture (side 1) there -> off. The quad is drawn by the engine's own quad
// call in the final view's stage, just before the divider.
enum : int { kPipModes = 3 };
struct PipMode { const char* name; int side; float cx, cy, w, h; };
static const PipMode kPipMode[kPipModes] = {
    { "off",                                     -1, 0, 0, 0, 0 },
    { "player 1's picture, bottom-right quarter",  0, 0.75f, 0.75f, 0.5f, 0.5f },
    { "player 2's picture, bottom-right quarter",  1, 0.75f, 0.75f, 0.5f, 0.5f },
};

// A generic cycle over n modes on a key edge or a pad hold (one step per hold), at most every kCycleGap s.
struct ModeCycle
{
    int    n = 1;
    bool   on = false;
    bool   keyWas = false;
    double padAt = -1, lastAct = -1e9;
    bool   padFired = false;
    int    mode = 0, acts = 0;
    enum : int { kMaxActs = 80 };

    bool Step(double now, bool key, bool padHeld)
    {
        bool fire = false;
        if (key && !keyWas) fire = true;
        keyWas = key;
        if (!padHeld) { padAt = -1; padFired = false; }
        else
        {
            if (padAt < 0) padAt = now;
            if (!padFired && now - padAt >= kCycleHold) { padFired = true; fire = true; }
        }
        if (!on || !fire || acts >= kMaxActs || now - lastAct < kCycleGap || n < 2) return false;
        lastAct = now; ++acts; mode = (mode + 1) % n;
        return true;
    }
};

// ---- the third-picture test ([fourp] game2_test = 1) ---------------------------------------------------
// Ctrl+Alt+7 (or D-pad Left held kCycleHold s on the pad in port 2) steps a third render view "GAME_2" (player 1's
// camera for now) through these modes. rect1 / rect2 = the level view's rects (-> render view +0x28 / +0x38); clear =
// the render view's clear flags (+0x111C; the split's own views use 0xB00); the quad = what the divider hook draws
// from the shared split target (centre, size, uvWindow: 1 = UVs follow the screen position, 0 = the whole texture).
enum : int { kG2Modes = 10 };
// defTarget: GAME_2 renders into the default target (as player 2's view does), not the shared split target; lmask: the
// L-shaped early-Z mask keeps it to the bottom-right quarter; follow: the camera follows player 3. w = 0: no quad.
struct G2Mode { const char* name; float r1[4]; float r2[4]; uint32_t clear; float cx, cy, w, h; uint8_t uvWindow; bool defTarget, lmask, follow; uint8_t quarter; };
static const G2Mode kG2Mode[kG2Modes] = {
    { "off", { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, 0, 0, 0, 0, 0, 0 },
    { "GAME_2 (player 2's camera) in the bottom-right quarter of the split target, cleared", { 0, 0, 1, 1 }, { 0.5f, 0.5f, 0.5f, 0.5f }, 0xB00u, 0.75f, 0.75f, 0.5f, 0.5f, 1 },
    { "GAME_2 in the bottom-right quarter of the split target, not cleared", { 0, 0, 1, 1 }, { 0.5f, 0.5f, 0.5f, 0.5f }, 0u,     0.75f, 0.75f, 0.5f, 0.5f, 1 },
    { "GAME_2 over the whole split target, whole texture in the quarter",    { 0, 0, 1, 1 }, { 0, 0, 1, 1 },             0xB00u, 0.75f, 0.75f, 0.5f, 0.5f, 0 },
    { "GAME_2 follows the guest (mode 1 + the camera moved by guest - player 1)", { 0, 0, 1, 1 }, { 0.5f, 0.5f, 0.5f, 0.5f }, 0xB00u, 0.75f, 0.75f, 0.5f, 0.5f, 1 },
    { "GAME_2 full size, projection window (-1, -1, 2, 2) puts the view in the bottom-right quarter", { -1.0f, -1.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 }, 0xB00u, 0.75f, 0.75f, 0.5f, 0.5f, 1 },
    // the three-player layout's player 3 (route B, Notes 75 section 37): no composite; the clear without its colour
    // bit (bit meanings unknown: 0xB00 is the split views' own; these two are the guesses to try)
    { "three players: player 3 in the bottom-right quarter of the screen (default target, L mask, clear 0xA00)", { -1.0f, -1.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 }, 0xA00u, 0, 0, 0, 0, 0, true, true, true, 3 },
    { "three players: player 3 in the bottom-right quarter of the screen (default target, L mask, clear 0x200)", { -1.0f, -1.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 }, 0x200u, 0, 0, 0, 0, 0, true, true, true, 3 },
    { "four players: player 3 in the bottom-left quarter of the screen (default target, L mask, clear 0xA00)", { 0.0f, -1.0f, 2.0f, 2.0f }, { 0, 0, 1, 1 }, 0xA00u, 0, 0, 0, 0, 0, true, true, true, 2 },
    // cut 32, the three-player layout's player 3 through the shared split target (an explicit target, like modes 1 - 5,
    // the ones seen composing on 2026-11-27): the window shrinks the frustum into a bottom-right inset, rect 2 keeps the
    // view's writes to that inset (mode 1's rect 2), the L mask keeps its world out of player 1's part, the divider hook
    // draws the inset from the shared target. The numbers here are the inset at size 0.5; InsetGeom gives any size.
    { "three players: player 3 in a bottom-right inset through the shared split target (explicit target, rect 2, L mask, quad)", { -1.0f, -1.0f, 2.0f, 2.0f }, { 0.5f, 0.5f, 0.5f, 0.5f }, 0xB00u, 0.75f, 0.75f, 0.5f, 0.5f, 1, false, true, true, 3 },
};
static const int kG2ThreeWay = 6, kG2FourWay = 8, kG2Shared = 9;
// a bottom-right inset of size s (a share of the screen, 0.25 .. 0.5; 0.5 = the quarter): the projection window r1 that
// shrinks a whole frustum into it (QuarterWindow's formula for any size), the same rect as rect 2, the quad's centre /
// size, and the inset's top-left corner in NDC (y up) for the mask
static const float kInsetMin = 0.25f, kInsetMax = 0.5f, kInsetDefault = 0.40f;
static inline float InsetSize(float s) { return !(s >= kInsetMin) ? kInsetMin : (s > kInsetMax ? kInsetMax : s); }
struct Inset { float r1[4], r2[4], cx, cy, w, h, x0, y0; };
static inline Inset InsetGeom(float size)
{
    const float s = InsetSize(size), q = 1.0f - s;
    Inset g;
    g.r1[0] = -q / s; g.r1[1] = -q / s; g.r1[2] = 1.0f / s; g.r1[3] = 1.0f / s;
    g.r2[0] = q; g.r2[1] = q; g.r2[2] = s; g.r2[3] = s;
    g.cx = q + 0.5f * s; g.cy = q + 0.5f * s; g.w = s; g.h = s;
    g.x0 = 2.0f * q - 1.0f; g.y0 = 1.0f - 2.0f * q;
    return g;
}
// the L mask for a bottom-right rect whose top-left corner is (x0, y0) in NDC: kLMaskBR with its inner corner moved
static inline void MaskAllButBR(float x0, float y0, float out[kLMaskPoints][2])
{
    const float p[kLMaskPoints][2] = { { -1, 1 }, { 1, 1 }, { 1, y0 }, { x0, y0 }, { x0, -1 }, { -1, -1 } };
    for (int i = 0; i < kLMaskPoints; ++i) { out[i][0] = p[i][0]; out[i][1] = p[i][1]; }
}

// ---- the layout owned at draw time (Notes 75, cut 31) ----------------------------------------
// Right before the frame's render views are drawn, each mod view is compared with what its level view says it should be:
// not Begun this frame, or Begun with other rects (the engine's own Begin of the same render view came last), is put
// back with one Begin of the engine's own (the extra list's call). Counted per report.
static inline bool RectNear(const float a[4], const float b[4])
{
    for (int k = 0; k < 4; ++k) { const float d = a[k] - b[k]; if (!(d <= 1e-4f && d >= -1e-4f)) return false; }   // NaN: not near
    return true;
}
enum DrawFix : int { kDrawOk = 0, kDrawNotBegun = 1, kDrawRects = 2 };
static inline DrawFix DrawNeed(bool begun, const float r1[4], const float r2[4], const float want1[4], const float want2[4])
{
    if (!begun) return kDrawNotBegun;
    return RectNear(r1, want1) && RectNear(r2, want2) ? kDrawOk : kDrawRects;
}
// per report: frames drawn with a layout up, frames with no tick since the last draw (nothing owned), and each fix
struct DrawStats
{
    long frames = 0, noTick = 0;
    long p2Off = 0, p2Rects = 0;                       // player 2's quarter (the view test's level view)
    long g2Off = 0, g2Rects = 0, g2Clear = 0, g2Target = 0, g2Gone = 0;
    long p1Off = 0, p1Rects = 0, g3Off = 0, g3Rects = 0, g3Clear = 0;   // the four-player pieces
    long Fixes() const { return p2Off + p2Rects + g2Off + g2Rects + g2Clear + g2Target + g2Gone + p1Off + p1Rects + g3Off + g3Rects + g3Clear; }
};
static inline void CountFix(DrawFix f, long& off, long& rects) { if (f == kDrawNotBegun) ++off; else if (f == kDrawRects) ++rects; }
// a report line is due: the first one, any frame that needed a fix (at most every kOwnGap s), else every kOwnQuiet s
static const double kOwnGap = 2.0, kOwnQuiet = 30.0;
static const int kOwnLines = 150;
static inline bool OwnReportDue(const DrawStats& s, double now, double last, int lines)
{
    if (s.frames <= 0 || lines >= kOwnLines) return false;
    if (lines == 0) return true;
    return now - last >= (s.Fixes() > 0 || s.noTick > 0 ? kOwnGap : kOwnQuiet);
}

// ---- the stall watch: the game's own background pause is not a hang --------------------------------------
// [P] 0x1403833F0 (end of frame, from 0x1402F0D79): while the game window is not the active one (0x14110B598 = 0, the flag
// the keyboard reader 0x14043F480 also tests), it loops Sleep(10) + the message pump (0x140440BE0) at 0x1403834C1 ..
// 0x1403834E5 until the window is active again. A stack with a return address in there is that pause.
static const uint64_t kBgPauseLo = 0x3834C1, kBgPauseHi = 0x3834E7;
static inline bool StallIsBackgroundPause(const uint64_t* pcs, int n, uint64_t base)
{
    for (int i = 0; i < n && i < 8; ++i)
        if (pcs[i] >= base + kBgPauseLo && pcs[i] < base + kBgPauseHi) return true;
    return false;
}
static const int kG2FollowGuest = 4;      // the mode whose camera follows the guest

// ---- the guest test ([fourp] guest_test = 1): a third character the engine drives (stage M3, step 1) -------
// Ctrl+Alt+8 steps: none -> spawn (beside player 1, an AI character for now) -> human (party slot 2: the engine reads
// its moves from framework pad 2, which pad 3 feeds once it holds port 2) -> back to AI (slot cleared, the character
// KEPT) -> human again ... The guest is never removed by the mod: removing it and spawning again crashed 9 s later in
// the script interpreter (02:59-03:00, the new guest at the freed one's address). A press while spawning gives up.
enum GuestStep : int { kGuestNone = 0, kGuestSpawning = 1, kGuestAi = 2, kGuestHuman = 3 };
static const double kGuestSpawnTimeout = 10.0;

static inline GuestStep GuestNext(GuestStep s)
{
    switch (s)
    {
    case kGuestNone:     return kGuestSpawning;
    case kGuestSpawning: return kGuestNone;       // give the spawn up
    case kGuestAi:       return kGuestHuman;
    default:             return kGuestAi;         // human -> back to AI, kept
    }
}
static inline const char* GuestName(GuestStep s)
{
    return s == kGuestNone ? "none" : s == kGuestSpawning ? "spawning" : s == kGuestAi ? "AI character" : "human, party slot 2";
}
// The character kinds tried, in order (aitypes.txt): the player class (class 0 - looked up without skipping it),
// then a citizen.
struct GuestKind { const char* cls; const char* type; bool firstClass; };

// The players 3 / 4 badge overlay (ShaderFixes\guesthud_fx, IniParams 22 / 23): each guest's picture quarter and the
// time it appeared there (the 0.x clock; the badge pops in from it). layout 3: the one guest playing is bottom-right;
// layout 4: player 3 bottom-left, player 4 bottom-right. out: 22.xyzw, 23.xy.
static const float kHudSentinel = 41927.375f;        // 23.w, set by guesthud_fx.ini
struct HudState { int was[2] = { -1, -1 }; float joined[2] = { 0, 0 }; };
static inline void HudFrame(HudState& s, int layout, int follow3, bool hidden, float clock, float out[6])
{
    int q[2] = { -1, -1 };
    if (layout == 3) q[follow3 ? 1 : 0] = 3;
    else if (layout == 4) { q[0] = 2; q[1] = 3; }
    for (int g = 0; g < 2; ++g) { if (q[g] >= 0 && s.was[g] < 0) s.joined[g] = clock; s.was[g] = q[g]; }
    out[0] = hidden ? 0.0f : static_cast<float>(layout);
    out[1] = static_cast<float>(q[0]); out[2] = static_cast<float>(q[1]);
    out[3] = s.joined[0]; out[4] = s.joined[1]; out[5] = 0.0f;
}
// The hearts / studs row under each badge (IniParams 26, with its own sentinel 26.w so an overlay without the row and
// a DLL without it each leave the other alone): 26.x packs both guests' hearts, 26.y / 26.z hold the shared stud total
// as two exact halves (total = 26.y * 100000 + 26.z; a float holds whole numbers up to 2^24 exactly).
static const float kHudSentinel2 = 41927.625f;       // 26.w, set by guesthud_fx.ini (cut 30)
// twelve digits on screen (cut 31: ten showed a 61,228,468,870 bank as 9999999999); the upper half stays < 2^24, exact
static const uint64_t kStudSplit = 100000ull, kStudShowMax = 999999999999ull;
// A guest's hearts as shown: max clamped to 0..15, hp to 0..max; not a player -> (0, 0) = no row.
static inline void HeartsShown(bool player, int hp, int mx, int& outHp, int& outMax)
{
    if (!player || mx <= 0) { outHp = 0; outMax = 0; return; }
    outMax = mx > 15 ? 15 : mx;
    outHp = hp < 0 ? 0 : (hp > outMax ? outMax : hp);
}
// 26.x = hp3 + 16 max3 + 256 hp4 + 4096 max4 (each 0..15, so < 65536: exact as a float)
static inline float HeartsPack(int hp3, int max3, int hp4, int max4)
{
    const auto c = [](int v) { return v < 0 ? 0 : (v > 15 ? 15 : v); };
    return static_cast<float>(c(hp3) + 16 * c(max3) + 256 * c(hp4) + 4096 * c(max4));
}
static inline void StudHalves(uint64_t total, float& hi, float& lo)
{
    if (total > kStudShowMax) total = kStudShowMax;
    hi = static_cast<float>(total / kStudSplit);
    lo = static_cast<float>(total % kStudSplit);
}
// What guesthud_fx.hlsl draws from 26.y / 26.z (hi, lo): the digit count and digit i (0 = ones), as the shader does it.
static inline unsigned StudDigitCount(uint32_t hi, uint32_t lo)
{
    static const uint32_t p10[8] = { 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000 };
    const uint32_t v = hi > 0 ? hi : lo, most = hi > 0 ? 7 : 5;
    unsigned n = 1;
    for (uint32_t i = 1; i < 8; ++i) if (i < most && v >= p10[i]) n = i + 1;
    return hi > 0 ? 5 + n : n;
}
static inline unsigned StudDigit(uint32_t hi, uint32_t lo, unsigned i)
{
    static const uint32_t p10[8] = { 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000 };
    return i < 5 ? (lo / p10[i]) % 10 : (hi / p10[(i - 5) < 6 ? (i - 5) : 6]) % 10;
}
// A guest's hearts between two ticks, for the log: the change worth a line.
enum HeartEvent { kHeartSame = 0, kHeartLost, kHeartGained, kHeartBroke, kHeartBack };
static inline HeartEvent HeartStep(int was, int now)
{
    if (was < 0 || now == was) return kHeartSame;    // was < 0: not tracked yet
    if (now <= 0) return kHeartBroke;
    if (was <= 0) return kHeartBack;
    return now < was ? kHeartLost : kHeartGained;
}

// A guest's own camera in its picture: an orbit round the character, turned by its right stick. The game's camera
// rows (the split cameras' logged matrices) are right, up, forward, position with right = up_world x forward and
// up = forward x right (left-handed, forward = the look direction). yaw 0 looks along +z; pitch < 0 looks down.
static const float kCamDist = 6.5f, kCamHeight = 1.2f, kCamYawRate = 2.6f, kCamPitchRate = 1.4f;
static const float kCamPitchMin = -1.1f, kCamPitchMax = 0.25f, kCamPitch0 = -0.30f;
struct OrbitCam { float yaw = 0, pitch = kCamPitch0; bool init = false; double at = 0;
                  float px = 0, pz = 0, idle = 0; bool have = false; };       // cut 33: the follow (last position, s since the stick moved)
// the stick (-1..1, x right, y up) over dt seconds
static inline void OrbitStep(OrbitCam& c, float sx, float sy, float dt)
{
    if (dt < 0) dt = 0; if (dt > 0.1f) dt = 0.1f;
    c.yaw += sx * kCamYawRate * dt;
    if (c.yaw > 3.14159265f) c.yaw -= 6.2831853f; else if (c.yaw < -3.14159265f) c.yaw += 6.2831853f;
    c.pitch -= sy * kCamPitchRate * dt;
    if (c.pitch < kCamPitchMin) c.pitch = kCamPitchMin; else if (c.pitch > kCamPitchMax) c.pitch = kCamPitchMax;
}
// cut 33, the follow: while the character moves (faster than kFollowSpeed) and the right stick has been still for
// kFollowIdle s, the yaw eases towards the direction of travel - the camera swings round behind the character as the
// game's own does; standing still or turning the stick leaves it where the player put it. A jump of more than
// kFollowJump u in one step (teleport, respawn) only restarts it.
static const float kFollowSpeed = 1.5f, kFollowIdle = 0.8f, kFollowRate = 2.2f, kFollowJump = 8.0f;
static inline float AngleWrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
static inline void OrbitFollow(OrbitCam& c, const float t[3], float dt, bool stick)
{
    if (!(dt > 0)) dt = 0; if (dt > 0.1f) dt = 0.1f;
    c.idle = stick ? 0.0f : c.idle + dt;
    const float dx = t[0] - c.px, dz = t[2] - c.pz;
    const bool had = c.have;
    c.px = t[0]; c.pz = t[2]; c.have = true;
    if (!had || dt <= 0 || !(dx == dx) || !(dz == dz)) return;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (d > kFollowJump || d < kFollowSpeed * dt || c.idle < kFollowIdle) return;
    const float want = std::atan2(dx, dz);
    float k = kFollowRate * dt; if (k > 1.0f) k = 1.0f;
    c.yaw = AngleWrap(c.yaw + AngleWrap(want - c.yaw) * k);
}
// start from a camera's forward row (so the first picture matches the camera it replaces)
static inline void OrbitFrom(OrbitCam& c, const float fwd[3])
{
    c.yaw = std::atan2(fwd[0], fwd[2]);
    float p = std::asin(fwd[1] < -1 ? -1.0f : fwd[1] > 1 ? 1.0f : fwd[1]);
    c.pitch = p < kCamPitchMin ? kCamPitchMin : p > kCamPitchMax ? kCamPitchMax : p;
    c.init = true;
}
// rows[4][4]: right, up, forward (w 0), eye (w 1), looking at target + (0, kCamHeight, 0) from kCamDist away
static inline void OrbitMatrix(const OrbitCam& c, const float target[3], float rows[4][4])
{
    const float cp = std::cos(c.pitch), sp = std::sin(c.pitch), cy = std::cos(c.yaw), sy = std::sin(c.yaw);
    const float f[3] = { cp * sy, sp, cp * cy };
    float r[3] = { f[2], 0.0f, -f[0] };                      // (0,1,0) x f
    const float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
    if (rl > 1e-5f) { r[0] /= rl; r[2] /= rl; } else { r[0] = 1; r[2] = 0; }
    const float u[3] = { f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0] };   // f x r
    const float t[3] = { target[0], target[1] + kCamHeight, target[2] };
    for (int k = 0; k < 3; ++k) { rows[0][k] = r[k]; rows[1][k] = u[k]; rows[2][k] = f[k]; rows[3][k] = t[k] - f[k] * kCamDist; }
    rows[0][3] = rows[1][3] = rows[2][3] = 0.0f; rows[3][3] = 1.0f;
}
static inline float StickAxis(int16_t v)    // XInput thumb value -> -1..1 with the standard right-stick dead zone
{
    const float dz = 8689.0f, a = static_cast<float>(v);
    if (a > dz) return (a - dz) / (32767.0f - dz);
    if (a < -dz) return (a + dz) / (32768.0f - dz);
    return 0.0f;
}
static const GuestKind kGuestKinds[2] = { { "Player", "ChaseMcCain", true }, { "Pedestrian", "MaleA", false } };

// The join drives the guest steps (M4): a join (port 2 given) asks for player 3 - the same steps Ctrl+Alt+8 walks,
// none -> spawning -> (spawned) AI -> human; a leave (port 2 given back) asks for AI. want: +1 join, -1 leave, 0 none.
static const double kAutoTimeout = 20.0;            // a join that has not made player 3 by then is dropped
static inline bool AutoPress(int want, GuestStep s)
{
    if (want > 0) return s == kGuestNone || s == kGuestAi;     // never while spawning (a press there gives the spawn up)
    if (want < 0) return s == kGuestHuman;
    return false;
}
static inline bool AutoDone(int want, GuestStep s)
{
    return want == 0 || (want > 0 && s == kGuestHuman) || (want < 0 && s != kGuestHuman);
}

// The guests' shoulder buttons and stick clicks are taken out of their input. 0x1406D0FC0 names the game's button mask
// words: 0x141174CE8 = 0x40 "LeftBumper", 0x141174CF4 = 0x80 "RightBumper", 0x141174CF0 = 0x400 "LeftAnalog",
// 0x141174CFC = 0x800 "RightAnalog". RB drives the disguise switch (the tagging trigger "NewTagR1"; RB on pad 3 hung the
// game, 04:00, loop not found); R3 (0x1402B7BAC, DropPointCheatAddon) opens the wheel of HUD slot 0x140252EC0 - 0 for
// any slot >= 2, i.e. player 1's. Any mask word other than its stock value -> nothing is taken out.
static const uint32_t kLbStock = 0x40, kRbStock = 0x80, kL3Stock = 0x400, kR3Stock = 0x800;
static inline uint32_t ShoulderMask(uint32_t lb, uint32_t rb, uint32_t l3, uint32_t r3, bool allow)
{
    if (allow || lb != kLbStock || rb != kRbStock || l3 != kL3Stock || r3 != kR3Stock) return 0;
    return lb | rb | l3 | r3;
}
// w3 = an input object's held / pressed / released words (+0x0C / +0x10 / +0x14): the mask cleared in all three;
// true when any of them had a bit of it
static inline bool StripButtons(uint32_t* w3, uint32_t mask)
{
    bool hit = false;
    for (int i = 0; i < 3; ++i)
        if (w3[i] & mask) { hit = true; w3[i] &= ~mask; }
    return hit;
}

// ---- RTTI ----------------------------------------------------------------------------------------
// rd(addr, out, n) -> bool: a fault-safe reader. base = the exe's load address.
template <class Rd>
static bool RttiName(Rd rd, uint64_t base, uint64_t imageSize, uint64_t vtable, char* out, int cap)
{
    out[0] = 0;
    if (cap < 2 || vtable < base + 8 || vtable >= base + imageSize) return false;
    uint64_t col = 0;
    if (!rd(vtable - 8, &col, 8) || col < base || col >= base + imageSize) return false;
    uint32_t sig = 0, td = 0;
    if (!rd(col, &sig, 4) || sig != 1) return false;
    if (!rd(col + 12, &td, 4) || td == 0 || td >= imageSize) return false;
    char buf[96] = {};
    if (!rd(base + td + 0x10, buf, sizeof(buf) - 1)) return false;
    buf[sizeof(buf) - 1] = 0;
    // ".?AVName@@" -> "Name"
    const char* s = buf;
    if (s[0] == '.' && s[1] == '?' && (s[2] == 'A') && (s[3] == 'V' || s[3] == 'U')) s += 4;
    int n = 0;
    while (s[n] && !(s[n] == '@' && s[n + 1] == '@') && n < cap - 1) { out[n] = s[n]; ++n; }
    out[n] = 0;
    for (int i = 0; i < n; ++i) if (static_cast<unsigned char>(out[i]) < 32 || static_cast<unsigned char>(out[i]) > 126) { out[0] = 0; return false; }
    return n > 0;
}

// ---- cut 32: a guest's disguise pick, the per-frame draw trace, guests as streaming points, the leash --------
// The stock toggle run for a guest with player 1's slot borrowed (fourp.h Hook_Toggle). [P] the picker 0x1400C9480
// writes its pick into toggler+0xE8+slot*4 (8 = none) and, when the swap goes through, the character-changed handler
// 0x1400492B0 copies it into the disguise manager's current-category word (+0x140+slot*4) and puts the toggler's word
// back to 8. So after the call the pick is in the manager's word; the toggler's word holds it only if no swap ran.
static inline int DisguisePick(int seeded, int togAfter, int curAfter)
{
    if (togAfter >= 0 && togAfter <= 7) return togAfter;
    if (curAfter >= 0 && curAfter <= 7 && curAfter != seeded) return curAfter;
    return -1;                                    // nothing picked (no other category has a character)
}

// One line a second for the first seconds after a guest joins: every drawn frame gives a short signature (which views
// were Begun with which rects, their targets ...); the line lists the distinct signatures of that second with their
// frame counts and the order they came in (A, B, .. per frame), so a frame-to-frame alternation shows as ABAB.
static const int kTraceSigs = 4, kTraceSigLen = 200, kTraceOrder = 48, kTraceLines = 20;
static const double kTraceSeconds = 20.0;
struct TraceAgg
{
    char sig[kTraceSigs][kTraceSigLen] = {};
    int count[kTraceSigs] = {};
    int nSig = 0, frames = 0, other = 0;
    char order[kTraceOrder + 1] = {};
};
static inline void TraceAdd(TraceAgg& a, const char* sig)
{
    int k = 0;
    for (; k < a.nSig; ++k) if (std::strncmp(a.sig[k], sig, kTraceSigLen - 1) == 0) break;
    if (k == a.nSig)
    {
        if (a.nSig < kTraceSigs) { std::snprintf(a.sig[k], kTraceSigLen, "%s", sig); ++a.nSig; }
        else k = -1;
    }
    if (k >= 0) ++a.count[k]; else ++a.other;
    if (a.frames < kTraceOrder) { a.order[a.frames] = k >= 0 ? static_cast<char>('A' + k) : '?'; a.order[a.frames + 1] = 0; }
    ++a.frames;
}
static inline bool TraceDue(const TraceAgg& a, double now, double last, int lines) { return a.frames > 0 && lines < kTraceLines && now - last >= 1.0; }

// A guest as one more streaming point of interest (viewdist.h): not when it stands within `gap` of a point already in
// the table (its ring would be the same cells again, and the ring pass shares 100 + 100 cell slots among all points).
static const int kPoiMax = 10;
static const float kPoiGap = 8.0f;
static inline bool PoiWanted(const float (*poi)[3], int n, const float g[3])
{
    if (n >= kPoiMax || !(g[0] == g[0]) || !(g[2] == g[2])) return false;
    for (int i = 0; i < n; ++i)
    {
        const float dx = poi[i][0] - g[0], dz = poi[i][2] - g[2];
        if (dx * dx + dz * dz < kPoiGap * kPoiGap) return false;
    }
    return true;
}
// the rows the mod added last time are the table's last ones as long as the count is still the one it left
static inline int PoiStockCount(int count, int lastTotal, int lastAdded)
{
    if (count < 0 || count > kPoiMax) return -1;
    return (lastAdded > 0 && count == lastTotal) ? count - lastAdded : count;
}

// The leash (only when guests are not streaming points): beyond `radius` (2D) from the nearest stock player the guest
// is put back on the circle, 1 u inside it, at its own height.
static inline bool LeashPull(const float g[3], const float p[3], float radius, float out[3])
{
    const float dx = g[0] - p[0], dz = g[2] - p[2];
    const float d2 = dx * dx + dz * dz;
    if (!(radius > 2.0f) || !(d2 > radius * radius)) return false;
    const float d = std::sqrt(d2), k = (radius - 1.0f) / d;
    out[0] = p[0] + dx * k; out[1] = g[1]; out[2] = p[2] + dz * k;
    return true;
}

// ---- formatting ----------------------------------------------------------------------------------
static inline void Mask(uint32_t m, int n, char* out)   // "0,1,5" or "-"
{
    int w = 0; out[0] = 0;
    for (int i = 0; i < n; ++i)
        if (m & (1u << i)) w += std::snprintf(out + w, 64 - w, w ? ",%d" : "%d", i);
    if (!w) { out[0] = '-'; out[1] = 0; }
}

static inline void Rect(const float r[4], char* out, int cap)
{
    std::snprintf(out, cap, "(%.3f %.3f %.3f %.3f)", r[0], r[1], r[2], r[3]);
}

} // namespace fp4m
