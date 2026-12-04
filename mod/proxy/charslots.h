// =============================================================================================
//  charslots.h - the engine's character-definition registry: 0x400 -> 0x800 definitions (Notes 80).
//
//  At start-up (LoadPermData_Main, call 0x140A33196) LegoCharacters (*0x1417EBD38) counts every character
//  definition the loaded projects list (the .cpj "Char Def" lists: minifigs, and the mod's DIY cars / planes /
//  animals), CLAMPS the count to 0x400 (0x140835DAE / 0x140835DBA) and builds two heap arrays of that size
//  (+0x118: 8 B per definition, *0x141C7CBA0: 0x278 B per definition). Definitions past #1024 are silently
//  never registered. The modded game registers 1,005 (lcudrive census, 11-27), so 19 are left.
//
//  Only five more places assume 1,024: three `cmp idx, 0x3FF; ja` bounds in front of the lookups
//  (0x14079FDEF, 0x1407A02E4, 0x14088A385), and the clamp's two immediates. The arrays are sized from the
//  count, a definition keeps its index as a signed 16-bit value (entry+8), and no 10-bit mask, 0x400-sized
//  static or stack array, or save table indexed by definition was found (Notes 80 §2). The patch also fixes the
//  lookup's off-by-one (0x140835035 `jg` -> `jge`: index == count read one entry past the table).
//
//  Code immediates only, no new memory. It runs from the proxy's DllMain like levelslots.h (any time before
//  0x140835D20 would do; DllMain is long before). All or nothing: time stamp, image size and every field's stock
//  value are checked first; the registry pointer must still be null. A file named `lcu_stock_char_table.txt`
//  beside the proxy switches it off. Result in LCU_CHAR_SLOTS. Only kernel32 calls (loader lock).
// =============================================================================================
#pragma once
#include "charslots_table.h"

namespace cslots {

static int g_state = 0;   // 0 not tried, 1 applied, -1 switched off, -2 not this exe / too late, -4 write failed

static bool SwitchedOff(HINSTANCE self)
{
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(self, p, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 32) return false;
    int cut = -1;
    for (DWORD i = 0; i < n; ++i) if (p[i] == L'\\' || p[i] == L'/') cut = static_cast<int>(i);
    if (cut < 0) return false;
    p[cut + 1] = 0;
    lstrcatW(p, L"lcu_stock_char_table.txt");
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static bool WriteField(unsigned char* f, unsigned v)
{
    DWORD old = 0;
    if (!VirtualProtect(f, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    *reinterpret_cast<unsigned*>(f) = v;
    VirtualProtect(f, 4, old, &old);
    return true;
}

static int ApplyTo(unsigned char* base)
{
    if (!base) return g_state = -2;
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return g_state = -2;
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != kStamp ||
        nt->OptionalHeader.SizeOfImage != kImageSize) return g_state = -2;
    const int nf = static_cast<int>(sizeof(kFields) / sizeof(kFields[0]));
    for (int i = 0; i < nf; ++i)
        if (*reinterpret_cast<const unsigned*>(base + kFields[i].rva) != kFields[i].old) return g_state = -2;
    if (*reinterpret_cast<void* const*>(base + kRvaRegistry) != nullptr) return g_state = -2;   // too late: leave it stock

    bool ok = true;
    for (int i = 0; i < nf && ok; ++i) ok = WriteField(base + kFields[i].rva, kFields[i].neu);
    if (!ok)
    {
        for (int i = 0; i < nf; ++i) WriteField(base + kFields[i].rva, kFields[i].old);   // never leave it half-applied
        return g_state = -4;
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    return g_state = 1;
}

static int Apply(HINSTANCE self)
{
    if (g_state) return g_state;
    if (SwitchedOff(self)) return g_state = -1;
    return ApplyTo(reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)));
}

} // namespace cslots
