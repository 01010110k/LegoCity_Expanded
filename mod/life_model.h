// =============================================================================================
//  life_model.h - the ambient life director's choices (Notes\40). Pure: the moment in, the next
//  street scene out, so test\life_harness.cpp runs it as is. life.h casts and plays the scenes.
//
//  2026-10-25: an overhaul of the NPCs' routines and behaviours in general, towards GTA-like
//  street life: beach parties, jogging groups, occasional fights, people having
//  conversations, etc. Every few seconds, while there's room in the budget (scenes, people), one
//  scene is drawn by weight. The weights follow the place (the game's 23 districts), the hour (the
//  sun's phase), and you (on foot, driving fast). A scene type rests a while after it ran. Nothing
//  starts during story missions or while you're wanted.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstdlib>

namespace life {

enum Scene : uint8_t
{
    kChat, kPhone, kPhoto, kCheerUp, kQueue, kJog, kWorkout, kDance, kBeach, kBusker, kCops, kFight,
    kFans, kGag, kOnlookers, kThief, kSceneCount
};

static const char* const kSceneName[kSceneCount] = {
    "conversation", "phone call", "tourist photos", "cheer-up", "queue", "jogging group", "workout class",
    "street dance", "beach life", "busker", "cops on a break", "argument", "fans", "gag", "onlookers", "pickpocket",
};

struct SceneDef
{
    float   weight;            // base
    uint8_t minCast, maxCast;  // people (the onlookers some scenes gather come on top)
    bool    cops;              // cast from cop krawlies
    bool    youOnFoot;         // only while you're on foot (it's played right by you)
};

static const SceneDef kDefs[kSceneCount] = {
    { 3.0f, 2, 3, false, false },   // conversation
    { 2.0f, 1, 1, false, false },   // phone call
    { 1.2f, 2, 2, false, false },   // tourist photos
    { 0.5f, 2, 2, false, false },   // cheer-up
    { 0.8f, 3, 5, false, false },   // queue
    { 1.0f, 2, 4, false, false },   // jogging group
    { 0.6f, 3, 5, false, false },   // workout class
    { 0.6f, 4, 8, false, false },   // street dance
    { 0.0f, 3, 6, false, false },   // beach life (paradise sands only)
    { 0.7f, 1, 1, false, false },   // busker (+ an audience)
    { 0.0f, 2, 2, true,  false },   // cops on a break (cops near only)
    { 0.35f, 2, 2, false, false },  // argument (a third become fights; + onlookers)
    { 0.5f, 1, 2, false, true  },   // fans of Chase McCain
    { 0.6f, 1, 1, false, false },   // gag
    { 0.0f, 2, 3, false, false },   // onlookers (never drawn: your crashes call them, life.h)
    { 0.4f, 2, 2, false, false },   // pickpocket: a thief, a victim (+ a cop from the crowd if one's near)
};

// The game's district index (the radio's kDistrictFill order).
enum District { kParadiseSands = 11, kCrescentPark = 13, kPagoda = 14, kDowntown = 15, kKingsCourt = 16,
                kFestivalSquare = 17, kFresco = 18, kBrightLights = 19, kUptown = 21, kLibertyIsland = 7,
                kAlbatrossIsland = 8, kApolloIsland = 9 };

enum DayPart : uint8_t { kUnknown, kMorning, kMidday, kEvening, kNight };

// The sun's phase (lights.h: 0 sunrise, pi/2 noon, pi sunset) as a part of the day.
inline uint8_t PartOfDay(float sunPhase)
{
    if (sunPhase < 0.0f) return kUnknown;
    const float h = sunPhase / 6.2831853f * 24.0f;   // hours since sunrise (~06:00)
    if (h < 4.0f) return kMorning;                    // 06-10
    if (h < 10.0f) return kMidday;                    // 10-16
    if (h < 15.0f) return kEvening;                   // 16-21
    return kNight;                                    // 21-06
}

struct Ctx
{
    int     district = -1;     // -1 = not known
    uint8_t part = kUnknown;   // PartOfDay
    bool    onFoot = true;
    float   speed = 0.0f;      // u/s, yours (driving)
    bool    blocked = false;   // a story mission (or the Backrooms)
    bool    wanted = false;    // a wanted level (11-30: the street goes on; no fights, thieves, fans or idle cops)
    int     people = 0;        // citizens in casting range
    int     cops = 0;          // cop krawlies in casting range
    float   hour = -1.0f;      // 0..24 on the game's clock (-1 = not known) - the finer daily rhythm (HourFactor)
};

struct Params
{
    int   maxScenes = 3;
    int   maxPeople = 10;
    float every     = 10.0f;   // s between scene starts, on average
    float rest      = 45.0f;   // s a scene type rests after it ran
    float fights    = 1.0f;    // x the arguments' weight (0 = none)
    // [round3] NPC overhaul stage 2 (npc_glue.h Tune): x each scene's weight by the hour / weather / place (1 = as before)
    float mult[kSceneCount] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
};

// Why the last Pick() started nothing (the once-a-minute status line counts these; Notes 40b §11).
enum PickWhy : uint8_t { kWhyWaiting, kWhyBlocked, kWhyFull, kWhyNobody, kWhyFewPeople, kWhyDrawn, kWhyCount };
static const char* const kWhyName[kWhyCount] = {
    "waiting", "a mission / wanted level", "scene or people budget full", "nobody castable in range",
    "too few people for the scene drawn", "drawn",
};

struct State
{
    float    wait;             // s to the next draw
    float    rest[kSceneCount];
    uint32_t rng;
    uint8_t  why;              // PickWhy of the last call
};

// ---- who may be cast (2026-11-28, Notes 40b §11) -------------------------------------------------------
//  The krawlie's type record (krawlietypes.txt): its def name (the MechCharDef if set, else the CharDef:
//  "NPC_CitizenFemale03", "Civilian_Chef", "Collect_2-14_Lifeguard") and its flags (+0x158: Male 1,
//  Female 2, Goodie 4, Baddie 8, Creature 0x10). A person = Male or Female, not a Creature, not a Baddie,
//  and not a crook / prisoner / trainee / guard / alien / astronaut / silhouette / the corn (by name).
//  Returns null = castable, else the reason. flags < 0 = not known (the name decides alone).
enum TypeFlag : int { kMale = 1, kFemale = 2, kGoodie = 4, kBaddie = 8, kCreature = 0x10 };

inline bool HasI(const char* s, const char* sub)
{
    if (!s || !sub || !*sub) return false;
    for (; *s; ++s)
    {
        int i = 0;
        for (; sub[i]; ++i)
        {
            char a = s[i], b = sub[i];
            if (!a) return false;
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + 32);
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + 32);
            if (a != b) break;
        }
        if (!sub[i]) return true;
    }
    return false;
}

