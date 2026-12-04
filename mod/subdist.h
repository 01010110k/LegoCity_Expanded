// =============================================================================================
//  subdist.h - [subdist1] named sub-districts on the mod's land, shown the way the game shows places
//  (Notes 88).
//
//  1. ENTRY BANNER. HUD\HUDMain.baml ships a per-player "Area/Monument Name Text" element,
//     textAreaNameP1 / textAreaNameP2 [P the baml bytes]. The HUD binds it as widget type 1 of each
//     player's HUD component (binding tables 0x140C71460 / 0x140C72970, entry 3, type 1; binder
//     0x14020CE60 / 0x14020CF50 -> 0x140205390) [P], and retail code only ever HIDES it (0x14020E449,
//     when the HUD is shown) or carries its text over a layout swap (0x14020E9C0 loop) - nothing in
//     the exe shows it [P: every caller of the timed-text call 0x140205B20 checked]. So the game has
//     a district / monument banner it never uses. We show it through the game's own timed-text call:
//     0x140205B20(comp, 1, text, 2 = force, seconds) [P: widget visible test 0x140203C50, show
//     0x140204170 (+0xA0 = seconds), text 0x1401E9580 (copies)], comp = the player's HUD block
//     (0x14183D000 + slot * 0xE0) +0x88 [P 0x14010CF8F, 0x1402098E6]. Read-only otherwise: the
//     district manager (unlocks, map fog, stats: 0x1400CB6A0) is never called or written; the stock
//     district's NAME comes from its record (0x1400CAD40 -> rec, text 0x140242A90(rec)) [P].
//  2. LOCATION LINE. labels1 (maplabels.h LabelPost) asks ml::g_lineKey / ml::g_lineText, set here:
//     on the mod's land the line reads "Sub-district, District" ([subdist] line = 1).
//  3. RADIO. gsnd::Where / WhereOnFoot call NoteRadio(pos): rd::g_areaFill / rd::g_subFill = the
//     labels1 district's and the sub-district's {district} ids, so a news render tagged
//     district:<id> airs there (radio_model.h PickNews). No new audio is made here.
//  Game thread only (PMThunk / the radio's Where). One SEH latch: a fault = off for the session.
//  [subdist] enable / banner / stock / subs / seconds / dwell_ms / repeat_s / on_start / line / radio.
// =============================================================================================
#pragma once
#include "subdist_model.h"

