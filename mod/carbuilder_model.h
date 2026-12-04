// =============================================================================================
//  carbuilder_model.h - [carbuilder1] the in-game car builder's decisions, pure (Notes 92; harness
//  test\carbuilder_harness.cpp). No engine call here: carbuilder.h does those.
//
//  A DESIGN is one option per slot (Front, Cab, Rear, Roof, Sides: carbuilder_table.h, generated from
//  World\carbuilder\modules.py) + Paint (0 = keep the car's own, 1..27 the game's colours) + Tune + Drive.
//  Its MASK is the builder vehicle's model layers to draw (bit k = layer k of SmallCars_CraterBLD's .ghg).
//  The engine rewrites the live mask from the car's damage stage every draw; FinalMask keeps the design's
//  layers that the stage still allows (the stage is read from the engine's own write, the .cd's stage masks).
//  The EDITOR: rows = the 5 slots + Paint + Tune + Drive; Up / Down picks a row, Left / Right the value.
//  Stats: the Crater's numbers x the Tune, + what the modules add (carbuilder_table.h), range-clamped as
//  World\diycars\diycars.py LIMITS.
//  Records (lcubuilds.txt): `workshop = 1,1,1,1,1,1,1,0   ; names` and `bay<g>.<b> = ...` (garage bays):
//  front,cab,rear,roof,sides,tune,drive (1-based), paint (0 = the car's own, 1..27).
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "carbuilder_table.h"

