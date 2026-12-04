// =============================================================================================
//  replay_model.h - [replay1] replay completed side missions: the pure part (no game memory
//  access of its own; the harness runs all of it). Notes\84-replay-side-missions.md.
//
//  What a "gate" is [P, exe + lcu.lego_city.jobleveltree]: a side-mission job starts when its
//  JobScheduleComponent condition holds; for all 76 jobs in replay_table.h that condition contains
//      ValueCompare(<the job>, bCompleted, op 0 (==), constant false)
//  ValueCompare object (vtable 0x140C483C8, Load 0x1400E2960): +8 = the LIVE JobValue (the save's
//  value, 0x1400D9770 lookup), +0x10 = its own constant JobValue (same type), +0x18 = op byte.
//  JobValue_Bool compare 0x1400D9110: op 0 ==, op 1 !=.  The scheduler (0x1400E2CA0) evaluates a
//  job's condition only while the job is NOT running and only to START it; it never stops a job.
//
//  Replay = answer "true" for exactly those gates while the live value is true (completed). The
//  live value is never written: what the save holds does not change. Everything else in the start
//  condition (tile loaded, story progress, super builds built) still has to hold.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>
#include "replay_table.h"

namespace rpl {

static const uint32_t KIND_ALL = (1u << F_COUNT) - 1u;

static char LowerC(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

// "all" | "none" | a list of family names (street, boat, freerun, theft, robber, gang) separated by
// commas, spaces, '+' or ';'. Unknown words are ignored (*bad counts them). Empty = all.
static uint32_t ParseKinds(const char* s, int* bad = nullptr)
{
    if (bad) *bad = 0;
    if (!s) return KIND_ALL;
    uint32_t m = 0; bool any = false;
    char w[24];
    for (const char* p = s; ; )
    {
        while (*p == ',' || *p == ' ' || *p == '+' || *p == ';' || *p == '\t') ++p;
        if (!*p) break;
        int n = 0;
        while (*p && *p != ',' && *p != ' ' && *p != '+' && *p != ';' && *p != '\t') { if (n < 23) w[n++] = LowerC(*p); ++p; }
        w[n] = 0; any = true;
        if (!std::strcmp(w, "all")) { m = KIND_ALL; continue; }
        if (!std::strcmp(w, "none")) continue;
        int f = -1;
        for (int i = 0; i < F_COUNT; ++i) if (!std::strcmp(w, kFamilyIni[i])) f = i;
        if (f >= 0) m |= 1u << f; else if (bad) ++*bad;
    }
    return any ? m : KIND_ALL;
}

// The decision, on values the caller read out of the ValueCompare and its two JobValues.
// family = the job's family from the set (-1 = not one of the 76).  true = answer "the gate holds".
struct Gate
{
    uint8_t  op;          // ValueCompare +0x18
    bool     liveBool;    // live JobValue is a JobValue_Bool
    uint32_t liveName;    // live JobValue +0xC (FNV-1 of the value name)
    uint8_t  live;        // live JobValue +0x10
    bool     constBool;   // the constant JobValue is a JobValue_Bool
    uint8_t  konst;       // constant +0x10
};
static bool Opens(bool on, const Gate& g, int family, uint32_t kinds)
{
    if (!on || family < 0 || family >= F_COUNT) return false;
    if (!(kinds & (1u << family))) return false;
    if (g.op != 0 || !g.liveBool || !g.constBool) return false;     // only "== <bool>"
    if (g.liveName != kBCompleted || g.konst != 0) return false;     // only "bCompleted == false"
    return g.live != 0;                                              // not completed: the game's own answer is already true
}

// The set of live bCompleted JobValues of the 76 jobs, sorted by address (binary search in the hook).
struct Entry { uintptr_t ptr; int16_t job; };
struct Set
{
    Entry    e[kJobCount];
    int      n = 0;
    int      completed = 0;   // of the found, how many are completed (value != 0)
    uint64_t gen = 0;         // the job table it was built from (entries pointer ^ count << 48)
};

static int Find(const Set& s, uintptr_t p)
{
    int lo = 0, hi = s.n - 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) >> 1;
        if (s.e[mid].ptr == p) return s.e[mid].job;
        if (s.e[mid].ptr < p) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

static int JobOfHash(uint32_t h)
{
    for (int i = 0; i < kJobCount; ++i) if (kJobs[i].hash == h) return i;   // 76 entries; only at build time
    return -1;
}

// Build the set from the job table (JobSystem + 0xE0: entries, count; entry 0x18 bytes: u32 FNV-1(path)
// at +0, JobValue** at +8, u16 count at +0x10; JobValue: vtable +0, u32 FNV-1(name) +0xC, byte +0x10).
// ok(p) = p is a readable pointer; vtBool = the JobValue_Bool vtable address. Returns the number found.
// The caller guards the reads (SEH in the game).
template <class OkFn>
static int Build(Set& s, const uint8_t* entries, uint32_t count, uintptr_t vtBool, OkFn ok)
{
    s.n = 0; s.completed = 0;
    s.gen = reinterpret_cast<uintptr_t>(entries) ^ (static_cast<uint64_t>(count) << 48);
    if (!ok(entries) || count == 0 || count > 8192) return 0;
    for (uint32_t i = 0; i < count && s.n < kJobCount; ++i)
    {
        const uint8_t* e = entries + 0x18ull * i;
        uint32_t h; std::memcpy(&h, e, 4);
        const int job = JobOfHash(h);
        if (job < 0) continue;
        const uint8_t* const* vals; std::memcpy(&vals, e + 8, sizeof(vals));
        uint16_t nv; std::memcpy(&nv, e + 0x10, 2);
        if (!ok(vals) || nv == 0 || nv > 1024) continue;
        for (uint16_t j = 0; j < nv; ++j)
        {
            const uint8_t* v = vals[j];
            if (!ok(v)) continue;
            uint32_t name; std::memcpy(&name, v + 0xC, 4);
            uintptr_t vt; std::memcpy(&vt, v, sizeof(vt));
            if (name != kBCompleted || vt != vtBool) continue;
            bool dup = false;
            for (int k = 0; k < s.n; ++k) if (s.e[k].job == job) dup = true;
            if (dup) break;
            s.e[s.n].ptr = reinterpret_cast<uintptr_t>(v); s.e[s.n].job = static_cast<int16_t>(job); ++s.n;
            if (v[0x10]) ++s.completed;
            break;
        }
    }
    for (int a = 1; a < s.n; ++a)                                   // insertion sort by address (n <= 76)
    {
        const Entry t = s.e[a]; int b = a - 1;
        while (b >= 0 && s.e[b].ptr > t.ptr) { s.e[b + 1] = s.e[b]; --b; }
        s.e[b + 1] = t;
    }
    return s.n;
}

} // namespace rpl
