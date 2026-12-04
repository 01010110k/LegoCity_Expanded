// =============================================================================================
//  planefx.h - the aeroplanes' sound and their wingtip trails: the engine side (planefx1, Notes\105).
//  planefx_model.h holds every decision (pure, test\planefx_harness.cpp).
//
//  IN     airplane.h's Post -> pfxm::Put (one struct per flown plane and frame; nothing else of the flying
//         is touched, and nothing here writes game memory).
//  SOUND  its own thread and its own XAudio2 engine (as the radio and the people's voices have), started the
//         first time a plane is flown and released 20 s after the last one went quiet. Per plane four looped
//         voices (engine, second engine layer, wind, buffet) whose volume / pitch follow pfxm::SoundFor, and
//         one-shots (touchdown chirp, gear whirr + clunk). The sounds are synthesized here at start
//         (pfxm::Loop* / Shot*); with [planefx] samples = 1 a clip is replaced by the game's own sample when
//         tools\install_planefx.py --samples has put it in <game>\Mods\PlaneFx\ (plain 16-bit mono .wav files
//         stored as they are in the player's GAME.DAT [P: Notes\105 section 2]).
//         Quiet when the world stops: no plane frame for 250 ms (pause menu, map, loading, getting out), the
//         game's paused byte, a cutscene (rd::g_hold); x the game's own Volume option (rd::g_vol1000).
//  TRAILS IniParams 27 .. 98 (pfxm::Block): four strands of 16 world points + this frame's view-projection
//         (view + 0x150 + 0x80 [gfx2.h, rain3.h]) for ShaderFixes\planefx_fx.hlsl, a present-time overlay.
//         Written only while 27.w and 98.w read back the two sentinels planefx_fx.ini sets, only with ONE
//         player view on the screen (split screen: nothing is drawn), one write of 0 when it goes idle.
//  Cost   no plane flown: Tick = four compares, AfterEval = one. Flown: ~300 float stores, no allocation.
//  Needs  (above it) plane_model.h, radio.h (rd::), rain3.h (r3::ReadCam), sim_bridge.h + g_bridge, g_dir.
// =============================================================================================
#pragma once
#include <xaudio2.h>
#include "planefx_model.h"

