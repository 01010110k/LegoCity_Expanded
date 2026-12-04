// =============================================================================================
//  rain3.h - the depth rain's camera, and a look at the engine's own rain stage (rain3, Notes\78).
//
//  1. THE CAMERA for the depth rain in the 13 main-filter scene passes (Tools\Patch-Rain3.ps1, the LCUR3
//     block). The shader marches the view ray through a world grid of falling streaks, so it needs the
//     camera in world space: IniParams
//         18.xyz camera position (world)        18.w 1 = one player camera (world-locked rain), 0 = not known
//         19.xyz the world direction of +x on the screen (unit)                 19.w rain look (0 flat, 1, 2)
//         20.xyz the world direction of +y on the screen (unit)                 20.w [rain3b] drop size x 100 x 1000
//                                                                               + density x 100 (rain_drop_size / rain_density)
//         21.xyz the camera's forward direction (unit)                          21.w SENTINEL (rain3_fx.ini)
//     written only while 21.w reads back the sentinel ShaderFixes\rain3_fx.ini sets (that file's [Constants]
//     grows the IniParams array to 22 float4s; without it nothing here writes anything).
//     The camera of a view = the matrix at view + 0x150 (weather.h CameraPos's choice of matrix; rows: +0x00,
//     +0x10, +0x20 forward, +0x30 position; +0x80 view x projection - gfx2.h, checked there at run time).
//     The two screen axes are taken by PROJECTING through that view-projection, so a row whose sign or
//     order is not what it seems cannot point the rain the wrong way: a camera that does not project as a
//     camera is not used (18.w = 0, the shader then rains in the view's own frame).
//     Split screen: each player's view renders the whole screen, and the shader floats are one set per
//     frame, so with two player cameras 18.w = 0 (rain in each view's own frame - still behind walls and
//     with splashes, only not world-locked).
//
//  2. THE ENGINE'S RAIN STAGE (3D Rain (Experimental)): after the evaluator, one log line whenever the stage
//     of a view goes on or off (settings +0x358 byte, stage mask bit 23) - the proof of whether the stage is
//     armed at all. weather.h now fills the whole rain block (WriteEngineRain).
// =============================================================================================
#pragma once

