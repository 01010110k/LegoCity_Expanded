// =============================================================================================
//  avoidpool.h - [traffix1 2026-12-02] the game's AI avoidance table has 64 places; traffic keeps its share
//  (Notes 115).
//
//  WHAT THE ENGINE DOES [P, LEGOLCUR_DX11.exe 1.0]:
//    * MechAIAvoidanceSystem `*0x1417EC780` keeps every "avoidable actor" in ONE inline pool at +0xD8:
//      64 entries of 0x48 bytes (kind word +0x10: 0 vehicle, 1 character, 2 other, 3 free), the live count
//      at pool+0x1200. Add 0x14078C8F0 returns -1 when the count is 64 (`cmp [rcx+0x1200], 0x40` at
//      0x14078C917): nothing is queued, nothing is evicted.
//    * Every vehicle registers from MechVehicle vslot 2 (0x1406C48D0 -> 0x14078D910, kind 0, radius 4) into its
//      user data +0x188, retried each update while it has none; every character once, in MechCharacter's ctor
//      (0x1406663F0 -> 0x14078D8E0, kind 1, radius 2.5); the slot goes back only when the object goes.
//    * A traffic car's ActorStopConstraint (ctor 0x14072D000) is built only when its own vehicle has a slot
//      (`js` at 0x140753897 on user data +0x188); its evaluation 0x14072D4F0 returns "no stop" at once when the
//      index is negative (0x14072D62B), and the obstacles it brakes for are the pool's neighbours of its own entry
//      (0x14078E8B0) - the players, their cars, the other traffic. So with the table full a NEW traffic car
//      neither stops for anything nor is seen by the others, and a player's new car is invisible to traffic.
//  The mod spawns / turns many characters and vehicles that all take places in that table (stands, spots,
//  animals, the fleet, roadblocks, life's scenes, the ragdoll's thrown pedestrians, ...). Traffic churns the
//  most, so it is the one that ends up without a place.
//
//  WHAT THIS DOES:
//    1. Room(): the mod's own spawners (spawn_turn.h spt::Mine), life's scene casts and the ragdoll's krawlie ->
//       character turns are held back while fewer than [traffic] avoid_reserve places are free, or while a game
//       vehicle was refused a place in the last 3 s. The game's traffic, players, missions and wanted mode are
//       never held back. Fail-open: an unreadable table = room.
//    2. Two CallPatches count refused registrations (the vehicle one 0x1406C48EE, the character one 0x1406663F0):
//       the original runs unchanged, its answer is only looked at.
//    3. A census line a minute ("    avoid: ..."), and "!!! avoid:" the first time the table is full.
//  [traffic] avoid_guard = 0 -> 1 and 3 only (the census still runs). Pause / Ctrl+Alt+U: Uninstall.
//  [avoid128 2026-12-03] the dinput8 proxy can enlarge the table to 128 places before the game builds it
//  (proxy\avoidslots.h, [traffic] avoid_places, Notes 115 section 7): the pool's count then lives at pool+0x2400.
//  The layout is read from the add's own code (0x14078C917), so census, guard and reserve follow either size.
//  Needs (before it): Log, g_base, PtrOk, hooks.h (CallPatch / ApplyPatch / RemovePatch).
// =============================================================================================
#pragma once
#include <cstdint>

