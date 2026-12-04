// =============================================================================================
//  carbuilder.h - [carbuilder1] the in-game car builder (Notes 92). Decisions: carbuilder_model.h (pure,
//  test\carbuilder_harness.cpp); the layers / slots / options: carbuilder_table.h (generated from
//  World\carbuilder\modules.py, the same source as the builder vehicle SmallCars_CraterBLD in PATCH.DAT).
//
//  1. WHAT DRAWS. A vehicle's character object O = *(veh+0x60) (the leaf getter 0x1404A1430) holds its live
//     model-layer mask at O+0x1040 (u64) [P]. The engine rewrites it from the damage stage in 0x1404C0F40
//     (veh, bool fx) - [O+0x1040] = stage def +0x18 [P 0x1404C0FC5] - and that runs every draw, right before
//     the character draw 0x14046C9F0 reads the mask (ApiVehicle vslot 57 0x1404AACC0: 0x1404AACF1 then
//     0x1404AAD3F) [P]. So the three `call 0x1404C0F40` sites (0x1404A75B4, 0x1404AA37B, 0x1404AACF1 - every
//     caller [P xref]) go to Hook_Stage: the original first, then - for a builder car only (its definition is
//     the builder model's, learned by name) - O+0x1040 = the design's layers the stage still allows
//     (cbm::FinalMask; the stage is read from the engine's own write). Every other vehicle: untouched.
//  2. WHICH DESIGN. Builder cars come from (a) the [diycars] / [sites] stand at the workshop (the "workshop"
//     record), (b) garage bays (garage.h: a builder car left in a bay is stored like any car; its design is
//     kept here as `bay<g>.<b>` and given back when the bay respawns it), (c) anything else (default design).
//  3. EDITING. A player sitting in a builder car, stopped, within [carbuilder] radius of the workshop point:
//     D-pad Up / Down = row (Front, Cab, Rear, Roof, Sides, Paint, Tune, Drive), Left / Right = value; the
//     keyboard player also Ctrl+Alt+arrows. The row shows in the game's own area-name text (subdist.h's
//     banner call). The radio's station D-pad is off for that player meanwhile (g_cbEditing).
//  4. PAINT: the vehicle user data's SetColour (slot 8, garage.h's guard). STATS: the builder model's
//     definition (Max Velocity, Power Max, MaxAngle, the wheels' Drive / Handbrake / TyreGrip) - shared by
//     every builder car, so they follow the car a player is IN; the stock handling reads them every frame,
//     lcudrive's model when the player next gets in (model.h derives once per boarding).
//  Faults: one SEH latch per entry point -> off for the session, the call sites given back.
// =============================================================================================
#pragma once
#include "carbuilder_model.h"

