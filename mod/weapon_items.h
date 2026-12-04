// =============================================================================================
//  weapon_items.h - [weapons3] the selected weapon as a real model in the player's hand, and the muzzle on its barrel
//  (Notes 111). Included by weapons.h; needs Log, PtrOk, At, IsFin, g_base and wd::g_getLevel above it.
//
//  The game holds things through its item system [P, Notes 111 section 1]:
//    * an ITEM TYPE (levels\<builder level>\PlayerItemTypes.txt; 0x1D8 bytes: name hash +0x18, shoot_offset +0x4C,
//      index +0x138, model name +0x1D0) names a special object of a loaded builder scene, the hand locator it hangs
//      from and its carry animations. The PATCH layer guns1 adds five: LCUM_Blaster, LCUM_BlasterRifle,
//      LCUM_StudBlaster, LCUM_RocketLauncher, LCUM_Bat (real LDraw parts, in levels\builder\builderweapon).
//    * give one to a character, as the game's own code does for the dynamite (0x140092CF0) and its GiveItem script
//      command (0x1408480F0):   items = [level + 0xBB0] (level = 0x140506D30(ch + 0x10), valid when 0x1407EF3B0(level))
//                               type  = 0x1409D1C00(items, name)
//                               item  = 0x1409118A0(items, &ch.pos, 0, 0, 0, type, 0, 0)
//                               0x1407C0FD0([ch + 0x8A0], item, held 1, current 1, 0, 0.0f, 1, -1)
//    * take it away, as the RemoveItem script command does (0x1408591FF): 0x1407CF9D0([ch + 0x8A0], type index, 1, 1)
//    * where it is drawn: 0x1407C1890(holder, slot, mtx44*, 0, 0) builds the held item's world matrix from the hand
//      locator and the type's hold offsets (holder = [ch + 0x8A0], slot = [holder + 0x40] the current one,
//      [slot + 0x10] the item, [item + 0x1A0] its type); the game's own shoot point is shoot_offset through that
//      matrix (0x1407C1C4A), and so is ours.
//  Every site above is checked against the game's bytes at Init (Verify); a mismatch = no models, weapons as before.
//
//    * what a character holds: [holder + 0x90] is the list of its items (first node +0x28; a node's item +0x10, next
//      node +0x28 - the walk of 0x1407CF870).
//  What this does: wpi::Sync(player, ch, weapon, now) once per PM update while the player is on foot - a changed
//  weapon takes our items away and gives the new one; an item the game has put away (climbing, swimming, a gadget
//  in use) is left where it is - it comes back to the hand with the next shot (wpi::Muzzle gives it again); one that
//  is gone altogether is given again. wpi::Muzzle(player, ch, weapon, now, out) for a shot: the barrel's tip.
//  [weapons] models = 0 turns it off (weapons then fire from the hip as before). Without the guns1 data the item
//  types are not found: logged once, weapons as before.
//  Cost: nothing while no weapon is out; one pointer walk a second while one is; the engine calls only on a change.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <cmath>

