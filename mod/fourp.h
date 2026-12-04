// =============================================================================================
//  fourp.h - [four1] the four-player probe, stage M0 (Notes 55 section 7, Notes 75). Read only, except the
//  one optional data write of the port test. The decisions are in fourp_model.h (test\fourp_harness.cpp).
//
//  fp4::Tick(now) runs on the game thread at the end of every world update. It builds a signature of the
//  multi-player state and, when that changes (fp4m::Watch), logs one full dump ("4p dump ..." lines):
//    players   the count 0x141C7D410; g_players[0..3] (0x141C74920): slot +0x3E3, human +0x3E1, party +0x3E0,
//              the controller +0x6A8 and the framework pad its +0x10 points at; the in-game bytes of the
//              20 status records (0x141C7CC40, stride 0x28, +0x0D)
//    input     the port count 0x141026B94; the port table 0x141A97FA0 (4 x {device, enabled byte, port},
//              stride 0x0C, writers 0x1402E7C60 / the claim loop 0x1402E8D70); the claim devices
//              (*0x141A97F90, count 0x141A97F9C, 0xA0 each: +0x08 buttons, +0x70 connected, +0x74 owner port);
//              the four framework pads (*0x141C69EB8 + 0x23D8 + 8 i: +0x70 port, +0x74 bit 0 connected)
//    views     the 17 render views (0x141AA4930): name (+0x3700), rects +0x28 / +0x38, flag +0x140, active
//              bytes +0x144 / +0x145, the nine stage callbacks +0x60[9]; current index 0x141AA4928
//    split     the split manager cNewSplitScreenManager (vt 0x140D145A8), found through the game's own getter
//              0x1407BAF30 (-> cSplitScreenSegmentInterfaceMgr, vt 0x140D488B8, its +0xD0): state +0xC0 (class),
//              flags +0xB70, sides +0xB78[2], views +0x1038[2], extra views +0xFB8[16], cameras +0x1498[2];
//              each level view: class, render-view index +0x3B4, rects +0x18 / +0x28 (the two dyn views also
//              their inline camera, +0x40, 24 floats); the global level view *0x141C6C2C0, the framework's
//              *0x141C6A380 and the statics 0x141C6C2AC / 0x141C6C2D8 / 0x141C6C2E0 / 0x141C6C2E8
//  Between dumps a "4p beat" line every 120 s. At most 40 dumps a session.
//
//  The port test ([fourp] ports = 4): the claim loop gives a pad a port only for port < *0x141026B94, which is
//  2 in the shipped data and set once by a data-driven setter (0x1402E8D40, called from 0x14043E5AF). The
//  loop's own range check (0x1402E91EE: cmp r9, 0x30 = 4 ports x 0x0C) and the 4-entry tables make 4 the
//  largest legal value. Written only on this exe (the bytes of the reader, the range check and the setter),
//  only over the stock value 2, re-applied at most 8 times if the game writes 2 again.
//
//  The join test ([fourp] join3 = 1, needs ports = 4): a port only works once it is ENABLED (byte +4), and only
//  AssignPort(port, device) 0x1402E7E50 (-> EnablePort 0x1402E7A90 when device >= 0) or the 2-wide drop-in code
//  enable one; a port that is not enabled is cleared by the claim loop every frame. So START held 0.5 s on an
//  XInput pad that no enabled port holds calls AssignPort(2, that pad's device) on the game thread; BACK alone
//  held 2 s on that pad calls AssignPort(2, -1), the drop-out form (0x14077ECF5). Device index = XInput index [I].
//  AssignPort's own bounds: 0x1402E7B50 `cmp r8d, 3 ; ja`, the word array 0x141026BC0 is 4 x -1. Its listeners
//  (0x1402EED20 vt+0x58, the message on 0x141A97FF8) are not traced [U]. No character uses port 2 yet.
//
//  The split-state test ([fourp] split_test = 1): the split manager's states are static singletons, switched by
//  SetState(mgr, state) 0x140646550 (state->vt[0x30] exit, mgr+0xC0 = state, state->vt[0x38] enter; skipped by
//  the engine itself unless *0x141C6C2DC & state+8). DynamicCoop 0x141168160 (vt 0x140D14948), ForceHorizontal
//  0x1411681B0 (vt 0x140D14E68: enter sets mgr+0xFB0 = 2 and reuses ForceVertical's code), ForceVertical
//  0x1411681A0 (vt 0x140D14D58), filled by the static constructors 0x140BE5EB0... Ctrl+Alt+4 or D-pad Up held 0.5 s
//  on the pad in port 2 cycles coop -> horizontal -> vertical -> coop; only from one of those three. The probe's dump
//  after each switch shows the rects the engine uses for a real sub-screen split.
//
//  The view-rect test ([fourp] view_test = 1): a LevelView made the way the framework makes one (0x140604720:
//  alloc 0xF10 / align 0x10 through 0x1402DEE00, ctor 0x140636B60(mem, 0)), its render-view index (+0x3B4) set to
//  player 2's (dyn view 1's), its inline camera (+0x40, what vt[1] 0x1408BFC10 returns) refreshed every update
//  from dyn view 1's camera with the engine's own copy 0x140325A80, its rects +0x28 (-> render view rect 1) and
//  +0x18 (-> rect 2) set from the mode, and stored in mgr+0xFB8[0]. The split render's third loop
//  (0x140646D67) then calls RenderView::Begin for GAME_1 a second time each frame, with these rects. Mode 0
//  clears the slot (the object is kept). A new split manager (level change) gets the slot again.
//  Also: the pad in port 2 - its first 20 button changes are logged while a test is on ("4p pad3 buttons").
//
//  The picture-in-picture test ([fourp] pip_test = 1). How the stock split shows two players [P]: each dyn view's
//  side object (cNewSplitScreenInfo, vt 0x140D13180, 0x690 bytes, dyn view +0xF10, made by 0x1406384D0) holds that
//  player's picture as a material at +0x30. In the final view's stage (the state's slot-4 handler 0x14064F480, shared
//  by DynamicCoop and both forced splits), the manager draws side 0's material as one full-screen quad
//  (0x140644EF0(centre, w, h, &material, colour, uvWindow): positions centre +- size / 2 in screen shares; uvWindow 1 =
//  the UVs follow the screen position, 0 = the whole texture on the quad; it Releases the material reference it
//  is given) and then the divider (0x140645300(mgr, &material)). This test re-targets that divider call at
//  0x14064F5A2 (E8, must resolve to 0x140645300) to a function that first draws one more quad - the chosen side's
//  whole picture in the bottom-right quarter - then calls the original. Ctrl+Alt+6 / pad-3 D-pad Down cycles.
//
//  The third-picture test ([fourp] game2_test = 1; uses the divider hook above). How the split views are set up [P,
//  0x14063EE18 for each dyn view]: index -> lv+0x3B4 / +0x3D8, SetRenderView(index, view) 0x14032DA80, for the
//  off-screen side SetTarget(view, &side+0x40) 0x14032DB20 (every side's +0x40 is the ONE shared "Split Screen"
//  target *0x141C6C338, 0x14063AFA0), view+0x111C = 0xB00 (clear), +0x1120 = framework+0x274C, +0x1124 = 1.0, and
//  SetStage(view, n, fn, lv) 0x14032DB00 for stages 0 / 2 / 5 / 6 / 7 (0x140604D50 / C40 / BE0 / CC0 / C80) and 8 (none).
//  The per-frame reset 0x140328DA0 puts every view's target back to the default, zeroes the clear flags and rects,
//  keeps the stage callbacks; Begin 0x14032D450 marks a view active (+0x144) for the frame. So GAME_2 here = a render
//  view made like GAME_0 / GAME_1 (alloc 0x42A0, ctor 0x140326B20(view, "GAME_2", 0)), registered at the first free
//  index from 5, its stages set once with our second level view as context; every update its target (the shared
//  split target), clear flags and the level view (player 1's camera, the mode's rects, mgr+0xFB8[1]) are set again;
//  the divider hook draws the shared target's material (side 0's) over the bottom-right quarter. Off = the view
//  unregistered (SetRenderView(index, null)) and the slot cleared; the objects are kept.
//
//  The guest test ([fourp] guest_test = 1; stage M3 step 1). [P] SetPlayerSlot(slot, ch, notify) 0x14067AB40: frees
//  the character's old slot and the new one (0x140678B40 on g_players), writes ch+0x3E3 and refreshes its controller
//  (0x14066C1D0: controller.SetPad(slot if human), SetPad 0x140692C50 takes pads 0..3); notify 1 sends an event (not
//  used here). SetHuman(ch, human, notify) 0x1407E6F90 -> 0x14067AC20 writes ch+0x3E1 and swaps the player / AI
//  components; its follow-up loops only over the player count (2), so a slot-2 guest stays out of the two-player
//  arrays. Spawned with CreateAICharacter's core 0x1406FE180 as the spots / dino code does (Player.ChaseMcCain,
//  class 0, else Pedestrian.MaleA), watched through a game target (wd::Watch); never removed by the mod (Ctrl+Alt+8
//  toggles human <-> AI) - removing and respawning crashed in the script interpreter 2026-11-27 03:00.
//  Ctrl+Alt+8: spawn -> human at slot 2 -> back to AI -> human ... [U] what a human at slot 2 touches (the per-player
//  0x1100 block exists only for slots 0 / 1, the HUD and split arrays are 2 wide) - this test is how it shows.
//
//  Any exception latches g_fault: the probe stops for the session (the port value stays as it is).
//  Needs (lcudrive.cpp, before it): Log, g_base, PtrOk, eng::kImageSize, pad.h (g_getState, g_connected), hooks.h (CallPatch, ApplyPatch),
//  and for the guest test wanted.h (wd::), dino.h (dn::, dnm::), airport.h (ap::PlayerPos), viewdist.h (vd::g_poi: cut 32).
// =============================================================================================
#pragma once
#include <limits>
#include <cmath>
#include "fourp_model.h"

namespace fp4 {

// [P] LEGOLCUR_DX11.exe TimeDateStamp 0x591B08C3
static const uintptr_t RVA_COUNT    = 0x1C7D410;   // int: players in the game (one writer, 0x1407E4442: = 2)
static const uintptr_t RVA_PLAYERS  = 0x1C74920;   // void* g_players[20]
static const uintptr_t RVA_STATUS   = 0x1C7CC40;   // 20 x 0x28, +0x0D = in game (IsPlayerInGame 0x1407D3F10)
static const uintptr_t RVA_PORTCNT  = 0x1026B94;   // int: ports the claim loop serves (stock 2)
static const uintptr_t RVA_PORTS    = 0x1A97FA0;   // 4 x { int device; u8 enabled; ...; int port }, stride 0x0C
static const uintptr_t RVA_DEVS     = 0x1A97F90;   // void*: claim devices, 0xA0 each
static const uintptr_t RVA_DEVCNT   = 0x1A97F9C;   // u32: their count
static const uintptr_t RVA_MULTI    = 0x1A97E42;   // u8: 1 = every port claims (else only port 0)
static const uintptr_t RVA_FW       = 0x1C69EB8;   // framework*; +0x23D8 = pads[4]
static const uintptr_t RVA_VIEWS    = 0x1AA4930;   // RenderView* [17]
static const uintptr_t RVA_VIEWCUR  = 0x1AA4928;   // int: current render view
static const uintptr_t RVA_VIEWNEXT = 0x1C6A36C;   // int: next index the framework hands out
static const uintptr_t RVA_LEVELVIEW= 0x1C6C2C0;   // LevelView*: the one global level view
static const uintptr_t RVA_FWLEVELVIEW = 0x1C6A380; // LevelView*: the framework's own (made in 0x140604720: alloc 0xF10, ctor 0x140636B60)
static const uintptr_t RVA_LIVEVIEWS= 0x1C6C2AC;   // int: live split views (compared with 2)
static const uintptr_t RVA_MINVIEW  = 0x1C6C2D8;   // int: the split loop skips views below this index
static const uintptr_t RVA_POOL0    = 0x1C6C2E0, RVA_POOL1 = 0x1C6C2E8;   // the split render-view pool
static const uintptr_t RVA_IMPOSE   = 0x1C6B788;   // FrameworkImpose*: +0xD0 int, +0x111 flags
static const uintptr_t FN_SEGMGR    = 0x7BAF30;    // (obj) -> cSplitScreenSegmentInterfaceMgr*, obj+0xD8 only as a fall-back
static const uintptr_t VT_SEGMGR    = 0xD488B8, VT_SPLITMGR = 0xD145A8;
// byte checks for the port test [P]
static const uintptr_t SITE_PC_READ = 0x2E8DB9;    // mov esi, [rip -> 0x141026B94]
static const uintptr_t SITE_PC_RANGE= 0x2E91EE;    // cmp r9, 0x30 ; jae +0x2C (-> __report_rangecheckfailure)
static const uintptr_t SITE_PC_SET  = 0x2E8D40;    // mov [rip -> 0x141026B94], ecx ; ret
static const uint8_t kPcRead[6]  = { 0x8B, 0x35, 0xD5, 0xDD, 0xD3, 0x00 };
static const uint8_t kPcRange[6] = { 0x49, 0x83, 0xF9, 0x30, 0x73, 0x2C };
static const uint8_t kPcSet[7]   = { 0x89, 0x0D, 0x4E, 0xDE, 0xD3, 0x00, 0xC3 };
static const uintptr_t FN_ASSIGNPORT = 0x2E7E50, FN_ENABLEPORT = 0x2E7A90;
static const uint8_t kAssign[24] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24,
                                     0x18, 0x4C, 0x89, 0x74, 0x24, 0x20, 0x41, 0x57, 0x48, 0x83 };
static const uint8_t kEnable[25] = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF,
                                     0xFF, 0x48, 0x89, 0x5C, 0x24, 0x50, 0x48, 0x89, 0x74, 0x24, 0x58 };
static const uintptr_t FN_SETSTATE = 0x646550, RVA_STATEMASK = 0x1C6C2DC;
static const uintptr_t ST_COOP = 0x1168160, ST_HORZ = 0x11681B0, ST_VERT = 0x11681A0;
static const uintptr_t VT_COOP = 0xD14948, VT_HORZ = 0xD14E68, VT_VERT = 0xD14D58;
static const uint8_t kSetState[27] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x42, 0x08, 0x48,
                                       0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0x85, 0x05, 0x73, 0x5D, 0x62, 0x01, 0x76, 0x23 };
static const uintptr_t FN_LV_CTOR = 0x636B60, FN_ALLOC = 0x2DEE00, FN_ALLOCOF = 0x2E0590, FN_HEAPCTX = 0x2E05F0,
                       FN_CAMCOPY4P = 0x325A80, RVA_SRCPOS_LV = 0xC09828, VT_LEVELVIEW = 0xD12C80;
static const uintptr_t LV_SIZE = 0xF10;
static const uint8_t kLvCtor[10]   = { 0x48, 0x89, 0x4C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30 };
static const uint8_t kAlloc[10]    = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
static const uint8_t kAllocOf[10]  = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x44, 0xFF };
static const uint8_t kHeapCtx[10]  = { 0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE };
static const uint8_t kCamCopy[10]  = { 0x48, 0x8B, 0x01, 0x48, 0x89, 0x02, 0x48, 0x8B, 0x41, 0x08 };
static const uintptr_t SITE_DIVIDER = 0x64F5A2, FN_DIVIDER = 0x645300, FN_QUAD = 0x644EF0, SIDE_MAT = 0x30, DYN_SIDE = 0xF10;
static const uint8_t kQuad[16] = { 0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48 };
static const uintptr_t FN_SETRV = 0x32DA80, FN_SETSTAGE = 0x32DB00, FN_SETTARGET = 0x32DB20, FN_RV_CTOR = 0x326B20,
                       RVA_SPLIT_RT = 0x1C6C338, RV_SIZE = 0x42A0, RV_CLEAR = 0x111C, FW_CLEARVAL = 0x274C,
                       RV_LIGHTS = 0x1CC8, RV_LIGHTCOUNT = 0x2CE4;   // the view's light list (0x14032D3C0, streetlamps.h)
static const uintptr_t FN_ST0 = 0x604D50, FN_ST2 = 0x604C40, FN_ST5 = 0x604BE0, FN_ST6 = 0x604CC0, FN_ST7 = 0x604C80;
static const uint8_t kSetRv[8]     = { 0x48, 0x63, 0xC1, 0x4C, 0x8D, 0x05, 0xA6, 0x6E };
static const uint8_t kSetStage[8]  = { 0x48, 0x63, 0xC2, 0x4C, 0x89, 0x44, 0xC1, 0x60 };
static const uint8_t kSetTarget[8] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 };
static const uint8_t kRvCtor[8]    = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x48, 0x08, 0x57 };
static const uintptr_t FN_SETSLOT = 0x67AB40, FN_SETHUMAN = 0x7E6F90;
// [P] the rest of the party spawner's player setup (0x14068EDB8..0x14068EDF9), done for the guest too:
//   0x1409A5330(ch, slot): aux(+0xAA8)+0x320 = &record[slot] in the 20-entry table 0x141C9DD30 (stride 0x18, cleared
//     with the 20 status records at 0x1408EA6F2) - slot 2 is inside it
//   aux+0x3C8 = the per-player block (*0x141C92458 + slot * 0x1100, zeroed at start by 0x14087F37D) - only slots 0 / 1
//     get one (0x14068EDC7 `cmp esi, 2 ; jge`); the guest gets a zeroed 0x1100 block of the mod's (engine allocator),
//     taken away again when it goes back to AI
//   0x14066FCA0(ch, 0x1407E4040(ch)): ch+0x942 = the max hit points (a player's 4 / 6; see the hearts note below)
// [P, cut 15 dumps + code] The per-player input objects are an array at *0x141C7B250, stride 0x88 (+0x00 source pad,
// +0x0C / +0x10 buttons, +0x18.. direction bits); 0x1407D3F50(ctx, slot) fills one from its pad - only if slot < the
// party count *0x141C7CC30 (party spawner 0x14068ED88 / respawn 0x140891BA6 count it up), else "mode 1" = no input;
// its only caller 0x1407D2A30 loops slot < the player count (2) and stores each result in a 2-entry array in its own
// stack home area (rsp+0xC8), so the loop cannot be widened. The guest's object (slot 2) was never filled: it ran
// (the controller's own stick read) but had no buttons. The call at 0x1407D2A65 is re-targeted: after the game's call
// for the last slot, the guest's slot is filled too, with the party count raised to 3 for that one call.
static const uintptr_t SITE_INPUTSLOT = 0x7D2A65, FN_INPUTSLOT = 0x7D3F50, RVA_PARTYCOUNT = 0x1C7CC30;
static const uint8_t kInputSlot[10] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
static CallPatch s_inputPatch = { "4p input slot", SITE_INPUTSLOT, FN_INPUTSLOT, nullptr, 0, false };
static volatile LONG s_inputFor = 0;      // bit gi: guest gi (party slot 2 + gi) is human - its input object is filled too
static const int kGuestCount = 2, kGuestSlot0 = 2;   // the guests: players 3 and 4 at party slots 2 and 3
static volatile LONG s_inputCalls = 0, s_inputMode = -1;
static volatile LONG s_inputRestores = 0;   // slot-2 calls that returned 0 (skipped) and were undone
static uint32_t s_p3Strip = 0;              // the LB | RB | L3 | R3 bits taken out of the guests' input (0 = none)
static volatile LONG s_p3Stripped = 0;      // slot-2 fills that had one of them
// ---- the stall watch: when the game thread goes quiet while a guest plays, its call stack is logged ----------------
static bool s_stallOn = false;              // [fourp] stall_watch (default 1) and running in the game process
static volatile ULONGLONG s_beatAt = 0;     // GetTickCount64 of the last guest tick
static HANDLE s_gameThread = nullptr;       // the thread the guest tick runs on
static volatile LONG s_stallStarted = 0;
static int StallWalk(CONTEXT& c, uint64_t* pcs, int cap)   // the thread's return addresses (x64 unwind data)
{
    int n = 0;
    for (; n < cap && c.Rip; ++n)
    {
        pcs[n] = c.Rip;
        DWORD64 ib = 0;
        PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(c.Rip, &ib, nullptr);
        if (fe) { void* hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, c.Rip, fe, &c, &hd, &ef, nullptr); }
        else { if (!PtrOk(reinterpret_cast<void*>(c.Rsp))) break; c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp); c.Rsp += 8; }
    }
    return n;
}
static DWORD WINAPI StallWatch(void*)
{
    int reports = 0; ULONGLONG lastReport = 0;
    for (;;)   // runs for the session
    {
        Sleep(250);
        if (!s_stallOn) return 0;
        const ULONGLONG beat = s_beatAt, t = GetTickCount64();
        if (!beat || !s_inputFor || t - beat < 2500 || reports >= 8 || t - lastReport < 1500) continue;
        uint64_t pcs[20] = {}; int n = 0;
        CONTEXT c = {}; c.ContextFlags = CONTEXT_FULL;
        if (SuspendThread(s_gameThread) == static_cast<DWORD>(-1)) continue;
        __try { if (GetThreadContext(s_gameThread, &c)) n = StallWalk(c, pcs, 20); }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        ResumeThread(s_gameThread);                  // nothing is logged (no lock is taken) while it is suspended
        lastReport = t;
        if (fp4m::StallIsBackgroundPause(pcs, n, g_base))
        {
            static ULONGLONG s_bgBeat = 0;           // one line per pause (the beat it stopped at)
            if (s_bgBeat != beat)
            {
                s_bgBeat = beat;
                Log(">>> 4p stall watch: the game is in its own background pause (window not active, 0x1403834C1: Sleep + message pump) for %.1f s - not a hang\n",
                    (t - beat) / 1000.0);
            }
            continue;
        }
        ++reports;
        char line[700]; int w = std::snprintf(line, sizeof(line), "!!! 4p stall %d: game thread quiet %.1f s, stack:", reports, (t - beat) / 1000.0);
        for (int i = 0; i < n && w < static_cast<int>(sizeof(line)) - 40; ++i)
        {
            const uint64_t a = pcs[i];
            if (a >= g_base && a < g_base + 0x2300000) w += std::snprintf(line + w, sizeof(line) - w, " exe+%llX", static_cast<unsigned long long>(a - g_base));
            else
            {
                HMODULE m = nullptr; char nm[MAX_PATH] = {};
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(a), &m) && GetModuleFileNameA(m, nm, MAX_PATH))
                {
                    const char* b = std::strrchr(nm, '\\'); b = b ? b + 1 : nm;
                    w += std::snprintf(line + w, sizeof(line) - w, " %s+%llX", b, static_cast<unsigned long long>(a - reinterpret_cast<uint64_t>(m)));
                }
                else w += std::snprintf(line + w, sizeof(line) - w, " %llX", static_cast<unsigned long long>(a));
            }
        }
        Log("%s\n", line);
    }
}
static void StallBeat()   // from the guest tick (game thread)
{
    if (!s_stallOn) return;
    if (!InterlockedExchange(&s_stallStarted, 1))
    {
        s_gameThread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId());
        HANDLE h = s_gameThread ? CreateThread(nullptr, 0, &StallWatch, nullptr, 0, nullptr) : nullptr;
        if (h) CloseHandle(h);
        Log("4p stall watch: %s (game thread %lu)\n", h ? "running" : "could not start", GetCurrentThreadId());
        if (!h) s_stallOn = false;
    }
    s_beatAt = GetTickCount64();
}
static const uintptr_t RVA_MASK_LB = 0x1174CE8, RVA_MASK_RB = 0x1174CF4;   // the game's bumper mask words
static const uintptr_t RVA_MASK_L3 = 0x1174CF0, RVA_MASK_R3 = 0x1174CFC;   // and stick-click mask words
// START / BACK (Notes 75 section 42): [P] 0x141174CB0 = 0x20 opens the pause (0x1407D3777, framework pads of slots 0 / 1
// only), 0x141174CE4 = 0x10 the map (the HUD's per-player update, 2 objects). A guest's START / BACK reach nothing; they
// are taken out (a guard for any later reader) and a guest's START press is handed to player 1's pad for that frame, so
// any player can pause (the menu stays player 1's, owner 0).
static const uintptr_t RVA_MASK_START = 0x1174CB0, RVA_MASK_BACK = 0x1174CE4;
static uint32_t s_p3Menu = 0;               // START | BACK when the mask words are the stock ones
static bool s_guestPause = true;            // [fourp] guest_pause
static volatile LONG s_guestStarts = 0;
// [fourp] key from lcudrive.ini beside this module (the same file lcudrive.cpp reads)
static int FourpIni(const char* key, int def)
{
    HMODULE self = nullptr;
    char path[MAX_PATH] = {};
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(&FourpIni), &self) || !GetModuleFileNameA(self, path, MAX_PATH))
        return def;
    char* cut = std::strrchr(path, '\\');
    if (!cut || strcpy_s(cut + 1, sizeof(path) - static_cast<size_t>(cut + 1 - path), "lcudrive.ini") != 0) return def;
    return static_cast<int>(GetPrivateProfileIntA("fourp", key, def, path));
}
static uint64_t s_inputLogAt = 0; static int s_inputLogs = 0;   // the fill trace (GetTickCount64, 20 lines)
static void InputTrace(int slot, int mode, const uint8_t* obj)
{
    const uint64_t pad = obj ? *reinterpret_cast<const uint64_t*>(obj) : 0;
    Log("4p   fill slot %d: mode %d | obj %llX pad %llX (port %d flags %X) +08 %08X +0C %08X +10 %08X +14 %08X +18 %08X +24 %08X +28 %08X +2C %08X +30 %08X\n",
        slot, mode, static_cast<unsigned long long>(reinterpret_cast<uint64_t>(obj)), static_cast<unsigned long long>(pad),
        pad ? *reinterpret_cast<const int*>(pad + 0x70) : -99, pad ? *reinterpret_cast<const uint32_t*>(pad + 0x74) : 0,
        *reinterpret_cast<const uint32_t*>(obj + 8), *reinterpret_cast<const uint32_t*>(obj + 0xC), *reinterpret_cast<const uint32_t*>(obj + 0x10),
        *reinterpret_cast<const uint32_t*>(obj + 0x14), *reinterpret_cast<const uint32_t*>(obj + 0x18), *reinterpret_cast<const uint32_t*>(obj + 0x24),
        *reinterpret_cast<const uint32_t*>(obj + 0x28), *reinterpret_cast<const uint32_t*>(obj + 0x2C), *reinterpret_cast<const uint32_t*>(obj + 0x30));
}
static const uintptr_t FN_SLOTREC = 0x9A5330, FN_CHARSET = 0x7E4040, FN_SETCHARSET = 0x66FCA0, FN_AUX = 0x66AAC0,
                       AUX_BLOCK = 0x3C8, PLAYER_BLOCK = 0x1100;
