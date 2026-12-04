// =============================================================================================
//  poolsound_model.h - [poolsound1] the Backrooms' pool-room acoustics: pure logic (Notes 114). No game memory, no
//  Windows calls except the ini reader (GetPrivateProfileStringA; inicache.h routes it in the DLL).
//  Harness: test\poolsound_harness.cpp.
//
//  The game's own reverb (NuSoundEffectReverbXAudio, *0x141C4E7E8) takes nine floats (SetParams 0x140424120 [P]):
//    [0] reflections gain / 20 dB   -> XAUDIO2FX_REVERB_PARAMETERS.ReflectionsGain = [0] x 20
//    [1] decay time s               -> DecayTime (at least 0.1)
//    [2] density %                  -> Density
//    [3] room size ft               -> RoomSize
//    [4] pre-delay s                -> ReflectionsDelay = (int)([4] x 1000) ms
//    [5] echo delay s               -> FXEcho Delay = [5] x 1000 ms, echo WetDryMix 0.5 when [5] > 0, else 0
//    [6] echo feedback              -> FXEcho Feedback
//    [7] room filter / 20000 Hz     -> RoomFilterFreq (at least 20)
//    [8] wet mix                    -> the wet bus's volume; the dry bus gets 1 - [8] / 2
//  and always writes RoomFilterHF = -20 dB (a dark tail). poolsound1 touches four more bytes of the 52-byte
//  parameter block after that (Touch) and sends it again in the same operation set.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>

