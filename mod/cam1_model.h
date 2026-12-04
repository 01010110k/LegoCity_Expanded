// =============================================================================================
//  cam1_model.h - [cam1] the vehicle / flight follow camera: pure logic (Notes 112). No game memory, no Windows
//  calls except the ini reader (GetPrivateProfileStringA; inicache.h routes it in the DLL). Harness:
//  test\cam1_harness.cpp.
//
//  The game's chase camera (one block per player, 0x141C96130 + p * 0x35D0) turns itself in 0x1408F27C0
//  (ChaseCameraDefaultUpdateVelocity360 slot 1's body, one call site 0x1408F4DDA). There, from the live profile
//  [req + 0xF0] (a per-camera copy at cam + 0x3510, filled from stuff\chasecam\<profile>.txt):
//    +0x44 pan_auto_rotate_speed     - auto turn while the stick is free (0 in every shipped profile but train_cam_left)
//    +0x4C pan_user_rotate_speed     - the right stick's turn rate, rad/s at full stick (1.0 = 57 deg/s), yaw AND pitch
//    +0x50 moving_auto_rotate_speed  - the drift back behind a vehicle moving forward (in_vehicle: 3.55 rad/s);
//                                       it starts the very frame the stick is let go (the idle timer is zeroed).
//  cam1 lends the camera other numbers for the duration of that one call and puts the profile's back after it:
//    user turn  = stock x stick_sens;
//    drift back = 0 until recenter_delay s after the stick was last used, then eased in over recenter_ease s up to
//                 recenter_speed deg/s;
//  and, after the call, puts a floor under the camera's elevation above its look-at point (pitch_min deg) by adding
//  to the request's eye delta (req + 0x80), the same field the game's own turn and height-seek write.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace cam1m {

static const float kPi = 3.14159265358979f;
static const float kDeg = kPi / 180.0f;

struct Cfg
{
    int   enable;            // [vehcam] enable
    float pitch_min;         // deg: the camera never sits lower than this above its look-at point (vehicles, jetpack)
    float recenter_delay;    // s without right stick before the camera starts to drift back behind the vehicle
    float recenter_speed;    // deg/s: the drift-back's top speed (0 = never drift back)
    float recenter_ease;     // s: the drift back eases in over this long after the delay
    float stick_sens;        // x the game's right-stick turn rate (1 = stock)
    float stick_deadzone;    // |stick| above this counts as "the player is turning the camera"
    int   vehicles;          // the vehicle camera (cars, bikes, boats, the helicopter, the aeroplanes)
    int   jetpack;           // the on-foot camera while a jetpack flight is on (stick + pitch floor; no drift back on foot)
    int   pitch_floor;       // 0 = no pitch floor at all
    int   log;               // one line per player and camera kind
};

static inline Cfg Defaults()
{
    Cfg c;
    c.enable = 1;
    c.pitch_min = 5.0f;
    c.recenter_delay = 1.75f;
    c.recenter_speed = 180.0f;
    c.recenter_ease = 0.75f;
    c.stick_sens = 3.0f;
    c.stick_deadzone = 0.12f;
    c.vehicles = 1;
    c.jetpack = 1;
    c.pitch_floor = 1;
    c.log = 1;
    return c;
}

static inline bool Fin(float v) { return v == v && v < 3.0e38f && v > -3.0e38f; }
static inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float Fix(float v, float def, float lo, float hi) { return Fin(v) ? Clamp(v, lo, hi) : def; }

// Out-of-range / non-numbers -> clamped / the default.
static inline Cfg Sanitize(Cfg c)
{
    const Cfg d = Defaults();
    c.enable = c.enable ? 1 : 0;
    c.pitch_min = Fix(c.pitch_min, d.pitch_min, -30.0f, 45.0f);
    c.recenter_delay = Fix(c.recenter_delay, d.recenter_delay, 0.0f, 30.0f);
    c.recenter_speed = Fix(c.recenter_speed, d.recenter_speed, 0.0f, 720.0f);
    c.recenter_ease = Fix(c.recenter_ease, d.recenter_ease, 0.0f, 10.0f);
    c.stick_sens = Fix(c.stick_sens, d.stick_sens, 0.1f, 10.0f);
    c.stick_deadzone = Fix(c.stick_deadzone, d.stick_deadzone, 0.02f, 0.9f);
    c.vehicles = c.vehicles ? 1 : 0;
    c.jetpack = c.jetpack ? 1 : 0;
    c.pitch_floor = c.pitch_floor ? 1 : 0;
    c.log = c.log ? 1 : 0;
    return c;
}