namespace pfx {

// ---- settings -----------------------------------------------------------------------------------------
static pfxm::Params  g_par[2];
static volatile LONG g_parIdx = 0;
static const pfxm::Params& P() { return g_par[g_parIdx]; }
static volatile LONG g_fault = 0, g_audioFault = 0;

static void LoadIni(const char* path)
{
    auto F = [&](const char* k, float d) { char b[64]; GetPrivateProfileStringA("planefx", k, "", b, sizeof(b), path);
                                           return b[0] ? static_cast<float>(atof(b)) : d; };
    auto I = [&](const char* k, int d) { return static_cast<int>(GetPrivateProfileIntA("planefx", k, d, path)); };
    pfxm::Params p, d;
    p.enable = I("enable", d.enable);
    p.sound = I("sound", d.sound);                 p.volume = F("volume", d.volume);
    p.engine = F("engine", d.engine);              p.wind = F("wind", d.wind);
    p.buffet = F("buffet", d.buffet);              p.touchdown = F("touchdown", d.touchdown);
    p.gear = F("gear", d.gear);                    p.samples = I("samples", d.samples);
    p.trails = I("trails", d.trails);
    p.trail_g_on = F("trail_g_on", d.trail_g_on);  p.trail_g_full = F("trail_g_full", d.trail_g_full);
    p.trail_bank_on = F("trail_bank_on", d.trail_bank_on); p.trail_bank_full = F("trail_bank_full", d.trail_bank_full);
    p.trail_speed_on = F("trail_speed_on", d.trail_speed_on); p.trail_speed_full = F("trail_speed_full", d.trail_speed_full);
    p.trail_life = F("trail_life", d.trail_life);  p.trail_width = F("trail_width", d.trail_width);
    p.trail_alpha = F("trail_alpha", d.trail_alpha);
    p.contrail = I("contrail", d.contrail);        p.contrail_height = F("contrail_height", d.contrail_height);
    p.contrail_life = F("contrail_life", d.contrail_life); p.contrail_width = F("contrail_width", d.contrail_width);
    p.contrail_alpha = F("contrail_alpha", d.contrail_alpha);
    p.streaks = I("streaks", d.streaks);           p.streak_on = F("streak_on", d.streak_on);
    p.streak_alpha = F("streak_alpha", d.streak_alpha);
    p.flip_y = I("flip_y", d.flip_y);              p.log = I("log", d.log);
    static const char* const kTipKey[3] = { "tip_elifant", "tip_pegasus", "tip_thunderroc" };
    for (int m = 0; m < 3; ++m)
    {
        char b[96]; GetPrivateProfileStringA("planefx", kTipKey[m], "", b, sizeof(b), path);
        float v[3]; int n = 0; const char* s = b;
        while (*s && n < 3)
        {
            while (*s == ' ' || *s == ',' || *s == '\t') ++s;
            char* end = nullptr; const float f = std::strtof(s, &end);
            if (end == s) break;
            v[n++] = f; s = end;
        }
        if (n == 3) for (int k = 0; k < 3; ++k) p.tip[m][k] = v[k];
    }
    const LONG next = 1 - g_parIdx;
    g_par[next] = pfxm::Sanitize(p);
    InterlockedExchange(&g_parIdx, next);
}

// =============================================================================================
//  SOUND: what the game thread hands the audio thread
// =============================================================================================
enum : int { kSets = 2 };
struct AudioPub
{
    pfxm::Sound s[kSets]; int kind[kSets]; bool on[kSets];
    float shotVol[pfxm::kShots], shotPitch[pfxm::kShots];   // pending one-shots (the loudest asked for)
    uint32_t tick;                                          // GetTickCount of the last game frame with a plane
};
static AudioPub g_apub = {};
static SRWLOCK  g_alock = SRWLOCK_INIT;
static HANDLE   g_thread = nullptr;
static volatile LONG g_stop = 0, g_wanted = 0;              // g_wanted: a plane has been flown this session

namespace au {
enum : int { C_JET = 0, C_WHINE, C_PROP, C_WIND, C_BUFFET, C_CHIRP, C_CLUNK, C_WHIRR, kClips };
struct Clip { int16_t* pcm; int n; int rate; bool loop; bool fromFile; };
static Clip g_clip[kClips] = {};
static const struct { const char* file; float seconds; bool loop; } kClipDef[kClips] = {
    { "jet_loop.wav",               2.0f, true  },   // the roar
    { "jet_whine.wav",              1.0f, true  },   // the turbine whine
    { "eng_prop_plane_rev.wav",     1.0f, true  },   // the propeller engine
    { nullptr,                      3.0f, true  },   // wind (always synthesized)
    { nullptr,                      2.0f, true  },   // buffet (always synthesized)
    { "skid_wheel_01.wav",          0.45f, false },  // touchdown
    { "gear_mech_bull_01.wav",      0.5f, false },   // gear locked
    { "hydraulic_door_open_01.wav", 1.6f, false },   // gear travelling
};
typedef HRESULT(WINAPI* CreateFn)(IXAudio2** out, UINT32 flags, XAUDIO2_PROCESSOR proc);
static IXAudio2*               g_xa = nullptr;
static IXAudio2MasteringVoice* g_master = nullptr;
struct Loop { IXAudio2SourceVoice* v; int clip; bool running; float vol, pitch; };
struct Set  { Loop l[pfxm::kLoops]; float fade; int kind; };
static Set g_set[kSets] = {};
struct Shot { IXAudio2SourceVoice* v; };
static Shot g_shot[4] = {};
static int  g_filesUsed = 0;

static void FreeClips() { for (Clip& c : g_clip) { if (c.pcm) HeapFree(GetProcessHeap(), 0, c.pcm); c = Clip{}; } }

// <dll dir>Mods\PlaneFx\<file>: the whole file, at most 4 MB. Caller frees.
static uint8_t* ReadFileAll(const char* name, DWORD* size)
{
    char path[MAX_PATH * 2];
    _snprintf_s(path, sizeof(path), _TRUNCATE, "%sMods\\PlaneFx\\%s", g_dir, name);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    const DWORD sz = GetFileSize(h, nullptr);
    uint8_t* buf = (sz >= 44 && sz < (4u << 20)) ? static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), 0, sz)) : nullptr;
    DWORD got = 0;
    const bool ok = buf && ReadFile(h, buf, sz, &got, nullptr) && got == sz;
    CloseHandle(h);
    if (!ok) { if (buf) HeapFree(GetProcessHeap(), 0, buf); return nullptr; }
    *size = sz;
    return buf;
}

