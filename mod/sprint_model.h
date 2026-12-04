// =============================================================================================
//  sprint_model.h - [sprint1] the pure part of the on-foot sprint button (Notes 93): the [sprint] config and
//  the per-player step that decides, each locomotion frame, whether that player sprints and how fast.
//  No game memory here; sprint.h feeds it and acts on its answer. Tested by test\sprint_harness.cpp.
//
//  The engine's own sprint [P, Notes 93 section 2]: the on-foot locomotion 0x14067EF10 runs the sprint check
//  0x14067FB20 and, when it says yes AND the controller's sprint timer (ctrl+0x30) is <= 0, moves the
//  character at the sprint speed (the MoveSpeedAddOn's mode-0 value, else def+0x34) with the sprint
//  animation (anim slot 0x16). The check refills the timer (1 s) while the stick is under 0.8 and runs it
//  down while the stick is at 0.8+, so the game sprints by itself after a second of full stick.
//  The button = timer forced to 0 (sprint now) + a mode-0 speed of run x mult, ramped.
// =============================================================================================
#pragma once
#include <cstdint>

struct SprintConfig
{
    int      enable        = 1;        // 0 = the game's own behaviour only
    uint32_t button        = 0x0040;   // XINPUT_GAMEPAD_LEFT_THUMB (L3, "LS"); pad.h names joined with +; 0 = none
    int      key           = 0x10;     // the keyboard player's key (virtual-key code; 0x10 = either Shift; 0 = none)
    int      toggle        = 0;        // 1 = a press starts the sprint, the next press (or stopping) ends it
    float    mult          = 1.5f;     // the sprint speed = the character's own run speed (def+0x30) x mult
    float    min_stick     = 0.6f;     // the move stick must be at least this far over (0..1)
    float    ramp_in       = 0.35f;    // seconds from run speed to the full sprint
    float    ramp_out      = 0.25f;    // seconds back down when the button is let go (stick still held)
    int      auto_sprint   = 1;        // 1 = keep the game's own sprint after a second of full stick; 0 = button only
    int      everywhere    = 1;        // 1 = the button also works in levels the game did not mark as sprint levels
    float    stamina       = 0.0f;     // seconds of button sprint on a full bar; 0 = unlimited
    float    stamina_regen = 3.0f;     // seconds to refill an empty bar while not sprinting
    float    stamina_min   = 0.25f;    // an emptied bar must refill to this share before the button works again
    int      players       = 15;       // bit 0 = player 1 .. bit 3 = player 4
};