static const uint8_t kSlotRec[8]  = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 };
static const uint8_t kCharSet[8]  = { 0x48, 0x83, 0xEC, 0x28, 0x80, 0xB9, 0xE3, 0x03 };
static const uint8_t kSetCharSet[7] = { 0x88, 0x91, 0x42, 0x09, 0x00, 0x00, 0xC3 };
static const uint8_t kAux[8]      = { 0x48, 0x8B, 0x81, 0xA8, 0x0A, 0x00, 0x00, 0xC3 };
// [P] Hearts. The "character set" byte above is the MAX hit points: ch+0x942 (getter 0x14066A6F0), a player's from
// 0x1407E4040 (4, or 6 with the extra-hearts extra). ch+0x943 = the hit points (getter 0x14066A380, setter 0x14066F7B0;
// both start at the character def's +0x1C6 at creation, 0x140666114). Damage (0x14079B010) takes them off ANY
// character through 0x1407E4580 -> 0x1407E45C0 (the heart that flies to the HUD is only made for players 1 / 2; others
// just lose it). At 0 the death context (vt 0x140D1E1F8) respawns a character whose slot byte is not 0xFF (0x140668340)
// at ch+0x7F4 - the last safe ground, refreshed for every character (0x14066D7A1) - with hp = max (0x14066EC17).
// So a guest already has the game's hearts; it only needs hp = max when it becomes a player (an AI citizen starts
// with its def's few), and the old pair back when it goes back to AI.
static const uintptr_t FN_GETHP = 0x66A380, FN_GETMAXHP = 0x66A6F0, FN_SETHP = 0x66F7B0, CH_HP = 0x943, CH_MAXHP = 0x942;
static const uint8_t kGetHp[8]    = { 0x0F, 0xB6, 0x81, 0x43, 0x09, 0x00, 0x00, 0xC3 };
static const uint8_t kGetMaxHp[8] = { 0x0F, 0xB6, 0x81, 0x42, 0x09, 0x00, 0x00, 0xC3 };
static const uint8_t kSetHp[7]    = { 0x88, 0x91, 0x43, 0x09, 0x00, 0x00, 0xC3 };
static bool s_heartsOn = false;             // [fourp] guest_hearts and the four functions above are the stock code
// [P] Studs in free roam go to the save's bank *(u64**)0x141C7E640 (= save + 0xFB10) whoever picks them up (the
// collect callback 0x1409A9CC0 -> 0x1407FF570): one shared total. The HUD row shows it.
static const uintptr_t RVA_STUDBANK = 0x1C7E640;
// [P] 0x1400D0210(slot) checks `cmp ebx, 2 ; ja` (0x1400D0219) and then reads a two-entry array at +0xD8 of a level
// component (0x14003B9C0), so slot 2 reads the next field and dereferences it (crash 02:51:34, c0000005 at
// 0x1400D025B, 11 callers). With the guest test on, the bound becomes 1: slot 2 takes the function's own "none" path.
static const uintptr_t SITE_SLOTBOUND = 0xD0219;
static const uint8_t kSlotBoundStock[3] = { 0x83, 0xFB, 0x02 }, kSlotBoundPatched[3] = { 0x83, 0xFB, 0x01 };
static bool s_slotBoundPatched = false;
// [P] The HUD manager (0x140241DD0(*0x1417EBC90)) keeps the two player HUDs at +0x1770[2]; three places read it with
// the character's slot and no bound (0x14007D7C6, 0x14019C4EE, 0x140279826 - Notes 55's HUD sites; index 2 would read
// the field at +0x1780 and 0x14007D7FE dereferences +0x1138 of it). Each `movsx r64, byte [base + 0x3E3]` (8 bytes)
// becomes `call stub ; nop3`; the stub = pushfq ; the original instruction ; cmp r64, 1 ; jle +2 ; xor r32, r32 ;
// popfq ; ret - slot 2.. reads as 0 (the guest shares player 1's HUD), the flags the next instruction tests
// (0x14007D7CE `je`) are kept. Only with the guest test on; each site's 8 stock bytes checked.
struct SlotClampSite { uintptr_t rva; uint8_t stock[8]; };
static const SlotClampSite kSlotClamp[3] = {
    { 0x07D7C6, { 0x48, 0x0F, 0xBE, 0x9B, 0xE3, 0x03, 0x00, 0x00 } },   // movsx rbx, byte [rbx + 0x3E3]
    { 0x19C4EE, { 0x48, 0x0F, 0xBE, 0x8E, 0xE3, 0x03, 0x00, 0x00 } },   // movsx rcx, byte [rsi + 0x3E3]
    { 0x279826, { 0x48, 0x0F, 0xBE, 0x87, 0xE3, 0x03, 0x00, 0x00 } },   // movsx rax, byte [rdi + 0x3E3]
};
static int s_slotClampDone = 0;

// The stub for one site, written at `out` (19 bytes). The register is the ModRM reg field (no REX.R at these sites).
static int EmitSlotClamp(uint8_t* out, const uint8_t stock[8])
{
    const uint8_t reg = (stock[3] >> 3) & 7;
    int n = 0;
    out[n++] = 0x9C;                                             // pushfq
    for (int i = 0; i < 8; ++i) out[n++] = stock[i];             // the original movsx
    out[n++] = 0x48; out[n++] = 0x83; out[n++] = static_cast<uint8_t>(0xF8 | reg); out[n++] = 0x01;   // cmp r64, 1
    out[n++] = 0x7E; out[n++] = 0x02;                            // jle +2
    out[n++] = 0x31; out[n++] = static_cast<uint8_t>(0xC0 | (reg << 3) | reg);                       // xor r32, r32
    out[n++] = 0x9D;                                             // popfq
    out[n++] = 0xC3;                                             // ret
    return n;
}

static int ApplySlotClamps()
{
    uint8_t* page = AllocNear(g_base);
    if (!page) return 0;
    int done = 0;
    for (int k = 0; k < 3; ++k)
    {
        uint8_t* site = reinterpret_cast<uint8_t*>(g_base + kSlotClamp[k].rva);
        if (std::memcmp(site, kSlotClamp[k].stock, 8) != 0) continue;
        uint8_t* stub = page + 32 * k;
        EmitSlotClamp(stub, kSlotClamp[k].stock);
        FlushInstructionCache(GetCurrentProcess(), stub, 32);
        const intptr_t d = reinterpret_cast<intptr_t>(stub) - (reinterpret_cast<intptr_t>(site) + 5);
        if (d < INT32_MIN || d > INT32_MAX) continue;
        const int32_t rel = static_cast<int32_t>(d);
        uint8_t patch[8] = { 0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x00 };   // call stub ; nop dword [rax]
        std::memcpy(patch + 1, &rel, 4);
        DWORD old = 0;
        if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) continue;
        std::memcpy(site, patch, 8);
        VirtualProtect(site, 8, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 8);
        ++done;
    }
    return done;
}
static const uint8_t kSetSlot[8]  = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0xC7 };
static const uint8_t kSetHuman[8] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 };
static const uint8_t kSegMgr[21] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8D, 0x0D, 0x50, 0xA7,
                                     0x9B, 0x00, 0xE8, 0xBB, 0x6D, 0x03, 0x00 };
// object fields
static const uintptr_t CH_SLOT = 0x3E3, CH_HUMAN = 0x3E1, CH_PARTY = 0x3E0, CH_CTRL = 0x6A8, CTRL_PAD = 0x10;
static const uintptr_t FW_PADS = 0x23D8, PAD_PORT = 0x70, PAD_CONN = 0x74;
static const uintptr_t RV_RECT1 = 0x28, RV_RECT2 = 0x38, RV_STAGES = 0x60, RV_FLAG = 0x140, RV_ON = 0x144, RV_NAME = 0x3700;
static const uintptr_t RV_MASKN = 0x31F0, RV_MASKPTS = 0x3200;   // the view's early-Z mask polygon (count, x y z 1 points)
// the L mask into a render view (reset by the engine each frame, 0x14032ABB0: written every update and before the draw)
static void WriteLMask(uint8_t* view, int quarter)
{
    float pts[fp4m::kLMaskPoints][2];
    fp4m::MaskAllBut(quarter, pts);
    float* p = reinterpret_cast<float*>(view + RV_MASKPTS);
    for (int i = 0; i < fp4m::kLMaskPoints; ++i) { p[4 * i] = pts[i][0]; p[4 * i + 1] = pts[i][1]; p[4 * i + 2] = 0.0f; p[4 * i + 3] = 1.0f; }
    *reinterpret_cast<int32_t*>(view + RV_MASKN) = fp4m::kLMaskPoints;
}
// cut 32: the three-player layout's routes ([fourp] layout_route) and the inset's size ([fourp] p3_size, percent)
static int s_route = 1;                      // 1 = player 3 through the shared split target (mode kG2Shared); 0 = the default-target route of cut 24
static float s_p3Size = fp4m::kInsetDefault;
// cut 33: [fourp] layout3_mode: 1 = "left1_right2" (the split forced vertical: player 1 the left half; player 2 the top-right
// quarter; player 3 the bottom-right quarter), 0 = the inset of cut 32 (stock horizontal split + a p3_size inset)
static int s_layoutKind = 1;
static bool s_restage = true;                // [fourp] p2_restage: player 2's world stages run with the mod's level view (its quarter window)
static uint8_t* s_restagedView = nullptr;    // the render view whose stages 0 / 2 / 5 / 6 / 7 carry the mod's level view
static long s_restages = 0;
static bool s_camFollow = true;              // [fourp] guest_cam_follow
static void WriteMaskFor(uint8_t* view, const fp4m::G2Mode& m)
{
    if (&m != &fp4m::kG2Mode[fp4m::kG2Shared]) { WriteLMask(view, m.quarter); return; }
    const fp4m::Inset g = fp4m::InsetGeom(s_p3Size);
    float pts[fp4m::kLMaskPoints][2];
    fp4m::MaskAllButBR(g.x0, g.y0, pts);
    float* p = reinterpret_cast<float*>(view + RV_MASKPTS);
    for (int i = 0; i < fp4m::kLMaskPoints; ++i) { p[4 * i] = pts[i][0]; p[4 * i + 1] = pts[i][1]; p[4 * i + 2] = 0.0f; p[4 * i + 3] = 1.0f; }
    *reinterpret_cast<int32_t*>(view + RV_MASKN) = fp4m::kLMaskPoints;
}
// the four-player layout's extra pieces (Layout3): player 1 re-drawn into the top-left quarter (extra list slot 2) and a
// fourth render view GAME_3 for player 4 (extra list slot 3), bottom-right
static uint8_t* s_p1Lv = nullptr;            // player 1's re-Begin level view
static uint8_t* s_g3View = nullptr; static uint8_t* s_g3Lv = nullptr;
static int s_g3Index = -1; static bool s_g3StagesSet = false;
static uint8_t* s_xMgr = nullptr;            // the split manager whose extra list holds them
static volatile LONG s_g3On = 0;             // read by the divider hook (the mask again before the draw)
static bool s_quadOn = false;                // the four-player pieces are wanted
static const char kGame3Name[] = "GAME_3";
static uint8_t* MakeLevelView();
static uint8_t* MakeRenderView(const char* name);
static const uintptr_t LV_RECT_A = 0x18, LV_RECT_B = 0x28, LV_CAM = 0x40, LV_VIEW = 0x3B4;   // LV_CAM: vt[1] 0x1408BFC10 = lea rax, [rcx + 0x40]
static const uintptr_t SM_STATE = 0xC0, SM_FLAGS = 0xB70, SM_SIDES = 0xB78, SM_EXTRA = 0xFB8, SM_DYN = 0x1038, SM_CAMS = 0x1498;
static const uintptr_t SEG_SPLIT = 0xD0;

static volatile bool g_fault = false;
static bool g_probe = false;
static fp4m::Watch  s_w;
static fp4m::PortCtl s_pc;
static fp4m::JoinCtl s_join;
static fp4m::SplitCycle s_split;
static fp4m::ViewCycle s_view;
static fp4m::ModeCycle s_pip;
static volatile LONG s_pipMode = 0;       // read by the render-side hook
static volatile LONG s_pipDrawn = 0, s_pipSkipped = 0, s_pipFault = 0;
static CallPatch s_pipPatch = { "4p divider", SITE_DIVIDER, FN_DIVIDER, nullptr, 0, false };
static fp4m::ModeCycle s_g2;
static volatile LONG s_g2Mode = 0;        // read by the divider hook
static int s_g2Follow = 0;                // the guest GAME_2's camera follows (layout3: whichever plays)
static bool s_guestCam = true;            // [fourp] guest_camera: each guest's picture has its own orbit camera
struct Guest;
static void GuestCamWrite(Guest& G, int gi, uint8_t* lvCam);
static volatile LONG s_g2Drawn = 0;
static volatile LONG s_g2Logged = -1;      // the mode whose viewport state was logged (render side)
static const uintptr_t RVA_VP_STATE = 0x10AE2B8;   // 0x140382740's viewport globals: 0x1410AE2B8 .. 0x1410AE318
static uint8_t* s_g2View = nullptr;       // the GAME_2 render view (kept)
static uint8_t* s_g2Lv = nullptr;         // its level view (kept)
static uint8_t* s_g2Mgr = nullptr;        // the split manager whose +0xFB8[1] holds it
static int      s_g2Index = -1;           // its render-view index while registered
static bool     s_g2StagesSet = false;
static const char kGame2Name[] = "GAME_2";
struct Guest
{
    bool on = false;
    fp4m::GuestStep step = fp4m::kGuestNone;
    double since = 0;
    uint8_t* ch = nullptr;
    wd::SP watch{};
    int kind = -1, cls = -1, type = -1;
    bool keyWas = false;
    double lastKey = -1e9;
    double monAt = 0; int monLines = 0;     // the input monitor while human
    uint32_t btnWas = 0; int btnDumps = 0;  // the button-press dumps (guest vs player 2)
    int inputFixes = 0;                     // times the input object's source pad had to be set (1 = set once and kept)
    uint32_t p2BtnWas = 0; int p2Dumps = 0; // the same dump when PLAYER 2 presses (what a working press changes)
    uint64_t ownInput = 0;                  // the controller's own input object (+0x18) before it was pointed at slot 2's
    uint8_t* block = nullptr;               // the mod's per-player block (kept for the session)
    int redirs = 0;                         // times the controller had to be pointed at its slot's input entry
    int32_t disguise = 7;                   // its disguise category (0..7, 7 = the base outfit) for LB / RB
    double farAt = 0, leashAt = 0;          // cut 32: the last "far from players 1 / 2" line; the last leash pull
    int farLines = 0, leashPulls = 0;
    int hp = 0, hpMax = 0;                  // its hearts as last read while a player (0 / 0 otherwise; the HUD row)
    int hpWas = -1;                         // the last tick's hearts (-1 = not tracked yet), for the log
    int aiHp = -1, aiMax = -1;              // its hit points / max as an AI character, put back when it leaves
    int heartLines = 0; double brokeAt = 0; // heart log lines so far; when it last broke apart
    fp4m::OrbitCam cam;                     // its own camera in its picture (layout3)
};
static Guest s_guests[kGuestCount];
static bool s_guestOn = false;              // [fourp] guest_test and the code checks passed
static int s_autoWant[kGuestCount] = {};    // a pad join's request to the guest steps (fp4m::AutoPress): +1 join, -1 leave
static double s_autoAt[kGuestCount] = {};
static bool s_viewCodeOk = false;
static uint8_t* s_lv = nullptr;           // our LevelView (kept for the session)
static uint8_t* s_lvMgr = nullptr;        // the split manager whose +0xFB8[0] holds it
static WORD s_pad3Was = 0; static int s_pad3Logs = 0;
static bool s_splitCodeOk = false;
static bool s_joinCodeOk = false;
static bool s_codeOk = false, s_segCodeOk = false;
static int  s_portSaid = -1;
static uint8_t s_dummy[0x200] = {};              // the getter's fall-back object: +0xD8 = 0

static inline uint8_t* A(uintptr_t rva) { return reinterpret_cast<uint8_t*>(g_base + rva); }

static bool Rd(uint64_t addr, void* out, size_t n)
{
    if (!PtrOk(reinterpret_cast<void*>(addr))) return false;
    __try { std::memcpy(out, reinterpret_cast<const void*>(addr), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> static T R(uint64_t addr, T dflt = T())
{
    T v; return Rd(addr, &v, sizeof(T)) ? v : dflt;
}
static uint64_t Q(uint64_t a) { return R<uint64_t>(a, 0); }
static uint64_t Rva(uint64_t v) { return (v >= g_base && v < g_base + eng::kImageSize) ? v - g_base : 0; }

static const char* Cls(uint64_t obj, char* buf, int cap)
{
    buf[0] = 0;
    const uint64_t vt = Q(obj);
    if (!fp4m::RttiName([](uint64_t a, void* o, size_t n) { return Rd(a, o, n); }, g_base, eng::kImageSize, vt, buf, cap))
        std::snprintf(buf, cap, "vt=%llX", static_cast<unsigned long long>(Rva(vt)));
    return buf;
}

// The split manager, through the game's own getter (game thread). nullptr when not in a level.
static uint8_t* SplitMgr(uint8_t** segOut)
{
    *segOut = nullptr;
    if (!s_segCodeOk) return nullptr;
    uint8_t* seg = nullptr;
    __try
    {
        typedef void* (__fastcall* GetFn)(void*);
        seg = static_cast<uint8_t*>(reinterpret_cast<GetFn>(A(FN_SEGMGR))(s_dummy));
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { seg = nullptr; }
    if (!PtrOk(seg) || Q(reinterpret_cast<uint64_t>(seg)) != g_base + VT_SEGMGR) return nullptr;
    *segOut = seg;
    uint8_t* m = reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(seg) + SEG_SPLIT));
    if (!PtrOk(m) || Q(reinterpret_cast<uint64_t>(m)) != g_base + VT_SPLITMGR) return nullptr;
    return m;
}

static void Build(fp4m::Sig& s, uint8_t* mgr)
{
    std::memset(&s, 0, sizeof(s));
    s.count = R<int>(reinterpret_cast<uint64_t>(A(RVA_COUNT)), -99);
    for (int i = 0; i < fp4m::kSlots; ++i)
    {
        if (Q(reinterpret_cast<uint64_t>(A(RVA_PLAYERS)) + 8 * i)) s.slots |= 1u << i;
        if (R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_STATUS)) + 0x28 * i + 0x0D)) s.inGame |= 1u << i;
    }
    for (int i = 0; i < fp4m::kViews; ++i)
    {
        const uint64_t v = Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * i);
        if (!v) continue;
        s.views |= 1u << i;
        if (R<uint8_t>(v + RV_ON)) s.viewsOn |= 1u << i;
    }
    if (mgr)
    {
        const uint64_t m = reinterpret_cast<uint64_t>(mgr);
        s.state = Rva(Q(Q(m + SM_STATE)));
        for (int i = 0; i < fp4m::kExtra; ++i) if (Q(m + SM_EXTRA + 8 * i)) ++s.extra;
        for (int i = 0; i < 2; ++i) if (Q(m + SM_DYN + 8 * i)) ++s.dyn;
    }
    else s.extra = s.dyn = -1;
    for (int p = 0; p < fp4m::kPorts; ++p) s.dev[p] = R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x0C * p, -99);
    s.portCount = R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTCNT)), -99);
    const uint64_t devs = Q(reinterpret_cast<uint64_t>(A(RVA_DEVS)));
    const uint32_t nd = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_DEVCNT)));
    for (int d = 0; d < fp4m::kPorts; ++d)
    {
        s.owner[d] = (devs && static_cast<uint32_t>(d) < nd) ? R<int>(devs + 0xA0ull * d + 0x74, -99) : -99;
        if (R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x0C * d + 0x04)) s.en |= 1u << d;
    }
}

