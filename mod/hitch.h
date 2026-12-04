// =============================================================================================
//  hitch.h - [stream1 2026-11-29] what the game thread was doing during a long frame (Notes 95).
//
//  The minute "perf:" line (limits.h) says THAT a frame took 100+ ms, not why. This module says why:
//    - every world update (the population manager's update, PMThunk) is a frame mark; the time from one mark
//      to the next is the frame gap. The world update itself and the mod's work after it are timed apart
//      (Mark 0 / Mark 1), and the streaming hooks in viewdist.h add what streaming did in the same gap
//      (gathers, loads asked, unloads, unloads held).
//    - a sampler thread watches the open frame. Only once it has run longer than half the hitch threshold it
//      takes a sample every 2 ms: suspend the game thread, read its registers, walk its stack with the
//      modules' own unwind tables (.pdata, looked up here without any loader lock), resume. Nothing that can
//      take a lock (heap, log, loader) runs while the thread is suspended.
//    - a gap longer than [stream] hitch_ms gives one "hitch:" line (capped per minute): the frame's timings,
//      the streaming counters and the most common stacks (leaf function, then the first game functions under
//      it). Once a minute, if there were hitches, a "hitch profile:" line with the functions that were on the
//      stack most often across all of them (inclusive). Game functions are printed as addresses (exe VA, the
//      same numbers as the Notes), system DLLs by their nearest export, lcudrive by offset (lcudrive.map).
//  Gaps over 2 s (a loading screen, the pause menu, alt-tab) are only counted.
//  [stream] hitch_log = 0 switches all of it off (no thread). Needs (before it): Log, g_base, g_iniPath.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>
#include <psapi.h>

namespace hz {

// ---- what the game thread adds to the open frame (game thread only) --------------------------------------
struct Acc
{
    double pmMs = 0, modMs = 0, ringMs = 0, sideMs = 0, loadMs = 0, unloadMs = 0;
    int gathers = 0, loads = 0, unloads = 0, held = 0;
    const char* note = nullptr;              // one short static tag (e.g. "teleport")
};
static Acc g_cur;
static bool s_on = false;
static double s_hitchMs = 50.0;
static int s_linesPerMin = 12;
static LARGE_INTEGER s_freq = {};
static inline double NowMs() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return 1000.0 * static_cast<double>(t.QuadPart) / static_cast<double>(s_freq.QuadPart); }
static inline LONGLONG Qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static inline double Ms(LONGLONG a, LONGLONG b) { return 1000.0 * static_cast<double>(b - a) / static_cast<double>(s_freq.QuadPart); }

// ---- hand-off from the game thread to the sampler ------------------------------------------------------
struct Report { volatile LONG gen; double gapMs; Acc acc; };
static Report s_rep[8];
static volatile LONG s_gen = 0;                       // the open frame's number
static volatile LONGLONG s_frameStart = 0;            // QPC at its start
static volatile LONG s_ticking = 0;                   // 1 once the game thread has marked a frame
static DWORD s_mainTid = 0;
static HANDLE s_hMain = nullptr;
static LONGLONG s_mark = 0;
static volatile LONG s_loadingGaps = 0, s_hitches = 0;
static double g_frameEmaMs = 16.7;                    // [stream4] smoothed world-update gap (ms), read by viewdist.h

// ---- modules and their unwind tables (sampler thread only) ----------------------------------------------
struct Mod { uintptr_t base, end; const RUNTIME_FUNCTION* pdata; DWORD n; char name[24]; };
static Mod s_mods[96];
static int s_nMods = 0;
static int s_exeMod = -1, s_dllMod = -1;

