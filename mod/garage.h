// =============================================================================================
//  garage.h - [garage1] the player's car garages (Notes\85). The decisions are in garage_model.h (pure;
//  test\garage_harness.cpp); the vehicle state machine of every bay is sites_model.h's and the engine calls
//  are sites.h's (si::World: SpawnAIVehicle, park, pin, fade, weak refs, the facing watchdog), exactly as
//  marina.h's berths. This file adds the bays, the records' file, storing a car the player leaves in a bay
//  and its paint colour.
//
//  How it rides on sites.h - no line of sites.h or marina.h changes: marina.h set si::g_after /
//  g_afterRelease / g_extraBusy / g_extraNear in its static constructor; this file's static constructor runs
//  after it (garage.h is included after marina.h in lcudrive.cpp, one translation unit: in order) and CHAINS
//  them - the previous callback first, then the bays. So the bays tick in the same population-manager update
//  as the stands and the marina, with the same `spawned` flag (one SpawnAIVehicle call per update between
//  them all), the same spawner turn (spt kTurnSites, checked in si::World::Spawn), the same teleport hold, the
//  same story-mission / lcudrive-off rules; a stand never spawns while a bay is spawning or onto a bay's car
//  (g_extraBusy / g_extraNear). si::Release (unhook, a fault in any of this code: RunSites' SEH) reaches
//  Release() here: every bay's car faded unless a player is in it or within 8 u (then it stays, ours no
//  longer), every pin off, every preload and weak ref given back. The file is not touched by a release.
//
//  Engine facts used here:
//    [P] the paint: every ApiVehicleUserData_* vtable has 0x14019A1D0 in slot 8 (24 classes read, CherryPicker
//        .. Emerald, HoveringAircraft 0x140C60F08+0x40 included) = SetColour(ud, bool random, int colour): with
//        random = false and colour 0..26 it stores the index at ud+0x476 (byte) and puts the COLOUR_DUMMY_<name>
//        texture on the vehicle's paint layer (0x1400498F0(render, 0x14, &tex, 1)); a model whose settings have
//        bit 11 (no colour) keeps what it has. ud+0x476 is read back as the colour (movsx at 0x14019A386).
//        The 27 names / their order: the table at 0x141010D60 (garage_model.h ColourName). Called only when the
//        vtable slot really holds that function (else logged once, no colour).
//    [P] the model name: the vehicle definition's name (ReadModelName, the same string every module logs);
//        the model registry lookup 0x140834EA0 compares names with the engine's case-insensitive compare
//        0x1402D9E10 [P], so that name spawns the same model again (checked at store time: a name the registry
//        does not know is not stored).
//    [I] a weak ref to the player's vehicle: the character's own (MC_VEHREF = the cell, MC_VEHBLK = the control
//        block: [blk+4] alive) is the same {cell, ctl} pair SpawnAIVehicle hands back (si::Slot.ref); taking a
//        copy adds one to ctl[0], which ap::DropRef takes off again (and frees the block at 0 - the engine's own
//        release). A car a bay adopts this way is the traffic's or a script's, not registered as ours: if the
//        game culls it, the weak ref dies, the bay goes idle and spawns its registered copy the next time a
//        player is near (sites_model.h "the game removed it").
//  Log lines say "sites[301..324]" for the bays (si::World's numbering: 300 + garage * 6 + bay).
// =============================================================================================
#pragma once
#include "garage_model.h"
#include "sites.h"
#include "marina.h"