namespace cbm {

enum : int { kRows = cbt::kSlots + 3, kRowPaint = cbt::kSlots, kRowTune = cbt::kSlots + 1, kRowDrive = cbt::kSlots + 2,
             kColours = 27, kMaxRecs = 1 + 24 };          // the workshop + 4 garages x 6 bays (garm::kMaxTotal)

struct Design
{
    int8_t opt[cbt::kSlots];
    int8_t paint;        // 0 = the car's own colour, 1..27 = colour index + 1
    int8_t tune;
    int8_t drive;        // 0 front, 1 rear, 2 4x4
};

inline Design Default()
{
    Design d{};
    for (int i = 0; i < cbt::kSlots; ++i) d.opt[i] = static_cast<int8_t>(cbt::kDefault[i]);
    d.paint = 0; d.tune = 0; d.drive = 0;
    return d;
}

inline bool Valid(const Design& d)
{
    for (int i = 0; i < cbt::kSlots; ++i) if (d.opt[i] < 0 || d.opt[i] >= cbt::kSlot[i].n) return false;
    return d.paint >= 0 && d.paint <= kColours && d.tune >= 0 && d.tune < cbt::kTunes && d.drive >= 0 && d.drive < cbt::kDrives;
}

inline bool Same(const Design& a, const Design& b) { return std::memcmp(&a, &b, sizeof(Design)) == 0; }

inline uint64_t Mask(const Design& d)
{
    uint64_t m = cbt::kAlways;
    for (int i = 0; i < cbt::kSlots; ++i) m |= cbt::kSlot[i].opt[d.opt[i]].mask;
    return m;
}

// the damage stage from the engine's own write (the .cd's stage masks: roof bit = intact, cab bit = stage 4,
// a nose bit = stage 3, else bare); 0 = not one of ours (a mask we don't know: leave it alone)
inline int StageOf(uint64_t engine)
{
    for (int s = 5; s >= 1; --s) if (engine == cbt::kStage[s]) return s;
    return 0;
}

// what to draw: the design's layers the stage still allows. stage 0 = unknown -> the engine's mask stays.
inline uint64_t FinalMask(uint64_t design, uint64_t engine)
{
    switch (StageOf(engine))
    {
    case 5: return design;
    case 4: return (design & cbt::kKeep4) | cbt::kAlways;
    case 3: return (design & cbt::kKeep3) | cbt::kAlways;
    case 2: case 1: return cbt::kBare;
    default: return engine;
    }
}

// ---- stats ------------------------------------------------------------------------------------
struct Stats { float mass, top, power, steer, gripF, gripR; int drive; };

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

inline Stats StatsOf(const Design& d)
{
    const cbt::Tune& t = cbt::kTune[d.tune];
    float mass = cbt::kBase.mass * t.mass, top = cbt::kBase.top * t.top, power = cbt::kBase.power * t.power;
    float gR = cbt::kBase.grip * t.grip;
    const uint64_t m = Mask(d);
    for (int k = 0; k < cbt::kLayers; ++k)
        if ((m >> k) & 1) { mass += cbt::kLayer[k].mass; top += cbt::kLayer[k].top; power += cbt::kLayer[k].power; gR += cbt::kLayer[k].gripRear; }
    Stats s;
    s.mass = Clamp(mass, 50.0f, 3000.0f);
    s.top = Clamp(top, 2.0f, 30.0f);
    s.power = Clamp(power * (cbt::kBase.mass / s.mass), 2.0f, 400.0f);   // the mass is not written (run time): the weight shows as power per mass
    s.steer = Clamp(cbt::kBase.steer * t.steer, 10.0f, 70.0f);
    s.gripF = Clamp(cbt::kBase.grip * t.grip, 0.05f, 1.0f);
    s.gripR = Clamp(gR, 0.05f, 1.0f);
    s.drive = d.drive;
    return s;
}

// ---- the editor ----------------------------------------------------------------------------------
struct Input { bool up, down, left, right; };         // edges (pressed this tick)

inline int RowCount(int row)
{
    if (row < cbt::kSlots) return cbt::kSlot[row].n;
    if (row == kRowPaint) return kColours + 1;
    if (row == kRowTune) return cbt::kTunes;
    return cbt::kDrives;
}

inline int8_t& Field(Design& d, int row)
{
    if (row < cbt::kSlots) return d.opt[row];
    if (row == kRowPaint) return d.paint;
    if (row == kRowTune) return d.tune;
    return d.drive;
}

// returns: 0 nothing, 1 the row moved, 2 the design changed (`row` is the editor's own state)
inline int Step(Design& d, int& row, const Input& in)
{
    if (row < 0 || row >= kRows) row = 0;
    if (in.up && !in.down) { row = (row + kRows - 1) % kRows; return 1; }
    if (in.down && !in.up) { row = (row + 1) % kRows; return 1; }
    const int n = RowCount(row);
    int8_t& f = Field(d, row);
    if (in.right && !in.left) { f = static_cast<int8_t>((f + 1) % n); return 2; }
    if (in.left && !in.right) { f = static_cast<int8_t>((f + n - 1) % n); return 2; }
    return 0;
}

// the one-line readout (the game's area-name text): "Builder - Front: Truck nose (2/4)"
inline void RowText(const Design& d, int row, const char* (*colourName)(int), char* out, size_t cap)
{
    const int n = RowCount(row);
    const int v = row < cbt::kSlots ? d.opt[row] : row == kRowPaint ? d.paint : row == kRowTune ? d.tune : d.drive;
    const char* name = "?"; const char* title = "?";
    if (row < cbt::kSlots) { title = cbt::kSlot[row].name; name = cbt::kSlot[row].opt[v].name; }
    else if (row == kRowPaint) { title = "Paint"; name = v == 0 ? "the car's own" : colourName(v - 1); }
    else if (row == kRowTune) { title = "Tune"; name = cbt::kTune[v].name; }
    else { title = "Drive"; name = cbt::kDrive[v]; }
    _snprintf_s(out, cap, _TRUNCATE, "Builder %d/%d - %s: %s (%d/%d)", row + 1, kRows, title, name, v + 1, n);
}

// ---- records --------------------------------------------------------------------------------------
struct Rec { bool on; char key[16]; Design d; };      // key "workshop" or "bay<g>.<b>"
struct Store { Rec r[kMaxRecs]; };

inline int KeyIndex(const char* key)                  // 0 workshop, 1 + (g-1)*6 + (b-1) for bay<g>.<b>
{
    if (_stricmp(key, "workshop") == 0) return 0;
    int g = 0, b = 0; char tail = 0;
    if (_strnicmp(key, "bay", 3) == 0 && sscanf_s(key + 3, "%d.%d%c", &g, &b, &tail, 1) == 2 && g >= 1 && g <= 4 && b >= 1 && b <= 6)
        return 1 + (g - 1) * 6 + (b - 1);
    return -1;
}

inline void KeyOf(int i, char* out, size_t cap)
{
    if (i == 0) _snprintf_s(out, cap, _TRUNCATE, "workshop");
    else _snprintf_s(out, cap, _TRUNCATE, "bay%d.%d", (i - 1) / 6 + 1, (i - 1) % 6 + 1);
}

// "1,2,3,1,2,1,2,20" -> design; false on any bad field (the line is ignored)
inline bool ParseDesign(const char* s, Design& d)
{
    int v[8]; int n = 0;
    const char* p = s;
    while (n < 8)
    {
        while (*p == ' ' || *p == '\t') ++p;
        char* e = nullptr;
        const long x = std::strtol(p, &e, 10);
        if (e == p) return false;
        v[n++] = static_cast<int>(x);
        p = e;
        while (*p == ' ' || *p == '\t') ++p;
        if (n < 8) { if (*p != ',') return false; ++p; }
    }
    while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
    if (*p && *p != ';' && *p != '\n') return false;
    Design t{};
    for (int i = 0; i < cbt::kSlots; ++i) t.opt[i] = static_cast<int8_t>(v[i] - 1);
    t.tune = static_cast<int8_t>(v[5] - 1); t.drive = static_cast<int8_t>(v[6] - 1); t.paint = static_cast<int8_t>(v[7]);
    if (v[7] < 0 || v[7] > kColours || !Valid(t)) return false;
    d = t;
    return true;
}

// the whole file text -> store; returns records read, *bad = lines not understood (comments / blanks are fine)
inline int ParseStore(const char* text, Store& st, int* bad)
{
    st = Store{};
    int n = 0, b = 0;
    const char* p = text;
    while (*p)
    {
        const char* e = std::strchr(p, '\n');
        const size_t len = e ? static_cast<size_t>(e - p) : std::strlen(p);
        char line[256];
        const size_t m = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
        std::memcpy(line, p, m); line[m] = 0;
        p = e ? e + 1 : p + len;
        char* q = line;
        while (*q == ' ' || *q == '\t') ++q;
        if (!*q || *q == ';' || *q == '#' || *q == '\r' || *q == '[') continue;
        char* eq = std::strchr(q, '=');
        if (!eq) { ++b; continue; }
        *eq = 0;
        char key[32]; size_t k = 0;
        for (char* c = q; *c && k < sizeof(key) - 1; ++c) if (*c != ' ' && *c != '\t') key[k++] = *c;
        key[k] = 0;
        const int i = KeyIndex(key);
        Design d;
        if (i < 0 || !ParseDesign(eq + 1, d)) { ++b; continue; }
        st.r[i].on = true; KeyOf(i, st.r[i].key, sizeof(st.r[i].key)); st.r[i].d = d;
        ++n;
    }
    if (bad) *bad = b;
    return n;
}

inline int FormatStore(const Store& st, const char* (*colourName)(int), char* out, size_t cap)
{
    int w = _snprintf_s(out, cap, _TRUNCATE,
        "; lcubuilds.txt - the car builder's designs (lcudrive [carbuilder], Notes 92). Edit with the game closed.\r\n"
        "; key = front,cab,rear,roof,sides,tune,drive (1-based), paint (0 = the car's own, 1..27)\r\n"
        "; workshop = the car at the builder spot; bay<garage>.<bay> = a builder car kept in a garage bay\r\n");
    if (w < 0) return -1;
    for (int i = 0; i < kMaxRecs; ++i)
    {
        if (!st.r[i].on) continue;
        const Design& d = st.r[i].d;
        char key[16]; KeyOf(i, key, sizeof(key));
        const int r = _snprintf_s(out + w, cap - w, _TRUNCATE, "%-9s = %d,%d,%d,%d,%d,%d,%d,%d   ; %s / %s / %s / %s / %s, %s, %s, %s\r\n", key,
                                  d.opt[0] + 1, d.opt[1] + 1, d.opt[2] + 1, d.opt[3] + 1, d.opt[4] + 1, d.tune + 1, d.drive + 1, d.paint,
                                  cbt::kSlot[0].opt[d.opt[0]].name, cbt::kSlot[1].opt[d.opt[1]].name, cbt::kSlot[2].opt[d.opt[2]].name,
                                  cbt::kSlot[3].opt[d.opt[3]].name, cbt::kSlot[4].opt[d.opt[4]].name, cbt::kTune[d.tune].name,
                                  cbt::kDrive[d.drive], d.paint ? colourName(d.paint - 1) : "own paint");
        if (r < 0) return -1;
        w += r;
    }
    return w;
}

// ---- config -------------------------------------------------------------------------------------
struct Config
{
    bool  enable = true;
    char  file[64] = "lcubuilds.txt";
    float workshop[3] = { -167.25f, 3.35f, -245.25f };   // the builder car's stand: the DIY row's 2nd place (Notes 71 section 9)
    float radius = 6.0f;          // edit only within this of the workshop (u); 0 = anywhere
    float still = 0.6f;           // u/s: stopped enough to edit
    float seconds = 2.5f;         // the readout's time on screen after a press
    bool  keyboard = true;        // the arrow keys edit too (the keyboard player)
};

template <class GetS, class LogF>
inline void Load(Config& c, GetS gets, LogF logf)
{
    Config d;
    char buf[128];
    gets("enable", "1", buf, sizeof(buf)); c.enable = std::atoi(buf) != 0;
    gets("file", d.file, buf, sizeof(buf));
    bool plain = buf[0] != 0;
    for (const char* p = buf; *p; ++p) if (*p == '\\' || *p == '/' || *p == ':' || (p[0] == '.' && p[1] == '.')) plain = false;
    if (plain && std::strlen(buf) < sizeof(c.file)) strcpy_s(c.file, buf);
    else { strcpy_s(c.file, d.file); logf(">>> carbuilder: [carbuilder] file must be a plain file name - using %s\n", d.file); }
    gets("workshop", "-167.25, 3.35, -245.25", buf, sizeof(buf));
    float x, y, z;
    if (sscanf_s(buf, "%f , %f , %f", &x, &y, &z) == 3) { c.workshop[0] = x; c.workshop[1] = y; c.workshop[2] = z; }
    else { std::memcpy(c.workshop, d.workshop, sizeof(c.workshop)); logf(">>> carbuilder: [carbuilder] workshop is not x, y, z - using the default\n"); }
    gets("radius", "6", buf, sizeof(buf)); c.radius = Clamp(static_cast<float>(std::atof(buf)), 0.0f, 100.0f);
    gets("still", "0.6", buf, sizeof(buf)); c.still = Clamp(static_cast<float>(std::atof(buf)), 0.05f, 5.0f);
    gets("seconds", "2.5", buf, sizeof(buf)); c.seconds = Clamp(static_cast<float>(std::atof(buf)), 0.5f, 10.0f);
    gets("keyboard", "1", buf, sizeof(buf)); c.keyboard = std::atoi(buf) != 0;
}

inline bool InWorkshop(const Config& c, const float p[3])
{
    if (c.radius <= 0.0f) return true;
    const float dx = p[0] - c.workshop[0], dy = p[1] - c.workshop[1], dz = p[2] - c.workshop[2];
    return dx * dx + dz * dz <= c.radius * c.radius && dy * dy < 9.0f;
}

} // namespace cbm
