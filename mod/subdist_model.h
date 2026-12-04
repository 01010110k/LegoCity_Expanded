// =============================================================================================
//  subdist_model.h - [subdist1] the pure part of subdist.h (no engine access; tested by
//  test\subdist_test.cpp). Notes 88.
//
//  FindSub(x, z)       -> the first sub-district box holding (x, z) (sdt::kSubs, smallest first), or -1.
//  Places              one id space for "which district am I in": a stock district d (0..21) is d,
//                      a labels1 district m (mlt::kDistricts) is kModBase + m, -1 = not known here
//                      (sea, no cell, UNASSIGNED): the banner keeps what it had.
//  Step(slot, ...)     the entry-banner decision for one player, called a few times a second with what
//                      the player is in now. A change must hold for `dwell` seconds before it counts;
//                      on a district change the new district's name shows (its sub-district's when the
//                      player arrives inside one), inside a district a NEW sub-district's name shows,
//                      leaving a sub-district for the plain district shows nothing, and none of the last
//                      four names shown is shown again within `repeat` seconds (border walkers).
//  LineKey / Compose   the map location line: one key per (district, sub-district), and its text.
// =============================================================================================
#pragma once
#include <cstdio>
#include <cstring>
#include "subdist_table.h"

namespace sdm {

static const int kModBase = 32;          // labels1 district m = place kModBase + m
static const int kStockCount = 22;       // the game's 23 records minus UNASSIGNED (22)

inline int FindSub(float x, float z)
{
    if (!(x == x) || !(z == z)) return -1;                       // NaN
    for (int i = 0; i < sdt::kSubCount; ++i)
    {
        const sdt::Sub& b = sdt::kSubs[i];
        if (x >= b.x0 && x <= b.x1 && z >= b.z0 && z <= b.z1) return i;
    }
    return -1;
}

// what labels1 says (mod district m >= 0, or -1) + the stock record index (-1 = none) -> (place, sub)
inline void Resolve(int modDistrict, int stockIndex, float x, float z, int& place, int& sub)
{
    sub = -1;
    if (modDistrict >= 0)
    {
        sub = FindSub(x, z);
        place = kModBase + (sub >= 0 ? sdt::kSubs[sub].parent : modDistrict);   // a sub-district names its own parent
        return;
    }
    place = (stockIndex >= 0 && stockIndex < kStockCount) ? stockIndex : -1;
}

struct Params
{
    double dwell = 0.8;          // seconds a change must hold
    double repeat = 45.0;        // the same name is not shown again within this
    bool   stock = true;         // banner for the game's own districts
    bool   subs = true;          // sub-district banners (off: districts only)
    bool   onStart = false;      // show what you are in when the city first comes up
};

struct Slot
{
    bool   init = false;
    int    place = -1, sub = -1;            // committed
    bool   cand = false;
    int    candPlace = -1, candSub = -1;
    double candT = 0.0;
    int    histKey[4] = { -1, -1, -1, -1 };    // the last names shown (keys) and when
    double histT[4] = { -1e9, -1e9, -1e9, -1e9 };
};

// shown within `repeat` seconds (any of the last four names)? Else record it (oldest slot replaced).
inline bool Recent(Slot& s, int key, double now, double repeat)
{
    int oldest = 0;
    for (int i = 0; i < 4; ++i)
    {
        if (s.histKey[i] == key && now - s.histT[i] < repeat) return true;
        if (s.histT[i] < s.histT[oldest]) oldest = i;
    }
    for (int i = 0; i < 4; ++i) if (s.histKey[i] == key) { oldest = i; break; }
    s.histKey[oldest] = key; s.histT[oldest] = now;
    return false;
}

enum ShowKind { kNoShow = 0, kShowPlace = 1, kShowSub = 2 };

inline int KeyOf(int place, int sub) { return sub >= 0 ? 1000 + sub : place; }

// observed (place, sub) at `now` -> kNoShow / kShowPlace (place's name) / kShowSub (sub's name)
inline int Step(Slot& s, int place, int sub, double now, const Params& p)
{
    if (place < 0) { s.cand = false; return kNoShow; }           // nothing known here: keep what we had
    if (!p.subs) sub = -1;
    if (!s.init)
    {
        s.init = true; s.place = place; s.sub = sub; s.cand = false;
        if (!p.onStart) return kNoShow;
        const bool isStock = place < kModBase;
        if (sub < 0 && isStock && !p.stock) return kNoShow;
        Recent(s, KeyOf(place, sub), now, p.repeat);
        return sub >= 0 ? kShowSub : kShowPlace;
    }
    if (place == s.place && sub == s.sub) { s.cand = false; return kNoShow; }
    if (!s.cand || place != s.candPlace || sub != s.candSub)
    {
        s.cand = true; s.candPlace = place; s.candSub = sub; s.candT = now;
        if (p.dwell > 0.0) return kNoShow;
    }
    if (now - s.candT < p.dwell) return kNoShow;
    const bool newPlace = place != s.place;
    const bool newSub = sub >= 0 && sub != s.sub;
    s.place = place; s.sub = sub; s.cand = false;
    int kind = kNoShow;
    if (newPlace) kind = sub >= 0 ? kShowSub : kShowPlace;
    else if (newSub) kind = kShowSub;
    if (kind == kShowPlace && place < kModBase && !p.stock) kind = kNoShow;
    if (kind == kNoShow) return kNoShow;
    const int key = KeyOf(place, kind == kShowSub ? sub : -1);
    if (Recent(s, key, now, p.repeat)) return kNoShow;
    return kind;
}

// the location line: labels1 district d (>= 0) at (x, z) -> a key that changes with the sub-district
inline int LineKey(int d, float x, float z, bool subs)
{
    const int sub = subs ? FindSub(x, z) : -1;
    return d * 128 + (sub + 1);
}

// format 0: the district; 1: "Sub, District"; 2: the sub-district alone (the district where there is none)
inline const char* Compose(int format, const char* subName, const char* district, char* buf, size_t n)
{
    if (!subName || !subName[0] || format == 0) return district;
    if (format == 2 || !district || !district[0]) return subName;
    std::snprintf(buf, n, "%s, %s", subName, district);
    return buf;
}

}  // namespace sdm
