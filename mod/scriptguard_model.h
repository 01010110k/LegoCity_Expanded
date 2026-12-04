// =============================================================================================
//  scriptguard_model.h - [scriptcrash1 2026-12-02] the pure part of scriptguard.h: how a running .sf script
//  (ScriptContext) is read, when it counts as broken, the quarantine and the per-script census.
//  No game globals here, so Drive\staging\scriptcrash1\scriptguard_harness.cpp runs it against fake contexts.
//
//  ScriptContext (ctor 0x140653160, run 0x140654580) - every offset below is checked against the exe's own
//  instructions by scriptguard.h before anything is installed [P]:
//    +0x18  the ScriptManager                     (0x14065319F)
//    +0x20  run state: 8 = idle (run returns at once), 9 = finished (the manager deletes it)   (0x14065459F)
//    +0x30  variable stack {ptr, u8 cap +0x38, u8 count +0x39}, 24-byte entries {SVar*, name, 0}  (0x140654122)
//    +0x50  scope stack    {ptr, u8 cap +0x58, u8 count +0x59}, 8-byte entries (scope*)        (0x1406540C6)
//  scope (0x50 B, 0x140659D40): +8 = its definition.  The root definition (kind byte +0x3A == 6, 0x14065322F)
//  is built by 0x140659C20 with +0x40 = the .sf file object and +0x48 = the script's name (a heap copy of the
//  file's base name, 0x140659C86).  So: name = scopes[0] -> +8 -> +0x48.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>
#ifdef _MSC_VER
#include <windows.h>
#endif