namespace gar {

static const uintptr_t FN_SET_COLOUR = 0x19A1D0;     // ApiVehicleUserData vslot 8: (ud, bool random, int colour) -> colour
static const size_t    SLOT_SET_COLOUR = 8;
static const uintptr_t UD_COLOUR = 0x476;            // int8: the colour index 0..26
enum : int { kLog = 300 };
typedef int (*SetColourFn)(uint8_t* ud, bool random, int colour);

struct Ride
{
    ap::WeakRef ref;       // the vehicle this player is in (or just got out of)
    bool  out;             // he got out: the car may still roll into a bay for exitWait s
    float t;
    char  name[48];        // its model name, read while he was in it
    int   cls;             // its vehicle class
};

static si::Slot    g_bay[garm::kMaxTotal] = {};
static garm::Store g_store = {};
static bool        g_loaded = false;
static bool        g_dirty = false;      // a record changed: write the file (once per update at most)
static bool        g_saidColour = false;
static Ride        g_ride[2] = {};
static bool        g_paint[garm::kMaxTotal] = {};   // a fresh spawn of this bay: its stored colour goes on next update
static garm::Config g_cfgSeen = {};      // the [garage] lines the bays were laid out for
static bool        g_checked = false;
// the callbacks marina.h (or whoever came before) installed: called first
static si::AfterFn g_prevAfter = nullptr;
static void (*g_prevRelease)(const Config& cfg, const char* why) = nullptr;
static bool (*g_prevBusy)() = nullptr;
static bool (*g_prevNear)(const float p[3], float r) = nullptr;

// ---- the file --------------------------------------------------------------------------------
static void PathOf(const garm::Config& gc, char* out, size_t cap) { _snprintf_s(out, cap, _TRUNCATE, "%s%s", g_dir, gc.file); }

static void LoadFile(const garm::Config& gc)
{
    char path[MAX_PATH]; PathOf(gc, path, sizeof(path));
    g_store = garm::Store{};
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(">>> garage: no %s yet - every bay is empty\n", path); return; }
    static char buf[16384];
    DWORD got = 0;
    const BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(h);
    buf[ok ? got : 0] = 0;
    int bad = 0;
    const int n = garm::ParseStore(buf, g_store, &bad);
    Log(">>> garage: %s - %d stored vehicle(s)%s\n", path, n, bad ? " (some lines were not understood and are ignored)" : "");
    for (int i = 0; i < garm::kMaxTotal; ++i)
        if (g_store.r[i].on)
            Log(">>> garage:   bay %d.%d = %s, %s\n", i / garm::kMaxBays + 1, i % garm::kMaxBays + 1, g_store.r[i].model,
                garm::ColourName(g_store.r[i].colour));
}

// Written whole to <file>.tmp, then moved over the file (MoveFileEx REPLACE | WRITE_THROUGH): a crash mid-write
// leaves the old file. The first write of a session keeps the previous file as <file>.bak.
static void SaveFile(const garm::Config& gc)
{
    static char text[16384];
    const int n = garm::FormatStore(g_store, gc, text, sizeof(text));
    if (n < 0) { Log(">>> garage: the records do not fit the file buffer - not saved\n"); return; }
    char path[MAX_PATH], tmp[MAX_PATH], bak[MAX_PATH];
    PathOf(gc, path, sizeof(path));
    _snprintf_s(tmp, sizeof(tmp), _TRUNCATE, "%s.tmp", path);
    _snprintf_s(bak, sizeof(bak), _TRUNCATE, "%s.bak", path);
    static bool backedUp = false;
    if (!backedUp) { backedUp = true; CopyFileA(path, bak, FALSE); }    // no file yet: nothing to keep
    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log(">>> garage: cannot write %s (error %lu) - not saved\n", tmp, GetLastError()); return; }
    DWORD put = 0;
    const BOOL ok = WriteFile(h, text, static_cast<DWORD>(n), &put, nullptr) && put == static_cast<DWORD>(n) && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        Log(">>> garage: writing %s failed (error %lu) - not saved\n", path, GetLastError());
        DeleteFileA(tmp);
        return;
    }
    Log(">>> garage: saved %s\n", path);
}

// ---- the vehicle ------------------------------------------------------------------------------
static int ReadColour(void* veh)
{
    uint8_t* ud = VehicleUserData(veh);
    if (!ud) return -1;
    void** vt = At<void**>(ud, 0);
    if (!PtrOk(vt) || reinterpret_cast<uintptr_t>(vt[SLOT_SET_COLOUR]) != g_base + FN_SET_COLOUR) return -1;
    const int c = At<int8_t>(ud, UD_COLOUR);
    return c >= 0 && c < garm::kColours ? c : -1;
}

