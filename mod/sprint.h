// =============================================================================================
//  sprint.h - [sprint1] a sprint button on foot, for players 1 - 4 (Notes 93). Needs (before it): Log, g_base,
//  PtrOk, At, g_cfgBuf / g_cfgIdx, g_unhooked, g_inFlight, pad.h (pad::g_getState, pad::g_gamePorts),
//  mdl::KeyDownInGame, hooks.h (CallPatch / ApplyPatch / RemovePatch). The decisions are in sprint_model.h.
//
//  How the game moves a character on foot [P, Notes 93 section 2]: the locomotion routine 0x14067EF10 (this =
//  the move state, [this+0x30] = the character) picks tiptoe / walk / run from the move stick (ctrl+0x20,
//  ctrl = ch+0x6A8; < 0.5 / < 0.8 / 0.8+) at the definition's speeds ([ch+0x650]+0x50: +0x28 tiptoe, +0x2C walk,
//  +0x30 run, +0x34 sprint - the parsers 0x14089D500 .. 0x14089D5C0 of tiptoe_speed .. sprint_speed), then calls
//  the sprint check 0x14067FB20 from ONE place (0x14067F508). When that says yes and the controller's sprint
//  timer ctrl+0x30 is <= 0 (and the caller's speed cap is above def+0x34), the character goes at the
//  MoveSpeedAddOn's mode-0 value (def+0x34 without one) with the sprint animation (slot 0x16). The check
//  itself: the level's sprint flag (byte 0x141C960C1, set at load from "sprint_level", lego_city.txt has it),
//  the character's controller, its sprint_speed > 0, and the engine's own exclusions (states 0x6C / 0xA5,
//  flag bits); then it refills the timer to 1.0 s (0x141C960C8) while the stick is under 0.8 and runs it down
//  at 0.8+ - the game's own sprint after a second of full stick.
//
//  The hook: that one call is retargeted (hooks.h CallPatch, E8 checked to resolve to 0x14067FB20). The
//  game's check runs first, always; for a human player (ch+0x3E1, slot ch+0x3E3 = 0..3) holding the
//  button with the stick over, the timer is set to 0 and the player's MoveSpeedAddOn (0x1406703B0, mode 0)
//  to run x mult, ramped - so the engine's own sprint path, its animation and all its exclusions are used.
//  Levels without the sprint flag: the flag byte is set to 1 around the check only while the button is held.
//  Not ours (NPCs, other characters, the button up): untouched apart from the optional auto-sprint off.
//  [parity1] Players 1 / 2 read the pad pad.h's PortFor names (the same one their vehicles use, [coop] pad_p1 /
//  pad_p2 included); players 3 / 4 the game's port table. Each player's presses / sprints / refusals are counted and
//  summed up in the log at most once a minute (Notes 118).
//  Cost per locomotion call: the original call, a few loads; for a player at most one XInputGetState per 8 ms.
// =============================================================================================
#pragma once
#include "sprint_model.h"