static int FwPadIndex(uint64_t pad)
{
    const uint64_t fw = Q(reinterpret_cast<uint64_t>(A(RVA_FW)));
    for (int i = 0; fw && pad && i < 4; ++i) if (Q(fw + FW_PADS + 8 * i) == pad) return i;
    return -1;
}

static void Floats(const char* tag, uint64_t a, int n)
{
    char line[512]; int w = std::snprintf(line, sizeof(line), "4p   %s @%llX:", tag, static_cast<unsigned long long>(a));
    for (int i = 0; i < n && w < static_cast<int>(sizeof(line)) - 16; ++i)
        w += std::snprintf(line + w, sizeof(line) - w, " %.3f", R<float>(a + 4 * i, -999.0f));
    Log("%s\n", line);
}

static void LevelView(const char* tag, uint64_t lv)
{
    char c[96]; float ra[4], rb[4]; char sa[64], sb[64];
    for (int k = 0; k < 4; ++k) { ra[k] = R<float>(lv + LV_RECT_A + 4 * k, -9.f); rb[k] = R<float>(lv + LV_RECT_B + 4 * k, -9.f); }
    fp4m::Rect(ra, sa, sizeof(sa)); fp4m::Rect(rb, sb, sizeof(sb));
    Log("4p   %s %llX %s view=%d rectA=%s rectB=%s\n", tag, static_cast<unsigned long long>(lv), Cls(lv, c, sizeof(c)),
        R<int>(lv + LV_VIEW, -99), sa, sb);
}

static void Dump(const fp4m::Sig& s, uint8_t* seg, uint8_t* mgr, const char* why, double now)
{
    char m1[64], m2[64], m3[64], m4[64], c[96];
    fp4m::Mask(s.slots, fp4m::kSlots, m1); fp4m::Mask(s.inGame, fp4m::kSlots, m2);
    fp4m::Mask(s.views, fp4m::kViews, m3); fp4m::Mask(s.viewsOn, fp4m::kViews, m4);
    Log("4p dump %d (%s) at %.1f s: count=%d slots=%s inGame=%s views=%s on=%s\n", s_w.dumps, why, now, s.count, m1, m2, m3, m4);
    // players
    for (int i = 0; i < 4; ++i)
    {
        const uint64_t ch = Q(reinterpret_cast<uint64_t>(A(RVA_PLAYERS)) + 8 * i);
        if (!ch) continue;
        const uint64_t ctrl = Q(ch + CH_CTRL), pad = ctrl ? Q(ctrl + CTRL_PAD) : 0;
        Log("4p   player[%d] %llX %s slot=%d human=%u party=%u ctrl=%llX pad=%llX (framework pad %d)\n", i,
            static_cast<unsigned long long>(ch), Cls(ch, c, sizeof(c)), R<int8_t>(ch + CH_SLOT, -99), R<uint8_t>(ch + CH_HUMAN),
            R<uint8_t>(ch + CH_PARTY), static_cast<unsigned long long>(ctrl), static_cast<unsigned long long>(pad), FwPadIndex(pad));
    }
    // input
    Log("4p   ports: count=%d multi=%u padmask=%X | %d:{dev %d en %u port %d} %d:{dev %d en %u port %d} %d:{dev %d en %u port %d} %d:{dev %d en %u port %d}\n",
        s.portCount, R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_MULTI))), static_cast<unsigned>(pad::g_connected),
        0, s.dev[0], R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x04), R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x08),
        1, s.dev[1], R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x10), R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x14),
        2, s.dev[2], R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x1C), R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x20),
        3, s.dev[3], R<uint8_t>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x28), R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x2C));
    {
        const uint64_t devs = Q(reinterpret_cast<uint64_t>(A(RVA_DEVS)));
        const uint32_t n = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_DEVCNT)));
        for (uint32_t d = 0; devs && d < n && d < 16; ++d)
        {
            const uint64_t e = devs + 0xA0ull * d;
            if (R<uint8_t>(e + 0x70) != 1 && R<int>(e + 0x74, -1) == -1) continue;   // nothing plugged, nobody's
            Log("4p   device %u: connected=%u owner port=%d buttons=%08X\n", d, R<uint8_t>(e + 0x70), R<int>(e + 0x74, -99), R<uint32_t>(e + 0x08));
        }
        const uint64_t fw = Q(reinterpret_cast<uint64_t>(A(RVA_FW)));
        for (int p = 0; fw && p < 4; ++p)
        {
            const uint64_t pad = Q(fw + FW_PADS + 8 * p);
            if (pad) Log("4p   framework pad %d %llX: port=%d connected=%u\n", p, static_cast<unsigned long long>(pad),
                         R<int>(pad + PAD_PORT, -99), R<uint8_t>(pad + PAD_CONN) & 1u);
        }
    }
    // render views
    Log("4p   render views: current=%d next=%d\n", R<int>(reinterpret_cast<uint64_t>(A(RVA_VIEWCUR)), -99),
        R<int>(reinterpret_cast<uint64_t>(A(RVA_VIEWNEXT)), -99));
    for (int i = 0; i < fp4m::kViews; ++i)
    {
        const uint64_t v = Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * i);
        if (!v) continue;
        char name[48] = {};
        const uint64_t np = Q(v + RV_NAME);
        if (np && Rd(np, name, sizeof(name) - 1)) { name[sizeof(name) - 1] = 0; for (char& ch : name) if (ch && (ch < 32 || ch > 126)) ch = '?'; }
        float r1[4], r2[4]; char s1[64], s2[64];
        for (int k = 0; k < 4; ++k) { r1[k] = R<float>(v + RV_RECT1 + 4 * k, -9.f); r2[k] = R<float>(v + RV_RECT2 + 4 * k, -9.f); }
        fp4m::Rect(r1, s1, sizeof(s1)); fp4m::Rect(r2, s2, sizeof(s2));
        char st[200]; int w = 0;
        for (int k = 0; k < 9; ++k) w += std::snprintf(st + w, sizeof(st) - w, " %llX", static_cast<unsigned long long>(Rva(Q(v + RV_STAGES + 8 * k))));
        Log("4p   view %2d %llX \"%s\" flag=%d on=%u/%u r1=%s r2=%s stages:%s\n", i, static_cast<unsigned long long>(v), name,
            R<int>(v + RV_FLAG), R<uint8_t>(v + RV_ON), R<uint8_t>(v + RV_ON + 1), s1, s2, st);
    }
    // split manager
    const uint64_t glv = Q(reinterpret_cast<uint64_t>(A(RVA_LEVELVIEW)));
    if (glv) LevelView("global level view", glv);
    const uint64_t flv = Q(reinterpret_cast<uint64_t>(A(RVA_FWLEVELVIEW)));
    if (flv && flv != glv) LevelView("framework level view", flv);
    Log("4p   split statics: live=%d min=%d pool=%llX/%llX impose=%llX(+0xD0 %d, +0x111 %02X)\n",
        R<int>(reinterpret_cast<uint64_t>(A(RVA_LIVEVIEWS)), -99), R<int>(reinterpret_cast<uint64_t>(A(RVA_MINVIEW)), -99),
        static_cast<unsigned long long>(Q(reinterpret_cast<uint64_t>(A(RVA_POOL0)))), static_cast<unsigned long long>(Q(reinterpret_cast<uint64_t>(A(RVA_POOL1)))),
        static_cast<unsigned long long>(Q(reinterpret_cast<uint64_t>(A(RVA_IMPOSE)))),
        R<int>(Q(reinterpret_cast<uint64_t>(A(RVA_IMPOSE))) + 0xD0, -99), R<uint8_t>(Q(reinterpret_cast<uint64_t>(A(RVA_IMPOSE))) + 0x111));
    if (!mgr) { Log("4p   split manager: not found (seg=%llX)\n", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(seg))); return; }
    const uint64_t m = reinterpret_cast<uint64_t>(mgr);
    const uint64_t state = Q(m + SM_STATE);
    Log("4p   split manager %llX (seg %llX): state %llX %s flags(+0xB70)=%02X sides=%llX/%llX\n", static_cast<unsigned long long>(m),
        static_cast<unsigned long long>(reinterpret_cast<uint64_t>(seg)), static_cast<unsigned long long>(state), Cls(state, c, sizeof(c)),
        R<uint8_t>(m + SM_FLAGS), static_cast<unsigned long long>(Q(m + SM_SIDES)), static_cast<unsigned long long>(Q(m + SM_SIDES + 8)));
    for (int i = 0; i < 2; ++i)
    {
        const uint64_t lv = Q(m + SM_DYN + 8 * i);
        char t[24]; std::snprintf(t, sizeof(t), "dyn view %d", i);
        if (lv) { LevelView(t, lv); std::snprintf(t, sizeof(t), "dyn view %d camera", i); Floats(t, lv + LV_CAM, 24); }
    }
    for (int i = 0; i < fp4m::kExtra; ++i)
    {
        const uint64_t lv = Q(m + SM_EXTRA + 8 * i);
        char t[24]; std::snprintf(t, sizeof(t), "extra view %d", i);
        if (lv) LevelView(t, lv);
    }
    for (int i = 0; i < 2; ++i)
    {
        const uint64_t q = Q(m + SM_CAMS + 8 * i);
        if (PtrOk(reinterpret_cast<void*>(q)))
        {
            char t[48]; std::snprintf(t, sizeof(t), "camera %d %s", i, Cls(q, c, sizeof(c)));
            Floats(t, q, 16);
        }
        else Log("4p   camera %d: +0x%llX holds %llX (not a pointer)\n", i, static_cast<unsigned long long>(SM_CAMS + 8 * i), static_cast<unsigned long long>(q));
    }
    Floats("split +0x1498 inline", m + SM_CAMS, 16);
}

static void Ports(double now)
{
    volatile int* pc = reinterpret_cast<volatile int*>(A(RVA_PORTCNT));
    const int cur = *pc;
    const fp4m::PortVerdict v = s_pc.Step(cur);
    if (v == fp4m::kPortWrite)
    {
        *pc = s_pc.want;
        Log(">>> 4p ports: claim-loop port count %d -> %d at %.1f s (write %d)\n", cur, s_pc.want, now, s_pc.writes);
    }
    else if ((v == fp4m::kPortForeign || v == fp4m::kPortNotStock || v == fp4m::kPortCapped) && s_portSaid != v)
    {
        s_portSaid = v;
        Log("!!! 4p ports: left as it is (%d): %s\n", cur, v == fp4m::kPortForeign ? "not the code this was written for" :
            v == fp4m::kPortNotStock ? "neither the stock 2 nor 4" : "the game kept writing it back");
    }
}

static void PortLine(const char* tag)
{
    const uint64_t t = reinterpret_cast<uint64_t>(A(RVA_PORTS));
    Log("4p   %s ports: 0:{dev %d en %u} 1:{dev %d en %u} 2:{dev %d en %u} 3:{dev %d en %u}\n", tag,
        R<int>(t), R<uint8_t>(t + 4), R<int>(t + 0x0C), R<uint8_t>(t + 0x10), R<int>(t + 0x18), R<uint8_t>(t + 0x1C),
        R<int>(t + 0x24), R<uint8_t>(t + 0x28));
}

// The join test, game thread. Polls XInput only for the pads the game's own device table shows connected
// (claim device i = XInput i, +0x70 == 1), so an empty port is never probed and nothing depends on the hotkey
// thread's pad::g_connected. A START press that does not join says why (first 10 times).
static int s_joinWhyLogs = 0;
static bool s_startWas[4] = {};
static void Join(double now)
{
    if (!s_join.on || !pad::g_getState) return;
    fp4m::PortView pv = {};
    const uint64_t t = reinterpret_cast<uint64_t>(A(RVA_PORTS));
    const uint64_t devs = Q(reinterpret_cast<uint64_t>(A(RVA_DEVS)));
    const uint32_t nd = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_DEVCNT)));
    for (int p = 0; p < fp4m::kPorts; ++p)
    {
        pv.dev[p] = R<int>(t + 0x0C * p, -1);
        pv.en[p] = R<uint8_t>(t + 0x0C * p + 4) != 0;
        pv.devConnected[p] = devs && static_cast<uint32_t>(p) < nd && R<uint8_t>(devs + 0xA0ull * p + 0x70) == 1;
    }
    fp4m::PadIn in[fp4m::kPorts] = {};
    for (DWORD u = 0; u < 4; ++u)
    {
        if (!pv.devConnected[u]) continue;
        XINPUT_STATE st;
        if (pad::g_getState(u, &st) != ERROR_SUCCESS) continue;
        in[u].here = true;
        in[u].start = (st.Gamepad.wButtons & XINPUT_GAMEPAD_START) != 0;
        in[u].back  = (st.Gamepad.wButtons & XINPUT_GAMEPAD_BACK) != 0;
        in[u].a     = (st.Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
    }
    int dev = -1;
    const fp4m::JoinAct a = s_join.Step(now, in, pv, &dev);
    for (int u = 0; u < 4; ++u)
    {
        const bool st = in[u].here && (in[u].start || (in[u].a && pv.en[0] && pv.en[1]));   // A outside co-op: player 2's own drop-in
        if (st && !s_startWas[u] && a == fp4m::kJoinNone && s_joinWhyLogs < 10)
        {
            bool owned = false;
            for (int p = 0; p < fp4m::kPorts; ++p) if (pv.en[p] && pv.dev[p] == u) owned = true;
            if (!owned)
            {
                ++s_joinWhyLogs;
                Log("4p join: %s on XInput pad %d at %.1f s - %s\n", in[u].start ? "START" : "A", u, now,
                    ((pv.en[2] && pv.dev[2] < 0) || (pv.en[3] && pv.dev[3] < 0)) ? "a guest port (2 / 3) is in use by the game" :
                    (pv.en[2] && pv.en[3]) ? "players 3 and 4 are both in" : s_join.acts >= fp4m::JoinCtl::kMaxActs ? "join cap reached" :
                    (!pv.en[0] || !pv.en[1]) ? "co-op not running yet (players 1 and 2 need their ports first)" :
                    "within 3 s of the last join / leave");
            }
        }
        s_startWas[u] = st;
    }
    if (a == fp4m::kJoinNone) return;
    typedef void(__fastcall* AssignFn)(int port, int device);
    PortLine("before");
    if (a == fp4m::kJoinAssign)
    {
        Log(">>> 4p join: START / A on XInput pad %d -> AssignPort(%d, device %d) at %.1f s\n", dev, s_join.port, dev, now);
        reinterpret_cast<AssignFn>(A(FN_ASSIGNPORT))(s_join.port, dev);
        const int gi = s_join.port - kGuestSlot0;
        if (s_guestOn && gi >= 0 && gi < kGuestCount)
        { s_autoWant[gi] = 1; s_autoAt[gi] = now; Log("4p join: player %d asked for (spawn -> that pad)\n", s_join.port + 1); }
    }
    else
    {
        Log(">>> 4p leave: BACK held on XInput pad %d (port %d) -> AssignPort(%d, -1) at %.1f s\n", dev, s_join.port, s_join.port, now);
        reinterpret_cast<AssignFn>(A(FN_ASSIGNPORT))(s_join.port, -1);
        const int gi = s_join.port - kGuestSlot0;
        if (s_guestOn && gi >= 0 && gi < kGuestCount) { s_autoWant[gi] = -1; s_autoAt[gi] = now; }
    }
    PortLine("after");
}

static fp4m::SplitId SplitOf(uint64_t state)
{
    if (state == reinterpret_cast<uint64_t>(A(ST_COOP))) return fp4m::kSplitCoop;
    if (state == reinterpret_cast<uint64_t>(A(ST_HORZ))) return fp4m::kSplitHorz;
    if (state == reinterpret_cast<uint64_t>(A(ST_VERT))) return fp4m::kSplitVert;
    return fp4m::kSplitOther;
}

static bool GameFocused()
{
    HWND fg = GetForegroundWindow(); DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

// The split-state test, game thread.
// Switch the split manager to one of the three states through the engine's SetState (state object's vtable checked).
static bool SetSplit(double now, uint8_t* mgr, fp4m::SplitId id, fp4m::SplitId to)
{
    const uintptr_t rva = to == fp4m::kSplitCoop ? ST_COOP : to == fp4m::kSplitHorz ? ST_HORZ : ST_VERT;
    const uintptr_t vt  = to == fp4m::kSplitCoop ? VT_COOP : to == fp4m::kSplitHorz ? VT_HORZ : VT_VERT;
    uint8_t* st = A(rva);
    if (Q(reinterpret_cast<uint64_t>(st)) != g_base + vt)
    {
        Log("!!! 4p split: the %s state object is not what it should be - left alone\n", fp4m::SplitName(to));
        return false;
    }
    Log(">>> 4p split: %s -> %s at %.1f s (state bit %X, mask %X)\n", fp4m::SplitName(id), fp4m::SplitName(to), now,
        R<uint32_t>(reinterpret_cast<uint64_t>(st) + 8), R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_STATEMASK))));
    typedef void(__fastcall* SetStateFn)(void* mgr, void* state);
    reinterpret_cast<SetStateFn>(A(FN_SETSTATE))(mgr, st);
    const uint64_t now2 = Q(reinterpret_cast<uint64_t>(mgr) + SM_STATE);
    char c[96];
    Log("4p   split: state now %s%s\n", Cls(now2, c, sizeof(c)), now2 == reinterpret_cast<uint64_t>(st) ? "" : " (the engine refused the switch)");
    return now2 == reinterpret_cast<uint64_t>(st);
}

// [fourp] layout3 = 1: while player 3 plays (and player 4 does not), the three-player layout - the split forced
// horizontal (player 1 on top, stock), player 2's view re-drawn into the bottom-left quarter (view test mode 4), player 3
// as GAME_2 in the bottom-right quarter (game2 mode 6); back to the stock co-op split when player 3 leaves.
// with player 4 too: the split forced vertical (player 1 left, player 2 right, stock), player 1 re-drawn into the top-
// left quarter, player 2 into the top-right (view test mode 5), player 3 as GAME_2 bottom-left (game2 mode 8), player 4
// as GAME_3 bottom-right. Only one guest playing (either): the three-player layout with that guest bottom-right.
static bool s_layoutOn = false, s_layoutSaid = false;
static int s_layoutN = 0;                    // the layout applied: 0 = stock two-player, 3, 4
static void Layout3(double now, uint8_t* mgr)
{
    if (!s_layoutOn || !mgr) return;
    const LONG f = s_inputFor;
    const int want = (f & 3) == 3 ? 4 : (f & 3) ? 3 : 0;
    if (want == s_layoutN) return;
    if (want && (!s_split.on || !s_view.on || !s_g2.on))
    {
        if (!s_layoutSaid) { s_layoutSaid = true; Log("!!! 4p layout3: needs split_test, view_test and game2_test = 1 (and their code checks) - not applied\n"); }
        return;
    }
    const fp4m::SplitId id = SplitOf(Q(reinterpret_cast<uint64_t>(mgr) + SM_STATE));
    const bool lr = s_route == 1 && s_layoutKind == 1;
    const fp4m::SplitId to = want == 4 ? fp4m::kSplitVert : want == 3 ? (lr ? fp4m::kSplitVert : fp4m::kSplitHorz) : fp4m::kSplitCoop;
    if (id != to && !SetSplit(now, mgr, id, to) && want) { s_layoutOn = false; return; }
    if (want == 3)
    {
        s_g2Follow = (f & 1) ? 0 : 1; s_quadOn = false;
        if (s_route == 1)
        {
            // [P, the 2026-11-28 shots] player 2's view never showed its quarter rects (it is full width in every stock
            // frame), and a view on the default target takes the whole back buffer with it: player 2 keeps the stock
            // bottom half, player 3 is an inset drawn from the shared split target in the divider hook
            s_g2.mode = fp4m::kG2Shared;
            if (lr)
            {
                s_view.mode = s_restage ? fp4m::kViewP2TopRight : 0;
                Log(">>> 4p layout3: three players at %.1f s - player 1 the left half, player 2 %s, player %d the bottom-right quarter (through the shared "
                    "split target; Ctrl+Alt+7 = the third picture off; [fourp] layout3_mode = 0 = the inset)\n", now,
                    s_restage ? "the top-right quarter (its world stages run with the mod's level view: [fourp] p2_restage)" : "the stock right half (p2_restage = 0)", s_g2Follow + 3);
            }
            else
            {
                s_view.mode = 0;
                Log(">>> 4p layout3: three players at %.1f s - players 1 / 2 as the stock split, player %d in a bottom-right inset (%.0f %% of the screen, "
                    "through the shared split target; Ctrl+Alt+7 = the third picture off; [fourp] layout_route = 0 = the old route)\n", now, s_g2Follow + 3,
                    100.0f * fp4m::InsetSize(s_p3Size));
            }
        }
        else
        {
            s_view.mode = fp4m::kViewP2Quarter; s_g2.mode = fp4m::kG2ThreeWay;
            Log(">>> 4p layout3: three players at %.1f s - player 1 top, player 2 bottom-left, player %d bottom-right (default-target route)\n", now, s_g2Follow + 3);
        }
    }
    else if (want == 4)
    {
        s_view.mode = fp4m::kViewP2TopRight; s_g2.mode = fp4m::kG2FourWay; s_g2Follow = 0; s_quadOn = true;
        Log(">>> 4p layout3: four players at %.1f s - 1 top-left, 2 top-right, 3 bottom-left, 4 bottom-right\n", now);
    }
    else
    {
        s_view.mode = 0; s_g2.mode = 0; s_g2Follow = 0; s_quadOn = false;
        Log(">>> 4p layout3: back to the two-player split at %.1f s\n", now);
    }
    s_layoutN = want;
}

// The badge overlay's IniParams (22.xyzw / 23.xy; 23.w = the sentinel the overlay's ini sets), once per world update
// from lcudrive's PMThunk after txu::Publish, with the IniParams staging array's address. Nothing is written until the
// sentinel reads back (overlay not installed = no writes); hidden (0) in cutscenes and the pause menu.
static fp4m::HudState s_hud;
static bool s_hudSaidNo = false, s_hudSaidOk = false, s_hud2SaidNo = false, s_hud2SaidOk = false;
static volatile LONG s_hudFault = 0;
static void HudPublish(uintptr_t base)
{
    if (!s_guestOn || s_hudFault || !base) return;
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(base);
        if (f[95] != fp4m::kHudSentinel)
        {
            if (!s_hudSaidNo) { s_hudSaidNo = true; Log(">>> 4p hud: IniParams 23.w is not the sentinel - ShaderFixes\\guesthud_fx.ini is not included; no player 3 / 4 badges\n"); }
            return;
        }
        if (!s_hudSaidOk) { s_hudSaidOk = true; Log(">>> 4p hud: the player 3 / 4 badge overlay is in place (IniParams 22 / 23)\n"); }
        const bool hidden = rd::g_hold != 0 || (rd::g_pauseByte && *rd::g_pauseByte != 0);
        float v[6];
        fp4m::HudFrame(s_hud, s_layoutN, s_g2Follow, hidden, f[0], v);
        f[88] = v[0]; f[89] = v[1]; f[90] = v[2]; f[91] = v[3];       // 22.xyzw
        f[92] = v[4]; f[93] = v[5];                                    // 23.xy (23.z is the ini's, 23.w the sentinel)
        // the hearts / studs row (26.xyz; 26.w = its own sentinel: an overlay from before cut 30 has no slot 26)
        if (f[107] != fp4m::kHudSentinel2)
        {
            if (!s_hud2SaidNo) { s_hud2SaidNo = true; Log(">>> 4p hud: IniParams 26.w is not the sentinel - the overlay has no hearts / studs row (older than cut 30)\n"); }
            return;
        }
        if (!s_hud2SaidOk) { s_hud2SaidOk = true; Log(">>> 4p hud: the hearts / studs row is in place (IniParams 26)\n"); }
        int h[2], m[2];
        for (int g = 0; g < 2; ++g)
            fp4m::HeartsShown(s_heartsOn && s_guests[g].step == fp4m::kGuestHuman, s_guests[g].hp, s_guests[g].hpMax, h[g], m[g]);
        // no stud total here: the stock counter (top centre) already shows the shared bank for everyone
        f[104] = fp4m::HeartsPack(h[0], m[0], h[1], m[1]);            // 26.x
        f[105] = 0; f[106] = 0;                                        // 26.yz unused
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&s_hudFault, 1); Log("!!! 4p hud: fault writing IniParams 22 / 23 / 26 - the badges are off for this session\n"); }
}