static void SetColour(void* veh, int colour, int idx)
{
    if (colour < 0 || colour >= garm::kColours) return;
    uint8_t* ud = VehicleUserData(veh);
    if (!ud) return;
    void** vt = At<void**>(ud, 0);
    if (!PtrOk(vt) || reinterpret_cast<uintptr_t>(vt[SLOT_SET_COLOUR]) != g_base + FN_SET_COLOUR)
    {
        if (!g_saidColour) { g_saidColour = true; Log(">>> garage: this vehicle's user data has no SetColour in slot 8 - colours are not restored\n"); }
        return;
    }
    const int got = reinterpret_cast<SetColourFn>(vt[SLOT_SET_COLOUR])(ud, false, colour);
    Log(">>> sites[%d]: painted %s (%s)\n", kLog + idx + 1, garm::ColourName(colour), got == colour ? "taken" : "this model keeps its own colour");
}

static bool Known(const char* name)
{
    int cls = -1, type = -1;
    const int model = wd::g_modelId(*reinterpret_cast<void**>(g_base + wd::RVA_MODEL_REG), name);
    return model >= 0 && wd::g_classType(wd::H(name), &cls, &type);
}

static void* PlayerVeh(int k) { return k == 0 ? ::PlayerVehicle() : ::Player2Vehicle(); }

// A weak ref of our own to the vehicle player k is in (see the head of this file).
static bool TakeRef(int k, void* v, ap::WeakRef& out)
{
    uint8_t* ch = wd::RawPlayer(k);
    if (!PtrOk(ch)) return false;
    void** cell = At<void**>(ch, eng::MC_VEHREF);
    int32_t* ctl = At<int32_t*>(ch, eng::MC_VEHBLK);
    if (!PtrOk(cell) || !PtrOk(ctl) || ctl[1] <= 0 || *cell != v) return false;
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(ctl));
    out.cell = cell; out.ctl = ctl;
    return true;
}
static void* RefVeh(const ap::WeakRef& r)
{
    if (!PtrOk(r.ctl) || !PtrOk(r.cell) || r.ctl[1] <= 0) return nullptr;
    void* v = *r.cell;
    return PtrOk(v) ? v : nullptr;
}

// ---- the bays -----------------------------------------------------------------------------------
static bool Spawning()
{
    if (g_prevBusy && g_prevBusy()) return true;
    for (const auto& s : g_bay) if (s.mem.state == sitem::kSpawning) return true;
    return false;
}

static bool Near(const float p[3], float r)
{
    if (g_prevNear && g_prevNear(p, r)) return true;
    float v[3];
    for (const auto& s : g_bay) if (void* x = si::Veh(s)) if (ap::VehPos(x, v) && ap::Dist2(v, p) < r) return true;
    return false;
}

static sitem::Params ParamsOf(const Config& cfg)
{
    sitem::Params p;
    p.nearU = cfg.sites_near; p.farU = cfg.sites_far; p.leaveU = cfg.sites_leave;
    p.park = sitem::ParkKind(sitem::kCar, cfg.sites_park);
    p.onStandU = cfg.garage.bayR + 0.5f;     // back in its bay = parked again (and never counted away while it stands there)
    return p;
}

static void FactsOf(const si::Slot& s, int idx, void* veh, const float pp[2][3], const bool ppOk[2], const sitem::Params& p, float dt,
                    bool live, bool world, bool mission, bool settling, void* pm, bool spawned, sitem::Facts& f)
{
    f = sitem::Facts{};
    si::Look(s, veh, pp, ppOk, p, f);
    f.dt = dt; f.on = live; f.world = world; f.samePm = pm == s.spawnPm; f.mission = mission; f.settling = settling;
    for (int k = 0; k < 2; ++k) if (ppOk[k] && ap::Dist2(pp[k], s.stand.pos) < p.clearU) f.someoneClose = true;
    float v[3];
    for (const auto& o : si::g_slot) if (void* x = si::Veh(o)) if (ap::VehPos(x, v) && ap::Dist2(v, s.stand.pos) < p.clearU) f.someoneClose = true;
    if (g_prevNear && g_prevNear(s.stand.pos, p.clearU)) f.someoneClose = true;        // the marina's boats
    for (int j = 0; j < garm::kMaxTotal; ++j)                                         // another bay's car left in this one
        if (j != idx) if (void* x = si::Veh(g_bay[j])) if (ap::VehPos(x, v) && ap::Dist2(v, s.stand.pos) < p.clearU) f.someoneClose = true;
    for (int k = 0; k < 2; ++k)                                                       // a car a player just left in it (not ours yet)
        if (void* x = RefVeh(g_ride[k].ref)) if (x != veh && ap::VehPos(x, v) && ap::Dist2(v, s.stand.pos) < p.clearU) f.someoneClose = true;
    f.speed = veh ? ap::Speed(veh) : 0.0f;
    int hc = 1, hm = 1;
    f.wrecked = veh && vd::Health(veh, hc, hm) && hc < 1;
    float nose[2], dir[2];
    sitem::HeadingDir(s.stand.heading, dir);
    if (veh && ap::Nose(veh, nose)) { f.facingKnown = true; f.facingDot = nose[0] * dir[0] + nose[1] * dir[1]; }
    f.hold = spawned || (g_prevBusy && g_prevBusy());
    for (const auto& o : si::g_slot) if (o.mem.state == sitem::kSpawning) f.hold = true;
    for (int j = 0; j < garm::kMaxTotal; ++j) if (j != idx && g_bay[j].mem.state == sitem::kSpawning) f.hold = true;
}