namespace sd {

static const uintptr_t RVA_HUDBLK = 0x183D000, HUDBLK_STRIDE = 0xE0, HUDBLK_SHOWN = 0x18, HUDBLK_COMP = 0x88;
static const uintptr_t COMP_WIDGETS = 0x40, COMP_NWIDGETS = 0x24;
static const uint32_t  WIDGET_AREANAME = 1;
static const uintptr_t FN_SHOWTEXT = 0x205B20;                 // (comp, type, text, flags, seconds)
static const uintptr_t FN_RECTEXT  = 0x242A90;                 // (district record) -> text (the "missing" sentinel if none)
static const uintptr_t RVA_DISTRICTS = 0x17ECA20, FN_DISTRICT = 0xCAD40, DIST_RECS = 0xE0, DIST_REC = 0x28;
static const uintptr_t CH_POS = 0xA8;
static const uintptr_t RVA_BIND_P1 = 0xC71A78, RVA_BIND_P2 = 0xC72F88;  // binding entries {type 1, "textAreaNameP1/2"}

typedef void (*ShowTextFn)(void* comp, uint32_t type, const char* text, uint8_t flags, float seconds);
typedef const char* (*RecTextFn)(void* rec);
typedef uint8_t* (*DistrictRecFn)(void* sys, void* cell);

struct Settings
{
    bool   enable = true, banner = true, radio = true;
    int    line = 1;                                         // 0 district, 1 "Sub, District", 2 sub alone
    float  seconds = 4.0f;
    sdm::Params p;
};
static Settings g_set;
static uintptr_t g_b = 0;
static volatile LONG g_fault = 0;
static sdm::Slot g_slot[2];
static ULONGLONG g_lastTick[2] = {};
static struct Pending { bool on; char text[96]; ULONGLONG until; } g_pend[2] = {};
static char g_lineBuf[128];
static bool g_firstLogged = false;

static double NowS() { return GetTickCount64() / 1000.0; }

static const char* GameText(const char* key, const char* en)
{
    __try
    {
        const char* s = reinterpret_cast<ml::TextLookupFn>(g_b + ml::FN_TEXTLOOKUP)(key, nullptr);
        s = mlg::TableText(s, *reinterpret_cast<const char* const*>(g_b + ml::RVA_TEXTMISSING));
        return s ? s : en;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return en; }
}
static const char* SubText(int i) { return GameText(sdt::kSubs[i].key, sdt::kSubs[i].en); }

// the streaming cell under a point (as ml::CellNameAt, but the cell itself: the stock record needs it)
static uint8_t* CellAt(const float* p3)
{
    uint8_t* l = *reinterpret_cast<uint8_t**>(g_b + ml::RVA_LEVELGRID);
    if (!PtrOk(l)) return nullptr;
    uint8_t* a = At<uint8_t*>(l, 0x178);
    uint8_t* bb = PtrOk(a) ? At<uint8_t*>(a, 0x98) : nullptr;
    if (!PtrOk(bb)) return nullptr;
    void* grid = reinterpret_cast<ml::GridFn2>(g_b + ml::FN_GRID)(bb);
    if (!PtrOk(grid)) return nullptr;
    alignas(16) float p[4] = { p3[0], p3[1], p3[2], 1.0f };
    uint8_t* cell = static_cast<uint8_t*>(reinterpret_cast<ml::CellFn2>(g_b + ml::FN_CELL)(grid, p, nullptr));
    return PtrOk(cell) ? cell : nullptr;
}

// where a point is: labels1's district (or -1), the stock record + its index (or null / -1)
static void Where(const float* p3, int& mod, uint8_t*& rec, int& stockIdx)
{
    mod = -1; rec = nullptr; stockIdx = -1;
    uint8_t* cell = CellAt(p3);
    const char* name = cell ? At<const char*>(cell, ml::CELL_NAME) : nullptr;
    if (name && !PtrOk(name)) name = nullptr;
    mod = mlm::Classify(name, p3[0], p3[1], p3[2]);
    if (mod >= 0 || !cell) return;
    uint8_t* sys = *reinterpret_cast<uint8_t**>(g_b + RVA_DISTRICTS);
    if (!PtrOk(sys)) return;
    rec = reinterpret_cast<DistrictRecFn>(g_b + FN_DISTRICT)(sys, cell);
    if (!PtrOk(rec)) { rec = nullptr; return; }
    const intptr_t d = (rec - (sys + DIST_RECS)) / static_cast<intptr_t>(DIST_REC);
    stockIdx = (d >= 0 && d < sdm::kStockCount) ? static_cast<int>(d) : -1;
}

// ---- the location line (called by maplabels.h LabelPost through ml::g_lineKey / g_lineText) ----------------
static int LineKey(int d, const float* pos4)
{
    if (g_fault || !g_set.enable || g_set.line == 0) return d * 128;
    return sdm::LineKey(d, pos4[0], pos4[2], true);
}
static const char* LineText(int d, const char* districtText, const float* pos4)
{
    if (g_fault || !g_set.enable || g_set.line == 0) return districtText;
    const int s = sdm::FindSub(pos4[0], pos4[2]);
    if (s < 0) return districtText;
    (void)d;                                                // the sub-district names its own district
    const char* parent = ml::Text(sdt::kSubs[s].parent);
    return sdm::Compose(g_set.line, SubText(s), parent, g_lineBuf, sizeof(g_lineBuf));
}

// ---- the radio (game thread, from gsnd::Where / WhereOnFoot) -----------------------------------------------
static void NoteRadio(const float* p3)
{
    if (g_fault || !g_set.enable || !g_set.radio) return;
    __try
    {
        int mod; uint8_t* rec; int si;
        Where(p3, mod, rec, si);
        int sub = mod >= 0 ? sdm::FindSub(p3[0], p3[2]) : -1;
        const int par = sub >= 0 ? sdt::kSubs[sub].parent : mod;
        rd::g_areaFill = (par >= 0 && par < sdt::kParentCount) ? sdt::kParentFill[par] : nullptr;
        rd::g_subFill = sub >= 0 ? sdt::kSubs[sub].fill : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_fault, 1);
        rd::g_areaFill = nullptr; rd::g_subFill = nullptr;
        Log("!!! subdist: exception in the radio's place lookup - sub-districts off for this session\n");
    }
}