namespace sprm {

inline float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline bool  Fin(float v) { return v == v && v < 3.0e38f && v > -3.0e38f; }

// The config after load: every value into a range the runtime can trust.
inline void Sanitize(SprintConfig& c)
{
    c.enable = c.enable ? 1 : 0; c.toggle = c.toggle ? 1 : 0;
    c.auto_sprint = c.auto_sprint ? 1 : 0; c.everywhere = c.everywhere ? 1 : 0;
    if (!Fin(c.mult)) c.mult = 1.5f;
    c.mult = Clampf(c.mult, 1.0f, 5.0f);
    if (!Fin(c.min_stick)) c.min_stick = 0.6f;
    c.min_stick = Clampf(c.min_stick, 0.1f, 1.0f);
    if (!Fin(c.ramp_in)) c.ramp_in = 0.35f;
    if (!Fin(c.ramp_out)) c.ramp_out = 0.25f;
    c.ramp_in = Clampf(c.ramp_in, 0.0f, 5.0f); c.ramp_out = Clampf(c.ramp_out, 0.0f, 5.0f);
    if (!Fin(c.stamina) || c.stamina < 0.0f) c.stamina = 0.0f;
    if (c.stamina > 600.0f) c.stamina = 600.0f;
    if (!Fin(c.stamina_regen) || c.stamina_regen <= 0.0f) c.stamina_regen = 3.0f;
    if (!Fin(c.stamina_min)) c.stamina_min = 0.25f;
    c.stamina_min = Clampf(c.stamina_min, 0.0f, 1.0f);
    if (c.key < 0 || c.key > 0xFE) c.key = 0;
    c.players &= 15;
}

// One player's sprint, kept between frames.
struct State
{
    bool  latch  = false;     // toggle mode: the sprint is switched on
    bool  btnWas = false;     // the button last frame (toggle edges)
    float cur    = 0.0f;      // the speed we hold the character to; 0 = not ours this frame
    float bar    = 1.0f;      // stamina, 0..1
    bool  empty  = false;     // ran dry: waits for stamina_min
    float low    = 0.0f;      // toggle: seconds the stick has been under min_stick
    uint32_t starts = 0;      // button sprints started (the log)
};

struct In
{
    bool  button;             // the sprint button / key is down for this player
    bool  stockOk;            // the engine's sprint check said yes this frame (no state in the way)
    bool  stockRunning;       // the engine was already sprinting by itself (timer <= 0 before this frame)
    bool  levelSprint;        // the level is one of the game's sprint levels (its own auto sprint is live)
    float mag;                // move stick, 0..1 (ctrl+0x20)
    float dt;                 // seconds
    float run;                // the character's run speed (def+0x30)
    float stockSprint;        // its own sprint speed (def+0x34)
};

enum TimerOp { kTimerKeep = 0, kTimerZero = 1, kTimerRefill = 2 };

struct Out
{
    bool    write;            // put `speed` into the MoveSpeedAddOn's sprint slot
    float   speed;
    TimerOp timer;            // what to do with the controller's sprint timer
    bool    started;          // a button sprint began this frame (the log)
};

// Does the caller need the level gate opened around the engine's check this frame (the button is wanted in a
// level without the game's sprint flag)? Same `want` as Step, without changing the state.
inline bool WantsGate(const SprintConfig& c, const State& s, bool button, float mag)
{
    if (!c.enable || mag < c.min_stick) return false;
    const bool on = c.toggle ? (s.latch || (button && !s.btnWas)) : button;
    return (on && !s.empty) || s.cur > 0.0f;
}

inline Out Step(const SprintConfig& c, State& s, const In& in)
{
    Out o = { false, 0.0f, kTimerKeep, false };
    const float dt = Fin(in.dt) ? Clampf(in.dt, 0.0f, 0.25f) : 0.0f;
    // the button / the latch
    if (c.toggle)
    {
        if (in.button && !s.btnWas) s.latch = !s.latch;
        if (in.mag < c.min_stick) { s.low += dt; if (s.low > 0.5f) s.latch = false; }
        else s.low = 0.0f;
    }
    s.btnWas = in.button;
    const bool asked = c.toggle ? s.latch : in.button;

    const bool speedsOk = Fin(in.run) && in.run > 0.05f && in.run < 50.0f;
    const float stockSprint = Fin(in.stockSprint) && in.stockSprint > 0.0f ? in.stockSprint : in.run;
    const bool ours = s.cur > 0.0f;

    // the engine says no (a jump, an attack, carrying, a state of its own): hand back at once
    if (!c.enable || !in.stockOk || !speedsOk)
    {
        if (ours) { o.write = true; o.speed = stockSprint; }
        s.cur = 0.0f;
        if (!c.enable) return o;
        // stamina still recovers while not sprinting
        if (c.stamina > 0.0f) { s.bar = Clampf(s.bar + dt / c.stamina_regen, 0.0f, 1.0f); if (s.empty && s.bar >= c.stamina_min) s.empty = false; }
        return o;
    }

    const float target = in.run * c.mult;
    const bool want = asked && !s.empty && in.mag >= c.min_stick;
    if (want)
    {
        if (!ours)
        {
            s.cur = in.stockRunning ? stockSprint : in.run;       // pick up from whatever pace he has now
            o.started = true; ++s.starts;
        }
        if (c.ramp_in <= 0.0f) s.cur = target;
        else
        {
            const float step = (target - in.run) * dt / c.ramp_in;
            s.cur = s.cur < target ? (s.cur + step > target ? target : s.cur + step) : (s.cur - step < target ? target : s.cur - step);
        }
        if (s.cur < 0.05f) s.cur = 0.05f;
        o.write = true; o.speed = s.cur; o.timer = kTimerZero;
        if (c.stamina > 0.0f)
        {
            s.bar -= dt / c.stamina;
            if (s.bar <= 0.0f) { s.bar = 0.0f; s.empty = true; }
        }
        return o;
    }

    // not wanted: stamina recovers
    if (c.stamina > 0.0f && !ours) { s.bar = Clampf(s.bar + dt / c.stamina_regen, 0.0f, 1.0f); if (s.empty && s.bar >= c.stamina_min) s.empty = false; }
    else if (c.stamina > 0.0f && s.empty && s.bar >= c.stamina_min) s.empty = false;

    if (ours)
    {
        // the stick let go: stop now (the engine's sprint speed does not follow the stick)
        if (in.mag < c.min_stick)
        {
            s.cur = 0.0f; o.write = true; o.speed = stockSprint; o.timer = kTimerRefill;
            return o;
        }
        // ramp down to the pace he will have afterwards: the game's own sprint if it would run now, else the run
        const bool stockNext = c.auto_sprint && in.levelSprint && in.mag >= 0.8f;
        const float floorV = stockNext ? stockSprint : in.run;
        const float span = target - in.run > 0.01f ? target - in.run : 0.01f;
        if (c.ramp_out <= 0.0f) s.cur = floorV;
        else
        {
            const float step = span * dt / c.ramp_out;
            s.cur = s.cur > floorV ? (s.cur - step < floorV ? floorV : s.cur - step) : (s.cur + step > floorV ? floorV : s.cur + step);
        }
        if (s.cur == floorV)
        {
            s.cur = 0.0f; o.write = true; o.speed = stockSprint;
            o.timer = stockNext ? kTimerKeep : kTimerRefill;          // the game's own sprint carries on, or a run
            return o;
        }
        o.write = true; o.speed = s.cur; o.timer = kTimerZero;
        return o;
    }

    // nothing of ours: the game's own auto sprint, unless it is switched off
    if (!c.auto_sprint) o.timer = kTimerRefill;
    return o;
}

// The keyboard player (the same rule as kbm_model.h): the first of players 1 / 2 whose port holds a keyboard
// device (10 .. 13), else player 1.
struct Port { int dev; bool en; };
inline bool IsKeyboardDevice(int dev) { return dev >= 10 && dev <= 13; }
inline int KeyboardPlayer(const Port* ports, int n)
{
    for (int p = 0; p < n && p < 2; ++p) if (ports[p].en && IsKeyboardDevice(ports[p].dev)) return p;
    return 0;
}

} // namespace sprm