namespace avp {

static const uintptr_t RVA_SYS = 0x17EC780;            // MechAIAvoidanceSystem* (sys_systems.tsv, 0x5DC0 bytes)
static const uintptr_t POOL = 0xD8, ENTRY = 0x48, KIND = 0x10;
static uintptr_t COUNT = 0x1200;                       // pool-relative; 0x2400 when the proxy enlarged the table
static int       CAP = 64;                             // 64 stock, 128 enlarged (read from the code at Install)
static const uintptr_t SITE_VEH = 0x6C48EE, FN_ADD_VEH = 0x78D910;     // MechVehicle vslot 2's add (kind 0)
static const uintptr_t SITE_CHAR = 0x6663F0, FN_ADD_CHAR = 0x78D8E0;   // MechCharacter ctor's add (kind 1)

// the add's capacity check, stock or as the proxy enlarged it (avoidslots.h)
static const uintptr_t SIG_FULL = 0x78C917, SIG_INC = 0x78C9CE;
static const uint8_t kFullStock[8] = { 0x83, 0xB9, 0x00, 0x12, 0x00, 0x00, 0x40, 0x0F };   // cmp dword [rcx+0x1200], 0x40 ; jae
static const uint8_t kFull128[8]   = { 0x83, 0xB9, 0x00, 0x24, 0x00, 0x00, 0x7F, 0x0F };   // cmp dword [rcx+0x2400], 0x7F ; ja
static const uint8_t kIncStock[6]  = { 0xFF, 0x83, 0x00, 0x12, 0x00, 0x00 };               // inc dword [rbx+0x1200]
static const uint8_t kInc128[6]    = { 0xFF, 0x83, 0x00, 0x24, 0x00, 0x00 };               // inc dword [rbx+0x2400]

// the code the layout above was read from: checked before anything is read or patched [P]
static const struct { uintptr_t rva; uint8_t n; uint8_t b[8]; } kSig[] = {
    { 0x78D921, 7, { 0x48, 0x81, 0xC1, 0xD8, 0x00, 0x00, 0x00 } },          // add rcx, 0xD8 (vehicle add: the pool)
    { 0x78D928, 8, { 0xC7, 0x44, 0x24, 0x30, 0x00, 0x00, 0x00, 0x00 } },    // kind 0
    { 0x78D8F1, 7, { 0x48, 0x81, 0xC1, 0xD8, 0x00, 0x00, 0x00 } },          // add rcx, 0xD8 (character add)
    { 0x6C48E7, 7, { 0x48, 0x8B, 0x0D, 0x92, 0x7E, 0x12, 0x01 } },          // mov rcx, [0x1417EC780] (vehicle)
    { 0x6663E9, 7, { 0x48, 0x8B, 0x0D, 0x90, 0x63, 0x18, 0x01 } },          // mov rcx, [0x1417EC780] (character)
    { 0x753894, 5, { 0x66, 0x85, 0xC0, 0x0F, 0x88 } },                      // test ax, ax; js (no slot = no stop constraint)
    { 0x72D62B, 5, { 0x66, 0x44, 0x39, 0x61, 0x40 } },                      // cmp [rcx+0x40], r12w (stop eval: own slot)
};

enum Who : int { kSpawner = 0, kRagdoll = 1, kLife = 2, kWho = 3 };

typedef int(__fastcall* AddFn)(void* sys, void* obj);
static CallPatch g_pVeh  = { "avoid add veh", SITE_VEH, FN_ADD_VEH, nullptr, 0, false };
static CallPatch g_pChar = { "avoid add char", SITE_CHAR, FN_ADD_CHAR, nullptr, 0, false };

static uintptr_t s_base = 0;
static bool  s_sigOk = false;
static volatile bool g_live = false;                  // installed and not unhooked
static int   g_guard = 1, g_reserve = 16, g_log = 1;
static volatile LONG g_vehFail = 0, g_charFail = 0;   // refused registrations this minute (an update each, while unplaced)
static volatile LONG g_vehFailAll = 0, g_charFailAll = 0;
static ULONGLONG s_lastVehFail = 0;
static void* s_failVeh[32] = {};                       // distinct vehicles refused this minute
static int   s_nFailVeh = 0;
static uint32_t g_held[kWho] = {};                     // mod requests held back this minute
static int   s_peak = -1, s_low = 99999;
static uint32_t s_fullUpdates = 0, s_updates = 0;
static bool  s_saidFull = false;
static int   s_dropped = 0;

static uint8_t* Sys()
{
    __try
    {
        uint8_t* s = *reinterpret_cast<uint8_t**>(s_base + RVA_SYS);
        return PtrOk(s) ? s : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

// places in use, or -1 (no table / not the expected exe)
static int Count()
{
    if (!s_sigOk) return -1;
    __try
    {
        uint8_t* s = Sys();
        if (!s) return -1;
        const uint32_t c = *reinterpret_cast<const uint32_t*>(s + POOL + COUNT);
        return c <= static_cast<uint32_t>(CAP) ? static_cast<int>(c) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// kinds over the CAP entries: [0] vehicles, [1] characters, [2] other; false = not readable
static bool Kinds(int out[3])
{
    out[0] = out[1] = out[2] = 0;
    __try
    {
        uint8_t* s = Sys();
        if (!s) return false;
        for (int i = 0; i < CAP; ++i)
        {
            const int16_t k = *reinterpret_cast<const int16_t*>(s + POOL + ENTRY * i + KIND);
            if (k >= 0 && k <= 2) ++out[k];
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// May the mod add one more character / vehicle now? (game thread)
// reserve < 0 = [traffic] avoid_reserve; the ragdoll passes its own smaller one ([ragdoll] avoid_reserve, ragdollfix
// 12-03: a thrown person holds his place for seconds, and 16 refused 9 in 10 of its turns).
static bool Room(int who, int reserve = -1)
{
    if (!g_live || !g_guard) return true;
    const int c = Count();
    if (c < 0) return true;                                            // fail-open
    const bool recentFail = s_lastVehFail && GetTickCount64() - s_lastVehFail < 3000;
    int res = reserve < 0 ? g_reserve : reserve;
    if (res > CAP * 3 / 4) res = CAP * 3 / 4;                         // a reserve meant for 128 places never blocks all of 64
    if (CAP - c > res && !recentFail) return true;
    if (who >= 0 && who < kWho) ++g_held[who];
    return false;
}
static bool RoomSpawner() { return Room(kSpawner); }

static void NoteVehFail(void* obj)
{
    InterlockedIncrement(&g_vehFail); InterlockedIncrement(&g_vehFailAll);
    s_lastVehFail = GetTickCount64();
    for (int i = 0; i < s_nFailVeh; ++i) if (s_failVeh[i] == obj) return;
    if (s_nFailVeh < 32) s_failVeh[s_nFailVeh++] = obj; else ++s_dropped;
}

static int __fastcall Hook_AddVeh(void* sys, void* obj)
{
    const int r = reinterpret_cast<AddFn>(s_base + FN_ADD_VEH)(sys, obj);
    if (static_cast<int16_t>(r) < 0 && g_live) NoteVehFail(obj);
    return r;
}

static int __fastcall Hook_AddChar(void* sys, void* obj)
{
    const int r = reinterpret_cast<AddFn>(s_base + FN_ADD_CHAR)(sys, obj);
    if (static_cast<int16_t>(r) < 0 && g_live) { InterlockedIncrement(&g_charFail); InterlockedIncrement(&g_charFailAll); }
    return r;
}

static void LoadIni(const char* path)
{
    g_guard = GetPrivateProfileIntA("traffic", "avoid_guard", 1, path) != 0 ? 1 : 0;
    int r = static_cast<int>(GetPrivateProfileIntA("traffic", "avoid_reserve", 16, path));
    g_reserve = r < 0 ? 0 : r > 96 ? 96 : r;           // (Room caps it at 3/4 of the table)
    g_log = GetPrivateProfileIntA("traffic", "avoid_log", 1, path) != 0 ? 1 : 0;
}

static bool SigOk(uintptr_t base)
{
    __try
    {
        const uint8_t* full = reinterpret_cast<const uint8_t*>(base + SIG_FULL);
        const uint8_t* inc = reinterpret_cast<const uint8_t*>(base + SIG_INC);
        const uint8_t* jcc = full + 8;                                                   // 0F 83 (jae) / 0F 87 (ja)
        if (!std::memcmp(full, kFullStock, 8) && !std::memcmp(inc, kIncStock, 6) && *jcc == 0x83) { CAP = 64; COUNT = 0x1200; }
        else if (!std::memcmp(full, kFull128, 8) && !std::memcmp(inc, kInc128, 6) && *jcc == 0x87) { CAP = 128; COUNT = 0x2400; }
        else
        {
            Log("[traffix1] the AI avoidance guard is OFF: the table's add (rva 0x%llX) is neither the 1.0 exe's nor the proxy's 128-place version\n",
                (unsigned long long)SIG_FULL);
            return false;
        }
        for (const auto& s : kSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("[traffix1] the AI avoidance guard is OFF: the code at rva 0x%llX is not the 1.0 exe's\n", (unsigned long long)s.rva);
                return false;
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}

static void Install(uintptr_t base, const char* iniPath)
{
    s_base = base;
    LoadIni(iniPath);
    s_sigOk = SigOk(base);
    {
        char ev[16] = {}; const DWORD n = GetEnvironmentVariableA("LCU_AVOID_PLACES", ev, sizeof(ev));
        const char* why = !n ? "the proxy did not say (an older dinput8.dll?)" : !std::strcmp(ev, "128") ? "enlarged by the proxy"
                        : !std::strcmp(ev, "64") ? "stock: [traffic] avoid_places = 64" : !std::strcmp(ev, "-3") ? "proxy: no memory near the exe - stock"
                        : !std::strcmp(ev, "-4") ? "proxy: a write failed, put back - stock" : "proxy: not the 1.0 exe or too late - stock";
        Log("avoid table: %d places (%s; LCU_AVOID_PLACES=%s)\n", s_sigOk ? CAP : -1, why, n ? ev : "unset");
    }
    if (!s_sigOk) return;
    g_pVeh.replacement = reinterpret_cast<void*>(&Hook_AddVeh);
    g_pChar.replacement = reinterpret_cast<void*>(&Hook_AddChar);
    const bool v = ApplyPatch(base, g_pVeh), ch = ApplyPatch(base, g_pChar);
    g_live = true;
    Log("[traffix1] AI avoidance table (%d places, *0x1417EC780 +0xD8): guard %s, reserve %d free for the game's traffic / players; "
        "refusal counters: vehicles %s, characters %s; census %s\n",
        CAP, g_guard ? "on" : "OFF ([traffic] avoid_guard = 0)", g_reserve, v ? "on" : "off", ch ? "on" : "off", g_log ? "a line a minute" : "off");
}

static void Uninstall(uintptr_t base)
{
    g_live = false;
    RemovePatch(base, g_pVeh);
    RemovePatch(base, g_pChar);
}

// once per world update (PMThunk, after lim::Tick): peak / low, the full warning, the minute line
static void Tick(double t)
{
    if (!g_live) return;
    const int c = Count();
    if (c < 0) return;
    ++s_updates;
    if (c > s_peak) s_peak = c;
    if (c < s_low) s_low = c;
    if (c >= CAP)
    {
        ++s_fullUpdates;
        if (!s_saidFull)
        {
            s_saidFull = true;
            int k[3]; Kinds(k);
            Log("!!! avoid: the AI avoidance table is FULL (%d/%d: vehicles %d, characters %d, other %d) - a traffic car that "
                "spawns now gets no place: it will not stop for cars or people ahead, and nothing stops for it (Notes 115)\n",
                c, CAP, k[0], k[1], k[2]);
        }
    }
    static double s_next = 45.0;
    if (t < s_next) return;
    s_next = t + 60.0;
    if (g_log)
    {
        int k[3]; const bool kOk = Kinds(k);
        Log("    avoid: %d/%d now (vehicles %d, characters %d, other %d), this minute %d..%d, full %u of %u updates; "
            "refused by the game: vehicles %ld (%d distinct%s), characters %ld; mod held back: spawns %u, ragdoll turns %u, "
            "life casts %u (guard %s, reserve %d)\n",
            c, CAP, kOk ? k[0] : -1, kOk ? k[1] : -1, kOk ? k[2] : -1, s_low, s_peak, s_fullUpdates, s_updates,
            static_cast<long>(g_vehFail), s_nFailVeh, s_dropped ? "+" : "", static_cast<long>(g_charFail),
            g_held[kSpawner], g_held[kRagdoll], g_held[kLife], g_guard ? "on" : "off", g_reserve);
    }
    InterlockedExchange(&g_vehFail, 0); InterlockedExchange(&g_charFail, 0);
    s_nFailVeh = 0; s_dropped = 0;
    for (auto& h : g_held) h = 0;
    s_peak = -1; s_low = 99999; s_fullUpdates = 0; s_updates = 0;
}

} // namespace avp
