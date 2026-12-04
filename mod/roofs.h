// =============================================================================================
//  roofs.h - [rooftops1] the rooftop venues on the stock city towers (Notes 108; data
//  roofs_table.h = World\rooftops\venues.py; logic roofs_model.h).
//    BANNER  the venue's name through the game's own area-name text: sd::Queue (subdist.h) - a
//            roof is named only up there (box + height band), the street below keeps its name.
//    LIFTS   on foot, 1.2 s on a lift pad (the timetable board at the tower's foot / the cabin's
//            striped pad on the roof) = taken to the other end with the game's own
//            Character_Teleport (br::FN_TELEPORT, the recipe of backrooms.h / wanted_busted.h),
//            heading set out of the cabin, velocity zeroed. Both ends are in the same streaming
//            areas (the venue's collision cell is bound within one square), so nothing waits to
//            load. Not during a story mission, a cutscene, the Backrooms or while lcudrive is off.
//    DANCE   Club Apex: while a player is nearby the lit floor the game's own "DanceDance" crowd hook
//            (lf::Dance, Notes 46) is sent round the floor every 25 s - RunLife asks TakeDance().
//  Game thread only (RunSubdist / RunLife). One SEH latch: a fault = off for the session.
//  [rooftops] enable / banner / lifts / dance / dwell_ms.
// =============================================================================================
#pragma once
#include "roofs_model.h"
namespace rf {
static rfm::Params g_p;
static rfm::Slot   g_slot[2];
static rfm::Dance  g_dance;
static uintptr_t   g_b = 0;
static bool        g_enable = true;
static volatile LONG g_fault = 0;
static float g_danceAt[3] = {}; static float g_danceR = 0.0f; static bool g_danceReq = false;
static ULONGLONG g_last = 0;

static void Init(uintptr_t base, const char* iniPath)
{
    g_b = base;
    g_enable   = GetPrivateProfileIntA("rooftops", "enable", 1, iniPath) != 0;
    g_p.banner = GetPrivateProfileIntA("rooftops", "banner", 1, iniPath) != 0;
    g_p.lifts  = GetPrivateProfileIntA("rooftops", "lifts", 1, iniPath) != 0;
    g_p.dance  = GetPrivateProfileIntA("rooftops", "dance", 1, iniPath) != 0;
    int dw = GetPrivateProfileIntA("rooftops", "dwell_ms", 1200, iniPath);
    g_p.dwell = (dw < 300 ? 300 : dw > 10000 ? 10000 : dw) / 1000.0f;
    Log("rooftops: %s - %d venues, banner %d, lifts %d (%.1f s on a pad), dance %d\n", g_enable ? "on" : "off ([rooftops] enable = 0)",
        rft::kVenueCount, g_p.banner ? 1 : 0, g_p.lifts ? 1 : 0, g_p.dwell, g_p.dance ? 1 : 0);
}

static bool Lift(uint8_t* ch, const rft::Venue& v, bool toRoof)
{
    const float* q = toRoof ? v.roof : v.street;
    alignas(16) float pos[4] = { q[0], q[1] + 0.05f, q[2], 1.0f };
    const int refused = reinterpret_cast<br::TeleFn>(g_b + br::FN_TELEPORT)(ch, pos);
    if (refused) return false;
    if (toRoof)
        reinterpret_cast<br::HeadFn>(g_b + br::FN_HEADING)(ch, static_cast<uint16_t>(static_cast<int>(v.roofHeading * (65536.0f / 360.0f)) & 0xFFFF), 1);
    uint8_t* phys = At<uint8_t*>(ch, br::CH_PHYS);
    if (PtrOk(phys)) { const float z3[3] = { 0, 0, 0 }; std::memcpy(phys + br::PHYS_VEL, z3, sizeof z3); }
    return true;
}

// once per world update, after sd::Tick (lcudrive.cpp RunSubdist): ch / veh of the two players (null = not playing)
static void Tick(uint8_t* const ch[2], void* const veh[2])
{
    if (g_fault || !g_enable) return;
    __try
    {
        const ULONGLONG t = GetTickCount64();
        float dt = g_last ? (t - g_last) / 1000.0f : 0.0f;
        g_last = t;
        if (!(dt >= 0.0f) || dt > 0.25f) dt = 0.25f;
        const bool allowed = g_enabled && !wd::MissionRunning() && !br::Quiet() && !rd::g_hold;
        bool nearby = false;
        for (int i = 0; i < 2; ++i)
        {
            if (!PtrOk(ch[i])) continue;
            float p[3];
            uint8_t* inst = PtrOk(veh[i]) ? At<uint8_t*>(veh[i], eng::VEH_INSTANCE) : nullptr;
            uint8_t* body = PtrOk(inst) ? At<uint8_t*>(inst, eng::INST_BODY) : nullptr;
            const uint8_t* src = PtrOk(body) ? body + eng::BODY_POS : ch[i] + sd::CH_POS;
            for (int k = 0; k < 3; ++k) p[k] = At<float>(const_cast<uint8_t*>(src), 4 * k);
            if (!IsFin(p[0]) || !IsFin(p[1]) || !IsFin(p[2])) continue;
            const rfm::Out o = rfm::Step(g_slot[i], p, !PtrOk(veh[i]), allowed, dt, t / 1000.0, g_p);
            if ((o.what & rfm::kBanner) && o.venue >= 0) sd::Queue(i, rft::kVenues[o.venue].name);
            if ((o.what & rfm::kLift) && o.venue >= 0)
            {
                const bool ok = Lift(ch[i], rft::kVenues[o.venue], o.toRoof);
                Log(">>> rooftops: player %d takes the lift %s %s%s\n", i + 1, o.toRoof ? "up to" : "down from", rft::kVenues[o.venue].name,
                    ok ? "" : " - the game refused the teleport (tried again when he steps back on)");
                if (!ok) g_slot[i].armed = true;
            }
            for (int v = 0; v < rft::kVenueCount; ++v)
            {
                const rft::Venue& q = rft::kVenues[v];
                if (q.danceR > 0.0f && p[1] >= q.y0 && p[1] <= q.y1 && std::hypot(p[0] - q.dance[0], p[2] - q.dance[2]) < g_p.danceNear)
                { nearby = true; std::memcpy(g_danceAt, q.dance, sizeof g_danceAt); g_danceR = q.danceR; }
            }
        }
        if (rfm::DanceTick(g_dance, dt, nearby && allowed, g_p)) g_danceReq = true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        InterlockedExchange(&g_fault, 1);
        Log("!!! rooftops: exception - the venues' banner, lifts and dance floor are off for this session (the roofs themselves are data)\n");
    }
}

// RunLife (it has the level): true once when the club's floor should dance
static bool TakeDance(float p[3], float& r)
{
    if (!g_danceReq) return false;
    g_danceReq = false;
    std::memcpy(p, g_danceAt, sizeof g_danceAt); r = g_danceR;
    return true;
}
} // namespace rf
