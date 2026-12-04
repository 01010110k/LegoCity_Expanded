// =============================================================================================
//  waypts.h - [waypts1] map waypoints on the mod's land (Notes 81). Needs (before it): Log,
//  g_inFlight, g_unhooked, hooks.h (CallPatch / ApplyPatch / RemovePatch).
//
//  1. PLACEMENT. The map's Waypoint button (0x14025045D, every frame while the map is open) and the
//     set itself (0x14024E343) both ask 0x1409F35A0(satnav, chr, pos), which says yes only when the
//     point is within 12 u (x / z) of a quadtree LEAF of the default NaviMap (0x1409F3700 ->
//     0x140B95150 -> 0x140B95020) [P]. The mod's land is far from every shipped leaf, so the button
//     is greyed there. Both calls are retargeted: the game's answer first; if no, and the point lies
//     in an area target >= 4 of that map (PATCH.DAT's completelandnetwork.nvm: cells of the new land,
//     each naming a road point), yes. The game then stores the waypoint; its own route update
//     (0x1409F0D60) finds the point off the network, finds it in that area and re-aims the route at
//     the area's road point [P]. Without the waypts1 .nvm there are no areas >= 4: nothing changes.
//  2. SEARCH BUDGET. The route search keeps 2,048 records (0x140B94585 mov edx, 0x800) and does 200
//     expansions a call (0x1409F117A mov r8d, 0xC8), restarting after 10 continued calls [P]. Routes
//     from the far side of the city into the Wilds run out (offline A* with the engine's costs).
//     Both immediates are raised (4,096 / 512) before the city sets its default map, which builds
//     the search object (0x140B944F0). Cost: only while a route is being searched, <= 512 node
//     expansions a frame for a few frames.
//  Off: [waypts] enable = 0 (both), search = 0 (only 2). Unhook restores the call sites and bytes.
// =============================================================================================
#pragma once
#include "waypts_model.h"

namespace wp {

static const uintptr_t FN_CANSET = 0x9F35A0, SITE_SET = 0x24E343, SITE_BUTTON = 0x25045D;
static const uintptr_t FN_MAPLOOKUP = 0xB94480, RVA_NAVISYS = 0x1C9D910, FN_PIP = 0xB94E20;
static const uintptr_t RVA_POOL_INSN = 0xB94585, RVA_EXPAND_INSN = 0x9F117A;

typedef bool (*CanSetFn)(void* satnav, void* chr, const float* pos);
typedef void* (*MapLookupFn)(void* navisys, uint32_t idx);

static CallPatch g_setPatch = { "waypt set", SITE_SET, FN_CANSET, nullptr, 0, false };
static CallPatch g_btnPatch = { "waypt button", SITE_BUTTON, FN_CANSET, nullptr, 0, false };
static uintptr_t s_b = 0;
static volatile LONG s_fault = 0, s_said = 0;
static bool s_poolDone = false, s_expandDone = false;

static const uint8_t* MapAt(uint16_t idx)
{
    void* sys = *reinterpret_cast<void**>(s_b + RVA_NAVISYS);
    if (!sys) return nullptr;
    return static_cast<const uint8_t*>(reinterpret_cast<MapLookupFn>(s_b + FN_MAPLOOKUP)(sys, idx));
}

static bool Pip(const void* area, const float* xz)
{
    typedef bool (*PipFn)(const void*, const float*);
    return reinterpret_cast<PipFn>(s_b + FN_PIP)(area, xz);
}

static bool Hook_CanSet(void* satnav, void* chr, const float* pos)
{
    const bool game = reinterpret_cast<CanSetFn>(s_b + FN_CANSET)(satnav, chr, pos);
    if (game || g_unhooked || s_fault) return game;
    InterlockedIncrement(&g_inFlight);
    int area = -1;
    __try
    {
        wpm::Inputs in = { static_cast<const uint8_t*>(satnav), static_cast<const uint8_t*>(chr), pos, &MapAt, &Pip };
        area = wpm::ModAreaAccepts(in);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        area = -1;
        if (InterlockedExchange(&s_fault, 1) == 0) Log("!!! waypts: exception in the area check - the game's own placement from now on\n");
    }
    InterlockedDecrement(&g_inFlight);
    if (area >= 0 && InterlockedExchange(&s_said, 1) == 0)
        Log(">>> waypts: a waypoint off the road network accepted in area %d (%.1f, %.1f); the route goes to its road point\n",
            area, pos[0], pos[2]);
    return area >= 0;
}

static bool WriteImm(uintptr_t rva, const uint8_t* expect, size_t len, uint32_t value, const char* what)
{
    uint8_t* p = reinterpret_cast<uint8_t*>(s_b + rva);
    bool same = false;
    __try { same = wpm::BudgetPatchOk(p, expect, len); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!same) { Log("waypts: %s NOT raised (the bytes at rva 0x%llX are not the shipped ones)\n", what, (unsigned long long)rva); return false; }
    DWORD old = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(p + len - 4, &value, 4);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}

static void RestoreImm(uintptr_t rva, const uint8_t* orig, size_t len)
{
    uint8_t* p = reinterpret_cast<uint8_t*>(s_b + rva);
    DWORD old = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)) return;
    std::memcpy(p, orig, len);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
}

// call early (with the other startup patches): the search object is built when the city sets its default map
static void Install(uintptr_t base, const char* ini)
{
    s_b = base;
    if (GetPrivateProfileIntA("waypts", "enable", 1, ini) == 0) { Log("waypts: off ([waypts] enable = 0)\n"); return; }
    g_setPatch.replacement = reinterpret_cast<void*>(&Hook_CanSet);
    g_btnPatch.replacement = reinterpret_cast<void*>(&Hook_CanSet);
    bool place = ApplyPatch(base, g_setPatch);
    place = ApplyPatch(base, g_btnPatch) && place;
    if (!place) { RemovePatch(base, g_setPatch); RemovePatch(base, g_btnPatch); }
    if (GetPrivateProfileIntA("waypts", "search", 1, ini) != 0)
    {
        s_poolDone = WriteImm(RVA_POOL_INSN, wpm::kPoolInsn, sizeof wpm::kPoolInsn, wpm::kPoolMod, "route search records");
        s_expandDone = WriteImm(RVA_EXPAND_INSN, wpm::kExpandInsn, sizeof wpm::kExpandInsn, wpm::kExpandMod, "route search steps");
    }
    Log("waypts: placement off the road network %s; route search %u records / %u steps a frame%s\n",
        place ? "hooked (areas >= 4 of the default map)" : "NOT hooked: the game's own",
        s_poolDone ? wpm::kPoolMod : wpm::kPoolStock, s_expandDone ? wpm::kExpandMod : wpm::kExpandStock,
        (s_poolDone && s_expandDone) ? "" : " (stock)");
}

static void Uninstall(uintptr_t base)
{
    RemovePatch(base, g_setPatch);
    RemovePatch(base, g_btnPatch);
    if (s_poolDone) { RestoreImm(RVA_POOL_INSN, wpm::kPoolInsn, sizeof wpm::kPoolInsn); s_poolDone = false; }
    if (s_expandDone) { RestoreImm(RVA_EXPAND_INSN, wpm::kExpandInsn, sizeof wpm::kExpandInsn); s_expandDone = false; }
}

}  // namespace wp