namespace sprint {

static const uintptr_t SITE_CHECK = 0x67F508, FN_CHECK = 0x67FB20;     // call sprint-check, in the locomotion
static const uintptr_t FN_SPEED = 0x6703B0, FN_DT = 0x808A50;          // MoveSpeedAddOn setter, the frame dt
static const uintptr_t RVA_LEVEL_SPRINT = 0x1C960C1;                   // the level's sprint flag (byte)
static const uintptr_t RVA_PORTS = 0x1A97FA0, RVA_GPLAYERS = 0x1C74920;
static const uintptr_t CH_HUMAN = 0x3E1, CH_SLOT = 0x3E3, CH_CTRL = 0x6A8, CH_DEF = 0x650, DEF_DATA = 0x50;
static const uintptr_t DEF_RUN = 0x30, DEF_SPRINT = 0x34, CTRL_MAG = 0x20, CTRL_TIMER = 0x30, MOVE_CH = 0x30;

// the code the offsets above were read from [P, 2026-11-28]: checked before the call is patched
static const struct { uintptr_t rva; uint8_t n; uint8_t b[24]; } kSig[] = {
    // mov rcx, r14 ; call 0x14067FB20 (the site itself is checked by ApplyPatch)
    { 0x67F505, 3,  { 0x49, 0x8B, 0xCE } },
    // after it: mov rax,[rsi+0x650]; movss xmm0,[r15+0x20]; mov rcx,[rax+0x50]; comiss xmm0,[rcx+0x34]; jbe ..
    { 0x67F51A, 22, { 0x48, 0x8B, 0x86, 0x50, 0x06, 0x00, 0x00, 0xF3, 0x41, 0x0F, 0x10, 0x47, 0x20, 0x48, 0x8B, 0x48,
                      0x50, 0x0F, 0x2F, 0x41, 0x34, 0x0F } },
    // ... comiss xmm10, [rbx+0x30] ; jb  (rbx = ch+0x6A8: the sprint timer)
    { 0x67F535, 6,  { 0x44, 0x0F, 0x2F, 0x53, 0x30, 0x0F } },
    // the check: mov rsi,[rcx+0x30]; mov rcx,rsi; call ch+0x6A8 getter; cmp byte [level flag],0
    { 0x67FB48, 14, { 0x48, 0x8B, 0x71, 0x30, 0x48, 0x8B, 0xCE, 0xE8, 0x5C, 0xA3, 0xFE, 0xFF, 0x80, 0x3D } },
    // movss xmm0,[0.8]; comiss xmm0,[rbp+0x20] (the stick) ... movss [rbp+0x30], xmm0 (the timer)
    { 0x67FC04, 12, { 0xF3, 0x0F, 0x10, 0x05, 0x7C, 0x0D, 0xB1, 0x00, 0x0F, 0x2F, 0x45, 0x20 } },
    { 0x67FC7D, 5,  { 0xF3, 0x0F, 0x11, 0x45, 0x30 } },
    // the locomotion's stick read: test r13,r13; je; movss xmm7,[r13+0x20]
    { 0x67EFEB, 11, { 0x4D, 0x85, 0xED, 0x74, 0x06, 0xF3, 0x41, 0x0F, 0x10, 0x7D, 0x20 } },
    // MoveSpeedAddOn setter's entry, the dt getter's entry
    { 0x6703B0, 14, { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0xC7, 0x44, 0x24, 0x30, 0xFE, 0xFF, 0xFF } },
    { 0x808A50, 4,  { 0xF3, 0x0F, 0x10, 0x05 } },
};

typedef char (__fastcall* CheckFn)(void* move);
typedef void (__fastcall* SpeedFn)(uint8_t* ch, float v, int mode);
typedef float (__fastcall* DtFn)();

static CallPatch g_patch = { "sprint", SITE_CHECK, FN_CHECK, nullptr, 0, false };
static CheckFn   s_orig = nullptr;
static volatile LONG s_fault = 0;
static bool      s_on = false;
static bool      s_gateOpen = false;      // the level flag is ours for the length of one check call

struct Slot
{
    sprm::State st;
    uint8_t* ch = nullptr;        // the character the state belongs to (a switch / respawn resets it)
    float    written = 0.0f;      // what we last put in its mode-0 slot (0 = nothing)
    double   seen = 0.0;          // QPC s of its last locomotion frame
    double   padAt = 0.0;         // QPC s of the last XInput read
    bool     padDown = false;
    DWORD    padSkip = 0;         // a port whose read failed: not again before this tick
    bool     said = false;
    // [parity1] evidence per player (Notes 118): what happened to the button, summed up in the log every 60 s
    int      port = -2;           // the XInput port last read for this player (-1 none, -2 not yet)
    bool     btnPrev = false;     // the button last frame (press counting only; the model keeps its own edge)
    uint32_t presses = 0, starts = 0, refused = 0, lowStick = 0, noPad = 0, readFail = 0;
    uint32_t loggedPresses = 0;
    double   sumAt = 0.0;
};
static Slot s_slot[4];
static LARGE_INTEGER s_qpf = {};

static double NowS() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return s_qpf.QuadPart ? static_cast<double>(t.QuadPart) / s_qpf.QuadPart : GetTickCount() / 1000.0; }

