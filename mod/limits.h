// =============================================================================================
//  limits.h - [limits1 2026-11-27] a once-a-minute census of the engine's fixed-size tables.
//
//  The level table (Notes 74) was a hard limit nobody knew about until it was full. The engine survey
//  (Notes\76-engine-survey\limits.md) lists the others; several can only be read while the game runs.
//  This module only READS and logs: one "limits:" line a minute with the current fill of each table, and a
//  "!!! limits" line the first time one passes 80 % (and again at 95 %). Nothing is changed in the game.
//
//    physics    Dyno broadphase proxies in the world scene: SAP+0x18 of 6,000 (SAP+0x1C). The inserts have NO
//               overflow check [P]. The world scene is learnt from its constructor: the level physics setup
//               0x1404B72A0 calls DynoScene's ctor 0x140AB29E0 at 0x1404B7370 (the only caller; the scene count
//               0x141CA5838 is 1 in every dump); scene+0x58 = its TreeSap (ctor 0x140AE1EE0), TreeSap+0x40 = the SAP.
//               Objects reach the SAP through its vtable (0x140DB3A28: add 0x140AFFFF0, batch add 0x140AFFF40) [P].
//    chardefs   CharDef registry `*0x1417EBD38` +0xE0 of 1,024 (the rest is silently dropped) [P]
//    ai         population manager AI records: non-null of the 48 x 0x18 at PM+0xE8 (the 49th is ignored) [P]
//    gpublocks  memory-block descriptors: manager `**0x141AA6768`, used count +0x10, of 9,216 (running out is an AV) [P]
//    targets    targetable-object registry count 0x141C95EE0 of 1,024
//    creators   script event-creator registry count 0x141C70514 of ~100 (no check)
//    pickups    stud / pickup pool size 0x1411644C4 (416)
//    levels     levels.txt entries 0x141C7EB6C (the list grows; some references hold the index in 11 bits [I])
//    areas      levels\areas.txt entries 0x141C7D438 of 72
//    scratch    the per-frame scratch stack, from the game's own counters [P]: it is DOUBLE-buffered (bases 0x141C114D8[2],
//               index 0x141104C2C, size per buffer dword 0x141C114E8); the swap 0x1403DBB70 records the frame's use in
//               dword 0x141C114EC and keeps the peak in dword 0x141C114F0. Reading cur / end from another thread races
//               that swap (the new end is written before the new cur): it gave a false 99 % - not used any more.
//  and, to judge what a change costs: a "    perf:" line with the minute's world updates per second (average,
//  and the slowest 1 % as a rate), the longest single gap, and the process's memory (working set, commit, peak).
//
//  [general] limits_log = 0 switches the census off. Needs (before it): Log, PtrOk, g_base, hooks.h.
// =============================================================================================
#pragma once
#include <cstdint>
#include <psapi.h>