namespace psm {

struct Cfg
{
    int   enable;          // the whole feature
    int   reverb;          // the pool-room reverb
    float reverb_mix;      // wet bus volume 0..1 (the game's own areas use 0.15 .. 0.3)
    float decay;           // s
    float room_size;       // ft, 1..100
    float density;         // %, 0..100
    float predelay;        // s, first reflection
    float early_db;        // reflections gain, dB (strong early reflections: tile)
    float reverb_db;       // late reverb gain, dB
    float bright_db;       // the room filter's high-frequency cut, dB (the game's own: -20; 0 = brightest)
    float lowpass;         // the room filter frequency / 20000 Hz
    float echo_delay;      // s, 0 = no echo
    float echo_feedback;   // 0..0.9
    float fade;            // s, the cross-fade in / out
    int   coop;            // 0: on when a player is in a pool room and nobody is outside the Backrooms; 1: any player
    int   splash;          // water footsteps + land / jump splashes
    float splash_volume;   // x the footstep's own volume
    int   step_replace;    // 1: the water step replaces the dry one; 0: both
    float land_volume;     // the splash on landing in the water
    float jump_volume;     // the splash on jumping out of the water
    float water_above;     // u above the surface that still counts as in the water
    float water_below;     // u below the surface (deeper = not in this pool)
    int   log;
};

static inline Cfg Defaults()
{
    Cfg c;
    c.enable = 1; c.reverb = 1;
    c.reverb_mix = 0.5f; c.decay = 3.0f; c.room_size = 100.0f; c.density = 85.0f; c.predelay = 0.012f;
    c.early_db = 6.0f; c.reverb_db = 2.0f; c.bright_db = -3.0f; c.lowpass = 0.6f;
    c.echo_delay = 0.19f; c.echo_feedback = 0.3f; c.fade = 1.0f; c.coop = 0;
    c.splash = 1; c.splash_volume = 1.0f; c.step_replace = 1; c.land_volume = 0.7f; c.jump_volume = 0.5f;
    c.water_above = 0.12f; c.water_below = 2.5f; c.log = 1;
    return c;
}

static inline float Clampf(float v, float lo, float hi, float def)
{
    if (!std::isfinite(v)) return def;
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline Cfg Sanitize(Cfg c)
{
    const Cfg d = Defaults();
    c.enable = c.enable ? 1 : 0; c.reverb = c.reverb ? 1 : 0;
    c.reverb_mix = Clampf(c.reverb_mix, 0.0f, 1.0f, d.reverb_mix);
    c.decay = Clampf(c.decay, 0.1f, 20.0f, d.decay);
    c.room_size = Clampf(c.room_size, 1.0f, 100.0f, d.room_size);
    c.density = Clampf(c.density, 0.0f, 100.0f, d.density);
    c.predelay = Clampf(c.predelay, 0.0f, 0.3f, d.predelay);
    c.early_db = Clampf(c.early_db, -100.0f, 20.0f, d.early_db);
    c.reverb_db = Clampf(c.reverb_db, -100.0f, 20.0f, d.reverb_db);
    c.bright_db = Clampf(c.bright_db, -100.0f, 0.0f, d.bright_db);
    c.lowpass = Clampf(c.lowpass, 0.001f, 1.0f, d.lowpass);
    c.echo_delay = Clampf(c.echo_delay, 0.0f, 2.0f, d.echo_delay);
    if (c.echo_delay > 0.0f && c.echo_delay < 0.001f) c.echo_delay = 0.001f;   // FXEcho takes 1 .. 2000 ms
    c.echo_feedback = Clampf(c.echo_feedback, 0.0f, 0.9f, d.echo_feedback);
    c.fade = Clampf(c.fade, 0.0f, 10.0f, d.fade);
    c.coop = c.coop ? 1 : 0; c.splash = c.splash ? 1 : 0; c.step_replace = c.step_replace ? 1 : 0;
    c.splash_volume = Clampf(c.splash_volume, 0.0f, 4.0f, d.splash_volume);
    c.land_volume = Clampf(c.land_volume, 0.0f, 4.0f, d.land_volume);
    c.jump_volume = Clampf(c.jump_volume, 0.0f, 4.0f, d.jump_volume);
    c.water_above = Clampf(c.water_above, 0.0f, 1.0f, d.water_above);
    c.water_below = Clampf(c.water_below, 0.1f, 10.0f, d.water_below);
    c.log = c.log ? 1 : 0;
    return c;
}

// A missing key keeps the default (GetPrivateProfileStringA returns the default text).
static inline float IniF(const char* path, const char* key, float def)
{
    char d[32], b[64];
    std::snprintf(d, sizeof(d), "%g", def);
    GetPrivateProfileStringA("poolsound", key, d, b, sizeof(b), path);
    char* e = nullptr;
    const float v = std::strtof(b, &e);
    return (e && e != b) ? v : def;
}
static inline int IniI(const char* path, const char* key, int def) { return static_cast<int>(IniF(path, key, static_cast<float>(def))); }

static inline Cfg Load(const char* path)
{
    const Cfg d = Defaults();
    Cfg c;
    c.enable = IniI(path, "enable", d.enable);
    c.reverb = IniI(path, "reverb", d.reverb);
    c.reverb_mix = IniF(path, "reverb_mix", d.reverb_mix);
    c.decay = IniF(path, "decay", d.decay);
    c.room_size = IniF(path, "room_size", d.room_size);
    c.density = IniF(path, "density", d.density);
    c.predelay = IniF(path, "predelay", d.predelay);
    c.early_db = IniF(path, "early_db", d.early_db);
    c.reverb_db = IniF(path, "reverb_db", d.reverb_db);
    c.bright_db = IniF(path, "bright_db", d.bright_db);
    c.lowpass = IniF(path, "lowpass", d.lowpass);
    c.echo_delay = IniF(path, "echo_delay", d.echo_delay);
    c.echo_feedback = IniF(path, "echo_feedback", d.echo_feedback);
    c.fade = IniF(path, "fade", d.fade);
    c.coop = IniI(path, "coop", d.coop);
    c.splash = IniI(path, "splash", d.splash);
    c.splash_volume = IniF(path, "splash_volume", d.splash_volume);
    c.step_replace = IniI(path, "step_replace", d.step_replace);
    c.land_volume = IniF(path, "land_volume", d.land_volume);
    c.jump_volume = IniF(path, "jump_volume", d.jump_volume);
    c.water_above = IniF(path, "water_above", d.water_above);
    c.water_below = IniF(path, "water_below", d.water_below);
    c.log = IniI(path, "log", d.log);
    return Sanitize(c);
}

// ------------------------------------------------------------------------------------------------ the reverb
// The nine floats for the game's SetParams, the pool preset at cross-fade position f (0..1): only the wet mix
// follows the fade (the dry bus then goes 1 -> 1 - mix / 2 with it); the room itself is the pool from the first
// frame, so the tail that builds up is already the pool's.
static inline void Block(const Cfg& c, float f, float out[9])
{
    f = Clampf(f, 0.0f, 1.0f, 0.0f);
    out[0] = c.early_db / 20.0f;
    out[1] = c.decay;
    out[2] = c.density;
    out[3] = c.room_size;
    out[4] = c.predelay;
    out[5] = c.echo_delay;
    out[6] = c.echo_feedback;
    out[7] = c.lowpass;
    out[8] = c.reverb_mix * f;
}

// XAUDIO2FX_REVERB_PARAMETERS of XAudio2 2.7 (#pragma pack 1, 52 bytes) - offsets inside the block (effect + 0x80).
enum : int {
    R_WETDRY = 0x00, R_REFL_DELAY = 0x04, R_REVERB_DELAY = 0x08, R_REAR_DELAY = 0x09, R_POS_L = 0x0A, R_POS_R = 0x0B,
    R_POSM_L = 0x0C, R_POSM_R = 0x0D, R_EARLY_DIFF = 0x0E, R_LATE_DIFF = 0x0F, R_LOWEQ_GAIN = 0x10, R_LOWEQ_CUT = 0x11,
    R_HIGHEQ_GAIN = 0x12, R_HIGHEQ_CUT = 0x13, R_ROOM_FREQ = 0x14, R_ROOM_MAIN = 0x18, R_ROOM_HF = 0x1C,
    R_REFL_GAIN = 0x20, R_REVERB_GAIN = 0x24, R_DECAY = 0x28, R_DENSITY = 0x2C, R_ROOM_SIZE = 0x30, R_SIZE = 0x34
};
static inline float RF(const uint8_t* r, int o) { float v; std::memcpy(&v, r + o, 4); return v; }
static inline void WF(uint8_t* r, int o, float v) { std::memcpy(r + o, &v, 4); }
static inline uint32_t RU(const uint8_t* r, int o) { uint32_t v; std::memcpy(&v, r + o, 4); return v; }

// What the game's SetParams writes into the block for these nine floats (0x140424120 .. 0x14042425B) [P] - the
// harness uses it to check Touch against the game's own arithmetic.
static inline void GameSetParams(uint8_t raw[R_SIZE], const float p[9])
{
    WF(raw, R_REFL_GAIN, p[0] * 20.0f);
    WF(raw, R_DECAY, p[1]);
    WF(raw, R_DENSITY, p[2]);
    WF(raw, R_ROOM_SIZE, p[3]);
    const uint32_t ms = static_cast<uint32_t>(static_cast<int64_t>(p[4] * 1000.0f));
    std::memcpy(raw + R_REFL_DELAY, &ms, 4);
    WF(raw, R_ROOM_HF, -20.0f);
    WF(raw, R_ROOM_FREQ, p[7] * 20000.0f);
    if (RF(raw, R_DECAY) < 0.1f) WF(raw, R_DECAY, 0.1f);
    if (RF(raw, R_ROOM_FREQ) < 20.0f) WF(raw, R_ROOM_FREQ, 20.0f);
}

// The game's constructor values (0x140423BC0 .. 0x140423C4A) [P]: wet 100 %, reflections 5 ms, reverb delay 5,
// rear 5, positions 6 / 6 / 27 / 27, diffusion 8 / 8, low EQ 8 / 4, high EQ 8 / 4, filter 5000 Hz / 0 / 0 dB.
static inline void GameCtor(uint8_t raw[R_SIZE])
{
    std::memset(raw, 0, R_SIZE);
    WF(raw, R_WETDRY, 100.0f);
    const uint32_t five = 5; std::memcpy(raw + R_REFL_DELAY, &five, 4);
    const uint8_t b[12] = { 5, 5, 6, 6, 27, 27, 8, 8, 8, 4, 8, 4 };
    std::memcpy(raw + R_REVERB_DELAY, b, 12);
    WF(raw, R_ROOM_FREQ, 5000.0f);
}

// poolsound1's own touches after the game's SetParams: a bright tail (RoomFilterHF), a known late gain (the game
// never writes ReverbGain: the constructor leaves it as allocated [U]), a later onset of the late field for a big
// hall, and a little less diffusion so the tiles' flutter is heard.
static inline void Touch(const Cfg& c, uint8_t raw[R_SIZE])
{
    WF(raw, R_ROOM_HF, c.bright_db);
    WF(raw, R_REVERB_GAIN, c.reverb_db);
    WF(raw, R_ROOM_MAIN, 0.0f);
    WF(raw, R_WETDRY, 100.0f);
    raw[R_REVERB_DELAY] = 24;
    raw[R_EARLY_DIFF] = 6;
    raw[R_LATE_DIFF] = 10;
}

// XAudio2 2.7's limits for the reverb (XAUDIO2FX_REVERB_MIN_* / MAX_*): a block outside them is refused by
// SetEffectParameters, so nothing is sent unless this says yes.
static inline bool ValidReverb(const uint8_t r[R_SIZE])
{
    auto in = [](float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; };
    return in(RF(r, R_WETDRY), 0.0f, 100.0f) && RU(r, R_REFL_DELAY) <= 300 && r[R_REVERB_DELAY] <= 85 && r[R_REAR_DELAY] <= 5 &&
           r[R_POS_L] <= 30 && r[R_POS_R] <= 30 && r[R_POSM_L] <= 30 && r[R_POSM_R] <= 30 && r[R_EARLY_DIFF] <= 15 && r[R_LATE_DIFF] <= 15 &&
           r[R_LOWEQ_GAIN] <= 12 && r[R_LOWEQ_CUT] <= 9 && r[R_HIGHEQ_GAIN] <= 8 && r[R_HIGHEQ_CUT] <= 14 &&
           in(RF(r, R_ROOM_FREQ), 20.0f, 20000.0f) && in(RF(r, R_ROOM_MAIN), -100.0f, 0.0f) && in(RF(r, R_ROOM_HF), -100.0f, 0.0f) &&
           in(RF(r, R_REFL_GAIN), -100.0f, 20.0f) && in(RF(r, R_REVERB_GAIN), -100.0f, 20.0f) && in(RF(r, R_DECAY), 0.1f, 1.0e9f) &&
           in(RF(r, R_DENSITY), 0.0f, 100.0f) && in(RF(r, R_ROOM_SIZE), 1.0f, 100.0f);
}

// A linear cross-fade: `secs` for a full 0 <-> 1 swing; 0 = a cut.
static inline float Approach(float cur, float target, float dt, float secs)
{
    if (!std::isfinite(cur)) cur = 0.0f;
    if (secs <= 0.0f || !std::isfinite(dt)) return target;
    const float step = dt / secs;
    if (cur < target) { cur += step; if (cur > target) cur = target; }
    else if (cur > target) { cur -= step; if (cur < target) cur = target; }
    return cur;
}

// Co-op: the game mixes ONE sound field for the whole screen (one master voice, one reverb), so the choice is per
// game, not per view. coop 0: on when at least one player stands in a pool room and every player present is inside
// the Backrooms (a partner up in the city keeps the city dry); coop 1: on whenever any player is in a pool room.
struct Who { bool present, inside, pool; };
static inline bool Wanted(const Cfg& c, const Who* w, int n)
{
    if (!c.enable || !c.reverb) return false;
    bool any = false, outside = false;
    for (int k = 0; k < n; ++k)
    {
        if (!w[k].present) continue;
        if (w[k].inside && w[k].pool) any = true;
        if (!w[k].inside) outside = true;
    }
    return any && (c.coop || !outside);
}

// ------------------------------------------------------------------------------------------------ the water
struct Water { int mod; const char* name; float x0, z0, x1, z1, y; };

// The water rect of module `mod` (rows first .. first + count of a table sorted by module) the feet stand in:
// x / z inside the rect, y from `below` under the surface to `above` over it. -1 = dry.
static inline int WaterAt(const Water* w, int first, int count, float x, float y, float z, float above, float below)
{
    for (int i = first; i < first + count; ++i)
    {
        const Water& r = w[i];
        if (x >= r.x0 && x <= r.x1 && z >= r.z0 && z <= r.z1 && y <= r.y + above && y >= r.y - below) return i;
    }
    return -1;
}

// Rows per module: first[m] / count[m] for a table sorted by module (returns false if it is not sorted or a module
// index is out of range).
static inline bool IndexWater(const Water* w, int n, int nMods, int* first, int* count)
{
    for (int m = 0; m < nMods; ++m) { first[m] = 0; count[m] = 0; }
    int last = -1;
    for (int i = 0; i < n; ++i)
    {
        const int m = w[i].mod;
        if (m < 0 || m >= nMods || m < last) return false;
        if (m != last) { first[m] = i; last = m; }
        ++count[m];
    }
    return true;
}

// ------------------------------------------------------------------------------------------------ land / jump
// One player's feet, frame by frame: a landing in the water after at least 0.18 s in the air = a splash as strong as
// the fall was fast; leaving the water upward (a jump, vy > 1.5 u/s) = a smaller one. Never two within 0.25 s.
struct Track { bool init; bool air; float airT, minVy, since; };
static inline Track NewTrack() { Track t; t.init = false; t.air = false; t.airT = 0.0f; t.minVy = 0.0f; t.since = 9.0f; return t; }
enum Ev { evNone = 0, evLand = 1, evJump = 2 };

static inline Ev TrackStep(Track& t, bool wet, bool grounded, float vy, float dt, float* strength)
{
    if (!std::isfinite(vy)) vy = 0.0f;
    if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;
    *strength = 0.0f;
    t.since += dt;
    if (!t.init) { t.init = true; t.air = !grounded; t.airT = 0.0f; t.minVy = vy; return evNone; }
    Ev ev = evNone;
    if (!grounded)
    {
        if (!t.air)
        {
            t.air = true; t.airT = 0.0f; t.minVy = vy;
            if (wet && vy > 1.5f && t.since >= 0.25f) { ev = evJump; *strength = 1.0f; }
        }
        t.airT += dt;
        if (vy < t.minVy) t.minVy = vy;
    }
    else
    {
        if (t.air && wet && t.airT >= 0.18f && t.since >= 0.25f)
        {
            ev = evLand;
            const float s = (-t.minVy - 1.0f) / 6.0f;
            *strength = s < 0.25f ? 0.25f : (s > 1.0f ? 1.0f : s);
        }
        t.air = false; t.airT = 0.0f; t.minVy = 0.0f;
    }
    if (ev != evNone) t.since = 0.0f;
    return ev;
}

} // namespace psm