static void ClearSlot(si::Slot& s)
{
    s.stand = sitem::Stand{}; s.sendSet = false; s.bad = false; s.said = false; s.name[0] = 0;
    s.spawnPm = nullptr; s.pinned = false; s.preloaded = false; s.ref = ap::WeakRef{};
    sitem::Reset(s.mem);
    const int i = static_cast<int>(&s - g_bay);
    if (i >= 0 && i < garm::kMaxTotal) g_paint[i] = false;
}

// Let go of bay i's vehicle WITHOUT fading it (it was driven off by its player and now another car takes the
// bay, or it moves to another bay): unparked, unpinned, the weak ref dropped - just a car again.
static void LetGo(int i, const Config& cfg, const char* why)
{
    si::Slot& s = g_bay[i];
    if (s.mem.state == sitem::kSpawning) { bool sp = false; si::World w = { nullptr, nullptr, &cfg, &s, kLog + i, &sp }; w.AbandonSpawn(); }
    if (void* v = si::Veh(s))
    {
        si::Pin(s, v, false, cfg);
        if (s.mem.state == sitem::kParked) ap::Park(v, false);
        Log(">>> sites[%d]: %s - the car is not this bay's any more\n", kLog + i + 1, why);
    }
    ap::DropRef(s.ref);
    ClearSlot(s);
}

static void ReleaseAll(const Config& cfg, const char* why)
{
    for (int i = 0; i < garm::kMaxTotal; ++i)
    {
        if (si::Busy(g_bay[i])) si::ReleaseSlot(g_bay[i], kLog + i, cfg, why);
        ClearSlot(g_bay[i]);
    }
    for (auto& r : g_ride) { ap::DropRef(r.ref); r = Ride{}; }
}

