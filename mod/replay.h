// =============================================================================================
//  replay.h - [replay1] replay completed side missions in free roam (Notes\84-replay-side-missions.md).
//
//  The 76 side missions in replay_table.h (vehicle time trials, boat races, free running time
//  trials, vehicle robberies, vehicle robbers' garages, gang fights) never start again once done,
//  because their job's start condition holds  bCompleted == false  [P, jobleveltree]. This file
//  swaps ONE pointer: ValueCompare's evaluate slot in its vtable (.rdata 0x140C483D0, the only
//  reference to 0x1400E22E0 [P xref]) for Hook_Eval, which answers "true" for exactly those 76
//  gates while their mission is completed (rpl::Opens) and calls the game's own evaluate for every
//  other condition in the game. The job then starts as on a save where it was never done: the
//  stock start marker / parked vehicle / hotspot, the stock mission.
//
//  Never written: no JobValue, no CityObjective, nothing the save holds. The awards stay once only
//  by the game's own guards [P]: every script's counters / super-counter / CityObjective_SetComplete
//  are inside  if (!CityObjective_IsComplete(..)),  and SideMissions_CompleteCurrent awards
//  (0x1400D09A0) only when SetCurrent found the objective not yet complete (+0xAE7, 0x1400F00A0).
//  A replay pays its studs again (the races' time bonus), like a retry does in the stock game.
//
//  Threads: Hook_Eval runs wherever the game's job scheduler runs (the game thread); Tick runs on
//  the game thread (cPopulationManager::Update) and publishes the set through a two-buffer index.
//  An exception in Hook_Eval or Tick switches replay off for the session (g_fault) and the game's
//  own evaluate answers from then on.
// =============================================================================================
#pragma once
#include "replay_model.h"

namespace rpl {

static const uintptr_t RVA_VT_VALUECMP = 0xC483C8;   // ValueCompare@JobScheduleConditions vtable [P RTTI]
static const uintptr_t RVA_VT_SLOT_EVAL = 0xC483D0;  // its slot 1: evaluate
static const uintptr_t RVA_EVAL = 0xE22E0;           // the game's evaluate (12 instructions)
static const uintptr_t RVA_JOBSYS = 0x17ECA08, JOBSYS_BLOCKS = 0xE0;   // as missions.h
static const uintptr_t RVA_VT_JOBBOOL = 0xC46BB8;    // JobValue_Bool

// the game's evaluate, byte for byte (checked before the swap)
static const uint8_t kEvalBytes[] = { 0x4C, 0x8B, 0x41, 0x10, 0x4D, 0x85, 0xC0, 0x74, 0x17, 0x4C, 0x8B, 0x49, 0x08,
                                      0x4D, 0x85, 0xC9, 0x74, 0x0E, 0x0F, 0xB6, 0x51, 0x18, 0x49, 0x8B, 0x01, 0x49,
                                      0x8B, 0xC9, 0x48, 0xFF, 0x60, 0x38, 0x32, 0xC0, 0xC3 };

typedef bool (*EvalFn)(void* cond);
static EvalFn        g_orig = nullptr;
static bool          g_applied = false;
static volatile LONG g_on = 0;            // Tick: replay wanted now
static volatile LONG g_kinds = 0;         // family bits
static volatile bool g_fault = false;
static Set           g_set[2];
static volatile LONG g_cur = -1;          // which g_set the hook reads (-1 = none yet)
static volatile LONG g_opened[kJobCount]; // gates this hook opened (counts evaluations)
static volatile LONG g_hookFault = 0;     // set inside the hook, logged by Tick

static bool Decide(void* cond)
{
    uint8_t* c = static_cast<uint8_t*>(cond);
    if (At<uintptr_t>(c, 0) != g_base + RVA_VT_VALUECMP) return false;   // only the ValueCompare class itself
    uint8_t* live = At<uint8_t*>(c, 8);
    uint8_t* kon = At<uint8_t*>(c, 0x10);
    if (!PtrOk(live) || !PtrOk(kon)) return false;
    Gate g;
    g.op = At<uint8_t>(c, 0x18);
    g.liveBool = At<uintptr_t>(live, 0) == g_base + RVA_VT_JOBBOOL;
    g.liveName = At<uint32_t>(live, 0xC);
    g.live = At<uint8_t>(live, 0x10);
    g.constBool = At<uintptr_t>(kon, 0) == g_base + RVA_VT_JOBBOOL;
    g.konst = At<uint8_t>(kon, 0x10);
    if (g.liveName != kBCompleted || !g.liveBool) return false;           // the cheap filter first
    const LONG cur = g_cur;
    if (cur < 0 || cur > 1) return false;
    const int job = Find(g_set[cur], reinterpret_cast<uintptr_t>(live));
    if (job < 0) return false;
    if (!Opens(true, g, kJobs[job].family, static_cast<uint32_t>(g_kinds))) return false;
    if (g_opened[job] < 0x7FFFFFFF) InterlockedIncrement(&g_opened[job]);
    return true;
}

static bool Hook_Eval(void* cond)
{
    if (g_on && !g_fault)
    {
        __try { if (Decide(cond)) return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { g_fault = true; g_on = 0; InterlockedExchange(&g_hookFault, 1); }
    }
    return g_orig(cond);
}

static bool Install(uintptr_t base)
{
    if (g_applied) return true;
    uintptr_t* slot = reinterpret_cast<uintptr_t*>(base + RVA_VT_SLOT_EVAL);
    const uint8_t* fn = reinterpret_cast<const uint8_t*>(base + RVA_EVAL);
    if (*slot != base + RVA_EVAL || std::memcmp(fn, kEvalBytes, sizeof(kEvalBytes)) != 0)
    {
        Log("  patch %-14s REFUSED: ValueCompare's evaluate slot / bytes are not the 1.0 exe's - completed side missions stay done\n", "replay_side");
        return false;
    }
    g_orig = reinterpret_cast<EvalFn>(base + RVA_EVAL);
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(slot), static_cast<LONG64>(reinterpret_cast<uintptr_t>(&Hook_Eval)));
    VirtualProtect(slot, sizeof(*slot), old, &old);
    g_applied = true;
    Log("  patch %-14s ok: ValueCompare evaluate (vtable slot rva 0x%llX) -> hook; %d side-mission gates known\n", "replay_side",
        static_cast<unsigned long long>(RVA_VT_SLOT_EVAL), kJobCount);
    return true;
}

static void Uninstall(uintptr_t base)
{
    if (!g_applied) return;
    g_on = 0;
    uintptr_t* slot = reinterpret_cast<uintptr_t*>(base + RVA_VT_SLOT_EVAL);
    DWORD old = 0;
    if (VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old))
    {
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(slot), static_cast<LONG64>(base + RVA_EVAL));
        VirtualProtect(slot, sizeof(*slot), old, &old);
    }
    g_applied = false;
}

