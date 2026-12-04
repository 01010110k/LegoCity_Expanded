// =============================================================================================
//  avoidslots.h - the engine's AI avoidance table: 64 -> 128 places (Notes 115 section 7).
//
//  MechAIAvoidanceSystem (*0x1417EC780, built once during the game's start-up) keeps every avoidable actor -
//  traffic, players, their cars, every character - in ONE fixed pool of 64 places. A traffic car that finds the
//  pool full never stops for anything and nothing stops for it; with the mod's people and cars the city reaches
//  64. The system object (0x5DC0 B) and its sweep-and-prune are rewritten for 128 places: the pool doubles, and
//  everything behind it (endpoint arrays, 8,128 pair records, the 128 x 128 pair bit matrix, the active list and
//  hash, the neighbour-query result) moves up; the object becomes 0x13E40 B. 169 in-place edits (100 displacements,
//  45 bounds / masks / loop counts with their jae -> ja / jb -> jbe), plus one call redirected to a 128-slot copy
//  of the hash insert (the original is shared with a 64-slot set elsewhere and stays as it is).
//  Table and the reasons for every site: Tools\slots\gen_avoid_table.py -> avoidslots_table.h.
//  Verified offline by running the game's own code, patched, in an emulator (Tools\slots\test_avoid_emu.py).
//
//  Like levelslots.h it MUST run before the system is built: from the proxy's DllMain (before the exe's entry).
//  Switch: lcudrive.ini [traffic] avoid_places (64 = stock, more = 128; read from the ini beside lcudrive.dll,
//  i.e. beside this proxy when lcudrive.dll is there, else the toolkit's Drive folder). All or nothing: time
//  stamp, image size, every byte's stock value, the copied function and the call site are checked, and the
//  system pointer must still be null; any mismatch leaves the game stock. Result in LCU_AVOID_PLACES for
//  lcudrive's log. Only kernel32 calls (loader lock).
// =============================================================================================
#pragma once
#include "avoidslots_table.h"