// the four-player pieces, game thread (after Game2Test): player 1's quarter and GAME_3. Off -> both taken out.
static void QuadPieces(double now, uint8_t* mgr)
{
    typedef void (__fastcall* SetRvFn)(int, void*);
    typedef void (__fastcall* SetStageFn)(void*, int, void*, void*);
    typedef void (__fastcall* SetTargetFn)(void*, void**);
    typedef void* (__fastcall* GetCamFn)(void*);
    typedef void  (__fastcall* CamCopyFn)(void* src, void* dst);
    uint64_t* slot2 = mgr ? reinterpret_cast<uint64_t*>(mgr + SM_EXTRA + 16) : nullptr;
    uint64_t* slot3 = mgr ? reinterpret_cast<uint64_t*>(mgr + SM_EXTRA + 24) : nullptr;
    const uint64_t dyn0 = mgr ? Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN) : 0;
    const bool on = s_quadOn && mgr && dyn0 && s_g2Mode == fp4m::kG2FourWay;
    if (!on)
    {
        InterlockedExchange(&s_g3On, 0);
        if (s_g3Index >= 0 && Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * s_g3Index) == reinterpret_cast<uint64_t>(s_g3View))
            reinterpret_cast<SetRvFn>(A(FN_SETRV))(s_g3Index, nullptr);
        s_g3Index = -1;
        if (s_xMgr && s_xMgr == mgr)
        {
            if (s_p1Lv && *slot2 == reinterpret_cast<uint64_t>(s_p1Lv)) *slot2 = 0;
            if (s_g3Lv && *slot3 == reinterpret_cast<uint64_t>(s_g3Lv)) *slot3 = 0;
        }
        s_xMgr = nullptr;
        return;
    }
    if (!s_p1Lv) s_p1Lv = MakeLevelView();
    if (!s_g3Lv) s_g3Lv = MakeLevelView();
    if (!s_g3View) s_g3View = MakeRenderView(kGame3Name);
    if (!s_p1Lv || !s_g3Lv || !s_g3View) { Log("!!! 4p layout3: the four-player views could not be made - three-player layout kept\n"); s_quadOn = false; return; }
    void* cam0 = reinterpret_cast<GetCamFn>(reinterpret_cast<void**>(Q(dyn0))[1])(reinterpret_cast<void*>(dyn0));
    if (!PtrOk(cam0)) return;
    // player 1: its own camera and render view, the top-left quarter
    reinterpret_cast<CamCopyFn>(A(FN_CAMCOPY4P))(cam0, s_p1Lv + LV_CAM);
    *reinterpret_cast<int*>(s_p1Lv + LV_VIEW) = R<int>(dyn0 + LV_VIEW, -1);
    float r1[4]; fp4m::QuarterWindow(0, r1);
    const float full[4] = { 0, 0, 1, 1 };
    for (int k = 0; k < 4; ++k) { *reinterpret_cast<float*>(s_p1Lv + LV_RECT_B + 4 * k) = r1[k]; *reinterpret_cast<float*>(s_p1Lv + LV_RECT_A + 4 * k) = full[k]; }
    // GAME_3: registered at the first free index from 5, light list emptied first (as GAME_2)
    if (s_g3Index < 0 || Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * s_g3Index) != reinterpret_cast<uint64_t>(s_g3View))
    {
        s_g3Index = -1;
        for (int i = 5; i < fp4m::kViews; ++i)
            if (!Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * i)) { s_g3Index = i; break; }
        if (s_g3Index < 0) { Log("!!! 4p layout3: no free render-view index for player 4\n"); s_quadOn = false; return; }
        *reinterpret_cast<int32_t*>(s_g3View + RV_LIGHTCOUNT) = 0;
        std::memset(s_g3View + RV_LIGHTS, 0, 128 * 8);
        reinterpret_cast<SetRvFn>(A(FN_SETRV))(s_g3Index, s_g3View);
        Log("4p   layout3: GAME_3 registered as render view %d\n", s_g3Index);
    }
    if (!s_g3StagesSet)
    {
        SetStageFn ss = reinterpret_cast<SetStageFn>(A(FN_SETSTAGE));
        ss(s_g3View, 0, A(FN_ST0), s_g3Lv); ss(s_g3View, 2, A(FN_ST2), s_g3Lv); ss(s_g3View, 5, A(FN_ST5), s_g3Lv);
        ss(s_g3View, 6, A(FN_ST6), s_g3Lv); ss(s_g3View, 7, A(FN_ST7), s_g3Lv); ss(s_g3View, 8, nullptr, nullptr);
        s_g3StagesSet = true;
    }
    void* none = nullptr;
    reinterpret_cast<SetTargetFn>(A(FN_SETTARGET))(s_g3View, &none);
    *reinterpret_cast<uint32_t*>(s_g3View + RV_CLEAR) = fp4m::kG2Mode[fp4m::kG2FourWay].clear;
    *reinterpret_cast<uint32_t*>(s_g3View + RV_CLEAR + 4) = R<uint32_t>(Q(reinterpret_cast<uint64_t>(A(RVA_FW))) + FW_CLEARVAL);
    *reinterpret_cast<float*>(s_g3View + RV_CLEAR + 8) = 1.0f;
    reinterpret_cast<CamCopyFn>(A(FN_CAMCOPY4P))(cam0, s_g3Lv + LV_CAM);
    {   // player 1's camera moved to player 4 (as GAME_2 follows player 3)
        Guest& g = s_guests[1];
        float q[3];
        if (g.ch && wd::StillThere(g.watch) && ap::PlayerPos(0, q))
        {
            float* cp = reinterpret_cast<float*>(s_g3Lv + LV_CAM + 0x30);
            for (int k = 0; k < 3; ++k) { const float d = R<float>(reinterpret_cast<uint64_t>(g.ch) + 0xA8 + 4 * k, q[k]) - q[k]; if (IsFin(d)) cp[k] += d; }
            if (s_guestCam) GuestCamWrite(g, 1, s_g3Lv + LV_CAM);
        }
    }
    *reinterpret_cast<int*>(s_g3Lv + LV_VIEW) = s_g3Index;
    fp4m::QuarterWindow(3, r1);
    for (int k = 0; k < 4; ++k) { *reinterpret_cast<float*>(s_g3Lv + LV_RECT_B + 4 * k) = r1[k]; *reinterpret_cast<float*>(s_g3Lv + LV_RECT_A + 4 * k) = full[k]; }
    WriteLMask(s_g3View, 3);
    // into the extra list (slots 2 / 3; slot 0 = the view test's player 2, slot 1 = GAME_2)
    if ((*slot2 && *slot2 != reinterpret_cast<uint64_t>(s_p1Lv)) || (*slot3 && *slot3 != reinterpret_cast<uint64_t>(s_g3Lv)))
    { Log("!!! 4p layout3: mgr+0xFB8[2] / [3] in use by the game - four-player pieces off\n"); s_quadOn = false; return; }
    if (*slot2 != reinterpret_cast<uint64_t>(s_p1Lv) || *slot3 != reinterpret_cast<uint64_t>(s_g3Lv))
        Log("4p   layout3: player 1 top-left + GAME_3 (player 4) in mgr %llX +0xFB8[2] / [3] at %.1f s\n", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(mgr)), now);
    *slot2 = reinterpret_cast<uint64_t>(s_p1Lv);
    *slot3 = reinterpret_cast<uint64_t>(s_g3Lv);
    s_xMgr = mgr;
    InterlockedExchange(&s_g3On, 1);
}

static void Split(double now, uint8_t* mgr, WORD pad3)
{
    if (!s_split.on) return;
    const bool key = GameFocused() && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                     (GetAsyncKeyState('4') & 0x8000);
    const bool padUp = (pad3 & XINPUT_GAMEPAD_DPAD_UP) != 0;
    if (!mgr) { s_split.Step(now, key, padUp, fp4m::kSplitOther); return; }
    const uint64_t cur = Q(reinterpret_cast<uint64_t>(mgr) + SM_STATE);
    const fp4m::SplitId id = SplitOf(cur);
    const fp4m::SplitId to = s_split.Step(now, key, padUp, id);
    if (to == fp4m::kSplitOther) return;
    SetSplit(now, mgr, id, to);
}

// D-pad state of the pad in port 2 (XInput index = its device); also logs its first button changes.
static WORD Pad3Buttons()
{
    const uint64_t t = reinterpret_cast<uint64_t>(A(RVA_PORTS));
    const int d2 = R<int>(t + 0x0C * 2, -1);
    if (!pad::g_getState || !R<uint8_t>(t + 0x0C * 2 + 4) || d2 < 0 || d2 > 3) return 0;
    XINPUT_STATE xs;
    if (pad::g_getState(static_cast<DWORD>(d2), &xs) != ERROR_SUCCESS) return 0;
    const WORD b = xs.Gamepad.wButtons;
    if (b != s_pad3Was && s_pad3Logs < 20)
    {
        ++s_pad3Logs;
        Log("4p pad3 buttons: XInput %d %04X -> %04X (connected mask %X)\n", d2, s_pad3Was, b, static_cast<unsigned>(pad::g_connected));
    }
    s_pad3Was = b;
    return b;
}

static uint8_t* MakeLevelView()
{
    typedef void* (__fastcall* HeapCtxFn)();
    typedef void* (__fastcall* AllocOfFn)(void*);
    typedef void* (__fastcall* AllocFn)(void*, uint64_t, uint32_t, uint32_t, const void*, uint16_t);
    typedef void* (__fastcall* CtorFn)(void*, int);
    void* ctx = reinterpret_cast<HeapCtxFn>(A(FN_HEAPCTX))();
    void* al = ctx ? reinterpret_cast<AllocOfFn>(A(FN_ALLOCOF))(ctx) : nullptr;
    void* mem = al ? reinterpret_cast<AllocFn>(A(FN_ALLOC))(al, LV_SIZE, 0x10, 1, A(RVA_SRCPOS_LV), 0) : nullptr;
    if (!mem) return nullptr;
    void* lv = reinterpret_cast<CtorFn>(A(FN_LV_CTOR))(mem, 0);
    if (!lv || Q(reinterpret_cast<uint64_t>(lv)) != g_base + VT_LEVELVIEW) return nullptr;
    return static_cast<uint8_t*>(lv);
}

static void SetRects(uint8_t* lv, const fp4m::ViewMode& m)
{
    for (int k = 0; k < 4; ++k)
    {
        *reinterpret_cast<float*>(lv + LV_RECT_B + 4 * k) = m.r1[k];   // -> render view +0x28 (rect 1)
        *reinterpret_cast<float*>(lv + LV_RECT_A + 4 * k) = m.r2[k];   // -> render view +0x38 (rect 2)
    }
}

// The view-rect test, game thread.
static void ViewTest(double now, uint8_t* mgr, WORD pad3)
{
    if (!s_view.on) return;
    const bool key = GameFocused() && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                     (GetAsyncKeyState('5') & 0x8000);
    const bool changed = s_view.Step(now, key, (pad3 & XINPUT_GAMEPAD_DPAD_RIGHT) != 0);
    uint64_t* slot = mgr ? reinterpret_cast<uint64_t*>(mgr + SM_EXTRA) : nullptr;
    const uint64_t dyn1 = mgr ? Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN + 8) : 0;
    if (changed) Log(">>> 4p view test: mode %d \"%s\" at %.1f s\n", s_view.mode, fp4m::kViewMode[s_view.mode].name, now);
    if (s_view.mode == 0 || !mgr || !dyn1)
    {
        if (s_lvMgr && s_lv && s_lvMgr == mgr && slot && *slot == reinterpret_cast<uint64_t>(s_lv)) *slot = 0;
        if (s_view.mode == 0) s_lvMgr = nullptr;
        if (changed && s_view.mode != 0) Log("4p   view test: no split manager / no player 2 view - nothing done\n");
        return;
    }
    if (!s_lv)
    {
        s_lv = MakeLevelView();
        Log("4p   view test: level view %s at %llX\n", s_lv ? "made" : "NOT made (test off)", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(s_lv)));
        if (!s_lv) { s_view.on = false; return; }
    }
    // keep the camera and the target view up to date (1 update behind the game's own Begin)
    typedef void* (__fastcall* GetCamFn)(void*);
    typedef void  (__fastcall* CamCopyFn)(void* src, void* dst);
    void* cam = reinterpret_cast<GetCamFn>(reinterpret_cast<void**>(Q(dyn1))[1])(reinterpret_cast<void*>(dyn1));
    if (!PtrOk(cam)) return;
    reinterpret_cast<CamCopyFn>(A(FN_CAMCOPY4P))(cam, s_lv + LV_CAM);
    *reinterpret_cast<int*>(s_lv + LV_VIEW) = R<int>(dyn1 + LV_VIEW, -1);
    SetRects(s_lv, fp4m::kViewMode[s_view.mode]);
    if (*slot != reinterpret_cast<uint64_t>(s_lv))
    {
        if (*slot != 0) { if (changed) Log("!!! 4p view test: mgr+0xFB8[0] is in use by the game - left alone\n"); return; }
        *slot = reinterpret_cast<uint64_t>(s_lv);
        s_lvMgr = mgr;
        Log("4p   view test: in mgr %llX +0xFB8[0], render view %d\n", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(mgr)),
            *reinterpret_cast<int*>(s_lv + LV_VIEW));
    }
}

// The divider call's replacement (render side): one extra quad, then the stock divider.
static void __fastcall Hook_Divider(void* mgr, void** matRef)
{
    typedef void (__fastcall* DividerFn)(void*, void**);
    const LONG mode = s_pipMode;
    if (mode > 0 && mode < fp4m::kPipModes && !s_pipFault)
    {
        __try
        {
            const fp4m::PipMode& m = fp4m::kPipMode[mode];
            uint8_t* dyn = reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN + 8 * m.side));
            uint8_t* side = dyn ? reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(dyn) + DYN_SIDE)) : nullptr;
            void* mat = side ? reinterpret_cast<void*>(Q(reinterpret_cast<uint64_t>(side) + SIDE_MAT)) : nullptr;
            if (PtrOk(mat))
            {
                typedef void (__fastcall* RefFn)(void*);
                reinterpret_cast<RefFn>((*reinterpret_cast<void***>(mat))[2])(mat);     // AddRef (vt+0x10): the quad call Releases it
                void* ref = mat;
                const float c[4] = { m.cx, m.cy, 0.0f, 1.0f };
                typedef void (__fastcall* QuadFn)(const float*, float, float, void**, uint32_t, uint8_t);
                reinterpret_cast<QuadFn>(A(FN_QUAD))(c, m.w, m.h, &ref, 0x80808080u, 0);
                InterlockedIncrement(&s_pipDrawn);
            }
            else InterlockedIncrement(&s_pipSkipped);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { s_pipFault = 1; }
    }
    const LONG g2 = s_g2Mode;
    if (g2 > 0 && g2 < fp4m::kG2Modes && !s_pipFault)
    {
        __try
        {
            const fp4m::G2Mode& m = fp4m::kG2Mode[g2];
            if (m.lmask && s_g2View) WriteMaskFor(s_g2View, m);
            const fp4m::Inset ig = fp4m::InsetGeom(s_p3Size);
            const bool inset = g2 == fp4m::kG2Shared;
            uint8_t* dyn = m.w > 0 ? reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN)) : nullptr;
            uint8_t* side = dyn ? reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(dyn) + DYN_SIDE)) : nullptr;
            void* mat = side ? reinterpret_cast<void*>(Q(reinterpret_cast<uint64_t>(side) + SIDE_MAT)) : nullptr;
            if (PtrOk(mat))
            {
                typedef void (__fastcall* RefFn)(void*);
                reinterpret_cast<RefFn>((*reinterpret_cast<void***>(mat))[2])(mat);
                void* ref = mat;
                const float c[4] = { inset ? ig.cx : m.cx, inset ? ig.cy : m.cy, 0.0f, 1.0f };
                typedef void (__fastcall* QuadFn)(const float*, float, float, void**, uint32_t, uint8_t);
                reinterpret_cast<QuadFn>(A(FN_QUAD))(c, inset ? ig.w : m.w, inset ? ig.h : m.h, &ref, 0x80808080u, m.uvWindow);
                InterlockedIncrement(&s_g2Drawn);
                if (InterlockedExchange(&s_g2Logged, g2) != g2 && s_g2View)
                {
                    // what the composite sees: the engine's viewport globals and GAME_2's own rects this frame
                    char line[700]; int w = std::snprintf(line, sizeof(line), "4p   game2 mode %ld viewport globals:", static_cast<long>(g2));
                    for (int i = 0; i < 25 && w < static_cast<int>(sizeof(line)) - 12; ++i)
                        w += std::snprintf(line + w, sizeof(line) - w, " %.3f", R<float>(reinterpret_cast<uint64_t>(A(RVA_VP_STATE)) + 4 * i, -9.f));
                    Log("%s\n", line);
                    Log("4p   game2 view: r1 (%.3f %.3f %.3f %.3f) r2 (%.3f %.3f %.3f %.3f) on %u, GAME_0 r1 (%.3f %.3f %.3f %.3f) r2 (%.3f %.3f %.3f %.3f)\n",
                        R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT1), R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT1 + 4),
                        R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT1 + 8), R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT1 + 12),
                        R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT2), R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT2 + 4),
                        R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT2 + 8), R<float>(reinterpret_cast<uint64_t>(s_g2View) + RV_RECT2 + 12),
                        R<uint8_t>(reinterpret_cast<uint64_t>(s_g2View) + RV_ON),
                        R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT1), R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT1 + 4),
                        R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT1 + 8), R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT1 + 12),
                        R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT2), R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT2 + 4),
                        R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT2 + 8), R<float>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 24) + RV_RECT2 + 12));
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { s_pipFault = 1; }
    }
    if (s_g3On && s_g3View && !s_pipFault)
    {
        __try { WriteLMask(s_g3View, 3); }
        __except (EXCEPTION_EXECUTE_HANDLER) { s_pipFault = 1; }
    }
    reinterpret_cast<DividerFn>(A(FN_DIVIDER))(mgr, matRef);
}

// The PiP test's input + status, game thread.
static void PipTest(double now, WORD pad3)
{
    if (!s_pip.on) return;
    const bool key = GameFocused() && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                     (GetAsyncKeyState('6') & 0x8000);
    if (s_pip.Step(now, key, (pad3 & XINPUT_GAMEPAD_DPAD_DOWN) != 0))
    {
        InterlockedExchange(&s_pipMode, s_pip.mode);
        Log(">>> 4p pip test: mode %d \"%s\" at %.1f s (quads so far %ld, skipped %ld)\n", s_pip.mode, fp4m::kPipMode[s_pip.mode].name, now,
            static_cast<long>(s_pipDrawn), static_cast<long>(s_pipSkipped));
    }
    static bool s_saidFault = false;
    if (s_pipFault && !s_saidFault) { s_saidFault = true; Log("!!! 4p pip test: exception in the extra quad - the quad is off for the session\n"); }
}

static uint8_t* MakeRenderView(const char* name)
{
    typedef void* (__fastcall* HeapCtxFn)();
    typedef void* (__fastcall* AllocOfFn)(void*);
    typedef void* (__fastcall* AllocFn)(void*, uint64_t, uint32_t, uint32_t, const void*, uint16_t);
    typedef void* (__fastcall* CtorFn)(void*, const char*, int);
    void* ctx = reinterpret_cast<HeapCtxFn>(A(FN_HEAPCTX))();
    void* al = ctx ? reinterpret_cast<AllocOfFn>(A(FN_ALLOCOF))(ctx) : nullptr;
    void* mem = al ? reinterpret_cast<AllocFn>(A(FN_ALLOC))(al, RV_SIZE, 0x10, 1, A(RVA_SRCPOS_LV), 0) : nullptr;
    if (!mem) return nullptr;
    return static_cast<uint8_t*>(reinterpret_cast<CtorFn>(A(FN_RV_CTOR))(mem, name, 0));
}

static void G2Off(uint8_t* mgr)
{
    typedef void (__fastcall* SetRvFn)(int, void*);
    if (s_g2Index >= 0 && Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * s_g2Index) == reinterpret_cast<uint64_t>(s_g2View))
        reinterpret_cast<SetRvFn>(A(FN_SETRV))(s_g2Index, nullptr);
    s_g2Index = -1;
    if (s_g2Mgr && s_g2Mgr == mgr && s_g2Lv && Q(reinterpret_cast<uint64_t>(mgr) + SM_EXTRA + 8) == reinterpret_cast<uint64_t>(s_g2Lv))
        *reinterpret_cast<uint64_t*>(mgr + SM_EXTRA + 8) = 0;
    s_g2Mgr = nullptr;
}