// The car player k left: try the bays (the "store" of garage_model.h). true = done with it (stored, refused for
// good, or in no bay any more and not rolling); false = look again next tick.
static bool TryStore(int k, Ride& r, const Config& cfg, bool mission)
{
    const garm::Config& gc = cfg.garage;
    void* v = RefVeh(r.ref);
    if (!v) return true;                                                       // gone
    float vp[3];
    if (!ap::VehPos(v, vp)) return true;
    const int target = garm::BayAt(gc, vp, gc.bayR);
    if (target < 0) return false;                                              // not in a bay (yet: it may roll in)
    if (ap::Speed(v) > gc.stillV) return false;                                // still rolling
    int from = -1;
    for (int j = 0; j < garm::kMaxTotal; ++j) if (si::Veh(g_bay[j]) == v) { from = j; break; }
    const si::Slot& t = g_bay[target];
    garm::BayView view{};
    view.rec = g_store.r[target].on;
    view.state = t.mem.state;
    void* tv = si::Veh(t);
    view.haveVeh = tv != nullptr;
    float tp[3];
    view.vehOnBay = tv && ap::VehPos(tv, tp) && ap::Dist2(tp, t.stand.on ? t.stand.pos : vp) < gc.bayR + 0.5f;
    view.vehIsCar = tv == v;
    const int act = garm::Decide(target, from, view);
    const int g = target / garm::kMaxBays, b = target % garm::kMaxBays;
    if (act == garm::kOwn) return true;                                       // sites_model.h parks it again
    if (act == garm::kBusy)
    {
        Log(">>> garage: player %d left %s in %s bay %d - %s, nothing stored\n", k + 1, r.name, gc.g[g].label, b + 1, garm::ActName(act));
        return true;
    }
    int hc = 1, hm = 1;
    const bool wrecked = vd::Health(v, hc, hm) && hc < 1;
    const char* why = nullptr;
    if (!garm::Storable(r.name, r.cls, wrecked, mission, &why) || (!Known(r.name) && (why = "the game cannot spawn it by its name") != nullptr))
    {
        Log(">>> garage: player %d left %s in %s bay %d - not stored: %s\n", k + 1, r.name[0] ? r.name : "a vehicle", gc.g[g].label, b + 1, why);
        return true;
    }
    // kTake: the bay is this car's from now on
    if (si::Busy(g_bay[target]) || g_store.r[target].on)
    {
        if (g_store.r[target].on) Log(">>> garage: %s bay %d - %s (%s) is replaced\n", gc.g[g].label, b + 1, g_store.r[target].model,
                                      garm::ColourName(g_store.r[target].colour));
        // its old car is out somewhere (Decide: not on the bay): faded unless a player is in it or within 8 u (then it
        // stays, unparked, ours no longer) - sites.h's own release, so no registered car is left behind for good
        if (si::Busy(g_bay[target])) si::ReleaseSlot(g_bay[target], kLog + target, cfg, "replaced by the car the player left in its bay");
        ClearSlot(g_bay[target]);
    }
    if (from >= 0)
    {
        Log(">>> garage: it was %s bay %d's car - that bay is empty now\n", gc.g[from / garm::kMaxBays].label, from % garm::kMaxBays + 1);
        LetGo(from, cfg, "moved to another bay");
        g_store.r[from] = garm::Rec{};
    }
    garm::Rec& rec = g_store.r[target];
    rec = garm::Rec{};
    rec.on = true;
    strcpy_s(rec.model, r.name);
    rec.colour = ReadColour(v);
    si::Slot& s = g_bay[target];
    ClearSlot(s);
    s.stand = garm::StandOf(gc, g, b, rec);
    s.ref = r.ref; r.ref = ap::WeakRef{};                                       // the ride's ref is the bay's now
    strcpy_s(s.name, rec.model); s.said = true;
    s.mem.state = sitem::kAway;                                                // on its stand and still -> parked + pinned next tick
    s.mem.turnTries = 2;                                                       // the facing watchdog is for fresh spawns, not for this
    g_paint[target] = false;
    g_dirty = true;
    Log(">>> garage: player %d stored %s (%s) in %s bay %d\n", k + 1, rec.model, garm::ColourName(rec.colour), gc.g[g].label, b + 1);
    return true;
}

static bool SameCfg(const garm::Config& a, const garm::Config& b)
{
    if (a.spacing != b.spacing) return false;
    for (int i = 0; i < garm::kMaxGarages; ++i)
    {
        const auto &x = a.g[i], &y = b.g[i];
        if (x.on != y.on) return false;
        if (x.on && (x.bays != y.bays || x.heading != y.heading || x.pos[0] != y.pos[0] || x.pos[1] != y.pos[1] || x.pos[2] != y.pos[2])) return false;
    }
    return true;
}