static bool BuildClips(bool useFiles)
{
    FreeClips();
    g_filesUsed = 0;
    for (int i = 0; i < kClips; ++i)
    {
        Clip& c = g_clip[i];
        c.loop = kClipDef[i].loop;
        if (useFiles && kClipDef[i].file)
        {
            DWORD sz = 0;
            uint8_t* raw = ReadFileAll(kClipDef[i].file, &sz);
            pfxm::Wav w;
            if (raw && pfxm::WavParse(raw, sz, w) && w.samples >= 2000)
            {
                c.pcm = static_cast<int16_t*>(HeapAlloc(GetProcessHeap(), 0, sizeof(int16_t) * w.samples));
                if (c.pcm)
                {
                    memcpy(c.pcm, w.pcm, sizeof(int16_t) * w.samples);
                    c.n = w.samples; c.rate = w.rate; c.fromFile = true;
                    if (c.loop && pfxm::SeamClicks(c.pcm, c.n)) { const int m = pfxm::Seamless(c.pcm, c.n, w.rate / 25); if (m > 0) c.n = m; }
                    ++g_filesUsed;
                }
            }
            if (raw) HeapFree(GetProcessHeap(), 0, raw);
            if (c.pcm) continue;
        }
        const int n = static_cast<int>(kClipDef[i].seconds * pfxm::kRate);
        c.pcm = static_cast<int16_t*>(HeapAlloc(GetProcessHeap(), 0, sizeof(int16_t) * n));
        float* work = static_cast<float*>(HeapAlloc(GetProcessHeap(), 0, sizeof(float) * 2 * n));
        if (!c.pcm || !work) { if (work) HeapFree(GetProcessHeap(), 0, work); return false; }
        switch (i)
        {
        case C_JET:    pfxm::LoopJet(c.pcm, n, work); break;
        case C_WHINE:  pfxm::LoopWhine(c.pcm, n, work); break;
        case C_PROP:   pfxm::LoopProp(c.pcm, n, work); break;
        case C_WIND:   pfxm::LoopWind(c.pcm, n, work); break;
        case C_BUFFET: pfxm::LoopBuffet(c.pcm, n, work); break;
        case C_CHIRP:  pfxm::ShotChirp(c.pcm, n, work); break;
        case C_CLUNK:  pfxm::ShotClunk(c.pcm, n, work); break;
        default:       pfxm::ShotWhirr(c.pcm, n, work); break;
        }
        HeapFree(GetProcessHeap(), 0, work);
        c.n = n; c.rate = pfxm::kRate; c.fromFile = false;
    }
    return true;
}