// Game thread, once a world update. on = [general] replay_side, lcudrive hooked and not in stock mode (`[`).
static uint32_t g_lastBuild = 0;
static LONG     g_lastOn = -1, g_lastKinds = -1;
static int      g_lastN = -1, g_lastDone = -1;
static bool     g_logged[kJobCount];

static void Tick(const Config& cfg, bool hooked, bool enabled)
{
    if (!g_applied || g_fault)
    {
        if (InterlockedExchange(&g_hookFault, 0)) Log("!!! replay: an exception in the gate hook - completed side missions stay done for this session.\n");
        return;
    }
    int bad = 0;
    const uint32_t kinds = ParseKinds(cfg.replay_side_kinds, &bad);
    const LONG on = (cfg.replay_side && hooked && enabled && kinds) ? 1 : 0;
    if (on != g_lastOn || static_cast<LONG>(kinds) != g_lastKinds)
    {
        InterlockedExchange(&g_kinds, static_cast<LONG>(kinds));
        InterlockedExchange(&g_on, on);
        Log(">>> replay: completed side missions %s (kinds 0x%02X%s)\n", on ? "may start again" : "stay done",
            kinds, bad ? ", unknown words in replay_side_kinds ignored" : "");
        g_lastOn = on; g_lastKinds = static_cast<LONG>(kinds);
    }
    if (!on) return;
    const uint32_t now = GetTickCount();
    __try
    {
        uint8_t* sys = *reinterpret_cast<uint8_t**>(g_base + RVA_JOBSYS);
        if (!PtrOk(sys)) return;
        uint8_t* entries = At<uint8_t*>(sys, JOBSYS_BLOCKS);
        const uint32_t n = At<uint32_t>(sys, JOBSYS_BLOCKS + 8);
        const uint64_t gen = reinterpret_cast<uintptr_t>(entries) ^ (static_cast<uint64_t>(n) << 48);
        const LONG cur = g_cur;
        const bool stale = cur < 0 || g_set[cur].gen != gen;
        if (!stale && now - g_lastBuild < 2000) return;                    // re-read every 2 s (cheap: one pass)
        g_lastBuild = now;
        const LONG nxt = cur == 0 ? 1 : 0;
        Build(g_set[nxt], entries, n, g_base + RVA_VT_JOBBOOL, [](const void* p) { return PtrOk(p); });
        InterlockedExchange(&g_cur, nxt);
        if (g_set[nxt].n != g_lastN || g_set[nxt].completed != g_lastDone)
        {
            Log(">>> replay: %d of %d side missions found in the job data, %d of them completed\n", g_set[nxt].n, kJobCount, g_set[nxt].completed);
            g_lastN = g_set[nxt].n; g_lastDone = g_set[nxt].completed;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_fault = true; InterlockedExchange(&g_on, 0); Log("!!! replay: an exception reading the job data - off for this session.\n"); return; }
    for (int i = 0; i < kJobCount; ++i)
        if (!g_logged[i] && g_opened[i] > 0)
        {
            g_logged[i] = true;
            Log(">>> replay: %s (%s) - completed, its start opened again\n", kJobs[i].path, kFamilyLabel[kJobs[i].family]);
        }
}

} // namespace rpl
