// =============================================================================================
//  kbm_model.h - [kbm1] keyboard-and-mouse controls, the pure part (no Windows, no game memory):
//  the [controls] settings, W / S into a vehicle's source input block, and the mouse -> right
//  stick shaping for the camera. kbm.h is the runtime; test\kbm_harness.cpp tests this. Notes 82.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cmath>
#include <cstdlib>

// [controls] in lcudrive.ini (config.h loads it into Config::kbm)
struct KbmConfig
{
    // W / S drive
    int   ws_drive       = 1;      // 0 = W / S do nothing in vehicles (the game's J / K only)
    int   ws_boat        = 1;      // boats too
    int   ws_bike        = 0;      // motorbikes too (off: on a bike W / S are the stunt lean, [bike] lean_keys)
    int   ws_fwd_key     = 0x57;   // virtual key: W (AZERTY: 0x5A = Z)
    int   ws_back_key    = 0x53;   // virtual key: S
    int   ws_brake_slide = 1;      // 1 = S while rolling forward is the game's own brake key (K: the power slide
                                   // when steering); 0 = a plain service brake
    // mouse camera
    int   mouse_look     = 1;      // 0 = the mouse does not turn the camera
    float mouse_sens     = 1.0f;   // x
    float mouse_sens_y   = 1.0f;   // the vertical, relative to mouse_sens
    int   mouse_invert_y = 0;      // 1 = mouse forward looks down
    float mouse_curve    = 1.0f;   // > 1 undoes a game response curve on the stick (out = in^(1/curve))
    float mouse_hold_veh = 1.5f;   // s after the last mouse move that a vehicle's chase camera does not swing back
    float mouse_hold_foot = 0.0f;  // the same on foot (0 = the game's own camera behaviour)
    float mouse_hold_eps = 0.12f;  // the stick deflection used for the hold (alternating sign: no net turn)
    int   mouse_device   = 10;     // the game's input device the mouse feeds (10 = KeyboardMouse1); when it is not
                                   // connected, the first connected keyboard device (10 .. 13) instead (fix 2)
    int   mouse_clip     = 0;      // 1 = keep the cursor inside the game window while mouse look is live
    // camera distance cycle: the game's own -> preset 1 .. 4 -> the game's own, per player
    int      cam_cycle    = 1;      // 0 = off (every player on the game's own camera)
    int      cam_key      = 0x56;   // virtual key for the keyboard player: V
    uint32_t cam_pad      = 0x0001; // controller buttons held together (XInput bits; DUP), 0 = none
    float    cam_pad_hold = 0.5f;   // s the buttons must be held (a tap still goes to the game)
    float    cam_smooth   = 5.0f;   // 1/s: how fast a change blends in
    float    cam_preset[4][3] = {   // { distance x the game's own, height + m, side + m (right) }
        { 0.55f, 0.05f, 0.45f },    // 1 close, over the right shoulder
        { 1.35f, 0.15f, 0.0f  },    // 2 further
        { 1.75f, 0.35f, 0.0f  },    // 3 further still
        { 2.40f, 0.70f, 0.0f  },    // 4 far
    };
};