static void RefreshModules()
{
    HMODULE hm[96]; DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), hm, sizeof hm, &need)) return;
    int n = static_cast<int>(need / sizeof(HMODULE)); if (n > 96) n = 96;
    int w = 0; s_exeMod = s_dllMod = -1;
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&RefreshModules), &self);
    for (int i = 0; i < n; ++i)
    {
        __try
        {
            const uint8_t* b = reinterpret_cast<const uint8_t*>(hm[i]);
            const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) continue;
            const IMAGE_NT_HEADERS64* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) continue;
            const IMAGE_DATA_DIRECTORY& ex = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
            Mod& m = s_mods[w];
            m.base = reinterpret_cast<uintptr_t>(b); m.end = m.base + nt->OptionalHeader.SizeOfImage;
            m.pdata = ex.VirtualAddress ? reinterpret_cast<const RUNTIME_FUNCTION*>(b + ex.VirtualAddress) : nullptr;
            m.n = ex.VirtualAddress ? ex.Size / sizeof(RUNTIME_FUNCTION) : 0;
            char nm[MAX_PATH] = "";
            K32GetModuleBaseNameA(GetCurrentProcess(), hm[i], nm, sizeof nm);
            char* dot = std::strrchr(nm, '.'); if (dot) *dot = 0;
            strncpy_s(m.name, nm, _TRUNCATE);
            if (m.base == g_base) s_exeMod = w;
            if (hm[i] == self) s_dllMod = w;
            ++w;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    s_nMods = w;
}

static int ModOf(uintptr_t pc)
{
    for (int i = 0; i < s_nMods; ++i) if (pc >= s_mods[i].base && pc < s_mods[i].end) return i;
    return -1;
}

static const RUNTIME_FUNCTION* FnOf(const Mod& m, uintptr_t pc)
{
    if (!m.pdata || !m.n) return nullptr;
    const DWORD rva = static_cast<DWORD>(pc - m.base);
    DWORD lo = 0, hi = m.n;
    while (lo < hi)
    {
        const DWORD mid = (lo + hi) / 2;
        const RUNTIME_FUNCTION& f = m.pdata[mid];
        if (rva < f.BeginAddress) hi = mid;
        else if (rva >= f.EndAddress) lo = mid + 1;
        else return &f;
    }
    return nullptr;
}

// Walk a captured context: up to `cap` return addresses into pcs. No locks, no allocation.
static int Walk(CONTEXT& c, uintptr_t* pcs, int cap)
{
    int n = 0;
    __try
    {
        while (n < cap)
        {
            const uintptr_t pc = static_cast<uintptr_t>(c.Rip);
            if (pc < 0x10000) break;
            pcs[n] = n ? pc - 1 : pc;                  // a return address: look it up inside the call
            ++n;
            const int mi = ModOf(pc);
            if (mi < 0) break;
            const RUNTIME_FUNCTION* f = FnOf(s_mods[mi], pc);
            if (f)
            {
                void* hd = nullptr; DWORD64 est = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, s_mods[mi].base, c.Rip, const_cast<PRUNTIME_FUNCTION>(f), &c, &hd, &est, nullptr);
            }
            else { c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp); c.Rsp += 8; }   // a leaf function
            if (c.Rip == 0) break;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return n;
}

// The key of a frame: the function's start (exe: as a VA; others: module index << 40 | rva). 0 = unknown.
static uint64_t FnKey(uintptr_t pc)
{
    const int mi = ModOf(pc);
    if (mi < 0) return 0;
    const RUNTIME_FUNCTION* f = FnOf(s_mods[mi], pc);
    const uint64_t rva = f ? f->BeginAddress : static_cast<uint64_t>(pc - s_mods[mi].base);
    if (mi == s_exeMod) return 0x140000000ull + rva;
    return (static_cast<uint64_t>(mi + 1) << 40) | rva;
}