namespace cb {

static const uintptr_t FN_STAGELAYERS = 0x4C0F40;                       // (veh, bool fx): writes O+0x1040 from the damage stage
static const uintptr_t SITE_A = 0x4A75B4, SITE_B = 0x4AA37B, SITE_C = 0x4AACF1;
static const uintptr_t VEH_CHAROBJ = 0x60;                              // 0x1404A1430: mov rax, [rcx+0x60]
static const uintptr_t OBJ_LAYERS = 0x1040;                             // u64 live layer mask (constructor sets 1: 0x140465580)
typedef void (*StageFn)(void* veh, bool fx);

enum : int { kMaxCars = 32, kSrcOther = -1, kSrcWorkshop = 0 };        // src >= 1: garage bay index + 1

struct Car
{
    void*       veh;
    uint64_t    mask;
    cbm::Design d;
    int         src;
    ULONGLONG   seen;
};

static Car          g_car[kMaxCars] = {};
static void*        g_bldDef = nullptr;           // the builder model's definition (veh+0x358), learned by name
static volatile LONG g_live = 0;                  // the hook acts
static volatile LONG g_fault = 0;
static cbm::Config  g_cfg;
static cbm::Store   g_store;
static bool         g_loaded = false, g_dirty = false;
static int          g_row[2] = {};
static WORD         g_prevPad[2] = {};
static bool         g_prevKey[4] = {};
static bool         g_wasEditing[2] = {};
static void*        g_statsFor[2] = {};
static uint64_t     g_statsMask[2] = {};
static CallPatch    g_pA = { "builder layers A", SITE_A, FN_STAGELAYERS, nullptr, 0, false };
static CallPatch    g_pB = { "builder layers B", SITE_B, FN_STAGELAYERS, nullptr, 0, false };
static CallPatch    g_pC = { "builder layers C", SITE_C, FN_STAGELAYERS, nullptr, 0, false };
static uint64_t     g_hookWrites = 0;

static const char* ColourName(int i) { return garm::ColourName(i); }

// ---- 1. the hook ----------------------------------------------------------------------------------
static Car* Find(void* veh)
{
    for (auto& c : g_car) if (c.veh == veh) return &c;
    return nullptr;
}

static void Hook_Stage(void* veh, bool fx)
{
    reinterpret_cast<StageFn>(g_base + FN_STAGELAYERS)(veh, fx);
    if (!g_live || !g_bldDef) return;
    __try
    {
        if (At<void*>(veh, eng::VEH_DEF) != g_bldDef) return;              // not a builder car: nothing more
        const Car* c = Find(veh);
        if (!c) return;                                                    // not known yet: the .cd's default design
        uint8_t* o = At<uint8_t*>(veh, VEH_CHAROBJ);
        if (!PtrOk(o)) return;
        uint64_t& m = *reinterpret_cast<uint64_t*>(o + OBJ_LAYERS);
        const uint64_t want = cbm::FinalMask(c->mask, m);
        if (m != want) { m = want; ++g_hookWrites; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_live, 0);
        InterlockedExchange(&g_fault, 1);
    }
}

// ---- the file ---------------------------------------------------------------------------------------
static void PathOf(char* out, size_t cap) { _snprintf_s(out, cap, _TRUNCATE, "%s%s", g_dir, g_cfg.file); }

static void LoadFile()
{
    char path[MAX_PATH]; PathOf(path, sizeof(path));
    g_store = cbm::Store{};
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(">>> carbuilder: no %s yet - the workshop car is the default design\n", path); return; }
    static char buf[16384];
    DWORD got = 0;
    const BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(h);
    buf[ok ? got : 0] = 0;
    int bad = 0;
    const int n = cbm::ParseStore(buf, g_store, &bad);
    Log(">>> carbuilder: %s - %d design(s)%s\n", path, n, bad ? " (some lines were not understood and are ignored)" : "");
}

static void SaveFile()
{
    static char text[16384];
    const int n = cbm::FormatStore(g_store, &ColourName, text, sizeof(text));
    if (n < 0) { Log(">>> carbuilder: the designs do not fit the file buffer - not saved\n"); return; }
    char path[MAX_PATH], tmp[MAX_PATH], bak[MAX_PATH];
    PathOf(path, sizeof(path));
    _snprintf_s(tmp, sizeof(tmp), _TRUNCATE, "%s.tmp", path);
    _snprintf_s(bak, sizeof(bak), _TRUNCATE, "%s.bak", path);
    static bool backedUp = false;
    if (!backedUp) { backedUp = true; CopyFileA(path, bak, FALSE); }
    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(">>> carbuilder: cannot write %s (error %lu)\n", tmp, GetLastError()); return; }
    DWORD put = 0;
    const BOOL ok = WriteFile(h, text, static_cast<DWORD>(n), &put, nullptr) && put == static_cast<DWORD>(n) && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        Log(">>> carbuilder: writing %s failed (error %lu)\n", path, GetLastError());
        DeleteFileA(tmp);
        return;
    }
    Log(">>> carbuilder: saved %s\n", path);
}

// ---- the car ----------------------------------------------------------------------------------------
static bool IsBuilder(void* veh)
{
    if (!PtrOk(veh)) return false;
    void* def = At<void*>(veh, eng::VEH_DEF);
    if (!PtrOk(def)) return false;
    if (g_bldDef) return def == g_bldDef;
    char nm[64];
    if (!ReadModelName(def, nm, sizeof(nm)) || _stricmp(nm, cbt::kModelUp) != 0) return false;
    g_bldDef = def;
    Log(">>> carbuilder: the builder model's definition is %p (%s)\n", def, nm);
    return true;
}

