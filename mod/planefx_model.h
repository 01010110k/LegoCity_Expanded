// =============================================================================================
//  planefx_model.h - what the aeroplanes sound and look like (planefx1, Notes\105). Pure: no engine,
//  no Windows; test\planefx_harness.cpp runs all of it. The engine side is planefx.h.
//
//  IN    airplane.h's Post publishes one PlaneIn per flown plane and frame (pfxm::Put): where it is,
//        its axes, airspeed, engine spool, load factor, stall depth, gear, the touchdown.
//  SOUND SoundFor: volume / pitch of four loops - the engine, a second engine layer (the jets' whine,
//        the propellers' beat), the wind, the stall buffet - and EventsFor: the touchdown chirp, the
//        gear's whirr and clunk. LoopJet / LoopProp / LoopWhine / LoopWind / LoopBuffet / ShotChirp /
//        ShotClunk / ShotWhirr synthesize every sound (no file is needed); Seamless closes a loop
//        taken from a file. WavParse reads a PCM .wav (the game's own samples, if they were extracted).
//  TRAIL Four strands of 16 points: a strand samples one emitter (a wingtip, an exhaust) into a ring
//        and gives back its points newest first with an alpha (strength at birth x age fade).
//        TipStrength: hard turns / high g at speed. ContrailStrength: high and on power.
//        Block: the 72 float4s the overlay shader reads (planefx_fx.hlsl mirrors UnpackW / Project /
//        RibbonCorner).
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "plane_model.h"

