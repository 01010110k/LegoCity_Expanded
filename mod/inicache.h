// =============================================================================================
//  inicache.h - [stream3 2026-11-30] lcudrive.ini read from memory, not re-parsed on every call (Notes 95 section 7).
//
//  Windows' GetPrivateProfileString / Int open and parse the WHOLE file on every call, under one process-wide lock
//  (BaseDllReadWriteIniFile). lcudrive.ini is ~1,500 lines; the modules re-read settings while playing (view distance
//  every 2 s, config reloads on the hotkey thread ...). On 11-30 a fast flight showed GetPrivateProfileStringA in 20 %
//  of the hitch samples and one 23.6 ms ring-pass hook (its 2-second ini read), and a reader on one thread waits for a
//  whole config parse on another (the lock).
//
//  Here a file is parsed once into a table and served from memory; it is parsed again only when its write time or size
//  changes (checked at most every 0.5 s per file, one GetFileAttributesEx). The rules are the API's: section and key
//  names case-insensitive, the first matching section and the first matching key win, the value is the text after the
//  first '=' with blanks trimmed at both ends and one pair of enclosing quotes (" or ') removed, inline "; comments" stay
//  part of the value (the callers parse numbers with atof / atoi). Int: optional sign, 0x hex or decimal digits.
//  Anything else (null section or key = enumeration, a file name without a folder, a UTF-16 file, sections) goes to
//  the real API unchanged. WritePrivateProfileStringA goes to the API and drops the cached copy.
//  The harness checks every key of the real lcudrive.ini against the API (test\stream_harness.cpp).
//  Included by lcudrive.cpp before every other module: the three macros at the end route all of them through here.
// =============================================================================================
#pragma once
#include <windows.h>
#include <string>
#include <unordered_map>
#include <cstring>