static void Paint(void* veh, const cbm::Design& d)
{
    if (d.paint <= 0) return;
    uint8_t* ud = VehicleUserData(veh);
    if (!ud) return;
    void** vt = At<void**>(ud, 0);
    if (!PtrOk(vt) || reinterpret_cast<uintptr_t>(vt[gar::SLOT_SET_COLOUR]) != g_base + gar::FN_SET_COLOUR) return;
    reinterpret_cast<gar::SetColourFn>(vt[gar::SLOT_SET_COLOUR])(ud, false, d.paint - 1);
}

// the builder model's numbers: shared by every builder car, so they are the design of the car a player is in
static void ApplyStats(void* veh, const cbm::Design& d, int k)
{
    const cbm::Stats s = cbm::StatsOf(d);
    void* def = At<void*>(veh, eng::VEH_DEF);
    if (!PtrOk(def)) return;
    At<float>(def, eng::DEF_MAXVEL) = s.top;
    At<float>(def, eng::DEF_POWERMAX) = s.power;
    At<float>(def, eng::DEF_MAXANGLE) = s.steer;
    void* w = At<void*>(veh, eng::VEH_WHEELS);
    for (int n = 0; PtrOk(w) && n < 8; ++n, w = At<void*>(w, eng::WHL_NEXT))
    {
        uint8_t* wd = At<uint8_t*>(w, eng::WHL_DEF);
        if (!PtrOk(wd)) continue;
        const bool front = At<float>(w, eng::WHL_REST + 8) < 0.0f;        // model space: forward = -z
        At<uint8_t>(wd, eng::WDEF_DRIVE) = (s.drive == 2 || (s.drive == 0) == front) ? 1 : 0;
        At<uint8_t>(wd, eng::WDEF_HANDBRAKE) = front ? 0 : 1;
        At<float>(wd, eng::WDEF_TYREGRIP) = front ? s.gripF : s.gripR;
    }
    Log(">>> carbuilder: player %d's builder car: top %.1f, power %.0f, steering %.0f, grip %.2f / %.2f, %s drive (mass %.0f is not written: power is per mass)\n",
        k + 1, s.top, s.power, s.steer, s.gripF, s.gripR, cbt::kDrive[s.drive], s.mass);
}

static void Register(void* veh, int src, const cbm::Design& d, const char* why)
{
    Car* c = Find(veh);
    if (!c) for (auto& x : g_car) if (!x.veh) { c = &x; break; }
    if (!c) return;
    c->veh = veh; c->d = d; c->mask = cbm::Mask(d); c->src = src; c->seen = GetTickCount64();
    Paint(veh, d);
    Log(">>> carbuilder: builder car %p (%s): layers 0x%llX\n", veh, why, static_cast<unsigned long long>(c->mask));
}

// ---- 3. the readout + input -----------------------------------------------------------------------------
static void Show(int k, const char* text)
{
    if (!sd::CanShowNow()) return;
    void* comp = sd::BannerComp(k);
    if (!comp) return;
    reinterpret_cast<sd::ShowTextFn>(g_base + sd::FN_SHOWTEXT)(comp, sd::WIDGET_AREANAME, text, 2, g_cfg.seconds);
}

static cbm::Input ReadInput(int k)
{
    cbm::Input in{};
    const int port = pad::PortFor(k);
    XINPUT_STATE ps;
    WORD b = 0;
    if (port >= 0 && pad::g_getState && pad::g_getState(static_cast<DWORD>(port), &ps) == ERROR_SUCCESS) b = ps.Gamepad.wButtons;
    const WORD edge = static_cast<WORD>(b & ~g_prevPad[k]);
    g_prevPad[k] = b;
    in.up = (edge & XINPUT_GAMEPAD_DPAD_UP) != 0; in.down = (edge & XINPUT_GAMEPAD_DPAD_DOWN) != 0;
    in.left = (edge & XINPUT_GAMEPAD_DPAD_LEFT) != 0; in.right = (edge & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
    if (k == 0 && g_cfg.keyboard && rd::FocusIsGame())
    {
        const bool chord = (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000);
        const int vk[4] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT };
        bool* f[4] = { &in.up, &in.down, &in.left, &in.right };
        for (int i = 0; i < 4; ++i)
        {
            const bool now = chord && (GetAsyncKeyState(vk[i]) & 0x8000);
            if (now && !g_prevKey[i]) *f[i] = true;
            g_prevKey[i] = now;
        }
    }
    return in;
}

