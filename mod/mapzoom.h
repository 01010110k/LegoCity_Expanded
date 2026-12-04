// mapzoom.h - [map1] the city map zooms out to the whole world (Notes 102).
//
// How the map zooms [P exe, Notes 102 section 3]:
//   views     view[p] = *(*(*(0x1417EBC90) + 0x138) + 0x1770 + 8 p), p = 0, 1 (0x140241DD0, loop at 0x1402516E2)
//   C         view + 0xB0: +0x40 the CommonMapParams copy, +0x9C the per-map (mapsettings.txt) struct
//   W         C + 0x100 = view + 0x1B0, the map widget; Z = *(W + 0x1C0) the zoom object
//   Z + 0x630 the per-map struct again (0x140237700): +0x638 minInverse, +0x63C Level0 (far), +0x640 L1, +0x644 L2
//   Z + 0x444 / 0x448 / 0x44C the effective levels (L clamped to [0, 1 - minInverse]); Z + 0x450 the zoom base,
//             kept in [L'0, L'2]; visible world height = (1 - t) x map_world_sizeZ (0x14022BEA0, 0x14022C800)
//   pan clamp automatic from the zoom (0x14022C310), less a margin: .data floats 0x14101A8B0 (x, 0.02) and
//             0x14101A8B4 (y, 0.1) of the normalised half-extent -> the outer 1 % / 5 % of the map can never be
//             brought on screen, and fully zoomed out the map sits 5 % off centre.
//   minimap   the same W / Z; its speed zoom-out = (speed - MinSpeed) / (MaxSpeed - MinSpeed) x (L'1 - L'0), the speeds
//             from *(C + 0xD70 + 0x58) + 0x40 / + 0x44 (0x14023CF44): a far Level0 would make it zoom out ~12 x more
//             while driving, so MaxSpeed is scaled to keep the stock zoom per speed.
// The data (PATCH.DAT, World\mapx map1) already sets map_zoom_Level0 0.0 in the city's mapsettings.txt and
// map_playerZoom_MaxSpeed 340.7 in CommonMapParams.txt; this file makes it an ini switch and fixes the edges:
//   [mapzoom] enable   0 = nothing at all (startup)
//             far      the far zoom level written into every copy of Level0 (0 = the whole world height on screen,
//                      0.75 = stock), -1 = leave whatever the data says
//             margin_x / margin_y   the pan clamp margins (stock 0.02 / 0.1; 0 = every edge reachable, centred)
//             minimap_speed  1 = keep the minimap's stock zoom-out per speed whatever `far` is
//             pan_reach  1 = the map's magnifying glass can reach every point of the map at every zoom and heading
//                      (independent of `enable`; Notes 102 section 10). Why: the glass is the view centre, and the
//                      pan clamp (0x14022C310 -> bounds +0x188..+0x194, applied by 0x14022B310 / 0x14022B390) keeps
//                      it 1 - (half the ROTATED screen's extent) - margin from every edge. Our map frame grew 630 u
//                      north and 630 u west, so Cherry Tree Bank moved from 0.24 to 0.48 of the half-height; at the
//                      far zoom with the map turned to the player's heading the glass then stops up to ~90 u short of
//                      the bank, while the first story mission's UI_Map_HasPlayerSetWaypoint (0x14024DD90) wants the
//                      waypoint within the locator's radius (1.0 u) - the "try setting Cherry Tree Bank" loop.
//                      The patch NOPs the two `addss` that add the half-extent (0x14022C49D, 0x14022C4A1): the bounds
//                      become +-(1 - margin), so the view can scroll until a map edge sits at the screen centre.
#pragma once
namespace mz {

static const uintptr_t RVA_MAPMGR   = 0x17EBC90;     // *() -> map manager; +0x138 -> view table holder
static const uintptr_t RVA_MARGIN_X = 0x101A8B0, RVA_MARGIN_Y = 0x101A8B4;
static const uintptr_t RVA_CLAMP_ADD = 0x22C49D;      // addss xmm4, xmm6 ; addss xmm2, xmm5 (half-extent + margin)
static const uint8_t   CLAMP_STOCK[8] = { 0xF3, 0x0F, 0x58, 0xE6, 0xF3, 0x0F, 0x58, 0xD5 };
static const uint8_t   CLAMP_NOP[8]   = { 0x0F, 0x1F, 0x40, 0x00, 0x0F, 0x1F, 0x40, 0x00 };
static bool g_reach = false;
static const float STOCK_L0 = 0.75f, STOCK_L1 = 0.82f, STOCK_MIN = 1.0f, STOCK_MAX = 30.0f;

static uintptr_t g_b = 0;
static bool g_on = false;
static volatile LONG g_fault = 0;
static float g_lastMx = -9.0f, g_lastMy = -9.0f;
static int g_logged = 0;

static bool Plaus(float v, float lo, float hi) { return v == v && v >= lo && v <= hi; }

static void SetMargins(float mx, float my)
{
    if (mx == g_lastMx && my == g_lastMy) return;
    float* px = reinterpret_cast<float*>(g_b + RVA_MARGIN_X);
    float* py = reinterpret_cast<float*>(g_b + RVA_MARGIN_Y);
    DWORD old = 0;
    if (!VirtualProtect(px, 8, PAGE_READWRITE, &old)) return;
    if (g_lastMx < -1.0f)      // first time: the stock bytes must be there (a different exe = refuse)
    {
        if (!(Plaus(*px, 0.019f, 0.021f) && Plaus(*py, 0.099f, 0.101f)))
        {
            VirtualProtect(px, 8, old, &old);
            Log("mapzoom: pan margins are not the stock 0.02 / 0.1 (%.4f / %.4f): margins left alone\n", *px, *py);
            g_lastMx = g_lastMy = -5.0f; return;
        }
    }
    if (g_lastMx == -5.0f) { VirtualProtect(px, 8, old, &old); return; }
    *px = mx; *py = my;
    VirtualProtect(px, 8, old, &old);
    g_lastMx = mx; g_lastMy = my;
    Log("mapzoom: pan margins x %.3f y %.3f\n", mx, my);
}

// pan_reach: swap the 8 clamp bytes (stock <-> NOP) only when they are exactly the other set
static bool PatchClamp(bool reach)
{
    uint8_t* p = reinterpret_cast<uint8_t*>(g_b + RVA_CLAMP_ADD);
    const uint8_t* want = reach ? CLAMP_NOP : CLAMP_STOCK;
    const uint8_t* from = reach ? CLAMP_STOCK : CLAMP_NOP;
    if (memcmp(p, want, 8) == 0) return true;
    if (memcmp(p, from, 8) != 0)
    {
        Log("mapzoom: pan_reach: the clamp bytes at +0x%X are not the stock ones (%02X %02X %02X %02X ...): left alone\n",
            (unsigned)RVA_CLAMP_ADD, p[0], p[1], p[2], p[3]);
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(p, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(p, want, 8);
    VirtualProtect(p, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 8);
    return true;
}

static void Uninstall()
{
    if (g_reach && g_b && PatchClamp(false)) { g_reach = false; Log("mapzoom: pan_reach off (stock pan clamp)\n"); }
}

static void Install(uintptr_t base, const Config& c)
{
    g_b = base;
    if (c.mapzoom_pan_reach)
    {
        g_reach = PatchClamp(true);
        Log("mapzoom: pan_reach %s\n", g_reach ? "on (the map glass reaches every point of the map)" : "FAILED (stock clamp kept)");
    }
    g_on = c.mapzoom_enable != 0;
    Log("mapzoom: %s\n", g_on ? "on" : "off ([mapzoom] enable = 0)");
    if (g_on) SetMargins(c.mapzoom_margin_x, c.mapzoom_margin_y);
}

static void Tick(const Config& c)
{
    if (!g_on || g_fault) return;
    __try
    {
        SetMargins(c.mapzoom_margin_x, c.mapzoom_margin_y);
        uint8_t* mgr = *reinterpret_cast<uint8_t**>(g_b + RVA_MAPMGR);
        if (!PtrOk(mgr)) return;
        uint8_t* hold = *reinterpret_cast<uint8_t**>(mgr + 0x138);
        if (!PtrOk(hold)) return;
        for (int p = 0; p < 2; ++p)
        {
            uint8_t* view = *reinterpret_cast<uint8_t**>(hold + 0x1770 + 8 * p);
            if (!PtrOk(view)) continue;
            uint8_t* C = view + 0xB0;
            uint8_t* Z = *reinterpret_cast<uint8_t**>(C + 0x100 + 0x1C0);
            if (!PtrOk(Z)) continue;
            float* pm = reinterpret_cast<float*>(C + 0x9C);          // per-map struct: +0x0C L0, +0x10 L1, +0x14 L2
            float* zm = reinterpret_cast<float*>(Z + 0x630);         // the zoom object's copy, same layout
            float* eff = reinterpret_cast<float*>(Z + 0x444);        // L'0, L'1, L'2, base
            // plausibility: both copies hold zoom levels in [0, 1], ascending far -> near
            if (!(Plaus(zm[4], 0.0f, 1.0f) && Plaus(zm[5], zm[4], 1.0f) && Plaus(eff[1], 0.0f, 1.0f) && Plaus(eff[0], 0.0f, 1.0f)
                  && Plaus(pm[4], 0.0f, 1.0f)))
                continue;
            if (c.mapzoom_far >= 0.0f)
            {
                float f = c.mapzoom_far > zm[4] ? zm[4] : c.mapzoom_far;   // never past Level1 (near)
                if (pm[3] != f) pm[3] = f;
                if (zm[3] != f) zm[3] = f;
                float maxe = 1.0f - zm[2];
                float fe = f < 0.0f ? 0.0f : (f > maxe ? maxe : f);
                if (eff[0] != fe) eff[0] = fe;
                if (eff[3] < fe) eff[3] = fe;                           // the base below the new floor
            }
            if (c.mapzoom_minimap_speed)
            {
                uint8_t* ctl = C + 0xD70;
                float* sp = *reinterpret_cast<float**>(ctl + 0x58);
                if (PtrOk(sp) && Plaus(sp[16], 0.0f, 50.0f) && Plaus(sp[17], sp[16] + 0.5f, 100000.0f))
                {
                    float span = eff[1] - eff[0];
                    if (span < 0.005f) span = 0.005f;
                    float want = sp[16] + (STOCK_MAX - STOCK_MIN) * span / (STOCK_L1 - STOCK_L0);
                    if (want < STOCK_MAX) want = STOCK_MAX;
                    if (sp[17] < want - 0.01f || sp[17] > want + 0.01f)
                    {
                        if (g_logged < 6) { ++g_logged; Log("mapzoom: view %d far %.3f near %.3f -> minimap MaxSpeed %.1f (was %.1f)\n", p, eff[0], eff[1], want, sp[17]); }
                        sp[17] = want;
                    }
                }
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_fault = 1;
        Log("mapzoom: FAULT reading the map views - mapzoom off for this session (the data's zoom still applies)\n");
    }
}

}  // namespace mz