namespace lim {

static const uintptr_t FN_SCENE_CTOR = 0xAB29E0, SITE_SCENE_CTOR = 0x4B7370;
static CallPatch g_scenePatch = { "limits scene", SITE_SCENE_CTOR, FN_SCENE_CTOR, nullptr, 0, false };
static uint8_t* volatile g_scene = nullptr;
static volatile LONG g_scratchHighKB = 0;
static uintptr_t s_base = 0;
static bool s_on = false;

typedef uint8_t*(__fastcall* SceneCtorFn)(void* mem);
static uint8_t* __fastcall Hook_SceneCtor(void* mem)
{
    uint8_t* scene = reinterpret_cast<SceneCtorFn>(s_base + FN_SCENE_CTOR)(mem);
    if (scene) g_scene = scene;
    return scene;
}

// The broadphase of the world scene, or null.
static uint8_t* Sap()
{
    __try
    {
        uint8_t* sc = g_scene;
        if (!PtrOk(sc)) return nullptr;
        uint8_t* ts = *reinterpret_cast<uint8_t**>(sc + 0x58);
        return PtrOk(ts) ? ts + 0x40 : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

// From the hotkey thread: nothing to do any more (the scratch figure is the game's own peak counter).
static void Sample() {}

static void Init(uintptr_t base, bool on)
{
    s_base = base; s_on = on;
    if (!on) { Log("limits census: OFF ([general] limits_log = 0)\n"); return; }
    g_scenePatch.replacement = reinterpret_cast<void*>(&Hook_SceneCtor);
    const bool ok = ApplyPatch(base, g_scenePatch);
    Log("limits census: on, one \"limits:\" line a minute%s\n", ok ? "" : " (physics count not available: the scene constructor call is not the expected one)");
    { char cs[16] = "?"; GetEnvironmentVariableA("LCU_CHAR_SLOTS", cs, sizeof cs);   // [chars1] Notes 80
      Log("character definitions: cap %d (loader result %s: 1 = 2048, -1 = lcu_stock_char_table.txt, -2 = not this exe / too late, -4 = write failed)\n",
          *reinterpret_cast<const int*>(base + 0x835DB4), cs); }
}

struct Row { const char* name; int cur, cap, high, said; };
static Row g_rows[] = {
    { "physics", -1, 6000, 0, 0 }, { "chardefs", -1, 1024, 0, 0 }, { "ai", -1, 48, 0, 0 }, { "gpublocks", -1, 9216, 0, 0 },
    { "targets", -1, 1024, 0, 0 }, { "creators", -1, 100, 0, 0 }, { "pickups", -1, 0, 0, 0 }, { "levels", -1, 2047, 0, 0 },
    { "areas", -1, 72, 0, 0 }, { "scratchKB", -1, 10240, 0, 0 },
};
enum { rPhys, rChar, rAi, rGpu, rTarget, rCreator, rPickup, rLevels, rAreas, rScratch, rCount };

static int Rd32(uintptr_t rva) { __try { return *reinterpret_cast<const int*>(s_base + rva); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
static int RdHeap2(uintptr_t ptrRva, int off)                    // **ptr + off
{
    __try
    {
        const uint8_t* p = *reinterpret_cast<uint8_t* const*>(s_base + ptrRva);
        if (!PtrOk(p)) return -1;
        const uint8_t* q = *reinterpret_cast<uint8_t* const*>(p);
        return PtrOk(q) ? *reinterpret_cast<const int*>(q + off) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static int RdHeap32(uintptr_t ptrRva, int off)
{
    __try
    {
        const uint8_t* p = *reinterpret_cast<uint8_t* const*>(s_base + ptrRva);
        return PtrOk(p) ? *reinterpret_cast<const int*>(p + off) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// Called from the population manager's update (game thread), with that manager.
static void Tick(double t, void* pm)
{
    if (!s_on) return;
    static double s_next = 30.0;
    // frame pacing: the gap between two world updates, in a histogram of 1 ms bins (0..199, last = 200 ms and more)
    static LARGE_INTEGER s_freq = {}, s_last = {};
    static uint32_t s_hist[201]; static uint32_t s_frames = 0; static double s_sumMs = 0.0, s_maxMs = 0.0;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    if (!s_freq.QuadPart) QueryPerformanceFrequency(&s_freq);
    if (s_last.QuadPart && s_freq.QuadPart)
    {
        const double ms = 1000.0 * static_cast<double>(now.QuadPart - s_last.QuadPart) / static_cast<double>(s_freq.QuadPart);
        if (ms > 0.0 && ms < 1000.0)                                      // a loading screen or a pause is not a frame
        {
            const int bin = ms >= 200.0 ? 200 : static_cast<int>(ms);
            ++s_hist[bin]; ++s_frames; s_sumMs += ms; if (ms > s_maxMs) s_maxMs = ms;
        }
    }
    s_last = now;
    if (t < s_next) return;
    s_next = t + 60.0;
    if (s_frames >= 100)
    {
        uint32_t need = s_frames / 100, seen = 0; int bin = 200;
        for (; bin > 0; --bin) { seen += s_hist[bin]; if (seen >= need) break; }   // the slowest 1 % start at this bin
        PROCESS_MEMORY_COUNTERS_EX mc = {}; mc.cb = sizeof mc;
        K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mc), sizeof mc);
        Log("    perf: %.1f updates/s average, slowest 1 %% at %.0f/s or worse, longest gap %.0f ms, %u updates; memory %llu MB in use, %llu MB committed (peak %llu MB)\n",
            1000.0 * s_frames / s_sumMs, 1000.0 / (bin + 1.0), s_maxMs, s_frames,
            static_cast<unsigned long long>(mc.WorkingSetSize >> 20), static_cast<unsigned long long>(mc.PrivateUsage >> 20),
            static_cast<unsigned long long>(mc.PeakPagefileUsage >> 20));
    }
    for (uint32_t& h : s_hist) h = 0;
    s_frames = 0; s_sumMs = 0.0; s_maxMs = 0.0;

    int v[rCount];
    for (int& x : v) x = -1;
    __try { uint8_t* sap = Sap(); if (PtrOk(sap)) { v[rPhys] = *reinterpret_cast<int*>(sap + 0x18); const int cap = *reinterpret_cast<int*>(sap + 0x1C); if (cap > 0 && cap < 1000000) g_rows[rPhys].cap = cap; } }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    v[rChar] = RdHeap32(0x17EBD38, 0xE0);
    { const int c = Rd32(0x835DB4); if (c == 0x400 || c == 0x800) g_rows[rChar].cap = c; }   // [chars1] the registry cap as the loader left it (Notes 80)
    __try
    {
        if (PtrOk(pm))
        {
            int n = 0; const uint8_t* rec = static_cast<const uint8_t*>(pm) + 0xE8;
            for (int i = 0; i < 48; ++i) if (*reinterpret_cast<void* const*>(rec + 0x18 * i)) ++n;
            v[rAi] = n;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    v[rGpu] = RdHeap2(0x1AA6768, 0x10);
    v[rTarget] = Rd32(0x1C95EE0); v[rCreator] = Rd32(0x1C70514); v[rPickup] = Rd32(0x11644C4);
    v[rLevels] = Rd32(0x1C7EB6C); v[rAreas] = Rd32(0x1C7D438); { const int peak = Rd32(0x1C114F0), size = Rd32(0x1C114E8);                  // bytes: the game's peak and buffer size
      if (peak >= 0) v[rScratch] = peak >> 10;
      if (size > (1 << 20) && size < (256 << 20)) g_rows[rScratch].cap = size >> 10; }

    char line[512]; int n = 0;
    for (int i = 0; i < rCount; ++i)
    {
        Row& r = g_rows[i]; r.cur = v[i];
        if (v[i] > r.high) r.high = v[i];
        if (v[i] < 0) n += _snprintf_s(line + n, sizeof line - n, _TRUNCATE, " %s ?", r.name);
        else if (r.cap > 0) n += _snprintf_s(line + n, sizeof line - n, _TRUNCATE, " %s %d/%d", r.name, v[i], r.cap);
        else n += _snprintf_s(line + n, sizeof line - n, _TRUNCATE, " %s %d", r.name, v[i]);
        if (n < 0 || n >= static_cast<int>(sizeof line) - 1) break;
    }
    Log("    limits:%s\n", line);
    {   // the main engine heap MEM1 (exe+0x1A4E5F0; its out-of-memory report 0x1402DF830 prints these two [P 11-29 dump])
        typedef uint64_t (__fastcall* MemFn)(void* heap);
        void* heap = reinterpret_cast<void*>(s_base + 0x1A4E5F0);
        uint64_t fr = 0, lg = 0;
        __try { fr = reinterpret_cast<MemFn>(s_base + 0x2DB1A0)(heap); lg = reinterpret_cast<MemFn>(s_base + 0x2DB280)(heap); }
        __except (EXCEPTION_EXECUTE_HANDLER) { fr = lg = 0; }
        Log("    heap MEM1: %llu MB free, largest block %llu MB\n", static_cast<unsigned long long>(fr >> 20), static_cast<unsigned long long>(lg >> 20));
    }
    for (int i = 0; i < rCount; ++i)
    {
        Row& r = g_rows[i];
        if (r.cap <= 0 || r.cur < 0 || i == rLevels) continue;
        const int pct = static_cast<int>(100.0 * r.cur / r.cap);
        const int band = pct >= 95 ? 2 : pct >= 80 ? 1 : 0;
        if (band > r.said)
        {
            r.said = band;
            Log("!!! limits: %s is at %d of %d (%d %%)%s\n", r.name, r.cur, r.cap, pct,
                i == rPhys ? " - the physics broadphase has no overflow check" : i == rGpu ? " - running out is a crash" : "");
        }
    }
}

} // namespace lim