namespace r3 {
static int g_lastSnowQ = 0;                       // [summit1] last snow level sent (0..15)

static const float kSentinel21w = 53197.8125f;          // rain3_fx.ini: w21
static const uintptr_t V_CAM = 0x150, C_VIEWPROJ = 0x80;
static const uint32_t kRainBit = 1u << 23;

struct Cam { bool ok; float pos[3], r[3], u[3], f[3]; };
struct View { void* key; uint32_t seen; bool player; };
enum : int { kViews = 12 };
static View g_view[kViews];
static volatile LONG g_fault = 0;
static bool g_noSentinelLogged = false, g_okLogged = false, g_badCamLogged = false;
static bool g_written = false;
static int  g_lastValid = -1;
static int  g_stageLogged[kViews];                     // -1 unknown, 0 off, 1 armed (per view slot)
static uint32_t g_stageLogAt = 0;

static inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline bool Unit3(float a[3])
{
    const float l = std::sqrt(Dot3(a, a));
    if (!(l > 0.5f) || !(l < 2.0f)) return false;
    for (int k = 0; k < 3; ++k) a[k] /= l;
    return true;
}
// row-vector convention (gfx2_model.h Project): clip = (p, 1) x m
static inline bool Project(const float m[16], const float p[3], float out[4])
{
    for (int c = 0; c < 4; ++c) out[c] = p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + m[12 + c];
    return IsFin(out[0]) && IsFin(out[1]) && IsFin(out[2]) && IsFin(out[3]);
}

// The camera of one view, checked: forward projects to the middle of the screen at w ~ 10, and the two
// screen axes are the rows that move a point right / up on the screen (sign fixed by the projection).
static Cam ReadCam(void* view)
{
    Cam c = {};
    uint8_t* cam = static_cast<uint8_t*>(view) + V_CAM;
    float m[16], row[3][3];
    for (int i = 0; i < 16; ++i) m[i] = At<float>(cam, C_VIEWPROJ + 4 * i);
    for (int k = 0; k < 3; ++k) { c.pos[k] = At<float>(cam, 0x30 + 4 * k); for (int j = 0; j < 3; ++j) row[k][j] = At<float>(cam, 0x10 * k + 4 * j); }
    if (!IsFin(c.pos[0]) || !IsFin(c.pos[1]) || !IsFin(c.pos[2]) || std::fabs(c.pos[0]) > 20000.0f || std::fabs(c.pos[2]) > 20000.0f) return c;
    for (int k = 0; k < 3; ++k) if (!Unit3(row[k])) return c;
    for (int k = 0; k < 3; ++k) c.f[k] = row[2][k];
    float ahead[3], clip[4];
    for (int k = 0; k < 3; ++k) ahead[k] = c.pos[k] + 10.0f * c.f[k];
    if (!Project(m, ahead, clip) || !(clip[3] > 1.0f) || clip[3] > 100.0f) return c;
    if (std::fabs(clip[0] / clip[3]) > 0.05f || std::fabs(clip[1] / clip[3]) > 0.05f || std::fabs(clip[3] - 10.0f) > 0.5f) return c;
    // which of rows 0 / 1 moves a point across the screen, and which way
    float sx[2], sy[2];
    for (int k = 0; k < 2; ++k)
    {
        float p[3];
        for (int j = 0; j < 3; ++j) p[j] = ahead[j] + row[k][j];
        if (!Project(m, p, clip) || !(clip[3] > 0.5f)) return c;
        sx[k] = clip[0] / clip[3]; sy[k] = clip[1] / clip[3];
    }
    const int ix = std::fabs(sx[0]) >= std::fabs(sx[1]) ? 0 : 1, iy = 1 - ix;
    if (!(std::fabs(sx[ix]) > 0.02f) || !(std::fabs(sy[iy]) > 0.02f)) return c;
    const float gx = sx[ix] > 0.0f ? 1.0f : -1.0f, gy = sy[iy] > 0.0f ? 1.0f : -1.0f;
    for (int j = 0; j < 3; ++j) { c.r[j] = gx * row[ix][j]; c.u[j] = gy * row[iy][j]; }
    if (std::fabs(Dot3(c.r, c.f)) > 0.05f || std::fabs(Dot3(c.u, c.f)) > 0.05f || std::fabs(Dot3(c.r, c.u)) > 0.05f) return c;
    c.ok = true;
    return c;
}

// 21.w is the sentinel -> 18.xyzw, 19.xyzw, 20.xyz, 21.xyz (f[72..86]); 1 written, 0 no sentinel, -1 fault.
static int WriteSlots(uintptr_t base, const float v[15])
{
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(base);
        if (f[87] != kSentinel21w) return 0;
        for (int i = 0; i < 15; ++i) f[72 + i] = v[i];           // 18.x .. 21.z (21.w = the sentinel, never written)
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

static View* ViewOf(void* key, uint32_t now)
{
    View* free = nullptr; View* oldest = &g_view[0];
    for (View& v : g_view)
    {
        if (v.key == key && v.seen) return &v;
        if (v.seen && now - v.seen > 3000) v = View{};
        if (!v.seen && !free) free = &v;
        if (v.seen < oldest->seen) oldest = &v;
    }
    View* v = free ? free : oldest;
    *v = View{}; v->key = key;
    g_stageLogged[v - g_view] = -1;
    return v;
}

// ---- after the evaluator, one view ---------------------------------------------------------------------
static void AfterEvalImpl(void* view, uint8_t* s, const Config& cfg, bool on)
{
    if (!PtrOk(view) || !PtrOk(s)) return;
    const uint32_t now = GetTickCount();
    View* v = ViewOf(view, now ? now : 1);
    v->seen = now ? now : 1;
    float cp[3];
    v->player = false;
    const bool camOk = wx::CameraPos(view, cp);
    if (camOk)
        for (int i = 0; i < 2 && !v->player; ++i)
        {
            float pp[3];
            if (!wx::PlayerPos(i, pp)) continue;
            const float dx = cp[0] - pp[0], dy = cp[1] - pp[1], dz = cp[2] - pp[2];
            v->player = dx * dx + dy * dy + dz * dz < 60.0f * 60.0f;
        }

    // (2) the engine's rain stage: what the evaluator left of it (logged on change, at most every 2 s)
    if (cfg.weather_engine_rain && v->player)
    {
        const int armed = (At<uint8_t>(s, wx::S_RAIN_ON) != 0 && (At<uint32_t>(s, 0) & kRainBit) != 0) ? 1 : 0;
        int& was = g_stageLogged[v - g_view];
        if (armed != was && (was >= 0 || armed) && now - g_stageLogAt > 2000)
        {
            g_stageLogAt = now;
            Log(">>> rain3: the engine's own rain stage is %s for view %p (enable %u, density %.2f, stage mask %08X)\n",
                armed ? "ARMED (the evaluator kept it)" : "off", view, At<uint8_t>(s, wx::S_RAIN_ON), At<float>(s, wx::S_RAIN_DENSITY), At<uint32_t>(s, 0));
            was = armed;
        }
        else if (was < 0 && !armed) was = 0;
    }

    // (1) the camera for the depth rain: only from a player's view, and only one player view at a time
    if (!v->player || !cfg.bridge || !vsim::BridgeLockedQ(g_bridge) || g_bridge.base == 0) return;
    int players = 0;
    for (const View& w : g_view) if (w.seen && w.player && now - w.seen < 300) ++players;
    const int look = on && cfg.weather_enable ? cfg.weather_rain_look : 0;
    float out[15] = {};
    // split screen: every player view is the whole screen (gfx2.h logs 100 %), so the main filter may run once per view - the
    // lighter look (no mid grid) keeps the cost of two views near that of one
    out[7] = static_cast<float>(players > 1 && look == 1 ? 2 : look);
    // [rain3b] the user's drop size and density, 0.25 .. 3 each, packed into 20.w (exact in a float)
    out[11] = std::floor(cfg.weather_rain_drop_size * 100.0f + 0.5f) * 1000.0f + std::floor(cfg.weather_rain_density * 100.0f + 0.5f);
    // [summit1] snowfall where a snow line says (at the camera): 0..15 in the millions of 20.w (<= 15,300,300: exact)
    const float snow = camOk ? wxm::SnowAt(cfg.weather_data, cp[0], cp[1], cp[2]) : 0.0f;
    const int snowQ = static_cast<int>(snow * 15.0f + 0.5f);
    out[11] += static_cast<float>(snowQ) * 1000000.0f;
    if (snowQ != g_lastSnowQ && look > 0)
    {
        if ((snowQ > 0) != (g_lastSnowQ > 0)) Log(">>> rain3: %s (camera at %.0f, %.0f, %.0f)\n", snowQ > 0 ? "snowfall starts" : "snowfall stops", cp[0], cp[1], cp[2]);
        g_lastSnowQ = snowQ;
    }
    int valid = 0;
    if (look > 0 && players == 1)
    {
        const Cam c = ReadCam(view);
        if (c.ok)
        {
            valid = 1;
            for (int k = 0; k < 3; ++k) { out[k] = c.pos[k]; out[4 + k] = c.r[k]; out[8 + k] = c.u[k]; out[12 + k] = c.f[k]; }
        }
        else if (!g_badCamLogged)
        {
            g_badCamLogged = true;
            Log(">>> rain3: a player camera does not project as expected - the depth rain falls in the view's own frame (not world-locked)\n");
        }
    }
    out[3] = static_cast<float>(valid);
    if (look == 0 && !g_written) return;                          // nothing of ours in the slots: leave them be
    const int r = WriteSlots(g_bridge.base, out);
    if (r == 1)
    {
        g_written = look > 0;
        if (!g_okLogged && look > 0) { g_okLogged = true; Log(">>> rain3: the depth rain is in place (IniParams 18-21), look %d\n", look); }
        if (valid != g_lastValid && look > 0)
        {
            g_lastValid = valid;
            Log(">>> rain3: %s\n", valid ? "one player camera - the rain is world-locked" : "split screen / no usable camera - the rain falls in each view's own frame");
        }
    }
    else if (r == 0 && !g_noSentinelLogged && look > 0)
    {
        g_noSentinelLogged = true;
        Log(">>> rain3: IniParams 21.w is not the sentinel - ShaderFixes\\rain3_fx.ini is not included by d3dx.ini; the flat screen rain stays\n");
    }
    else if (r < 0) { InterlockedExchange(&g_fault, 1); Log("!!! rain3: fault writing IniParams 18-21 - the depth rain's camera is off for this session\n"); }
}

static void AfterEval(void* view, uint8_t* s, const Config& cfg, bool on)
{
    if (g_fault) return;
    AfterEvalImpl(view, s, cfg, on);
}

// lcudrive going: the slots back to 0 (the shader then takes the flat rain, which 4.y = 0 turns off).
static void Clear()
{
    if (!g_written || g_bridge.base == 0) return;
    const float z[15] = {};
    WriteSlots(g_bridge.base, z);
    g_written = false;
}

} // namespace r3