static IXAudio2SourceVoice* MakeVoice(const Clip& c, bool loop)
{
    if (!g_xa || !c.pcm) return nullptr;
    WAVEFORMATEX f = {};
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 1; f.nSamplesPerSec = static_cast<DWORD>(c.rate); f.wBitsPerSample = 16;
    f.nBlockAlign = 2; f.nAvgBytesPerSec = f.nSamplesPerSec * 2;
    IXAudio2SourceVoice* v = nullptr;
    if (FAILED(g_xa->CreateSourceVoice(&v, &f)) || !v) return nullptr;
    XAUDIO2_BUFFER xb = {};
    xb.AudioBytes = static_cast<UINT32>(c.n) * 2; xb.pAudioData = reinterpret_cast<const BYTE*>(c.pcm);
    xb.Flags = XAUDIO2_END_OF_STREAM;
    if (loop) xb.LoopCount = XAUDIO2_LOOP_INFINITE;
    if (FAILED(v->SubmitSourceBuffer(&xb))) { v->DestroyVoice(); return nullptr; }
    v->SetVolume(0.0f);
    return v;
}
static void DropLoop(Loop& l) { if (l.v) { l.v->Stop(0); l.v->DestroyVoice(); } l = Loop{}; l.clip = -1; }
static void DropAll()
{
    for (Set& s : g_set) { for (Loop& l : s.l) DropLoop(l); s.fade = 0.0f; s.kind = -1; }
    for (Shot& s : g_shot) { if (s.v) { s.v->Stop(0); s.v->DestroyVoice(); } s = Shot{}; }
}
static bool StartEngine(bool useFiles)
{
    HMODULE m = LoadLibraryExW(L"xaudio2_9.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    CreateFn create = m ? reinterpret_cast<CreateFn>(GetProcAddress(m, "XAudio2Create")) : nullptr;
    if (!create) { Log("planefx: XAudio2 2.9 not available - the planes stay silent\n"); return false; }
    HRESULT hr = create(&g_xa, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (SUCCEEDED(hr)) hr = g_xa->CreateMasteringVoice(&g_master);
    if (FAILED(hr) || !g_master) { Log("planefx: no audio device (0x%08lX) - the planes stay silent\n", hr); return false; }
    if (!BuildClips(useFiles)) { Log("planefx: out of memory building the sounds - the planes stay silent\n"); return false; }
    for (Set& s : g_set) { for (Loop& l : s.l) { l = Loop{}; l.clip = -1; } s.fade = 0.0f; s.kind = -1; }
    Log("planefx: audio up - %d of 6 sounds are the game's own samples (Mods\\PlaneFx), the rest synthesized\n", g_filesUsed);
    return true;
}
static void StopEngine()
{
    DropAll();
    if (g_master) { g_master->DestroyVoice(); g_master = nullptr; }
    if (g_xa) { g_xa->Release(); g_xa = nullptr; }
    FreeClips();
}
static int ClipFor(int kind, int loop)
{
    if (loop == pfxm::L_WIND) return C_WIND;
    if (loop == pfxm::L_BUFFET) return C_BUFFET;
    if (kind == pfxm::kProp) return C_PROP;
    return loop == pfxm::L_ENG ? C_JET : C_WHINE;
}
static void PlayShot(int which, float vol, float pitch)
{
    static const int kClipOf[pfxm::kShots] = { C_CHIRP, C_CLUNK, C_WHIRR };
    Shot* slot = nullptr;
    for (Shot& s : g_shot) if (!s.v) { slot = &s; break; }
    if (!slot) return;
    IXAudio2SourceVoice* v = MakeVoice(g_clip[kClipOf[which]], false);
    if (!v) return;
    v->SetVolume(vol); v->SetFrequencyRatio(pitch);
    v->Start(0);
    slot->v = v;
}

// One pass of the audio thread; dt s since the last. Returns true while anything is (or is about to be) heard.
static bool Step(const AudioPub& a, bool live, float game, float dt)
{
    bool heard = false;
    for (int si = 0; si < kSets; ++si)
    {
        Set& s = g_set[si];
        const bool on = live && a.on[si];
        if (on && s.kind != a.kind[si])                      // another kind of plane in this set: its engine voices change
        {
            DropLoop(s.l[pfxm::L_ENG]); DropLoop(s.l[pfxm::L_ENG2]);
            s.kind = a.kind[si];
        }
        s.fade = pfxm::Approach(s.fade, on ? 1.0f : 0.0f, dt, on ? 0.10f : 0.30f);
        if (!on && s.fade < 0.004f) s.fade = 0.0f;
        for (int li = 0; li < pfxm::kLoops; ++li)
        {
            Loop& l = s.l[li];
            const float tv = on ? a.s[si].vol[li] * game : 0.0f;
            l.vol = pfxm::Approach(l.vol, tv, dt, 0.08f);
            if (on) l.pitch = l.pitch > 0.0f ? pfxm::Approach(l.pitch, a.s[si].pitch[li], dt, 0.10f) : a.s[si].pitch[li];
            const float out = l.vol * s.fade;
            if (out < 0.002f)
            {
                if (l.running) { l.v->SetVolume(0.0f); l.v->Stop(0); l.running = false; }
                continue;
            }
            if (!l.v)
            {
                l.clip = ClipFor(s.kind, li);
                l.v = MakeVoice(g_clip[l.clip], true);
                if (!l.v) continue;
            }
            // engines run down as they fade (getting out, the pause): the pitch sinks with the fade
            const float pitch = (l.pitch > 0.0f ? l.pitch : 1.0f) * (li <= pfxm::L_ENG2 ? 0.75f + 0.25f * s.fade : 1.0f);
            l.v->SetFrequencyRatio(pfxm::Clampf(pitch, 0.5f, 2.0f));
            l.v->SetVolume(out > 1.5f ? 1.5f : out);
            if (!l.running) { l.v->Start(0); l.running = true; }
            heard = true;
        }
    }
    for (int k = 0; k < pfxm::kShots; ++k)
        if (live && a.shotVol[k] > 0.003f) { PlayShot(k, a.shotVol[k] * game, a.shotPitch[k]); heard = true; }
    for (Shot& s : g_shot)
    {
        if (!s.v) continue;
        XAUDIO2_VOICE_STATE st = {};
        s.v->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (st.BuffersQueued == 0 || !live) { s.v->Stop(0); s.v->DestroyVoice(); s.v = nullptr; }
        else heard = true;
    }
    return heard;
}
} // namespace au

// The world stopped (pause menu, map, loading: Tick no longer runs) while trails were up: the audio thread takes
// them off the screen - the overlay is drawn at present time, over everything. Tick writes them again.
static volatile bool g_blockDirty = false;      // the overlay's block holds something drawn
static volatile LONG g_tickSeen = 0;            // GetTickCount of the last Tick that worked on it
static void HideStale(uint32_t now);

static void ThreadBody()
{
    bool up = false, failed = false;
    LARGE_INTEGER qf, q0; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0);
    uint32_t quietSince = GetTickCount();
    bool usedFiles = false;
    while (!g_stop)
    {
        if (!g_wanted) { Sleep(200); continue; }
        HideStale(GetTickCount());
        if (failed) { Sleep(200); continue; }
        AudioPub a;
        AcquireSRWLockExclusive(&g_alock);
        a = g_apub;
        for (int k = 0; k < pfxm::kShots; ++k) g_apub.shotVol[k] = 0.0f;
        ReleaseSRWLockExclusive(&g_alock);
        const uint32_t now = GetTickCount();
        const bool paused = rd::g_pauseByte && *rd::g_pauseByte != 0;
        const bool live = now - a.tick < 250 && !paused && !rd::g_hold && P().enable && P().sound;
        if (!up)
        {
            if (!live || !(a.on[0] || a.on[1])) { Sleep(60); continue; }
            usedFiles = P().samples != 0;
            if (!au::StartEngine(usedFiles)) { au::StopEngine(); failed = true; continue; }
            up = true; quietSince = now;
            QueryPerformanceCounter(&q0);
        }
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        const float dt = static_cast<float>(static_cast<double>(q.QuadPart - q0.QuadPart) / static_cast<double>(qf.QuadPart));
        q0 = q;
        const float game = pfxm::Sat(rd::g_vol1000 / 1000.0f);
        if (au::Step(a, live, game, dt)) quietSince = now;
        // nothing heard for 20 s (or [planefx] samples changed while quiet): the engine and its buffers go
        if (now - quietSince > 20000 || (now - quietSince > 1000 && usedFiles != (P().samples != 0)))
        {
            au::StopEngine(); up = false;
            if (P().log) Log("planefx: audio released (quiet)\n");
            continue;
        }
        Sleep(now - quietSince > 500 ? 50 : 15);
    }
    if (up) au::StopEngine();
}
static DWORD WINAPI Thread(LPVOID)
{
    __try { ThreadBody(); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_audioFault, 1);
        Log("!!! EXCEPTION 0x%08lX in the aeroplane sound thread - the planes are silent for this session\n", GetExceptionCode());
    }
    return 0;
}