namespace pfxm {

inline bool  Fin(float v) { return std::isfinite(v); }
inline float Clampf(float v, float lo, float hi) { return v != v ? lo : (v < lo ? lo : (v > hi ? hi : v)); }
inline float Sat(float v) { return Clampf(v, 0.0f, 1.0f); }
inline float Ramp(float v, float a, float b) { return b > a ? Sat((v - a) / (b - a)) : (v >= b ? 1.0f : 0.0f); }

// ---------------------------------------------------------------------------------------------
//  [planefx]
// ---------------------------------------------------------------------------------------------
struct Params
{
    int   enable = 1;
    // sound
    int   sound = 1;
    float volume = 0.7f;            // everything (x the game's own Volume option)
    float engine = 1.0f, wind = 1.0f, buffet = 1.0f, touchdown = 1.0f, gear = 1.0f;
    int   samples = 1;              // 1 = the game's own samples from Mods\PlaneFx when they are there
    // wingtip trails
    int   trails = 1;
    float trail_g_on = 1.25f, trail_g_full = 1.8f;          // load factor
    float trail_bank_on = 30.0f, trail_bank_full = 44.0f;   // deg (a banked turn shows them too)
    float trail_speed_on = 20.0f, trail_speed_full = 32.0f; // u/s
    float trail_life = 1.3f, trail_width = 0.10f, trail_alpha = 0.60f;
    // contrails
    int   contrail = 1;
    float contrail_height = 45.0f, contrail_life = 4.0f, contrail_width = 0.28f, contrail_alpha = 0.26f;
    // speed streaks
    int   streaks = 1;
    float streak_on = 0.86f, streak_alpha = 0.30f;          // share of the top speed where they start
    int   flip_y = 0;               // 1 = draw the trails mirrored top to bottom (MERGE.md: only if they come out upside down)
    int   log = 1;
    float tip[3][3] = {};           // tip_<model> = x, y, z (vehicle space); x <= 0 = the table's
};

inline Params Sanitize(Params p)
{
    p.volume = Clampf(p.volume, 0.0f, 1.5f);
    p.engine = Clampf(p.engine, 0.0f, 2.0f); p.wind = Clampf(p.wind, 0.0f, 2.0f); p.buffet = Clampf(p.buffet, 0.0f, 2.0f);
    p.touchdown = Clampf(p.touchdown, 0.0f, 2.0f); p.gear = Clampf(p.gear, 0.0f, 2.0f);
    p.trail_g_on = Clampf(p.trail_g_on, 1.0f, 4.0f); p.trail_g_full = Clampf(p.trail_g_full, p.trail_g_on + 0.05f, 6.0f);
    p.trail_bank_on = Clampf(p.trail_bank_on, 5.0f, 89.0f); p.trail_bank_full = Clampf(p.trail_bank_full, p.trail_bank_on + 1.0f, 90.0f);
    p.trail_speed_on = Clampf(p.trail_speed_on, 0.0f, 200.0f); p.trail_speed_full = Clampf(p.trail_speed_full, p.trail_speed_on + 1.0f, 300.0f);
    p.trail_life = Clampf(p.trail_life, 0.3f, 5.0f); p.trail_width = Clampf(p.trail_width, 0.01f, 1.0f); p.trail_alpha = Sat(p.trail_alpha);
    p.contrail_height = Clampf(p.contrail_height, 0.0f, 5000.0f); p.contrail_life = Clampf(p.contrail_life, 0.5f, 12.0f);
    p.contrail_width = Clampf(p.contrail_width, 0.02f, 2.0f); p.contrail_alpha = Sat(p.contrail_alpha);
    p.streak_on = Clampf(p.streak_on, 0.3f, 0.98f); p.streak_alpha = Sat(p.streak_alpha);
    for (auto& t : p.tip) for (float& v : t) if (!Fin(v) || std::fabs(v) > 20.0f) v = 0.0f;
    return p;
}

// ---------------------------------------------------------------------------------------------
//  The three planes. Vehicle space: +x one wing, +y up, +z BACK (the instance's rows; the nose wheel
//  is at z -1.32). tip = the wingtip's trailing edge, con = where a contrail leaves (x mirrored).
//  [P: the outermost vertices of each plane's hull mesh, tools\measure_wingtips.py - Elifant x 2.119
//  y 0.21..0.23 z 0.78..1.05; Pegasus x 1.853 / 1.872 y 0.07..0.12 z 0.11..0.19; ThunderRoc x 2.135
//  y 0.21..0.32 z 0.00..0.61]. con is an estimate [I].
// ---------------------------------------------------------------------------------------------
enum : int { kJet = 0, kJetSmall = 1, kProp = 2 };
struct Model { const char* name; int kind; float tip[3]; float con[3]; };
static const Model kModels[3] = {
    { "AIRCRAFT_ELIFANT",    kJet,      { 2.12f, 0.22f, 1.00f }, { 0.75f, 0.30f, 1.70f } },
    { "AIRCRAFT_PEGASUS",    kJetSmall, { 1.86f, 0.09f, 0.19f }, { 0.45f, 0.35f, 1.30f } },
    { "AIRCRAFT_THUNDERROC", kProp,     { 2.13f, 0.27f, 0.58f }, { 0.84f, 0.70f, 0.20f } },
};
inline int ModelIndex(const char* name)                    // case-insensitive; unknown = the Elifant's numbers
{
    if (name)
        for (int i = 0; i < 3; ++i)
        {
            const char* a = name; const char* b = kModels[i].name;
            for (;; ++a, ++b)
            {
                const char x = (*a >= 'a' && *a <= 'z') ? static_cast<char>(*a - 32) : *a;
                if (x != *b) break;
                if (!x) return i;
            }
        }
    return 0;
}
inline void TipOf(const Params& P, int model, float out[3])
{
    const int m = model < 0 || model > 2 ? 0 : model;
    const bool ov = P.tip[m][0] > 0.0f;
    for (int k = 0; k < 3; ++k) out[k] = ov ? P.tip[m][k] : kModels[m].tip[k];
}

// ---------------------------------------------------------------------------------------------
//  What airplane.h publishes (game thread, once per flown plane and frame)
// ---------------------------------------------------------------------------------------------
struct PlaneIn
{
    const void* veh; const void* def;
    uint32_t tick;                 // GetTickCount of the frame; 0 = never
    int   player;                  // 1 / 2
    float pos[3], right[3], up[3], back[3];
    float airspeed, speed, spool, liftG, stall, bankDeg, gearUp, sink;
    uint8_t air, gearLever, wheels;
    uint32_t touchN;               // counts touchdowns
    float tdSpeed, tdSink;
};
enum : int { kPlanes = 4 };
struct Pub { PlaneIn p[kPlanes]; };
inline Pub g_pub = {};

inline void Put(int player, const void* veh, const void* def, const float pos[3], const plane::Input& in, const plane::Output& out,
                bool air, bool gearLever, float speed, uint32_t tick)
{
    if (player < 1 || player > kPlanes) return;
    PlaneIn& p = g_pub.p[player - 1];
    if (p.veh != veh) { const uint32_t n = p.touchN; p = PlaneIn{}; p.touchN = n; }
    p.veh = veh; p.def = def; p.tick = tick ? tick : 1; p.player = player;
    for (int k = 0; k < 3; ++k) { p.pos[k] = pos[k]; p.right[k] = in.right[k]; p.up[k] = in.up[k]; p.back[k] = in.back[k]; }
    p.airspeed = out.airspeed; p.speed = speed; p.spool = out.spool; p.liftG = out.liftG; p.stall = out.stall;
    p.bankDeg = out.bankDeg; p.gearUp = out.gearUp; p.sink = out.sink;
    p.air = air ? 1 : 0; p.gearLever = gearLever ? 1 : 0; p.wheels = static_cast<uint8_t>(in.wheelsDown > 0 ? 1 : 0);
    if (out.touchdown) { ++p.touchN; p.tdSpeed = speed; p.tdSink = out.sink; }
}
inline bool Fresh(const PlaneIn& p, uint32_t now, uint32_t maxMs = 200) { return p.tick != 0 && p.veh && now - p.tick <= maxMs; }
inline bool Sane(const PlaneIn& p)
{
    for (int k = 0; k < 3; ++k) if (!Fin(p.pos[k]) || !Fin(p.right[k]) || !Fin(p.up[k]) || !Fin(p.back[k])) return false;
    return Fin(p.airspeed) && Fin(p.spool) && Fin(p.liftG) && Fin(p.stall) && Fin(p.bankDeg) && Fin(p.gearUp)
        && std::fabs(p.pos[0]) < 20000.0f && std::fabs(p.pos[1]) < 20000.0f && std::fabs(p.pos[2]) < 20000.0f;
}
// A point of the vehicle's space in the world (sign = +1 / -1: which wing).
inline void ToWorld(const PlaneIn& p, const float local[3], float sign, float out[3])
{
    for (int k = 0; k < 3; ++k) out[k] = p.pos[k] + sign * local[0] * p.right[k] + local[1] * p.up[k] + local[2] * p.back[k];
}

// ---------------------------------------------------------------------------------------------
//  SOUND
// ---------------------------------------------------------------------------------------------
static const float kTopSpeed = 56.0f;                       // the planes' gear-up top speed (plane::Elifant)
enum : int { L_ENG = 0, L_ENG2 = 1, L_WIND = 2, L_BUFFET = 3, kLoops = 4 };
struct Sound { float vol[kLoops], pitch[kLoops]; };

inline Sound SoundFor(const Params& P, int kind, const PlaneIn& in)
{
    Sound s = {};
    const float sp = Sat(in.spool), v = Sat(in.airspeed / kTopSpeed);
    if (kind == kProp)
    {
        s.pitch[L_ENG] = 0.72f + 0.50f * sp + 0.14f * v;     // the propeller unloads with airspeed
        s.vol[L_ENG]   = 0.45f + 0.55f * sp;
        s.pitch[L_ENG2] = s.pitch[L_ENG] * 1.013f;           // a second engine a little off: the beat
        s.vol[L_ENG2]   = s.vol[L_ENG] * 0.7f;
    }
    else
    {
        const float k = kind == kJetSmall ? 1.18f : 1.0f;
        s.pitch[L_ENG] = (0.80f + 0.45f * sp + 0.08f * v) * k;   // the roar
        s.vol[L_ENG]   = 0.30f + 0.70f * sp;
        s.pitch[L_ENG2] = (0.70f + 0.85f * sp) * k;              // the whine follows the spool
        s.vol[L_ENG2]   = (0.10f + 0.45f * sp) * (kind == kJetSmall ? 1.25f : 1.0f);
    }
    s.pitch[L_WIND] = 0.80f + 0.50f * v;
    s.vol[L_WIND]   = v * v * (in.air ? 1.0f : 0.5f);
    const float shake = in.air ? std::fmax(Sat(in.stall * 1.5f), 0.5f * Ramp(in.liftG, 2.0f, 2.6f)) : 0.0f;
    s.pitch[L_BUFFET] = 0.90f + 0.30f * v;
    s.vol[L_BUFFET]   = shake;
    const float g[kLoops] = { P.engine, P.engine, P.wind, P.buffet };
    for (int i = 0; i < kLoops; ++i)
    {
        s.vol[i] = P.sound && P.enable ? Clampf(s.vol[i] * g[i] * P.volume, 0.0f, 1.5f) : 0.0f;
        s.pitch[i] = Clampf(s.pitch[i], 0.5f, 2.0f);
    }
    return s;
}

// One-shots: the touchdown, the gear starting to travel, the gear arriving.
enum : int { S_CHIRP = 0, S_CLUNK = 1, S_WHIRR = 2, kShots = 3 };
struct Events { float vol[kShots], pitch[kShots]; };       // vol 0 = not this frame
struct EvState { const void* veh; uint32_t touchN; uint8_t lever; float gearUp; };
inline Events EventsFor(const Params& P, EvState& st, const PlaneIn& in)
{
    Events e = {};
    for (float& p : e.pitch) p = 1.0f;
    if (st.veh != in.veh) { st.veh = in.veh; st.touchN = in.touchN; st.lever = in.gearLever; st.gearUp = in.gearUp; return e; }
    const float master = P.sound && P.enable ? P.volume : 0.0f;
    if (in.touchN != st.touchN)
    {
        st.touchN = in.touchN;
        if (in.gearUp < 0.5f)                               // on the wheels (a belly landing has the game's own crash sounds)
        {
            e.vol[S_CHIRP] = (0.35f + 0.65f * Ramp(in.tdSpeed, 6.0f, 30.0f)) * P.touchdown * master;
            e.pitch[S_CHIRP] = 0.95f + 0.25f * Ramp(std::fabs(in.tdSink), 0.5f, 4.0f);
        }
    }
    if (in.gearLever != st.lever)
    {
        st.lever = in.gearLever;
        e.vol[S_WHIRR] = 0.55f * P.gear * master; e.pitch[S_WHIRR] = in.gearLever ? 1.05f : 0.95f;
    }
    const bool wasMid = st.gearUp > 0.001f && st.gearUp < 0.999f, isEnd = in.gearUp <= 0.001f || in.gearUp >= 0.999f;
    if (wasMid && isEnd) { e.vol[S_CLUNK] = 0.8f * P.gear * master; e.pitch[S_CLUNK] = in.gearUp > 0.5f ? 1.1f : 0.9f; }
    st.gearUp = in.gearUp;
    for (int i = 0; i < kShots; ++i) { e.vol[i] = Clampf(e.vol[i], 0.0f, 1.5f); e.pitch[i] = Clampf(e.pitch[i], 0.5f, 2.0f); }
    return e;
}

// A value on its way to a target (the audio thread's smoothing; tau s).
inline float Approach(float cur, float target, float dt, float tau)
{
    if (!Fin(cur)) cur = 0.0f;
    if (!Fin(target)) return cur;
    return cur + (target - cur) * plane::Lag(Clampf(dt, 0.0f, 0.25f), tau);
}

// ---- synthesis: 16-bit mono at kRate. Every loop holds whole periods of every tone in it, and its noise is
// ---- filtered round the loop, so the end runs into the start with no step. work = 2 n floats of scratch.
static const int kRate = 22050;
static const float kTau = 6.28318530718f;
struct Rng { uint32_t s; };
inline float Rand(Rng& r) { r.s = r.s * 1664525u + 1013904223u; return static_cast<float>((r.s >> 8) & 0xFFFF) / 32767.5f - 1.0f; }
inline int16_t To16(float v) { return static_cast<int16_t>(Clampf(v, -1.0f, 1.0f) * 32000.0f); }
inline void Noise(float* out, int n, uint32_t seed) { Rng r{ seed }; for (int i = 0; i < n; ++i) out[i] = Rand(r); }
// One-pole low-pass run round the loop twice; the second lap is kept (its start state = its end state).
inline void LoopLowpass(const float* in, float* out, int n, float cutoffHz)
{
    const float a = 1.0f - std::exp(-kTau * cutoffHz / kRate);
    float y = 0.0f;
    for (int i = 0; i < n; ++i) y += a * (in[i] - y);
    for (int i = 0; i < n; ++i) { y += a * (in[i] - y); out[i] = y; }
}
inline float Peak(const float* b, int n) { float p = 0.0f; for (int i = 0; i < n; ++i) if (std::fabs(b[i]) > p) p = std::fabs(b[i]); return p; }
inline void  Norm16(const float* b, int n, float level, int16_t* out)
{
    const float p = Peak(b, n), k = p > 1e-6f ? level / p : 0.0f;
    for (int i = 0; i < n; ++i) out[i] = To16(b[i] * k);
}
// The frequency nearest f that fits a loop of n samples a whole number of times.
inline float LoopHz(float f, int n) { const float c = std::floor(f * n / kRate + 0.5f); return (c < 1.0f ? 1.0f : c) * kRate / n; }

inline void LoopJet(int16_t* out, int n, float* work)          // a broad roar: band noise over a low rumble
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0x1234567u);
    LoopLowpass(a, b, n, 1400.0f);                             // b = the body
    LoopLowpass(b, a, n, 160.0f);                              // a = the rumble under it
    const float f1 = LoopHz(92.0f, n), f2 = LoopHz(139.0f, n);
    for (int i = 0; i < n; ++i)
        a[i] = b[i] + 1.6f * a[i] + 0.04f * std::sin(kTau * f1 * i / kRate) + 0.025f * std::sin(kTau * f2 * i / kRate);
    Norm16(a, n, 0.80f, out);
}
inline void LoopWhine(int16_t* out, int n, float* work)        // the turbine: a few high partials + hiss
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0x7654321u);
    LoopLowpass(a, b, n, 5000.0f);
    const float f0 = LoopHz(1180.0f, n), f1 = LoopHz(1765.0f, n), f2 = LoopHz(2390.0f, n), fm = LoopHz(7.0f, n);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / kRate, trem = 1.0f + 0.08f * std::sin(kTau * fm * t);
        a[i] = trem * (0.55f * std::sin(kTau * f0 * t) + 0.28f * std::sin(kTau * f1 * t) + 0.14f * std::sin(kTau * f2 * t)) + 0.10f * b[i];
    }
    Norm16(a, n, 0.55f, out);
}
inline void LoopProp(int16_t* out, int n, float* work)         // blade passing: a buzzy tone stack + exhaust noise
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0xBEEF01u);
    LoopLowpass(a, b, n, 700.0f);
    const float f0 = LoopHz(73.0f, n);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / kRate;
        float v = 0.0f;
        for (int h = 1; h <= 9; ++h) v += std::sin(kTau * f0 * h * t + 0.7f * h) / (0.6f + 0.4f * h);
        const float gate = 0.6f + 0.4f * std::sin(kTau * f0 * t);  // the noise breathes with the blades
        a[i] = 0.75f * v + 1.6f * gate * b[i];
    }
    Norm16(a, n, 0.85f, out);
}
inline void LoopWind(int16_t* out, int n, float* work)         // air over the hull: soft noise with slow gusts
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0xA1B2C3u);
    LoopLowpass(a, b, n, 900.0f);
    const float fg = LoopHz(0.8f, n), fh = LoopHz(2.3f, n);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / kRate;
        a[i] = b[i] * (0.8f + 0.15f * std::sin(kTau * fg * t) + 0.05f * std::sin(kTau * fh * t + 1.0f));
    }
    Norm16(a, n, 0.75f, out);
}
inline void LoopBuffet(int16_t* out, int n, float* work)       // the wing shaking: low rumble fluttering at ~11 Hz
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0x5EED5u);
    LoopLowpass(a, b, n, 110.0f);
    const float ff = LoopHz(11.0f, n), fs = LoopHz(47.0f, n);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / kRate, fl = 0.5f + 0.5f * std::sin(kTau * ff * t);
        a[i] = fl * fl * (b[i] * 4.0f + 0.25f * std::sin(kTau * fs * t));
    }
    Norm16(a, n, 0.85f, out);
}
inline void ShotChirp(int16_t* out, int n, float* work)        // tyres meeting the runway: a short falling squeal
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0xC41Bu);
    LoopLowpass(a, b, n, 2500.0f);
    float ph = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float u = static_cast<float>(i) / n, env = std::fmin(u * 40.0f, 1.0f) * (1.0f - u) * (1.0f - u);
        ph += kTau * (1500.0f - 650.0f * u) / kRate;
        a[i] = env * (0.6f * std::sin(ph) + 0.25f * std::sin(2.01f * ph) + 0.5f * b[i]);
    }
    Norm16(a, n, 0.8f, out);
}
inline void ShotClunk(int16_t* out, int n, float* work)        // the gear locking: a low thud and a metal tick
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0xC10C4u);
    LoopLowpass(a, b, n, 1800.0f);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / kRate, at = std::fmin(t * 800.0f, 1.0f), tail = std::fmin((n - 1 - i) / 200.0f, 1.0f);
        a[i] = at * tail * (0.9f * std::exp(-t * 22.0f) * std::sin(kTau * 68.0f * t) + 1.0f * std::exp(-t * 70.0f) * b[i]
                            + 0.2f * std::exp(-t * 45.0f) * std::sin(kTau * 410.0f * t));
    }
    Norm16(a, n, 0.85f, out);
}
inline void ShotWhirr(int16_t* out, int n, float* work)        // the hydraulics: a motor hum that winds up and down
{
    float* a = work; float* b = work + n;
    Noise(a, n, 0x3413u);
    LoopLowpass(a, b, n, 3000.0f);
    float ph = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float u = static_cast<float>(i) / n, env = std::fmin(u * 12.0f, 1.0f) * std::fmin((1.0f - u) * 8.0f, 1.0f);
        ph += kTau * (170.0f + 60.0f * std::fmin(u * 5.0f, 1.0f) - 40.0f * Ramp(u, 0.8f, 1.0f)) / kRate;
        a[i] = env * (0.5f * std::sin(ph) + 0.25f * std::sin(3.0f * ph) + 0.12f * std::sin(7.0f * ph) + 0.25f * b[i]);
    }
    Norm16(a, n, 0.6f, out);
}

