// =============================================================================================
//  offroad_model.h - [offroad1] loose ground: off-road vehicles keep their grip (Notes 116).
//
//  What the game does (measured 2026-12-02, Notes 116):
//    * every wheel's ray hit carries the collision face's Dyno material id; the suspension
//      0x1404DAB30 stores it at wheel+0x1C0 (0x1404DB020; +0x1C4 = TerrainType, +0x1C8 = TerrainExtra);
//    * 0x1404AF510 builds a 24-slot table per vehicle at veh+0x3E0: slot = Dyno material id
//      (0x141CAE940, 21 named entries), value = the vehicle surface entry whose material matches,
//      else the FIRST entry (Tarmac). entry+0x10 -> the surface descriptor (0x141158B80, stride
//      0xE8, filled by 0x140BE25A0); descriptor+0x28 = the grip factor;
//    * the factors: Tarmac 1.0 (and so every material without its own descriptor: Plastic, Stone,
//      Earth, Metal, Brick ...), Grass (8) 0.5, Sand (17) 0.25, Dirt (18) 0.75, Mud (19) 0.75,
//      Railway Tracks (20) 0.75, Ice (2) 0.05;
//    * model.h multiplies its tyre friction by that factor (clamped 0.3 .. 1.2), as the stock tyre
//      does, for every car alike. The mod's snow is Sand (summit TUP), its rock Plastic (0).
//
//  offroad1 gives back a share of the grip a LOOSE surface (default Grass, Sand, Dirt, Mud) takes
//  away: a large share for the off-road vehicles (by model name), a small one for every other car,
//  and off-road vehicles lose less grip once a tyre slides there. Firm ground (factor 1.0) is never
//  touched, so tarmac driving is unchanged to the bit. No engine access; LoadIni uses config.h's
//  IniF / IniI / IniS and the host's Log (both always come before model.h, which includes this).
// =============================================================================================
#pragma once

#define OFFROAD1 1                       // lets a harness tell a merged model.h from an older one

namespace offr {

static const int kSlots = 24;            // veh+0x3E0 .. +0x4A0 (0x1404AF900: cmp ebx, 0x18)
static const int kNameCap = 512;

// The Dyno material table's names, index = the id at wheel+0x1C0 (0x140AC6220, read 2026-12-02)
static const char* const kMatName[21] = {
    "Plastic", "Heavy LEGO", "Ice", "Rag Doll", "Earth", "Stone", "Marble", "Metal", "Grass", "Feather",
    "Light Plastic", "Brick", "Sandbag", "Rubber", "Vehicle", "Helium", "Tarmac", "Sand", "Dirt", "Mud", "Railway Tracks" };
static inline const char* MatName(int id) { return (id >= 0 && id < 21) ? kMatName[id] : "?"; }

struct Params
{
    int   enable            = 1;
    float offroad_grip      = 0.75f;     // share of the lost grip given back to an off-road vehicle (0 = as before, 1 = tarmac grip)
    float road_grip         = 0.25f;     // the same for every other car
    float offroad_breakaway = 0.5f;      // off-road vehicles on loose ground: x the grip a sliding tyre loses ([feel] breakaway)
    uint32_t surfaces       = (1u << 8) | (1u << 17) | (1u << 18) | (1u << 19);   // loose ground: Grass, Sand, Dirt, Mud
    int   log               = 1;         // a log line when the player's front-left tyre moves on / off loose ground
    char  vehicles[kNameCap] = "SUV_, 2016_SUV_, CHANS_IRONBACK, POLICE_BASTION, FARM_, SPACE_LERV";
    char  add[kNameCap]      = "";        // more name prefixes, on top of `vehicles`
};

// Published by index swap: the hotkey thread fills the spare copy, the game thread reads Cur().
static Params g_buf[2];
static volatile long g_idx = 0;
static inline const Params& Cur() { return g_buf[g_idx & 1]; }

static inline char Up(char ch) { return (ch >= 'a' && ch <= 'z') ? static_cast<char>(ch - 32) : ch; }

// Does `name` start with one of the comma / space separated prefixes in `list`? (case-insensitive)
static bool MatchList(const char* list, const char* name)
{
    if (!list || !name || !*name) return false;
    const char* p = list;
    while (*p)
    {
        while (*p == ',' || *p == ' ' || *p == '\t') ++p;
        const char* tok = p;
        while (*p && *p != ',' && *p != ' ' && *p != '\t') ++p;
        const size_t n = static_cast<size_t>(p - tok);
        if (n == 0) continue;
        size_t k = 0;
        while (k < n && name[k] && Up(name[k]) == Up(tok[k])) ++k;
        if (k == n) return true;
    }
    return false;
}

static inline bool IsOffroad(const Params& P, const char* modelName)
{
    return P.enable && (MatchList(P.vehicles, modelName) || MatchList(P.add, modelName));
}

static inline bool IsLoose(const Params& P, float g, int sid)
{
    return P.enable && sid >= 0 && sid < 32 && ((P.surfaces >> sid) & 1u) && g > 0.0f && g < 1.0f;
}

// The surface factor the tyre uses: the stock one, with `keep` of what it takes away given back.
static inline float SurfaceGrip(const Params& P, float g, int sid, bool offroad)
{
    if (!IsLoose(P, g, sid)) return g;
    const float k = offroad ? P.offroad_grip : P.road_grip;
    const float kc = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
    return g + (1.0f - g) * kc;
}

// x the breakaway drop (model.h slideRatio): 1 except for an off-road vehicle on loose ground
static inline float BreakawayK(const Params& P, bool loose, bool offroad)
{
    if (!loose || !offroad) return 1.0f;
    const float k = P.offroad_breakaway;
    return k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
}

// "8, 17, 18, 19" -> bit mask (ids 0..31); empty / unparsable -> `def`
static uint32_t ParseMask(const char* s, uint32_t def)
{
    uint32_t m = 0; bool any = false;
    for (const char* p = s; p && *p; )
    {
        while (*p == ',' || *p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p < '0' || *p > '9') return def;
        int v = 0;
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); if (v > 1000) return def; ++p; }
        if (v < 32) { m |= 1u << v; any = true; }
    }
    return any ? m : (s && *s ? def : 0u);
}

static inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static void Describe(const Params& P, char* out, int cap)
{
    char surf[160] = {}; int n = 0;
    for (int i = 0; i < 21; ++i)
        if ((P.surfaces >> i) & 1u)
            n += _snprintf_s(surf + n, sizeof(surf) - n, _TRUNCATE, "%s%s", n ? "/" : "", kMatName[i]);
    _snprintf_s(out, cap, _TRUNCATE, "[offroad1] loose ground (%s): %s; off-road vehicles keep %.0f %% of the lost grip, "
                "other cars %.0f %%, off-road breakaway x%.2f; vehicles: %s%s%s",
                surf[0] ? surf : "none", P.enable ? "on" : "OFF ([offroad] enable = 0)", 100.0f * Clamp01(P.offroad_grip),
                100.0f * Clamp01(P.road_grip), BreakawayK(P, true, true), P.vehicles, P.add[0] ? ", " : "", P.add);
}

// The ini, into the spare copy, then published. Hotkey thread (startup / Ctrl+Alt+R).
static void LoadIni(const char* path)
{
    const Params d;
    Params& n = g_buf[(g_idx + 1) & 1];
    n = d;
    n.enable            = IniI(path, "offroad", "enable", d.enable) != 0 ? 1 : 0;
    n.offroad_grip      = Clamp01(IniF(path, "offroad", "offroad_grip", d.offroad_grip));
    n.road_grip         = Clamp01(IniF(path, "offroad", "road_grip", d.road_grip));
    n.offroad_breakaway = Clamp01(IniF(path, "offroad", "offroad_breakaway", d.offroad_breakaway));
    n.log               = IniI(path, "offroad", "log", d.log) != 0 ? 1 : 0;
    char buf[kNameCap];
    IniS(path, "offroad", "surfaces", "", buf, sizeof(buf));
    n.surfaces = buf[0] ? ParseMask(buf, d.surfaces) : d.surfaces;
    IniS(path, "offroad", "vehicles", d.vehicles, n.vehicles, sizeof(n.vehicles));
    if (!n.vehicles[0]) strcpy_s(n.vehicles, d.vehicles);
    IniS(path, "offroad", "add", "", n.add, sizeof(n.add));
    InterlockedExchange(&g_idx, (g_idx + 1) & 1);
    char line[900];
    Describe(Cur(), line, sizeof(line));
    Log("%s\n", line);
}

} // namespace offr