inline const char* CastRefusal(const char* name, int flags)
{
    if (!name || !*name) return "no def name";
    if (flags >= 0)
    {
        if (flags & kCreature) return "an animal";
        if (flags & kBaddie) return "a baddie";
        if (!(flags & (kMale | kFemale))) return "not a person";
    }
    static const char* const deny[] = {        // not people the street scenes should use
        "krawly_corn", "silhouette", "prisoner", "robber", "gang", "goon", "training", "convict", "crook",
        "alien", "astronaut", "securityguard", "prisonguard",
    };
    for (const char* d : deny) if (HasI(name, d)) return "a crook, guard or prop by name";
    if (flags < 0)                             // the flags not known: the creatures by name (Creature covers them)
    {
        static const char* const animals[] = { "pigeon", "seagull", "duck", "crab", "spider", "frog", "rabbit", "horse",
                                               "chicken", "crocodile", "goat" };
        for (const char* d : animals) if (HasI(name, d)) return "an animal";
        static const char* const exact[] = { "BAT", "BUG", "RAT", "COW", "PIG", "OWL", "BEAR" };   // whole names only
        for (const char* e : exact)
        {
            int i = 0;
            for (; e[i] && name[i] && (name[i] == e[i] || name[i] == e[i] + 32); ++i) {}
            if (!e[i] && !name[i]) return "an animal";
        }
    }
    return nullptr;
}
inline bool IsCopName(const char* n) { return HasI(n, "cop") || HasI(n, "officer"); }

