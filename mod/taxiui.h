// ============================================================================
//  taxiui.h - the Frantic Fares HUD overlay, the game side (taxi7, 2026-11-27, Notes 79 section 7).
//
//  The cut minigame's own HUD art (gui\textures\taxiui\: the FARE / TOTAL meter, destination banners, "PRESS [LB]
//  TO PLAY", "GET BACK IN THE TAXI!", the title) still ships, but the exe code that drew it (the legacy mission
//  HUD: table *0x1417FDD88, the taxi entry's draw 0x1400AB250) is never dispatched in retail. It is drawn instead by
//  ShaderFixes\taxiui_fx.hlsl from an atlas built out of the player's own files (Mods\TaxiUI\taxiui.dds).
//
//  The level script says what is happening with PrintToScreen("FFUI: ...") lines; Hook_PrintExec hands each one to
//  txu::OnPrint (the script phase). Once per world update (PMThunk, after rlg::Publish) txu::Publish turns the state
//  (taxiui_model.h) into IniParams 24.xyzw / 25.xy, only after it reads the sentinel 25.w back: without
//  ShaderFixes\taxiui_fx.ini nothing is written. Hidden during cutscenes, the pause menu and the Backrooms
//  (rd::g_hold / rd::g_pauseByte, as the radio logo). No game memory is written.
//  [general] taxi_hud = 0 turns it off (the script's stock UI is unaffected).
// ============================================================================
#ifndef LCU_TAXIUI_H
#define LCU_TAXIUI_H

#include "taxiui_model.h"

namespace txu {

static const float kSentinel25w = 73519.625f;
static bool g_on = true;
static volatile LONG g_fault = 0;
static SRWLOCK g_lock = SRWLOCK_INIT;
static txm::State g_s;
static ULONGLONG g_t0 = 0, g_lastTick = 0;
static bool g_noSentinelLogged = false, g_okLogged = false, g_wasIdle = true;
static uint32_t g_lastWrite = 0;

static double NowS() { return (GetTickCount64() - g_t0) / 1000.0; }

// [general] taxi_hud (default 1). Called once at startup with lcudrive's ini path.
static void Init(const char* iniPath)
{
    g_t0 = GetTickCount64(); g_lastTick = g_t0;
    g_on = GetPrivateProfileIntA("general", "taxi_hud", 1, iniPath) != 0;
    Log(">>> taxiui: Frantic Fares HUD overlay %s ([general] taxi_hud; IniParams 24 / 25)\n", g_on ? "on" : "off");
}

// every PrintToScreen text (the script phase); only "FFUI:" lines are taken
static void OnPrint(const char* s)
{
    if (!g_on || g_fault || !s || s[0] != 'F' || std::strncmp(s, "FFUI:", 5) != 0) return;
    AcquireSRWLockExclusive(&g_lock);
    txm::Apply(g_s, s, NowS());
    ReleaseSRWLockExclusive(&g_lock);
}

static int ReadHead(uintptr_t base, float* clock, bool* sentinel)
{
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(base);
        *sentinel = f[103] == kSentinel25w;                 // 25.w
        *clock = f[0];
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static int WriteSlots(uintptr_t base, const float v[6])
{
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(base);
        if (f[103] != kSentinel25w) return 0;
        f[96] = v[0]; f[97] = v[1]; f[98] = v[2]; f[99] = v[3];    // 24.xyzw
        f[100] = v[4]; f[101] = v[5];                              // 25.xy (25.z is the ini's, 25.w the sentinel)
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// once per world update, after rlg::Publish (needs g_bridge, rd::)
static void Publish()
{
    if (!g_on || g_fault) return;
    if (!vsim::BridgeLockedQ(g_bridge) || g_bridge.base == 0) return;
    float clock = 0.0f;
    bool sentinel = false;
    if (ReadHead(g_bridge.base, &clock, &sentinel) != 1) return;
    if (!sentinel)
    {
        if (!g_noSentinelLogged) { g_noSentinelLogged = true; Log(">>> taxiui: IniParams 25.w is not the sentinel - ShaderFixes\\taxiui_fx.ini is not included by d3dx.ini; no Frantic Fares HUD art\n"); }
        return;
    }
    if (!g_okLogged) { g_okLogged = true; Log(">>> taxiui: the overlay is in place (IniParams 24 / 25)\n"); }
    const ULONGLONG t = GetTickCount64();
    const bool paused = rd::g_pauseByte && *rd::g_pauseByte != 0;
    const bool hidden = rd::g_hold != 0 || paused;
    const double dt = paused ? 0.0 : (t - g_lastTick) / 1000.0;
    g_lastTick = t;
    AcquireSRWLockExclusive(&g_lock);
    const txm::Out o = txm::Frame(g_s, NowS(), dt > 0.5 ? 0.5 : dt, clock, hidden);
    ReleaseSRWLockExclusive(&g_lock);
    const bool idle = o.v[0] == 0.0f;
    const uint32_t now = GetTickCount();
    if (idle && g_wasIdle && now - g_lastWrite < 1000) return;   // nothing up: one write a second is enough
    const int r = WriteSlots(g_bridge.base, o.v);
    if (r == 1) { g_wasIdle = idle; g_lastWrite = now; }
    else if (r < 0) { InterlockedExchange(&g_fault, 1); Log("!!! taxiui: fault writing IniParams 24 / 25 - the Frantic Fares HUD overlay is off for this session\n"); }
}

} // namespace txu

#endif // LCU_TAXIUI_H