static void Edit(int k, void* veh, Car& c)
{
    const bool paused = rd::g_pauseByte && *rd::g_pauseByte;
    float p[3];
    const bool here = !paused && ap::VehPos(veh, p) && cbm::InWorkshop(g_cfg, p) && ap::Speed(veh) < g_cfg.still;
    InterlockedExchange(&g_cbEditing[k], here ? 1 : 0);
    char text[128];
    if (!here) { g_wasEditing[k] = false; g_prevPad[k] = 0xFFFF; return; }   // 0xFFFF: a button held when editing starts is not a press
    const cbm::Input in = ReadInput(k);
    const int r = cbm::Step(c.d, g_row[k], in);
    if (!g_wasEditing[k] || r)
    {
        cbm::RowText(c.d, g_row[k], &ColourName, text, sizeof(text));
        Show(k, text);
        if (!g_wasEditing[k]) Log(">>> carbuilder: player %d is editing (%s)\n", k + 1, text);
    }
    g_wasEditing[k] = true;
    if (r != 2) return;
    c.mask = cbm::Mask(c.d);
    if (g_row[k] == cbm::kRowPaint) Paint(veh, c.d);
    if (c.src == kSrcWorkshop || c.src == kSrcOther)                        // the workshop car's design is kept
    {
        g_store.r[0].on = true; strcpy_s(g_store.r[0].key, "workshop"); g_store.r[0].d = c.d; g_dirty = true;
    }
    Log(">>> carbuilder: player %d: %s -> layers 0x%llX\n", k + 1, text, static_cast<unsigned long long>(c.mask));
}

// ---- 2. once per world update ---------------------------------------------------------------------------
static void TickBody()
{
    if (!g_loaded) { g_loaded = true; LoadFile(); }
    const ULONGLONG now = GetTickCount64();
    const float* ws = g_cfg.workshop;
    // (a) the stands ([diycars] / [sites]): the one at the workshop is the workshop car
    for (int i = 0; i < sitem::kMaxSlots; ++i)
    {
        void* v = si::Veh(si::g_slot[i]);
        if (!IsBuilder(v)) continue;
        if (Car* c = Find(v)) { c->seen = now; continue; }
        const float* sp = si::g_slot[i].stand.pos;
        const float dx = sp[0] - ws[0], dz = sp[2] - ws[2];
        const bool atWorkshop = dx * dx + dz * dz < 9.0f;
        Register(v, atWorkshop ? kSrcWorkshop : kSrcOther, atWorkshop && g_store.r[0].on ? g_store.r[0].d : cbm::Default(),
                 atWorkshop ? "the workshop stand" : "a [sites] stand");
    }
    // (b) the garage bays: a respawned bay car gets its saved design; a builder car standing in its bay is saved
    for (int i = 0; i < garm::kMaxTotal; ++i)
    {
        void* v = si::Veh(gar::g_bay[i]);
        const bool rec = gar::g_store.r[i].on && _stricmp(gar::g_store.r[i].model, cbt::kModelUp) == 0;
        cbm::Rec& mine = g_store.r[1 + i];
        if (!rec && mine.on) { mine = cbm::Rec{}; g_dirty = true; }               // the bay holds another car now
        if (!IsBuilder(v)) continue;
        Car* c = Find(v);
        if (!c) { Register(v, 1 + i, mine.on ? mine.d : cbm::Default(), "a garage bay"); continue; }
        c->seen = now;
        if (rec && gar::g_bay[i].mem.state == sitem::kParked && (!mine.on || !cbm::Same(mine.d, c->d)))
        {
            mine.on = true; cbm::KeyOf(1 + i, mine.key, sizeof(mine.key)); mine.d = c->d; c->src = 1 + i; g_dirty = true;
            Log(">>> carbuilder: the design of the builder car in garage bay %d.%d is kept\n", i / garm::kMaxBays + 1, i % garm::kMaxBays + 1);
        }
    }
    // (c) the players
    for (int k = 0; k < 2; ++k)
    {
        void* v = k == 0 ? ::PlayerVehicle() : ::Player2Vehicle();
        if (!IsBuilder(v)) { InterlockedExchange(&g_cbEditing[k], 0); g_wasEditing[k] = false; g_statsFor[k] = nullptr; continue; }
        Car* c = Find(v);
        if (!c) { Register(v, kSrcOther, cbm::Default(), "a player's car"); c = Find(v); if (!c) continue; }
        c->seen = now;
        Edit(k, v, *c);
        if (g_statsFor[k] != v || g_statsMask[k] != (c->mask ^ (static_cast<uint64_t>(c->d.tune) << 56) ^ (static_cast<uint64_t>(c->d.drive) << 60)))
        {
            g_statsFor[k] = v;
            g_statsMask[k] = c->mask ^ (static_cast<uint64_t>(c->d.tune) << 56) ^ (static_cast<uint64_t>(c->d.drive) << 60);
            ApplyStats(v, c->d, k);
        }
    }
    // forget cars none of the three sources has shown for 5 s (a freed vehicle's pointer may come back as another car)
    for (auto& c : g_car) if (c.veh && now - c.seen > 5000) c = Car{};
    if (g_dirty) { g_dirty = false; SaveFile(); }
}