inline void Reset(State& s, uint32_t seed = 0x9E3779B9u)
{
    s.wait = 6.0f; s.rng = seed ? seed : 1u; s.why = kWhyWaiting;
    for (float& r : s.rest) r = 0.0f;
}

inline float Rand(State& s)
{
    s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5;
    return (s.rng & 0xFFFFFF) / 16777216.0f;
}

// The finer daily rhythm (2026-12-01, Notes 40b §13), on top of the part of the day: the morning rush (joggers,
// coffee queues, phone calls on the way to work), the lunch peak (chats, food queues, buskers, photos), evening
// leisure (strolling chats, dancing, buskers), late night (people hurrying home on the phone, the odd argument,
// the odd party) and the dead hours 2-5 (almost nothing but cops on patrol). 1 = no opinion; hour < 0 = unknown.
inline float HourFactor(int sc, float h)
{
    if (!(h >= 0.0f)) return 1.0f;
    float f = 1.0f;
    if (h >= 6.0f && h < 9.5f)
    {
        if (sc == kJog) f = 1.6f; else if (sc == kWorkout) f = 1.3f; else if (sc == kPhone) f = 1.4f; else if (sc == kQueue) f = 1.5f;
        else if (sc == kDance || sc == kBusker || sc == kFight) f = 0.3f;
    }
    else if (h >= 11.5f && h < 14.0f)
    {
        if (sc == kChat) f = 1.4f; else if (sc == kQueue) f = 1.7f; else if (sc == kBusker) f = 1.3f; else if (sc == kPhoto) f = 1.2f;
    }
    else if (h >= 17.5f && h < 22.0f)
    {
        if (sc == kChat) f = 1.3f; else if (sc == kDance) f = 1.6f; else if (sc == kBusker) f = 1.5f; else if (sc == kCheerUp) f = 1.3f;
        else if (sc == kQueue || sc == kWorkout) f = 0.6f;
    }
    else if (h >= 22.0f || h < 2.0f)
    {
        if (sc == kPhone) f = 1.5f; else if (sc == kFight) f = 1.3f; else if (sc == kDance) f = 1.2f;
        else if (sc == kJog || sc == kWorkout || sc == kQueue || sc == kPhoto || sc == kBusker) f = 0.2f;
    }
    else if (h >= 2.0f && h < 5.0f)
        f = sc == kCops ? 1.5f : sc == kPhone ? 0.6f : 0.15f;
    return f;
}

// How much this scene fits the moment (0 = not now).
inline float Weight(const Params& p, int sc, const Ctx& c)
{
    const SceneDef& d = kDefs[sc];
    float w = d.weight;
    const int dist = c.district;
    const bool plaza = dist == kFestivalSquare || dist == kBrightLights;
    const bool park = dist == kCrescentPark;
    const bool beach = dist == kParadiseSands;
    const bool sights = plaza || dist == kPagoda || dist == kLibertyIsland || dist == kApolloIsland;
    switch (sc)
    {
    case kBeach:   w = beach ? 6.0f : 0.0f; break;
    case kCops:    w = c.cops >= 2 ? 2.0f : 0.0f; break;
    case kJog:     w *= park ? 3.0f : beach ? 2.0f : 1.0f; break;
    case kWorkout: w *= park || beach ? 3.0f : 0.5f; break;
    case kDance:   w *= plaza ? 3.0f : beach ? 2.0f : 1.0f; break;
    case kBusker:  w *= plaza || dist == kPagoda ? 3.0f : 1.0f; break;
    case kPhoto:   w *= sights ? 3.0f : 1.0f; break;
    case kPhone:   w *= dist == kDowntown || dist == kKingsCourt ? 2.0f : 1.0f; break;
    case kQueue:   w *= dist == kDowntown || dist == kUptown || dist == kFresco ? 1.5f : 1.0f; break;
    case kFight:   w *= p.fights; break;
    case kThief:   w *= dist == kDowntown || dist == kUptown || dist == kFresco || plaza ? 2.0f : 1.0f; break;
    case kOnlookers: return 0.0f;
    default: break;
    }
    switch (c.part)                                   // the daily rhythm
    {
    case kMorning:
        if (sc == kJog) w *= 3.0f; else if (sc == kWorkout) w *= 2.5f; else if (sc == kPhone) w *= 1.5f;
        else if (sc == kDance) w *= 0.2f;
        break;
    case kMidday:
        if (sc == kPhoto || sc == kBusker) w *= 2.0f; else if (sc == kQueue || sc == kChat) w *= 1.3f;
        break;
    case kEvening:
        if (sc == kDance) w *= 2.5f; else if (sc == kJog) w *= 1.5f; else if (sc == kBusker) w *= 1.5f;
        break;
    case kNight:
        if (sc == kDance) w *= 2.0f; else if (sc == kFight) w *= 1.5f; else if (sc == kThief) w *= 0.6f;
        else if (sc == kJog || sc == kWorkout || sc == kPhoto || sc == kQueue) w *= 0.15f;
        break;
    default: break;
    }
    w *= HourFactor(sc, c.hour);
    if (d.youOnFoot && !c.onFoot) w = 0.0f;
    if (c.wanted && (sc == kFight || sc == kThief || sc == kFans || sc == kCops)) w = 0.0f;
    const int pool = d.cops ? c.cops : c.people;
    if (pool < d.minCast) w = 0.0f;                  // nobody to cast
    return w;
}