namespace wpi {

static const int kWeapons = 6;                                   // wpnm::Weapon: none, pistol, rifle, stud, rocket, bat
static const char* const kItem[kWeapons] = { nullptr, "LCUM_Blaster", "LCUM_BlasterRifle", "LCUM_StudBlaster",
                                             "LCUM_RocketLauncher", "LCUM_Bat" };

static const uintptr_t FN_LEVEL_OK = 0x7EF3B0;                   // (level) -> bool: [level + 0xBB0] is there
static const uintptr_t FN_ITEMTYPE = 0x9D1C00;                   // (items, name) -> type
static const uintptr_t FN_ITEMNEW  = 0x9118A0;                   // (items, pos*, 0, 0, 0, type, 0, 0) -> item
static const uintptr_t FN_GIVE     = 0x7C0FD0;                   // (holder, item, held, current, 0, 0.0f, 1, -1)
static const uintptr_t FN_REMOVE   = 0x7CF9D0;                   // (holder, type index, 1, 1)
static const uintptr_t FN_HOLDMTX  = 0x7C1890;                   // (holder, slot, mtx44*, 0, 0)
static const uintptr_t CH_POS = 0xA8, CH_HOLDER = 0x8A0, HOLDER_CUR = 0x40, SLOT_ITEM = 0x10, ITEM_TYPE = 0x1A0;
static const uintptr_t TYPE_HASH = 0x18, TYPE_SHOOT = 0x4C, TYPE_INDEX = 0x138, LVL_ITEMS = 0xBB0;
static const uintptr_t HOLDER_LIST = 0x90, LIST_FIRST = 0x28, NODE_ITEM = 0x10, NODE_NEXT = 0x28;

typedef bool  (__fastcall* LevelOkFn)(void* level);
typedef void* (__fastcall* ItemTypeFn)(void* items, const char* name);
typedef void* (__fastcall* ItemNewFn)(void* items, const float* pos, void* a3, void* a4, void* a5, void* type, int a7, int a8);
typedef void  (__fastcall* GiveFn)(void* holder, void* item, int held, int current, int a5, float a6, int a7, int a8);
typedef void  (__fastcall* RemoveFn)(void* holder, int typeIndex, int a3, int a4);
typedef float (__fastcall* HoldMtxFn)(void* holder, void* slot, float* mtx44, int a4, int a5);

// The bytes this relies on: call sites of the functions (so their meaning is the one read there) and the field loads.
struct Site { uintptr_t rva; uint8_t n; uint8_t b[8]; const char* what; };
static const Site kSites[] = {
    { 0x092D23, 5, { 0xE8, 0x88, 0xC6, 0x75, 0x00 }, "level check before [level+0xBB0] (give dynamite)" },
    { 0x092D2C, 7, { 0x48, 0x8B, 0xBB, 0xB0, 0x0B, 0x00, 0x00 }, "items = [level + 0xBB0]" },
    { 0x092D3D, 5, { 0xE8, 0xBE, 0xEE, 0x93, 0x00 }, "item type by name 0x1409D1C00" },
    { 0x848280, 5, { 0xE8, 0x1B, 0x96, 0x0C, 0x00 }, "new item 0x1409118A0 (GiveItem script)" },
    { 0x092DA5, 5, { 0xE8, 0x76, 0x76, 0x5D, 0x00 }, "holder getter 0x14066A420" },
    { 0x66A420, 8, { 0x48, 0x8B, 0x81, 0xA0, 0x08, 0x00, 0x00, 0xC3 }, "holder = [ch + 0x8A0]" },
    { 0x092DDA, 5, { 0xE8, 0xF1, 0xE1, 0x72, 0x00 }, "give 0x1407C0FD0" },
    { 0x8591E2, 7, { 0x0F, 0xB6, 0x9D, 0x38, 0x01, 0x00, 0x00 }, "type index = [type + 0x138]" },
    { 0x8591FF, 5, { 0xE8, 0xCC, 0x67, 0xF7, 0xFF }, "remove by type 0x1407CF9D0" },
    { 0x90F1E8, 4, { 0x48, 0x8B, 0x70, 0x40 }, "current slot = [holder + 0x40]" },
    { 0x90F216, 5, { 0xE8, 0x75, 0x26, 0xEB, 0xFF }, "hold matrix 0x1407C1890" },
    { 0x7C1C0A, 4, { 0x48, 0x8B, 0x43, 0x10 }, "item = [slot + 0x10]" },
    { 0x7C1C0E, 7, { 0x48, 0x8B, 0x90, 0xA0, 0x01, 0x00, 0x00 }, "type = [item + 0x1A0]" },
    { 0x7C1C4A, 4, { 0x48, 0x83, 0xC2, 0x4C }, "shoot offset = type + 0x4C" },
    { 0x9D2AA7, 5, { 0xF3, 0x0F, 0x11, 0x46, 0x4C }, "the parser stores shoot_offset at +0x4C" },
    { 0x7CF87D, 7, { 0x48, 0x8B, 0xB1, 0x90, 0x00, 0x00, 0x00 }, "item list = [holder + 0x90]" },
    { 0x7CF8B0, 4, { 0x48, 0x8B, 0x56, 0x28 }, "first node = [list + 0x28]" },
    { 0x7CF8C0, 4, { 0x48, 0x8B, 0x4A, 0x10 }, "a node's item = [node + 0x10]" },
    { 0x7CF8C4, 4, { 0x48, 0x8B, 0x5A, 0x28 }, "next node = [node + 0x28]" },
};

struct State { int given; uint8_t* ch; double retry, check, rearm; int gives; };
static State g_st[4] = {};
static int   g_models = 1, g_log = 1;
static bool  g_ok = false, g_fault = false, g_saidMissing = false;
static int   g_said = 0;
static uintptr_t g_b = 0;

template <class F> static inline F Fn(uintptr_t rva) { return reinterpret_cast<F>(g_b + rva); }

static void Say(const char* fmt, ...)
{
    if (!g_log || g_said > 40) return;
    char b[320];
    va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
    Log("weapons: %s%s\n", b, ++g_said > 40 ? " (no more model lines this session)" : "");
}

static bool Verify(uintptr_t base)
{
    int bad = 0;
    for (const Site& s : kSites)
    {
        bool same = false;
        __try { same = std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) == 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { same = false; }
        if (!same) { if (++bad <= 3) Log("weapons: models: the game's bytes at rva 0x%llX are not the expected ones (%s)\n", static_cast<unsigned long long>(s.rva), s.what); }
    }
    return bad == 0;
}

static void LoadIni(const char* path)
{
    g_models = static_cast<int>(GetPrivateProfileIntA("weapons", "models", 1, path)) ? 1 : 0;
    g_log = static_cast<int>(GetPrivateProfileIntA("weapons", "log", 1, path)) ? 1 : 0;
}

static void Init(uintptr_t base, const char* iniPath)
{
    g_b = base;
    LoadIni(iniPath);
    g_ok = Verify(base);
    Log("weapons: models %s (%s); items %s / %s / %s / %s / %s\n", g_models ? "on" : "off ([weapons] models = 0)",
        g_ok ? "the item calls are the expected ones" : "NOT usable in this game build - weapons fire from the hip as before",
        kItem[1], kItem[2], kItem[3], kItem[4], kItem[5]);
}

// The level's item context, or null.
static void* Items(uint8_t* ch)
{
    void* level = wd::g_getLevel ? wd::g_getLevel(ch + 0x10) : nullptr;
    if (!PtrOk(level) || !Fn<LevelOkFn>(FN_LEVEL_OK)(level)) return nullptr;
    void* items = At<void*>(level, LVL_ITEMS);
    return PtrOk(items) ? items : nullptr;
}

static uint8_t* TypeOf(void* items, int w)
{
    uint8_t* t = static_cast<uint8_t*>(Fn<ItemTypeFn>(FN_ITEMTYPE)(items, kItem[w]));
    return PtrOk(t) ? t : nullptr;
}

// The slot of the item in the hand right now and its type, or null.
static uint8_t* CurrentType(uint8_t* ch, void** holderOut, void** slotOut)
{
    void* holder = At<void*>(ch, CH_HOLDER);
    if (holderOut) *holderOut = holder;
    if (!PtrOk(holder)) return nullptr;
    void* slot = At<void*>(holder, HOLDER_CUR);
    if (slotOut) *slotOut = slot;
    if (!PtrOk(slot)) return nullptr;
    void* item = At<void*>(slot, SLOT_ITEM);
    if (!PtrOk(item)) return nullptr;
    uint8_t* type = At<uint8_t*>(item, ITEM_TYPE);
    return PtrOk(type) ? type : nullptr;
}

static void RemoveOurs(uint8_t* ch, void* items)
{
    void* holder = At<void*>(ch, CH_HOLDER);
    if (!PtrOk(holder)) return;
    for (int w = 1; w < kWeapons; ++w)
    {
        uint8_t* t = TypeOf(items, w);
        if (t) Fn<RemoveFn>(FN_REMOVE)(holder, At<uint8_t>(t, TYPE_INDEX), 1, 1);
    }
}

static bool Give(int player, uint8_t* ch, void* items, int w)
{
    uint8_t* type = TypeOf(items, w);
    if (!type)
    {
        if (!g_saidMissing)
        {
            g_saidMissing = true;
            Say("no item type \"%s\" in this game (the guns1 data is not in PATCH.DAT) - weapons work, without a model in the hand", kItem[w]);
        }
        return false;
    }
    void* holder = At<void*>(ch, CH_HOLDER);
    if (!PtrOk(holder)) return false;
    void* item = Fn<ItemNewFn>(FN_ITEMNEW)(items, &At<float>(ch, CH_POS), nullptr, nullptr, nullptr, type, 0, 0);
    if (!PtrOk(item)) { Say("player %d: the game made no %s item", player + 1, kItem[w]); return false; }
    Fn<GiveFn>(FN_GIVE)(holder, item, 1, 1, 0, 0.0f, 1, -1);
    if (g_st[player].gives++ < 6) Say("player %d holds %s (item %p, type %p index %u)", player + 1, kItem[w], item, type, At<uint8_t>(type, TYPE_INDEX));
    return true;
}

// Does the character still own an item of this type (in the hand or put away)?
static bool Owns(uint8_t* ch, const uint8_t* type)
{
    void* holder = At<void*>(ch, CH_HOLDER);
    void* list = PtrOk(holder) ? At<void*>(holder, HOLDER_LIST) : nullptr;
    if (!PtrOk(list)) return false;
    int n = 0;
    for (void* node = At<void*>(list, LIST_FIRST); PtrOk(node) && n < 64; node = At<void*>(node, NODE_NEXT), ++n)
    {
        void* item = At<void*>(node, NODE_ITEM);
        if (PtrOk(item) && At<uint8_t*>(item, ITEM_TYPE) == type) return true;
    }
    return false;
}

static void SyncBody(int player, uint8_t* ch, int w, double now)
{
    State& s = g_st[player];
    if (w < 0 || w >= kWeapons) w = 0;
    if (s.given == w && s.ch == ch)
    {
        if (!w || now < s.check) return;
        s.check = now + 1.0;                                     // once a second: is it still his?
        void* items = Items(ch);
        if (!items) return;
        uint8_t* type = TypeOf(items, w);
        if (!type || Owns(ch, type)) return;                     // in the hand, or put away by the game: leave it
        if (now < s.retry) return;
        s.retry = now + 3.0;                                     // gone (dropped, taken): give it again
        if (!Give(player, ch, items, w)) s.given = 0;
        return;
    }
    // a change of weapon or of character
    if (s.given && PtrOk(s.ch) && s.ch == ch)
    {
        void* items = Items(ch);
        if (items) RemoveOurs(ch, items);
    }
    s.given = 0; s.ch = ch; s.check = now + 1.0;
    if (!w || now < s.retry) return;
    void* items = Items(ch);
    if (!items) { s.retry = now + 2.0; return; }
    RemoveOurs(ch, items);
    if (Give(player, ch, items, w)) { s.given = w; s.rearm = now + 1.5; } else s.retry = now + 5.0;
}

// Once per PM update for a player on foot: w = the weapon selected (0 = none).
static void Sync(int player, uint8_t* ch, int w, double now)
{
    if (!g_models || !g_ok || g_fault || player < 0 || player > 3 || !PtrOk(ch)) return;
    if (!w && !g_st[player].given) { g_st[player].ch = ch; return; }
    __try { SyncBody(player, ch, w, now); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_fault = true;
        Log("weapons: FAULT in the weapon model code (player %d, weapon %d) - models off for the session, weapons fire from the hip\n", player + 1, w);
    }
}

static bool MuzzleBody(int player, uint8_t* ch, int w, double now, float* out)
{
    void* items = Items(ch);
    if (!items) return false;
    void* holder = nullptr; void* slot = nullptr;
    uint8_t* type = CurrentType(ch, &holder, &slot);
    uint8_t* ours = TypeOf(items, w);
    if (!ours) return false;
    if (type != ours)
    {
        // a shot with the model not in the hand (put away by the game, or the hands just came free): take it out again
        State& s = g_st[player];
        if (s.given == w && s.ch == ch && now >= s.rearm)
        {
            s.rearm = now + 1.5;
            RemoveOurs(ch, items);
            if (!Give(player, ch, items, w)) s.given = 0;
        }
        return false;
    }
    alignas(16) float m[16];
    for (float& v : m) v = 0.0f;
    Fn<HoldMtxFn>(FN_HOLDMTX)(holder, slot, m, 0, 0);
    const float ox = At<float>(type, TYPE_SHOOT), oy = At<float>(type, TYPE_SHOOT + 4), oz = At<float>(type, TYPE_SHOOT + 8);
    float p[3];
    for (int k = 0; k < 3; ++k) p[k] = ox * m[k] + oy * m[4 + k] + oz * m[8 + k] + m[12 + k];
    if (!IsFin(p[0]) || !IsFin(p[1]) || !IsFin(p[2])) return false;
    // a held model's muzzle is within arm's reach of the body: 0.05 .. 0.9 u above the feet, under 0.8 u out
    const float dx = p[0] - At<float>(ch, CH_POS), dy = p[1] - At<float>(ch, CH_POS + 4), dz = p[2] - At<float>(ch, CH_POS + 8);
    if (dy < 0.05f || dy > 0.9f || dx * dx + dz * dz > 0.8f * 0.8f)
    {
        static int s_far = 0;
        if (s_far++ < 3) Say("the held %s's muzzle came out %.2f / %.2f / %.2f u from the feet - not used, the shot leaves from the hip", kItem[w], dx, dy, dz);
        return false;
    }
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
    return true;
}

// The muzzle of the model in this player's hand (world), or false: no model there (the caller keeps its own point).
static bool Muzzle(int player, uint8_t* ch, int w, double now, float* out)
{
    if (!g_models || !g_ok || g_fault || w <= 0 || w >= kWeapons || player < 0 || player > 3 || !PtrOk(ch)) return false;
    bool ok = false;
    __try { ok = MuzzleBody(player, ch, w, now, out); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_fault = true; ok = false;
        Log("weapons: FAULT reading the held model's muzzle - models off for the session\n");
    }
    static int s_said = 0;
    if (ok && s_said < 4)
    {
        ++s_said;
        const float dx = out[0] - At<float>(ch, CH_POS), dz = out[2] - At<float>(ch, CH_POS + 8);
        Say("the %s's muzzle is %.2f u above the feet, %.2f u out", kItem[w], out[1] - At<float>(ch, CH_POS + 4), std::sqrt(dx * dx + dz * dz));
    }
    return ok;
}

} // namespace wpi
