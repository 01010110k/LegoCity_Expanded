// =============================================================================================
//  garage_model.h - [garage1] the player's car garages (Notes\85). Pure: test\garage_harness.cpp runs it as is.
//  garage.h is the engine side.
//
//  What a garage is: a row of BAYS (sites_model.h stands, kind car) at a verified spot, from [garage] in
//  lcudrive.ini:   garage1 = x, y, z, heading [, label]   (diycars_model.h ParseGarage: the same line as
//                  garage1_bays = 3                          [diycars] garage, the same row geometry)
//  A bay holds one RECORD: the model the game knows the car by (its own name, read off the vehicle: the
//  engine's model lookup is a case-insensitive compare [P 0x1402D9E10], so the upper-case name the vehicle
//  reports spawns it again) and its paint colour (0..26, the engine's colour list, -1 = the model's own).
//  The records live in a MOD-OWNED text file next to the DLL ([garage] file, default lcugarage.txt), never
//  the game's save:  bay1.2 = SPORTSCARS_VALKYRIE, RED
//
//  How the player uses it (no menu, no button):
//    store     drive a car or bike into a FREE bay, stop, get out -> it is that bay's car from now on
//              (parked, pinned on the map, written to the file). Free = no record, or a record whose car
//              is not there (out with you, left somewhere, wrecked, not spawned yet): then the new car
//              takes the bay and the old record is replaced (the old car, if it is still about, is just a
//              car again).
//    take      get into a bay's car and drive off. The record stays: left somewhere, the car fades once
//              nobody is near it (sites_model.h kAway) and stands in its bay again the next time a player
//              comes near - in this session or the next one. Wrecked: the same ([garage] keep_wrecked = 1)
//              or the bay is emptied (0).
//    return    park it in its own bay again (sites_model.h does that: "back on its stand"), or in another
//              free bay of any garage: the record moves there.
//    empty     only by replacing (above) or by deleting the line in the file with the game closed.
//  Everything else - when a bay's car appears, is parked, pinned, faded, never removed beside a player - is
//  sites_model.h's state machine, unchanged.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include "sites_model.h"
#include "diycars_model.h"

