// =============================================================================================
//  poolsound.h - [poolsound1] the Backrooms' pool rooms sound like a big tiled indoor pool (Notes 114):
//    * the game's OWN reverb (NuSoundEffectReverbXAudio, XAudio2 2.7 reverb + XAPOFX echo on a wet submix) is
//      switched on with a long, bright pool-hall preset while a player is in a pool room, cross-faded over ~1 s;
//    * walking in the pool water plays the game's own water footsteps (footstep_water = "FS_WaterGrp") in place of
//      the dry ones, and landing in / jumping out of the water the game's own splash ("Splash_in" / a water step).
//  Needs (before it): Log, g_base, PtrOk, At, IsFin, hooks.h (CallPatch, ApplyPatch, RemovePatch), backrooms.h
//  (br::g_state / g_data / g_tableOk / Inside / Player and the character offsets). Pure logic: poolsound_model.h;
//  the water: poolsound_table.h (generated from the br5 design by tools\pool_water.py).
//
//  Reverb [P bytes, Notes 114 section 2]: SoundEffectsManager::Process (0x14057F430, vt slot 13, phase 0x2D) asks
//  0x14057F290(mgr, 0x3F, &out) at 0x14057F4AE for the reverb area the listener is in; found: 0x140580670(area)
//  (= area + 0xB4 when bit 0 of area + 0xA9) gives nine floats, copied to mgr + 0xF8, then reverb->SetParams (vt 12,
//  0x140424120) and reverb->Enable (vt 2); none: reverb->Disable (vt 3). Paused (ctx + 0x1C): Disable before the
//  search. poolsound1 retargets the search's call: while it owns the reverb it answers with its own area (s_fake:
//  the bit set, its nine floats at + 0xB4), so the game itself loads and enables the pool preset - the same code
//  path, the same operation set, no extra enable / disable. The paused branch never reaches the search: menus are dry.
//  A vtable hook on the reverb's SetParams (slot 12) then re-sends the parameter block with four touches
//  (psm::Touch: bright tail, late gain, onset, diffusion) in the same operation set (*0x141C28228; NuSound commits
//  it with IXAudio2::CommitChanges and takes the next, 0x14041D08D..0x14041D0A5).
//  The mod's radio / plane sound have their own XAudio2 engines: never touched.
//  Footsteps [P]: the anim footstep trigger calls 0x1407A4E20(ch, vol) at ONE site 0x14080C761; it picks the sound
//  type (footstep_water when the character is wading: ref 0x1411962A8) and plays it with 0x14066C320 ->
//  0x140797E60(_, id, pos, attach, vol, pitch, 0, 0) -> PlaySnd 0x1407A5E30. The call site is retargeted: a player
//  standing in a water rect gets the water type's id played at his feet through 0x140797E60 (the game's footstep
//  path), everybody else the game's own call.
//  Cost: dry - two compares in the footstep hook, one call per frame in the search hook, the per-frame Tick does a
//  few loads unless a player is in the Backrooms (then: two module lookups and a handful of rect tests). No
//  allocation, no thread, no file.
// =============================================================================================
#pragma once
#include "poolsound_model.h"
#include "poolsound_table.h"

