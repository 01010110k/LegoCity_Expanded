// =============================================================================================
//  boatphys_model.h - [boatphys1] the player's boat: planing hull, swell, wakes, jumps (2026-11-29,
//  Notes 96). Pure (no engine calls): boatphys.h feeds it a snapshot of the boat's body after the stock
//  ApiVehicleBoat::Update and writes back the two velocities it returns. test\boatphys_harness.cpp runs it.
//
//  What the stock boat is [P, Notes 96 section 1]: no hull at all. 0x1404EC940 holds the origin 0.25 u above
//  the water with a velocity servo (vy += (clamp(waterY + 0.25 - y, +-5) - vy) * 30 * dt), 0x1404DDBB0 turns
//  the body toward a yaw / pitch / roll target with an angular-velocity servo, and one ContactJoint
//  ([veh+0xFE8]+8, 0x1404E2BE0) drags it toward the drivetrain speed (capped at the def's Max Velocity, 5 u/s
//  for most boats) with tyre-like side grip. The base update's linear drag (-0.375 m v) sits on top.
//  This model replaces all of that for a boat a player drives:
//    * four hull points (bow, stern, two sides) each float on their own spring to the water surface, damped
//      against the SURFACE's vertical speed - so the hull rides the swell, pitches and rolls with it and,
//      when the surface drops away under it fast enough, leaves the water (a jump) and slams back down;
//    * the surface = the engine's water height + a swell (three long sines, deep-water speeds), a chop and
//      the Kelvin wakes of every other boat about (the V behind a moving hull, 19.5 deg arms);
//    * planing: past ~1/3 of top speed the hull climbs over its bow wave (the hump: bow up, extra drag) and
//      then rides up on the plane (whole hull higher, a few degrees of bow-up trim, less drag); attitude
//      targets are put in as offsets of the hull points' float lines, so the springs themselves hold them
//      and a jump frees the hull from them at once;
//    * thrust (prop in the water only) against quadratic drag gives the top speed; boost; the brake; reverse;
//    * the keel's side grip turns the velocity after the heading (the carve); the slide (LT + steer, or the
//      handbrake) drops it so the stern comes round; banking into the turn.
//  Units: engine units (u, s), accelerations per unit mass. Body rows as the engine's: r = row0 (right),
//  u = row1 (up), f = -row2 (forward). Angular velocity is world space. Signs [P / I, heli.h calibration]:
//  steer +1 turns toward -right (+yaw about up); roll + = the right side down; pitch + = bow up.
// =============================================================================================
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cstdio>