// =============================================================================================
//  The game thread
// =============================================================================================
struct Slot
{
    const void* veh; const void* def; int model;            // the model of what this player flies (cached)
    pfxm::EvState ev;
    bool wasFresh;
};
static Slot g_slot[pfxm::kPlanes] = {};
static pfxm::Strand g_strand[pfxm::kStrands] = {};
static int   g_strandKey[pfxm::kStrands] = { -1, -1, -1, -1 };   // slot * 4 + role (0 / 1 tips, 2 / 3 contrails)
static float g_t = 0.0f;                                         // the trails' clock: s of world time with a plane about
static LARGE_INTEGER g_qf = {}, g_qLast = {};
static bool  g_anyActive = false;
static float g_activePos[2][3] = {}; static int g_nActive = 0;
static bool  g_noSentinelLogged = false, g_okLogged = false, g_splitLogged = false, g_firstLogged = false;
static float g_peak = 0.0f; static uint32_t g_peakLogAt = 0;

struct Cam { float vp[16]; uint32_t tick; void* key; void* other; uint32_t otherTick; bool split; };
static Cam g_cam = {};
static const uintptr_t V_FRAC_W = 0x40, V_FRAC_H = 0x44, V_CAM = 0x150, C_VIEWPROJ = 0x80, C_INV_ASPECT = 0x348;

