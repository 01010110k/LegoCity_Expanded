// ============================================================================
//  taxiui_model.h - the Frantic Fares HUD's state, pure logic (taxi7, 2026-11-27, Notes 79 section 7;
//  taxi8: banners for all 14 destinations).
//
//  The level script level_franticfares.sf announces the shift with PrintToScreen("FFUI: ...") lines; lcudrive's
//  PrintToScreen hook hands every such line to txm::Apply. Each frame txm::Frame turns the state into the eight
//  floats of IniParams 24 / 25 that ShaderFixes\taxiui_fx.hlsl draws (the meter, a banner, the title).
//
//  Messages (space-separated key=value after "FFUI:"; unknown keys are ignored):
//    offer            the shift prompt is up: the "PRESS [LB] TO PLAY" banner until offer_off / start
//    offer_off        the prompt went away
//    start            the shift began: the title, the meter (FARE 0, TOTAL 0)
//    dest=<District> limit=<s>   a customer is aboard: FARE counts down live (the script's own formula) and the
//                     district's banner shows for kDestSeconds (if the art has one)
//    paid=<studs> total=<studs>  the fare is over: FARE holds what was paid, TOTAL the shift's sum
//    away=1 / away=0  the driver left the cab / came back: "GET BACK IN THE TAXI!" while away
//    end              the shift is over: everything off after kEndHold seconds
//  No Windows, no game memory: everything here is testable on its own (test\taxiui_harness.cpp).
// ============================================================================
#ifndef LCU_TAXIUI_MODEL_H
#define LCU_TAXIUI_MODEL_H

#include <cstring>
#include <cstdlib>