// The third-picture test, game thread.
static void Game2Test(double now, uint8_t* mgr, WORD pad3)
{
    if (!s_g2.on) return;
    typedef void (__fastcall* SetRvFn)(int, void*);
    typedef void (__fastcall* SetStageFn)(void*, int, void*, void*);
    typedef void (__fastcall* SetTargetFn)(void*, void**);
    typedef void* (__fastcall* GetCamFn)(void*);
    typedef void  (__fastcall* CamCopyFn)(void* src, void* dst);
    const bool key = GameFocused() && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                     (GetAsyncKeyState('7') & 0x8000);
    if (s_g2.Step(now, key, (pad3 & XINPUT_GAMEPAD_DPAD_LEFT) != 0))
        Log(">>> 4p game2 test: mode %d \"%s\" at %.1f s (quads so far %ld)\n", s_g2.mode, fp4m::kG2Mode[s_g2.mode].name, now,
            static_cast<long>(s_g2Drawn));
    const uint64_t dyn0 = mgr ? Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN) : 0;
    if (s_g2.mode == 0 || !mgr || !dyn0)
    {
        InterlockedExchange(&s_g2Mode, 0);
        if (s_g2Index >= 0 || s_g2Mgr) G2Off(mgr);
        return;
    }
    if (!s_g2View) { s_g2View = MakeRenderView(kGame2Name); Log("4p   game2: render view %s at %llX\n", s_g2View ? "made" : "NOT made (test off)", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(s_g2View))); }
    if (!s_g2Lv)   { s_g2Lv = MakeLevelView();    Log("4p   game2: level view %s at %llX\n", s_g2Lv ? "made" : "NOT made (test off)", static_cast<unsigned long long>(reinterpret_cast<uint64_t>(s_g2Lv))); }
    if (!s_g2View || !s_g2Lv) { s_g2.on = false; return; }
    // register at the first free index from 5
    if (s_g2Index < 0 || Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * s_g2Index) != reinterpret_cast<uint64_t>(s_g2View))
    {
        s_g2Index = -1;
        for (int i = 5; i < fp4m::kViews; ++i)
            if (!Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8 * i)) { s_g2Index = i; break; }
        if (s_g2Index < 0) { Log("!!! 4p game2: no free render-view index - test off\n"); s_g2.on = false; return; }
        // the view's light list: lights are submitted to every registered view and only emptied while it is drawn, so
        // entries left from an earlier registration may point at freed lights (the 02:39 crash in the light pass
        // 0x140329130): count +0x2CE4 and the 128 entries from +0x1CC8 are cleared first
        *reinterpret_cast<int32_t*>(s_g2View + RV_LIGHTCOUNT) = 0;
        std::memset(s_g2View + RV_LIGHTS, 0, 128 * 8);
        reinterpret_cast<SetRvFn>(A(FN_SETRV))(s_g2Index, s_g2View);
        Log("4p   game2: registered as render view %d\n", s_g2Index);
    }
    if (!s_g2StagesSet)
    {
        SetStageFn ss = reinterpret_cast<SetStageFn>(A(FN_SETSTAGE));
        ss(s_g2View, 0, A(FN_ST0), s_g2Lv); ss(s_g2View, 2, A(FN_ST2), s_g2Lv); ss(s_g2View, 5, A(FN_ST5), s_g2Lv);
        ss(s_g2View, 6, A(FN_ST6), s_g2Lv); ss(s_g2View, 7, A(FN_ST7), s_g2Lv); ss(s_g2View, 8, nullptr, nullptr);
        s_g2StagesSet = true;
    }
    const fp4m::G2Mode& m = fp4m::kG2Mode[s_g2.mode];
    // the target, the clear (reset by the engine every frame)
    void* rt = m.defTarget ? nullptr : reinterpret_cast<void*>(Q(reinterpret_cast<uint64_t>(A(RVA_SPLIT_RT))));
    if (!m.defTarget && !PtrOk(rt)) { InterlockedExchange(&s_g2Mode, 0); return; }
    reinterpret_cast<SetTargetFn>(A(FN_SETTARGET))(s_g2View, &rt);       // null = the default target (0x14032DB20)
    *reinterpret_cast<uint32_t*>(s_g2View + RV_CLEAR) = m.clear;
    *reinterpret_cast<uint32_t*>(s_g2View + RV_CLEAR + 4) = R<uint32_t>(Q(reinterpret_cast<uint64_t>(A(RVA_FW))) + FW_CLEARVAL);
    *reinterpret_cast<float*>(s_g2View + RV_CLEAR + 8) = 1.0f;
    // the level view: player 2's camera (player 2's picture never goes into the shared target, so whatever looks like
    // player 2 there is GAME_2's) - player 1's when following the guest - the mode's rects, in the extra list
    const uint64_t dyn1 = Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN + 8);
    const bool follow = s_g2.mode == fp4m::kG2FollowGuest || m.follow;
    const uint64_t camSrc = (follow || !dyn1) ? dyn0 : dyn1;
    void* cam = reinterpret_cast<GetCamFn>(reinterpret_cast<void**>(Q(camSrc))[1])(reinterpret_cast<void*>(camSrc));
    if (!PtrOk(cam)) return;
    reinterpret_cast<CamCopyFn>(A(FN_CAMCOPY4P))(cam, s_g2Lv + LV_CAM);
    // follow the guest: player 1's camera moved by (guest - player 1); the copy's position is at +0x30 (gfx.h CAM_POS)
    static bool s_saidFollow = false;
    Guest& fg = s_guests[s_g2Follow];
    if (follow && fg.ch && wd::StillThere(fg.watch))
    {
        float q[3];
        if (ap::PlayerPos(0, q))
        {
            float* cp = reinterpret_cast<float*>(s_g2Lv + LV_CAM + 0x30);
            for (int k = 0; k < 3; ++k)
            {
                const float d = R<float>(reinterpret_cast<uint64_t>(fg.ch) + 0xA8 + 4 * k, q[k]) - q[k];
                if (IsFin(d)) cp[k] += d;
            }
        }
        if (s_guestCam && m.follow) GuestCamWrite(fg, s_g2Follow, s_g2Lv + LV_CAM);
    }
    else if (follow && !s_saidFollow) { s_saidFollow = true; Log("4p   game2: no guest to follow - player 1's camera\n"); }
    *reinterpret_cast<int*>(s_g2Lv + LV_VIEW) = s_g2Index;
    {
        const fp4m::Inset ig = fp4m::InsetGeom(s_p3Size);
        const bool inset = s_g2.mode == fp4m::kG2Shared;
        for (int k = 0; k < 4; ++k)
        {
            *reinterpret_cast<float*>(s_g2Lv + LV_RECT_B + 4 * k) = inset ? ig.r1[k] : m.r1[k];
            *reinterpret_cast<float*>(s_g2Lv + LV_RECT_A + 4 * k) = inset ? ig.r2[k] : m.r2[k];
        }
    }
    if (m.lmask) WriteMaskFor(s_g2View, m);
    uint64_t* slot = reinterpret_cast<uint64_t*>(mgr + SM_EXTRA + 8);
    if (*slot != reinterpret_cast<uint64_t>(s_g2Lv))
    {
        if (*slot != 0) { Log("!!! 4p game2: mgr+0xFB8[1] is in use by the game - test off\n"); s_g2.on = false; return; }
        *slot = reinterpret_cast<uint64_t>(s_g2Lv);
        s_g2Mgr = mgr;
    }
    InterlockedExchange(&s_g2Mode, s_g2.mode);
}

// ---- cut 31: the three- / four-player layout owned at draw time (Notes 75, cut 31) ----------------------------
// [P] 0x140328DA0 (start of every frame, all 17 render views) puts each view back to rects (0, 0, 1, 1), not Begun
// (+0x144 = 0), clear flags 0 (+0x111C) and the default target; the split manager's update 0x140646820 then Begins the
// two player views and, after them, the extra list (our level views: player 2 again with the quarter rects, GAME_2,
// and the four-player pieces); 0x14032D1A0 draws them, reached from the main loop through the call at 0x1406010B7 ->
// 0x140604C20. A view that is not Begun in a frame is drawn by 0x14032C420 full screen from the global camera; a
// view Begun twice keeps the last Begin's rects (0x14032D450 re-writes +0x28..+0x44 every time). The layout's state is
// therefore only on screen in frames where our Begins are the last ones before the draw. This hook runs right before
// that draw (game thread, after the update) and puts back once whatever the frame does not carry, with the engine's
// own Begin (the extra list's call: the level view's camera and rects), and counts it - the log line says which.
static const uintptr_t SITE_DRAWVIEWS = 0x6010B7, FN_DRAWVIEWS = 0x604C20, FN_BEGIN = 0x32D450, FN_LVPICK = 0x646780,
                       RVA_RT_DEFAULT = 0x1C27CF8, RV_TARGET = 0x3100;
static const uint8_t kDrawViews[9] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA };
static const uint8_t kBegin[10]    = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x48, 0x83, 0xEC, 0x60 };
static const uint8_t kLvPick[10]   = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7, 0x44, 0x24 };
static CallPatch s_drawPatch = { "4p draw views", SITE_DRAWVIEWS, FN_DRAWVIEWS, nullptr, 0, false };
static bool s_ownOn = false;                 // [fourp] layout_own (default 1) and the code checks
static uint8_t* s_ownMgr = nullptr;          // the split manager the tick saw this update; taken (cleared) by the next draw
static fp4m::DrawStats s_own;                // since the last report (game thread only)
static double s_ownLast = 0; static int s_ownLines = 0;
static volatile LONG s_ownFault = 0;

// one mod view: Begun this frame with its level view's rects, else Begin it once more (the extra list's call)
static fp4m::DrawFix OwnView(uint8_t* mgr, uint8_t* lv, uint8_t* view)
{
    const float* w1 = reinterpret_cast<const float*>(lv + LV_RECT_B);    // -> view +0x28 (rect 1)
    const float* w2 = reinterpret_cast<const float*>(lv + LV_RECT_A);    // -> view +0x38 (rect 2)
    const fp4m::DrawFix f = fp4m::DrawNeed(view[RV_ON] != 0, reinterpret_cast<const float*>(view + RV_RECT1),
                                           reinterpret_cast<const float*>(view + RV_RECT2), w1, w2);
    if (f == fp4m::kDrawOk) return f;
    typedef void (__fastcall* LvPickFn)(void*);
    typedef void (__fastcall* BeginFn)(void*, void*, float, float, float, float, float, float, float, float);
    reinterpret_cast<LvPickFn>(A(FN_LVPICK))(mgr);                      // as before each Begin in 0x140646820
    reinterpret_cast<BeginFn>(A(FN_BEGIN))(view, lv + LV_CAM, w1[0], w1[1], w1[2], w1[3], w2[0], w2[1], w2[2], w2[3]);
    return f;
}
static uint8_t* ViewAt(int idx)
{
    return (idx >= 0 && idx < fp4m::kViews) ? reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(A(RVA_VIEWS)) + 8ull * idx)) : nullptr;
}
// a mod render view's per-frame render state (reset by 0x140328DA0 every frame): clear flags, default target, L mask
static bool OwnRenderState(uint8_t* view, const fp4m::G2Mode& m, long& clearFix, long* targetFix)
{
    bool any = false;
    if (*reinterpret_cast<uint32_t*>(view + RV_CLEAR) != m.clear)
    {
        *reinterpret_cast<uint32_t*>(view + RV_CLEAR) = m.clear;
        *reinterpret_cast<uint32_t*>(view + RV_CLEAR + 4) = R<uint32_t>(Q(reinterpret_cast<uint64_t>(A(RVA_FW))) + FW_CLEARVAL);
        *reinterpret_cast<float*>(view + RV_CLEAR + 8) = 1.0f;
        ++clearFix; any = true;
    }
    if (targetFix && m.defTarget && Q(reinterpret_cast<uint64_t>(view) + RV_TARGET) != Q(reinterpret_cast<uint64_t>(A(RVA_RT_DEFAULT))))
    {
        typedef void (__fastcall* SetTargetFn)(void*, void**);
        void* none = nullptr;
        reinterpret_cast<SetTargetFn>(A(FN_SETTARGET))(view, &none);
        ++*targetFix; any = true;
    }
    if (m.lmask) WriteMaskFor(view, m);
    return any;
}
static void OwnFrame()
{
    uint8_t* mgr = s_ownMgr;
    s_ownMgr = nullptr;                           // one tick, one draw: a draw with no tick before it owns nothing
    ++s_own.frames;
    if (!mgr) { ++s_own.noTick; return; }
    if (Q(reinterpret_cast<uint64_t>(mgr)) != g_base + VT_SPLITMGR) return;
    const uint64_t extra = reinterpret_cast<uint64_t>(mgr) + SM_EXTRA;
    // player 2 in its quarter (the view test's level view, extra list slot 0)
    if (s_lv && s_view.mode != 0 && Q(extra) == reinterpret_cast<uint64_t>(s_lv))
        if (uint8_t* v = ViewAt(R<int>(reinterpret_cast<uint64_t>(s_lv) + LV_VIEW, -1)))
        {
            // cut 33: the freshest camera of player 2 (the tick's copy is one update old), then the Begin check, then
            // the view's world stages get the mod's level view as their context - [I] the stage context is what the
            // world is drawn for (GAME_2's window comes out right, and it is the only view whose context is ours;
            // player 2's second Begin alone never changed its picture, section 46). The HUD stage (8) stays the game's.
            const uint64_t dyn1 = Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN + 8);
            if (dyn1 && s_restage && s_layoutN == 3 && s_route == 1 && s_layoutKind == 1)
            {
                typedef void* (__fastcall* GetCamFn)(void*);
                typedef void  (__fastcall* CamCopyFn)(void* src, void* dst);
                typedef void (__fastcall* SetStageFn)(void*, int, void*, void*);
                void* cam = reinterpret_cast<GetCamFn>(reinterpret_cast<void**>(Q(dyn1))[1])(reinterpret_cast<void*>(dyn1));
                if (PtrOk(cam)) reinterpret_cast<CamCopyFn>(A(FN_CAMCOPY4P))(cam, s_lv + LV_CAM);
                fp4m::CountFix(OwnView(mgr, s_lv, v), s_own.p2Off, s_own.p2Rects);
                SetStageFn ss = reinterpret_cast<SetStageFn>(A(FN_SETSTAGE));
                ss(v, 0, A(FN_ST0), s_lv); ss(v, 2, A(FN_ST2), s_lv); ss(v, 5, A(FN_ST5), s_lv); ss(v, 6, A(FN_ST6), s_lv); ss(v, 7, A(FN_ST7), s_lv);
                s_restagedView = v; ++s_restages;
            }
            else fp4m::CountFix(OwnView(mgr, s_lv, v), s_own.p2Off, s_own.p2Rects);
        }
    // GAME_2 (extra list slot 1)
    const LONG g2 = s_g2Mode;
    if (g2 > 0 && g2 < fp4m::kG2Modes && s_g2View && s_g2Lv && Q(extra + 8) == reinterpret_cast<uint64_t>(s_g2Lv))
    {
        if (ViewAt(s_g2Index) != s_g2View) ++s_own.g2Gone;      // unregistered since the tick: the tick registers it again
        else
        {
            fp4m::CountFix(OwnView(mgr, s_g2Lv, s_g2View), s_own.g2Off, s_own.g2Rects);
            OwnRenderState(s_g2View, fp4m::kG2Mode[g2], s_own.g2Clear, &s_own.g2Target);
        }
    }
    // the four-player pieces: player 1's quarter (slot 2) and GAME_3 (slot 3)
    if (s_g3On && s_xMgr == mgr)
    {
        if (s_p1Lv && Q(extra + 16) == reinterpret_cast<uint64_t>(s_p1Lv))
            if (uint8_t* v = ViewAt(R<int>(reinterpret_cast<uint64_t>(s_p1Lv) + LV_VIEW, -1)))
                fp4m::CountFix(OwnView(mgr, s_p1Lv, v), s_own.p1Off, s_own.p1Rects);
        if (s_g3View && s_g3Lv && Q(extra + 24) == reinterpret_cast<uint64_t>(s_g3Lv) && ViewAt(s_g3Index) == s_g3View)
        {
            fp4m::CountFix(OwnView(mgr, s_g3Lv, s_g3View), s_own.g3Off, s_own.g3Rects);
            OwnRenderState(s_g3View, fp4m::kG2Mode[fp4m::kG2FourWay], s_own.g3Clear, nullptr);
        }
    }
}
// ---- cut 32: what every drawn frame carries, for the first seconds after a guest joins ------------------------
// [P] the draw 0x14032D1A0 only RECORDS (per view 0x14032C420: "RenderPipe / MAIN3D" .. "RenderPipe - HUD" segments);
// the end of the frame (0x1403833F0 -> 0x1403870B0) copies each view into a snapshot (0x140385780: target +0x3100,
// clear +0x111C ..) and the render thread's pass 0x140387D30 plays the views back in index order (0x140388100), binding
// a view's target only when it is not null (0x140386BF0). So what the draw hook sees per frame is what the render
// thread gets. The trace: one signature per drawn frame (every flag-0 view from index 3: index, Begun, rect 1, rect 2 if
// not full, target D default / S shared split / M main / X other, clear flags), collected per second with the order
// the signatures came in, plus the engine's frame counter (0x141A97C60) and the render thread's pass counter
// (0x141A99CF0) over that second - frames that alternate show as "ABAB", passes per draw as the two sums.
static const uintptr_t RVA_FRAMECTR = 0x1A97C60, RVA_FRAMEOPEN = 0x1A99BDC, RVA_RPASSES = 0x1A99CF0, RVA_RMULTI = 0x1A99CF4,
                       RVA_RGPUS = 0x110D8EC, RVA_FIXEDSTEP = 0x1A9862C, RVA_MAINIDX = 0x1C6A390, RVA_RT_MAIN = 0x1AA5428;
static bool s_traceOn = true;                // [fourp] frame_trace
static volatile LONG s_traceArmed = 0, s_traceFault = 0;
static double s_traceUntil = 0, s_traceLast = 0, s_traceFrom = 0;
static int s_traceLines = 0, s_traceJoins = 0;
static LONG s_traceWas = 0;
static fp4m::TraceAgg s_trace;
static uint32_t s_trFrameWas = 0, s_trPassWas = 0, s_trFrames = 0, s_trPasses = 0;
static bool s_trFirst = true;
static void TraceFrame()
{
    char sig[fp4m::kTraceSigLen]; int w = 0; sig[0] = 0;
    const uint64_t views = reinterpret_cast<uint64_t>(A(RVA_VIEWS));
    const uint64_t tDef = Q(reinterpret_cast<uint64_t>(A(RVA_RT_DEFAULT))), tSplit = Q(reinterpret_cast<uint64_t>(A(RVA_SPLIT_RT))),
                   tMain = Q(reinterpret_cast<uint64_t>(A(RVA_RT_MAIN)));
    for (int i = 3; i < fp4m::kViews && w < static_cast<int>(sizeof(sig)) - 64; ++i)
    {
        const uint64_t v = Q(views + 8ull * i);
        if (!v || R<int>(v + RV_FLAG, -1) != 0) continue;
        if (!R<uint8_t>(v + RV_ON)) { w += std::snprintf(sig + w, sizeof(sig) - w, "%d- ", i); continue; }
        float r[8];
        for (int k = 0; k < 8; ++k)                                                          // to two decimals, no "-0.00" (cut 33:
        {                                                                                    //  -0.001 and 0.001 made two signatures)
            const float f = R<float>(v + RV_RECT1 + 4 * k, -9.0f);
            r[k] = (f == f && f > -1000.0f && f < 1000.0f) ? static_cast<float>(static_cast<int>(f * 100.0f + (f < 0 ? -0.5f : 0.5f))) / 100.0f + 0.0f : -9.0f;
        }
        const uint64_t t = Q(v + RV_TARGET);
        w += std::snprintf(sig + w, sizeof(sig) - w, "%d(%.2f %.2f %.2f %.2f)", i, r[0], r[1], r[2], r[3]);
        if (!(r[4] == 0.0f && r[5] == 0.0f && r[6] == 1.0f && r[7] == 1.0f) && w < static_cast<int>(sizeof(sig)) - 40)
            w += std::snprintf(sig + w, sizeof(sig) - w, "/(%.2f %.2f %.2f %.2f)", r[4], r[5], r[6], r[7]);
        if (w < static_cast<int>(sizeof(sig)) - 12)
            w += std::snprintf(sig + w, sizeof(sig) - w, "%c%X ", t == tDef ? 'D' : t == tSplit ? 'S' : t == tMain ? 'M' : 'X', R<uint32_t>(v + RV_CLEAR));
    }
    fp4m::TraceAdd(s_trace, sig);
    const uint32_t fc = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_FRAMECTR))), pc = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_RPASSES)));
    if (!s_trFirst) { s_trFrames += fc - s_trFrameWas; s_trPasses += pc - s_trPassWas; }
    s_trFirst = false; s_trFrameWas = fc; s_trPassWas = pc;
}
// the tick's side: arm on a guest becoming a player, one line a second
static void TraceTick(double now)
{
    const LONG f = s_inputFor & 3;
    if (s_traceOn && s_ownOn && (f & ~s_traceWas) && s_traceJoins < 3)
    {
        ++s_traceJoins; s_traceFrom = now; s_traceUntil = now + fp4m::kTraceSeconds; s_traceLast = now; s_traceLines = 0;
        s_trace = fp4m::TraceAgg(); s_trFirst = true; s_trFrames = s_trPasses = 0;
        const uint64_t b = g_base;
        Log("4p trace: a guest joined at %.1f s - one line a second for %.0f s. main view index %d, targets: default %llX, shared split %llX, main %llX | "
            "frame open %d, render passes at once: fixed-step %u, GPUs %d, multi-pass %u\n", now, fp4m::kTraceSeconds, R<int>(b + RVA_MAINIDX, -9),
            static_cast<unsigned long long>(Q(b + RVA_RT_DEFAULT)), static_cast<unsigned long long>(Q(b + RVA_SPLIT_RT)),
            static_cast<unsigned long long>(Q(b + RVA_RT_MAIN)), R<int>(b + RVA_FRAMEOPEN, -9), R<uint8_t>(b + RVA_FIXEDSTEP),
            R<int>(b + RVA_RGPUS, -9), R<uint8_t>(b + RVA_RMULTI));
        InterlockedExchange(&s_traceArmed, 1);
    }
    s_traceWas = f;
    if (!s_traceArmed) return;
    if (fp4m::TraceDue(s_trace, now, s_traceLast, s_traceLines))
    {
        char line[1100]; int w = 0;
        w += std::snprintf(line, sizeof(line), "4p trace %d (+%.0f s): %d draws, engine frames +%u, render passes +%u |", s_traceLines + 1, now - s_traceFrom,
                           s_trace.frames, s_trFrames, s_trPasses);
        for (int k = 0; k < s_trace.nSig && w < static_cast<int>(sizeof(line)) - 240; ++k)
            w += std::snprintf(line + w, sizeof(line) - w, " %c x%d: %s|", 'A' + k, s_trace.count[k], s_trace.sig[k]);
        if (s_trace.other && w < static_cast<int>(sizeof(line)) - 40) w += std::snprintf(line + w, sizeof(line) - w, " other x%d |", s_trace.other);
        if (w < static_cast<int>(sizeof(line)) - 64) std::snprintf(line + w, sizeof(line) - w, " order %s", s_trace.order);
        Log("%s\n", line);
        ++s_traceLines; s_traceLast = now; s_trace = fp4m::TraceAgg(); s_trFrames = s_trPasses = 0;
    }
    if (now >= s_traceUntil || s_traceLines >= fp4m::kTraceLines || s_traceFault)
    {
        InterlockedExchange(&s_traceArmed, 0);
        if (s_traceFault) Log("!!! 4p trace: exception while reading the views - the trace is off\n");
    }
}
// the main loop's call of the view draw (0x1406010B7 -> 0x140604C20(framework + 0x20, info))
static void __fastcall Hook_DrawViews(void* fw, void* info)
{
    if (s_ownOn && !s_ownFault && s_layoutN >= 3)
    {
        __try { OwnFrame(); }
        __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&s_ownFault, 1); }
    }
    else s_ownMgr = nullptr;
    if (s_traceArmed && !s_traceFault)
    {
        __try { TraceFrame(); }
        __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&s_traceFault, 1); }
    }
    typedef void (__fastcall* DrawFn)(void*, void*);
    reinterpret_cast<DrawFn>(A(FN_DRAWVIEWS))(fw, info);
}
// the tick's side: hand the split manager to the next draw; the report line (game thread)
static void OwnTick(double now, uint8_t* mgr)
{
    if (!s_ownOn) return;
    TraceTick(now);
    // cut 33: the layout is over (or the quarter is off): player 2's stages get the game's own level view back
    if (s_restagedView && (s_layoutN != 3 || s_view.mode == 0 || !mgr))
    {
        typedef void (__fastcall* SetStageFn)(void*, int, void*, void*);
        const uint64_t dyn1 = mgr ? Q(reinterpret_cast<uint64_t>(mgr) + SM_DYN + 8) : 0;
        uint8_t* v = dyn1 ? ViewAt(R<int>(dyn1 + LV_VIEW, -1)) : nullptr;
        if (v && v == s_restagedView)
        {
            SetStageFn ss = reinterpret_cast<SetStageFn>(A(FN_SETSTAGE));
            void* d = reinterpret_cast<void*>(dyn1);
            ss(v, 0, A(FN_ST0), d); ss(v, 2, A(FN_ST2), d); ss(v, 5, A(FN_ST5), d); ss(v, 6, A(FN_ST6), d); ss(v, 7, A(FN_ST7), d);
            Log("4p   layout3: player 2's world stages back on the game's level view (%ld frames were drawn with the mod's)\n", s_restages);
            s_restagedView = nullptr; s_restages = 0;
        }
        else if (!mgr || !dyn1) { s_restagedView = nullptr; s_restages = 0; }     // the split is gone: the views are set up anew
    }
    {   // where GAME_2's camera is against the guest it shows (10 lines a join, one a second): proves the picture follows
        static int s_camLines = 0; static double s_camAt = 0; static LONG s_camWas = 0;
        const LONG f = s_inputFor & 3;
        if (f & ~s_camWas) s_camLines = 0;
        s_camWas = f;
        const Guest& fg = s_guests[s_g2Follow];
        if (s_g2Mode > 0 && s_g2Lv && fg.ch && fg.step == fp4m::kGuestHuman && s_camLines < 10 && now - s_camAt >= 1.0)
        {
            ++s_camLines; s_camAt = now;
            const float* m = reinterpret_cast<const float*>(s_g2Lv + LV_CAM);
            const uint64_t c = reinterpret_cast<uint64_t>(fg.ch);
            Log("4p   game2 camera %d: eye (%.1f, %.1f, %.1f) looks (%.2f, %.2f, %.2f) | player %d at (%.1f, %.1f, %.1f) | yaw %.2f pitch %.2f, stick idle %.1f s | "
                "player 2 restaged %ld frames\n", s_camLines, m[12], m[13], m[14], m[8], m[9], m[10], s_g2Follow + 3, R<float>(c + 0xA8), R<float>(c + 0xAC), R<float>(c + 0xB0),
                fg.cam.yaw, fg.cam.pitch, fg.cam.idle, s_restages);
        }
    }
    s_ownMgr = s_layoutN >= 3 ? mgr : nullptr;
    static bool s_saidFault = false;
    if (s_ownFault && !s_saidFault) { s_saidFault = true; Log("!!! 4p layout own: exception at draw time - the layout is no longer re-imposed this session\n"); }
    if (!fp4m::OwnReportDue(s_own, now, s_ownLast, s_ownLines)) { if (s_layoutN < 3) s_own = fp4m::DrawStats(); return; }
    const fp4m::DrawStats& d = s_own;
    Log("4p layout own: %ld frames, %ld without a tick | player 2 quarter: not Begun %ld, other rects %ld | GAME_2: not Begun %ld, other rects %ld, clear %ld, target %ld, unregistered %ld"
        " | 4-way: P1 %ld / %ld, GAME_3 %ld / %ld / clear %ld\n",
        d.frames, d.noTick, d.p2Off, d.p2Rects, d.g2Off, d.g2Rects, d.g2Clear, d.g2Target, d.g2Gone, d.p1Off, d.p1Rects, d.g3Off, d.g3Rects, d.g3Clear);
    ++s_ownLines; s_ownLast = now; s_own = fp4m::DrawStats();
}
static void InitOwn()
{
    if (!(s_layoutOn && s_view.on && s_g2.on)) return;
    const bool code = std::memcmp(A(FN_DRAWVIEWS), kDrawViews, sizeof(kDrawViews)) == 0 && std::memcmp(A(FN_BEGIN), kBegin, sizeof(kBegin)) == 0 &&
                      std::memcmp(A(FN_LVPICK), kLvPick, sizeof(kLvPick)) == 0;
    const bool want = FourpIni("layout_own", 1) != 0;
    if (want && code)
    {
        s_drawPatch.replacement = reinterpret_cast<void*>(&Hook_DrawViews);
        s_ownOn = s_drawPatch.applied || ApplyPatch(g_base, s_drawPatch);
    }
    Log("4p layout own: %s\n", s_ownOn ? "on (the layout's views are checked and put back right before each frame's draw; [fourp] layout_own = 0 turns it off)" :
        !want ? "off ([fourp] layout_own = 0)" : !code ? "OFF - not the code this was written for" : "OFF - the draw call is not the stock one");
}