// Once a tick. Returns the scene to start now (-1 = none) and how many to cast. The glue reports a
// cast that fell through with Failed(), which rests that scene a little and redraws soon.
inline int Pick(const Params& p, State& s, const Ctx& c, float dt, int liveScenes, int livePeople, int* cast)
{
    const float t = dt > 0.0f && dt < 1.0f ? dt : 0.0f;
    for (float& r : s.rest) if (r > 0.0f) r -= t;
    s.wait -= t;
    s.why = kWhyWaiting;
    if (c.blocked) { if (s.wait < 4.0f) s.wait = 4.0f; s.why = kWhyBlocked; return -1; }   // a moment after it clears
    if (s.wait > 0.0f) return -1;
    if (liveScenes >= p.maxScenes) { s.wait = 1.0f; s.why = kWhyFull; return -1; }
    // driving fast, scenes go by: fewer of them
    const float pace = c.onFoot ? 1.0f : c.speed > 12.0f ? 0.35f : 0.7f;
    float w[kSceneCount], total = 0.0f;
    for (int i = 0; i < kSceneCount; ++i)
    {
        w[i] = s.rest[i] > 0.0f || livePeople + kDefs[i].minCast > p.maxPeople ? 0.0f : Weight(p, i, c) * p.mult[i];   // [round3] * mult
        total += w[i];
    }
    s.wait = p.every * (0.5f + Rand(s)) / pace;
    if (total <= 0.0f) { s.why = c.people + c.cops <= 0 ? kWhyNobody : kWhyFull; return -1; }   // (full: or all resting)
    float r = Rand(s) * total;
    int sc = kSceneCount - 1;
    for (int i = 0; i < kSceneCount; ++i) { if (r < w[i]) { sc = i; break; } r -= w[i]; }
    const SceneDef& d = kDefs[sc];
    int n = d.minCast + static_cast<int>(Rand(s) * (d.maxCast - d.minCast + 1));
    if (n > d.maxCast) n = d.maxCast;
    if (livePeople + n > p.maxPeople) n = p.maxPeople - livePeople;
    const int pool = d.cops ? c.cops : c.people;
    if (n > pool) n = pool;
    if (n < d.minCast) { s.why = kWhyFewPeople; return -1; }
    s.why = kWhyDrawn;
    s.rest[sc] = p.rest;
    *cast = n;
    return sc;
}

