// =============================================================================================
//  roofs_model.h - [rooftops1] the rooftop venues' logic, no engine in it (Notes 108; harness
//  staging\rooftops1\test\roofs_harness.cpp).
//    FindVenue   the venue whose box AND height band hold a point (a roof is a place only up there:
//                the street under it keeps its own name)
//    Step        per player, per tick: the entry banner (once on arrival, again after `repeat` s away)
//                and the lifts - a player ON FOOT who stands `dwell` s on a lift pad (the street board
//                or the cabin's striped pad) is taken to the other end; the pad he arrives on stays
//                quiet until he has walked `leaveR` away from it
//    DanceTick   the club: true every `every` s while a player is nearby its dance floor
// =============================================================================================
#pragma once
#include <cmath>
#include "roofs_table.h"
namespace rfm {
struct Params
{
    bool  banner = true, lifts = true, dance = true;
    float dwell = 1.2f;        // s on a pad before the lift goes
    float padR = 0.55f;        // u: on the pad
    float padH = 1.2f;         // u: within this height of the pad
    float leaveR = 1.6f;       // u: this far from every pad = the lifts are armed again
    float repeat = 90.0f;      // s away before a venue's banner shows again
    float danceEvery = 25.0f;  // s between dance calls while someone is nearby the floor
    float danceNear = 16.0f;   // u from the floor's centre
};
enum : int { kNothing = 0, kBanner = 1, kLift = 2 };
struct Out { int what = kNothing; int venue = -1; bool toRoof = false; };
struct Slot
{
    int    venue = -1;                         // where he is now
    double left[16];                           // when he last left each venue (-1e9 = never there)
    float  onPad = 0.0f;
    bool   armed = true;
    Slot() { for (double& v : left) v = -1e9; }
};
inline int FindVenue(float x, float y, float z)
{
    for (int i = 0; i < rft::kVenueCount; ++i)
    {
        const rft::Venue& v = rft::kVenues[i];
        if (x >= v.x0 && x <= v.x1 && z >= v.z0 && z <= v.z1 && y >= v.y0 && y <= v.y1) return i;
    }
    return -1;
}
// the pad under a point: venue * 2 + end (0 street, 1 roof), or -1; nearby = within leaveR of any pad
inline int FindPad(const float p[3], const Params& P, bool& nearby)
{
    nearby = false; int hit = -1;
    for (int i = 0; i < rft::kVenueCount; ++i)
    {
        const rft::Venue& v = rft::kVenues[i];
        for (int e = 0; e < 2; ++e)
        {
            const float* q = e ? v.roof : v.street;
            if (q[1] < -500.0f) continue;                                   // this venue has no street end
            if (std::fabs(p[1] - q[1]) > P.padH) continue;
            const float d = std::hypot(p[0] - q[0], p[2] - q[2]);
            if (d < P.leaveR) nearby = true;
            if (d < P.padR && hit < 0) hit = i * 2 + e;
        }
    }
    return hit;
}
inline Out Step(Slot& s, const float p[3], bool onFoot, bool liftsAllowed, float dt, double now, const Params& P)
{
    Out o;
    const int v = FindVenue(p[0], p[1], p[2]);
    if (v != s.venue)
    {
        if (s.venue >= 0 && s.venue < 16) s.left[s.venue] = now;
        if (v >= 0 && v < 16 && P.banner && now - s.left[v] >= P.repeat) { o.what |= kBanner; o.venue = v; }
        s.venue = v;
    }
    bool nearby = false;
    const int pad = FindPad(p, P, nearby);
    if (!nearby) { s.armed = true; s.onPad = 0.0f; }
    if (pad < 0 || !onFoot || !liftsAllowed || !P.lifts) { s.onPad = 0.0f; return o; }
    if (!s.armed) return o;
    s.onPad += dt;
    if (s.onPad >= P.dwell)
    {
        s.onPad = 0.0f; s.armed = false;
        o.what |= kLift; o.venue = pad / 2; o.toRoof = (pad & 1) == 0;
    }
    return o;
}
struct Dance { float t = 1e9f; };
inline bool DanceTick(Dance& d, float dt, bool nearby, const Params& P)
{
    if (!P.dance || !nearby) { d.t = 1e9f; return false; }                    // the next arrival starts it at once
    d.t += dt;
    if (d.t < P.danceEvery) return false;
    d.t = 0.0f; return true;
}
} // namespace rfm