namespace txm {

// atlas tiles (World\cut\taxiui\make_taxiui.py)
enum Tile { T_NONE = -1, T_METER = 0, T_PRESS = 1, T_GETBACK = 2, T_TITLE = 3, T_UPTOWN = 4, T_DOWNTOWN = 5,
            T_CHINATOWN = 6, T_LITTLEITALY = 8, T_DOWNTOWNEAST = 9, T_THEATRE = 10, T_CITYHALL = 11,
            // taxi8: composed on the art's own plate for the districts the prototype has no banner for
            T_AUBURNDOCKS = 12, T_BLUEBELL = 13, T_PARADISESANDS = 14, T_CRESCENTPARK = 15, T_FESTIVALSQUARE = 16,
            T_FORTMEADOWS = 17, T_AIRPORT = 18 };
// (tile 7 is the title's lower half: the title is 512x256 in column 3, rows 0-1)

static const double kDestSeconds = 6.0;   // a destination banner's time on screen
static const double kEndHold     = 4.0;   // the meter stays this long after the shift ends

// The final game's districts -> the prototype's banners (the cut art predates the renames); the other seven have
// composed banners (make_taxiui.py, tiles 12-18). Every destination the script can pick has a banner.
inline int DestTile(const char* d)
{
    struct M { const char* name; int tile; };
    static const M m[] = {
        { "Uptown", T_UPTOWN }, { "Downtown", T_DOWNTOWN }, { "Pagoda", T_CHINATOWN }, { "Fresco", T_LITTLEITALY },
        { "KingsCourt", T_DOWNTOWNEAST },            // its drop point is VDCar_NY_DTE_*: "downtown east"
        { "BrightLightsPlaza", T_THEATRE },          // NY_TS: the Times Square district = the theatre district
        { "CherryTreeHills", T_CITYHALL },           // the town hall district
        { "AuburnDocks", T_AUBURNDOCKS }, { "Bluebell", T_BLUEBELL }, { "ParadiseSands", T_PARADISESANDS },
        { "CrescentPark", T_CRESCENTPARK }, { "FestivalSquare", T_FESTIVALSQUARE }, { "FortMeadows", T_FORTMEADOWS },
        { "Airport", T_AIRPORT },
    };
    for (const M& e : m) if (std::strcmp(e.name, d) == 0) return e.tile;
    return T_NONE;
}

// the script's payout for a fare in progress (level_franticfares.sf, State Arrive)
inline double FareValue(double limit, double elapsed)
{
    const double left = limit - elapsed;
    if (left <= 0.0 || limit <= 0.0) return 0.0;
    const double thr = limit / 4.0;
    return left > thr ? thr * 500.0 + (left - thr) * 1000.0 : left * 500.0;
}

struct State
{
    bool   offer = false, shift = false, riding = false, away = false, ending = false;
    double endAt = 0.0;          // seconds (Frame's clock) when "end" came
    double limit = 0.0, elapsed = 0.0;
    double fare = 0.0, total = 0.0;
    int    destTile = T_NONE;
    double destUntil = 0.0;      // seconds (Frame's clock)
    bool   titleFresh = false, bannerFresh = false;
    int    lastBanner = T_NONE;
    double titleStart = -1.0, bannerStart = 0.0;   // on the overlay's clock (IniParams 0.x)
};

// value of key=... in a message, or nullptr; copies at most n-1 chars
inline const char* Val(const char* msg, const char* key, char* out, size_t n)
{
    const size_t kl = std::strlen(key);
    for (const char* p = msg; *p; ++p)
    {
        if ((p == msg || p[-1] == ' ') && std::strncmp(p, key, kl) == 0 && p[kl] == '=')
        {
            const char* v = p + kl + 1;
            size_t i = 0;
            while (v[i] && v[i] != ' ' && i + 1 < n) { out[i] = v[i]; ++i; }
            out[i] = 0;
            return out;
        }
    }
    return nullptr;
}
inline bool Word(const char* msg, const char* w)
{
    const size_t wl = std::strlen(w);
    for (const char* p = msg; *p; ++p)
        if ((p == msg || p[-1] == ' ') && std::strncmp(p, w, wl) == 0 && (p[wl] == 0 || p[wl] == ' ')) return true;
    return false;
}

// one "FFUI: ..." line; now = Frame's clock in seconds. Returns false for a line that is not ours.
inline bool Apply(State& s, const char* line, double now)
{
    if (!line || std::strncmp(line, "FFUI:", 5) != 0) return false;
    const char* m = line + 5;
    while (*m == ' ') ++m;
    char v[64];
    if (Word(m, "offer"))     { s.offer = true; }
    if (Word(m, "offer_off")) { s.offer = false; }
    if (Word(m, "start"))
    {
        s = State();
        s.shift = true; s.titleFresh = true;
    }
    if (Val(m, "dest", v, sizeof v))
    {
        s.riding = true; s.elapsed = 0.0;
        char l[32];
        s.limit = Val(m, "limit", l, sizeof l) ? std::atof(l) : 60.0;
        s.fare = FareValue(s.limit, 0.0);
        s.destTile = DestTile(v);
        s.destUntil = now + kDestSeconds;
    }
    if (Val(m, "paid", v, sizeof v))
    {
        s.riding = false;
        s.fare = std::atof(v);
        char t[32];
        if (Val(m, "total", t, sizeof t)) s.total = std::atof(t);
        s.destTile = T_NONE;
    }
    if (Val(m, "away", v, sizeof v)) s.away = std::atoi(v) != 0;
    if (Word(m, "end")) { s.ending = true; s.endAt = now; s.riding = false; s.away = false; s.offer = false; s.destTile = T_NONE; }
    return true;
}

struct Out { float v[6]; };   // 24.xyzw, 25.xy

// Advance one frame: now = seconds (any monotonic clock), dt = seconds of play since the last frame (0 while
// paused), clock = the overlay's 0.x clock, hidden = a cutscene / pause / the Backrooms.
inline Out Frame(State& s, double now, double dt, float clock, bool hidden)
{
    if (s.riding) { s.elapsed += dt; s.fare = FareValue(s.limit, s.elapsed); }
    if (s.ending && now - s.endAt >= kEndHold) { s.shift = false; s.ending = false; }
    if (s.destTile != T_NONE && now >= s.destUntil) s.destTile = T_NONE;
    if (s.titleFresh) { s.titleFresh = false; s.titleStart = clock; }

    int banner = T_NONE;                                   // priority: get back in > the prompt > a destination
    if (s.away && s.shift) banner = T_GETBACK;
    else if (s.offer && !s.shift) banner = T_PRESS;
    else if (s.destTile != T_NONE) banner = s.destTile;
    if (banner != s.lastBanner) { s.lastBanner = banner; s.bannerStart = clock; }

    Out o;
    const bool meter = s.shift;
    const bool any = meter || banner != T_NONE || (s.titleStart >= 0.0 && clock - s.titleStart < 3.5);
    o.v[0] = hidden || !any ? 0.0f : (meter ? 2.0f : 1.0f);
    o.v[1] = static_cast<float>(banner);
    o.v[2] = static_cast<float>(s.bannerStart);
    o.v[3] = static_cast<float>(s.titleStart);
    o.v[4] = static_cast<float>(s.fare);
    o.v[5] = static_cast<float>(s.total);
    if (!s.shift && !(s.titleStart >= 0.0 && clock - s.titleStart < 3.5)) s.titleStart = -1.0, o.v[3] = -1.0f;
    return o;
}

} // namespace txm

#endif // LCU_TAXIUI_MODEL_H