// ---- the once-a-minute status line (2026-11-28, Notes 40b §11) -------------------------------------------
//  life.h counts what happened; every `every` s one line: the draws, the starts, the refusals by reason and
//  the last crowd scan (krawlies seen, in the casting band, refused by type / name, not convertible, people
//  and cops castable), and the top refusal. Cost: a few adds a tick, one Log a minute.
struct Diag
{
    float t = 0.0f;
    int   draws = 0, started = 0, castFail = 0, convertFail = 0, onlookers = 0, chats = 0;
    int   why[kWhyCount] = {};
    int   off = 0;                                 // seconds life was off (lcudrive off or [life] enable = 0)
    int   scans = 0, seen = 0, band = 0, byName = 0, noTurn = 0, people = 0, cops = 0;   // the last scan
    char  lastCast[96] = "";                      // the last cast, for the eye
};
inline void DiagScan(Diag& d, int seen, int band, int byName, int noTurn, int people, int cops)
{
    ++d.scans; d.seen = seen; d.band = band; d.byName = byName; d.noTurn = noTurn; d.people = people; d.cops = cops;
}
inline void DiagWhy(Diag& d, uint8_t why)
{
    if (why == kWhyWaiting || why >= kWhyCount) return;
    ++d.why[why];
    if (why != kWhyBlocked) ++d.draws;
}
// The reason that stopped the most draws this minute (null = none stopped any).
inline const char* DiagTop(const Diag& d)
{
    const char* top = nullptr; int best = 0;
    auto consider = [&](int n, const char* what) { if (n > best) { best = n; top = what; } };
    consider(d.why[kWhyBlocked], kWhyName[kWhyBlocked]);
    consider(d.why[kWhyFull], kWhyName[kWhyFull]);
    consider(d.why[kWhyNobody], d.band > 0 && d.byName + d.noTurn >= d.band ? "everyone in range refused (type / name / not convertible)"
                                                                             : kWhyName[kWhyNobody]);
    consider(d.why[kWhyFewPeople], kWhyName[kWhyFewPeople]);
    consider(d.castFail, "the cast fell through (people moved / the game refused the turn)");
    consider(d.off, "life is off");
    return top;
}
inline bool DiagDue(Diag& d, float dt, float every = 60.0f)
{
    if (dt > 0.0f && dt < 1.0f) d.t += dt;
    return d.t >= every;
}
// The line (without the "life: " prefix), then the counters start over.
inline int DiagLine(Diag& d, char* buf, int cap)
{
    const char* top = DiagTop(d);
    const int n = std::snprintf(buf, cap,
        "status %.0f s - %d draws, %d started, refused: blocked %d, full %d, nobody %d, too few %d, cast fell through %d "
        "(%d turns refused); crowd: %d scans, last %d krawlies, %d in band, %d refused by type/name, %d not convertible, "
        "%d people + %d cops castable; onlookers %d, chats %d%s%s; top refusal: %s",
        d.t, d.draws, d.started, d.why[kWhyBlocked], d.why[kWhyFull], d.why[kWhyNobody], d.why[kWhyFewPeople], d.castFail,
        d.convertFail, d.scans, d.seen, d.band, d.byName, d.noTurn, d.people, d.cops, d.onlookers, d.chats,
        d.lastCast[0] ? "; last cast " : "", d.lastCast, top ? top : "none");
    Diag fresh;
    d = fresh;
    return n;
}

// ---- where a scene goes (2026-11-30, Notes 40b §12) ---------------------------------------------------
//  The scene's seed (its lead) is drawn by weight from the castable people round the player: never nearer
//  than 10 u (the krawlie -> character swap is not done in your face), 3x within 12-30 u, and while the
//  player moves (dir = their unit heading on the ground) 3x ahead (within ~65 deg), 0.2x behind.
inline float SeedWeight(float d, float dx, float dz, float dirx, float dirz, bool moving)
{
    if (!(d >= 10.0f)) return 0.0f;
    float w = d <= 30.0f ? 3.0f : 1.0f;
    if (moving)
    {
        const float h = std::sqrt(dx * dx + dz * dz);
        const float dot = h > 0.01f ? (dx * dirx + dz * dirz) / h : 0.0f;
        w *= dot > 0.4f ? 3.0f : dot > -0.2f ? 1.0f : 0.2f;
    }
    return w;
}

inline void Failed(State& s, int sc)
{
    if (sc >= 0 && sc < kSceneCount) s.rest[sc] = 15.0f;
    if (s.wait > 2.0f) s.wait = 2.0f;
}