// ---- the banner -----------------------------------------------------------------------------------------------
// the player's HUD component when its area-name widget is bound and the HUD is up; else null
static void* BannerComp(int slot)
{
    uint8_t* blk = reinterpret_cast<uint8_t*>(g_b + RVA_HUDBLK + slot * HUDBLK_STRIDE);
    if (!At<uint8_t>(blk, HUDBLK_SHOWN)) return nullptr;                    // the HUD is hidden (script / cutscene)
    uint8_t* comp = At<uint8_t*>(blk, HUDBLK_COMP);
    if (!PtrOk(comp)) return nullptr;
    void** w = At<void**>(comp, COMP_WIDGETS);
    if (!PtrOk(w) || At<uint32_t>(comp, COMP_NWIDGETS) <= WIDGET_AREANAME) return nullptr;
    return PtrOk(w[WIDGET_AREANAME]) ? comp : nullptr;
}

static bool CanShowNow()
{
    uint8_t* game = *reinterpret_cast<uint8_t**>(g_b + ml::RVA_GAME);
    if (!PtrOk(game) || At<uint8_t>(game, ml::GAME_INCITY) == 0) return false;   // an interior
    if (rd::g_hold) return false;                                                  // a cutscene / the Backrooms
    if (rd::g_pauseByte && *rd::g_pauseByte) return false;                         // the pause menu
    return true;
}

static void TryShow(int slot)
{
    Pending& q = g_pend[slot];
    if (!q.on) return;
    if (GetTickCount64() > q.until) { q.on = false; return; }                     // too late: dropped
    if (!CanShowNow()) return;
    void* comp = BannerComp(slot);
    if (!comp) return;
    reinterpret_cast<ShowTextFn>(g_b + FN_SHOWTEXT)(comp, WIDGET_AREANAME, q.text, 2, g_set.seconds);
    q.on = false;
    Log("    subdist: P%d banner \"%s\" (%.1f s)\n", slot + 1, q.text, g_set.seconds);
    if (!g_firstLogged) { g_firstLogged = true; Log(">>> subdist: first entry banner shown through the game's area-name text\n"); }
}

static void Queue(int slot, const char* text)
{
    Pending& q = g_pend[slot];
    strncpy_s(q.text, text, _TRUNCATE);
    q.until = GetTickCount64() + 6000;                                             // shown within 6 s or not at all
    q.on = true;
}

static void SlotTick(int slot, const float* p3)
{
    const ULONGLONG t = GetTickCount64();
    if (t - g_lastTick[slot] >= 250)                                               // 4 Hz is plenty for a name
    {
        g_lastTick[slot] = t;
        int mod; uint8_t* rec; int si;
        Where(p3, mod, rec, si);
        int place, sub;
        sdm::Resolve(mod, si, p3[0], p3[2], place, sub);
        const int k = sdm::Step(g_slot[slot], place, sub, NowS(), g_set.p);
        if (k == sdm::kShowSub) Queue(slot, SubText(sub));
        else if (k == sdm::kShowPlace)
        {
            if (place >= sdm::kModBase) Queue(slot, ml::Text(place - sdm::kModBase));
            else if (rec)
            {
                const char* s = reinterpret_cast<RecTextFn>(g_b + FN_RECTEXT)(rec);
                const char* missing = *reinterpret_cast<const char* const*>(g_b + ml::RVA_TEXTMISSING);
                if (PtrOk(s) && s != missing && s[0]) Queue(slot, s);
            }
        }
    }
    TryShow(slot);
}

// once per world update (PMThunk): ch / veh of g_players[0] / [1] (null = not playing). The HUD slot of a
// character is its index in that list [P 0x14010FCF0: 0x1406782C0(players, i) == ch -> i, i < 2].
static void Tick(uint8_t* const ch[2], void* const veh[2])
{
    if (g_fault || !g_set.enable || !g_set.banner) return;
    __try
    {
        for (int i = 0; i < 2; ++i)
        {
            if (!PtrOk(ch[i])) continue;
            const int slot = i;
            float p[3];
            uint8_t* inst = PtrOk(veh[i]) ? At<uint8_t*>(veh[i], eng::VEH_INSTANCE) : nullptr;
            uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
            const uint8_t* src = PtrOk(body) ? body + eng::BODY_POS : ch[i] + CH_POS;
            for (int k = 0; k < 3; ++k) p[k] = At<float>(const_cast<uint8_t*>(src), 4 * k);
            if (!IsFin(p[0]) || !IsFin(p[1]) || !IsFin(p[2])) continue;
            SlotTick(slot, p);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_fault, 1);
        rd::g_areaFill = nullptr; rd::g_subFill = nullptr;
        Log("!!! subdist: exception in the banner - sub-districts off for this session (the game's HUD is untouched)\n");
    }
}