// "exe 0x140608080", "ntdll!NtWaitForSingleObject+0x14", "lcudrive+0x1A2B0" (report time only: reads exports)
static void KeyName(uint64_t key, uintptr_t pc, char* out, size_t cap)
{
    if (key == 0) { _snprintf_s(out, cap, _TRUNCATE, "?%llX", static_cast<unsigned long long>(pc)); return; }
    if (key >> 40 == 0) { _snprintf_s(out, cap, _TRUNCATE, "0x%llX", static_cast<unsigned long long>(key)); return; }
    const int mi = static_cast<int>(key >> 40) - 1;
    const uint32_t rva = static_cast<uint32_t>(key & 0xFFFFFFFFFFull);
    if (mi < 0 || mi >= s_nMods) { _snprintf_s(out, cap, _TRUNCATE, "?"); return; }
    const Mod& m = s_mods[mi];
    const char* best = nullptr; uint32_t bestRva = 0;
    if (mi != s_dllMod)
    {
        __try
        {
            const uint8_t* b = reinterpret_cast<const uint8_t*>(m.base);
            const IMAGE_NT_HEADERS64* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew);
            const IMAGE_DATA_DIRECTORY& ed = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
            if (ed.VirtualAddress)
            {
                const IMAGE_EXPORT_DIRECTORY* e = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(b + ed.VirtualAddress);
                const DWORD* fn = reinterpret_cast<const DWORD*>(b + e->AddressOfFunctions);
                const DWORD* names = reinterpret_cast<const DWORD*>(b + e->AddressOfNames);
                const WORD* ord = reinterpret_cast<const WORD*>(b + e->AddressOfNameOrdinals);
                for (DWORD i = 0; i < e->NumberOfNames; ++i)
                {
                    const DWORD f = fn[ord[i]];
                    if (f <= rva && f >= bestRva && !(f >= ed.VirtualAddress && f < ed.VirtualAddress + ed.Size))
                    { bestRva = f; best = reinterpret_cast<const char*>(b + names[i]); }
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { best = nullptr; }
    }
    if (best && rva - bestRva < 0x10000)
        _snprintf_s(out, cap, _TRUNCATE, "%s!%s+0x%X", m.name, best, static_cast<unsigned>(static_cast<uint32_t>(pc - m.base) - bestRva));
    else
        _snprintf_s(out, cap, _TRUNCATE, "%s+0x%X", m.name, rva);
}

// ---- samples of the open frame (sampler thread only) ------------------------------------------------------
static const int kFrames = 28, kSamples = 160;
struct Sample { uintptr_t pc[kFrames]; int n; };
static Sample s_smp[kSamples];
static int s_nSmp = 0, s_smpSkipped = 0;
static LONG s_smpGen = -1;

// The minute's inclusive profile over all hitch samples: open addressing on the function key.
static const int kProf = 2048;
static uint64_t s_profKey[kProf]; static uint32_t s_profCnt[kProf]; static uintptr_t s_profPc[kProf];
static uint32_t s_profSamples = 0, s_profHitches = 0; static double s_profLongest = 0.0;
static void ProfAdd(uint64_t key, uintptr_t pc)
{
    uint32_t h = static_cast<uint32_t>((key * 0x9E3779B97F4A7C15ull) >> 53) & (kProf - 1);
    for (int i = 0; i < kProf; ++i, h = (h + 1) & (kProf - 1))
    {
        if (s_profKey[h] == key) { ++s_profCnt[h]; return; }
        if (s_profKey[h] == 0) { s_profKey[h] = key; s_profCnt[h] = 1; s_profPc[h] = pc; return; }
    }
}

// One line for a finished hitch: the frame's numbers + the three most common stacks.
static void ReportHitch(const Report& r, int lines)
{
    // inclusive profile for the minute (each function once per sample)
    for (int s = 0; s < s_nSmp; ++s)
    {
        uint64_t seen[kFrames]; int ns = 0;
        for (int f = 0; f < s_smp[s].n; ++f)
        {
            const uint64_t k = FnKey(s_smp[s].pc[f]);
            if (!k) continue;
            bool dup = false; for (int j = 0; j < ns; ++j) dup = dup || seen[j] == k;
            if (dup) continue;
            seen[ns++] = k; ProfAdd(k, s_smp[s].pc[f]);
        }
    }
    s_profSamples += s_nSmp; ++s_profHitches; if (r.gapMs > s_profLongest) s_profLongest = r.gapMs;
    if (lines >= s_linesPerMin) return;
    // stack buckets: leaf function + the first three game functions under it
    struct B { uint64_t k[4]; uintptr_t pc[4]; int cnt; };
    B b[24]; int nb = 0;
    for (int s = 0; s < s_nSmp; ++s)
    {
        const Sample& sm = s_smp[s];
        if (sm.n <= 0) continue;
        B x = {}; x.k[0] = FnKey(sm.pc[0]); x.pc[0] = sm.pc[0];
        int w = 1;
        for (int f = 1; f < sm.n && w < 4; ++f)
        {
            const uint64_t k = FnKey(sm.pc[f]);
            if (k && (k >> 40) == 0 && k != x.k[w - 1]) { x.k[w] = k; x.pc[w] = sm.pc[f]; ++w; }
        }
        int i = 0;
        for (; i < nb; ++i) if (std::memcmp(b[i].k, x.k, sizeof x.k) == 0) { ++b[i].cnt; break; }
        if (i == nb && nb < 24) { x.cnt = 1; b[nb++] = x; }
    }
    for (int i = 0; i < nb; ++i) for (int j = i + 1; j < nb; ++j) if (b[j].cnt > b[i].cnt) { B t = b[i]; b[i] = b[j]; b[j] = t; }
    char stacks[900]; int sn = 0; stacks[0] = 0;
    for (int i = 0; i < nb && i < 3; ++i)
    {
        sn += _snprintf_s(stacks + sn, sizeof stacks - sn, _TRUNCATE, "%s%d x ", i ? " ; " : "", b[i].cnt);
        for (int f = 0; f < 4 && (f == 0 || b[i].k[f]); ++f)
        {
            char nm[96]; KeyName(b[i].k[f], b[i].pc[f], nm, sizeof nm);
            sn += _snprintf_s(stacks + sn, sizeof stacks - sn, _TRUNCATE, "%s%s", f ? " < " : "", nm);
        }
        if (sn < 0 || sn >= static_cast<int>(sizeof stacks) - 2) break;
    }
    const Acc& a = r.acc;
    Log("    hitch: %.0f ms | world update %.1f ms, mod %.1f ms | streaming: %d gathers (grid %.1f ms, off-grid %.1f ms), %d loads asked (%.1f ms), %d unloads (%.1f ms), %d held%s%s | %d samples%s%s\n",
        r.gapMs, a.pmMs, a.modMs, a.gathers, a.ringMs, a.sideMs, a.loads, a.loadMs, a.unloads, a.unloadMs, a.held,
        a.note ? " | " : "", a.note ? a.note : "", s_nSmp, s_nSmp ? ": " : "", stacks);
}

static void ReportMinute()
{
    if (!s_profHitches) return;
    int idx[12]; int ni = 0;
    for (int i = 0; i < kProf; ++i)
    {
        if (!s_profKey[i]) continue;
        if (ni < 12) { idx[ni++] = i; }
        else
        {
            int lo = 0; for (int j = 1; j < 12; ++j) if (s_profCnt[idx[j]] < s_profCnt[idx[lo]]) lo = j;
            if (s_profCnt[i] > s_profCnt[idx[lo]]) idx[lo] = i;
        }
    }
    for (int i = 0; i < ni; ++i) for (int j = i + 1; j < ni; ++j) if (s_profCnt[idx[j]] > s_profCnt[idx[i]]) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    char line[1400]; int n = 0; line[0] = 0;
    for (int i = 0; i < ni; ++i)
    {
        char nm[96]; KeyName(s_profKey[idx[i]], s_profPc[idx[i]], nm, sizeof nm);
        n += _snprintf_s(line + n, sizeof line - n, _TRUNCATE, "%s%s %u%%", i ? ", " : "", nm,
                         s_profSamples ? static_cast<unsigned>(100.0 * s_profCnt[idx[i]] / s_profSamples + 0.5) : 0u);
        if (n < 0 || n >= static_cast<int>(sizeof line) - 2) break;
    }
    Log("    hitch profile: %u hitches over %.0f ms in the last minute (longest %.0f ms), %u samples, %ld loading/pause gaps; on the stack: %s\n",
        s_profHitches, s_hitchMs, s_profLongest, s_profSamples, static_cast<long>(InterlockedExchange(&s_loadingGaps, 0)), line);
    std::memset(s_profKey, 0, sizeof s_profKey); std::memset(s_profCnt, 0, sizeof s_profCnt);
    s_profSamples = 0; s_profHitches = 0; s_profLongest = 0.0;
}

static DWORD WINAPI SamplerThread(void*)
{
    HANDLE tmr = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    if (!tmr) tmr = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    RefreshModules();
    double nextMods = NowMs() + 10000.0, nextMinute = NowMs() + 60000.0;
    LONG lastGen = -1; int lines = 0; double sampleFrom = s_hitchMs * 0.5;
    for (;;)
    {
        if (tmr) { LARGE_INTEGER due; due.QuadPart = -20000; SetWaitableTimer(tmr, &due, 0, nullptr, nullptr, FALSE); WaitForSingleObject(tmr, 50); }
        else Sleep(1);
        const double now = NowMs();
        const LONG gen = s_gen;
        if (gen != lastGen)
        {
            // the frame the samples belong to has ended: report it if the game thread said it was a hitch
            if (s_smpGen == lastGen && lastGen >= 0)
            {
                const Report& r = s_rep[lastGen & 7];
                if (r.gen == lastGen && r.gapMs >= s_hitchMs) { ReportHitch(r, lines); ++lines; }
            }
            s_nSmp = 0; s_smpSkipped = 0; s_smpGen = gen; lastGen = gen;
        }
        if (now >= nextMinute) { ReportMinute(); nextMinute = now + 60000.0; lines = 0; }
        if (!s_ticking || !s_hMain) continue;
        const double open = Ms(s_frameStart, Qpc());
        if (open > 2000.0 || open < sampleFrom)
        {
            if (open < sampleFrom && now >= nextMods) { RefreshModules(); nextMods = now + 10000.0; }
            continue;
        }
        if (s_nSmp >= kSamples) { ++s_smpSkipped; continue; }
        CONTEXT c = {}; c.ContextFlags = CONTEXT_FULL;
        if (SuspendThread(s_hMain) == static_cast<DWORD>(-1)) continue;
        bool ok = GetThreadContext(s_hMain, &c) != 0;
        int n = 0;
        if (ok && s_gen == gen) n = Walk(c, s_smp[s_nSmp].pc, kFrames);    // still the same frame
        ResumeThread(s_hMain);
        if (n > 0) { s_smp[s_nSmp].n = n; ++s_nSmp; }
    }
}

// ---- the game thread's side --------------------------------------------------------------------------------
// Start of a world update: closes the previous gap.
static void FrameBegin()
{
    if (!s_on) return;
    const LONGLONG now = Qpc();
    if (!s_hMain)
    {
        s_mainTid = GetCurrentThreadId();
        s_hMain = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, s_mainTid);
    }
    if (s_ticking)
    {
        const double gap = Ms(s_frameStart, now);
        if (gap < 500.0) g_frameEmaMs += 0.05 * (gap - g_frameEmaMs);   // [stream4] smoothed frame time (~20 frames) for the streaming governor
        const LONG gen = s_gen;
        if (gap > 2000.0) InterlockedIncrement(&s_loadingGaps);
        else if (gap >= s_hitchMs)
        {
            Report& r = s_rep[gen & 7];
            r.gapMs = gap; r.acc = g_cur;
            InterlockedExchange(&r.gen, gen);
            InterlockedIncrement(&s_hitches);
        }
    }
    g_cur = Acc();
    s_frameStart = now; s_mark = now;
    InterlockedIncrement(&s_gen);
    s_ticking = 1;
}

// 0 = after the engine's own world update, 1 = after the mod's work.
static void Mark(int seg)
{
    if (!s_on || !s_ticking) return;
    const LONGLONG now = Qpc();
    const double ms = Ms(s_mark, now);
    s_mark = now;
    if (seg == 0) g_cur.pmMs += ms; else g_cur.modMs += ms;
}

static void Init(const char* iniPath)
{
    QueryPerformanceFrequency(&s_freq);
    s_on = GetPrivateProfileIntA("stream", "hitch_log", 1, iniPath) != 0;
    s_hitchMs = GetPrivateProfileIntA("stream", "hitch_ms", 50, iniPath);
    if (s_hitchMs < 20.0) s_hitchMs = 20.0;
    s_linesPerMin = GetPrivateProfileIntA("stream", "hitch_lines", 12, iniPath);
    if (s_linesPerMin < 0) s_linesPerMin = 0;
    if (!s_on) { Log("hitch log: OFF ([stream] hitch_log = 0)\n"); return; }
    for (Report& r : s_rep) r.gen = -1;
    HANDLE h = CreateThread(nullptr, 64 * 1024, &SamplerThread, nullptr, 0, nullptr);
    if (!h) { s_on = false; Log("hitch log: the sampler thread did not start - off\n"); return; }
    SetThreadPriority(h, THREAD_PRIORITY_ABOVE_NORMAL);
    CloseHandle(h);
    Log("hitch log: on - a \"hitch:\" line for each frame over %.0f ms (at most %d a minute), a \"hitch profile:\" line a minute\n", s_hitchMs, s_linesPerMin);
}

} // namespace hz