// After the evaluator, per view (lcudrive.cpp Hook_PostEval): the view-projection of the ONE player view that
// looks at a flown plane. Cube-map faces (aspect 1) are not counted; a second such view = split screen.
static void AfterEvalImpl(void* view)
{
    const r3::Cam c = r3::ReadCam(view);
    if (!c.ok) return;
    uint8_t* cam = static_cast<uint8_t*>(view) + V_CAM;
    const float inv = At<float>(cam, C_INV_ASPECT);
    if (IsFin(inv) && std::fabs(inv - 1.0f) < 0.02f) return;
    bool isNear = false;
    for (int i = 0; i < g_nActive && !isNear; ++i)
    {
        const float dx = c.pos[0] - g_activePos[i][0], dy = c.pos[1] - g_activePos[i][1], dz = c.pos[2] - g_activePos[i][2];
        isNear = dx * dx + dy * dy + dz * dz < 80.0f * 80.0f;
    }
    if (!isNear) return;
    float m[16];
    for (int i = 0; i < 16; ++i) m[i] = At<float>(cam, C_VIEWPROJ + 4 * i);
    if (!pfxm::CamSane(m, c.pos, c.f)) return;
    const uint32_t now = GetTickCount();
    const float fw = At<float>(view, V_FRAC_W), fh = At<float>(view, V_FRAC_H);
    const bool part = IsFin(fw) && IsFin(fh) && (fw < 0.99f || fh < 0.99f);
    if (g_cam.key && g_cam.key != view && now - g_cam.tick < 300) { g_cam.other = g_cam.key; g_cam.otherTick = g_cam.tick; }
    for (int i = 0; i < 16; ++i) g_cam.vp[i] = m[i];
    g_cam.key = view; g_cam.tick = now ? now : 1;
    g_cam.split = part || (g_cam.other && g_cam.other != view && now - g_cam.otherTick < 300);
}
static void AfterEval(void* view)
{
    if (!g_anyActive || g_fault) return;
    __try { AfterEvalImpl(view); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&g_fault, 1)) Log("!!! EXCEPTION in planefx (the camera) - the wingtip trails are off for this session\n");
    }
}