static void Tick()
{
    if (g_fault || !g_cfg.enable) return;
    __try { TickBody(); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_live, 0);
        InterlockedExchange(&g_fault, 1);
        InterlockedExchange(&g_cbEditing[0], 0); InterlockedExchange(&g_cbEditing[1], 0);
        Log("!!! carbuilder: exception in the update - the builder is off for this session (its cars draw the default design)\n");
    }
    static ULONGLONG lastFaultLog = 0;
    if (g_fault && !lastFaultLog) { lastFaultLog = 1; Log("!!! carbuilder: the layer hook faulted or the update did - off for this session\n"); }
}

// ---- install ---------------------------------------------------------------------------------------------
static void LoadIni(const char* iniPath)
{
    cbm::Load(g_cfg, [&](const char* k, const char* def, char* out, size_t n) { GetPrivateProfileStringA("carbuilder", k, def, out, static_cast<DWORD>(n), iniPath); },
              [&](const char* fmt, auto... a) { Log(fmt, a...); });
}

static void Init(uintptr_t base, const char* iniPath)
{
    LoadIni(iniPath);
    if (!g_cfg.enable) { Log("carbuilder: [carbuilder] enable = 0 - off\n"); return; }
    g_pA.replacement = g_pB.replacement = g_pC.replacement = reinterpret_cast<void*>(&Hook_Stage);
    const bool a = ApplyPatch(base, g_pA), b = ApplyPatch(base, g_pB), c = ApplyPatch(base, g_pC);
    if (a && b && c) InterlockedExchange(&g_live, 1);
    else { RemovePatch(base, g_pA); RemovePatch(base, g_pB); RemovePatch(base, g_pC); InterlockedExchange(&g_fault, 1); }
    Log("carbuilder: layer call sites %s %s %s - %s; workshop (%.2f, %.2f, %.2f) r %.1f, file %s\n", a ? "ok" : "NO", b ? "ok" : "NO", c ? "ok" : "NO",
        g_live ? "builder cars draw their designs" : "NOT installed (builder cars keep the default design)",
        g_cfg.workshop[0], g_cfg.workshop[1], g_cfg.workshop[2], g_cfg.radius, g_cfg.file);
}

static void Uninstall(uintptr_t base)
{
    InterlockedExchange(&g_live, 0);
    InterlockedExchange(&g_cbEditing[0], 0); InterlockedExchange(&g_cbEditing[1], 0);
    RemovePatch(base, g_pA); RemovePatch(base, g_pB); RemovePatch(base, g_pC);
    if (g_dirty) { g_dirty = false; SaveFile(); }
    Log("carbuilder: call sites given back (%llu mask writes this session)\n", static_cast<unsigned long long>(g_hookWrites));
}

} // namespace cb