// Resolve a guest kind to class / type indices (dino.h's lookup; class 0 needs skipFirst = false).
static bool GuestResolve(Guest& G, int k)
{
    const fp4m::GuestKind& g = fp4m::kGuestKinds[k];
    uint8_t* table = *reinterpret_cast<uint8_t**>(g_base + dn::RVA_CHAR_CLASSES);
    const int n = *reinterpret_cast<int*>(g_base + dn::RVA_CHAR_CLASS_COUNT);
    const int cls = PtrOk(table) ? reinterpret_cast<dn::ClassIdxFn>(g_base + dn::FN_CLASSIDX)(wd::H(g.cls), !g.firstClass) : -1;
    if (cls < 0 || cls >= n) return false;
    void* entry = table + static_cast<size_t>(cls) * 0x40;
    const int type = reinterpret_cast<dn::TypeIdxFn>(g_base + dn::FN_TYPEIDX)(entry, wd::H(g.type));
    if (type < 0) return false;
    G.kind = k; G.cls = cls; G.type = type;
    return true;
}

// The copier call's replacement: the game's own call, then (after its last slot) each human guest's slot (2, 3).
static int __fastcall Hook_InputSlot(void* ctx, int slot)
{
    typedef int (__fastcall* InputSlotFn)(void*, int);
    InputSlotFn fn = reinterpret_cast<InputSlotFn>(g_base + FN_INPUTSLOT);
    const int r = fn(ctx, slot);
    const LONG want = s_inputFor;
    const int players = *reinterpret_cast<volatile int*>(g_base + 0x1C7D410);
    if (!want || slot != players - 1 || players != 2) return r;
    const bool trace = s_inputLogs < 20 && GetTickCount64() - s_inputLogAt >= 2000;
    // only from a live pad: a framework pad keeps its last snapshot when its port has no device (0x1402E8460 refreshes
    // a pad from its port's device), and a stale snapshot fed player 3 a constant A + X with no stick (03:4x)
    const uint8_t* ports = reinterpret_cast<const uint8_t*>(g_base + RVA_PORTS);
    volatile int* party = reinterpret_cast<volatile int*>(g_base + RVA_PARTYCOUNT);
    const int keep = *party;
    __try
    {
        bool traced = false, startPressed = false;
        for (int gi = 0; gi < kGuestCount; ++gi)
        {
            if (!(want & (1 << gi))) continue;
            const int s = kGuestSlot0 + gi;
            const bool live = *reinterpret_cast<const int*>(ports + 0x0C * s) >= 0 && ports[0x0C * s + 4] != 0;
            if (!live) continue;
            // the copier fills a slot only below the party count: raised to cover this slot for this call only
            if (keep < s + 1) *party = s + 1;
            // the slot's input object (*0x141C7B250 + slot * 0x88, 0x2200 bytes = 64 entries): saved first - if the call
            // skips (returns 0) it has already cleared the buttons / direction fields, and they are put back
            uint8_t* obj = *reinterpret_cast<uint8_t**>(g_base + 0x1C7B250);
            obj = obj ? obj + static_cast<size_t>(s) * 0x88 : nullptr;
            uint8_t save[0x88];
            if (obj) std::memcpy(save, obj, sizeof(save));
            // the guest's framework pad (the entry's source, +0x00): its button words +0x00 / +0x04 / +0x08 / +0x0C lose
            // the stripped bits before the copier reads them (and for anything reading the pad later this frame)
            const uint32_t strip = s_p3Strip | s_p3Menu;
            if (obj && strip)
            {
                uint8_t* fp = *reinterpret_cast<uint8_t**>(obj);
                if (PtrOk(fp))
                {
                    if (s_p3Menu && (*reinterpret_cast<uint32_t*>(fp + 8) & 0x20u)) startPressed = true;   // +0x08 = pressed
                    for (int k = 0; k < 4; ++k) *reinterpret_cast<uint32_t*>(fp + 4 * k) &= ~strip;
                }
            }
            const int m = fn(ctx, s);
            *party = keep;
            if (m == 0 && obj) { std::memcpy(obj, save, sizeof(save)); InterlockedIncrement(&s_inputRestores); }
            // LB / RB never reach a guest: RB opened player 1's character wheel for player 3 and the game hung (04:00)
            if (obj && strip && fp4m::StripButtons(reinterpret_cast<uint32_t*>(obj + 0x0C), strip))
                InterlockedIncrement(&s_p3Stripped);
            if (trace)
            {
                uint8_t* o1 = *reinterpret_cast<uint8_t**>(g_base + 0x1C7B250);
                if (!traced && o1) InputTrace(slot, r, o1 + static_cast<size_t>(slot) * 0x88);
                if (obj) InputTrace(s, m, obj);
                traced = true;
            }
            InterlockedExchange(&s_inputMode, m);
            InterlockedIncrement(&s_inputCalls);
        }
        if (traced) { s_inputLogAt = GetTickCount64(); ++s_inputLogs; }
        // a guest's START: player 1's pad gets the press this frame (the pause check 0x1407D2E9B runs after this hook)
        if (startPressed && s_guestPause)
        {
            uint8_t* e0 = *reinterpret_cast<uint8_t**>(g_base + 0x1C7B250);
            uint8_t* p1 = e0 ? *reinterpret_cast<uint8_t**>(e0) : nullptr;
            if (PtrOk(p1)) { *reinterpret_cast<uint32_t*>(p1 + 8) |= 0x20u; InterlockedIncrement(&s_guestStarts); }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { *party = keep; InterlockedExchange(&s_inputFor, 0); }
    return r;
}

// ---- players 3 / 4 and the 2-wide per-player code: skip guards (Notes 75 section 39) ----------------------------
// [P, static audit] code that indexes 2-entry per-player arrays by a character's slot byte (+0x3E3) with no bound:
// the sat-nav (route records; slot 2 reads a word as a pointer), the switch HUD meters (levers / cranks: slot 2 lands on
// another type's object and makes a virtual call), the camera records (byte writes out of range), the disguise picker
// (writes past its object). Each site's movsx goes into a stub: the original instruction(s), then a SIGNED test - slot
// >= 2 jumps to the function's own exit / not-human label (slot -1 and 0 / 1 keep the stock path); flags preserved.
struct SkipGuard
{
    const char* name;
    uintptr_t rva;          // the patched instruction(s)
    uint8_t len;            // bytes replaced (call stub + NOPs)
    uint8_t stock[14];      // must match before anything is written
    uint8_t pre[14];        // the instruction(s) the stub runs instead (preLen 0 = the stock bytes)
    uint8_t preLen;
    bool checkFirst;        // test the slot register before running them (reg given), else after (reg from the movsx)
    uint8_t reg;
    uintptr_t target;       // slot >= 2 continues here
};
static const SkipGuard kSkipGuards[] = {
    { "toggle picker",   0xC951A, 14, { 0x41, 0xBE, 0x08, 0x00, 0x00, 0x00, 0x45, 0x89, 0xB4, 0xB5, 0xE8, 0x00, 0x00, 0x00 }, {}, 0, true, 6, 0xC97A9 },
    { "satnav 44",       0xA8E30, 13, { 0x48, 0x0F, 0xBE, 0xAA, 0xE3, 0x03, 0x00, 0x00, 0x48, 0x89, 0x74, 0x24, 0x30 },
                                      { 0x48, 0x0F, 0xBE, 0xAA, 0xE3, 0x03, 0x00, 0x00, 0x48, 0x89, 0x74, 0x24, 0x38 }, 13, false, 0, 0xA8F8E },
    { "satnav 45",       0xA9012, 8, { 0x48, 0x0F, 0xBE, 0x82, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0xA905A },
    { "satnav 51",       0xA93B0, 8, { 0x48, 0x0F, 0xBE, 0x82, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0xA93F1 },
    { "satnav 46",       0xAA574, 8, { 0x48, 0x0F, 0xBE, 0x9A, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0xAA880 },
    { "switch meter 1",  0x7D50A, 8, { 0x48, 0x0F, 0xBE, 0x83, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x7D54B },
    { "switch meter 2",  0x82A04, 8, { 0x48, 0x0F, 0xBE, 0x8F, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x82A46 },
    { "switch meter 3",  0x8360A, 8, { 0x48, 0x0F, 0xBE, 0x86, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x83713 },
    { "switch meter 4",  0x83DF9, 8, { 0x48, 0x0F, 0xBE, 0x8F, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x83E1A },
    { "switch meter 5",  0x8413B, 8, { 0x48, 0x0F, 0xBE, 0x86, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x8418A },
    { "camera record 1", 0x9E2580, 8, { 0x48, 0x0F, 0xBE, 0x8E, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x9E259A },
    { "camera record 2", 0x9E261B, 8, { 0x48, 0x0F, 0xBE, 0x8E, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x9E2635 },
    { "camera record 3", 0x9E5787, 8, { 0x49, 0x0F, 0xBE, 0x8F, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x9E57AC },
    { "camera byte 1",   0x113153, 8, { 0x48, 0x0F, 0xBE, 0x83, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x11316D },
    { "camera byte 2",   0x6D8F1D, 8, { 0x48, 0x0F, 0xBE, 0x8A, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0x6D8F35 },
    { "small write",     0xA24260, 8, { 0x48, 0x0F, 0xBE, 0x83, 0xE3, 0x03, 0x00, 0x00 }, {}, 0, false, 0, 0xA24273 },
};
static const int kSkipGuardCount = static_cast<int>(sizeof(kSkipGuards) / sizeof(kSkipGuards[0]));
// in-place byte changes (same meaning: slot >= 2 takes the existing "no player" branch)
struct ByteGuard { const char* name; uintptr_t rva; uint8_t len; uint8_t stock[10]; uint8_t patch[10]; };
static const ByteGuard kByteGuards[] = {
    { "satnav 47",      0xA8FB0, 4, { 0x84, 0xC0, 0x78, 0x0C }, { 0x3C, 0x02, 0x73, 0x0C } },   // test al,al ; js -> cmp al,2 ; jae
    { "satnav 48",      0xA8FE0, 4, { 0x84, 0xC0, 0x78, 0x13 }, { 0x3C, 0x02, 0x73, 0x13 } },
    { "satnav add-on",  0x9F5C5A, 3, { 0x83, 0xF8, 0x02 }, { 0x83, 0xF8, 0x01 } },              // cmp eax,2 ; cmova -> 1 (off by one)
    // the per-frame stick snapshot of every human: cmp byte [r14+0x3E1],0 ; je -> cmp byte [r14+0x3E3],1 ; ja (slot 3
    // overwrote the UI gate dword 0x141C9D164 each frame)
    { "stick snapshot", 0x7955D7, 10, { 0x41, 0x80, 0xBE, 0xE1, 0x03, 0x00, 0x00, 0x00, 0x74, 0x3F }, { 0x41, 0x80, 0xBE, 0xE3, 0x03, 0x00, 0x00, 0x01, 0x77, 0x3F } },
};
static const int kByteGuardCount = static_cast<int>(sizeof(kByteGuards) / sizeof(kByteGuards[0]));

// the stub for one guard at `target` (absolute); returns its length (<= 64)
static int EmitSkipStub(uint8_t* o, const SkipGuard& g, uint64_t target)
{
    const uint8_t* pre = g.preLen ? g.pre : g.stock;
    const int pl = g.preLen ? g.preLen : g.len;
    const int reg = g.checkFirst ? g.reg : (((g.stock[0] & 4) << 1) | ((g.stock[3] >> 3) & 7));   // the movsx destination
    int n = 0;
    if (!g.checkFirst) for (int i = 0; i < pl; ++i) o[n++] = pre[i];
    o[n++] = 0x9C;                                                                           // pushfq
    o[n++] = static_cast<uint8_t>(0x48 | (reg >> 3)); o[n++] = 0x83; o[n++] = static_cast<uint8_t>(0xF8 | (reg & 7)); o[n++] = 0x01;   // cmp r64, 1
    o[n++] = 0x7F; const int jpos = n++;                                                     // jg .skip (signed: -1 stays stock)
    o[n++] = 0x9D;                                                                           // popfq
    if (g.checkFirst) for (int i = 0; i < pl; ++i) o[n++] = pre[i];
    o[n++] = 0xC3;                                                                           // ret
    o[jpos] = static_cast<uint8_t>(n - (jpos + 1));
    o[n++] = 0x48; o[n++] = 0x83; o[n++] = 0xC4; o[n++] = 0x10;                              // .skip: add rsp, 16 (flags + return)
    o[n++] = 0xFF; o[n++] = 0x25; o[n++] = 0; o[n++] = 0; o[n++] = 0; o[n++] = 0;            // jmp [rip+0]
    std::memcpy(o + n, &target, 8); n += 8;
    return n;
}
static int s_skipDone = 0, s_byteDone = 0;
static void ApplyGuestGuards()
{
    uint8_t* page = AllocNear(g_base);
    for (int k = 0; k < kSkipGuardCount && page; ++k)
    {
        const SkipGuard& g = kSkipGuards[k];
        uint8_t* site = A(g.rva);
        if (std::memcmp(site, g.stock, g.len) != 0) { Log("!!! 4p guard %s: not the stock bytes at 0x%llX - left alone\n", g.name, static_cast<unsigned long long>(0x140000000ull + g.rva)); continue; }
        uint8_t* stub = page + 64 * k;
        EmitSkipStub(stub, g, g_base + g.target);
        FlushInstructionCache(GetCurrentProcess(), stub, 64);
        const intptr_t d = reinterpret_cast<intptr_t>(stub) - (reinterpret_cast<intptr_t>(site) + 5);
        if (d < INT32_MIN || d > INT32_MAX) continue;
        uint8_t patch[16]; patch[0] = 0xE8;
        const int32_t rel = static_cast<int32_t>(d); std::memcpy(patch + 1, &rel, 4);
        for (int i = 5; i < g.len; ++i) patch[i] = 0x90;
        DWORD old = 0;
        if (!VirtualProtect(site, g.len, PAGE_EXECUTE_READWRITE, &old)) continue;
        std::memcpy(site, patch, g.len);
        VirtualProtect(site, g.len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, g.len);
        ++s_skipDone;
    }
    for (int k = 0; k < kByteGuardCount; ++k)
    {
        const ByteGuard& b = kByteGuards[k];
        uint8_t* site = A(b.rva);
        if (std::memcmp(site, b.stock, b.len) != 0) { Log("!!! 4p guard %s: not the stock bytes - left alone\n", b.name); continue; }
        DWORD old = 0;
        if (!VirtualProtect(site, b.len, PAGE_EXECUTE_READWRITE, &old)) continue;
        std::memcpy(site, b.patch, b.len);
        VirtualProtect(site, b.len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, b.len);
        ++s_byteDone;
    }
    Log("4p guest guards: %d of %d skip stubs, %d of %d byte changes (slot >= 2 skips 2-wide per-player code; [fourp] guest_guards = 0 turns them off)\n",
        s_skipDone, kSkipGuardCount, s_byteDone, kByteGuardCount);
}

// ---- players 3 / 4 switch disguises (LB / RB) ------------------------------------------------------------------
// [P, static] LegoCityMechToggling (*0x1417EBFA8) binds ToggleNext / ToggleLast to LB / RB and calls its toggle
// 0x140783C70(this, ch, dir, 1) from 0x14078446A (LB, dir 0) and 0x14078449B (RB, dir 1); its picker 0x1400C9480
// (vtable +0x158) never ends for a character at slot >= 2 (the 04:00 hang). Both calls come here: slots 0 / 1 as stock;
// a guest's toggle - only with [fourp] guest_disguise = 1 - runs the stock code with the guest's slot byte at 0 for the
// call (player 1's outfit list), the guest's own category in player 1's current-disguise word (*0x1417EBE20 + 0x140),
// the after-change callback (*0x141C7D0D0: player 1's HUD portrait) held off; player 1's values are put back after.
// Without guest_disguise a guest's LB / RB do nothing.
static const uintptr_t SITE_TOGGLE_LB = 0x78446A, SITE_TOGGLE_RB = 0x78449B, FN_TOGGLE = 0x783C70;
static const uintptr_t RVA_DISGUISE_MGR = 0x17EBE20, RVA_TOGGLE_CB = 0x1C7D0D0;
static const uint8_t kToggle[16] = { 0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC };
static CallPatch s_toggleLb = { "4p toggle LB", SITE_TOGGLE_LB, FN_TOGGLE, nullptr, 0, false };
static CallPatch s_toggleRb = { "4p toggle RB", SITE_TOGGLE_RB, FN_TOGGLE, nullptr, 0, false };
static bool s_guestDisguise = false;
static volatile LONG s_toggleGuest = 0, s_toggleDropped = 0, s_toggleFaults = 0, s_togglePicked = 0;
static void __fastcall Hook_Toggle(void* self, uint8_t* ch, int dir, uint8_t flag)
{
    typedef void (__fastcall* ToggleFn)(void*, uint8_t*, int, uint8_t);
    ToggleFn fn = reinterpret_cast<ToggleFn>(g_base + FN_TOGGLE);
    const int slot = PtrOk(ch) ? static_cast<int8_t>(ch[CH_SLOT]) : -1;
    if (slot < kGuestSlot0) { fn(self, ch, dir, flag); return; }
    const int gi = slot - kGuestSlot0;
    Guest* G = (gi < kGuestCount && s_guests[gi].ch == ch) ? &s_guests[gi] : nullptr;
    uint8_t* mgr = *reinterpret_cast<uint8_t**>(g_base + RVA_DISGUISE_MGR);
    if (!s_guestDisguise || !G || !PtrOk(mgr) || !PtrOk(self)) { InterlockedIncrement(&s_toggleDropped); return; }
    int32_t* p1Cur = reinterpret_cast<int32_t*>(mgr + 0x140);
    int32_t* p1Tog = reinterpret_cast<int32_t*>(static_cast<uint8_t*>(self) + 0xE8);
    void** cb = reinterpret_cast<void**>(g_base + RVA_TOGGLE_CB);
    const int32_t keepCur = *p1Cur, keepTog = *p1Tog;
    void* keepCb = *cb;
    *p1Cur = G->disguise; *cb = nullptr; ch[CH_SLOT] = 0;
    __try { fn(self, ch, dir, flag); }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&s_toggleFaults); }
    if (G->ch == ch && wd::StillThere(G->watch)) ch[CH_SLOT] = static_cast<uint8_t>(slot);
    // the pick: [P] the swap's character-changed handler 0x1400492B0 moves it from the toggler's word into the manager's
    // current-category word and puts the toggler's word back to 8 - until cut 32 only the toggler's word was read, so
    // the guest's category never left 7 and LB / RB could only reach 6 and 0
    const int pick = fp4m::DisguisePick(G->disguise, *p1Tog, *p1Cur);
    if (pick >= 0) { if (pick != G->disguise) InterlockedIncrement(&s_togglePicked); G->disguise = pick; }
    *p1Cur = keepCur; *p1Tog = keepTog; *cb = keepCb;
    InterlockedIncrement(&s_toggleGuest);
}

// A guest's own orbit camera into a level view's camera copy (rows right, up, forward, eye at +0x00 .. +0x30): turned by
// the right stick of the pad its port holds (XInput, read here); started from the camera it replaces.
static void GuestCamWrite(Guest& G, int gi, uint8_t* lvCam)
{
    if (!G.ch || !PtrOk(lvCam)) return;
    float* m = reinterpret_cast<float*>(lvCam);
    if (!G.cam.init) { const float fwd[3] = { m[8], m[9], m[10] }; fp4m::OrbitFrom(G.cam, fwd); G.cam.at = GetTickCount64() / 1000.0; }
    const double now = GetTickCount64() / 1000.0;
    float sx = 0, sy = 0;
    const int slot = kGuestSlot0 + gi;
    const int dev = R<int>(reinterpret_cast<uint64_t>(A(RVA_PORTS)) + 0x0C * slot, -1);
    XINPUT_STATE xs;
    if (pad::g_getState && dev >= 0 && dev < 4 && pad::g_getState(static_cast<DWORD>(dev), &xs) == ERROR_SUCCESS)
    { sx = fp4m::StickAxis(xs.Gamepad.sThumbRX); sy = fp4m::StickAxis(xs.Gamepad.sThumbRY); }
    const float dt = static_cast<float>(now - G.cam.at);
    fp4m::OrbitStep(G.cam, sx, sy, dt);
    G.cam.at = now;
    const float t[3] = { R<float>(reinterpret_cast<uint64_t>(G.ch) + 0xA8, 0.f), R<float>(reinterpret_cast<uint64_t>(G.ch) + 0xAC, 0.f), R<float>(reinterpret_cast<uint64_t>(G.ch) + 0xB0, 0.f) };
    if (!IsFin(t[0]) || !IsFin(t[1]) || !IsFin(t[2])) return;
    if (s_camFollow) fp4m::OrbitFollow(G.cam, t, dt, sx != 0.0f || sy != 0.0f);      // cut 33: swings round behind a moving guest
    float rows[4][4];
    fp4m::OrbitMatrix(G.cam, t, rows);
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) m[4 * i + k] = rows[i][k];
    kbm::GuestCam(slot, m, t);                   // [kbm1] the camera cycle for players 3 / 4 (slot 2 / 3 = player index)
}

// ---- cut 32: the world round players 3 / 4 -------------------------------------------------------------------
// [P, Notes 77 / viewdist.h] the streaming manager wants cells only round its points of interest - the game's own are
// players 1 / 2 - so a guest that walks 30 - 60 u away from both stands on cells that are not loaded: no ground (it
// walks on at its last height, cannot jump: no ground contact [I]) and no colliders. With [fourp] guest_streaming = 1
// each guest that is a player is handed to viewdist.h's ring hook as one more point (not when it stands within
// fp4m::kPoiGap of a point already there). Without it ([fourp] guest_streaming = 0, or the ring hook not in) the leash
// holds a guest within [fourp] guest_leash_radius of the nearer of players 1 / 2 (the game's own teleport, at most 5 a
// second). Either way a guest farther than 25 u from both gets a log line (distance, on the ground or not).
static bool s_guestStream = false;           // [fourp] guest_streaming (default 1)
static int s_leashIni = -1;                  // [fourp] guest_leash: 1 on, 0 off, -1 = on only while guests are not streaming points
static float s_leashRadius = 28.0f;          // [fourp] guest_leash_radius (u; the stock full-detail radius settles at 30)
static const uintptr_t FN_ONGROUND4P = 0x66BD20, FN_TELEPORT4P = 0x6709F0;   // as wanted_busted.h: bool (ch); int refused (ch, {x, y, z, 1})
static int GuestPois(const float (*have)[3], int n, float (*pos)[3], int cap)
{
    if (!s_guestStream) return 0;
    float all[fp4m::kPoiMax][3]; int m = 0, w = 0;
    for (int i = 0; i < n && m < fp4m::kPoiMax; ++i, ++m) { all[m][0] = have[i][0]; all[m][1] = have[i][1]; all[m][2] = have[i][2]; }
    for (int gi = 0; gi < kGuestCount && w < cap; ++gi)
    {
        const Guest& G = s_guests[gi];
        if (G.step != fp4m::kGuestHuman || !G.ch || !wd::StillThere(G.watch)) continue;
        const uint64_t c = reinterpret_cast<uint64_t>(G.ch);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float g[3] = { R<float>(c + 0xA8, nan), R<float>(c + 0xAC, nan), R<float>(c + 0xB0, nan) };
        if (!IsFin(g[0]) || !IsFin(g[1]) || !IsFin(g[2]) || !fp4m::PoiWanted(all, m, g)) continue;
        for (int k = 0; k < 3; ++k) { pos[w][k] = g[k]; all[m][k] = g[k]; }
        ++w; ++m;
    }
    return w;
}
static int OnGround4p(uint8_t* ch)
{
    __try { return reinterpret_cast<bool (__fastcall*)(uint8_t*)>(A(FN_ONGROUND4P))(ch) ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static int Teleport4p(uint8_t* ch, const float* pos)
{
    __try { return reinterpret_cast<int (__fastcall*)(uint8_t*, const float*)>(A(FN_TELEPORT4P))(ch, pos); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static void GuestWorld(double now, int gi)
{
    Guest& G = s_guests[gi];
    if (G.step != fp4m::kGuestHuman || !G.ch || !wd::StillThere(G.watch)) return;
    const uint64_t c = reinterpret_cast<uint64_t>(G.ch);
    const float g[3] = { R<float>(c + 0xA8, 0.f), R<float>(c + 0xAC, 0.f), R<float>(c + 0xB0, 0.f) };
    if (!IsFin(g[0]) || !IsFin(g[1]) || !IsFin(g[2])) return;
    float best[3] = { 0, 0, 0 }, d2 = -1.0f;
    for (int i = 0; i < 2; ++i)
    {
        float p[3];
        if (!ap::PlayerPos(i, p)) continue;
        const float dx = p[0] - g[0], dz = p[2] - g[2], d = dx * dx + dz * dz;
        if (IsFin(d) && (d2 < 0 || d < d2)) { d2 = d; best[0] = p[0]; best[1] = p[1]; best[2] = p[2]; }
    }
    if (d2 < 0) return;
    const bool streaming = s_guestStream && vd::g_ringPatch.applied && !vd::s_poiFault;
    const bool leash = s_leashIni == 1 || (s_leashIni < 0 && !streaming);
    alignas(16) float out[4] = { 0, 0, 0, 1.0f };
    if (leash && now - G.leashAt >= 0.2 && fp4m::LeashPull(g, best, s_leashRadius, out))
    {
        G.leashAt = now;
        const int refused = Teleport4p(G.ch, out);
        if (++G.leashPulls <= 3 || (G.leashPulls % 50) == 0)
            Log(">>> 4p player %d: %.0f u from the nearer of players 1 / 2 - held at %.0f u (the world is only loaded round them; pull %d%s)\n", gi + 3,
                std::sqrt(d2), s_leashRadius, G.leashPulls, refused ? ", the game refused the move" : "");
    }
    if (d2 > 25.0f * 25.0f && G.farLines < 30 && now - G.farAt >= 2.0)
    {
        G.farAt = now; ++G.farLines;
        Log("4p   player %d: %.0f u from the nearer of players 1 / 2 at (%.1f, %.1f, %.1f) | on the ground: %d | streaming points %d (%d of them the mod's) | %s\n",
            gi + 3, std::sqrt(d2), g[0], g[1], g[2], OnGround4p(G.ch), R<int>(static_cast<uint64_t>(g_base) + vd::RVA_POI_COUNT, -1), vd::s_poiNow,
            streaming ? "a streaming point itself" : leash ? "on the leash" : "NOT a streaming point, no leash");
    }
}

// One guest, game thread (from the tick). Guest gi plays at party slot 2 + gi on port / framework pad 2 + gi.
static void GuestRun(double now, int gi, bool press)
{
    Guest& G = s_guests[gi];
    const int slot = kGuestSlot0 + gi, who = slot + 1;   // who: the player number shown in the log
    typedef void (__fastcall* SetSlotFn)(int, void*, int);
    typedef void (__fastcall* SetHumanFn)(void*, bool, bool);
    // a guest that went away by itself
    if (G.ch && !wd::StillThere(G.watch))
    {
        Log("!!! 4p player %d: the character is gone (removed by the game) at %.1f s\n", who, now);
        wd::Unwatch(&G.watch); G.ch = nullptr; G.step = fp4m::kGuestNone; G.ownInput = 0;
        InterlockedAnd(&s_inputFor, ~(1L << gi));
        // a respawn that made a new character for the slot: a human at g_players[slot] with this slot byte is adopted
        // (its pad link and the input fill carry on; the block / setup are the respawn's own)
        uint8_t* nc = reinterpret_cast<uint8_t*>(Q(reinterpret_cast<uint64_t>(A(RVA_PLAYERS)) + 8ull * slot));
        if (PtrOk(nc) && R<uint8_t>(reinterpret_cast<uint64_t>(nc) + CH_HUMAN) && R<int8_t>(reinterpret_cast<uint64_t>(nc) + CH_SLOT, -1) == slot &&
            wd::Watch(nc, &G.watch))
        {
            G.ch = nc; G.step = fp4m::kGuestHuman; G.cam.init = false;
            if (s_inputPatch.applied) InterlockedOr(&s_inputFor, 1L << gi);
            Log(">>> 4p player %d: a new character in slot %d (%p) - taken over as player %d\n", who, slot, nc, who);
        }
    }
    // a join / leave from the pad: the same steps as the key, one at a time (kCycleGap apart)
    if (press) { G.lastKey = now; s_autoWant[gi] = 0; }      // the key takes over from a pending join / leave
    if (s_autoWant[gi] && fp4m::AutoDone(s_autoWant[gi], G.step)) s_autoWant[gi] = 0;
    if (s_autoWant[gi] > 0 && now - s_autoAt[gi] > fp4m::kAutoTimeout)
    {
        Log("!!! 4p join: player %d not made within %.0f s (step: %s)\n", who, fp4m::kAutoTimeout, fp4m::GuestName(G.step));
        s_autoWant[gi] = 0;
    }
    if (!press && s_autoWant[gi] && fp4m::AutoPress(s_autoWant[gi], G.step) && now - G.lastKey >= fp4m::kCycleGap)
    {
        press = true; G.lastKey = now;
        Log("4p join: %s\n", s_autoWant[gi] > 0 ? (gi ? "next step for player 4" : "next step for player 3") :
                                                    (gi ? "player 4 back to an AI character (pad left)" : "player 3 back to an AI character (pad left)"));
    }
    if (press)
    {
        const fp4m::GuestStep to = fp4m::GuestNext(G.step);
        Log(">>> 4p player %d: %s -> %s at %.1f s\n", who, fp4m::GuestName(G.step), fp4m::GuestName(to), now);
        if (G.step == fp4m::kGuestHuman && to == fp4m::kGuestAi && G.ch)
        {
            InterlockedAnd(&s_inputFor, ~(1L << gi));
            {
                const uint64_t ctrl = Q(reinterpret_cast<uint64_t>(G.ch) + CH_CTRL);
                const uint64_t in = ctrl ? Q(ctrl + 0x18) : 0;
                if (PtrOk(reinterpret_cast<void*>(in)) && Q(in) == Q(ctrl + CTRL_PAD)) { *reinterpret_cast<uint64_t*>(in) = 0; *reinterpret_cast<uint8_t*>(in + 0x30) = 0; }
                if (ctrl && G.ownInput) { *reinterpret_cast<uint64_t*>(ctrl + 0x18) = G.ownInput; G.ownInput = 0; }
            }
            reinterpret_cast<SetHumanFn>(A(FN_SETHUMAN))(G.ch, false, false);
            reinterpret_cast<SetSlotFn>(A(FN_SETSLOT))(-1, G.ch, 0);
            if (s_heartsOn && G.aiMax > 0)
            {
                // the AI character's own max back; its hearts no more than that (a broken-apart one keeps its 0)
                typedef void (__fastcall* SetCharSetFn)(void*, int);
                typedef void (__fastcall* SetHpFn)(void*, int);
                reinterpret_cast<SetCharSetFn>(A(FN_SETCHARSET))(G.ch, G.aiMax);
                const int hp = R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_HP);
                if (hp > G.aiMax) reinterpret_cast<SetHpFn>(A(FN_SETHP))(G.ch, G.aiMax);
                Log("4p   player %d: hearts back to the AI character's %d (max %d)\n", who,
                    R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_HP), G.aiMax);
            }
            G.aiHp = G.aiMax = -1; G.hp = G.hpMax = 0; G.hpWas = -1;
            {
                typedef void* (__fastcall* AuxFn)(void*);
                uint8_t* aux = static_cast<uint8_t*>(reinterpret_cast<AuxFn>(A(FN_AUX))(G.ch));
                if (PtrOk(aux) && G.block && Q(reinterpret_cast<uint64_t>(aux) + AUX_BLOCK) == reinterpret_cast<uint64_t>(G.block))
                    *reinterpret_cast<uint8_t**>(aux + AUX_BLOCK) = nullptr;
            }
            G.step = fp4m::kGuestAi;
            Log("4p   player %d: back to an AI character (kept; A on a free pad or Ctrl+Alt+8 makes it a player again)\n", who);
            return;
        }
        if (to == fp4m::kGuestHuman && G.ch)
        {
            // the guest's pad must hold its port (or it gets a frozen pad): if no pad does, give the port to the first
            // connected XInput pad no enabled port holds, with the game's AssignPort; none -> refuse
            {
                const uint64_t t = reinterpret_cast<uint64_t>(A(RVA_PORTS));
                const uint64_t devs = Q(reinterpret_cast<uint64_t>(A(RVA_DEVS)));
                const uint32_t nd = R<uint32_t>(reinterpret_cast<uint64_t>(A(RVA_DEVCNT)));
                if (!(R<uint8_t>(t + 0x0C * slot + 4) && R<int>(t + 0x0C * slot, -1) >= 0))
                {
                    int dev = -1;
                    for (int d = 0; d < 4 && dev < 0; ++d)
                    {
                        if (!devs || static_cast<uint32_t>(d) >= nd || R<uint8_t>(devs + 0xA0ull * d + 0x70) != 1) continue;
                        bool owned = false;
                        for (int p = 0; p < 4; ++p) if (p != slot && R<uint8_t>(t + 0x0C * p + 4) && R<int>(t + 0x0C * p, -1) == d) owned = true;
                        if (!owned) dev = d;
                    }
                    if (dev < 0 || !s_joinCodeOk)
                    {
                        Log("!!! 4p player %d: no free controller - plug in another pad\n", who);
                        return;
                    }
                    typedef void(__fastcall* AssignFn)(int port, int device);
                    reinterpret_cast<AssignFn>(A(FN_ASSIGNPORT))(slot, dev);
                    Log(">>> 4p player %d: port %d given to XInput pad %d (it had none)\n", who, slot, dev);
                    PortLine("auto-join");
                }
            }
            reinterpret_cast<SetSlotFn>(A(FN_SETSLOT))(slot, G.ch, 0);
            reinterpret_cast<SetHumanFn>(A(FN_SETHUMAN))(G.ch, true, false);
            // the rest of the party spawner's setup (see FN_SLOTREC)
            typedef void (__fastcall* SlotRecFn)(void*, int);
            typedef int  (__fastcall* CharSetFn)(void*);
            typedef void (__fastcall* SetCharSetFn)(void*, int);
            typedef void* (__fastcall* AuxFn)(void*);
            reinterpret_cast<SlotRecFn>(A(FN_SLOTREC))(G.ch, slot);
            uint8_t* aux = static_cast<uint8_t*>(reinterpret_cast<AuxFn>(A(FN_AUX))(G.ch));
            if (PtrOk(aux) && !Q(reinterpret_cast<uint64_t>(aux) + AUX_BLOCK))
            {
                if (!G.block)
                {
                    typedef void* (__fastcall* HeapCtxFn)();
                    typedef void* (__fastcall* AllocOfFn)(void*);
                    typedef void* (__fastcall* AllocFn)(void*, uint64_t, uint32_t, uint32_t, const void*, uint16_t);
                    void* ctx = reinterpret_cast<HeapCtxFn>(A(FN_HEAPCTX))();
                    void* al = ctx ? reinterpret_cast<AllocOfFn>(A(FN_ALLOCOF))(ctx) : nullptr;
                    G.block = al ? static_cast<uint8_t*>(reinterpret_cast<AllocFn>(A(FN_ALLOC))(al, PLAYER_BLOCK, 0x10, 1, A(RVA_SRCPOS_LV), 0)) : nullptr;
                    if (G.block) std::memset(G.block, 0, PLAYER_BLOCK);
                }
                if (G.block) *reinterpret_cast<uint8_t**>(aux + AUX_BLOCK) = G.block;
            }
            if (s_heartsOn)
            {
                G.aiHp = R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_HP);
                G.aiMax = R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_MAXHP);
            }
            const int cs = reinterpret_cast<CharSetFn>(A(FN_CHARSET))(G.ch);
            reinterpret_cast<SetCharSetFn>(A(FN_SETCHARSET))(G.ch, cs);
            Log("4p   player %d: setup - record %llX, block %llX, max hearts %d\n", who,
                static_cast<unsigned long long>(PtrOk(aux) ? Q(reinterpret_cast<uint64_t>(aux) + 0x320) : 0),
                static_cast<unsigned long long>(PtrOk(aux) ? Q(reinterpret_cast<uint64_t>(aux) + AUX_BLOCK) : 0), cs);
            if (s_heartsOn && cs > 0)
            {
                typedef void (__fastcall* SetHpFn)(void*, int);
                reinterpret_cast<SetHpFn>(A(FN_SETHP))(G.ch, cs);   // a full set of hearts, as a player starts
                G.hpWas = -1; G.heartLines = 0;
                Log("4p   player %d: hearts %d / %d (it had %d / %d as an AI character)\n", who,
                    R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_HP), R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_MAXHP), G.aiHp, G.aiMax);
            }
            const uint64_t ctrl = Q(reinterpret_cast<uint64_t>(G.ch) + CH_CTRL), pad = ctrl ? Q(ctrl + CTRL_PAD) : 0;
            Log("4p   player %d: slot %d human %u g_players[%d] %s, controller pad %llX = framework pad %d\n", who,
                R<int8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_SLOT, -99), R<uint8_t>(reinterpret_cast<uint64_t>(G.ch) + CH_HUMAN), slot,
                Q(reinterpret_cast<uint64_t>(A(RVA_PLAYERS)) + 8ull * slot) == reinterpret_cast<uint64_t>(G.ch) ? "= this character" : "NOT this character",
                static_cast<unsigned long long>(pad), FwPadIndex(pad));
            PortLine("guest");
            G.step = fp4m::kGuestHuman;
            if (s_inputPatch.applied) InterlockedOr(&s_inputFor, 1L << gi);
            G.monAt = now; G.monLines = 0; G.inputFixes = 0;
            return;
        }
        G.step = to; G.since = now;
        if (to == fp4m::kGuestNone) return;
    }
    // a short input monitor while human (10 lines, 1 s apart)
    if (G.step == fp4m::kGuestHuman && G.ch && G.monLines < 10 && now - G.monAt >= 1.0)
    {
        G.monAt = now; ++G.monLines;
        const uint64_t g = reinterpret_cast<uint64_t>(G.ch);
        const uint64_t gc = Q(g + CH_CTRL), gb = gc ? Q(gc + 0x18) : 0;
        Log("4p   player %d input %d: fills %ld (last mode %ld, undone %ld) | slot %d human %u | pad %d object %llX held %08X | pos %.1f %.1f %.1f\n",
            who, G.monLines, static_cast<long>(s_inputCalls), static_cast<long>(s_inputMode), static_cast<long>(s_inputRestores),
            R<int8_t>(g + CH_SLOT, -99), R<uint8_t>(g + CH_HUMAN), FwPadIndex(gc ? Q(gc + CTRL_PAD) : 0),
            static_cast<unsigned long long>(gb), R<uint32_t>(gb + 0xC), R<float>(g + 0xA8), R<float>(g + 0xAC), R<float>(g + 0xB0));
    }
    // [P, cut 13 dump] a human's input object [ctrl+0x18] (what the character logic reads through 0x14066A300) holds its
    // source pad at +0x00 and a 1 at byte +0x30. [P, cut 18 trace] the copier fills array entry *0x141C7B250 + slot *
    // 0x88: the guest's controller is pointed at its slot's entry (its own kept for going back to AI), and that entry gets
    // the pad link - so the copier's buttons and the controller's stick land in the object the character reads.
    if (G.step == fp4m::kGuestHuman && G.ch)
    {
        const uint64_t ctrl = Q(reinterpret_cast<uint64_t>(G.ch) + CH_CTRL);
        const uint64_t arr = Q(reinterpret_cast<uint64_t>(A(0x1C7B250)));
        const uint64_t mine = arr ? arr + static_cast<uint64_t>(slot) * 0x88 : 0;
        if (ctrl && mine && Q(ctrl + 0x18) != mine)
        {
            if (!G.ownInput) G.ownInput = Q(ctrl + 0x18);
            *reinterpret_cast<uint64_t*>(ctrl + 0x18) = mine;
            if (++G.redirs <= 3 || (G.redirs % 600) == 0)
                Log("4p   player %d: controller input object %llX -> the slot-%d entry %llX\n", who, static_cast<unsigned long long>(G.ownInput),
                    slot, static_cast<unsigned long long>(mine));
        }
        const uint64_t in = ctrl ? Q(ctrl + 0x18) : 0, pad = ctrl ? Q(ctrl + CTRL_PAD) : 0;
        if (PtrOk(reinterpret_cast<void*>(in)) && PtrOk(reinterpret_cast<void*>(pad)) && (Q(in) != pad || R<uint8_t>(in + 0x30) != 1))
        {
            *reinterpret_cast<uint64_t*>(in) = pad;
            *reinterpret_cast<uint8_t*>(in + 0x30) = 1;
            if (++G.inputFixes <= 5 || (G.inputFixes % 600) == 0)
                Log("4p   player %d: input object %llX source pad set to %llX (time %d)\n", who, static_cast<unsigned long long>(in),
                    static_cast<unsigned long long>(pad), G.inputFixes);
        }
    }
    // hearts while a player: kept for the HUD row; losing one, breaking apart and coming back each get a log line
    if (G.step == fp4m::kGuestHuman && G.ch && s_heartsOn)
    {
        const uint64_t g = reinterpret_cast<uint64_t>(G.ch);
        const int hp = R<uint8_t>(g + CH_HP), mx = R<uint8_t>(g + CH_MAXHP);
        const fp4m::HeartEvent ev = fp4m::HeartStep(G.hpWas, hp);
        if (ev != fp4m::kHeartSame && G.heartLines < 200)
        {
            ++G.heartLines;
            if (ev == fp4m::kHeartBroke) { G.brokeAt = now; Log(">>> 4p player %d: broke apart (0 hearts of %d) at %.1f s\n", who, mx, now); }
            else if (ev == fp4m::kHeartBack) Log(">>> 4p player %d: back with %d / %d hearts at %.1f s (%.1f s after breaking apart) at (%.1f, %.1f, %.1f)\n", who, hp, mx,
                                                 now, now - G.brokeAt, R<float>(g + 0xA8), R<float>(g + 0xAC), R<float>(g + 0xB0));
            else Log("4p   player %d: hearts %d -> %d / %d at %.1f s\n", who, G.hpWas, hp, mx, now);
        }
        G.hpWas = hp; G.hp = hp; G.hpMax = mx;
    }
    else { G.hp = G.hpMax = 0; if (G.step != fp4m::kGuestHuman) G.hpWas = -1; }
    if (G.step != fp4m::kGuestSpawning) return;
    if (now - G.since > fp4m::kGuestSpawnTimeout) { Log("!!! 4p player %d: no spawn within %.0f s - given up\n", who, fp4m::kGuestSpawnTimeout); G.step = fp4m::kGuestNone; return; }
    uint8_t* p1 = wd::RawPlayer(0);
    float q[3];
    if (!PtrOk(p1) || !ap::PlayerPos(0, q)) return;
    if (G.cls < 0 && !GuestResolve(G, 0) && !GuestResolve(G, 1)) { Log("!!! 4p player %d: no character kind could be resolved\n", who); G.step = fp4m::kGuestNone; return; }
    void* lvl = wd::g_getLevel(p1 + 0x10);
    void* pm = lvl ? wd::g_getPM(lvl) : nullptr;
    if (!pm) return;
    alignas(16) float pos[4] = { q[0] + (gi ? -2.0f : 2.0f), q[1] + 0.1f, q[2], 1.0f };   // player 3 on one side of player 1, 4 on the other
    alignas(16) float dir[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    int st = -1;
    uint8_t* ch = reinterpret_cast<dn::SpawnFn>(g_base + dn::FN_SPAWN)(pm, lvl, G.cls, G.type, pos, dir, &st, true, false, wd::H(gi ? "lcudrive_guest4" : "lcudrive_guest"));
    if (st == dnm::kOk && PtrOk(ch))
    {
        if (!wd::Watch(ch, &G.watch)) { dn::Kill(ch); Log("!!! 4p player %d: spawned but no watch - removed\n", who); G.step = fp4m::kGuestNone; return; }
        G.ch = ch; G.step = fp4m::kGuestAi;
        Log(">>> 4p player %d: %s.%s spawned at (%.1f, %.1f, %.1f), ch=%p\n", who,
            fp4m::kGuestKinds[G.kind].cls, fp4m::kGuestKinds[G.kind].type, pos[0], pos[1], pos[2], ch);
        return;
    }
    if (!dnm::Retry(st))
    {
        Log("!!! 4p player %d: spawn refused (status %d) for %s.%s\n", who, st, fp4m::kGuestKinds[G.kind].cls, fp4m::kGuestKinds[G.kind].type);
        if (G.kind == 0 && GuestResolve(G, 1)) return;          // try the citizen next tick
        G.step = fp4m::kGuestNone;
    }
}

// [U] Which characters a stud on the ground tests for a touch was not found (Notes 75 section 45; the pool update
// 0x1409D92B0 calls the collect callback with the pickup only, and the credit 0x1409A9CC0 goes to the shared bank in
// free roam whoever touched it). While a guest plays, each change of the bank is logged with every human's position,
// so a play test where only player 3 walks over studs answers it. At most 120 lines a session.
static uint64_t s_studWas = ~0ull;
static int s_studLines = 0;
static void StudWatch(double now)
{
    if (s_studLines >= 120) return;
    bool guest = false;
    for (int g = 0; g < kGuestCount; ++g) if (s_guests[g].step == fp4m::kGuestHuman) guest = true;
    const uint64_t bank = Q(g_base + RVA_STUDBANK);
    const uint64_t studs = PtrOk(reinterpret_cast<void*>(bank)) ? R<uint64_t>(bank) : ~0ull;
    if (!guest || studs == ~0ull) { s_studWas = studs; return; }
    if (s_studWas != ~0ull && studs != s_studWas)
    {
        ++s_studLines;
        char where[256] = ""; size_t at = 0;
        for (int i = 0; i < 4; ++i)
        {
            const uint64_t ch = Q(reinterpret_cast<uint64_t>(A(RVA_PLAYERS)) + 8ull * i);
            if (!PtrOk(reinterpret_cast<void*>(ch)) || !R<uint8_t>(ch + CH_HUMAN)) continue;
            const int n = _snprintf_s(where + at, sizeof(where) - at, _TRUNCATE, " P%d (%.1f, %.1f, %.1f)", i + 1,
                                      R<float>(ch + 0xA8), R<float>(ch + 0xAC), R<float>(ch + 0xB0));
            if (n > 0) at += static_cast<size_t>(n);
        }
        Log("4p   studs: bank %llu -> %llu (%+lld) at %.1f s |%s\n", static_cast<unsigned long long>(s_studWas), static_cast<unsigned long long>(studs),
            static_cast<long long>(studs - s_studWas), now, where);
    }
    s_studWas = studs;
}

// The guests, game thread (from the tick): Ctrl+Alt+8 steps player 3 (the test key); pad joins drive both.
static void GuestTest(double now)
{
    if (!s_guestOn) return;
    StallBeat();
    Guest& g0 = s_guests[0];
    const bool key = GameFocused() && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) &&
                     (GetAsyncKeyState('8') & 0x8000);
    const bool press = key && !g0.keyWas && now - g0.lastKey >= fp4m::kCycleGap;
    g0.keyWas = key;
    for (int gi = 0; gi < kGuestCount; ++gi) { GuestRun(now, gi, gi == 0 && press); GuestWorld(now, gi); }
    static LONG s_togWas = 0, s_dropWas = 0, s_faultWas = 0, s_gstartWas = 0; static int s_togLogs = 0;
    if ((s_toggleGuest != s_togWas || s_toggleDropped != s_dropWas || s_toggleFaults != s_faultWas || s_guestStarts != s_gstartWas) && s_togLogs < 40)
    {
        s_gstartWas = s_guestStarts;
        s_togWas = s_toggleGuest; s_dropWas = s_toggleDropped; s_faultWas = s_toggleFaults; ++s_togLogs;
        Log("4p   guests: disguise toggles %ld run (%ld changed the category), %ld dropped, %ld faulted | categories %d / %d | START presses passed on %ld\n", static_cast<long>(s_togWas),
            static_cast<long>(s_togglePicked), static_cast<long>(s_dropWas), static_cast<long>(s_faultWas), s_guests[0].disguise, s_guests[1].disguise, static_cast<long>(s_guestStarts));
    }
    static LONG s_strippedWas = 0; static int s_stripLogs = 0;
    const LONG st = s_p3Stripped;
    if (st != s_strippedWas && s_stripLogs < 10)
    {
        s_strippedWas = st; ++s_stripLogs;
        Log("4p   guests: LB / RB / L3 / R3 taken out (%ld fills so far) - disguise switch and wheel are players 1 / 2 only\n", static_cast<long>(st));
    }
    StudWatch(now);
}

static void Init(bool probe, int ports, bool join3, bool splitTest, bool viewTest, bool pipTest, bool game2Test, bool guestTest)
{
    g_probe = probe;
    s_pc.want = fp4m::ClampPorts(ports);
    s_codeOk = std::memcmp(A(SITE_PC_READ), kPcRead, sizeof(kPcRead)) == 0 &&
               std::memcmp(A(SITE_PC_RANGE), kPcRange, sizeof(kPcRange)) == 0 &&
               std::memcmp(A(SITE_PC_SET), kPcSet, sizeof(kPcSet)) == 0;
    s_pc.code = s_codeOk;
    s_segCodeOk = std::memcmp(A(FN_SEGMGR), kSegMgr, sizeof(kSegMgr)) == 0;
    s_joinCodeOk = std::memcmp(A(FN_ASSIGNPORT), kAssign, sizeof(kAssign)) == 0 &&
                   std::memcmp(A(FN_ENABLEPORT), kEnable, sizeof(kEnable)) == 0;
    s_join.on = join3 && s_pc.want == 4 && s_codeOk && s_joinCodeOk;
    s_splitCodeOk = std::memcmp(A(FN_SETSTATE), kSetState, sizeof(kSetState)) == 0 && s_segCodeOk;
    s_split.on = splitTest && s_splitCodeOk;
    s_viewCodeOk = s_segCodeOk && std::memcmp(A(FN_LV_CTOR), kLvCtor, sizeof(kLvCtor)) == 0 &&
                   std::memcmp(A(FN_ALLOC), kAlloc, sizeof(kAlloc)) == 0 && std::memcmp(A(FN_ALLOCOF), kAllocOf, sizeof(kAllocOf)) == 0 &&
                   std::memcmp(A(FN_HEAPCTX), kHeapCtx, sizeof(kHeapCtx)) == 0 && std::memcmp(A(FN_CAMCOPY4P), kCamCopy, sizeof(kCamCopy)) == 0;
    s_view.on = viewTest && s_viewCodeOk;
    s_pip.n = fp4m::kPipModes;
    s_g2.n = fp4m::kG2Modes;
    s_guestOn = guestTest && std::memcmp(A(FN_SETSLOT), kSetSlot, sizeof(kSetSlot)) == 0 &&
                 std::memcmp(A(FN_SETHUMAN), kSetHuman, sizeof(kSetHuman)) == 0 &&
                 std::memcmp(A(FN_SLOTREC), kSlotRec, sizeof(kSlotRec)) == 0 && std::memcmp(A(FN_CHARSET), kCharSet, sizeof(kCharSet)) == 0 &&
                 std::memcmp(A(FN_SETCHARSET), kSetCharSet, sizeof(kSetCharSet)) == 0 && std::memcmp(A(FN_AUX), kAux, sizeof(kAux)) == 0 &&
                 s_viewCodeOk;   // the engine allocator's bytes are checked there
    if (s_guestOn && !s_slotBoundPatched)
    {
        uint8_t* site = A(SITE_SLOTBOUND);
        DWORD old = 0;
        if (std::memcmp(site, kSlotBoundStock, 3) == 0 && VirtualProtect(site, 3, PAGE_EXECUTE_READWRITE, &old))
        {
            std::memcpy(site, kSlotBoundPatched, 3);
            VirtualProtect(site, 3, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 3);
            s_slotBoundPatched = true;
            Log("4p guest guard: slot bound at 0x1400D0219 = 1 (slot 2 reads no player-2 array)\n");
            s_slotClampDone = ApplySlotClamps();
            if (std::memcmp(A(FN_INPUTSLOT), kInputSlot, sizeof(kInputSlot)) == 0)
            {
                s_inputPatch.replacement = reinterpret_cast<void*>(&Hook_InputSlot);
                ApplyPatch(g_base, s_inputPatch);
            }
            Log("4p guest guard: player-3 input fill %s\n", s_inputPatch.applied ? "in (0x1407D2A65)" : "NOT in - the call is not the stock one");
            if (std::memcmp(A(FN_TOGGLE), kToggle, sizeof(kToggle)) == 0)
            {
                s_toggleLb.replacement = reinterpret_cast<void*>(&Hook_Toggle);
                s_toggleRb.replacement = reinterpret_cast<void*>(&Hook_Toggle);
                ApplyPatch(g_base, s_toggleLb); ApplyPatch(g_base, s_toggleRb);
            }
            Log("4p guest guard: LB / RB toggle %s\n", s_toggleLb.applied && s_toggleRb.applied ? "in (0x14078446A / 0x14078449B: guests never reach the stock picker)" :
                "NOT in - the toggle is not the stock code");
            if (FourpIni("guest_guards", 1) != 0) ApplyGuestGuards();
            else Log("4p guest guards: off ([fourp] guest_guards = 0)\n");
            Log("4p guest guard: %d of 3 HUD slot reads clamped (slot 2 -> player 1's HUD)\n", s_slotClampDone);
        }
        else if (std::memcmp(site, kSlotBoundPatched, 3) == 0) s_slotBoundPatched = true;
        else { s_guestOn = false; Log("!!! 4p guest guard: the bound at 0x1400D0219 is not the stock code - guest test OFF\n"); }
    }
    if (s_guestOn)
    {
        const bool allow = FourpIni("guest_shoulders", 0) != 0;
        const auto W = [](uintptr_t rva) { return *reinterpret_cast<const uint32_t*>(g_base + rva); };
        s_p3Strip = fp4m::ShoulderMask(W(RVA_MASK_LB), W(RVA_MASK_RB), W(RVA_MASK_L3), W(RVA_MASK_R3), allow);
        // disguise switching for guests: LB / RB go through (the toggle hook runs them safely); the stick clicks stay out
        s_p3Menu = (W(RVA_MASK_START) == 0x20u && W(RVA_MASK_BACK) == 0x10u) ? 0x30u : 0u;
        s_guestPause = FourpIni("guest_pause", 1) != 0 && s_p3Menu != 0;
        Log("4p guest guard: START / BACK of players 3 / 4 %s; START %s\n", s_p3Menu ? "taken out" : "NOT taken out (mask words not stock)",
            s_guestPause ? "pauses as player 1's START ([fourp] guest_pause)" : "does nothing");
        s_guestDisguise = FourpIni("guest_disguise", 0) != 0 && s_toggleLb.applied && s_toggleRb.applied;
        if (s_guestDisguise && s_p3Strip) s_p3Strip &= ~(W(RVA_MASK_LB) | W(RVA_MASK_RB));
        Log("4p guest disguise switching: %s\n", s_guestDisguise ? "on (LB / RB: the stock toggle with player 1's outfit list; [fourp] guest_disguise)" :
            "off ([fourp] guest_disguise = 1 turns it on; LB / RB of players 3 / 4 do nothing)");
        Log("4p guest guard: players 3 / 4 LB / RB / L3 / R3 %s\n", s_p3Strip ? "taken out (disguise switch and wheel are players 1 / 2 only; [fourp] guest_shoulders = 1 lets them through)" :
            allow ? "let through ([fourp] guest_shoulders = 1)" : "NOT taken out - the button mask words are not the stock ones");
        const bool heartCode = std::memcmp(A(FN_GETHP), kGetHp, sizeof(kGetHp)) == 0 && std::memcmp(A(FN_GETMAXHP), kGetMaxHp, sizeof(kGetMaxHp)) == 0 &&
                               std::memcmp(A(FN_SETHP), kSetHp, sizeof(kSetHp)) == 0;
        s_heartsOn = FourpIni("guest_hearts", 1) != 0 && heartCode;
        Log("4p guest hearts: %s\n", s_heartsOn ? "on (players 3 / 4 start with a full set of hearts; the overlay row shows them; [fourp] guest_hearts)" :
            heartCode ? "off ([fourp] guest_hearts = 0: guests keep the AI character's hit points)" : "OFF - the hit-point functions are not the stock code");
        s_layoutOn = FourpIni("layout3", 0) != 0;
        s_guestCam = FourpIni("guest_camera", 1) != 0;
        s_route = FourpIni("layout_route", 1) != 0 ? 1 : 0;
        s_p3Size = fp4m::InsetSize(static_cast<float>(FourpIni("p3_size", 40)) / 100.0f);
        s_layoutKind = FourpIni("layout3_mode", 1) != 0 ? 1 : 0;
        s_restage = FourpIni("p2_restage", 1) != 0;
        s_camFollow = FourpIni("guest_cam_follow", 1) != 0;
        if (s_layoutKind == 1) s_p3Size = 0.5f;                       // the quarter
        s_traceOn = FourpIni("frame_trace", 1) != 0;
        s_guestStream = FourpIni("guest_streaming", 1) != 0;
        s_leashIni = FourpIni("guest_leash", -1);
        { const int r = FourpIni("guest_leash_radius", 28); s_leashRadius = static_cast<float>(r < 10 ? 10 : r > 200 ? 200 : r); }
        vd::g_poi = s_guestStream ? &GuestPois : nullptr;
        Log("4p guests' world: %s; leash %s (radius %.0f u)\n",
            s_guestStream ? "players 3 / 4 are streaming points of their own (the world loads round them; [fourp] guest_streaming = 0 turns it off)" :
                            "players 3 / 4 are NOT streaming points ([fourp] guest_streaming = 0)",
            s_leashIni == 1 ? "on ([fourp] guest_leash = 1)" : s_leashIni == 0 ? "off ([fourp] guest_leash = 0)" : "only if they are not streaming points", s_leashRadius);
        if (s_layoutOn) Log("4p layout3 route: %s; frame trace %s\n", s_route != 1 ? "the default-target route of cut 24 ([fourp] layout_route = 0)" :
            s_layoutKind == 1 ? "left1_right2 - player 1 left, player 2 top-right, player 3 bottom-right, through the shared split target ([fourp] layout3_mode = 1, p2_restage)" :
            "player 3 as a bottom-right inset through the shared split target ([fourp] layout3_mode = 0, p3_size)",
            s_traceOn ? "on (20 lines after a join; [fourp] frame_trace = 0)" : "off");
        if (s_layoutOn) Log("4p layout3: on (player 3 joining switches to the three-player layout; needs split_test / view_test / game2_test = 1)\n");
        s_stallOn = FourpIni("stall_watch", 1) != 0 && reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)) == g_base;
        Log("4p stall watch: %s\n", s_stallOn ? "on (a game thread quiet 2.5 s while a guest plays logs its call stack; [fourp] stall_watch = 0 turns it off)" : "off");
    }
    if (guestTest)
        Log("4p guest test: %s\n", s_guestOn ? "on (players 3 and 4: START / A on a free pad joins, BACK held 2 s leaves; Ctrl+Alt+8 steps player 3)" : "OFF - not the code this was written for");
    if (pipTest || game2Test)
    {
        const bool quadOk = std::memcmp(A(FN_QUAD), kQuad, sizeof(kQuad)) == 0;
        s_pipPatch.replacement = reinterpret_cast<void*>(&Hook_Divider);
        const bool hooked = quadOk && s_segCodeOk && (s_pipPatch.applied || ApplyPatch(g_base, s_pipPatch));
        s_pip.on = pipTest && hooked;
        const bool g2Code = std::memcmp(A(FN_SETRV), kSetRv, sizeof(kSetRv)) == 0 && std::memcmp(A(FN_SETSTAGE), kSetStage, sizeof(kSetStage)) == 0 &&
                            std::memcmp(A(FN_SETTARGET), kSetTarget, sizeof(kSetTarget)) == 0 && std::memcmp(A(FN_RV_CTOR), kRvCtor, sizeof(kRvCtor)) == 0;
        s_g2.on = game2Test && hooked && g2Code && s_viewCodeOk;
        if (pipTest)
            Log("4p pip test: %s\n", s_pip.on ? "on (Ctrl+Alt+6 or D-pad Down on the third pad: off -> P1 picture -> P2 picture, bottom-right)" :
                quadOk ? "OFF - the divider call is not what it should be" : "OFF - not the code this was written for");
        if (game2Test)
            Log("4p game2 test: %s\n", s_g2.on ? "on (Ctrl+Alt+7 or D-pad Left on the third pad: a third render view, 3 modes, then off)" :
                !hooked ? "OFF - the divider hook is not in" : "OFF - not the code this was written for");
    }
    if (viewTest)
        Log("4p view test: %s\n", s_view.on ? "on (Ctrl+Alt+5 or D-pad Right on the third pad: off -> 3 rect modes for player 2's view)" :
            "OFF - not the code this was written for");
    InitOwn();                                    // cut 31: needs layout3 (guest section), view_test and game2_test
    if (splitTest)
        Log("4p split test: %s\n", s_split.on ? "on (Ctrl+Alt+4 or D-pad Up on the third pad: coop -> horizontal -> vertical -> coop)" :
            "OFF - not the code this was written for");
    if (join3)
        Log("4p join test: %s\n", s_join.on ? "on (START or A on a free pad = player 3: port 2, and with guest_test the character; BACK held 2 s = leave)" :
            s_pc.want != 4 ? "OFF - needs ports = 4" : "OFF - not the code this was written for");
    Log("4p probe: %s; ports = %d (%s); port-count code %s, split getter %s\n", probe ? "on" : "off", s_pc.want,
        s_pc.want == 4 ? "test: the claim loop serves 4 ports" : "stock", s_codeOk ? "as expected" : "FOREIGN",
        s_segCodeOk ? "as expected" : "FOREIGN (no split dumps)");
}

static void TickBody(double now)
{
    Ports(now);
    Join(now);
    uint8_t* seg = nullptr;
    uint8_t* mgr = (g_probe || s_split.on || s_view.on || s_g2.on) ? SplitMgr(&seg) : nullptr;
    // the pad in port 2 doubles as a test remote only while it is no player's pad (player 3 plays with its D-pad)
    const WORD pad3 = (s_split.on || s_view.on || s_pip.on || s_g2.on) && !(s_inputFor & 1) ? Pad3Buttons() : 0;
    Layout3(now, mgr);
    Split(now, mgr, pad3);
    ViewTest(now, mgr, pad3);
    PipTest(now, pad3);
    Game2Test(now, mgr, pad3);
    QuadPieces(now, mgr);
    OwnTick(now, mgr);
    GuestTest(now);
    if (!g_probe) return;
    fp4m::Sig s; Build(s, mgr);
    const char* why = "";
    const fp4m::Action a = s_w.Step(s, now, &why);
    if (a == fp4m::kDump) Dump(s, seg, mgr, why, now);
    else if (a == fp4m::kBeat)
    {
        char m1[64], m3[64]; fp4m::Mask(s.slots, fp4m::kSlots, m1); fp4m::Mask(s.viewsOn, fp4m::kViews, m3);
        Log("4p beat%s at %.1f s: count=%d slots=%s views on=%s extra=%d dyn=%d ports=%d dev=%d/%d/%d/%d en=%X owner=%d/%d/%d/%d\n",
            std::strcmp(why, "cap") == 0 ? " (dump cap reached: no more dumps this session)" : "", now, s.count, m1, m3,
            s.extra, s.dyn, s.portCount, s.dev[0], s.dev[1], s.dev[2], s.dev[3], s.en, s.owner[0], s.owner[1], s.owner[2], s.owner[3]);
    }
}

static volatile LONG s_inTick = 0;
static void Tick(double now)
{
    if (g_fault || !g_base || (!g_probe && s_pc.want != 4 && !s_join.on && !s_split.on && !s_view.on && !s_pip.on && !s_g2.on && !s_guestOn)) return;
    // one at a time: the same key press was acted on twice in one frame (77.765 s, 147.891 s) - two callers at once
    if (InterlockedExchange(&s_inTick, 1)) return;
    __try { TickBody(now); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_fault = true;
        Log("!!! 4p probe: exception - the probe is off for this session\n");
    }
    InterlockedExchange(&s_inTick, 0);
}

} // namespace fp4
