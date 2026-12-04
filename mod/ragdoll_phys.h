// =============================================================================================
//  ragdoll_phys.h - [ragdoll] physics = 1: the pure rigid-body ragdoll (no game memory). Notes 90 section 7.
//
//  The body is one rigid box (a minifigure's torso + head + legs as one: half extents body_width / 2,
//  body_height / 2, body_depth / 2, mass 1) with a full 3D orientation (quaternion) and angular velocity.
//  The engine moves the character's upright capsule (its own swept move, with the world's collision)
//  by the velocity this model asks for; the model reads back where the capsule got to and turns the
//  shortfall into contacts (ground, walls, ceiling): box-vertex impulses with restitution and Coulomb
//  friction, so it bounces, slides, tips over its edges and comes to rest on a face. The car that hit
//  him is a moving box contact for a short while (no pass-through: pushed out, carried, rolled over
//  the bonnet). Limbs (legs, arms, head) are damped hinges driven by the torso's motion and gravity.
//  ragdoll.h does the engine side; test\ragdoll_harness.cpp checks all of this.
//
//  Frames: world y up. Body frame = the character's model frame: x right, y up, z back (forward = -z),
//  origin at the feet; the box centre is at (0, hy, 0) in it. The capsule origin P (the character's
//  position) is kept at the box's lowest point: centre = P + (0, Support(q), 0).
// =============================================================================================
#pragma once
#include "ragdoll_model.h"