// ---------------------------------------------------------------------------------------------
//  The krawlie dance party (2026-11-15, Notes\46 §1 item 1: the cut PumpUpTheKrawlieJam). life.h
//  sends the game's own "DanceDance" hook to the crowd round a point; these are its two triggers.
//
//  PadHold: a controller chord held for `need` s fires once; it re-arms only once released.
//  Ambient: while a player is by the beach party (there), no mission / wanted level (blocked), the
//  party starts at random, on average once every `every` s spent there (0 = never), never sooner
//  than `rest` s after the last one. `rnd` is a uniform 0..1 draw per call.
// ---------------------------------------------------------------------------------------------
struct PadHold { float held; bool fired; };
inline bool PadHoldTick(PadHold& h, bool down, float dt, float need)
{
    if (!down) { h.held = 0.0f; h.fired = false; return false; }
    h.held += dt;
    if (h.fired || h.held < need) return false;
    h.fired = true;
    return true;
}

struct PartyMem { float since; };          // s since the last party (starts "long ago")
inline void PartyReset(PartyMem& m) { m.since = 1e6f; }
inline bool PartyAmbient(PartyMem& m, float dt, bool there, bool blocked, float every, float rest, float rnd)
{
    m.since += dt;
    if (!there || blocked || every <= 0.0f || m.since < rest) return false;
    if (rnd >= dt / every) return false;
    m.since = 0.0f;
    return true;
}
inline void PartyHappened(PartyMem& m) { m.since = 0.0f; }   // the hotkey's party counts too

// ---------------------------------------------------------------------------------------------
//  The daily curve ([daylife], 2026-12-01, Notes 40b §13): how many people are out, hour by hour, by kind of
//  place. 24 values per group (hour 0..23, linear in between, wrapping midnight), 0..2. Used for: the stock
//  crowd (each loaded krawlie zone's capacity, life.h - only ever lowered, never above the zone's own), the
//  street scenes (scenes: max_scenes and every), the life-spot people (village: each spot's share).
// ---------------------------------------------------------------------------------------------
enum DayGroup : uint8_t { dgStreet, dgBusiness, dgNightlife, dgBeach, dgVillage, dgScenes, dgCount };
static const char* const kDayGroupName[dgCount] = { "street", "business", "nightlife", "beach", "village", "scenes" };
struct DayCurve { float v[24]; };
struct DayLife
{
    int enable = 1;            // master switch (0 = everything as before, all day)
    int crowd = 1;             // 1 = thin the stock crowd by the curve (the krawlie zones' capacity)
    int log = 1;               // a line once per in-game hour with the factors
    DayCurve c[dgCount];
};

// hour on the game's clock from lights.h's sun phase (0 sunrise ~06:00, pi/2 noon, pi sunset); -1 = no clock
inline float HourOfPhase(float phase)
{
    if (!(phase >= 0.0f)) return -1.0f;
    float h = 6.0f + phase / 6.2831853f * 24.0f;
    while (h >= 24.0f) h -= 24.0f;
    return h;
}

inline float CurveAt(const DayCurve& c, float hour)
{
    if (!(hour >= 0.0f)) return 1.0f;
    while (hour >= 24.0f) hour -= 24.0f;
    const int a = static_cast<int>(hour) % 24, b = (a + 1) % 24;
    const float f = hour - static_cast<float>(static_cast<int>(hour));
    return c.v[a] + (c.v[b] - c.v[a]) * f;
}

// "0.2, 0.1 ..." -> 24 values (commas / spaces / tabs; clamped 0..2). false = not exactly 24 numbers (kept as was).
inline bool ParseCurve(const char* s, DayCurve& out)
{
    if (!s) return false;
    DayCurve c = {};
    int n = 0;
    while (*s)
    {
        while (*s == ' ' || *s == ',' || *s == '	' || *s == ';') ++s;
        if (!*s) break;
        char* end = nullptr;
        const float v = std::strtof(s, &end);
        if (end == s) return false;
        if (n >= 24) return false;
        c.v[n++] = v < 0.0f ? 0.0f : v > 2.0f ? 2.0f : v;
        s = end;
    }
    if (n != 24) return false;
    out = c;
    return true;
}