// A missing key keeps the default (GetPrivateProfileStringA returns the default text).
static inline float IniF(const char* path, const char* key, float def)
{
    char d[32], b[64];
    std::snprintf(d, sizeof(d), "%g", def);
    GetPrivateProfileStringA("vehcam", key, d, b, sizeof(b), path);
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
    c.pitch_min = IniF(path, "pitch_min", d.pitch_min);
    c.recenter_delay = IniF(path, "recenter_delay", d.recenter_delay);
    c.recenter_speed = IniF(path, "recenter_speed", d.recenter_speed);
    c.recenter_ease = IniF(path, "recenter_ease", d.recenter_ease);
    c.stick_sens = IniF(path, "stick_sens", d.stick_sens);
    c.stick_deadzone = IniF(path, "stick_deadzone", d.stick_deadzone);
    c.vehicles = IniI(path, "vehicles", d.vehicles);
    c.jetpack = IniI(path, "jetpack", d.jetpack);
    c.pitch_floor = IniI(path, "pitch_floor", d.pitch_floor);
    c.log = IniI(path, "log", d.log);
    return Sanitize(c);
}

// The game's stick decode (0x1408F2A57..0x1408F2A89): (byte - 128) / 128.
static inline float StickAxis(unsigned char b) { return (static_cast<float>(b) - 128.0f) * (1.0f / 128.0f); }

enum Kind { kNone = 0, kVehicle = 1, kJetpack = 2 };

struct Player
{
    double lastStick;        // when the stick was last used (s); < 0 = never
    float  hdir[2];          // the last good horizontal direction look-at -> eye (x, z), for a camera right above / below
    bool   hdirOk;
};

static inline Player NewPlayer() { Player p; p.lastStick = -1.0e9; p.hdir[0] = 0.0f; p.hdir[1] = 1.0f; p.hdirOk = false; return p; }

// What the camera gets for this one call (the profile's three fields, all rad/s).
struct Gains
{
    float user;              // +0x4C
    float panAuto;           // +0x44
    float movingAuto;        // +0x50
    bool  stick;             // the stick is being used this frame
    float idle;              // s since the stick was last used
};

// stock*: the profile's own values this frame. now: seconds (any monotonic clock).
static inline Gains Plan(const Cfg& c, Player& st, double now, float sx, float sy, Kind kind,
                         float stockUser, float stockPan, float stockMoving)
{
    Gains g;
    g.stick = std::fabs(sx) > c.stick_deadzone || std::fabs(sy) > c.stick_deadzone;
    if (g.stick) st.lastStick = now;
    g.idle = static_cast<float>(now - st.lastStick);
    if (!(g.idle >= 0.0f)) g.idle = 0.0f;                    // a clock step backwards: treat as just used
    g.user = stockUser * c.stick_sens;
    g.panAuto = stockPan;
    g.movingAuto = stockMoving;
    if (kind != kVehicle) return g;                           // on foot (jetpack): the stick only; the game never drifts back on foot
    float ramp = 0.0f;
    if (g.idle >= c.recenter_delay)
        ramp = c.recenter_ease > 0.0f ? Clamp((g.idle - c.recenter_delay) / c.recenter_ease, 0.0f, 1.0f) : 1.0f;
    const float speed = c.recenter_speed * kDeg * ramp;
    g.movingAuto = speed;                                     // the drift back behind a moving vehicle
    g.panAuto = stockPan > 0.0f ? (stockPan < speed ? stockPan : speed) : 0.0f;   // a profile's own idle turn, held as well
    return g;
}

// Elevation (rad) of eye e above look-at l; false if they coincide.
static inline bool Elevation(const float e[3], const float l[3], float& elev, float& len)
{
    const float dx = e[0] - l[0], dy = e[1] - l[1], dz = e[2] - l[2];
    len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(len > 1.0e-4f) || !Fin(len)) return false;
    elev = std::asin(Clamp(dy / len, -1.0f, 1.0f));
    return true;
}

// The pitch floor. e = where the eye is going this frame, l = the look-at point. If the eye sits lower than
// minRad above l, out = the eye raised onto the floor at the same distance and the same compass direction
// (st.hdir when the eye is right above / below l). Returns true when it moved the eye. Distances outside
// 0.2 .. 400 u are left alone (not a follow camera).
static inline bool PitchFloor(Player& st, const float e[3], const float l[3], float minRad, float out[3])
{
    out[0] = e[0]; out[1] = e[1]; out[2] = e[2];
    float elev = 0.0f, len = 0.0f;
    if (!Elevation(e, l, elev, len) || len < 0.2f || len > 400.0f) return false;
    const float hx = e[0] - l[0], hz = e[2] - l[2];
    const float h = std::sqrt(hx * hx + hz * hz);
    if (h > 0.05f * len) { st.hdir[0] = hx / h; st.hdir[1] = hz / h; st.hdirOk = true; }
    if (elev >= minRad) return false;
    if (!st.hdirOk) return false;                             // straight below and no direction known yet: leave it
    const float c = std::cos(minRad) * len, s = std::sin(minRad) * len;
    out[0] = l[0] + st.hdir[0] * c;
    out[1] = l[1] + s;
    out[2] = l[2] + st.hdir[1] * c;
    return true;
}

} // namespace cam1m