namespace sgm {

static const uintptr_t CTX_STATE = 0x20, CTX_VARS = 0x30, CTX_VCAP = 0x38, CTX_VCNT = 0x39;
static const uintptr_t CTX_SCOPES = 0x50, CTX_SCAP = 0x58, CTX_SCNT = 0x59;
static const uintptr_t SCOPE_DEF = 0x08, DEF_KIND = 0x3A, DEF_NAME = 0x48;
static const uint8_t   ROOT_KIND = 6;
static const int       STATE_IDLE = 8, STATE_DONE = 9;
static const int       WARN_VARS = 200;     // census: say so when a script gets this close to the u8 wrap (255)
// [flycrash1 2026-12-03] a runaway stack is stopped BEFORE the u8 count wraps. The grow keeps the cap byte at 254
// (0x140654527: 510 entries, byte 0xFE), so a push at count 255 wraps it to 0 and the next pushes overwrite the
// globals' slots (index 0..) - stale SVars then get their refcount bumped / dropped = ScriptMemory pool corruption.
// 12-03 12:09 session: Train_Setup went 101 -> 208 vars (scopes 104) at Fresco Quay and wrapped one run later.
// Stock maximum 140, mod scripts 165 (sfvars.py), Train_Setup's usual peak 101: 200 / 120 leave headroom both ways.
static const int       STOP_VARS = 200, STOP_SCOPES = 120;

typedef bool (*PtrOkFn)(const void*);

static inline bool DefaultPtrOk(const void* p)
{
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && (v & 7) == 0;
}

// The script's name ("level_franticfares" ...) or nullptr. Never faults on a sane pointer chain; the caller
// still wraps it in __try (the chain is heap memory of a script that may be the broken one).
static const char* ScriptName(const uint8_t* ctx, PtrOkFn ok = DefaultPtrOk)
{
    if (!ok(ctx)) return nullptr;
    const uint8_t cnt = ctx[CTX_SCNT];
    uint8_t* const* scopes = *reinterpret_cast<uint8_t* const*const*>(ctx + CTX_SCOPES);
    if (cnt == 0 || !ok(scopes)) return nullptr;
    const uint8_t* scope = scopes[0];
    if (!ok(scope)) return nullptr;
    const uint8_t* def = *reinterpret_cast<const uint8_t* const*>(scope + SCOPE_DEF);
    if (!ok(def) || def[DEF_KIND] != ROOT_KIND) return nullptr;
    const char* name = *reinterpret_cast<const char* const*>(def + DEF_NAME);
    const uintptr_t v = reinterpret_cast<uintptr_t>(name);
    if (v < 0x10000 || v >= 0x00007FFFFFFFFFFFull) return nullptr;
    return name;
}

// The root definition: the identity of a context (a new context at a recycled address has another one).
static const void* RootDef(const uint8_t* ctx, PtrOkFn ok = DefaultPtrOk)
{
    if (!ok(ctx) || ctx[CTX_SCNT] == 0) return nullptr;
    uint8_t* const* scopes = *reinterpret_cast<uint8_t* const*const*>(ctx + CTX_SCOPES);
    if (!ok(scopes) || !ok(scopes[0])) return nullptr;
    return *reinterpret_cast<const void* const*>(scopes[0] + SCOPE_DEF);
}

// Before a run: is the context visibly broken? 0 = fine, else a reason code (Why()).
//   1 the variable count is above its capacity (a u8 wrap or a stomped context)
//   2 the scope count is above its capacity
//   3 a non-empty stack with a bad array pointer
//   4 a runaway stack: count at STOP_VARS / STOP_SCOPES - one more run could wrap the u8 (flycrash1)
static int Check(const uint8_t* ctx, PtrOkFn ok = DefaultPtrOk)
{
    const uint8_t vcap = ctx[CTX_VCAP], vcnt = ctx[CTX_VCNT], scap = ctx[CTX_SCAP], scnt = ctx[CTX_SCNT];
    if (vcnt > vcap) return 1;
    if (scnt > scap) return 2;
    if (vcnt && !ok(*reinterpret_cast<void* const*>(ctx + CTX_VARS))) return 3;
    if (scnt && !ok(*reinterpret_cast<void* const*>(ctx + CTX_SCOPES))) return 3;
    if (vcnt >= STOP_VARS || scnt >= STOP_SCOPES) return 4;
    return 0;
}
static const char* Why(int r)
{
    switch (r)
    {
    case 1: return "variable count above its capacity (u8 wrap / stomped)";
    case 2: return "scope count above its capacity (u8 wrap / stomped)";
    case 3: return "a stack array pointer is bad";
    case 4: return "runaway variable / scope stack, stopped before the u8 count wraps";
    case 5: return "access violation inside the script VM";
    case 6: return "variable push refused at the u8 limit (push guard)";
    default: return "ok";
    }
}

// ---- the push guard (flycrash1 2026-12-03): the variable count can never wrap -----------------------------
// The variable push 0x140654110 (ctx, SVar*, name) has no bound: at count 255 the u8 wraps to 0 and the next
// pushes overwrite the globals' slots. Its first instruction (mov [rsp+8], rbx: 5 bytes, no rip-relative
// operand) is replaced by `jmp stub`; the stub is
//      cmp byte ptr [rcx+0x39], PUSH_LIMIT ; jae refused
//      mov [rsp+8], rbx                     ; the displaced instruction
//      jmp qword ptr [rip+0] ; <exe+0x654115>
//  refused:
//      mov rax, <Refused> ; jmp rax         ; entered with the push's own arguments and return address
// so a normal push costs one compare and one not-taken branch. Refused() decides (PushDecide):
//   the pushing context is the one the guarded run is running -> raise PUSH_CODE: RunGuarded catches it, the
//     run ends, the context is quarantined (as for an access violation);
//   another context (a ScriptNotify / hotspot callback pushing into it) -> it is quarantined; the push itself
//     still happens below 254 (the caller expects it), and is dropped at 254+ (the u8 would wrap): a quarantined
//     context is never run again, and dropping the push also skips its refcount increment, so nothing leaks.
static const uint8_t  PUSH_LIMIT = 250;
static const uint32_t PUSH_CODE = 0xE0534701;       // 'SG' + 01: a software exception, never a hardware one
static const uintptr_t PUSH_RVA = 0x654110, PUSH_LEN = 5, PUSH_STUB_MAX = 48;
static const uint8_t  kPushPrologue[15] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x40 };
enum { PUSH_OK = 0, PUSH_RAISE = 1, PUSH_FLAG = 2, PUSH_DROP = 3 };

static int PushDecide(uint8_t count, bool pushingRunningCtx)
{
    if (count < PUSH_LIMIT) return PUSH_OK;
    if (pushingRunningCtx) return PUSH_RAISE;
    return count < 254 ? PUSH_FLAG : PUSH_DROP;
}