inline void DefaultDayLife(DayLife& d)
{
    static const float k[dgCount][24] = {
        // 0     1     2     3     4     5     6     7     8     9     10    11    12    13    14    15    16    17    18    19    20    21    22    23
        { 0.25f,0.15f,0.08f,0.05f,0.05f,0.12f,0.35f,0.70f,0.95f,0.85f,0.80f,0.85f,0.95f,0.95f,0.85f,0.85f,0.95f,1.00f,1.00f,0.95f,0.80f,0.60f,0.45f,0.35f },  // street
        { 0.12f,0.06f,0.04f,0.03f,0.03f,0.08f,0.30f,0.85f,1.00f,0.95f,0.90f,0.95f,1.00f,1.00f,0.95f,0.90f,0.95f,1.00f,0.80f,0.50f,0.30f,0.20f,0.15f,0.12f },  // business
        { 0.70f,0.55f,0.35f,0.15f,0.08f,0.08f,0.15f,0.35f,0.50f,0.55f,0.60f,0.70f,0.85f,0.85f,0.75f,0.75f,0.80f,0.90f,1.00f,1.00f,1.00f,1.00f,0.95f,0.85f },  // nightlife
        { 0.30f,0.20f,0.10f,0.05f,0.05f,0.10f,0.30f,0.50f,0.70f,0.85f,0.95f,1.00f,1.00f,1.00f,1.00f,1.00f,1.00f,1.00f,0.95f,0.90f,0.80f,0.60f,0.45f,0.35f },  // beach
        { 0.05f,0.00f,0.00f,0.00f,0.00f,0.05f,0.30f,0.60f,0.85f,0.95f,1.00f,1.00f,1.00f,1.00f,1.00f,1.00f,1.00f,0.95f,0.80f,0.55f,0.30f,0.15f,0.08f,0.05f },  // village
        { 0.30f,0.20f,0.10f,0.05f,0.05f,0.15f,0.50f,0.80f,0.90f,0.90f,0.95f,1.00f,1.10f,1.10f,1.00f,1.00f,1.00f,1.10f,1.20f,1.20f,1.10f,0.90f,0.60f,0.45f },  // scenes
    };
    for (int g = 0; g < dgCount; ++g) for (int h = 0; h < 24; ++h) d.c[g].v[h] = k[g][h];
}

inline DayLife MakeDayLife() { DayLife d; DefaultDayLife(d); return d; }

// The game's district index (kDistrictFill order) -> its kind of place for the crowd curve.
inline int GroupOfDistrict(int district)
{
    switch (district)
    {
    case kDowntown: case kKingsCourt: case kUptown: return dgBusiness;
    case kBrightLights: case kFestivalSquare: return dgNightlife;
    case kParadiseSands: return dgBeach;
    default: return dgStreet;
    }
}

// The stock crowd's share at this place and hour (never above the zones' own capacity: <= 1; at least 0.03).
inline float CrowdShare(const DayLife& d, int district, float hour)
{
    if (!d.enable || !d.crowd || !(hour >= 0.0f)) return 1.0f;
    const float m = CurveAt(d.c[GroupOfDistrict(district)], hour);
    return m > 1.0f ? 1.0f : m < 0.03f ? 0.03f : m;
}

// A zone's capacity for a share of its own (at least 1: a zone never goes completely empty by us).
inline int ZoneCap(int own, float share)
{
    if (own <= 0) return own;
    int n = static_cast<int>(own * share + 0.5f);
    return n < 1 ? 1 : n > own ? own : n;
}

// The street scenes: max_scenes and every for the hour (scenes curve; at least 1 scene unless the curve is ~0).
inline void ScenesFor(const DayLife& d, float hour, int maxScenes, float every, int* outMax, float* outEvery)
{
    float m = d.enable && hour >= 0.0f ? CurveAt(d.c[dgScenes], hour) : 1.0f;
    int n = static_cast<int>(maxScenes * (m < 1.0f ? m : 1.0f) + 0.5f);
    if (n < 1 && m >= 0.04f && maxScenes > 0) n = 1;
    if (m < 0.04f) n = 0;
    *outMax = n;
    *outEvery = every / (m > 0.1f ? m : 0.1f);
}

} // namespace life