// once per world update, after si::Tick's stands and whatever rode on it before (see the head of this file)
static void Tick(void* pm, void* lvl, float dt, const Config& cfg, bool on, bool world, bool mission,
                 const float pp[2][3], const bool ppOk[2], bool& spawned, bool settling)
{
    if (g_prevAfter) g_prevAfter(pm, lvl, dt, cfg, on, world, mission, pp, ppOk, spawned, settling);
    const garm::Config& gc = cfg.garage;
    const bool live = on && gc.enable && cfg.sites_enable;
    if (!g_loaded) { g_loaded = true; LoadFile(gc); g_cfgSeen = gc; }
    if (!g_checked)
    {
        g_checked = true;
        const int c = garm::Crowded(gc, cfg.sites_stand, sitem::kMaxSlots, 4.0f);
        if (c >= 0) Log(">>> garage: %s bay %d is less than 4 u from another bay or a [sites] stand - their cars would meet\n",
                        gc.g[c / garm::kMaxBays].label, c % garm::kMaxBays + 1);
    }
    if (!SameCfg(g_cfgSeen, gc))                                               // [garage] changed (ini reload): every bay laid out again
    {
        for (int i = 0; i < garm::kMaxTotal; ++i) if (si::Busy(g_bay[i])) si::ReleaseSlot(g_bay[i], kLog + i, cfg, "[garage] was changed");
        for (auto& s : g_bay) ClearSlot(s);
        g_cfgSeen = gc;
    }
    // ---- the riders: who is in what, and the car each one just left
    for (int k = 0; k < 2; ++k)
    {
        Ride& r = g_ride[k];
        void* v = live && world ? PlayerVeh(k) : nullptr;
        if (v)
        {
            if (RefVeh(r.ref) != v || r.out)
            {
                ap::DropRef(r.ref); r = Ride{};
                if (TakeRef(k, v, r.ref))
                {
                    char nm[64];
                    if (!ReadModelName(At<void*>(v, eng::VEH_DEF), nm, sizeof(nm))) nm[0] = 0;
                    strncpy_s(r.name, nm, _TRUNCATE);
                    r.cls = At<int32_t>(v, eng::VEH_CLASS);
                }
            }
            continue;
        }
        if (!PtrOk(r.ref.ctl)) continue;
        if (!live || !world) { ap::DropRef(r.ref); r = Ride{}; continue; }
        if (!r.out) { r.out = true; r.t = 0.0f; }
        r.t += dt;
        if (settling) continue;
        if (TryStore(k, r, cfg, mission) || r.t > gc.exitWait) { ap::DropRef(r.ref); r = Ride{}; }
    }
    // ---- the bays: stands of their own (as marina.h's berths)
    for (int g = 0; g < garm::kMaxGarages; ++g)
        for (int b = 0; b < garm::kMaxBays; ++b)
        {
            const int i = garm::Flat(g, b);
            si::Slot& s = g_bay[i];
            const sitem::Stand want = garm::StandOf(gc, g, b, g_store.r[i]);
            if (!sitem::SameStand(s.stand, want))
            {
                if (si::Busy(s)) si::ReleaseSlot(s, kLog + i, cfg, "this bay was emptied or changed");
                ClearSlot(s);
                s.stand = want;
            }
            if (!s.stand.on) continue;
            void* veh = si::Veh(s);
            const sitem::Params p = ParamsOf(cfg);
            sitem::Facts f;
            FactsOf(s, i, veh, pp, ppOk, p, dt, live, world, mission, settling, pm, spawned, f);
            si::World w = { pm, lvl, &cfg, &s, kLog + i, &spawned };
            const int before = s.mem.state;
            s.fellBack = false;
            sitem::Tick(w, s.mem, p, f);
            const int after = s.mem.state;
            // a fresh one: its stored paint, one update after the spawn (the vehicle has had a frame of its own first)
            if (g_paint[i]) { g_paint[i] = false; if (void* nv = si::Veh(s)) SetColour(nv, g_store.r[i].colour, i); }
            if (before == sitem::kSpawning && after == sitem::kParked && g_store.r[i].colour >= 0) g_paint[i] = true;
            if (garm::DropOnWreck(gc, before, after))
            {
                Log(">>> garage: %s bay %d's %s was wrecked - the bay is empty ([garage] keep_wrecked = 0)\n", gc.g[g].label, b + 1, g_store.r[i].model);
                g_store.r[i] = garm::Rec{};
                g_dirty = true;
            }
        }
    if (g_dirty) { g_dirty = false; SaveFile(gc); }
}

static void Release(const Config& cfg, const char* why)
{
    if (g_prevRelease) g_prevRelease(cfg, why);
    ReleaseAll(cfg, why);
    if (g_dirty) { g_dirty = false; SaveFile(cfg.garage); }
}

static struct Hook
{
    Hook()
    {
        g_prevAfter = si::g_after;     si::g_after = &Tick;
        g_prevRelease = si::g_afterRelease; si::g_afterRelease = &Release;
        g_prevBusy = si::g_extraBusy;  si::g_extraBusy = &Spawning;
        g_prevNear = si::g_extraNear;  si::g_extraNear = &Near;
    }
} g_hook;

} // namespace gar