// Writes the stub (see above) to out; cont = the address of the push's second instruction (exe+0x654115),
// refused = the C++ handler. Returns the byte count (<= PUSH_STUB_MAX). Offsets: cmp 0..3, jae 4..5,
// mov 6..10, jmp [rip] 11..16 + imm64 17..24, refused 25: mov rax 25..34, jmp rax 35..36.
static int BuildPushStub(uint8_t* out, uint64_t cont, uint64_t refused)
{
    int k = 0;
    const uint8_t cmp[4] = { 0x80, 0x79, 0x39, PUSH_LIMIT };        // cmp byte ptr [rcx+0x39], imm8
    std::memcpy(out + k, cmp, 4); k += 4;
    out[k++] = 0x73; out[k++] = 25 - 6;                              // jae refused
    std::memcpy(out + k, kPushPrologue, 5); k += 5;                  // mov [rsp+8], rbx
    const uint8_t jmpm[6] = { 0xFF, 0x25, 0, 0, 0, 0 };              // jmp qword ptr [rip+0]
    std::memcpy(out + k, jmpm, 6); k += 6;
    std::memcpy(out + k, &cont, 8); k += 8;
    out[k++] = 0x48; out[k++] = 0xB8; std::memcpy(out + k, &refused, 8); k += 8;   // mov rax, imm64
    out[k++] = 0xFF; out[k++] = 0xE0;                                // jmp rax
    return k;
}

// ---- quarantine: a context that faulted (or failed Check) is never run again ----------------------------
struct Quarantine
{
    enum { N = 64 };
    const void* ctx[N];
    const void* def[N];
    int n;
    void Clear() { n = 0; }
    bool Has(const void* c, const void* d) const
    {
        for (int i = 0; i < n; ++i) if (ctx[i] == c && def[i] == d) return true;
        return false;
    }
    void Add(const void* c, const void* d)
    {
        if (Has(c, d)) return;
        if (n == N) { std::memmove(ctx, ctx + 1, sizeof(ctx[0]) * (N - 1)); std::memmove(def, def + 1, sizeof(def[0]) * (N - 1)); --n; }
        ctx[n] = c; def[n] = d; ++n;
    }
};

// ---- census: the deepest variable / scope stack seen per script name --------------------------------------
struct Census
{
    enum { N = 160, NAME = 48 };
    struct Row { char name[NAME]; uint8_t vars, scopes, saidVars; uint32_t runs; };
    Row row[N];
    int n;
    void Clear() { n = 0; }
    Row* Find(const char* name)
    {
        for (int i = 0; i < n; ++i) if (std::strncmp(row[i].name, name, NAME - 1) == 0) return &row[i];
        if (n == N) return nullptr;
        Row& r = row[n++];
        std::memset(&r, 0, sizeof r);
        for (int k = 0; k < NAME - 1 && name[k]; ++k) r.name[k] = name[k];
        return &r;
    }
    // returns true when this script newly crossed WARN_VARS (the caller logs it)
    bool Note(const char* name, uint8_t vars, uint8_t scopes)
    {
        Row* r = Find(name);
        if (!r) return false;
        ++r->runs;
        if (vars > r->vars) r->vars = vars;
        if (scopes > r->scopes) r->scopes = scopes;
        if (r->vars >= WARN_VARS && r->saidVars < WARN_VARS) { r->saidVars = r->vars; return true; }
        return false;
    }
};

// ---- the guarded run ---------------------------------------------------------------------------------------
typedef int(__fastcall* RunFn)(uint8_t* ctx, uint8_t flag);

struct Fault { uintptr_t rip; uintptr_t addr; uint32_t code; };

// Runs fn(ctx, flag); an access violation raised by code inside [lo, hi) (the exe image) is caught: the run
// returns STATE_IDLE (the stock "nothing to do" result, never 9 = delete) and *faulted = true. A fault anywhere
// else (our own DLL, the system) is not ours to hide and goes on up as before.
#ifdef _MSC_VER
static int FaultFilter(unsigned code, void* epv, uintptr_t lo, uintptr_t hi, Fault* out)
{
    EXCEPTION_POINTERS* ep = static_cast<EXCEPTION_POINTERS*>(epv);
    if (code == PUSH_CODE)          // the push guard raised it (RaiseException: the address is in KernelBase)
    {
        out->rip = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress); out->code = code; out->addr = 0;
        return EXCEPTION_EXECUTE_HANDLER;
    }
    if (code != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t rip = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
    if (rip < lo || rip >= hi) return EXCEPTION_CONTINUE_SEARCH;
    out->rip = rip; out->code = code;
    out->addr = ep->ExceptionRecord->NumberParameters >= 2 ? static_cast<uintptr_t>(ep->ExceptionRecord->ExceptionInformation[1]) : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
static int RunGuarded(RunFn fn, uint8_t* ctx, uint8_t flag, uintptr_t lo, uintptr_t hi, bool* faulted, Fault* f)
{
    *faulted = false;
    __try { return fn(ctx, flag); }
    __except (FaultFilter(GetExceptionCode(), GetExceptionInformation(), lo, hi, f))
    {
        *faulted = true;
        return STATE_IDLE;
    }
}
#endif

} // namespace sgm