namespace inic {

struct File
{
    std::string path;                                   // as given (case kept), compared case-insensitively
    std::unordered_map<std::string, std::string> kv;    // "section\x01key" (lower case) -> value
    FILETIME mt = {};
    ULONGLONG size = 0, nextCheck = 0;
    bool ok = false;                                    // parsed; false = use the real API for this file
    bool exists = false;
};
static SRWLOCK g_lock = SRWLOCK_INIT;
static File* g_files[8] = {};
static int g_nFiles = 0;
static volatile LONG g_parses = 0, g_hits = 0, g_passes = 0;

static inline char Lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
static inline bool Blank(char c) { return c == ' ' || c == '\t'; }

static std::string Key(const char* sec, const char* key)
{
    std::string k;
    for (const char* p = sec; *p; ++p) k += Lower(*p);
    k += '\x01';
    for (const char* p = key; *p; ++p) k += Lower(*p);
    return k;
}

// Parse a whole ini text into kv (first section / first key win).
static void Parse(const char* d, size_t n, std::unordered_map<std::string, std::string>& kv)
{
    kv.clear();
    std::string sec; bool haveSec = false;
    std::unordered_map<std::string, bool> seenSec;
    bool skipSec = false;                               // a later copy of a section that already appeared
    size_t i = 0;
    while (i < n)
    {
        size_t e = i; while (e < n && d[e] != '\n' && d[e] != '\r') ++e;
        size_t a = i, b = e;
        while (a < b && Blank(d[a])) ++a;
        while (b > a && Blank(d[b - 1])) --b;
        if (a < b && d[a] == '[')
        {
            size_t c = a + 1; while (c < b && d[c] != ']') ++c;
            size_t s0 = a + 1, s1 = c;
            while (s0 < s1 && Blank(d[s0])) ++s0;
            while (s1 > s0 && Blank(d[s1 - 1])) --s1;
            sec.clear(); for (size_t k = s0; k < s1; ++k) sec += Lower(d[k]);
            haveSec = true;
            skipSec = seenSec.count(sec) != 0;
            seenSec[sec] = true;
        }
        else if (haveSec && !skipSec && a < b)
        {
            size_t q = a; while (q < b && d[q] != '=') ++q;
            if (q < b)
            {
                size_t k0 = a, k1 = q;
                while (k1 > k0 && Blank(d[k1 - 1])) --k1;
                size_t v0 = q + 1, v1 = b;
                while (v0 < v1 && Blank(d[v0])) ++v0;
                if (v1 - v0 >= 2 && (d[v0] == '"' || d[v0] == '\'') && d[v1 - 1] == d[v0]) { ++v0; --v1; }
                std::string k = sec; k += '\x01';
                for (size_t t = k0; t < k1; ++t) k += Lower(d[t]);
                if (!kv.count(k)) kv.emplace(std::move(k), std::string(d + v0, v1 - v0));
            }
        }
        i = e;
        if (i < n && d[i] == '\r') ++i;
        if (i < n && d[i] == '\n') ++i;
    }
}

static bool Load(File& f)
{
    f.ok = false; f.kv.clear();
    HANDLE h = CreateFileA(f.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { f.exists = false; return false; }
    f.exists = true;
    LARGE_INTEGER sz = {}; GetFileSizeEx(h, &sz);
    if (sz.QuadPart > (16 << 20)) { CloseHandle(h); return false; }
    std::string buf(static_cast<size_t>(sz.QuadPart), '\0');
    DWORD got = 0;
    const BOOL rd = buf.empty() ? TRUE : ReadFile(h, &buf[0], static_cast<DWORD>(buf.size()), &got, nullptr);
    CloseHandle(h);
    if (!rd || got != buf.size()) return false;
    if (buf.size() >= 2 && static_cast<unsigned char>(buf[0]) == 0xFF && static_cast<unsigned char>(buf[1]) == 0xFE) return false;   // UTF-16: the API's
    size_t off = (buf.size() >= 3 && static_cast<unsigned char>(buf[0]) == 0xEF && static_cast<unsigned char>(buf[1]) == 0xBB && static_cast<unsigned char>(buf[2]) == 0xBF) ? 3 : 0;
    Parse(buf.data() + off, buf.size() - off, f.kv);
    f.ok = true;
    InterlockedIncrement(&g_parses);
    return true;
}

static bool Stamp(const std::string& path, FILETIME* mt, ULONGLONG* size)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a)) return false;
    *mt = a.ftLastWriteTime; *size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    return true;
}

static bool SamePath(const std::string& a, const char* b) { return _stricmp(a.c_str(), b) == 0; }

// The file's table, fresh. Returns with the shared lock held (caller releases) or null = use the API.
static File* Acquire(const char* path)
{
    if (!path || !(std::strchr(path, '\\') || std::strchr(path, '/'))) return nullptr;
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&g_lock);
    File* f = nullptr;
    for (int i = 0; i < g_nFiles; ++i) if (SamePath(g_files[i]->path, path)) { f = g_files[i]; break; }
    if (f && f->ok && now < f->nextCheck) return f;                       // the common case: no file access at all
    ReleaseSRWLockShared(&g_lock);
    AcquireSRWLockExclusive(&g_lock);
    if (!f)
    {
        for (int i = 0; i < g_nFiles; ++i) if (SamePath(g_files[i]->path, path)) { f = g_files[i]; break; }
        if (!f)
        {
            if (g_nFiles >= 8) { ReleaseSRWLockExclusive(&g_lock); return nullptr; }
            f = new File(); f->path = path; g_files[g_nFiles++] = f;
        }
    }
    if (now >= f->nextCheck || !f->ok)
    {
        FILETIME mt = {}; ULONGLONG sz = 0;
        const bool there = Stamp(f->path, &mt, &sz);
        if (!there) { f->ok = false; f->exists = false; }
        else if (!f->ok || CompareFileTime(&mt, &f->mt) != 0 || sz != f->size)
        {
            if (Load(*f)) { f->mt = mt; f->size = sz; }
        }
        f->nextCheck = now + 500;
    }
    ReleaseSRWLockExclusive(&g_lock);
    AcquireSRWLockShared(&g_lock);
    if (!f->ok) { ReleaseSRWLockShared(&g_lock); return nullptr; }
    return f;
}

