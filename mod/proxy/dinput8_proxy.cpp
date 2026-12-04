// =============================================================================================
//  dinput8.dll - auto-loads lcudrive.dll (the driving overhaul) into LEGO City Undercover.
//
//  Windows searches the EXE's folder before System32 for non-KnownDLLs, so this file wins the
//  dinput8 slot; every export forwards to the genuine System32 dinput8 (by ABSOLUTE path, or it
//  would load itself). A worker thread waits for the game window, settles, then loads
//  lcudrive.dll - beside this proxy first, then from the toolkit build folder.
//
//  vehsim.dll (an older payload) is deliberately NOT loaded: the two would hook the same vtable slot.
//
//  TO UNINSTALL: delete dinput8.dll from the game folder. Nothing else is touched.
// =============================================================================================
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <unknwn.h>   // LEAN_AND_MEAN strips COM, but the dinput8 exports speak REFIID/LPUNKNOWN
#include "levelslots.h"   // the engine's level table: 0x800 -> 0x1000 slots, before any game code runs
#include "charslots.h"    // [chars1] the character-definition registry: 0x400 -> 0x800 definitions
#include "avoidslots.h"    // [avoid128] the AI avoidance table: 64 -> 128 places ([traffic] avoid_places)

static HMODULE g_real = nullptr;

static void LoadRealDinput8()
{
    if (g_real) return;
    wchar_t p[MAX_PATH];
    UINT n = GetSystemDirectoryW(p, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) return;
    lstrcatW(p, L"\\dinput8.dll");
    g_real = LoadLibraryW(p);
}

static FARPROC Real(const char* name)
{
    if (!g_real) LoadRealDinput8();
    return g_real ? GetProcAddress(g_real, name) : nullptr;
}

// ---------------------------------------------------------------------------------------------
//  Where lcudrive.dll lives. Beside this proxy first, so a copied-in DLL wins; then the toolkit
//  build folder, so a rebuilt DLL is loaded on the next launch without a copy step.
// ---------------------------------------------------------------------------------------------
// [release1] The public build (LCU_RELEASE) has no toolkit fallback: it loads <game>\LCUMod\lcudrive.dll (the
// installer's layout), then lcudrive.dll beside this proxy.
#ifndef LCU_RELEASE
static const wchar_t* kToolkitDll = L"C:\\LCU-Modding\\Drive\\lcudrive.dll";
#endif

static bool TryLoadPayloadFrom(const wchar_t* path)
{
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return false;
    return LoadLibraryW(path) != nullptr;   // lcudrive's own DllMain does the rest
}

struct FindCtx { DWORD pid; HWND hit; };

static BOOL CALLBACK FindOurWindow(HWND h, LPARAM lp)
{
    FindCtx* c = reinterpret_cast<FindCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == c->pid && IsWindowVisible(h)) { c->hit = h; return FALSE; }
    return TRUE;
}