namespace psd {

static const uintptr_t SITE_FIND = 0x57F4AE, FN_FIND = 0x57F290, FN_AREAPARAMS = 0x580670;
static const uintptr_t SITE_STEP = 0x80C761, FN_STEP = 0x7A4E20;
static const uintptr_t RVA_REVERB = 0x1C4E7E8;                 // NuSoundEffectReverbXAudio* (SoundEffectsManager init 0x14057F3FA)
static const uintptr_t RVA_REVERB_VT = 0xCBD8D8, FN_SETPARAMS = 0x424120;
static const int       VT_SETPARAMS = 12;
static const uintptr_t RVA_OPSET = 0x1C28228;                  // the NuSound operation set of this frame
static const uintptr_t RV_RAW = 0x80, RV_WETVOICE = 0xC0;      // the reverb's parameter block / its wet submix voice
static const int       VOICE_SETFXPARAMS = 6;                  // IXAudio2Voice (2.7) SetEffectParameters
static const uintptr_t FN_SFX_ID = 0x7A4370, RVA_LEGOSFX = 0x17EBC08;
static const uintptr_t REF_FS_WATER = 0x11962A8, REF_SPLASH_IN = 0x1196488;   // footstep_water, splash_shallow_in
static const uintptr_t FN_PLAY = 0x797E60;
static const uintptr_t AREA_FLAGS = 0xA9, AREA_PARAMS = 0xB4;

// The code the offsets above were read from, checked before anything is patched [P].
static const struct { uintptr_t rva; uint8_t n; uint8_t b[24]; } kSig[] = {   // [poolsound2] n <= 24 (SigOk checks)
    { 0x57F4A1, 18, { 0x4C, 0x8D, 0x44, 0x24, 0x44, 0xBA, 0x3F, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCD, 0xE8, 0xDD, 0xFD, 0xFF, 0xFF } },   // lea r8,[rsp+44]; mov edx,3F; mov rcx,rbp; call 0x57F290
    { 0x57F4B3, 13, { 0x48, 0x85, 0xC0, 0x74, 0x64, 0x48, 0x8B, 0xC8, 0xE8, 0xB0, 0x11, 0x00, 0x00 } },                               // test rax,rax; je; mov rcx,rax; call 0x580670
    { 0x580670, 17, { 0xF6, 0x81, 0xA9, 0x00, 0x00, 0x00, 0x01, 0x74, 0x08, 0x48, 0x8D, 0x81, 0xB4, 0x00, 0x00, 0x00, 0xC3 } },        // area + 0xB4 when bit 0 of + 0xA9
    { 0x57F500, 13, { 0x48, 0x8B, 0x0D, 0xE1, 0xF2, 0x6C, 0x01, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x60 } },                               // reverb = *0x141C4E7E8; call [vt + 0x60]
    { 0x4241D8, 10, { 0xC7, 0x81, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0xC1 } },                                                  // SetParams: RoomFilterHF (+0x9C) = -20
    { 0x42426A, 23, { 0x48, 0x8B, 0x8F, 0xC0, 0x00, 0x00, 0x00, 0x33, 0xD2, 0x4C, 0x8D, 0x87, 0x80, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x20, 0x44, 0x8D, 0x4A } },   // voice +0xC0, effect 0, block +0x80, opset, size 0x34 [poolsound2: all 23 bytes]
    { 0x7A51BE, 7,  { 0x0F, 0xB7, 0x05, 0xE3, 0x10, 0x9F, 0x00 } },                                                                   // footstep: movzx eax, [0x1411962A8] (water)
    { 0x98B372, 7,  { 0x66, 0x89, 0x0D, 0x0F, 0xB1, 0x80, 0x00 } },                                                                   // init: [0x141196488] = splash_shallow_in
    { 0x7A4370, 11, { 0x48, 0x83, 0xEC, 0x28, 0x0F, 0xB7, 0x02, 0x41, 0x83, 0xC9, 0xFF } },                                           // the SFX type -> id lookup
    { 0x797E60, 15, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x60 } },                   // play at a point (character sounds)
};

typedef void*  (__fastcall* FindFn)(void* mgr, int mask, void* out);
typedef void   (__fastcall* StepFn)(uint8_t* ch, float vol);
typedef void   (__fastcall* SetParamsFn)(void* rv, const float* p);
typedef short  (__fastcall* SfxIdFn)(void* legoSfx, const void* ref);
typedef bool   (__fastcall* PlayFn)(void* unused, uint16_t id, const float* pos3, void* attach, float vol, float pitch, uint8_t a7, int a8);
typedef long   (__stdcall* SetFxParamsFn)(void* voice, uint32_t effect, const void* params, uint32_t bytes, uint32_t opset);

static CallPatch g_findPatch = { "pool reverb", SITE_FIND, FN_FIND, nullptr, 0, false };
static CallPatch g_stepPatch = { "pool steps", SITE_STEP, FN_STEP, nullptr, 0, false };
static FindFn      s_findOrig = nullptr;
static StepFn      s_stepOrig = nullptr;
static SetParamsFn s_setOrig = nullptr;
static uintptr_t*  s_vtSlot = nullptr;
static bool        s_sigOk = false, s_vtOn = false;
static volatile LONG s_fault = 0;
static const char* volatile s_stage = "";

static psm::Cfg s_cfg[2] = { psm::Defaults(), psm::Defaults() };
static volatile LONG s_cfgIdx = 0;
static const psm::Cfg& Cfg() { return s_cfg[s_cfgIdx]; }