static DWORD WINAPI GetString(LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR out, DWORD cap, LPCSTR path)
{
    if (!sec || !key || !out || cap == 0) { InterlockedIncrement(&g_passes); return ::GetPrivateProfileStringA(sec, key, def, out, cap, path); }
    File* f = Acquire(path);
    if (!f) { InterlockedIncrement(&g_passes); return ::GetPrivateProfileStringA(sec, key, def, out, cap, path); }
    const auto it = f->kv.find(Key(sec, key));
    std::string v;
    if (it != f->kv.end()) v = it->second;
    else
    {
        const char* d = def ? def : "";
        size_t n = std::strlen(d); while (n > 0 && Blank(d[n - 1])) --n;   // the API trims the default's trailing blanks
        v.assign(d, n);
    }
    ReleaseSRWLockShared(&g_lock);
    InterlockedIncrement(&g_hits);
    const DWORD n = static_cast<DWORD>(v.size() < cap - 1 ? v.size() : cap - 1);
    std::memcpy(out, v.data(), n); out[n] = 0;
    return n;
}

static int ParseInt(const char* s, int def)
{
    (void)def;
    while (Blank(*s)) ++s;
    bool neg = false;
    if (*s == '-' || *s == '+') { neg = *s == '-'; ++s; }
    long long v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
    {
        s += 2;
        for (;; ++s)
        {
            int d = (*s >= '0' && *s <= '9') ? *s - '0' : (*s >= 'a' && *s <= 'f') ? *s - 'a' + 10 : (*s >= 'A' && *s <= 'F') ? *s - 'A' + 10 : -1;
            if (d < 0) break;
            v = (v << 4) | d; v &= 0xFFFFFFFFll;
        }
    }
    else for (; *s >= '0' && *s <= '9'; ++s) { v = v * 10 + (*s - '0'); v &= 0xFFFFFFFFll; }
    const UINT u = static_cast<UINT>(v);
    return static_cast<int>(neg ? 0u - u : u);
}

static UINT WINAPI GetInt(LPCSTR sec, LPCSTR key, INT def, LPCSTR path)
{
    if (!sec || !key) { InterlockedIncrement(&g_passes); return ::GetPrivateProfileIntA(sec, key, def, path); }
    File* f = Acquire(path);
    if (!f) { InterlockedIncrement(&g_passes); return ::GetPrivateProfileIntA(sec, key, def, path); }
    const auto it = f->kv.find(Key(sec, key));
    int r = def;
    if (it != f->kv.end() && !it->second.empty()) r = ParseInt(it->second.c_str(), def);   // an empty value = the default (as the API)
    ReleaseSRWLockShared(&g_lock);
    InterlockedIncrement(&g_hits);
    return static_cast<UINT>(r);
}

[[maybe_unused]] static BOOL WINAPI WriteString(LPCSTR sec, LPCSTR key, LPCSTR val, LPCSTR path)
{
    const BOOL r = ::WritePrivateProfileStringA(sec, key, val, path);
    AcquireSRWLockExclusive(&g_lock);
    for (int i = 0; i < g_nFiles; ++i) if (path && SamePath(g_files[i]->path, path)) { g_files[i]->ok = false; g_files[i]->nextCheck = 0; }
    ReleaseSRWLockExclusive(&g_lock);
    return r;
}

} // namespace inic

#ifndef INICACHE_NO_MACROS
#define GetPrivateProfileStringA inic::GetString
#define GetPrivateProfileIntA inic::GetInt
#define WritePrivateProfileStringA inic::WriteString
#endif