namespace kbmm {

inline float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline bool  Fin(float v) { return v == v && v < 3.0e38f && v > -3.0e38f; }

// ---- who is on the keyboard ----------------------------------------------------------------------
// The game's port table (exe+0x1A97FA0: 4 x {int device, u8 enabled}) - devices 10 .. 13 are the
// keyboard slots (KeyboardMouse1, Keyboard1, KeyboardMouse2, Keyboard2) [P 0x14043C8F9, 0x140440974].
// The keyboard player = the first of players 1 / 2 whose port holds a keyboard device; none = player 1.
struct Port { int dev; bool en; };
inline bool IsKeyboardDevice(int dev) { return dev >= 10 && dev <= 13; }
// [fix 2, 2026-12-01] In play no port held a keyboard device (the log's device list: no device had a port), so this
// fell back to player 1 even when player 1 had the controller. Next rule: the one of players 1 / 2 without a controller
// of their own (pad.h PortFor < 0), player 2 only while in the game.
inline int KeyboardPlayer(const Port* ports, int n, const bool hasPad[2] = nullptr, bool p2Here = false)
{
    for (int p = 0; p < n && p < 2; ++p) if (ports[p].en && IsKeyboardDevice(ports[p].dev)) return p;
    if (hasPad && hasPad[0] && p2Here && !hasPad[1]) return 1;
    return 0;
}

// The pad the mouse feeds: the configured device when it is connected, else the first connected keyboard device
// (10 .. 13). [P, live log 2026-11-30: KeyboardMouse1 (10) was not connected; Keyboard1 (11) was the live one]
inline int MouseDevice(int cfg, const bool* connected, int n)
{
    if (cfg >= 0 && cfg < n && connected[cfg]) return cfg;
    for (int d = 10; d <= 13 && d < n; ++d) if (connected[d]) return d;
    return cfg >= 0 && cfg < n ? cfg : (n > 10 ? 10 : -1);
}

// ---- W / S drive -----------------------------------------------------------------------------------
// The source input block (veh+0x360): +0x0C throttle, +0x10 reverse (stopped / reversing), +0x14 service
// brake, +0x18 the brake key while rolling forward (the game's power slide), +0x34 active byte. The game
// rewrites it every frame before the vehicle's Update, so writing it there is a one-frame addition.
enum Kind { kCar = 0, kBike = 1, kBoat = 2 };
struct Pedals { float thr, rev, brk, slide; };
struct WsIn
{
    bool  fwdKey, backKey;          // W / S down (and the game in the foreground)
    bool  chord;                    // Ctrl or Alt down: a mod hotkey, not driving
    bool  active;                   // the block's +0x34: the game's controls are on
    float vFwd;                     // forward speed, u/s
    Kind  kind;
};
// Returns true when it changed something. Only ever raises a field (max), so J / K keep working.
inline bool WsApply(const KbmConfig& c, const WsIn& in, Pedals& p)
{
    if (!c.ws_drive || in.chord || !in.active) return false;
    if (in.kind == kBoat && !c.ws_boat) return false;
    if (in.kind == kBike && !c.ws_bike) return false;
    bool changed = false;
    if (in.fwdKey && !(p.thr >= 1.0f)) { p.thr = 1.0f; changed = true; }
    if (in.backKey)
    {
        // a boat: the reverse field is its brake and its reverse; a car / bike: the game's own rule for the
        // brake key - while rolling forward it arrives in +0x18 (power slide), else in +0x10 (reverse)
        float* f = &p.rev;
        if (in.kind != kBoat && in.vFwd > 0.5f) f = c.ws_brake_slide ? &p.slide : &p.brk;
        if (!(*f >= 1.0f)) { *f = 1.0f; changed = true; }
    }
    return changed;
}

// [fix 2] The game's control copy 0x1404AC720 (cars, bikes, boats: src -> working block, from vslot 0x310) drops a
// source throttle in two cases [P]: the stick-direction drive mode (src+0x38 set by the player's input writer
// 0x1406CAA7C for vehicles whose user data says so) - throttle zeroed, then the stick direction's length used - and
// a > 45 deg tilt (0x1404AC92B). So W is also raised in the WORKING block right after the copy (CtrlCopy hook),
// except when tilted the way the game cuts it. upDotDown = -dot(instance up row, the vehicle's gravity direction).
inline bool WsPostCopy(bool wantThr, float upDotDown, float tiltLimit, float& workThr)
{
    if (!wantThr || !Fin(upDotDown) || !(upDotDown > tiltLimit)) return false;
    if (workThr >= 1.0f) return false;
    workThr = 1.0f;
    return true;
}

// ---- the mouse -> the right stick ------------------------------------------------------------------
// The engine reads the mouse every frame (DirectInput, absolute axis mode) into the input manager:
// +0x63B0 / +0x63B2 the X / Y positions as 16-bit words that wrap [P 0x1404438A5..0x1404438B8].
inline int WrapDelta(uint16_t cur, uint16_t prev) { return static_cast<int16_t>(static_cast<uint16_t>(cur - prev)); }

static const float kCountsPerStickFrame = 40.0f;   // counts that make one full-stick 1/60 s at sens 1
static const float kMaxPendingFrames    = 18.0f;   // at most 0.3 s of full stick queued (a big flick)

struct Look
{
    bool     init;
    uint16_t lastX, lastY;
    float    pendX, pendY;          // queued turn, in full-stick 1/60 s frames
    float    holdLeft;              // s of chase-camera hold left
    bool     flip;                  // the hold's alternating sign
};

struct LookIn
{
    bool     live;                  // focus, not paused, world running, mouse_look on
    uint16_t rawX, rawY;
    float    dt;                    // s since the last step
    bool     inVehicle;
};
struct LookOut { bool write; float x, y; };   // x: + = right, y: + = up (a controller stick's convention)

inline void LookReset(Look& s) { s.pendX = s.pendY = 0.0f; s.holdLeft = 0.0f; s.flip = false; }

inline float Shape(float v, float curve)
{
    if (!(curve > 1.001f) || v == 0.0f) return v;
    const float a = std::pow(std::fabs(v), 1.0f / curve);
    return v < 0.0f ? -a : a;
}

inline LookOut LookStep(Look& s, const KbmConfig& c, const LookIn& in)
{
    LookOut o = { false, 0.0f, 0.0f };
    if (!s.init || !in.live || !c.mouse_look)
    {
        // resync without a turn: positions that moved while we were not looking (a menu, alt-tab) are not a flick
        s.init = true; s.lastX = in.rawX; s.lastY = in.rawY; LookReset(s);
        return o;
    }
    const int dx = WrapDelta(in.rawX, s.lastX), dy = WrapDelta(in.rawY, s.lastY);
    s.lastX = in.rawX; s.lastY = in.rawY;
    const float dt = Clampf(Fin(in.dt) ? in.dt : 1.0f / 60.0f, 1.0f / 240.0f, 0.1f);
    const float sens = Clampf(Fin(c.mouse_sens) ? c.mouse_sens : 1.0f, 0.0f, 20.0f);
    const float sy = Clampf(Fin(c.mouse_sens_y) ? c.mouse_sens_y : 1.0f, 0.0f, 20.0f);
    // DirectInput Y grows toward the user (mouse pulled back): forward = up unless inverted
    const float ky = c.mouse_invert_y ? 1.0f : -1.0f;
    s.pendX = Clampf(s.pendX + dx * sens / kCountsPerStickFrame, -kMaxPendingFrames, kMaxPendingFrames);
    s.pendY = Clampf(s.pendY + ky * dy * sens * sy / kCountsPerStickFrame, -kMaxPendingFrames, kMaxPendingFrames);
    // this frame can carry dt * 60 frames' worth at full stick; the rest waits for the next frames
    const float cap = dt * 60.0f;
    float x = Clampf(s.pendX / cap, -1.0f, 1.0f), y = Clampf(s.pendY / cap, -1.0f, 1.0f);
    s.pendX -= x * cap; s.pendY -= y * cap;
    if (std::fabs(s.pendX) < 1e-4f) s.pendX = 0.0f;
    if (std::fabs(s.pendY) < 1e-4f) s.pendY = 0.0f;
    const bool moving = x != 0.0f || y != 0.0f;
    const float hold = in.inVehicle ? c.mouse_hold_veh : c.mouse_hold_foot;
    if (moving) s.holdLeft = Fin(hold) && hold > 0.0f ? (hold > 10.0f ? 10.0f : hold) : 0.0f;
    else if (s.holdLeft > 0.0f) s.holdLeft = s.holdLeft > dt ? s.holdLeft - dt : 0.0f;
    if (moving)
    {
        o.write = true; o.x = Shape(x, c.mouse_curve); o.y = Shape(y, c.mouse_curve);
        return o;
    }
    if (s.holdLeft > 0.0f)
    {
        // the chase camera swings back once the stick is let go: keep it "held" with a tiny deflection that
        // alternates its sign every frame - no net turn, but never a released stick
        const float e = Clampf(Fin(c.mouse_hold_eps) ? c.mouse_hold_eps : 0.0f, 0.0f, 0.5f);
        if (e > 0.0f)
        {
            s.flip = !s.flip;
            o.write = true; o.x = s.flip ? e : -e; o.y = 0.0f;
        }
    }
    return o;
}

// The pad's right stick after the engine's own post-process (0x1402E7F70) [P 0x1402E7FCE..0x1402E8181]:
//   +0x58 / +0x59 the raw bytes (RX, RY) = axis * 127 + 127 with the device's axis + = right / up
//   [P 0x1402E86B1..0x1402E86E2: device axes 10 / 11, x 127, + 127],
//   +0x50 = RX - 0x80 (+ = right), +0x54 = 0x80 - RY (+ = DOWN), +0x30 / +0x34 = those / 128 less the
//   dead zone (+0x40 / +0x44). We write all three forms, after the post-process (so no dead zone).
// The keyboard's own right stick (the arrow keys) wins when it is pushed further.
struct RStick { uint8_t bx, by; int32_t ix, iy; float fx, fy; };
inline uint8_t AxisByte(float v) { return static_cast<uint8_t>(std::lround(Clampf(v, -1.0f, 1.0f) * 127.0f + 127.0f)); }
// x: + = right, y: + = up (what LookStep returns)
inline RStick Combine(const RStick& game, float x, float y)
{
    RStick r = game;
    if (x != 0.0f)
    {
        const uint8_t b = AxisByte(x);
        const int32_t i = static_cast<int32_t>(b) - 0x80;
        if (std::fabs(i / 128.0f) > std::fabs(game.fx)) { r.bx = b; r.ix = i; r.fx = i / 128.0f; }
    }
    if (y != 0.0f)
    {
        const uint8_t b = AxisByte(y);
        const int32_t i = 0x80 - static_cast<int32_t>(b);
        if (std::fabs(i / 128.0f) > std::fabs(game.fy)) { r.by = b; r.iy = i; r.fy = i / 128.0f; }
    }
    return r;
}

// ---- the camera distance cycle ---------------------------------------------------------------------
// The chase camera builds a request per player and frame (0x1408F0530(cam, req), cam = 0x141C96130 + p * 0x35D0):
// req+0xA0 = the distance, +0xA4 = the height - on foot from cam+0x34C4 / +0x34C0 (ChaseCameraDefaultUpdateTarget
// 0x1408F5EAB), in a vehicle from its definition's FollowDistance / FollowHeight (0x1406CB236 -> 0x1408F0733) [P].
// A preset scales the distance and adds to the height there, before the game's camera solves it (its own wall
// handling then applies). The side offset has no field in the request: it moves the rendered camera sideways.
static const int kCamPresets = 4;
inline int CamNext(int mode) { return mode >= kCamPresets ? 0 : mode + 1; }   // 0 = the game's own

struct CamBlend { float scale, height, side; };
inline CamBlend CamTarget(const KbmConfig& c, int mode)
{
    if (!c.cam_cycle || mode < 1 || mode > kCamPresets) return CamBlend{ 1.0f, 0.0f, 0.0f };
    const float* p = c.cam_preset[mode - 1];
    CamBlend b = { Fin(p[0]) ? Clampf(p[0], 0.2f, 5.0f) : 1.0f, Fin(p[1]) ? Clampf(p[1], -2.0f, 5.0f) : 0.0f,
                   Fin(p[2]) ? Clampf(p[2], -1.0f, 1.0f) : 0.0f };
    return b;
}
inline CamBlend CamStep(CamBlend cur, const CamBlend& want, float dt, float rate)
{
    if (!(Fin(rate) && rate > 0.0f)) return want;                       // 0 = no blend: a jump
    const float k = 1.0f - std::exp(-rate * Clampf(Fin(dt) ? dt : 0.0f, 0.0f, 0.25f));
    cur.scale += (want.scale - cur.scale) * k; cur.height += (want.height - cur.height) * k; cur.side += (want.side - cur.side) * k;
    if (std::fabs(cur.scale - want.scale) < 1e-4f) cur.scale = want.scale;
    if (std::fabs(cur.height - want.height) < 1e-4f) cur.height = want.height;
    if (std::fabs(cur.side - want.side) < 1e-4f) cur.side = want.side;
    return cur;
}
// The request's distance / height after a blend. Only a real distance is touched (0 = no request of its own).
inline void CamApply(const CamBlend& b, float& dist, float& height)
{
    if (!(dist > 0.0f) || !Fin(dist) || !Fin(height)) return;
    dist *= b.scale; height += b.height;
}

// A button combination held for `hold` s fires once; it must be let go before it can fire again.
struct Hold { float t; bool fired; };
inline bool HoldStep(Hold& h, bool down, float dt, float hold)
{
    if (!down) { h.t = 0.0f; h.fired = false; return false; }
    h.t += Clampf(Fin(dt) ? dt : 0.0f, 0.0f, 0.25f);
    if (!h.fired && h.t >= hold) { h.fired = true; return true; }
    return false;
}

// "0.55, 0.05, 0.45" -> a preset (commas or spaces); false = malformed (the default is kept)
inline bool ParsePreset(const char* s, float out[3])
{
    float v[3]; int n = 0; const char* p = s;
    while (*p && n < 3)
    {
        while (*p == ' ' || *p == ',' || *p == '	') ++p;
        if (!*p) break;
        char* end = nullptr;
        const float f = std::strtof(p, &end);
        if (end == p) return false;
        v[n++] = f; p = end;
    }
    if (n != 3) return false;
    for (int i = 0; i < 3; ++i) { if (!Fin(v[i])) return false; out[i] = v[i]; }
    return true;
}

// [fix 2] A camera request with no distance of its own (req+0xA0 = 0: a vehicle camera whose override does not set
// one, 0x1408F07F3) cannot be scaled there: the preset then moves the rendered eye about the player instead (no wall
// handling - meant for the open air: helicopters, flyers). focus = the player position + 1 up.
inline void CamEye(const CamBlend& b, float eye[3], const float focus[3], const float up[3], const float right[3])
{
    for (int i = 0; i < 3; ++i) eye[i] = focus[i] + (eye[i] - focus[i]) * b.scale + up[i] * b.height + right[i] * b.side;
}

// Players 3 / 4 (four1's own orbit cameras, rows right / up / forward / eye): the same preset on the matrix.
inline void CamMatrix(const CamBlend& b, float m[16], const float focus[3])
{
    for (int i = 0; i < 3; ++i)
    {
        const float e = m[12 + i];
        m[12 + i] = focus[i] + (e - focus[i]) * b.scale + m[4 + i] * b.height + m[0 + i] * b.side;
    }
}

} // namespace kbmm