// the reverb side (Process runs on the game thread, as Tick)
alignas(16) static uint8_t s_fake[0x100] = {};   // our "reverb area": + 0xA9 bit 0, the nine floats at + 0xB4
static volatile LONG s_want = 0;                  // Tick: 1 = a pool room (psm::Wanted)
static double s_tickAt = -1.0, s_findAt = -1.0;
static float  s_mix = 0.0f;                       // the cross-fade 0..1 (Hook_Find)
static bool   s_post = false;                     // the next SetParams carries our block: touch it
static bool   s_owning = false, s_saidNoReverb = false, s_saidBad = false;
static unsigned long s_ownFrames = 0, s_touches = 0;

// the water side
static int    s_first[brm::kMaxMods] = {}, s_count[brm::kMaxMods] = {};
static bool   s_pool[brm::kMaxMods] = {};
static bool   s_mapped = false, s_waterOk = false;
static uint8_t* s_ch[2] = { nullptr, nullptr };
static bool   s_wet[2] = { false, false };
static psm::Track s_tr[2] = { psm::NewTrack(), psm::NewTrack() };
static unsigned long s_steps = 0, s_splashes = 0;
static bool   s_saidStep = false, s_saidId = false, s_saidPool[2] = { false, false };
static LARGE_INTEGER s_qpf = {};

static double NowS()
{
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return s_qpf.QuadPart ? static_cast<double>(t.QuadPart) / static_cast<double>(s_qpf.QuadPart) : GetTickCount() / 1000.0;
}

static void Fault(const char* where)
{
    if (InterlockedExchange(&s_fault, 1) == 0)
        Log("!!! poolsound: exception in %s (%s) - pool sound off for this session; the game's own sound is untouched\n", where, s_stage);
}

static void LoadIni(const char* path)
{
    const LONG next = 1 - s_cfgIdx;
    s_cfg[next] = psm::Load(path);
    InterlockedExchange(&s_cfgIdx, next);
}

