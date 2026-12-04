// =============================================================================================
//  scriptguard.h - [scriptcrash1 2026-12-02] the level-script runner, watched. Notes 117.
//
//  The crash family 0x14065411F (2026-11-30 15:55, 2026-12-02 17:41) and 0x14065CEEC (2026-11-29 15:07):
//  a running .sf script reads a variable-stack entry that is not an SVar (0x19F; FFFF100F0E080403; a null
//  vtable) and dies in the variable push / the OR operator. The WER dumps hold no heap, so the script could
//  not be named after the fact. This header does two things at the one call that runs every level script,
//  ScriptManager update 0x1406551F0 -> `call 0x140654580` at 0x140655259 (the crashing stack's frame) [P]:
//
//   1. names it next time: the context's script name (scopes[0] -> def +0x48, scriptguard_model.h) is read
//      before each run; a census keeps each script's deepest variable / scope stack (logged every 5 min when
//      it changed, at once when a script passes 200 of the u8's 255).
//   2. contains it: a context whose counts are already impossible (count above capacity) is not run; an
//      access violation inside the exe during a run is caught (SEH, the DLL is /EHa) and logged with the
//      script's name, its counts and the faulting rva; that context is quarantined (never run again, the
//      manager gets 8 = idle, never 9 = delete). The rest of the level's scripts and the game go on.
//
//  Only the one call site is patched (ApplyPatch: bytes and target checked first). Every context offset the
//  model uses is compared with the exe's own instructions first; a mismatch = nothing installed.
//  [general] script_guard = 0 turns it off. Needs (before it): Log, g_base, PtrOk, eng::kImageSize, hooks.h.
// =============================================================================================
#pragma once
#include "scriptguard_model.h"