// A loop cut from a file: the first `fade` samples become a crossfade from the file's last `fade` samples into
// themselves, and the loop is shortened by `fade` - so its end (sample n - fade - 1) runs into its start as the file
// ran on. Returns the new length (n - fade), 0 = too short (nothing changed).
inline int Seamless(int16_t* pcm, int n, int fade)
{
    if (!pcm || fade < 8 || n < fade * 4) return 0;
    const int m = n - fade;
    for (int i = 0; i < fade; ++i)
    {
        const float w = (i + 0.5f) / fade;
        pcm[i] = static_cast<int16_t>(pcm[m + i] * (1.0f - w) + pcm[i] * w);
    }
    return m;
}

// Does a loop from a file click at its seam? Only when the jump from its last sample to its first is bigger than
// any step between neighbours inside it (the game's own loops are cut to loop as they are: left alone).
inline bool SeamClicks(const int16_t* pcm, int n)
{
    if (!pcm || n < 16) return false;
    int step = 0;
    for (int i = 1; i < n; ++i) { const int d = pcm[i] > pcm[i - 1] ? pcm[i] - pcm[i - 1] : pcm[i - 1] - pcm[i]; if (d > step) step = d; }
    const int seam = pcm[0] > pcm[n - 1] ? pcm[0] - pcm[n - 1] : pcm[n - 1] - pcm[0];
    return seam > step;
}