namespace rgp {

struct V { float x, y, z; };
static inline V operator+(V a, V b) { return V{ a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline V operator-(V a, V b) { return V{ a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline V operator*(V a, float k) { return V{ a.x * k, a.y * k, a.z * k }; }
static inline V operator-(V a) { return V{ -a.x, -a.y, -a.z }; }
static inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V Cross(V a, V b) { return V{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static inline float Len(V a) { return std::sqrt(Dot(a, a)); }
static inline bool Fin(float f) { return f == f && f < 3.0e38f && f > -3.0e38f; }
static inline bool Fin(V a) { return Fin(a.x) && Fin(a.y) && Fin(a.z); }
static inline V Norm(V a, V fb = V{ 0, 1, 0 }) { const float l = Len(a); return (l > 1e-6f && Fin(l)) ? a * (1.0f / l) : fb; }
static inline V CapLen(V a, float m) { const float l = Len(a); return (l > m && l > 0.0f) ? a * (m / l) : (Fin(l) ? a : V{ 0, 0, 0 }); }
static inline float Clampf(float v, float lo, float hi) { return rgm::Clampf(v, lo, hi); }
static inline int Clampi(int v, int lo, int hi) { return rgm::Clampi(v, lo, hi); }
static const float kPi = 3.14159265f, kDeg = 0.0174532925f;

// ---- quaternions (x, y, z, w; Hamilton product; v' = q v q*) ---------------------------------
struct Q { float x, y, z, w; };
static inline Q QMul(Q a, Q b)
{
    return Q{ a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
              a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
              a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
              a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
static inline Q QConj(Q q) { return Q{ -q.x, -q.y, -q.z, q.w }; }
static inline Q QNorm(Q q)
{
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-6f) || !Fin(l)) return Q{ 0, 0, 0, 1 };
    const float k = 1.0f / l; return Q{ q.x * k, q.y * k, q.z * k, q.w * k };
}
static inline Q QAxis(V axis, float ang)
{
    const V a = Norm(axis, V{ 1, 0, 0 });
    const float s = std::sin(ang * 0.5f);
    return Q{ a.x * s, a.y * s, a.z * s, std::cos(ang * 0.5f) };
}
static inline V QRot(Q q, V v)
{
    const V u{ q.x, q.y, q.z };
    const V t = Cross(u, v) * 2.0f;
    return v + t * q.w + Cross(u, t);
}
// q after dt of world angular velocity w (rad/s)
static inline Q QStep(Q q, V w, float dt)
{
    const Q dq{ w.x * 0.5f * dt, w.y * 0.5f * dt, w.z * 0.5f * dt, 0.0f };
    const Q d = QMul(dq, q);
    return QNorm(Q{ q.x + d.x, q.y + d.y, q.z + d.z, q.w + d.w });
}
// the shortest rotation taking unit a to unit b
static inline Q QFromTo(V a, V b)
{
    const float c = Dot(a, b);
    if (c < -0.9999f) { V ax = Cross(a, V{ 1, 0, 0 }); if (Len(ax) < 1e-3f) ax = Cross(a, V{ 0, 0, 1 }); return QAxis(ax, kPi); }
    const V x = Cross(a, b);
    return QNorm(Q{ x.x, x.y, x.z, 1.0f + c });
}
static inline Q QSlerpTo(Q a, Q b, float t)
{
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) { b = Q{ -b.x, -b.y, -b.z, -b.w }; d = -d; }
    if (d > 0.9995f) return QNorm(Q{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t });
    const float th = std::acos(Clampf(d, -1.0f, 1.0f)), s = std::sin(th);
    const float ka = std::sin((1 - t) * th) / s, kb = std::sin(t * th) / s;
    return QNorm(Q{ a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb, a.w * ka + b.w * kb });
}
// upright, facing heading h (the engine's: forward = -z rotated by h about y; ch+0x218 radians)
static inline Q QHeading(float h) { return QAxis(V{ 0, 1, 0 }, h); }
// the heading whose forward (-z) is closest to the body's -z (or, lying, to the head direction mapped by lieYaw)
static inline float HeadingOfFwd(V fwd) { return std::atan2(-fwd.x, -fwd.z); }

// ---- parameters (from rgm::Params) -------------------------------------------------------------
struct PP
{
    float g = 20.0f, drag = 0.15f, angDrag = 0.3f;
    float e = 0.3f, mu = 0.6f, eWall = 0.25f, eCar = 0.15f, muCar = 0.5f, restBounce = 1.2f;
    float hx = 0.3f, hy = 0.55f, hz = 0.18f, rb = 0.3f;     // half extents; the body's radius against the car
    float spinK = 0.35f, spinMax = 900.0f * kDeg, rollDamp = 1.5f;
    float restSpeed = 0.6f, restSpin = 1.5f, restTime = 0.25f, maxAir = 4.5f, flatTime = 0.2f, hold = 0.5f;
    float carTime = 1.2f, carMargin = 0.1f, beta = 0.35f, maxUp = 5.0f, carPush = 6.0f;
    // limbs
    int   limbs = 1; float limbDamp = 2.5f, limbGain = 1.0f, legFwd = 85.0f * kDeg, legBack = 35.0f * kDeg, headMax = 60.0f * kDeg;
    float headSpring = 40.0f, legSpring = 1.5f;
};
inline PP FromParams(const rgm::Params& p, float gChar, bool player)
{
    PP q;
    q.g = p.gravity > 0.0f ? p.gravity : (gChar >= 5.0f && gChar <= 80.0f ? gChar : 20.0f);
    q.drag = p.drag; q.angDrag = p.ang_drag; q.e = p.restitution; q.mu = p.friction; q.eWall = p.wall_restitution;
    q.eCar = p.car_restitution; q.muCar = p.car_friction;
    q.hx = p.body_width * 0.5f; q.hy = p.body_height * 0.5f; q.hz = p.body_depth * 0.5f; q.rb = Clampf(p.body_depth, 0.15f, 0.6f);
    q.spinK = p.spin_k; q.spinMax = p.spin * kDeg; q.rollDamp = p.roll_damp;
    q.restSpeed = p.rest_speed; q.restSpin = p.rest_spin; q.maxUp = p.max_up;
    q.maxAir = player ? p.max_air_player : p.max_air;
    // a player: a short hold, then the stock knockdown (JUMP gets up); anyone else lies the whole down time as the
    // body itself (no knockdown context: that is what makes a downed character arrestable)
    q.hold = player ? p.hold_player : p.hold + p.down_npc;
    q.limbs = p.limbs; q.limbDamp = p.limb_damp; q.limbGain = p.limb_gain;
    q.legFwd = p.leg_fwd * kDeg; q.legBack = p.leg_back * kDeg; q.headMax = p.head_max * kDeg;
    return q;
}

// The box from the skeleton: the pivot (the box centre) at the hips' height above the feet (world units),
// width / depth in a minifigure's proportions. Out of range = left as it was (the ini's body_*).
inline bool BodyFromHips(PP& p, float hipH)
{
    if (!(hipH >= 0.08f && hipH <= 1.5f)) return false;
    p.hy = hipH; p.hx = 0.75f * hipH; p.hz = 0.4f * hipH; p.rb = Clampf(0.5f * hipH, 0.1f, 0.6f);
    return true;
}

// ---- the box -----------------------------------------------------------------------------------
// The box's lowest point below its centre for orientation q.
inline float Support(Q q, const PP& p)
{
    const V ax = QRot(q, V{ 1, 0, 0 }), ay = QRot(q, V{ 0, 1, 0 }), az = QRot(q, V{ 0, 0, 1 });
    return std::fabs(ax.y) * p.hx + std::fabs(ay.y) * p.hy + std::fabs(az.y) * p.hz;
}
// The model origin (the matrix translation row) that puts the box centre at P + (0, s, 0) for orientation q.
inline V Origin(V P, Q q, const PP& p)
{
    const V c = P + V{ 0, Support(q, p), 0 };
    return c - QRot(q, V{ 0, p.hy, 0 });
}
// I^-1 (world) applied to L
inline V InvI(Q q, V L, const PP& p)
{
    const V b = QRot(QConj(q), L);
    const float ix = (p.hy * p.hy + p.hz * p.hz) / 3.0f, iy = (p.hx * p.hx + p.hz * p.hz) / 3.0f, iz = (p.hx * p.hx + p.hy * p.hy) / 3.0f;
    return QRot(q, V{ b.x / ix, b.y / iy, b.z / iz });
}
// The box vertex (from the centre, world) farthest along -n.
inline V Vertex(Q q, V n, const PP& p)
{
    const V ax = QRot(q, V{ 1, 0, 0 }), ay = QRot(q, V{ 0, 1, 0 }), az = QRot(q, V{ 0, 0, 1 });
    // an axis (nearly) along the plane: the middle of that edge / face, so a flat landing is a centred contact
    auto sg = [](float d) { return d > 0.05f ? -1.0f : (d < -0.05f ? 1.0f : 0.0f); };
    const float sx = sg(Dot(ax, n)), sy = sg(Dot(ay, n)), sz = sg(Dot(az, n));
    return ax * (sx * p.hx) + ay * (sy * p.hy) + az * (sz * p.hz);
}

struct Body
{
    V v, w;                 // centre velocity, angular velocity (world)
    Q q;
    float s;                // Support(q) at the last step
    V vLast, wLast;         // at the end of the last step (the limbs' accelerations)
    V acc, alpha;           // the last step's
    bool grounded;          // the last sweep found ground
    float airT, restT, flatT, holdT, t;
    bool resting, flat, settled;
    Q flatFrom, flatTo;
    // the car that hit him (a moving box), refreshed by ragdoll.h
    bool car; float carT; V cPos, cR, cU, cB, cVel; float cHx, cHy, cHz;
    int bounces, walls, carPushes;
    // the model is authoritative: its own centre c; the capsule is sent to c - (0, s, 0) each step
    V c; bool cInit; float drift, maxDrift; int resyncs; float kerbT; float cPreY;
    float c0y, peak, vy0;   // the model's start height, highest centre, launch up speed (the 'down' line)
};

inline void Init(Body& b, Q q, V v, V w, const PP& p)
{
    b = Body{};
    b.q = QNorm(q); b.v = v; b.w = CapLen(w, p.spinMax); b.s = Support(b.q, p);
    b.vLast = v; b.wLast = b.w;
}

// A contact impulse at r (from the centre) with normal n (out of the obstacle), relative velocity at the
// contact u, restitution e, friction mu. Returns the normal impulse (0 = separating).
inline float Impulse(Body& b, V n, V r, V u, float e, float mu, const PP& p)
{
    const float un = Dot(u, n);
    if (!(un < 0.0f)) return 0.0f;
    const float ee = -un < p.restBounce ? 0.0f : e;
    const float kn = 1.0f + Dot(n, Cross(InvI(b.q, Cross(r, n), p), r));
    if (!(kn > 1e-4f)) return 0.0f;
    const float jn = -(1.0f + ee) * un / kn;
    b.v = b.v + n * jn;
    b.w = b.w + InvI(b.q, Cross(r, n * jn), p);
    // friction: the tangential slip at the contact, after the normal impulse, up to mu x jn
    const V u2 = u + n * jn + Cross(InvI(b.q, Cross(r, n * jn), p), r);
    V ut = u2 - n * Dot(u2, n);
    const float sl = Len(ut);
    if (sl > 1e-4f)
    {
        const V t = ut * (1.0f / sl);
        const float kt = 1.0f + Dot(t, Cross(InvI(b.q, Cross(r, t), p), r));
        float jt = kt > 1e-4f ? -sl / kt : 0.0f;
        if (jt < -mu * jn) jt = -mu * jn;
        b.v = b.v + t * jt;
        b.w = b.w + InvI(b.q, Cross(r, t * jt), p);
    }
    b.w = CapLen(b.w, p.spinMax);
    return jn;
}

// A static plane (ground, wall, ceiling) with normal n under the box's extreme vertex.
inline float Plane(Body& b, V n, float e, float mu, const PP& p)
{
    const V r = Vertex(b.q, n, p);
    const V u = b.v + Cross(b.w, r);
    return Impulse(b, n, r, u, e, mu, p);
}

// The car as a moving box: centre C (world), axes right / up / back (unit), half extents, velocity.
// The body is a sphere of radius rb round its centre against it. Returns the push-out normal (0 = none),
// fills the penetration depth.
inline V CarNormal(const Body& b, V centre, float* depth, const PP& p)
{
    *depth = 0.0f;
    const V d = centre - b.cPos;
    const float lx = Dot(d, b.cR), ly = Dot(d, b.cU), lz = Dot(d, b.cB);
    const float ex = b.cHx + p.carMargin, ey = b.cHy + p.carMargin, ez = b.cHz + p.carMargin;
    const float qx = Clampf(lx, -ex, ex), qy = Clampf(ly, -ey, ey), qz = Clampf(lz, -ez, ez);
    const bool inside = qx == lx && qy == ly && qz == lz;
    if (!inside)
    {
        const V off = b.cR * (lx - qx) + b.cU * (ly - qy) + b.cB * (lz - qz);
        const float dist = Len(off);
        if (dist >= p.rb) return V{ 0, 0, 0 };
        *depth = p.rb - dist;
        V n = Norm(off, b.cU);
        if (Dot(n, b.cU) < -0.2f) n = b.cU;                              // never pushed under the car
        // the nose is not a wall: bumper, bonnet and windscreen slope back, so the front face lifts him onto it
        const V fwd = -b.cB;
        if (Dot(n, fwd) > 0.7f) n = Norm(fwd + b.cU * 0.3f, fwd);         // a shove ahead with a little lift (a ramp threw them straight up)
        return n;
    }
    // inside the box: out along the shallowest of up / the sides / front / back (never down)
    const float px = ex - std::fabs(lx), py = ey - ly, pz = ez - std::fabs(lz);
    if (py <= px && py <= pz) { *depth = py + p.rb; return b.cU; }
    if (px <= pz) { *depth = px + p.rb; return b.cR * (lx >= 0 ? 1.0f : -1.0f); }
    *depth = pz + p.rb;
    if (lz < 0) return Norm(-b.cB + b.cU * 0.3f, b.cU);                 // through the nose: out ahead of it
    return b.cB;
}

inline void CarContact(Body& b, float dt, const PP& p)
{
    if (!b.car) return;
    const V centre = b.c;
    float depth = 0.0f;
    const V n = CarNormal(b, centre, &depth, p);
    if (!(depth > 0.0f)) return;
    const V r = n * (-p.rb);
    const V u = b.v + Cross(b.w, r) - b.cVel;
    if (Impulse(b, n, r, u, p.eCar, p.muCar, p) > 0.0f) ++b.carPushes;
    // out of it: a velocity that takes the depth away over a few steps (the engine's sweep moves him)
    const float push = Clampf(depth * p.beta / (dt > 1e-3f ? dt : 1e-3f), 0.0f, p.carPush);
    const float vn = Dot(b.v - b.cVel, n);
    if (vn < push) b.v = b.v + n * (push - vn);
}

// ---- one step, before the engine's sweep -------------------------------------------------------
struct StepOut { V vP; bool write; };

inline StepOut Pre(Body& b, V P, float dt, const PP& p)
{
    StepOut o{ V{ 0, 0, 0 }, false };
    if (!(dt > 0.0f) || !Fin(dt)) return o;
    if (dt > 0.05f) dt = 0.05f;
    b.t += dt;
    // where the engine has him against where the model had him (a step that the engine moved on its own)
    if (!b.cInit) { b.c = P + V{ 0, b.s, 0 }; b.cInit = true; b.c0y = b.peak = b.c.y; b.vy0 = b.v.y; }
    b.drift = Len(P + V{ 0, b.s, 0 } - b.c);
    if (b.drift > b.maxDrift) b.maxDrift = b.drift;
    if (!(b.drift < 3.0f)) { b.c = P + V{ 0, b.s, 0 }; ++b.resyncs; }   // hopeless (a teleport, a respawn): follow the engine
    b.cPreY = b.c.y;
    if (b.car)
    {
        b.carT += dt;
        b.cPos = b.cPos + b.cVel * dt;                                 // between refreshes
        bool over = false;                                              // still on / over the car: keep it (3 s at most)
        if (b.carT > p.carTime)
        {
            const V d = b.c - b.cPos;
            over = std::fabs(Dot(d, b.cR)) < b.cHx + p.rb && std::fabs(Dot(d, b.cB)) < b.cHz + p.rb && Dot(d, b.cU) < b.cHy + 2.0f * p.hy;
        }
        if (b.carT > 3.0f || (b.carT > p.carTime && !over)) b.car = false;
        else CarContact(b, dt, p);
    }
    if (!b.flat)
    {
        b.v.y -= p.g * dt;
        const float k = 1.0f - p.drag * dt;
        b.v = b.v * (k > 0 ? k : 0);
        const float ka = 1.0f - (b.grounded ? p.rollDamp : p.angDrag) * dt;
        b.w = b.w * (ka > 0 ? ka : 0);
        if (b.v.y > p.maxUp) b.v.y = p.maxUp;                          // never a rocket, whatever pushed him
        b.q = QStep(b.q, b.w, dt);
        if (!b.grounded) b.airT += dt;
        b.c = b.c + b.v * dt;
    }
    else
    {   // lying down: onto the nearest face, still
        b.flatT += dt;
        b.q = QSlerpTo(b.flatFrom, b.flatTo, Clampf(b.flatT / p.flatTime, 0.0f, 1.0f));
        b.v = V{ 0, b.grounded ? 0.0f : b.v.y - p.g * dt, 0 };
        b.w = V{ 0, 0, 0 };
        if (b.flatT >= p.flatTime) { b.holdT += dt; if (b.holdT >= p.hold) b.settled = true; }
        b.c = V{ b.c.x, b.c.y + b.v.y * dt, b.c.z };
    }
    const float s = Support(b.q, p);
    b.s = s;
    if (b.c.y > b.peak) b.peak = b.c.y;
    // the capsule goes exactly where the model's centre wants it (any engine-side motion is taken back)
    const V want = b.c - V{ 0, s, 0 };
    o.vP = CapLen((want - P) * (1.0f / dt), Len(b.v) + 25.0f);
    // rest: on the ground and slow for restTime, or too long in the air -> lie down
    const bool slow = Len(b.v) < p.restSpeed && Len(b.w) < p.restSpin;
    b.restT = (b.grounded && slow) ? b.restT + dt : 0.0f;
    if (!b.flat && (b.restT >= p.restTime || b.t >= p.maxAir))
    {
        b.flat = true; b.flatT = 0.0f; b.holdT = 0.0f;
        b.flatFrom = b.q;
        const V az = QRot(b.q, V{ 0, 0, 1 });
        b.flatTo = QNorm(QMul(QFromTo(az, V{ 0, az.y >= 0 ? 1.0f : -1.0f, 0 }), b.q));
    }
    b.acc = (b.v - b.vLast) * (1.0f / dt);
    b.alpha = (b.w - b.wLast) * (1.0f / dt);
    b.vLast = b.v; b.wLast = b.w;
    o.write = Fin(o.vP) && Fin(b.q.x) && Fin(b.q.w);
    if (!o.write) { b.v = V{ 0, 0, 0 }; b.w = V{ 0, 0, 0 }; b.q = Q{ 0, 0, 0, 1 }; o.vP = V{ 0, 0, 0 }; }
    return o;
}

// ---- after the sweep: where the capsule got to against where it was sent ----------------------
enum : uint8_t { kHitNone = 0, kHitGround = 1, kHitWall = 2, kHitCeiling = 4 };
inline uint8_t Post(Body& b, V pre, V post, V vP, bool groundBody, float dt, const PP& p)
{
    if (!(dt > 0.0f) || !Fin(post) || !Fin(pre)) return kHitNone;
    if (dt > 0.05f) dt = 0.05f;
    const V want = pre + vP * dt;
    const V sh = want - post;                                           // > 0 along the move = the world took it off
    uint8_t hit = kHitNone;
    // (the 11-28 build had these signs the wrong way round: "ground" when the engine took him LOWER than sent,
    //  "ceiling" when it took him HIGHER - and then adopted that position)
    // A floor stops a fall; it never lifts him above where the step started (a kerb when moving: 0.3 u). Anything
    // higher is the engine moving him on its own: not a contact, never adopted (else it ratchets him up each step).
    const float mh0 = std::sqrt(vP.x * vP.x + vP.z * vP.z) * dt;
    // (a kerb is climbed by creeping: at most 0.01 u per step, 0.3 u/s at 30 fps)
    (void)mh0;
    const float lift = post.y - pre.y, liftOk = 0.01f;
    const bool liftOff = b.t < 0.15f && b.v.y > 0.0f;                     // leaving the ground: ignore it under him
    const bool downBlocked = !liftOff && vP.y < 0.0f && -sh.y > 0.3f * -vP.y * dt + 0.002f && lift <= liftOk;
    b.grounded = downBlocked || (!liftOff && groundBody && vP.y <= 0.5f && lift <= liftOk);
    if (b.grounded)
    {
        hit |= kHitGround;
        const float vy = b.v.y;
        if (Plane(b, V{ 0, 1, 0 }, p.e, p.mu, p) > 0.0f && vy < -p.restBounce) ++b.bounces;
        if (b.v.y < 0.0f) b.v.y = 0.0f;
    }
    else if (!liftOff && vP.y > 0.0f && sh.y > 0.3f * vP.y * dt + 0.002f && lift >= -0.02f)
    {
        hit |= kHitCeiling;
        Plane(b, V{ 0, -1, 0 }, p.eWall, p.mu, p);
        if (b.v.y > 0.0f) b.v.y = 0.0f;
    }
    const V shh{ sh.x, 0, sh.z };
    const float mh = std::sqrt(vP.x * vP.x + vP.z * vP.z) * dt;
    const V vh{ vP.x, 0, vP.z };
    if (Len(shh) > 0.03f && Len(shh) > 0.5f * mh && Dot(shh, vh) > 0.0f)    // less far than sent: something in the way
    {
        hit |= kHitWall;
        const V n = Norm(-shh, V{ 1, 0, 0 });
        if (Plane(b, n, p.eWall, p.mu, p) > 0.0f) ++b.walls;
        const float vn = Dot(b.v, n);
        if (vn < 0.0f) b.v = b.v - n * vn;                              // never into the wall
    }
    if (!Fin(b.v) || !Fin(b.w)) { b.v = V{ 0, 0, 0 }; b.w = V{ 0, 0, 0 }; }
    // the world stopped him: the model takes the world's word on the blocked axes only (never an engine push)
    // (a floor stops him where it is, but never puts his centre above where it was before this step)
    if (hit & kHitGround) { const float y = post.y + b.s, top = b.cPreY + liftOk; b.c.y = y < top ? y : top; }
    if (hit & kHitCeiling) { const float y = post.y + b.s; if (y < b.c.y) b.c.y = y; }
    if (hit & kHitWall) { b.c.x = post.x; b.c.z = post.z; }
    return hit;
}

// ---- the launch --------------------------------------------------------------------------------
// The spin a push at hit point r (from the centre, world) with velocity change dv gives: spinK x I^-1 (r x dv), capped.
inline V SpinFrom(Q q, V r, V dv, const PP& p) { return CapLen(InvI(q, Cross(r, dv), p) * p.spinK, p.spinMax); }

// The lift a car at `speed` gives: a low arc whose peak grows from arc_min (a slow car) to arc_max (30 u/s),
// vy = sqrt(2 g h), never more than max_up.
inline float ArcPeak(float speed, const rgm::Params& rp)
{
    if (!(speed == speed)) return 0.0f;
    if (speed < 6.0f) return rp.arc_min * Clampf(0.25f + 0.75f * (speed - 4.0f) / 2.0f, 0.25f, 1.0f);   // a slow hit: a topple
    return rp.arc_min + (rp.arc_max - rp.arc_min) * Clampf((speed - 6.0f) / 19.0f, 0.0f, 1.0f);
}
inline float ArcUp(float speed, const rgm::Params& rp, const PP& p)
{
    const float h = ArcPeak(speed, rp);
    const float vy = std::sqrt(2.0f * p.g * (h > 0 ? h : 0));
    return vy < p.maxUp ? vy : p.maxUp;
}

// ---- the car's real box (from its wheels) and the contact test ------------------------------------
// The wheels' rest (mount) positions in model space (wheel +0xC0) and radii (+0x1A4) give the footprint:
// half width = the widest wheel + 0.15 (the tyre's half width), half length = the farthest axle + radius + an
// overhang (0.35), bottom = the lowest tyre's foot, height `height` above it. Centre / half extents in model space.
struct CarBox { V c; float hx, hy, hz; bool fromWheels; };
inline CarBox BoxFromWheels(const V* rest, const float* radius, int n, float height)
{
    CarBox b{ V{ 0, 0.35f, 0 }, 0.9f, 0.75f, 2.0f, false };            // no wheels (a boat, a bad read): a small car
    float mx = 0, mz = 0, lo = 1e9f, cz0 = 1e9f, cz1 = -1e9f, rmax = 0; int ok = 0;
    for (int i = 0; i < n && i < 16; ++i)
    {
        if (!Fin(rest[i]) || !(radius[i] > 0.05f && radius[i] < 2.0f) || std::fabs(rest[i].x) > 3 || std::fabs(rest[i].z) > 6) continue;
        ++ok;
        mx = std::fmax(mx, std::fabs(rest[i].x)); mz = std::fmax(mz, std::fabs(rest[i].z)); rmax = std::fmax(rmax, radius[i]);
        lo = std::fmin(lo, rest[i].y - radius[i]);
        cz0 = std::fmin(cz0, rest[i].z); cz1 = std::fmax(cz1, rest[i].z);
    }
    if (ok < 2) return b;
    const float h = Clampf(height, 0.5f, 4.0f);
    b.hx = Clampf(mx + 0.15f, 0.3f, 2.5f);
    b.hz = Clampf(0.5f * (cz1 - cz0) + rmax + 0.35f, 0.6f, 6.0f);
    b.hy = 0.5f * h;
    b.c = V{ 0, lo + b.hy, 0.5f * (cz0 + cz1) };
    b.fromWheels = true;
    return b;
}

// The gap between a standing person (a vertical capsule: feet, height, radius) and an oriented box (centre, unit
// axes right / up / back, half extents): the closest distance minus the radius (< 0 = overlapping). The capsule's
// axis is sampled (9 points), exact enough at these sizes.
inline float CapsuleBoxGap(V feet, float height, float radius, V c, V R, V U, V B, float hx, float hy, float hz, V* dirOut = nullptr)
{
    float best = 1e9f; V bestD{ 0, 0, 0 };
    for (int i = 0; i <= 8; ++i)
    {
        const V p = feet + V{ 0, radius + (height - 2 * radius) * (i / 8.0f), 0 };
        const V d = p - c;
        const float lx = Dot(d, R), ly = Dot(d, U), lz = Dot(d, B);
        const float qx = Clampf(lx, -hx, hx), qy = Clampf(ly, -hy, hy), qz = Clampf(lz, -hz, hz);
        const V off = R * (lx - qx) + U * (ly - qy) + B * (lz - qz);
        float dist = Len(off);
        if (dist == 0.0f) dist = -std::fmin(std::fmin(hx - std::fabs(lx), hy - std::fabs(ly)), hz - std::fabs(lz));   // inside
        if (dist < best) { best = dist; bestD = off; }
    }
    if (dirOut) *dirOut = Norm(bestD, V{ 0, 0, 0 });
    return best - radius;
}

// A person hit by a car starts clear of its box: the engine's capsule pinned inside the car's collision can go
// neither up nor ahead (11-30 log: step 1 "sent up, got nothing", hit wall + ceiling). Ahead of the nose (or out of
// the nearer side for a glancing hit) by his radius + 5 cm, and 5 cm up. Returns the new feet position.
inline V ClearOfCar(V feet, float height, float radius, V c, V R, V U, V B, float hx, float hy, float hz)
{
    V out = feet + V{ 0, 0.05f, 0 };
    if (CapsuleBoxGap(feet, height, radius, c, R, U, B, hx, hy, hz) > 0.03f) return out;
    const V d = feet - c;
    const float lx = Dot(d, R), lz = Dot(d, B);
    const float m = radius + 0.05f;
    const float front = lz - (-(hz + m));                                 // > 0: this far behind the clear line ahead of the nose
    const float side = (hx + m) - std::fabs(lx);                          // > 0: this far inside the clear line at the side
    if (front <= side || side <= 0.0f) { if (front > 0.0f) out = out - B * front; }
    else out = out + R * (lx >= 0.0f ? side : -side);
    (void)U; (void)hy;
    return out;
}

// 11-30 second play: ClearOfCar's sideways move showed as a 2 u jump. The start is now at most `maxShift` (0.3 u)
// along the car's travel (out ahead of the bumper surface), never sideways; the car's collision is then kept off
// him by the ghost steps (GhostStep) instead.
inline V NudgeAlongTravel(V feet, float height, float radius, V c, V R, V U, V B, float hx, float hy, float hz, V carVel, float maxShift)
{
    V out = feet + V{ 0, 0.05f, 0 };
    const V d = Norm(V{ carVel.x, 0, carVel.z }, V{ 0, 0, 0 });
    if (Len(d) < 0.5f) return out;
    float lo = 0.0f, hi = maxShift;
    if (CapsuleBoxGap(feet, height, radius, c, R, U, B, hx, hy, hz) > 0.03f) return out;
    if (CapsuleBoxGap(feet + d * hi, height, radius, c, R, U, B, hx, hy, hz) <= 0.03f) return out + d * hi;   // as far as allowed
    for (int i = 0; i < 12; ++i) { const float m = 0.5f * (lo + hi); if (CapsuleBoxGap(feet + d * m, height, radius, c, R, U, B, hx, hy, hz) > 0.03f) hi = m; else lo = m; }
    return out + d * hi;
}

// The ghost steps: the first moments of a car-hit body skip the engine's capsule move (its collision would hold him
// inside the car's hull): while young (< ghostTime) or still overlapping the car (< 2 x ghostTime), as long as he is
// not falling below where he started.
inline bool GhostStep(const Body& b, float tSince, float ghostTime, bool overlapsCar, float y, float startY)
{
    if (!b.car) return false;
    if (y < startY - 0.02f) return false;
    if (tSince < ghostTime) return true;
    return overlapsCar && tSince < 2.0f * ghostTime;
}

// Our own run-over test for a fast player car: its box swept from the last frame's centre to this frame's plus one
// frame ahead, in steps of at most 0.25 u, against a standing person (feet, height, radius). The engine's own test
// misses people between frames at speed (11-30: only hits at 13 - 14 u/s were seen). Fills the smallest gap.
inline bool SweptHit(V feet, float height, float radius, V cPrev, V cNow, V vel, float dt, V R, V U, V B, float hx, float hy, float hz,
                     float margin, float* gapOut = nullptr)
{
    const V end = cNow + vel * dt;
    const float len = Len(end - cPrev);
    const int n = Clampi(static_cast<int>(len / 0.25f) + 1, 1, 64);
    float best = 1e9f;
    for (int i = 0; i <= n; ++i)
    {
        const V c = cPrev + (end - cPrev) * (static_cast<float>(i) / n);
        const float g = CapsuleBoxGap(feet, height, radius, c, R, U, B, hx, hy, hz);
        if (g < best) best = g;
    }
    if (gapOut) *gapOut = best;
    return best <= margin;
}

// The throw's horizontal direction held within maxDeg of the car's heading d (unit, horizontal): a glancing hit
// deflects, it never sends him off at right angles to the car.
inline V ClampToHeading(V v, V d, float maxDeg)
{
    const V h{ v.x, 0, v.z };
    const float l = Len(h);
    if (!(l > 1e-4f)) return v;
    const V u = h * (1.0f / l);
    const float c = Clampf(Dot(u, d), -1.0f, 1.0f), lim = std::cos(maxDeg * kDeg);
    if (c >= lim) return v;
    const V side = Norm(u - d * Dot(u, d), V{ 0, 0, 0 });
    const V nu = d * lim + side * std::sqrt(std::fmax(1.0f - lim * lim, 0.0f));
    return V{ nu.x * l, v.y, nu.z * l };
}
inline float AngleToHeading(V v, V d) { const V h = Norm(V{ v.x, 0, v.z }, d); return std::acos(Clampf(Dot(h, d), -1.0f, 1.0f)) / kDeg; }

struct CarHit
{
    V carPos, carR, carU, carB, carVel;       // the car's centre, axes (unit), velocity
    float hx, hy, hz;
    V feet;                                   // the person's position (feet)
    float heading;                            // his heading (radians, ch+0x218)
};
enum : uint8_t { kCarry = 0, kVault = 1 };
struct Launch { V v, w; Q q; uint8_t mode; float hitH; bool ok; };

// How a car hit throws him. vault: the bonnet roll (a low centred hit at a moderate speed): along the car at
// vault_along of its speed, up enough to clear the roof over the car's length; carry: ahead of the car at
// carry x its speed (a glancing hit less, and sideways) so it can never catch him. Spin from where he was hit.
inline Launch FromCarHit(const CarHit& h, const rgm::Params& rp, const PP& p, float rnd)
{
    Launch L{};
    L.q = QHeading(h.heading);
    V vh{ h.carVel.x, 0, h.carVel.z };
    const float speed = Len(vh);
    if (!(speed > 0.5f) || !Fin(speed)) return L;
    const V d = vh * (1.0f / speed);
    const V side = Norm(Cross(V{ 0, 1, 0 }, d) * -1.0f, h.carR);            // the car's right, horizontal
    const V rel = h.feet - h.carPos;
    const float lx = Dot(rel, side);
    const float sf = Clampf(lx / (h.hx + 0.3f), -1.0f, 1.0f);
    const float k = rp.strength;
    // where the bumper struck him, above his feet
    const float bumper = (h.carPos.y + rp.bumper_dy) - h.feet.y;
    L.hitH = Clampf(bumper, 0.1f, 2.0f * p.hy * 0.95f);
    const float roof = (h.carPos.y + h.hy + 0.1f) - h.feet.y;                 // the roof above his feet
    const float bonnet = (h.carPos.y + h.hy * 0.25f) - h.feet.y;
    bool vault = rp.vault && speed >= rp.vault_min && speed <= rp.vault_max && std::fabs(sf) < 0.6f && L.hitH < p.hy && rnd < rp.vault_chance;
    if (vault)
    {
        const float along = speed * rp.vault_along;
        const float vr = speed - along;                                     // the car passes under him at this
        const float len = 2.0f * h.hz + 0.4f;
        const float t1 = 0.35f * len / vr, T = 0.7f * len / vr;            // over the windscreen, and the roof's end
        const float need = roof - (bonnet > 0 ? bonnet : 0) + 0.05f;
        float vy = 0.0f;
        const float ts[2] = { t1, T };
        for (float tt : ts) { const float need_vy = need / tt + 0.5f * p.g * tt; if (need_vy > vy) vy = need_vy; }
        if (vy * k <= p.maxUp)                                              // only if a low arc clears the roof; else a carry
        {
            L.mode = kVault;
            L.v = d * (along * k) + side * (sf * speed * rp.side_k * 0.5f * k) + V{ 0, vy * k, 0 };
        }
        else vault = false;
    }
    if (!vault)
    {
        L.mode = kCarry;
        const float along = speed * rp.carry * (1.0f - 0.35f * std::fabs(sf));
        L.v = d * (along * k) + side * (sf * speed * rp.side_k * k) + V{ 0, ArcUp(speed, rp, p) * k, 0 };
    }
    // mostly horizontal, readable: up at most max_up, the whole throw at most 1.3 x the car's speed + 1
    L.v = ClampToHeading(L.v, d, rp.max_deflect);                      // from the car, never from his dodge
    if (L.v.y > p.maxUp) L.v.y = p.maxUp;
    {   // the whole throw at most 1.3 x the car + 1 (and max_speed): the horizontal part gives way, the low arc stays
        const float cap = std::fmin(rp.max_speed, 1.3f * speed + 1.0f);
        const float hmax = std::sqrt(std::fmax(cap * cap - L.v.y * L.v.y, 0.0f));
        const V hv = CapLen(V{ L.v.x, 0, L.v.z }, hmax);
        L.v = V{ hv.x, L.v.y, hv.z };
    }
    // the spin: pushed at hitH above the feet, from the side he was struck (low = head over heels toward the car)
    const V r = V{ 0, L.hitH - p.hy, 0 } + side * (-sf * p.hx);
    L.w = SpinFrom(L.q, r, L.v, p);
    L.ok = Fin(L.v) && Fin(L.w);
    return L;
}

// A blast: outward and up (rgm::FromBlast), the push at the blast's height on him (low = feet first out).
inline Launch FromBlastHit(V v, V centre, V feet, float heading, const PP& p, float rnd)
{
    Launch L{};
    L.q = QHeading(heading);
    L.v = v; L.mode = kCarry;
    if (L.v.y > p.maxUp) L.v.y = p.maxUp;
    L.hitH = Clampf(centre.y - feet.y, 0.1f, 2.0f * p.hy * 0.95f);
    const V out = Norm(V{ v.x, 0, v.z }, V{ 1, 0, 0 });
    const V side = Cross(V{ 0, 1, 0 }, out);
    const V r = V{ 0, L.hitH - p.hy, 0 } + side * ((rnd - 0.5f) * p.hx);
    L.w = SpinFrom(L.q, r, v, p);
    L.ok = Fin(L.v) && Fin(L.w);
    return L;
}

// ---- limbs: damped hinges on the torso ---------------------------------------------------------
enum LimbKind : uint8_t { kLegL = 0, kLegR = 1, kArmL = 2, kArmR = 3, kHead = 4, kLimbs = 5 };
struct Limb { float th, thd; };
struct Limbs { Limb l[kLimbs]; };

struct LimbDef { V pivot, axis, hang; float len; };
inline LimbDef DefOf(int i, const PP& p)
{
    const float H = 2.0f * p.hy;
    switch (i)
    {
    case kLegL: return LimbDef{ V{ -0.4f * p.hx, -0.08f * H, 0 }, V{ 1, 0, 0 }, V{ 0, -1, 0 }, 0.2f * H };
    case kLegR: return LimbDef{ V{ 0.4f * p.hx, -0.08f * H, 0 }, V{ 1, 0, 0 }, V{ 0, -1, 0 }, 0.2f * H };
    case kArmL: return LimbDef{ V{ -0.85f * p.hx, 0.22f * H, 0 }, V{ 1, 0, 0 }, V{ 0, -1, 0 }, 0.16f * H };
    case kArmR: return LimbDef{ V{ 0.85f * p.hx, 0.22f * H, 0 }, V{ 1, 0, 0 }, V{ 0, -1, 0 }, 0.16f * H };
    default:    return LimbDef{ V{ 0, 0.36f * H, 0 }, V{ 0, 1, 0 }, V{ 0, 0, -1 }, 0.08f * H };
    }
}
static inline float WrapPi(float a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }

// One step of the limbs, from the torso's state (b.acc, b.alpha, b.w, gravity), in the body frame.
inline void StepLimbs(Limbs& L, const Body& b, float dt, const PP& p)
{
    if (!(dt > 0.0f) || !Fin(dt)) return;
    if (dt > 0.05f) dt = 0.05f;
    const Q iq = QConj(b.q);
    const V gB = QRot(iq, V{ 0, -p.g, 0 }), aB = QRot(iq, b.acc), wB = QRot(iq, b.w), alB = QRot(iq, b.alpha);
    const float damp = p.limbDamp * (b.flat ? 5.0f : 1.0f);              // lying: the limbs drag on the ground
    for (int i = 0; i < kLimbs; ++i)
    {
        Limb& m = L.l[i];
        const LimbDef d = DefOf(i, p);
        const V u = QRot(QAxis(d.axis, m.th), d.hang);
        const V s = d.pivot + u * d.len;
        const V frame = aB + Cross(alB, s) + Cross(wB, Cross(wB, s));
        const V gEff = gB - frame;
        const V t = Cross(d.axis, u);
        float a = p.limbGain * Dot(gEff, t) / d.len - damp * m.thd;
        if (i == kHead) a -= p.headSpring * m.th;
        else if (i <= kLegR) a -= p.legSpring * m.th;
        m.thd = Clampf(m.thd + a * dt, -40.0f, 40.0f);
        m.th += m.thd * dt;
        float lo = -kPi, hi = kPi;
        if (i <= kLegR) { lo = -p.legBack; hi = p.legFwd; }
        else if (i == kHead) { lo = -p.headMax; hi = p.headMax; }
        if (i == kArmL || i == kArmR) m.th = WrapPi(m.th);
        else if (m.th > hi) { m.th = hi; if (m.thd > 0) m.thd = m.thd > 3.0f ? -0.2f * m.thd : 0.0f; }   // a flop off the stop, else it rests on it
        else if (m.th < lo) { m.th = lo; if (m.thd < 0) m.thd = m.thd < -3.0f ? -0.2f * m.thd : 0.0f; }
        if (!Fin(m.th) || !Fin(m.thd)) { m.th = 0; m.thd = 0; }
    }
}

// The rotation (body / model frame) a limb's hinge adds on top of the animated pose.
inline Q LimbRot(const Limbs& L, int i, const PP& p, int sign)
{
    const LimbDef d = DefOf(i, p);
    return QAxis(d.axis, L.l[i].th * (sign < 0 ? -1.0f : 1.0f));
}

// ---- which skeleton joint is which (by name) ---------------------------------------------------
// kind: 0 leg, 1 arm, 2 head, -1 other; side: -1 left, 1 right, 0 none. The hands / feet / fingers / hair /
// hats / accessories are not limbs.
struct JointClass { int kind, side; };
inline JointClass ClassifyJoint(const char* name)
{
    JointClass c{ -1, 0 };
    if (!name || !name[0]) return c;
    using rgm::HasI;
    static const char* const skip[] = { "hand", "foot", "feet", "finger", "toe", "hair", "hat", "helmet", "acc", "prop", "weapon",
                                        "tool", "cam", "eye", "jaw", "mouth", "attach", "locator", "null", "socket", "hold", "pivot", "tail", "wing" };
    for (const char* s : skip) if (HasI(name, s)) return c;
    if (HasI(name, "leg") || HasI(name, "hip") || HasI(name, "thigh")) c.kind = 0;
    else if (HasI(name, "arm") || HasI(name, "shoulder")) c.kind = 1;
    else if (HasI(name, "head") || HasI(name, "neck")) c.kind = 2;
    else return c;
    if (HasI(name, "left")) c.side = -1;
    else if (HasI(name, "right")) c.side = 1;
    else
    {
        // short side markers: l_ / _l / L at the start or the end, r_ / _r / R
        size_t n = 0; while (name[n] && n < 96) ++n;
        auto lo = [](char ch) { return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch; };
        const char a = lo(name[0]), b2 = n > 1 ? name[1] : 0, z = lo(name[n - 1]), y = n > 1 ? name[n - 2] : 0;
        if ((a == 'l' && (b2 == '_' || (b2 >= 'A' && b2 <= 'Z'))) || (z == 'l' && (y == '_' || y == '.'))) c.side = -1;
        else if ((a == 'r' && (b2 == '_' || (b2 >= 'A' && b2 <= 'Z'))) || (z == 'r' && (y == '_' || y == '.'))) c.side = 1;
    }
    if (c.kind != 2 && c.side == 0) c.kind = -1;                          // a leg / arm must have a side
    return c;
}
// The limb slot for a classified joint (-1 = none)
inline int LimbOf(JointClass c)
{
    if (c.kind == 0) return c.side < 0 ? kLegL : kLegR;
    if (c.kind == 1) return c.side < 0 ? kArmL : kArmR;
    if (c.kind == 2) return kHead;
    return -1;
}

} // namespace rgp