namespace aslots {

static int g_state = 0;   // 0 not tried, 1 applied, -1 stock by the ini, -2 not this exe / too late, -3 no memory near, -4 write failed
static unsigned char* g_stub = nullptr;

// [release1] The public build (LCU_RELEASE) has no toolkit fallback: it reads <game>\LCUMod\lcudrive.ini when
// <game>\LCUMod\lcudrive.dll exists (the installer's layout, the DLL the proxy loads first), else the ini beside
// this proxy when lcudrive.dll is there; with neither the game stays stock (64).
#ifndef LCU_RELEASE
static const wchar_t* kToolkitIni = L"C:\\LCU-Modding\\Drive\\lcudrive.ini";
#endif

// [traffic] avoid_places from the ini lcudrive.dll will read (the proxy loads lcudrive.dll from beside itself first)
static int IniPlaces(HINSTANCE self)
{
    wchar_t p[MAX_PATH];
#ifndef LCU_RELEASE
    const wchar_t* ini = kToolkitIni;
#else
    const wchar_t* ini = nullptr;
#endif
    DWORD n = GetModuleFileNameW(self, p, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 32)
    {
        int cut = -1;
        for (DWORD i = 0; i < n; ++i) if (p[i] == L'\\' || p[i] == L'/') cut = static_cast<int>(i);
        if (cut >= 0)
        {
            // [release1] <game>\LCUMod\lcudrive.dll first: the proxy loads that one first, so its ini decides
            p[cut + 1] = 0; lstrcatW(p, L"LCUMod\\lcudrive.dll");
            if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { p[cut + 1] = 0; lstrcatW(p, L"LCUMod\\lcudrive.ini"); ini = p; }
            else
            {
                p[cut + 1] = 0; lstrcatW(p, L"lcudrive.dll");
                if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { p[cut + 1] = 0; lstrcatW(p, L"lcudrive.ini"); ini = p; }
            }
        }
    }
    if (!ini) return 64;
    return static_cast<int>(GetPrivateProfileIntW(L"traffic", L"avoid_places", 64, ini));
}

static bool Put(unsigned char* f, const unsigned char* v, int n)
{
    DWORD old = 0;
    if (!VirtualProtect(f, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    for (int i = 0; i < n; ++i) f[i] = v[i];
    VirtualProtect(f, n, old, &old);
    return true;
}

// executable memory within rel32 reach of the call site
static unsigned char* AllocNear(unsigned char* base, unsigned imageSize, SIZE_T bytes)
{
    SYSTEM_INFO si; GetSystemInfo(&si);
    const ULONG_PTR gran = si.dwAllocationGranularity;
    const ULONG_PTR b = reinterpret_cast<ULONG_PTR>(base) & ~(gran - 1);
    for (ULONG_PTR off = gran; off < 0x70000000ull; off += gran)
    {
        void* q = VirtualAlloc(reinterpret_cast<void*>(b + imageSize + off), bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!q && b > off) q = VirtualAlloc(reinterpret_cast<void*>(b - off), bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (q) return static_cast<unsigned char*>(q);
    }
    return nullptr;
}

static int ApplyTo(unsigned char* base)
{
    if (!base) return g_state = -2;
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return g_state = -2;
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != kStamp ||
        nt->OptionalHeader.SizeOfImage != kImageSize) return g_state = -2;

    const int np = static_cast<int>(sizeof(kPatches) / sizeof(kPatches[0]));
    // 1. every byte stock, the copied function stock, the call site the stock call, the system not built yet
    for (int i = 0; i < np; ++i)
        for (int k = 0; k < kPatches[i].n; ++k)
            if (base[kPatches[i].rva + k] != kPatches[i].old[k]) return g_state = -2;
    for (unsigned k = 0; k < sizeof(kStubStock); ++k) if (base[kStubSrc + k] != kStubStock[k]) return g_state = -2;
    if (base[kCallSite] != 0xE8 || *reinterpret_cast<const int*>(base + kCallSite + 1) != kCallRelStock) return g_state = -2;
    if (*reinterpret_cast<void* const*>(base + kRvaSys) != nullptr) return g_state = -2;   // too late: leave it stock

    // 2. the 128-slot hash insert, near enough for the call's rel32
    unsigned char* stub = AllocNear(base, kImageSize, 0x1000);
    if (!stub) return g_state = -3;
    const __int64 rel = stub - (base + kCallSite + 5);
    if (rel < -0x7FFFFFF0ll || rel > 0x7FFFFFF0ll) { VirtualFree(stub, 0, MEM_RELEASE); return g_state = -3; }
    for (unsigned k = 0; k < sizeof(kStub); ++k) stub[k] = kStub[k];
    for (unsigned k = sizeof(kStub); k < 0x40 + sizeof(kStub); ++k) stub[k] = 0xCC;
    DWORD op = 0;
    if (!VirtualProtect(stub, 0x1000, PAGE_EXECUTE_READ, &op)) { VirtualFree(stub, 0, MEM_RELEASE); return g_state = -4; }

    // 3. write (only the loader's thread is alive)
    bool ok = true;
    for (int i = 0; i < np && ok; ++i) ok = Put(base + kPatches[i].rva, kPatches[i].neu, kPatches[i].n);
    if (ok)
    {
        const int r = static_cast<int>(rel);
        ok = Put(base + kCallSite + 1, reinterpret_cast<const unsigned char*>(&r), 4);
    }
    if (!ok)
    {
        // a half-rewritten system is the one state that must never run: everything back
        for (int i = 0; i < np; ++i) Put(base + kPatches[i].rva, kPatches[i].old, kPatches[i].n);
        Put(base + kCallSite + 1, reinterpret_cast<const unsigned char*>(&kCallRelStock), 4);
        VirtualFree(stub, 0, MEM_RELEASE);
        return g_state = -4;
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    g_stub = stub;
    return g_state = 1;
}

static int Apply(HINSTANCE self)
{
    if (g_state) return g_state;
    if (IniPlaces(self) <= 64) return g_state = -1;
    return ApplyTo(reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)));
}

} // namespace aslots