// this exe's bytes where we call / read [P LEGOLCUR_DX11.exe, the Steam build these notes are about]: another build
// = no banner (the location line and the radio ids do not call the game and stay on)
static bool ExeMatches(uintptr_t base)
{
    static const uint8_t kShow[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x6C, 0x24, 0x20, 0x56, 0x41, 0x54 };
    static const uint8_t kRec[]  = { 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x09, 0xE8 };
    static const uint8_t kDist[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0xCA, 0xE8 };
    static const uint8_t kBind1[] = { 0x01, 0, 0, 0, 't', 'e', 'x', 't', 'A', 'r', 'e', 'a', 'N', 'a', 'm', 'e', 'P', '1', 0 };
    static const uint8_t kBind2[] = { 0x01, 0, 0, 0, 't', 'e', 'x', 't', 'A', 'r', 'e', 'a', 'N', 'a', 'm', 'e', 'P', '2', 0 };
    __try
    {
        return !std::memcmp(reinterpret_cast<const void*>(base + FN_SHOWTEXT), kShow, sizeof(kShow)) &&
               !std::memcmp(reinterpret_cast<const void*>(base + FN_RECTEXT), kRec, sizeof(kRec)) &&
               !std::memcmp(reinterpret_cast<const void*>(base + FN_DISTRICT), kDist, sizeof(kDist)) &&
               !std::memcmp(reinterpret_cast<const void*>(base + RVA_BIND_P1), kBind1, sizeof(kBind1)) &&   // the HUD's
               !std::memcmp(reinterpret_cast<const void*>(base + RVA_BIND_P2), kBind2, sizeof(kBind2));     // type-1 widgets
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static float IniFloat(const char* iniPath, const char* key, float def)
{
    char b[32];
    GetPrivateProfileStringA("subdist", key, "", b, sizeof(b), iniPath);
    if (!b[0]) return def;
    const float v = static_cast<float>(atof(b));
    return IsFin(v) ? v : def;
}

static void Init(uintptr_t base, const char* iniPath)
{
    g_b = base;
    Settings& s = g_set;
    s.enable  = GetPrivateProfileIntA("subdist", "enable", 1, iniPath) != 0;
    s.banner  = GetPrivateProfileIntA("subdist", "banner", 1, iniPath) != 0;
    s.radio   = GetPrivateProfileIntA("subdist", "radio", 1, iniPath) != 0;
    s.line    = GetPrivateProfileIntA("subdist", "line", 1, iniPath);
    if (s.line < 0 || s.line > 2) s.line = 1;
    s.p.stock   = GetPrivateProfileIntA("subdist", "stock", 1, iniPath) != 0;
    s.p.subs    = GetPrivateProfileIntA("subdist", "subs", 1, iniPath) != 0;
    s.p.onStart = GetPrivateProfileIntA("subdist", "on_start", 0, iniPath) != 0;
    s.seconds = IniFloat(iniPath, "seconds", 4.0f);
    if (s.seconds < 1.0f) s.seconds = 1.0f;
    if (s.seconds > 15.0f) s.seconds = 15.0f;
    int dw = GetPrivateProfileIntA("subdist", "dwell_ms", 800, iniPath);
    s.p.dwell = (dw < 0 ? 0 : dw > 10000 ? 10000 : dw) / 1000.0;
    int rp = GetPrivateProfileIntA("subdist", "repeat_s", 45, iniPath);
    s.p.repeat = rp < 0 ? 0 : rp;
    if (!s.enable)
    {
        Log("subdist: off ([subdist] enable = 0)\n");
        return;
    }
    ml::g_lineKey = &LineKey;
    ml::g_lineText = &LineText;
    if (s.banner && !ExeMatches(base))
    {
        s.banner = false;
        Log("!!! subdist: this exe's HUD / district code is not the one subdist1 was made for - no entry banner\n");
    }
    Log("subdist: %d sub-districts; banner %s (stock districts %s, %.1f s, dwell %d ms, repeat %d s), "
        "location line %s, radio ids %s\n", sdt::kSubCount, s.banner ? "on" : "off", s.p.stock ? "too" : "no",
        s.seconds, dw, rp, s.line == 0 ? "district only" : s.line == 1 ? "\"Sub, District\"" : "sub alone",
        s.radio ? "on" : "off");
}

}  // namespace sd