static DWORD WINAPI LoadPayload(LPVOID)
{
    const DWORD me = GetCurrentProcessId();

    // EnumWindows rather than GetForegroundWindow: the game may start unfocused, and a loader
    // that only fires when the window is in front would then fail intermittently.
    for (int waited = 0; waited < 180000; waited += 250)
    {
        FindCtx ctx = { me, nullptr };
        EnumWindows(FindOurWindow, reinterpret_cast<LPARAM>(&ctx));
        if (ctx.hit)
        {
            Sleep(5000);   // let D3D, ReShade and 3Dmigoto finish coming up first

            wchar_t local[MAX_PATH];
            HMODULE self = nullptr;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCWSTR>(&LoadPayload), &self) && self)
            {
                DWORD n = GetModuleFileNameW(self, local, MAX_PATH);
                if (n > 0 && n < MAX_PATH)
                {
                    int cut = -1;
                    for (DWORD i = 0; i < n; ++i)
                        if (local[i] == L'\\' || local[i] == L'/') cut = static_cast<int>(i);
                    if (cut >= 0 && cut < MAX_PATH - 24)
                    {
                        local[cut + 1] = 0;
                        wchar_t sub[MAX_PATH];                       // [release1] <game>\LCUMod\lcudrive.dll first
                        lstrcpyW(sub, local);
                        lstrcatW(sub, L"LCUMod\\lcudrive.dll");
                        if (TryLoadPayloadFrom(sub)) return 0;
                        lstrcatW(local, L"lcudrive.dll");
                        if (TryLoadPayloadFrom(local)) return 0;
                    }
                }
            }
#ifndef LCU_RELEASE
            if (TryLoadPayloadFrom(kToolkitDll)) return 0;
#endif

            // No lcudrive anywhere. The game still runs normally (the proxy only forwards input);
            // one low beep reports the failure (there is no console to print to).
            Beep(220, 400);
            return 0;
        }
        Sleep(250);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(inst);
        {
            // dinput8 is a static import of the game: this runs before the exe's entry point, the only moment the
            // level table can be resized. The result goes to lcudrive.dll (and its log) through the environment.
            const int r = lslots::Apply(inst);
            char v[8] = { 0 }; int k = 0, a = r < 0 ? -r : r;
            if (r < 0) v[k++] = '-';
            v[k++] = static_cast<char>('0' + a % 10);
            SetEnvironmentVariableA("LCU_LEVEL_SLOTS", v);
        }
        {
            // [chars1] character definitions 0x400 -> 0x800 (code immediates only). Result to lcudrive.
            const int r = cslots::Apply(inst);
            char v[8] = { 0 }; int k = 0, a = r < 0 ? -r : r;
            if (r < 0) v[k++] = '-';
            v[k++] = static_cast<char>('0' + a % 10);
            SetEnvironmentVariableA("LCU_CHAR_SLOTS", v);
        }
        {
            // [avoid128] the AI avoidance table 64 -> 128 places, before the system is built.
            // LCU_AVOID_PLACES: 128 applied, 64 stock by the ini, -2 not this exe / too late, -3 no memory near, -4 write failed
            const int r = aslots::Apply(inst);
            SetEnvironmentVariableA("LCU_AVOID_PLACES", r == 1 ? "128" : r == -1 ? "64" : r == -3 ? "-3" : r == -4 ? "-4" : "-2");
        }
        LoadRealDinput8();
        if (!g_real) return FALSE;   // no real dinput8 means no input; fail the load loudly
        HANDLE t = CreateThread(nullptr, 0, LoadPayload, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}

// ---------------------------------------------------------------------------------------------
//  Export forwarding. dinput8's export surface is small and stable, so each export has an
//  explicit typed thunk, and the .def stays readable.
// ---------------------------------------------------------------------------------------------
extern "C" {

HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE hinst, DWORD ver, REFIID riid,
                                        LPVOID* out, LPUNKNOWN outer)
{
    typedef HRESULT (WINAPI *FN)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    FN f = reinterpret_cast<FN>(Real("DirectInput8Create"));
    return f ? f(hinst, ver, riid, out, outer) : E_FAIL;
}

HRESULT WINAPI Proxy_DllCanUnloadNow()
{
    typedef HRESULT (WINAPI *FN)();
    FN f = reinterpret_cast<FN>(Real("DllCanUnloadNow"));
    return f ? f() : S_FALSE;
}

HRESULT WINAPI Proxy_DllGetClassObject(REFCLSID cls, REFIID iid, LPVOID* out)
{
    typedef HRESULT (WINAPI *FN)(REFCLSID, REFIID, LPVOID*);
    FN f = reinterpret_cast<FN>(Real("DllGetClassObject"));
    return f ? f(cls, iid, out) : E_FAIL;
}

HRESULT WINAPI Proxy_DllRegisterServer()
{
    typedef HRESULT (WINAPI *FN)();
    FN f = reinterpret_cast<FN>(Real("DllRegisterServer"));
    return f ? f() : E_FAIL;
}

HRESULT WINAPI Proxy_DllUnregisterServer()
{
    typedef HRESULT (WINAPI *FN)();
    FN f = reinterpret_cast<FN>(Real("DllUnregisterServer"));
    return f ? f() : E_FAIL;
}

LPCVOID WINAPI Proxy_GetdfDIJoystick()
{
    typedef LPCVOID (WINAPI *FN)();
    FN f = reinterpret_cast<FN>(Real("GetdfDIJoystick"));
    return f ? f() : nullptr;
}

} // extern "C"