// ------------------------------------------------------------------------------------------------ the reverb
// SoundEffectsManager::Process's area search. The game's answer is always fetched (whatever bookkeeping the search
// does stays the game's); while poolsound owns the reverb the caller gets s_fake instead.
static void* __fastcall Hook_Find(void* mgr, int mask, void* out)
{
    void* r = s_findOrig(mgr, mask, out);
    s_post = false;
    if (s_fault) return r;
    __try
    {
        s_stage = "the area search";
        const psm::Cfg& c = Cfg();
        const double now = NowS();
        double dt = s_findAt < 0.0 ? 0.0 : now - s_findAt;
        s_findAt = now;
        if (dt > 0.1) dt = 0.1;                                           // a pause or a load: no jump in the fade
        const bool fresh = s_tickAt >= 0.0 && now - s_tickAt < 0.3;      // Tick ran lately (the world is updating)
        const float target = (c.enable && c.reverb && fresh && s_want) ? 1.0f : 0.0f;
        s_mix = psm::Approach(s_mix, target, static_cast<float>(dt), c.fade);
        const bool own = s_mix > 0.0f;
        if (own != s_owning)
        {
            s_owning = own;
            if (c.log) Log("poolsound: the pool reverb %s (the game's own reverb area %s)\n", own ? "fades in" : "is off again - the game's own areas rule",
                           r ? "was found too" : "none here");
        }
        if (!own) return r;
        void* rv = *reinterpret_cast<void**>(g_base + RVA_REVERB);
        if (!PtrOk(rv)) { if (!s_saidNoReverb) { s_saidNoReverb = true; Log("poolsound: the game has no reverb effect (no sound device effects) - nothing to switch on\n"); } return r; }
        float p[9];
        psm::Block(c, s_mix, p);
        std::memcpy(s_fake + AREA_PARAMS, p, sizeof(p));
        s_fake[AREA_FLAGS] |= 1;
        s_post = s_vtOn;
        ++s_ownFrames;
        return s_fake;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { Fault("the area search hook"); }
    return r;
}

// The reverb's SetParams (vtable slot 12): the game's own first; when the block is ours, four touches and the block
// sent again to the wet voice in the same operation set.
static void __fastcall Hook_SetParams(void* rv, const float* p)
{
    s_setOrig(rv, p);
    if (!s_post || s_fault) return;
    s_post = false;
    __try
    {
        s_stage = "the reverb touches";
        uint8_t* raw = static_cast<uint8_t*>(rv) + RV_RAW;
        uint8_t keep[psm::R_SIZE];
        std::memcpy(keep, raw, psm::R_SIZE);
        psm::Touch(Cfg(), raw);
        if (!psm::ValidReverb(raw))
        {
            std::memcpy(raw, keep, psm::R_SIZE);
            if (!s_saidBad) { s_saidBad = true; Log("poolsound: the reverb block is outside XAudio2's limits after the touches - sent as the game made it (logged once)\n"); }
            return;
        }
        void* voice = *reinterpret_cast<void**>(static_cast<uint8_t*>(rv) + RV_WETVOICE);
        if (!PtrOk(voice)) return;
        void** vt = *reinterpret_cast<void***>(voice);
        if (!PtrOk(vt) || !PtrOk(vt[VOICE_SETFXPARAMS])) return;
        const uint32_t opset = *reinterpret_cast<volatile uint32_t*>(g_base + RVA_OPSET);
        reinterpret_cast<SetFxParamsFn>(vt[VOICE_SETFXPARAMS])(voice, 0, raw, psm::R_SIZE, opset);
        ++s_touches;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { Fault("the reverb touch hook"); }
}

// ------------------------------------------------------------------------------------------------ the water
static int SfxId(uintptr_t ref)
{
    void* sfx = *reinterpret_cast<void**>(g_base + RVA_LEGOSFX);
    if (!PtrOk(sfx)) return -1;
    return reinterpret_cast<SfxIdFn>(g_base + FN_SFX_ID)(sfx, reinterpret_cast<const void*>(g_base + ref));
}

static bool PlayAt(uintptr_t ref, const float pos[3], float vol, float pitch)
{
    const int id = SfxId(ref);
    if (!s_saidId) { s_saidId = true; Log("poolsound: sound ids - water step %d, splash %d (-1 = not in the game's table)\n", SfxId(REF_FS_WATER), SfxId(REF_SPLASH_IN)); }
    if (id < 0 || vol <= 0.0f) return false;
    reinterpret_cast<PlayFn>(g_base + FN_PLAY)(nullptr, static_cast<uint16_t>(id), pos, nullptr, vol, pitch, 0, 0);
    return true;
}

// The anim footstep trigger's one call. A player in the water: the game's water step at his feet (and the dry one
// too when step_replace = 0); everybody else: the game's own call, untouched.
static void __fastcall Hook_Step(uint8_t* ch, float vol)
{
    int k = -1;
    if (!s_fault && ch)
    {
        if (ch == s_ch[0] && s_wet[0]) k = 0;
        else if (ch == s_ch[1] && s_wet[1]) k = 1;
    }
    if (k < 0) { s_stepOrig(ch, vol); return; }
    bool played = false;
    const psm::Cfg& c = Cfg();
    __try
    {
        s_stage = "a water step";
        const float pos[3] = { At<float>(ch, br::CH_POS), At<float>(ch, br::CH_POS + 4), At<float>(ch, br::CH_POS + 8) };
        played = PlayAt(REF_FS_WATER, pos, vol * c.splash_volume, 1.0f);
        if (played) ++s_steps;
        if (played && !s_saidStep && c.log) { s_saidStep = true; Log("poolsound: player %d's first water step (x %.2f z %.2f y %.2f)\n", k + 1, pos[0], pos[2], pos[1]); }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { Fault("the footstep hook"); played = false; }
    if (!played || !c.step_replace) s_stepOrig(ch, vol);
}

// Once the Backrooms table is loaded: which modules are pool rooms (the "pools" biome or the pool family), and the
// water rows per module - only if every row's module name is the loaded table's (a table loaded from
// lcudrive_backrooms.txt for another build keeps the reverb by biome but has no splashes).
static void MapModules()
{
    s_mapped = true;
    const brm::Data& d = br::g_data;
    int pools = 1;
    for (int b = 0; b < d.nBiomes; ++b) if (!std::strcmp(d.biomes[b], "pools")) pools = b;
    int nPool = 0;
    for (int m = 0; m < d.nMods && m < brm::kMaxMods; ++m)
    {
        s_pool[m] = d.mods[m].biome == pools || (d.mods[m].flags & 8) != 0;    // 8: the pool family (export.py)
        if (s_pool[m]) ++nPool;
    }
    bool names = d.nMods == psm::kWaterMods;
    for (int i = 0; names && i < psm::kWaterN; ++i)
    {
        const int m = psm::kWater[i].mod;
        names = m >= 0 && m < d.nMods && !std::strncmp(d.mods[m].name, psm::kWater[i].name, sizeof(d.mods[m].name) - 1);
    }
    s_waterOk = names && psm::IndexWater(psm::kWater, psm::kWaterN, d.nMods < brm::kMaxMods ? d.nMods : brm::kMaxMods, s_first, s_count);
    Log("poolsound: %d pool-room modules of %d; water: %s (%d rects)\n", nPool, d.nMods,
        s_waterOk ? "the built-in table matches the loaded Backrooms" : "the loaded Backrooms table is not the one the water was taken from - no splashes",
        psm::kWaterN);
}

static void TickImpl()
{
    const psm::Cfg& c = Cfg();
    const double now = NowS();
    static double last = -1.0;
    float dt = last < 0.0 ? 0.0f : static_cast<float>(now - last);
    last = now;
    if (!IsFin(dt) || dt < 0.0f || dt > 0.25f) dt = 0.0f;
    s_tickAt = now;
    s_wet[0] = s_wet[1] = false;
    if (!c.enable || !br::g_tableOk) { InterlockedExchange(&s_want, 0); return; }
    if (!s_mapped) MapModules();
    psm::Who who[2] = {};
    for (int k = 0; k < 2; ++k)
    {
        s_stage = "a player";
        uint8_t* ch = br::Player(k);
        s_ch[k] = PtrOk(ch) ? ch : nullptr;
        if (!s_ch[k]) { s_tr[k] = psm::NewTrack(); continue; }
        who[k].present = true;
        who[k].inside = br::Inside(k);
        const int mod = br::g_state.pl[k].mod;
        const bool inMod = who[k].inside && mod >= 0 && mod < br::g_data.nMods && mod < brm::kMaxMods;
        who[k].pool = inMod && s_pool[mod];
        if (who[k].pool != s_saidPool[k] && c.log)
        {
            s_saidPool[k] = who[k].pool;
            Log("poolsound: player %d %s a pool room (%s)\n", k + 1, who[k].pool ? "is in" : "left", inMod ? br::g_data.mods[mod].name : "-");
        }
        if (!inMod || !c.splash || !s_waterOk || s_count[mod] == 0) { s_tr[k] = psm::NewTrack(); continue; }
        const float x = At<float>(ch, br::CH_POS), y = At<float>(ch, br::CH_POS + 4), z = At<float>(ch, br::CH_POS + 8);
        if (!IsFin(x) || !IsFin(y) || !IsFin(z)) continue;
        if (PtrOk(At<void*>(ch, br::CH_RIDE))) { s_tr[k] = psm::NewTrack(); continue; }      // riding something: no feet
        s_wet[k] = psm::WaterAt(psm::kWater, s_first[mod], s_count[mod], x, y, z, c.water_above, c.water_below) >= 0;
        uint8_t* phys = At<uint8_t*>(ch, br::CH_PHYS);
        const float vy = PtrOk(phys) ? At<float>(phys, br::PHYS_VEL + 4) : 0.0f;
        const bool grounded = reinterpret_cast<br::GroundFn>(g_base + br::FN_ONGROUND)(ch);
        float strength = 0.0f;
        const psm::Ev ev = psm::TrackStep(s_tr[k], s_wet[k], grounded, vy, dt, &strength);
        if (ev != psm::evNone)
        {
            s_stage = "a splash";
            const float pos[3] = { x, y, z };
            const bool ok = ev == psm::evLand ? (PlayAt(REF_SPLASH_IN, pos, c.land_volume * strength, 1.0f) || PlayAt(REF_FS_WATER, pos, 2.0f * c.land_volume * strength, 0.8f))
                                              : PlayAt(REF_FS_WATER, pos, c.jump_volume * 2.0f, 1.1f);
            if (ok) ++s_splashes;
            if (ok && c.log && s_splashes <= 3) Log("poolsound: player %d %s the water (strength %.2f)\n", k + 1, ev == psm::evLand ? "landed in" : "jumped out of", strength);
        }
    }
    InterlockedExchange(&s_want, psm::Wanted(c, who, 2) ? 1 : 0);
}

// Once per world update (after the Backrooms' own Tick).
static void Tick()
{
    if (s_fault || !s_sigOk) return;
    __try { TickImpl(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Fault("the per-frame tick"); }
}

// ------------------------------------------------------------------------------------------------ install
static bool SigOk(uintptr_t base)
{
    __try
    {
        for (const auto& s : kSig)
            if (s.n > sizeof(s.b))      // [poolsound2] a row longer than its bytes would compare padding
            {
                Log("  patch %-14s REFUSED: signature row 0x%llX says %d bytes, holds %d - pool sound off\n", "poolsound", static_cast<unsigned long long>(s.rva), static_cast<int>(s.n), static_cast<int>(sizeof(s.b)));
                return false;
            }
        for (const auto& s : kSig)
            if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.b, s.n) != 0)
            {
                Log("  patch %-14s REFUSED: the code at rva 0x%llX is not the 1.0 exe's - pool sound off\n", "poolsound", static_cast<unsigned long long>(s.rva));
                return false;
            }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static void Install(uintptr_t base, const char* iniPath)
{
    QueryPerformanceFrequency(&s_qpf);
    LoadIni(iniPath);
    if (!Cfg().enable) { Log("poolsound: [poolsound] enable = 0 - not installed\n"); return; }
    s_sigOk = SigOk(base);
    if (!s_sigOk) return;
    s_findOrig = reinterpret_cast<FindFn>(base + FN_FIND);
    s_stepOrig = reinterpret_cast<StepFn>(base + FN_STEP);
    s_setOrig = reinterpret_cast<SetParamsFn>(base + FN_SETPARAMS);
    s_fake[AREA_FLAGS] = 1;
    // the reverb's SetParams slot first (optional: without it the pool preset still plays, with the game's dark tail)
    s_vtSlot = reinterpret_cast<uintptr_t*>(base + RVA_REVERB_VT + VT_SETPARAMS * sizeof(uintptr_t));
    if (*s_vtSlot == base + FN_SETPARAMS)
    {
        DWORD old = 0;
        if (VirtualProtect(s_vtSlot, sizeof(*s_vtSlot), PAGE_READWRITE, &old))
        {
            InterlockedExchange64(reinterpret_cast<volatile LONG64*>(s_vtSlot), static_cast<LONG64>(reinterpret_cast<uintptr_t>(&Hook_SetParams)));
            VirtualProtect(s_vtSlot, sizeof(*s_vtSlot), old, &old);
            s_vtOn = true;
        }
    }
    else Log("  patch %-14s REFUSED: the reverb's SetParams slot is not the game's (another mod?) - the pool preset keeps the game's dark tail\n", "pool touches");
    g_findPatch.replacement = reinterpret_cast<void*>(&Hook_Find);
    g_stepPatch.replacement = reinterpret_cast<void*>(&Hook_Step);
    const bool f = ApplyPatch(base, g_findPatch);
    const bool s = ApplyPatch(base, g_stepPatch);
    Log("  patch %-14s %s: reverb area search %s, footsteps %s, reverb touches %s (Notes 114)\n", "poolsound", (f || s) ? "ok" : "REFUSED",
        f ? "on" : "off", s ? "on" : "off", s_vtOn ? "on" : "off");
}

static void Uninstall(uintptr_t base)
{
    RemovePatch(base, g_findPatch);
    RemovePatch(base, g_stepPatch);
    if (s_vtOn && s_vtSlot)
    {
        DWORD old = 0;
        if (VirtualProtect(s_vtSlot, sizeof(*s_vtSlot), PAGE_READWRITE, &old))
        {
            InterlockedExchange64(reinterpret_cast<volatile LONG64*>(s_vtSlot), static_cast<LONG64>(base + FN_SETPARAMS));
            VirtualProtect(s_vtSlot, sizeof(*s_vtSlot), old, &old);
        }
        s_vtOn = false;
    }
    if (s_ownFrames || s_steps || s_splashes)
        Log("poolsound: %lu frames of pool reverb (%lu touches), %lu water steps, %lu splashes\n", s_ownFrames, s_touches, s_steps, s_splashes);
}

} // namespace psd