namespace garm {

enum : int { kMaxGarages = 4, kMaxBays = 6, kMaxTotal = kMaxGarages * kMaxBays, kColours = 27 };

// The engine's 27 paint colours in index order (the name table at exe 0x141010D60, read by the colour
// dummy loader 0x1401908E0 [P]; the same order as legocityvehiclesettings' DEFCOLOUR / PALETTE names).
inline const char* ColourName(int i)
{
    static const char* n[kColours] = { "BLACK", "BLUE", "BLUEDARK", "BLUELIGHT", "BROWN", "BROWNDARK", "GOLD", "GREEN",
        "GREENDARK", "GREENLIGHT", "GREENYELLOW", "GREYDARK", "LILAC", "LILACDARK", "NOUGAT", "NOUGATLIGHT", "ORANGE",
        "PINK", "PINKLIGHT", "RED", "REDDARK", "TURQUOISE", "TURQUOISELIGHT", "WHITE", "YELLOW", "YELLOWDARK", "YELLOWLIGHT" };
    return i >= 0 && i < kColours ? n[i] : "DEFAULT";
}
// a name (any case), a number 0..26, or DEFAULT / empty -> the index; -1 = the model's own colour; -2 = not a colour
inline int ColourIndex(const char* s)
{
    if (!s) return -1;
    while (*s == ' ' || *s == '\t') ++s;
    char b[24] = {};
    size_t n = 0;
    while (s[n] && n < sizeof(b) - 1) { b[n] = s[n]; ++n; }
    while (n && (b[n - 1] == ' ' || b[n - 1] == '\t' || b[n - 1] == '\r' || b[n - 1] == '\n')) b[--n] = 0;
    if (!n || _stricmp(b, "DEFAULT") == 0) return -1;
    if (b[0] >= '0' && b[0] <= '9')
    {
        char* e = nullptr;
        const long v = strtol(b, &e, 10);
        return (*e == 0 && v >= 0 && v < kColours) ? static_cast<int>(v) : -2;
    }
    for (int i = 0; i < kColours; ++i) if (_stricmp(b, ColourName(i)) == 0) return i;
    return -2;
}

// A model name as the files and the spawner take it: letters, digits, '_' only, 1..47 characters.
inline bool NameOk(const char* s)
{
    if (!s || !*s) return false;
    size_t n = 0;
    for (; s[n]; ++n)
    {
        const char c = s[n];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
        if (n >= 47) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
//  The ini: [garage]
// ---------------------------------------------------------------------------------------------
struct GarageDef { bool on; float pos[3]; float heading; char label[32]; int bays; };

struct Config
{
    int   enable = 1;
    float spacing = 4.5f;        // u between two bays of a row (stands must be 4 u apart)
    float bayR = 2.0f;           // a car stopped this close to a bay's point is IN the bay
    float stillV = 0.6f;         // u/s: "stopped"
    float exitWait = 4.0f;       // s after getting out in which the car may still roll into a bay
    int   keepWrecked = 1;       // 1: a wrecked bay car comes back to its bay; 0: the bay is emptied
    char  file[64] = "lcugarage.txt";
    GarageDef g[kMaxGarages] = {};
};

// The shipped garages (verified offline: Drive\staging\garage1\tools\garage_probe.py, Notes 85 section 3):
// the police station promenade east of the DIY row and Port Atlas' wharf. Woods West has none: its two paved
// circles hold the life-spot data's scenery cars and route-car loop, and nothing else there passed.
inline const char* DefaultGarage(int i)
{
    static const char* d[kMaxGarages] = {
        "-158.25, 3.35, -245.25, 0, Police station garage",
        "426.5, 1.25, -123.25, 90, Port Atlas wharf garage",
        "",
        "" };
    return i >= 0 && i < kMaxGarages ? d[i] : "";
}

// Bay b (0-based) of a garage: the diycars_model.h row - the first at the point, the next ones `spacing`
// apart toward the cars' right (cos h, 0, -sin h), all facing the heading.
inline void BayPos(const GarageDef& g, int b, float spacing, float out[3])
{
    const float h = g.heading * 3.14159265358979f / 180.0f;
    out[0] = g.pos[0] + std::cos(h) * spacing * b;
    out[1] = g.pos[1];
    out[2] = g.pos[2] - std::sin(h) * spacing * b;
}

template <class Get, class Say> inline void Load(Config& c, Get get, Say say)
{
    char buf[256];
    const Config d{};
    auto num = [&](const char* k, float def, float lo, float hi) {
        char dv[32]; sprintf_s(dv, "%g", def);
        get(k, dv, buf, sizeof(buf));
        char* e = nullptr; float v = strtof(buf, &e);
        if (e == buf || !(v == v)) v = def;
        return v < lo ? lo : v > hi ? hi : v;
    };
    get("enable", "1", buf, sizeof(buf)); c.enable = atoi(buf) ? 1 : 0;
    c.spacing = num("spacing", d.spacing, 4.0f, 20.0f);
    c.bayR = num("bay_radius", d.bayR, 0.75f, 3.0f);
    c.stillV = num("still", d.stillV, 0.1f, 2.0f);
    c.exitWait = num("exit_wait", d.exitWait, 0.5f, 15.0f);
    get("keep_wrecked", "1", buf, sizeof(buf)); c.keepWrecked = atoi(buf) ? 1 : 0;
    get("file", d.file, buf, sizeof(buf));
    // a plain file name next to the DLL: no folders, no drive, nothing that is not a name
    bool fileOk = buf[0] != 0 && strlen(buf) < sizeof(c.file);
    for (const char* p = buf; fileOk && *p; ++p)
        if (*p == '\\' || *p == '/' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|') fileOk = false;
    if (fileOk && strstr(buf, "..")) fileOk = false;
    if (fileOk) strcpy_s(c.file, buf);
    else { strcpy_s(c.file, d.file); say("config: [garage] file = \"%s\" is not a plain file name - %s is used\n", buf, d.file); }
    char key[24], err[96];
    for (int i = 0; i < kMaxGarages; ++i)
    {
        GarageDef& g = c.g[i];
        g = GarageDef{};
        sprintf_s(key, "garage%d", i + 1);
        get(key, DefaultGarage(i), buf, sizeof(buf));
        diym::Garage pg;
        const int r = diym::ParseGarage(buf, pg, err, sizeof(err));
        if (r == 2) say("config: [garage] %s = \"%s\" refused - %s (x, y, z, heading [, label])\n", key, buf, err);
        if (r != 0) continue;
        sprintf_s(key, "garage%d_bays", i + 1);
        get(key, "3", buf, sizeof(buf));
        int n = atoi(buf);
        if (n < 1) n = 1;
        if (n > kMaxBays) { say("config: [garage] %s = %d - at most %d bays\n", key, n, kMaxBays); n = kMaxBays; }
        g.on = true;
        g.pos[0] = pg.pos[0]; g.pos[1] = pg.pos[1]; g.pos[2] = pg.pos[2];
        g.heading = pg.heading;
        if (pg.label[0]) strcpy_s(g.label, pg.label); else sprintf_s(g.label, "Garage %d", i + 1);
        g.bays = n;
    }
    int ng = 0, nb = 0;
    for (const auto& g : c.g) if (g.on) { ++ng; nb += g.bays; }
    say("config: garage enable=%d garages=%d bays=%d spacing=%.1f bay_radius=%.2f keep_wrecked=%d file=%s\n", c.enable, ng, nb,
        c.spacing, c.bayR, c.keepWrecked, c.file);
}

// Any two bays (of all garages), or a bay and one of `others` (the [sites] stands), closer than minSep?
// Returns the flat bay index (g * kMaxBays + b) of the first such bay, or -1.
inline int Crowded(const Config& c, const sitem::Stand* others, int nOthers, float minSep)
{
    float p[kMaxTotal][3]; bool on[kMaxTotal] = {};
    for (int g = 0; g < kMaxGarages; ++g)
        for (int b = 0; b < kMaxBays; ++b)
            if (c.g[g].on && b < c.g[g].bays) { BayPos(c.g[g], b, c.spacing, p[g * kMaxBays + b]); on[g * kMaxBays + b] = true; }
    for (int i = 0; i < kMaxTotal; ++i)
    {
        if (!on[i]) continue;
        for (int j = i + 1; j < kMaxTotal; ++j)
            if (on[j] && std::hypot(p[i][0] - p[j][0], p[i][2] - p[j][2]) < minSep) return i;
        for (int k = 0; k < nOthers; ++k)
            if (others[k].on && std::hypot(p[i][0] - others[k].pos[0], p[i][2] - others[k].pos[2]) < minSep) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------
//  The records and their file
// ---------------------------------------------------------------------------------------------
struct Rec { bool on; char model[48]; int colour; };
struct Store { Rec r[kMaxTotal]; };

inline int Flat(int g, int b) { return g * kMaxBays + b; }

// One line "bayG.B = MODEL [, COLOUR]" -> 0 = a record, 1 = not a record line (blank / comment), 2 = malformed
inline int ParseLine(const char* line, int& flat, Rec& rec)
{
    flat = -1; rec = Rec{};
    const char* s = line ? line : "";
    while (*s == ' ' || *s == '\t') ++s;
    if (!*s || *s == ';' || *s == '#' || *s == '\r' || *s == '\n' || *s == '[') return 1;
    if (_strnicmp(s, "bay", 3) != 0) return 2;
    s += 3;
    if (*s < '0' || *s > '9') return 2;                                   // "bay1.2", not "bay 1.2"
    char* e = nullptr;
    const long g = strtol(s, &e, 10);
    if (e == s || *e != '.') return 2;
    s = e + 1;
    if (*s < '0' || *s > '9') return 2;
    const long b = strtol(s, &e, 10);
    if (e == s) return 2;
    s = e;
    if (g < 1 || g > kMaxGarages || b < 1 || b > kMaxBays) return 2;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s != '=') return 2;
    ++s;
    while (*s == ' ' || *s == '\t') ++s;
    const char* m = s;
    while (*s && *s != ',' && *s != '\r' && *s != '\n' && *s != ' ' && *s != '\t') ++s;
    const size_t len = static_cast<size_t>(s - m);
    if (len == 0) { flat = Flat(g - 1, b - 1); return 0; }                // "bay1.1 =" : an empty bay (rec.on false)
    if (len >= sizeof(rec.model)) return 2;
    memcpy(rec.model, m, len); rec.model[len] = 0;
    if (!NameOk(rec.model)) return 2;
    while (*s == ' ' || *s == '\t') ++s;
    rec.colour = -1;
    if (*s == ',')
    {
        ++s;
        char cb[24] = {};
        size_t k = 0;
        while (*s && *s != '\r' && *s != '\n' && *s != ';' && k < sizeof(cb) - 1) cb[k++] = *s++;
        const int ci = ColourIndex(cb);
        if (ci == -2) return 2;
        rec.colour = ci;
    }
    else if (*s && *s != ';' && *s != '#' && *s != '\r' && *s != '\n') return 2;   // more after the name than a colour
    rec.on = true;
    flat = Flat(g - 1, b - 1);
    return 0;
}

// The whole file -> the store. Returns the number of records; *bad = malformed lines (ignored).
inline int ParseStore(const char* text, Store& st, int* bad)
{
    st = Store{};
    int n = 0, nb = 0;
    const char* s = text ? text : "";
    char line[256];
    while (*s)
    {
        size_t k = 0;
        while (*s && *s != '\n') { if (k < sizeof(line) - 1) line[k++] = *s; ++s; }
        if (*s == '\n') ++s;
        line[k] = 0;
        int flat; Rec r;
        const int res = ParseLine(line, flat, r);
        if (res == 2) ++nb;
        else if (res == 0) st.r[flat] = r;                              // a later line for the same bay wins
    }
    for (const Rec& r : st.r) n += r.on ? 1 : 0;
    if (bad) *bad = nb;
    return n;
}

// The store -> the file's text (CRLF). Returns the length, or -1 when cap is too small.
inline int FormatStore(const Store& st, const Config& c, char* out, size_t cap)
{
    size_t n = 0;
    auto put = [&](const char* fmt, auto... a) {
        if (n >= cap) return;
        const int w = _snprintf_s(out + n, cap - n, _TRUNCATE, fmt, a...);
        n = w < 0 ? cap : n + static_cast<size_t>(w);
    };
    put("; %s - the cars in your LegoCity Expanded garages, written by lcudrive.dll ([garage] in lcudrive.ini).\r\n", c.file);
    put("; bayG.B = the vehicle's name, its colour. Edit only with the game closed; delete a line to empty that bay.\r\n");
    for (int g = 0; g < kMaxGarages; ++g)
        for (int b = 0; b < kMaxBays; ++b)
        {
            const Rec& r = st.r[Flat(g, b)];
            if (!r.on) continue;
            put("bay%d.%d = %s, %s", g + 1, b + 1, r.model, ColourName(r.colour));
            if (c.g[g].on && b < c.g[g].bays) put("    ; %s, bay %d\r\n", c.g[g].label, b + 1);
            else put("    ; (no such bay in lcudrive.ini now - kept)\r\n");
        }
    if (n >= cap) { if (cap) out[0] = 0; return -1; }
    return static_cast<int>(n);
}

// ---------------------------------------------------------------------------------------------
//  The decisions
// ---------------------------------------------------------------------------------------------
// May this vehicle go into a garage? (why = the reason when not). vehClass: veh+0x340 (1 car, 2 bike,
// 3 boat, 4 aircraft, 5 static, 6 hover) [P]. Trains are cars to the engine; their carriages are not cars
// a bay can hold.
inline bool Storable(const char* name, int vehClass, bool wrecked, bool mission, const char** why)
{
    const char* w = nullptr;
    if (mission) w = "a story mission runs";
    else if (vehClass != 1 && vehClass != 2) w = "only cars and motorbikes fit in a garage";
    else if (!NameOk(name)) w = "its name cannot be read";
    else if (_strnicmp(name, "TRAINS_", 7) == 0) w = "a train does not fit in a garage";
    else if (wrecked) w = "it is wrecked";
    if (why) *why = w;
    return w == nullptr;
}

// The nearest bay whose point is within r of p (flat index), or -1.
inline int BayAt(const Config& c, const float p[3], float r)
{
    int best = -1; float bd = r;
    for (int g = 0; g < kMaxGarages; ++g)
        for (int b = 0; b < kMaxBays && c.g[g].on && b < c.g[g].bays; ++b)
        {
            float q[3]; BayPos(c.g[g], b, c.spacing, q);
            const float d = std::hypot(p[0] - q[0], p[2] - q[2]);
            if (d <= bd && std::fabs(p[1] - q[1]) < 3.0f) { bd = d; best = Flat(g, b); }
        }
    return best;
}

// What one bay looks like right now, for Decide.
struct BayView
{
    bool rec;          // it has a record
    int  state;        // its slot's sitem state
    bool haveVeh;      // its slot holds a vehicle (anywhere)
    bool vehOnBay;     // ... and that vehicle stands within bayR of the bay
    bool vehIsCar;     // ... and that vehicle IS the car being parked now
};

enum Act : int { kNoBay = 0, kOwn, kTake, kBusy };
inline const char* ActName(int a)
{
    static const char* n[] = { "not in a bay", "its own bay", "stored", "the bay is taken" };
    return a >= 0 && a <= kBusy ? n[a] : "?";
}

// A car just left in bay `target` (flat; -1 = in no bay). from = the bay whose car it is (-1 = none).
//   kOwn   it is the target bay's own car: sites_model.h parks it again, nothing to write
//   kTake  the bay takes it: a new record (replacing one whose car is not there), and if it was
//          another bay's car that bay is emptied (the record moves)
//   kBusy  the bay's own car stands there, or is being spawned: nothing happens
inline int Decide(int target, int from, const BayView& t)
{
    if (target < 0) return kNoBay;
    if (from == target || t.vehIsCar) return kOwn;
    if (t.state == sitem::kSpawning) return kBusy;
    if (t.rec && t.haveVeh && t.vehOnBay) return kBusy;
    return kTake;
}

// After a bay's car changed state: should its record be dropped? (keep_wrecked = 0 and it was wrecked)
inline bool DropOnWreck(const Config& c, int before, int after) { return !c.keepWrecked && before != sitem::kWreck && after == sitem::kWreck; }

// The [sites] stand a record makes in bay b of garage g.
inline sitem::Stand StandOf(const Config& c, int g, int b, const Rec& r)
{
    sitem::Stand s{};
    if (!r.on || g < 0 || g >= kMaxGarages || !c.g[g].on || b < 0 || b >= c.g[g].bays) return s;
    s.on = true;
    strcpy_s(s.model, r.model);
    s.kind = sitem::kCar;
    BayPos(c.g[g], b, c.spacing, s.pos);
    s.heading = c.g[g].heading;
    _snprintf_s(s.label, sizeof(s.label), _TRUNCATE, "%s %d", c.g[g].label, b + 1);
    s.quiet = false;
    return s;
}

} // namespace garm