static bool SigOk(uintptr_t base)
{
    __try
    {
        for (const auto& s : kSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("[sprint] NOT installed: the code at rva 0x%llX is not what sprint1 was written against\n", (unsigned long long)s.rva);
                return false;
            }
        // the check's flag byte must be the one we open: cmp byte [rip+rel], 0 at 0x14067FB54 (7 bytes)
        int32_t rel; std::memcpy(&rel, reinterpret_cast<const void*>(base + 0x67FB54 + 2), 4);
        if (0x67FB54 + 7 + rel != static_cast<intptr_t>(RVA_LEVEL_SPRINT)) { Log("[sprint] NOT installed: the level sprint flag moved\n"); return false; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}

static void PortOf(int p, int& dev, bool& en)
{
    dev = -1; en = false;
    __try
    {
        dev = At<int32_t>(reinterpret_cast<void*>(g_base + RVA_PORTS), 0x0C * p);
        en = At<uint8_t>(reinterpret_cast<void*>(g_base + RVA_PORTS), 0x0C * p + 4) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { dev = -1; en = false; }
}

static int KeyboardPlayer()
{
    sprm::Port ports[2] = {};
    for (int p = 0; p < 2; ++p) PortOf(p, ports[p].dev, ports[p].en);
    return sprm::KeyboardPlayer(ports, 2);
}

// [parity1] Player p's XInput port. Players 1 / 2: pad.h's PortFor - the same rule as their vehicles, helicopter
// and radio ([coop] pad_p1 / pad_p2 first, then the game's port table, then the connected pads), so the sprint
// button is always on the pad that also drives that player's car. Players 3 / 4: the game's port table only.
static int PadPortOf(int p)
{
    if (p < 2) return pad::PortFor(p);
    int dev; bool en; PortOf(p, dev, en);
    return en && dev >= 0 && dev < 4 ? dev : -1;
}

// The sprint button for player p (0..3): that player's own XInput pad (PadPortOf), and for the keyboard player
// the key. Read at most every 8 ms per player.
static bool ButtonDown(const SprintConfig& c, Slot& s, int p, double now)
{
    bool down = false;
    if (c.key && p == KeyboardPlayer() && mdl::KeyDownInGame(c.key)
        && !(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000))
        down = true;
    if (!c.button || !pad::g_getState) return down;
    if (now - s.padAt < 0.008 && now >= s.padAt) return down || s.padDown;
    s.padAt = now;
    s.padDown = false;
    const int dev = PadPortOf(p);
    if (dev != s.port)
    {
        if (dev >= 0) Log("[sprint] player %d's sprint button: XInput port %d\n", p + 1, dev);
        else Log("[sprint] player %d: no controller port of their own (keyboard only)\n", p + 1);
        s.port = dev;
        s.padSkip = 0;
    }
    if (dev < 0) ++s.noPad;
    const DWORD tick = GetTickCount();
    if (dev >= 0 && dev < 4 && static_cast<LONG>(tick - s.padSkip) >= 0 && mdl::KeyDownInGame(-1))
    {
        XINPUT_STATE xs;
        if (pad::g_getState(static_cast<DWORD>(dev), &xs) == ERROR_SUCCESS)
        {
            uint32_t have = xs.Gamepad.wButtons;
            if (xs.Gamepad.bLeftTrigger > 128) have |= pad::kLT;
            if (xs.Gamepad.bRightTrigger > 128) have |= pad::kRT;
            s.padDown = (have & c.button) == c.button;
        }
        else { s.padSkip = tick + 2000; ++s.readFail; }
    }
    return down || s.padDown;
}

static void SetSpeed(Slot& s, uint8_t* ch, float v)
{
    if (s.written != 0.0f && std::fabs(s.written - v) < 0.0005f) return;
    reinterpret_cast<SpeedFn>(g_base + FN_SPEED)(ch, v, 0);
    s.written = v;
}

// A new character in the slot (a switch, a respawn) or the first frame back on foot after a break: the sprint
// is not carried over; the stamina bar is kept for the same character and refills for the time away.
static void Fresh(const SprintConfig& c, Slot& s, uint8_t* ch, double now)
{
    const bool same = s.ch == ch;
    const float gap = same && now > s.seen ? static_cast<float>(now - s.seen) : 0.0f;
    const sprm::State old = s.st;
    s.st = sprm::State();
    s.st.starts = old.starts;
    if (same)
    {
        s.st.bar = sprm::Clampf(old.bar + (c.stamina > 0.0f ? gap / c.stamina_regen : 1.0f), 0.0f, 1.0f);
        s.st.empty = old.empty && s.st.bar < c.stamina_min;
    }
    else s.written = 0.0f;
    s.ch = ch;
}

static void Body(void* move, const SprintConfig& c, bool& ran, char& res)
{
    uint8_t* ch = At<uint8_t*>(move, MOVE_CH);
    if (!PtrOk(ch) || !At<uint8_t>(ch, CH_HUMAN)) { ran = true; res = s_orig(move); return; }
    const int p = static_cast<int8_t>(At<uint8_t>(ch, CH_SLOT));
    if (p < 0 || p > 3 || !(c.players & (1 << p))) { ran = true; res = s_orig(move); return; }
    uint8_t* ctrl = At<uint8_t*>(ch, CH_CTRL);
    void* cd = At<void*>(ch, CH_DEF);
    uint8_t* def = PtrOk(cd) ? At<uint8_t*>(cd, DEF_DATA) : nullptr;
    if (!PtrOk(ctrl) || !PtrOk(def)) { ran = true; res = s_orig(move); return; }

    Slot& s = s_slot[p];
    const double now = NowS();
    if (s.ch != ch || now - s.seen > 1.0 || now < s.seen) Fresh(c, s, ch, now);
    s.seen = now;

    const float mag = At<float>(ctrl, CTRL_MAG);
    const bool button = ButtonDown(c, s, p, now);
    volatile uint8_t* flag = reinterpret_cast<volatile uint8_t*>(g_base + RVA_LEVEL_SPRINT);
    const bool level = *flag != 0;
    const bool stockRunning = At<float>(ctrl, CTRL_TIMER) <= 0.0f;
    const bool gate = !level && c.everywhere && sprm::WantsGate(c, s.st, button, mag);

    if (gate) { *flag = 1; s_gateOpen = true; }
    ran = true;
    res = s_orig(move);
    const char r = res;
    if (gate) { *flag = 0; s_gateOpen = false; }

    sprm::In in;
    in.button = button; in.stockOk = r != 0; in.stockRunning = level && stockRunning;
    in.levelSprint = level; in.mag = mag;
    in.dt = reinterpret_cast<DtFn>(g_base + FN_DT)();
    in.run = At<float>(def, DEF_RUN); in.stockSprint = At<float>(def, DEF_SPRINT);
    const sprm::Out o = sprm::Step(c, s.st, in);
    if (o.write && (s.written != 0.0f || o.speed != in.stockSprint)) SetSpeed(s, ch, o.speed);
    if (o.timer == sprm::kTimerZero) At<float>(ctrl, CTRL_TIMER) = 0.0f;
    else if (o.timer == sprm::kTimerRefill && At<float>(ctrl, CTRL_TIMER) < 1.0f) At<float>(ctrl, CTRL_TIMER) = 1.0f;
    // [parity1] the evidence: a press, and what came of it (Notes 118)
    if (button && !s.btnPrev) ++s.presses;
    s.btnPrev = button;
    if (o.started) ++s.starts;
    if (button && mag >= c.min_stick && r == 0) ++s.refused;          // pressed at speed, the engine said no
    if (button && mag < c.min_stick) ++s.lowStick;
    if (s.presses != s.loggedPresses && (now - s.sumAt > 60.0 || now < s.sumAt))
    {
        s.sumAt = now; s.loggedPresses = s.presses;
        Log("[sprint] player %d so far: %u presses, %u sprints started; frames with the button held: %u engine refused "
            "(jump / attack / carry / no sprint_speed %.2f), %u stick under %.2f; port %d, %u failed reads, %u frames without a port\n",
            p + 1, s.presses, s.starts, s.refused, in.stockSprint, s.lowStick, c.min_stick, s.port, s.readFail, s.noPad);
    }
    if (o.started && (!s.said || s.st.starts % 200 == 0))
    {
        s.said = true;
        Log("[sprint] player %d sprints (%s, sprint %u): run %.2f -> %.2f, the game's own sprint %.2f, level flag %d\n", p + 1,
            c.toggle ? "toggle" : "hold", s.st.starts, in.run, in.run * c.mult, in.stockSprint, level ? 1 : 0);
    }
}

static char __fastcall Hook_Check(void* move)
{
    InterlockedIncrement(&g_inFlight);
    char r;
    const SprintConfig& c = g_cfgBuf[g_cfgIdx].sprint;
    if (g_unhooked || s_fault || !c.enable) r = s_orig(move);
    else
    {
        bool ran = false;
        r = 0;
        __try { Body(move, c, ran, r); }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (!InterlockedExchange(&s_fault, 1)) Log("!!! EXCEPTION in [sprint] - the sprint button is off for this session\n");
            if (s_gateOpen) { *reinterpret_cast<volatile uint8_t*>(g_base + RVA_LEVEL_SPRINT) = 0; s_gateOpen = false; }
        }
        if (!ran) r = s_orig(move);
    }
    InterlockedDecrement(&g_inFlight);
    return r;
}

static void Install(uintptr_t base)
{
    QueryPerformanceFrequency(&s_qpf);
    const SprintConfig& c = g_cfgBuf[g_cfgIdx].sprint;
    if (!SigOk(base)) return;                 // installed even with enable = 0: a reloaded ini can switch it on
    s_orig = reinterpret_cast<CheckFn>(base + FN_CHECK);
    g_patch.replacement = reinterpret_cast<void*>(&Hook_Check);
    s_on = ApplyPatch(base, g_patch);
    if (s_on) Log("[sprint] hooked the sprint check (button 0x%X, key 0x%X, x%.2f, %s)\n", c.button, c.key, c.mult, c.toggle ? "toggle" : "hold");
}

// The players' sprint slots back to their own sprint speed (still the same characters), then the call site.
static void Uninstall(uintptr_t base)
{
    if (!s_on) return;
    RemovePatch(base, g_patch);
    s_on = false;
    __try
    {
        for (int p = 0; p < 4; ++p)
        {
            Slot& s = s_slot[p];
            uint8_t* now = At<uint8_t*>(reinterpret_cast<void*>(base + RVA_GPLAYERS), 8 * p);
            if (s.written == 0.0f || !PtrOk(s.ch) || now != s.ch) continue;
            void* cd = At<void*>(s.ch, CH_DEF);
            uint8_t* def = PtrOk(cd) ? At<uint8_t*>(cd, DEF_DATA) : nullptr;
            if (PtrOk(def)) reinterpret_cast<SpeedFn>(base + FN_SPEED)(s.ch, At<float>(def, DEF_SPRINT), 0);
            s.written = 0.0f;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

} // namespace sprint