namespace bpm {

static const float kPi = 3.14159265f, kDeg = kPi / 180.0f;
static const float kRide = 0.25f;          // the stock servo's float line (0x14115A1FC); in play the caller measures its own (In.ride)
static const int   kPts = 4;               // bow, stern, port, starboard
static const int   kMaxSrc = 24;           // wake sources sampled per boat

enum Tier : int { kNone = -1, kSpeed = 0, kCruiser = 1, kHeavy = 2, kSlow = 3, kTiers = 4 };
static const char* const kTierName[kTiers] = { "speed", "cruiser", "heavy", "slow" };

struct TierP
{
    float top;        // u/s top speed on full throttle (x the model's own stock Max Velocity / 5, clamped 0.8..1.25)
    float boost_top;  // u/s with boost (= top: no boost)
    float accel;      // u/s^2 thrust at full throttle
    float turn;       // rad/s yaw rate on full lock at cruising speed
    float bank;       // deg leaning into a full-lock turn at speed
    float trim;       // deg bow-up on the plane
    float hump;       // deg extra bow-up climbing onto the plane
    float rise;       // u the transom rides higher on the plane (boatphys7: small - the trim pivots about the transom)
    float heave;      // /s^2 float stiffness (softer = slower bob)
    float grip;       // /s keel side grip (the carve)
    float slide;      // /s side grip while sliding
    float rev_top;    // u/s in reverse
    float brake;      // u/s^2 reverse thrust against forward motion
};

struct Params
{
    int   enable = 1;          // 0 = stock boats (nothing here runs, the defs stay stock)
    int   log = 1;             // boarding / summary / jump lines
    int   telemetry = 0;       // 1 = Drive\lcudrive_telemetry_boat.csv at 10 Hz while a player drives a boat
    char  speed[320]   = "NAVAL_AROWANA,CHANS_AROWANA,NAVAL_CATALUFA,NAVAL_DEVARIO,NAVAL_SURGER,NAVAL_SKIMMER,POLICE_MINNOW";
    char  cruiser[256] = "NAVAL_DRIFTWOOD,NAVAL_LIBERTY,NAVAL_CETACEA,POLICE_DRIFTER";
    char  heavy[256]   = "NAVAL_CASTAWAY,NAVAL_HAULER,NAVAL_HAULER2,NAVAL_GARBAGESCOW";
    char  skip[128]    = "RC_CARS_";      // prefixes left stock (the RC boats); every other boat is "slow"
    TierP t[kTiers] = {
        //  top   boost  accel turn  bank  trim  hump  rise  heave grip  slide rev   brake
        { 24.0f, 30.0f, 16.0f, 2.0f, 22.0f, 5.0f, 8.0f, 0.03f, 60.0f, 5.5f, 1.6f, 6.0f, 18.0f },  // speed (boatphys4: 40 / 50 / 17 was far too fast)
        { 14.0f, 17.0f,  9.0f, 1.4f, 12.0f, 3.5f, 4.0f, 0.02f, 45.0f, 4.5f, 1.4f, 4.5f, 10.0f },  // cruiser (boatphys4: was 20 / 26)
        {  8.0f,  8.0f,  3.0f, 0.55f, 3.0f, 1.0f, 1.0f, 0.00f, 22.0f, 3.5f, 2.2f, 3.0f,  3.0f },  // heavy
        {  0.0f,  0.0f,  3.0f, 1.4f,  5.0f, 1.0f, 1.0f, 0.01f, 40.0f, 4.0f, 1.6f, 1.5f,  5.0f },  // slow (top: slow_scale x stock)
    };
    float slow_scale  = 1.6f;      // the slow boats' top = this x their stock Max Velocity
    int   sea_limit   = 0;         // boatphys10: 0 = NO limit - the stock zone check is skipped for a player's boat (it never
                                   // engages, the throttle is never taken) and nothing of ours pushes or slows; 1 = that + our
                                   // soft world-edge box; 2 = boatphys6: the stock ring with a soft wall + a model-steered
                                   // turn-back; 3 = the stock turn-back as it is
    float edge_x0 = -1340.0f, edge_x1 = 760.0f, edge_z0 = -500.0f, edge_z1 = 1340.0f;   // the world edge box (u)
    float edge_margin = 90.0f;     // u: the edge starts to act this far inside the box
    float edge_push   = 7.0f;      // u/s^2: the current at the box line (x2 past it), against outward motion
    char  open_tiles[256] = "";   // boundary tiles (A*100 + B of the 30 u grid) that are open water for a player's boat
    float sea_y       = 0.35f;     // the sea's surface when the engine's water volume has not answered (the open city sea)
    float ride        = -0.10f;    // u: the origin above the water when a boat could not be measured afloat
    float steer_sign  = 1.0f;      // flip if a boat turns the wrong way (-1)
    float waves       = 0.03f;     // u swell amplitude (the longest sine; the water is drawn near-flat: boatphys5 0.12 -> 0.03)
    float swell_len   = 30.0f;     // u its wavelength
    float chop        = 0.012f;    // u the short chop (a texture under the hull, not hops)
    float chop_len    = 10.0f;     // u
    float wakes       = 0.10f;     // u the crest of a fast boat's wake (x its speed / 10, up to 1.6x): the visible bumps
    float wake_len    = 24.0f;     // u how far behind a boat its wake lasts
    float heave_damp  = 0.85f;     // damping ratio of the float (boatphys5: 0.45 rode every ripple)
    float pitch_damp  = 4.0f;      // /s extra pitch damping in the water (roll gets 0.6 of it; boatphys5: 1.2)
    float slam_min    = 2.5f;      // u/s down into the water after a jump: a slam (shake, spray of speed)
    float slam_loss   = 0.10f;     // a full slam keeps 90% of the speed
    float shake       = 1.0f;      // camera shake on a slam (0 = none)
    float speed_shake = 0.35f;     // the buzz near top speed / over chop (0 = none)
    float boost_time  = 2.5f;      // s of boost on a full tank
    float boost_recharge = 7.0f;   // s to refill it
    int   boost_all   = 1;         // 1 = every speed / cruiser boat boosts on the boost button (stock: two models)
    int   boost_horn  = 1;         // 1 = the horn (LB / L3) is the boost on a boat
    float cam_far     = 1.35f;     // the chase camera's distance at speed = its slow distance x this (1 = stock)
    int   def_patch   = 1;         // 1 = the driven model's Max Velocity / camera fields follow the new speeds
};

// ---------------------------------------------------------------------------------------------
//  Small maths
// ---------------------------------------------------------------------------------------------
static inline float Clamp(float v, float lo, float hi) { return !(v >= lo) ? lo : v > hi ? hi : v; }
static inline float Smooth(float e0, float e1, float x) { const float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline bool  Fin(float v) { return v == v && v < 1e30f && v > -1e30f; }
static inline float Dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void  Cross3(const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }

// ---------------------------------------------------------------------------------------------
//  Model names -> tier (comma lists, case-insensitive, whole names; skip = prefixes)
// ---------------------------------------------------------------------------------------------
static inline bool ListHas(const char* list, const char* name, bool prefix)
{
    if (!list || !name || !*name) return false;
    const char* p = list;
    while (*p)
    {
        while (*p == ',' || *p == ' ' || *p == '\t') ++p;
        const char* e = p;
        while (*e && *e != ',') ++e;
        const char* q = e;
        while (q > p && (q[-1] == ' ' || q[-1] == '\t')) --q;
        const size_t n = static_cast<size_t>(q - p);
        if (n)
        {
            size_t i = 0;
            for (; i < n && name[i]; ++i)
                if (std::toupper(static_cast<unsigned char>(p[i])) != std::toupper(static_cast<unsigned char>(name[i]))) break;
            if (i == n && (prefix || name[i] == 0)) return true;
        }
        p = e;
    }
    return false;
}

static inline Tier TierOf(const Params& p, const char* name)
{
    if (ListHas(p.skip, name, true)) return kNone;
    if (ListHas(p.speed, name, false)) return kSpeed;
    if (ListHas(p.cruiser, name, false)) return kCruiser;
    if (ListHas(p.heavy, name, false)) return kHeavy;
    return kSlow;
}

// The tier's numbers for one model: the top speeds scaled by the model's own stock Max Velocity (so a
// Devario, 6, stays quicker than a Cetacea, 4), the slow boats' from it outright.
static inline TierP ForModel(const Params& p, Tier t, float stockMax)
{
    TierP o = p.t[t < 0 ? kSlow : t];
    const float sm = Fin(stockMax) && stockMax > 0.1f ? stockMax : 5.0f;
    if (t == kSlow)
    {
        o.top = Clamp(sm * p.slow_scale, 1.0f, 10.0f);
        o.boost_top = o.top;
    }
    else
    {
        const float k = Clamp(sm / 5.0f, 0.9f, 1.1f);      // a model's own pace, +-10 %
        o.top *= k; o.boost_top = std::fmax(o.boost_top * k, o.top);
    }
    if (!p.boost_all && t != kSpeed) o.boost_top = o.top;
    return o;
}

static inline void SanTier(TierP& t, const TierP& d)
{
    auto f = [](float& v, float dv, float lo, float hi) { v = Fin(v) ? Clamp(v, lo, hi) : dv; };
    f(t.top, d.top, 0.0f, 60.0f);        f(t.boost_top, d.boost_top, 0.0f, 80.0f);
    f(t.accel, d.accel, 0.5f, 40.0f);    f(t.turn, d.turn, 0.1f, 4.0f);
    f(t.bank, d.bank, 0.0f, 35.0f);      f(t.trim, d.trim, -2.0f, 12.0f);
    f(t.hump, d.hump, 0.0f, 12.0f);      f(t.rise, d.rise, 0.0f, 0.4f);
    f(t.heave, d.heave, 8.0f, 150.0f);   f(t.grip, d.grip, 0.5f, 15.0f);
    f(t.slide, d.slide, 0.1f, 15.0f);    f(t.rev_top, d.rev_top, 0.5f, 12.0f);
    f(t.brake, d.brake, 0.5f, 40.0f);
    if (t.boost_top < t.top) t.boost_top = t.top;
}

static inline void Sanitize(Params& p)
{
    const Params d;
    p.enable = p.enable ? 1 : 0; p.log = p.log ? 1 : 0; p.telemetry = p.telemetry ? 1 : 0;
    p.sea_limit = p.sea_limit < 0 || p.sea_limit > 3 ? 1 : p.sea_limit;
    p.edge_margin = Fin(p.edge_margin) ? Clamp(p.edge_margin, 10.0f, 400.0f) : d.edge_margin;
    p.edge_push = Fin(p.edge_push) ? Clamp(p.edge_push, 0.0f, 40.0f) : d.edge_push;
    if (!(p.edge_x1 > p.edge_x0 + 100.0f)) { p.edge_x0 = d.edge_x0; p.edge_x1 = d.edge_x1; }
    if (!(p.edge_z1 > p.edge_z0 + 100.0f)) { p.edge_z0 = d.edge_z0; p.edge_z1 = d.edge_z1; }
    p.boost_all = p.boost_all ? 1 : 0; p.boost_horn = p.boost_horn ? 1 : 0; p.def_patch = p.def_patch ? 1 : 0;
    for (int i = 0; i < kTiers; ++i) SanTier(p.t[i], d.t[i]);
    auto f = [](float& v, float dv, float lo, float hi) { v = Fin(v) ? Clamp(v, lo, hi) : dv; };
    f(p.slow_scale, d.slow_scale, 1.0f, 4.0f);
    f(p.sea_y, d.sea_y, -50.0f, 200.0f);   f(p.ride, d.ride, -0.8f, 0.8f);
    p.steer_sign = p.steer_sign < 0.0f ? -1.0f : 1.0f;
    f(p.waves, d.waves, 0.0f, 0.6f);     f(p.swell_len, d.swell_len, 4.0f, 120.0f);
    f(p.chop, d.chop, 0.0f, 0.3f);       f(p.chop_len, d.chop_len, 2.0f, 40.0f);
    f(p.wakes, d.wakes, 0.0f, 0.6f);     f(p.wake_len, d.wake_len, 4.0f, 80.0f);
    f(p.heave_damp, d.heave_damp, 0.2f, 2.0f); f(p.pitch_damp, d.pitch_damp, 0.0f, 20.0f);
    f(p.slam_min, d.slam_min, 0.5f, 20.0f); f(p.slam_loss, d.slam_loss, 0.0f, 0.5f);
    f(p.shake, d.shake, 0.0f, 3.0f);     f(p.speed_shake, d.speed_shake, 0.0f, 3.0f);
    f(p.boost_time, d.boost_time, 0.0f, 30.0f); f(p.boost_recharge, d.boost_recharge, 0.5f, 120.0f);
    f(p.cam_far, d.cam_far, 0.5f, 3.0f);
}

// [boatphys] from the ini: get(key, default, out, n) reads one string, say(fmt, ...) logs.
template <class Get, class Say> inline void Load(Params& p, Get get, Say say)
{
    const Params d;
    p = d;
    char b[320];
    auto gi = [&](const char* k, int dv) { char dd[24]; std::snprintf(dd, sizeof(dd), "%d", dv); get(k, dd, b, sizeof(b)); return std::atoi(b); };
    auto gf = [&](const char* k, float dv) { char dd[32]; std::snprintf(dd, sizeof(dd), "%g", dv); get(k, dd, b, sizeof(b)); return static_cast<float>(std::atof(b)); };
    auto gs = [&](const char* k, const char* dv, char* out, size_t n) { get(k, dv, out, n); };
    p.enable = gi("enable", d.enable);         p.log = gi("log", d.log);       p.telemetry = gi("telemetry", d.telemetry);
    gs("speed_models", d.speed, p.speed, sizeof(p.speed));
    gs("cruiser_models", d.cruiser, p.cruiser, sizeof(p.cruiser));
    gs("heavy_models", d.heavy, p.heavy, sizeof(p.heavy));
    gs("skip_models", d.skip, p.skip, sizeof(p.skip));
    for (int i = 0; i < kTiers; ++i)
    {
        char k[48]; const char* n = kTierName[i]; TierP& t = p.t[i]; const TierP& dt = d.t[i];
        auto key = [&](const char* s) { std::snprintf(k, sizeof(k), "%s_%s", n, s); return k; };
        if (i != kSlow) { t.top = gf(key("top"), dt.top); t.boost_top = gf(key("boost_top"), dt.boost_top); }
        t.accel = gf(key("accel"), dt.accel);  t.turn = gf(key("turn"), dt.turn);
        t.bank = gf(key("bank"), dt.bank);     t.trim = gf(key("trim"), dt.trim);
        t.hump = gf(key("hump"), dt.hump);     t.rise = gf(key("rise"), dt.rise);
        t.heave = gf(key("heave"), dt.heave);  t.grip = gf(key("grip"), dt.grip);
        t.slide = gf(key("slide"), dt.slide);  t.rev_top = gf(key("reverse"), dt.rev_top);
        t.brake = gf(key("brake"), dt.brake);
    }
    p.sea_limit = gi("sea_limit", d.sea_limit);
    p.edge_x0 = gf("edge_x0", d.edge_x0); p.edge_x1 = gf("edge_x1", d.edge_x1);
    p.edge_z0 = gf("edge_z0", d.edge_z0); p.edge_z1 = gf("edge_z1", d.edge_z1);
    p.edge_margin = gf("edge_margin", d.edge_margin); p.edge_push = gf("edge_push", d.edge_push);
    gs("open_tiles", d.open_tiles, p.open_tiles, sizeof(p.open_tiles));
    p.sea_y = gf("sea_y", d.sea_y);           p.ride = gf("ride", d.ride);
    p.slow_scale = gf("slow_scale", d.slow_scale);  p.steer_sign = gf("steer_sign", d.steer_sign);
    p.waves = gf("waves", d.waves);           p.swell_len = gf("swell_len", d.swell_len);
    p.chop = gf("chop", d.chop);              p.chop_len = gf("chop_len", d.chop_len);
    p.wakes = gf("wakes", d.wakes);           p.wake_len = gf("wake_len", d.wake_len);
    p.heave_damp = gf("heave_damp", d.heave_damp); p.pitch_damp = gf("pitch_damp", d.pitch_damp);
    p.slam_min = gf("slam_min", d.slam_min);  p.slam_loss = gf("slam_loss", d.slam_loss);
    p.shake = gf("shake", d.shake);           p.speed_shake = gf("speed_shake", d.speed_shake);
    p.boost_time = gf("boost_time", d.boost_time); p.boost_recharge = gf("boost_recharge", d.boost_recharge);
    p.boost_all = gi("boost_all", d.boost_all);    p.boost_horn = gi("boost_horn", d.boost_horn);
    p.cam_far = gf("cam_far", d.cam_far);     p.def_patch = gi("def_patch", d.def_patch);
    Sanitize(p);
    say("config: boatphys enable=%d speed top %.0f (boost %.0f) cruiser %.0f (%.0f) heavy %.1f slow x%.1f; waves %.2f/%.0f chop %.2f "
        "wakes %.2f slam %.1f shake %.1f boost %.1f s/%.1f s cam_far %.2f def_patch %d log %d telemetry %d\n",
        p.enable, p.t[kSpeed].top, p.t[kSpeed].boost_top, p.t[kCruiser].top, p.t[kCruiser].boost_top, p.t[kHeavy].top, p.slow_scale,
        p.waves, p.swell_len, p.chop, p.wakes, p.slam_min, p.shake, p.boost_time, p.boost_recharge, p.cam_far, p.def_patch, p.log, p.telemetry);
}

// ---------------------------------------------------------------------------------------------
//  The water surface: swell + chop (fixed directions; deep-water phase speeds) and wakes
// ---------------------------------------------------------------------------------------------
struct Src { const void* id; float x, z, fx, fz, spd, halfB; };   // a boat whose wake counts (fx, fz unit, horizontal)

static const float kSwellDir[3][2] = { { 0.80f, 0.60f }, { -0.35f, 0.937f }, { 0.966f, -0.259f } };
static const float kSwellRel[3][2] = { { 1.00f, 1.00f }, { 0.62f, 0.55f }, { 0.38f, 0.30f } };   // { wavelength, amplitude } x the base
static const float kChopDir[2][2]  = { { 0.196f, 0.981f }, { -0.894f, 0.447f } };

static inline float Swell(const Params& p, float x, float z, float t, float g, float chopK)
{
    float h = 0.0f;
    if (p.waves > 0.0f)
        for (int i = 0; i < 3; ++i)
        {
            const float k = 2.0f * kPi / (p.swell_len * kSwellRel[i][0]);
            const float w = std::sqrt(g * k);
            h += p.waves * kSwellRel[i][1] * std::sin(k * (kSwellDir[i][0] * x + kSwellDir[i][1] * z) - w * t + 1.7f * i);
        }
    if (p.chop > 0.0f)
        for (int i = 0; i < 2; ++i)
        {
            const float k = 2.0f * kPi / (p.chop_len * (i ? 0.71f : 1.0f));
            const float w = std::sqrt(g * k);
            h += p.chop * chopK * (i ? 0.6f : 1.0f) * std::sin(k * (kChopDir[i][0] * x + kChopDir[i][1] * z) - w * t + 0.9f + 2.3f * i);
        }
    return h;
}

// The Kelvin wake of one source at (x, z): two crests 19.47 deg either side of its track, fading behind it.
static inline float Wake(const Params& p, const Src& s, float x, float z)
{
    if (!(p.wakes > 0.0f) || s.spd < 2.0f) return 0.0f;
    const float dx = x - s.x, dz = z - s.z;
    const float along = -(dx * s.fx + dz * s.fz);                 // > 0 behind it
    if (along < 0.3f || along > p.wake_len) return 0.0f;
    const float lat = std::fabs(dx * s.fz - dz * s.fx);
    const float arm = s.halfB + 0.3536f * along;                  // tan(19.47 deg)
    const float wdt = 0.5f + 0.06f * along;
    const float e = (lat - arm) / wdt;
    if (e * e > 9.0f) return 0.0f;
    const float amp = p.wakes * Clamp(s.spd / 10.0f, 0.0f, 1.6f) * std::exp(-2.2f * along / p.wake_len) * Smooth(0.3f, 2.0f, along);
    return amp * std::exp(-e * e);
}

static inline float Surface(const Params& p, float x, float z, float t, float g, float chopK, const Src* src, int n, const void* self)
{
    float h = Swell(p, x, z, t, g, chopK);
    for (int i = 0; i < n; ++i) if (src[i].id != self) h += Wake(p, src[i], x, z);
    return h;
}

// ---------------------------------------------------------------------------------------------
//  One frame
// ---------------------------------------------------------------------------------------------
struct In
{
    float dt, g;
    float pos[3], v[3], w[3];      // body origin, linear / angular velocity (world)
    float r[3], u[3], f[3];        // body rows (world): right, up, forward
    bool  water; float waterY;     // the engine's water under the hull this frame (its ray reaches 0.5 u)
    bool  ground;                  // land under the hull (the stock boat takes the frame)
    float steer, throttle, reverse, brake, handbrake;
    bool  boost;
    float jump;                    // u/s: the stock jump fired in this Update (the game's v += up * Jump), else 0
    float L, B;                    // hull length / beam
    float wallSteer, wallW, wallBrake;   // the sea boundary (boatphys.h): steer + = left, how much it overrides the player, 0..1 slow
    float pushX, pushZ;                  // the world edge's current (u/s^2, horizontal), added to the hull's acceleration
    float ride;                    // u: the origin above the water at rest (boatphys.h measures it from the stock float)
};

struct State
{
    bool  init = false;
    float t = 0.0f;                // the wave clock
    float waterY = 0.0f, noWaterT = 0.0f;
    float sPrev[kPts] = {};        // each hull point's surface last frame (its vertical speed)
    bool  havePrev = false;
    float plane = 0.0f, slideAmt = 0.0f, fuel = 1.0f;
    bool  air = false; float airT = 0.0f, airY0 = 0.0f, airTop = 0.0f;
    float shake = 0.0f, buzz = 0.0f;
    // stats (the summary line)
    int   jumps = 0, slams = 0; float bestAir = 0.0f, bestH = 0.0f, hardSlam = 0.0f, topSeen = 0.0f;
};

enum Event : int { kEvNone = 0, kEvTakeoff = 1, kEvLand = 2, kEvSlam = 3 };

struct Out
{
    bool  write = false;           // false = leave the stock frame alone
    int   why = 0;                 // why not: 1 dt, 2 land, 3 not finite, 4 no water known, 5 on its nose
    float v[3] = {}, w[3] = {};
    int   ev = kEvNone; float evAirT = 0.0f, evH = 0.0f, evImpact = 0.0f;
    float spd = 0.0f, s = 0.0f, trimDeg = 0.0f, rollDeg = 0.0f, wet = 0.0f, waterY = 0.0f;
    bool  boosting = false, sliding = false;
};

inline Out Step(State& st, const In& in, const TierP& tp, const Params& p, const Src* src, int nsrc, const void* self)
{
    Out o;
    const float dt = Clamp(in.dt, 0.0f, 0.05f);
    if (!(dt > 0.0f) || in.ground) { st.havePrev = false; o.why = in.ground ? 2 : 1; return o; }
    for (int k = 0; k < 3; ++k)
        if (!Fin(in.pos[k]) || !Fin(in.v[k]) || !Fin(in.w[k]) || !Fin(in.f[k]) || !Fin(in.r[k]) || !Fin(in.u[k])) { o.why = 3; return o; }

    // the water level: this frame's, else the last one for a while (the engine's ray only reaches 0.5 u)
    if (in.water && Fin(in.waterY))
    {
        if (st.init && std::fabs(in.waterY - st.waterY) > 2.0f) { const float t = st.t; st = State(); st.t = t; }   // another body of water
        st.waterY = in.waterY; st.noWaterT = 0.0f; st.init = true;
    }
    else
    {
        st.noWaterT += dt;
        if (!st.init || st.noWaterT > 4.0f || in.pos[1] < st.waterY - 3.0f) { st.havePrev = false; o.why = 4; return o; }
    }
    st.t += dt;
    const float g = Fin(in.g) && in.g > 0.0f ? in.g : 9.8f;
    const float ride = Fin(in.ride) ? Clamp(in.ride, -1.0f, 1.0f) : kRide;

    // horizontal frame
    float fh[3] = { in.f[0], 0.0f, in.f[2] }, rh[3] = { in.r[0], 0.0f, in.r[2] };
    {
        float l = std::sqrt(fh[0] * fh[0] + fh[2] * fh[2]);
        if (!(l > 0.05f)) { o.why = 5; return o; }                         // standing on its nose: stock
        fh[0] /= l; fh[2] /= l;
        l = std::sqrt(rh[0] * rh[0] + rh[2] * rh[2]);
        if (l > 0.05f) { rh[0] /= l; rh[2] /= l; } else { rh[0] = -fh[2]; rh[2] = fh[0]; }
    }
    const float vf = in.v[0] * fh[0] + in.v[2] * fh[2];
    const float vl = in.v[0] * rh[0] + in.v[2] * rh[2];
    const float top = std::fmax(tp.top, 0.5f);
    const float s = vf / top;
    const float theta = std::asin(Clamp(in.f[1], -1.0f, 1.0f));           // + bow up
    const float phi = std::asin(Clamp(-in.r[1], -1.0f, 1.0f));            // + right side down

    // inputs
    float steer = Clamp(Fin(in.steer) ? in.steer : 0.0f, -1.0f, 1.0f) * p.steer_sign;
    steer = (steer < 0.0f ? -1.0f : 1.0f) * std::pow(std::fabs(steer), 1.3f);
    const float wallW = Fin(in.wallW) ? Clamp(in.wallW, 0.0f, 1.0f) : 0.0f;
    const float wallBrake = Fin(in.wallBrake) ? Clamp(in.wallBrake, 0.0f, 1.0f) : 0.0f;
    if (wallW > 0.0f) steer = Lerp(steer, Clamp(Fin(in.wallSteer) ? in.wallSteer : 0.0f, -1.0f, 1.0f), wallW);   // the soft wall turns the bow
    const float thr = Clamp(Fin(in.throttle) ? in.throttle : 0.0f, 0.0f, 1.0f) * (1.0f - wallBrake);
    const float rev = Clamp(Fin(in.reverse) ? in.reverse : 0.0f, 0.0f, 1.0f);
    const float brk = Clamp(Fin(in.brake) ? in.brake : 0.0f, 0.0f, 1.0f);
    const float hb  = Clamp(Fin(in.handbrake) ? in.handbrake : 0.0f, 0.0f, 1.0f);
    const bool slideIn = vf > 4.0f && std::fabs(steer) > 0.3f && (hb > 0.3f || brk > 0.3f);
    const float stopIn = std::fmax(rev, (hb > 0.3f || brk > 0.3f) && !slideIn ? std::fmax(hb, brk) : 0.0f);

    // planing state
    const float planeT = tp.rise > 0.0f || tp.trim > 2.0f ? Smooth(0.30f, 0.55f, s) : 0.0f;
    st.plane += (planeT - st.plane) * Clamp(dt / (planeT < st.plane ? 0.35f : 0.6f), 0.0f, 1.0f);
    const float hump = Smooth(0.06f, 0.24f, s) * (1.0f - Smooth(0.34f, 0.55f, s)) * (1.0f - st.plane);
    st.slideAmt += ((slideIn ? 1.0f : 0.0f) - st.slideAmt) * Clamp(dt * (slideIn ? 7.0f : 3.5f), 0.0f, 1.0f);

    // attitude targets (into the float lines): trim, bank, the dip under braking
    const float braking = vf > 1.5f ? stopIn : 0.0f;
    const float thTarget = (tp.trim * st.plane + tp.hump * hump - 3.5f * braking * Clamp(s * 2.0f, 0.0f, 1.0f)) * kDeg;
    const float yawFac = Clamp(std::fabs(vf) / 3.5f, 0.15f, 1.0f) * (1.0f - 0.5f * Clamp(s, 0.0f, 1.0f));
    const float phTarget = -steer * tp.bank * kDeg * Clamp(std::fabs(vf) / 8.0f, 0.0f, 1.0f) * (1.0f + 0.4f * st.slideAmt);
    const float rise = tp.rise * st.plane;

    // the hull points
    const float L = Clamp(in.L, 0.8f, 30.0f), B = Clamp(in.B, 0.5f, 12.0f);
    const float lx[kPts] = { 0.0f, 0.0f, -0.42f * B, 0.42f * B };
    const float lz[kPts] = { 0.42f * L, -0.42f * L, 0.0f, 0.0f };
    // short chop is felt mostly at speed (at rest a hull longer than the chop averages it out)
    const float chopK = 0.35f + 0.65f * Smooth(0.15f, 0.7f, std::fabs(s));
    const float kH = tp.heave, cH = 2.0f * p.heave_damp * std::sqrt(kH), d0 = g / kH;   // damping ratio heave_damp
    const float sinT = std::sin(thTarget), sinP = std::sin(phTarget);
    float aY = -g, tq[3] = { 0.0f, 0.0f, 0.0f };
    float wetN = 0.0f, wetStern = 0.0f, firstImpact = 0.0f;
    for (int i = 0; i < kPts; ++i)
    {
        float arm[3];
        for (int k = 0; k < 3; ++k) arm[k] = in.r[k] * lx[i] + in.f[k] * lz[i];
        const float px = in.pos[0] + arm[0], py = in.pos[1] + arm[1], pz = in.pos[2] + arm[2];
        const float sw = Surface(p, px, pz, st.t, g, chopK, src, nsrc, self);
        const float S = st.waterY + sw;
        const float dS = st.havePrev ? Clamp((sw - st.sPrev[i]) / dt, -8.0f, 8.0f) : 0.0f;
        st.sPrev[i] = sw;
        // boatphys7: the trim pivots about the TRANSOM (lz = -0.42 L): the stern keeps its draft, only the bow climbs.
        // (boatphys1-6 pivoted about the middle and lifted the whole hull 0.18 u: at speed it rode visibly clear of the water.)
        const float lift = (lz[i] + 0.42f * L) * sinT - lx[i] * sinP + rise;
        const float d = S + ride + lift - py + d0;                         // > 0: in the water
        if (!(d > 0.0f)) continue;
        float wxr[3]; Cross3(in.w, arm, wxr);
        const float vrel = in.v[1] + wxr[1] - dS;                           // the point against the surface
        if (st.air && -vrel > firstImpact) firstImpact = -vrel;
        float F = 0.25f * (kH * std::fmin(d, 1.2f) - cH * vrel);
        if (F < -0.5f * g) F = -0.5f * g;                                    // water does not suck the hull down hard
        aY += F;
        const float fv[3] = { 0.0f, F, 0.0f };
        float t3[3]; Cross3(arm, fv, t3);
        for (int k = 0; k < 3; ++k) tq[k] += t3[k];
        wetN += 1.0f;
        if (i == 1) wetStern = 1.0f;
    }
    st.havePrev = true;
    const float wet = wetN / kPts;

    // airborne / landing
    if (wetN == 0.0f)
    {
        if (!st.air) { st.air = true; st.airT = 0.0f; st.airY0 = in.pos[1]; st.airTop = in.pos[1]; o.ev = kEvTakeoff; }
        st.airT += dt;
        if (in.pos[1] > st.airTop) st.airTop = in.pos[1];
    }
    else if (st.air)
    {
        st.air = false;
        const float h = st.airTop - (st.waterY + ride);
        if (st.airT > 0.12f)
        {
            ++st.jumps;
            if (st.airT > st.bestAir) st.bestAir = st.airT;
            if (h > st.bestH) st.bestH = h;
            o.ev = kEvLand; o.evAirT = st.airT; o.evH = h; o.evImpact = firstImpact;
            if (firstImpact > p.slam_min)
            {
                o.ev = kEvSlam; ++st.slams;
                if (firstImpact > st.hardSlam) st.hardSlam = firstImpact;
                st.shake = std::fmax(st.shake, Clamp((firstImpact - p.slam_min) / 5.0f, 0.2f, 1.0f) * p.shake);
            }
        }
        st.airT = 0.0f;
    }

    // along the heading: thrust, drag, hump, brake, reverse
    const bool boostReq = in.boost && thr > 0.2f && tp.boost_top > tp.top + 0.1f && wetStern > 0.0f;
    const bool boosting = boostReq && st.fuel > 0.0f && p.boost_time > 0.0f;
    if (boosting) st.fuel = std::fmax(0.0f, st.fuel - dt / p.boost_time);
    else if (!boostReq) st.fuel = std::fmin(1.0f, st.fuel + dt / p.boost_recharge);
    const float planeDrag = 0.15f * (tp.rise > 0.0f || tp.trim > 2.0f ? 1.0f : 0.0f);
    const float K = tp.accel / (top * top * (1.0f - planeDrag));        // the top speed is reached on the plane
    float A = tp.accel * (boosting ? (tp.boost_top * tp.boost_top) / (top * top) : 1.0f);
    float aF = 0.0f;
    const float prop = wetStern > 0.0f ? 1.0f : 0.0f;
    // boatphys11: only the reverse input (+0x10) drives astern. boatphys1-10 also reversed on brake / handbrake below 1.5 u/s -
    // and moving backwards the game hands the throttle trigger in as the brake (the car scheme), so throttle after a reverse
    // kept it reversing until a crash or a new driver (2026-11-30 20:27 log: -5.4 u/s, the reverse top, for 30 s).
    const float fwdBack = std::fmax(thr, std::fmax(brk, hb));                // moving backwards: anything but reverse = stop it
    if (vf > 1.5f && stopIn > 0.0f) aF -= tp.brake * stopIn * (0.3f + 0.7f * prop);
    else if (vf < -0.8f && fwdBack > 0.05f) aF += tp.brake * fwdBack * (0.3f + 0.7f * prop);   // going astern: brake it to a stop
    else if (rev > 0.05f) aF -= 0.45f * tp.accel * rev * prop * Clamp(1.0f + vf / tp.rev_top, 0.0f, 1.0f);   // reverse, up to rev_top
    else aF += A * thr * prop * (1.0f - 0.2f * st.slideAmt);
    const float hydro = std::fmax(wet, 0.25f * prop);
    aF -= K * vf * std::fabs(vf) * hydro * (1.0f - planeDrag * st.plane);
    aF -= 0.22f * tp.accel * hump * hydro;                                   // the bow wave before it planes
    if (thr < 0.05f && stopIn <= 0.0f) aF -= 0.25f * vf * hydro;            // coasting down
    if (wallBrake > 0.0f && vf > 3.0f) aF -= 0.6f * tp.brake * wallBrake * hydro;   // and it slows the boat
    aF -= 0.004f * vf * std::fabs(vf) * (1.0f - hydro);                       // air
    aF -= 0.15f * std::fabs(vl) * st.slideAmt * (vf > 0.0f ? 1.0f : 0.0f) * hydro;

    // across: the keel's grip (less while sliding / up on the plane)
    const float grip = Lerp(tp.grip * (1.0f - 0.15f * st.plane), tp.slide, st.slideAmt) * wet;
    const float aL = -grip * vl;

    // yaw: rudder + prop (some authority in the air)
    float yawT = steer * tp.turn * yawFac * (1.0f + 0.4f * st.slideAmt);
    if (vf < -0.5f) yawT = -yawT;                                              // reversing steers like a car
    const float wU = Dot3(in.w, in.u);
    const float aYaw = 6.0f * (yawT - wU) * (0.25f + 0.75f * wet);

    // rotation: buoyancy torque through the body's inertia (a box: L^2/12, B^2/12), damping, air
    const float invIp = 12.0f / (L * L) * 0.55f, invIr = 12.0f / (B * B) * 0.35f;
    const float tR = Dot3(tq, in.r), tF = Dot3(tq, in.f);
    const float wR = Dot3(in.w, in.r), wF = Dot3(in.w, in.f);
    float aR = tR * invIp - (p.pitch_damp * wet + 0.4f) * wR;
    float aFw = tF * invIr - (0.6f * p.pitch_damp * wet + 0.4f) * wF;
    if (wetN == 0.0f)
    {
        aR += 2.0f * (-5.0f * kDeg - theta) - 0.6f * wR;                      // the nose settles a little in the air
        aFw += 1.5f * (0.0f - phi) - 0.6f * wF;                              // and the roll levels
    }

    // write
    float v[3], w[3];
    for (int k = 0; k < 3; ++k)
    {
        v[k] = in.v[k] + (fh[k] * aF + rh[k] * aL) * dt;
        w[k] = in.w[k] + (in.r[k] * aR + in.f[k] * aFw + in.u[k] * aYaw) * dt;
    }
    v[1] = in.v[1] + aY * dt + (Fin(in.jump) ? Clamp(in.jump, 0.0f, 20.0f) : 0.0f);
    if (Fin(in.pushX) && Fin(in.pushZ)) { v[0] += Clamp(in.pushX, -80.0f, 80.0f) * dt; v[2] += Clamp(in.pushZ, -80.0f, 80.0f) * dt; }
    if (o.ev == kEvSlam)
    {
        const float keep = 1.0f - p.slam_loss * Clamp(firstImpact / 8.0f, 0.0f, 1.0f);
        v[0] *= keep; v[2] *= keep;
    }
    const float vv = std::sqrt(Dot3(v, v)), wl = std::sqrt(Dot3(w, w));
    if (vv > 70.0f) for (float& c : v) c *= 70.0f / vv;
    if (wl > 8.0f) for (float& c : w) c *= 8.0f / wl;

    // camera feel
    st.shake *= std::exp(-5.0f * dt);
    st.buzz = p.speed_shake * (Smooth(0.6f, 1.1f, s) * 0.5f + Clamp(std::fabs(in.v[1]) / 6.0f, 0.0f, 0.5f) * wet);
    if (vf > st.topSeen) st.topSeen = vf;

    o.write = true;
    for (int k = 0; k < 3; ++k) { o.v[k] = v[k]; o.w[k] = w[k]; }
    o.spd = vf; o.s = s; o.trimDeg = theta / kDeg; o.rollDeg = phi / kDeg; o.wet = wet; o.waterY = st.waterY;
    o.boosting = boosting; o.sliding = st.slideAmt > 0.5f;
    return o;
}

// The hull from the body's world bounds and its heading: ex = L|fx| + B|fz|, ez = L|fz| + B|fx|.
inline void HullFromBounds(float ex, float ez, float fx, float fz, float* L, float* B)
{
    const float ax = std::fabs(fx), az = std::fabs(fz);
    const float det = ax * ax - az * az;
    float l, b;
    if (std::fabs(det) > 0.35f) { l = (ex * ax - ez * az) / det; b = (ez * ax - ex * az) / det; }
    else { const float m = std::fmax(ex, ez) / 1.414f; l = m * 1.1f; b = m * 0.5f; }   // near 45 deg: a guess
    if (!(l >= b)) { const float t = l; l = b; b = t; }
    *L = Clamp(Fin(l) ? l : 3.0f, 1.0f, 25.0f);
    *B = Clamp(Fin(b) ? b : 1.4f, 0.5f, 10.0f);
}

// The world edge ([boatphys] sea_limit 1): how far inside the box (x, z) is (< 0 = past the line) and the outward normal
// of the nearest side.
inline float EdgeDist(const Params& p, float x, float z, float* nx, float* nz)
{
    float d = x - p.edge_x0; *nx = -1.0f; *nz = 0.0f;
    if (p.edge_x1 - x < d) { d = p.edge_x1 - x; *nx = 1.0f; *nz = 0.0f; }
    if (z - p.edge_z0 < d) { d = z - p.edge_z0; *nx = 0.0f; *nz = -1.0f; }
    if (p.edge_z1 - z < d) { d = p.edge_z1 - z; *nx = 0.0f; *nz = 1.0f; }
    return d;
}

// The edge's answer for a boat at (x, z) moving (vx, vz) with heading (fx, fz) and right (rx, rz) (unit, horizontal):
// a current against the outward motion (stronger past the line), a slight brake, and a steering BIAS toward inside
// (at most half weight - the player always steers). u = 0 at the margin's inner line, 1 at the box line, > 1 past it.
struct EdgeOut { float u, pushX, pushZ, steer, w, brake; };
inline EdgeOut Edge(const Params& p, float x, float z, float vx, float vz, float fx, float fz, float rx, float rz, float px, float pz)
{
    EdgeOut e = {}; float nx, nz;
    // px, pz: the point ahead (the boat's position + 1.2 s of velocity) - the edge acts on whichever is deeper
    const float d0 = EdgeDist(p, x, z, &nx, &nz);
    float ax, az; const float d1 = EdgeDist(p, px, pz, &ax, &az);
    const float d = std::fmin(d0, d1);
    if (d1 < d0) { nx = ax; nz = az; }
    if (d >= p.edge_margin) return e;
    e.u = Clamp(1.0f - d / p.edge_margin, 0.0f, 3.0f);
    const float out = vx * nx + vz * nz;                                     // u/s toward the edge
    const float k = p.edge_push * e.u * e.u * (d0 < 0.0f ? 2.0f : 1.0f);
    if (out > 0.0f || d0 < 0.0f) { e.pushX = -nx * k; e.pushZ = -nz * k; }
    // steer toward the inside: the inward normal to the left (-right) = +steer
    const float lr = -(nx * rx + nz * rz), fw = -(nx * fx + nz * fz);
    if (out > 0.0f) { e.steer = lr < 0.0f ? -1.0f : 1.0f; if (fw > 0.6f) e.steer *= Clamp(std::fabs(lr) * 2.0f, 0.0f, 1.0f); }
    e.w = out > 0.0f ? Clamp(0.5f * e.u, 0.0f, 0.5f) : 0.0f;
    e.brake = out > 0.0f ? Clamp(0.25f * e.u * e.u, 0.0f, 0.4f) : 0.0f;
    return e;
}

// Is this boundary tile listed open ([boatphys] open_tiles, e.g. "0510, 0515, 3314")?
inline bool TileOpen(const Params& p, int tile)
{
    const char* q = p.open_tiles;
    while (*q)
    {
        while (*q && (*q < '0' || *q > '9')) ++q;
        if (!*q) break;
        int v = 0;
        while (*q >= '0' && *q <= '9') { v = v * 10 + (*q - '0'); ++q; }
        if (v == tile) return true;
    }
    return false;
}

} // namespace bpm