namespace sg {

static const uintptr_t SITE_RUN = 0x655259, FN_RUN = 0x654580;
static CallPatch g_runPatch = { "script run", SITE_RUN, FN_RUN, nullptr, 0, false };

struct Expect { uintptr_t rva; uint8_t n; uint8_t b[9]; };
static const Expect kExpect[] = {
    { 0x65459F, 9, { 0x8B, 0x41, 0x20, 0x83, 0xF8, 0x08, 0x0F, 0x84, 0x18 } },   // state +0x20, 8 = idle
    { 0x654038, 4, { 0x0F, 0xB6, 0x71, 0x39 } },                                 // var count +0x39
    { 0x654122, 4, { 0x0F, 0xB6, 0x41, 0x38 } },                                 // var cap +0x38
    { 0x6540C6, 7, { 0x0F, 0xB6, 0x47, 0x58, 0x38, 0x47, 0x59 } },               // scope cap +0x58 / count +0x59
    { 0x653B08, 4, { 0x48, 0x8B, 0x49, 0x50 } },                                 // scope array +0x50
    { 0x659D57, 4, { 0x48, 0x89, 0x51, 0x08 } },                                 // scope +8 = definition
    { 0x659C86, 4, { 0x48, 0x89, 0x47, 0x48 } },                                 // root def +0x48 = name
    { 0x65322F, 4, { 0x80, 0x7D, 0x3A, 0x06 } },                                 // root def kind 6
};

static sgm::Quarantine g_q;
static sgm::Census     g_census;
static volatile LONG   g_caught = 0, g_refused = 0, g_skipped = 0;
static bool            g_on = false;
static char            g_last[256];          // the newest event line, logged from Tick (not from inside a run)
static volatile LONG   g_lastSeq = 0;

// the push guard (flycrash1): which context the guarded run is running, on which thread
static const uint8_t*  g_runCtx = nullptr;
static DWORD           g_runThread = 0;
static volatile LONG   g_pushRefused = 0, g_pushDropped = 0;
static bool            g_pushOn = false;
static uint8_t*        g_pushStub = nullptr;

static bool OkPtr(const void* p) { return PtrOk(p) && (reinterpret_cast<uintptr_t>(p) & 7) == 0; }

static const char* SafeName(const uint8_t* ctx, char* buf, size_t n)
{
    buf[0] = 0;
    __try
    {
        const char* s = sgm::ScriptName(ctx, OkPtr);
        if (s) { size_t i = 0; for (; i + 1 < n && s[i] && s[i] >= 0x20 && s[i] < 0x7F; ++i) buf[i] = s[i]; buf[i] = 0; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { buf[0] = 0; }
    return buf[0] ? buf : "(unnamed)";
}

static void Note(const char* what, const char* name, const uint8_t* ctx)
{
    uint8_t vc = 0, vk = 0, sc = 0, sk = 0;
    __try { vc = ctx[sgm::CTX_VCNT]; vk = ctx[sgm::CTX_VCAP]; sc = ctx[sgm::CTX_SCNT]; sk = ctx[sgm::CTX_SCAP]; }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    char tail[128];
    _snprintf_s(tail, sizeof tail, _TRUNCATE, " - script %s (ctx %p, vars %u/%u, scopes %u/%u)", name, (const void*)ctx, vc, vk, sc, sk);
    _snprintf_s(g_last, sizeof g_last, _TRUNCATE, "%s%s", what, tail);
    InterlockedIncrement(&g_lastSeq);
    Log("!!! scriptguard: %s\n", g_last);      // also at once: the next fault may not leave time for Tick
}

static int __fastcall Run(uint8_t* ctx, uint8_t flag)
{
    const sgm::RunFn orig = reinterpret_cast<sgm::RunFn>(g_base + FN_RUN);
    if (!g_on) return orig(ctx, flag);
    const void* def = nullptr;
    int bad = 0;
    char name[64];
    __try { def = sgm::RootDef(ctx, OkPtr); bad = sgm::Check(ctx, OkPtr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { bad = 3; }
    if (g_q.Has(ctx, def)) { InterlockedIncrement(&g_skipped); return sgm::STATE_IDLE; }
    if (bad)
    {
        InterlockedIncrement(&g_refused);
        char what[96];
        _snprintf_s(what, sizeof what, _TRUNCATE, "not run: %s", sgm::Why(bad));
        Note(what, SafeName(ctx, name, sizeof name), ctx);
        g_q.Add(ctx, def);
        return sgm::STATE_IDLE;
    }
    bool faulted = false;
    sgm::Fault f = {};
    const uint8_t* const outerCtx = g_runCtx;
    const DWORD outerThread = g_runThread;
    g_runCtx = ctx; g_runThread = GetCurrentThreadId();
    const int r = sgm::RunGuarded(orig, ctx, flag, g_base, g_base + eng::kImageSize, &faulted, &f);
    g_runCtx = outerCtx; g_runThread = outerThread;
    if (faulted)
    {
        InterlockedIncrement(&g_caught);
        char what[128];
        if (f.code == sgm::PUSH_CODE)
            _snprintf_s(what, sizeof what, _TRUNCATE, "%s: the run is stopped before the u8 variable count wraps", sgm::Why(6));
        else
            _snprintf_s(what, sizeof what, _TRUNCATE, "access violation at rva 0x%llX (address 0x%llX), the script is stopped",
                        (unsigned long long)(f.rip - g_base), (unsigned long long)f.addr);
        Note(what, SafeName(ctx, name, sizeof name), ctx);
        g_q.Add(ctx, def);
        return sgm::STATE_IDLE;
    }
    __try
    {
        if (r != sgm::STATE_DONE && def)
        {
            const char* nm = SafeName(ctx, name, sizeof name);
            if (g_census.Note(nm, ctx[sgm::CTX_VCNT], ctx[sgm::CTX_SCNT]))
                Log("!!! scriptguard: script %s now holds %u live variables (the VM wraps at 255)\n", nm, ctx[sgm::CTX_VCNT]);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}

// Entered from the push stub at count >= PUSH_LIMIT with the push's own arguments and return address (the stub
// jumps, so this frame unwinds as if the push's caller had called it).
typedef void(__fastcall* PushFn)(uint8_t* ctx, void* entry, void* name);
static void __fastcall PushRefused(uint8_t* ctx, void* entry, void* name)
{
    const bool running = ctx == g_runCtx && GetCurrentThreadId() == g_runThread;
    const int act = sgm::PushDecide(ctx[sgm::CTX_VCNT], running);
    const void* def = nullptr;
    __try { def = sgm::RootDef(ctx, OkPtr); } __except (EXCEPTION_EXECUTE_HANDLER) { def = nullptr; }
    g_q.Add(ctx, def);
    if (InterlockedIncrement(&g_pushRefused) <= 8)
    {
        char nm[64];
        Note(act == sgm::PUSH_RAISE ? "variable push refused at the u8 limit: the running script is stopped" :
             act == sgm::PUSH_DROP ? "variable push dropped at the u8 limit (a push into a script that is not running); quarantined" :
                                     "variable stack at the u8 limit (a push into a script that is not running); quarantined",
             SafeName(ctx, nm, sizeof nm), ctx);
    }
    if (act == sgm::PUSH_RAISE) RaiseException(sgm::PUSH_CODE, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    if (act == sgm::PUSH_DROP) { InterlockedIncrement(&g_pushDropped); return; }
    reinterpret_cast<PushFn>(g_pushStub + 6)(ctx, entry, name);       // the stub's continuation = the original push
}

// The push guard: `jmp stub` over the push's first instruction (5 bytes). Bytes checked first.
static bool InstallPushGuard(uintptr_t base)
{
    uint8_t* site = reinterpret_cast<uint8_t*>(base + sgm::PUSH_RVA);
    bool same = false;
    __try { same = std::memcmp(site, sgm::kPushPrologue, sizeof sgm::kPushPrologue) == 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { same = false; }
    if (!same) { Log("  scriptguard   push guard REFUSED: the push's first bytes are not the expected ones (another hook?)\n"); return false; }
    if (!g_stubPage) g_stubPage = AllocNear(base);
    if (!g_stubPage || g_stubUsed + (int)sgm::PUSH_STUB_MAX > 0x1000) { Log("  scriptguard   push guard REFUSED: no stub memory\n"); return false; }
    uint8_t* stub = g_stubPage + g_stubUsed;
    g_stubUsed += (int)sgm::PUSH_STUB_MAX;
    sgm::BuildPushStub(stub, base + sgm::PUSH_RVA + sgm::PUSH_LEN, reinterpret_cast<uint64_t>(&PushRefused));
    FlushInstructionCache(GetCurrentProcess(), stub, sgm::PUSH_STUB_MAX);
    const intptr_t d = reinterpret_cast<intptr_t>(stub) - (reinterpret_cast<intptr_t>(site) + 5);
    if (d < INT32_MIN || d > INT32_MAX) { Log("  scriptguard   push guard REFUSED: stub out of rel32 range\n"); return false; }
    g_pushStub = stub;
    // 0x140654110 is 16-byte aligned: the 5-byte jmp goes in with one aligned 8-byte store (bytes 5..7 unchanged)
    uint8_t jmp[8];
    std::memcpy(jmp, site, 8);
    jmp[0] = 0xE9; const int32_t rel = static_cast<int32_t>(d); std::memcpy(jmp + 1, &rel, 4);
    LONG64 v; std::memcpy(&v, jmp, 8);
    DWORD old = 0;
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(site), v);
    VirtualProtect(site, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 8);
    Log("  scriptguard   push guard on: a variable push at count >= %u is refused (rva 0x%llX -> stub %p)\n",
        sgm::PUSH_LIMIT, (unsigned long long)sgm::PUSH_RVA, (void*)stub);
    return true;
}

static void Init(uintptr_t base, bool enable)
{
    if (!enable) { Log("  scriptguard   off ([general] script_guard = 0)\n"); return; }
    for (const Expect& e : kExpect)
    {
        bool same = false;
        __try { same = std::memcmp(reinterpret_cast<const void*>(base + e.rva), e.b, e.n) == 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { same = false; }
        if (!same) { Log("  scriptguard   REFUSED: the script VM bytes at rva 0x%llX are not the expected ones\n", (unsigned long long)e.rva); return; }
    }
    g_q.Clear(); g_census.Clear();
    g_runPatch.replacement = reinterpret_cast<void*>(&Run);
    g_on = ApplyPatch(base, g_runPatch);
    if (g_on) g_pushOn = InstallPushGuard(base);
    Log("  scriptguard   %s: level-script runs named, counted and fault-contained (Notes 117)\n", g_on ? "on" : "OFF");
}

// From the world update: the census every 5 minutes when it changed, and the guard counts.
static void Tick(double t)
{
    if (!g_on) return;
    static double s_next = 300.0;
    static LONG s_said[3] = { 0, 0, 0 };
    const LONG now[3] = { g_caught, g_refused + g_pushRefused, g_skipped };
    if (now[0] != s_said[0] || now[1] != s_said[1])
    {
        Log("!!! scriptguard at %.1f s: %ld fault(s) contained, %ld broken script(s) not run, %ld quarantined run(s) skipped; last: %s\n",
            t, now[0], now[1], now[2], g_last);
        s_said[0] = now[0]; s_said[1] = now[1]; s_said[2] = now[2];
    }
    if (t < s_next) return;
    s_next = t + 300.0;
    int top = -1, topVars = -1;
    for (int i = 0; i < g_census.n; ++i) if (g_census.row[i].vars > topVars) { topVars = g_census.row[i].vars; top = i; }
    if (top < 0) return;
    Log("    scriptguard: %d level scripts seen; deepest variable stack %u (%s), contained faults %ld\n",
        g_census.n, g_census.row[top].vars, g_census.row[top].name, g_caught);
}

} // namespace sg