// 27.w and 98.w are the sentinels -> the block (27.x, 28 .. 97; 27.yzw, 33.w and slot 98 are the ini's). 1 written,
// 0 no sentinel, -1 fault.
static int WriteBlock(uintptr_t base, const pfxm::Block& b)
{
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(base) + pfxm::kSlot0 * 4;
        if (f[3] != pfxm::kSentinelA || f[(pfxm::kSlots - 1) * 4 + 3] != pfxm::kSentinelB) return 0;
        for (int i = 4; i < (pfxm::kSlots - 1) * 4; ++i) if (i != 6 * 4 + 3) f[i] = b.f[i];   // (33.w is the ini's: its depth switch)
        f[0] = b.f[0];                                             // the mask last: a half-written block is not drawn
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

static void HideStale(uint32_t now)
{
    if (!g_blockDirty || now - static_cast<uint32_t>(g_tickSeen) < 400 || !g_bridge.base) return;
    __try
    {
        volatile float* f = reinterpret_cast<volatile float*>(g_bridge.base) + pfxm::kSlot0 * 4;
        if (f[3] == pfxm::kSentinelA) { f[0] = 0.0f; f[6 * 4] = 0.0f; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static int ModelOf(Slot& s, const pfxm::PlaneIn& in)
{
    if (s.veh == in.veh && s.def == in.def) return s.model;
    char name[64] = "";
    ReadModelName(const_cast<void*>(in.def), name, sizeof(name));   // (its own SEH; "" = the Elifant's numbers)
    s.veh = in.veh; s.def = in.def; s.model = pfxm::ModelIndex(name);
    if (P().log) Log("planefx: player %d flies %s - %s sound, wingtips at x +-%.2f y %.2f z %.2f\n", in.player, name[0] ? name : "(unnamed)",
                     pfxm::kModels[s.model].kind == pfxm::kProp ? "propeller" : "jet",
                     pfxm::kModels[s.model].tip[0], pfxm::kModels[s.model].tip[1], pfxm::kModels[s.model].tip[2]);
    return s.model;
}

static void TickImpl()
{
    const pfxm::Params& p = P();
    const uint32_t now = GetTickCount();
    int act[2], nAct = 0;
    for (int i = 0; i < pfxm::kPlanes && nAct < 2; ++i)
        if (p.enable && pfxm::Fresh(pfxm::g_pub.p[i], now) && pfxm::Sane(pfxm::g_pub.p[i])) act[nAct++] = i;
    if (nAct == 0 && !g_anyActive && !g_blockDirty) return;         // nobody flies: nothing to do

    // ---- the clock (world time: Tick runs with the world) ----
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    if (!g_qf.QuadPart) { QueryPerformanceFrequency(&g_qf); g_qLast = q; }
    float dt = static_cast<float>(static_cast<double>(q.QuadPart - g_qLast.QuadPart) / static_cast<double>(g_qf.QuadPart));
    g_qLast = q;
    if (!(dt >= 0.0f) || dt > 0.1f) dt = dt > 0.1f ? 0.1f : 0.0f;
    g_t += dt;
    g_tickSeen = now ? now : 1;
    if (g_t > 36000.0f) { g_t = 0.0f; for (pfxm::Strand& s : g_strand) pfxm::StrandReset(s); }

    if (nAct > 0 && !g_wanted)
    {
        InterlockedExchange(&g_wanted, 1);
        if (!g_firstLogged) { g_firstLogged = true; Log("planefx: a plane is flown - sound %s, trails %s\n", p.sound ? "on" : "off", p.trails ? "on" : "off"); }
    }

    // ---- which emitter each strand follows: plane A's wingtips, then plane B's wingtips or A's contrails ----
    int want[pfxm::kStrands] = { -1, -1, -1, -1 };
    if (nAct > 0) { want[0] = act[0] * 4 + 0; want[1] = act[0] * 4 + 1; }
    if (nAct > 1) { want[2] = act[1] * 4 + 0; want[3] = act[1] * 4 + 1; }
    else if (nAct == 1) { want[2] = act[0] * 4 + 2; want[3] = act[0] * 4 + 3; }

    AudioPub ap = {};
    pfxm::Block blk; pfxm::BlockClear(blk);
    float streak = 0.0f;
    float emitAt[pfxm::kStrands][3] = {}, emitS[pfxm::kStrands] = {}; bool emitLive[pfxm::kStrands] = {};
    if (nAct > 0) g_nActive = nAct;
    // a player keeps their own set of voices while they fly (players 1 / 2 = sets 0 / 1; anyone else takes a free one)
    int setOf[2] = { -1, -1 }; bool setUsed[kSets] = {};
    for (int a = 0; a < nAct; ++a) if (act[a] < kSets) { setOf[a] = act[a]; setUsed[act[a]] = true; }
    for (int a = 0; a < nAct; ++a)
        if (setOf[a] < 0) for (int k = 0; k < kSets; ++k) if (!setUsed[k]) { setOf[a] = k; setUsed[k] = true; break; }
    for (int a = 0; a < nAct; ++a)
    {
        const pfxm::PlaneIn& in = pfxm::g_pub.p[act[a]];
        Slot& sl = g_slot[act[a]];
        const int model = ModelOf(sl, in);
        const pfxm::Model& M = pfxm::kModels[model];
        for (int k = 0; k < 3; ++k) g_activePos[a][k] = in.pos[k];
        // sound
        if (setOf[a] >= 0) { ap.s[setOf[a]] = pfxm::SoundFor(p, M.kind, in); ap.kind[setOf[a]] = M.kind; ap.on[setOf[a]] = true; }
        const pfxm::Events e = pfxm::EventsFor(p, sl.ev, in);
        for (int k = 0; k < pfxm::kShots; ++k) if (e.vol[k] > ap.shotVol[k]) { ap.shotVol[k] = e.vol[k]; ap.shotPitch[k] = e.pitch[k]; }
        // emitters
        float tip[3]; pfxm::TipOf(p, model, tip);
        const float ts = pfxm::TipStrength(p, in), cs = pfxm::ContrailStrength(p, in);
        if (ts > g_peak) g_peak = ts;
        const float st = pfxm::StreakStrength(p, in);
        if (st > streak) streak = st;
        for (int s = 0; s < pfxm::kStrands; ++s)
        {
            if (want[s] / 4 != act[a] || want[s] < 0) continue;
            const int role = want[s] % 4;
            pfxm::ToWorld(in, role < 2 ? tip : M.con, (role & 1) ? -1.0f : 1.0f, emitAt[s]);
            emitS[s] = role < 2 ? ts : cs; emitLive[s] = true;
        }
    }
    for (int s = 0; s < pfxm::kStrands; ++s)
    {
        if (want[s] >= 0 && want[s] != g_strandKey[s]) { pfxm::StrandReset(g_strand[s]); g_strandKey[s] = want[s]; }
        const bool con = g_strandKey[s] >= 0 && (g_strandKey[s] % 4) >= 2;
        if (emitLive[s])
            pfxm::StrandStep(g_strand[s], emitAt[s], emitS[s], g_t, con ? p.contrail_life : p.trail_life, con ? p.contrail_width : p.trail_width);
        float pts[pfxm::kPoints][4];
        const int lit = pfxm::StrandPoints(g_strand[s], emitLive[s], emitAt[s], emitS[s], g_t, con ? p.contrail_alpha : p.trail_alpha, pts);
        pfxm::BlockSetStrand(blk, s, pts, g_strand[s].width * 0.5f, lit > 0);
    }

    // ---- the audio thread's targets ----
    AcquireSRWLockExclusive(&g_alock);
    for (int k = 0; k < pfxm::kShots; ++k)
        if (g_apub.shotVol[k] > ap.shotVol[k]) { ap.shotVol[k] = g_apub.shotVol[k]; ap.shotPitch[k] = g_apub.shotPitch[k]; }
    if (nAct > 0) ap.tick = now; else ap.tick = g_apub.tick;
    g_apub = ap;
    ReleaseSRWLockExclusive(&g_alock);

    // ---- the overlay's block ----
    const bool camOk = g_cam.tick != 0 && now - g_cam.tick < 300 && !g_cam.split && gfx2::g_split == 0;
    if (!camOk) { blk.f[0] = 0.0f; streak = 0.0f; }
    else pfxm::BlockSetCam(blk, g_cam.vp, p.flip_y != 0);
    blk.f[6 * 4 + 0] = streak; blk.f[6 * 4 + 1] = std::fmod(g_t, 600.0f);
    const bool shows = blk.f[0] != 0.0f || streak > 0.0f;
    if (g_cam.split && nAct > 0 && !g_splitLogged) { g_splitLogged = true; Log("planefx: more than one player view - the wingtip trails are not drawn in split screen\n"); }
    if ((shows || g_blockDirty) && vsim::BridgeLockedQ(g_bridge) && g_bridge.base)
    {
        const int r = WriteBlock(g_bridge.base, blk);
        if (r == 1)
        {
            g_blockDirty = shows;
            if (!g_okLogged && shows) { g_okLogged = true; Log("planefx: the trail overlay is in place (IniParams %d .. %d)\n", pfxm::kSlot0, pfxm::kSlot0 + pfxm::kSlots - 1); }
        }
        else if (r == 0)
        {
            g_blockDirty = false;
            if (!g_noSentinelLogged) { g_noSentinelLogged = true; Log("planefx: IniParams %d.w / %d.w are not the sentinels - ShaderFixes\\planefx_fx.ini is not included by d3dx.ini; no trails are drawn (the sound is not affected)\n", pfxm::kSlot0, pfxm::kSlot0 + pfxm::kSlots - 1); }
        }
        else { InterlockedExchange(&g_fault, 1); Log("!!! planefx: fault writing IniParams - the wingtip trails are off for this session\n"); }
    }
    if (p.log && g_peak > 0.05f && now - g_peakLogAt > 15000)
    {
        g_peakLogAt = now;
        Log("planefx: trails shown (strength up to %.2f in the last 15 s; camera %s)\n", g_peak, camOk ? "ok" : "not usable");
        g_peak = 0.0f;
    }
    g_anyActive = nAct > 0 || shows;
}

// once per world update (lcudrive.cpp, after bm::Tick)
static void Tick()
{
    if (g_fault) return;
    __try { TickImpl(); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!InterlockedExchange(&g_fault, 1)) Log("!!! EXCEPTION 0x%08lX in planefx - the wingtip trails are off for this session (the flying is not affected)\n", GetExceptionCode());
        g_anyActive = false;
    }
}

static void Init(const char* iniPath)
{
    LoadIni(iniPath);
    for (auto& s : au::g_set) { for (auto& l : s.l) l.clip = -1; s.kind = -1; }
    g_stop = 0;
    g_thread = CreateThread(nullptr, 0, &Thread, nullptr, 0, nullptr);
    const pfxm::Params& p = P();
    Log("planefx: [planefx] %s - sound %s (volume %.2f, game samples %s), trails %s, contrails %s (above y %.0f), speed streaks %s\n",
        p.enable ? "on" : "off", p.sound ? "on" : "off", p.volume, p.samples ? "if present" : "off", p.trails ? "on" : "off",
        p.contrail ? "on" : "off", p.contrail_height, p.streaks ? "on" : "off");
}

// lcudrive going (Unhook): the thread ends and frees its audio, the overlay's block goes back to nothing.
static void Uninstall()
{
    InterlockedExchange(&g_stop, 1);
    if (g_thread) { WaitForSingleObject(g_thread, 2000); CloseHandle(g_thread); g_thread = nullptr; }
    if (g_blockDirty && g_bridge.base) { pfxm::Block z; pfxm::BlockClear(z); WriteBlock(g_bridge.base, z); g_blockDirty = false; }
    g_anyActive = false;
}

} // namespace pfx