// A PCM .wav in memory: mono, 16 bit. False for anything else.
struct Wav { const int16_t* pcm; int samples; int rate; };
inline bool WavParse(const uint8_t* d, size_t size, Wav& w)
{
    w = Wav{};
    if (!d || size < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) return false;
    bool fmt = false; int rate = 0;
    for (size_t o = 12; o + 8 <= size; )
    {
        uint32_t cl; std::memcpy(&cl, d + o + 4, 4);
        if (cl > size - o - 8) return false;
        if (std::memcmp(d + o, "fmt ", 4) == 0 && cl >= 16)
        {
            uint16_t tag, ch, bits; uint32_t sr;
            std::memcpy(&tag, d + o + 8, 2); std::memcpy(&ch, d + o + 10, 2); std::memcpy(&sr, d + o + 12, 4); std::memcpy(&bits, d + o + 22, 2);
            fmt = tag == 1 && ch == 1 && bits == 16 && sr >= 8000 && sr <= 48000; rate = static_cast<int>(sr);
        }
        else if (std::memcmp(d + o, "data", 4) == 0)
        {
            if (!fmt || cl < 64) return false;
            w.pcm = reinterpret_cast<const int16_t*>(d + o + 8); w.samples = static_cast<int>(cl / 2); w.rate = rate;
            return true;
        }
        o += 8 + static_cast<size_t>(cl) + (cl & 1);
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
//  TRAILS
// ---------------------------------------------------------------------------------------------
inline float TipStrength(const Params& P, const PlaneIn& in)
{
    if (!P.enable || !P.trails || !in.air) return 0.0f;
    const float g = Ramp(in.liftG, P.trail_g_on, P.trail_g_full);
    const float b = 0.7f * Ramp(std::fabs(in.bankDeg), P.trail_bank_on, P.trail_bank_full);
    return Sat(std::fmax(g, b) * Ramp(in.airspeed, P.trail_speed_on, P.trail_speed_full));
}
inline float ContrailStrength(const Params& P, const PlaneIn& in)
{
    if (!P.enable || !P.contrail || !in.air) return 0.0f;
    return Sat(Ramp(in.pos[1], P.contrail_height, P.contrail_height + 15.0f) * Ramp(in.spool, 0.35f, 0.7f) * Ramp(in.airspeed, 18.0f, 28.0f));
}
inline float StreakStrength(const Params& P, const PlaneIn& in)
{
    if (!P.enable || !P.streaks || !in.air) return 0.0f;
    return P.streak_alpha * Ramp(in.airspeed / kTopSpeed, P.streak_on, 0.99f);
}

enum : int { kStrands = 4, kPoints = 16, kRing = kPoints - 1 };
struct Sample { float p[3]; float s; float t; };
struct Strand
{
    Sample ring[kRing]; int head, n;      // ring[head] = the newest
    float last[3]; float lastT; bool primed;
    float life, width;
};
inline void StrandReset(Strand& s) { s.n = 0; s.head = 0; s.primed = false; }
inline bool StrandLive(const Strand& s, float now)
{
    for (int i = 0; i < s.n; ++i) { const Sample& a = s.ring[(s.head + kRing - i) % kRing]; if (a.s > 0.0f && now - a.t < s.life) return true; }
    return false;
}
// One frame of an emitter at `at` with `strength`. A sample goes into the ring every life / (kRing - 1) s (so the
// ring spans a little more than the life) while the emitter is on or something of the strand still shows; a jump of
// 40 u, a gap of half a second or a clock running backwards starts it over.
inline void StrandStep(Strand& s, const float at[3], float strength, float now, float life, float width)
{
    s.life = life; s.width = width;
    if (!Fin(at[0]) || !Fin(at[1]) || !Fin(at[2]) || !Fin(now) || !Fin(strength)) { StrandReset(s); return; }
    if (s.primed)
    {
        const float dx = at[0] - s.last[0], dy = at[1] - s.last[1], dz = at[2] - s.last[2];
        if (dx * dx + dy * dy + dz * dz > 40.0f * 40.0f || now - s.lastT > 0.5f || now < s.lastT) StrandReset(s);
    }
    const float step = life / (kRing - 1);
    const bool due = s.n == 0 || now - s.ring[s.head].t >= step;
    if (due && (strength > 0.0f || StrandLive(s, now)))
    {
        s.head = s.n == 0 ? 0 : (s.head + 1) % kRing;
        if (s.n < kRing) ++s.n;
        Sample& a = s.ring[s.head];
        a.p[0] = at[0]; a.p[1] = at[1]; a.p[2] = at[2]; a.s = Sat(strength); a.t = now;
    }
    else if (s.n > 0 && !StrandLive(s, now) && strength <= 0.0f) { s.n = 0; s.head = 0; }
    s.last[0] = at[0]; s.last[1] = at[1]; s.last[2] = at[2]; s.lastT = now; s.primed = true;
}
inline float AgeFade(float age01) { const float k = 1.0f - Sat(age01); return k * std::sqrt(k); }
// w of a point: floor(alpha x 1000) + age01 x 0.99 (planefx_fx.hlsl takes them apart again).
inline float PackW(float alpha, float age01) { return std::floor(Sat(alpha) * 1000.0f + 0.5f) + Sat(age01) * 0.99f; }
inline void  UnpackW(float w, float& alpha, float& age01) { const float f = std::floor(w); alpha = f / 1000.0f; age01 = (w - f) / 0.99f; }

// The strand's kPoints points, newest first: point 0 = the emitter now (when `live`: its plane is still flown),
// then the ring; what is left repeats the last point with no alpha. Returns how many points show.
// alphaScale = the strand's ceiling ([planefx] trail_alpha / contrail_alpha).
inline int StrandPoints(const Strand& s, bool live, const float at[3], float strength, float now, float alphaScale, float out[kPoints][4])
{
    int k = 0, lit = 0;
    float prev[3] = { 0.0f, 0.0f, 0.0f };
    if (live && s.n > 0)
    {
        const float a = Sat(strength) * alphaScale;
        out[k][0] = at[0]; out[k][1] = at[1]; out[k][2] = at[2]; out[k][3] = PackW(a, 0.0f);
        prev[0] = at[0]; prev[1] = at[1]; prev[2] = at[2];
        if (a >= 0.0005f) ++lit;
        ++k;
    }
    for (int i = 0; i < s.n && k < kPoints; ++i)
    {
        const Sample& a = s.ring[(s.head + kRing - i) % kRing];
        const float age = s.life > 0.0f ? (now - a.t) / s.life : 1.0f;
        const float al = age >= 1.0f || age < 0.0f ? 0.0f : a.s * AgeFade(age) * alphaScale;
        out[k][0] = a.p[0]; out[k][1] = a.p[1]; out[k][2] = a.p[2]; out[k][3] = PackW(al, age);
        prev[0] = a.p[0]; prev[1] = a.p[1]; prev[2] = a.p[2];
        if (al >= 0.0005f) ++lit;
        ++k;
    }
    for (; k < kPoints; ++k) { out[k][0] = prev[0]; out[k][1] = prev[1]; out[k][2] = prev[2]; out[k][3] = PackW(0.0f, 1.0f); }
    return lit;
}

// ---- the block the shader reads (IniParams kSlot0 .. kSlot0 + kSlots - 1) -------------------------
//  slot  0      x strand mask (bit s = strand s shows), y / z the screen's size (the ini's), w SENTINEL (the ini's)
//        1..4   the view-projection's rows (row vectors: clip = p.x r0 + p.y r1 + p.z r2 + r3)
//        5      half widths of strands 0..3 (u)
//        6      x speed streaks 0..1, y a clock (s, wraps at 600), z +1 / -1 (flip_y), w the ini's (its depth switch: never written)
//        7..70  4 strands x 16 points: xyz world, w = PackW
//        71     the tail guard: w SENTINEL 2 (the ini's) - proves the array is long enough
enum : int { kSlot0 = 27, kSlots = 72, kHdr = 7, kFloats = kSlots * 4 };
static const float kSentinelA = 61283.375f, kSentinelB = 61283.625f;
struct Block { float f[kFloats]; };
inline void BlockClear(Block& b) { std::memset(&b, 0, sizeof(b)); b.f[6 * 4 + 2] = 1.0f; }
inline void BlockSetCam(Block& b, const float vp[16], bool flipY)
{
    for (int i = 0; i < 16; ++i) b.f[4 + i] = vp[i];
    b.f[6 * 4 + 2] = flipY ? -1.0f : 1.0f;
}
inline void BlockSetStrand(Block& b, int s, const float pts[kPoints][4], float halfWidth, bool lit)
{
    if (s < 0 || s >= kStrands) return;
    for (int i = 0; i < kPoints; ++i) for (int c = 0; c < 4; ++c) b.f[(kHdr + s * kPoints + i) * 4 + c] = pts[i][c];
    b.f[5 * 4 + s] = halfWidth;
    if (lit) b.f[0] = static_cast<float>(static_cast<int>(b.f[0]) | (1 << s));
}
// clip = (p, 1) x m (row vectors; gfx2_model.h Project)
inline bool Project(const float m[16], const float p[3], float out[4])
{
    for (int c = 0; c < 4; ++c) out[c] = p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + m[12 + c];
    return Fin(out[0]) && Fin(out[1]) && Fin(out[2]) && Fin(out[3]);
}
// Is m the view-projection of a camera at pos looking along fwd? A point 10 u ahead lands in the middle of the
// screen with w ~ 10 (rain3.h's check).
inline bool CamSane(const float m[16], const float pos[3], const float fwd[3])
{
    float a[3], c[4];
    for (int k = 0; k < 3; ++k) a[k] = pos[k] + 10.0f * fwd[k];
    if (!Project(m, a, c) || !(c[3] > 1.0f)) return false;
    return std::fabs(c[0] / c[3]) < 0.05f && std::fabs(c[1] / c[3]) < 0.05f && std::fabs(c[3] - 10.0f) < 0.5f;
}
// The projection's vertical scale (cot(fov / 2)): |column 1 of the 3 x 3 part|.
inline float ProjScaleY(const float m[16]) { return std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]); }
// One corner of a ribbon segment on the screen, exactly as the vertex shader builds it (NDC x, y; false = an end is
// behind the camera: the shader drops the segment). side = -1 / +1, aspect = width / height.
inline bool RibbonCorner(const float m[16], const float p0[3], const float p1[3], bool atP1, float side, float halfWidth, float aspect,
                         float out[2])
{
    float c0[4], c1[4];
    if (!Project(m, p0, c0) || !Project(m, p1, c1) || c0[3] < 0.2f || c1[3] < 0.2f) return false;
    const float n0[2] = { c0[0] / c0[3], c0[1] / c0[3] }, n1[2] = { c1[0] / c1[3], c1[1] / c1[3] };
    float d[2] = { (n1[0] - n0[0]) * aspect, n1[1] - n0[1] };
    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    if (l < 1e-6f) { d[0] = 1.0f; d[1] = 0.0f; } else { d[0] /= l; d[1] /= l; }
    const float* c = atP1 ? c1 : c0; const float* nn = atP1 ? n1 : n0;
    const float px = halfWidth * ProjScaleY(m) / c[3];        // the half width as a share of the half screen height
    out[0] = nn[0] + side * (-d[1]) * px / aspect; out[1] = nn[1] + side * d[0] * px;
    return true;
}

} // namespace pfxm
