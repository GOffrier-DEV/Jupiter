// Scene constants and camera, ported 1:1 from examples/warfront.html and shared/engine.js.
// Composition, camera and jump timing are locked: change them there first, then here, and run the camera test.
// Portable C++ (no XDK types) so the same code is checked against the prototype on a PC.
#pragma once
#include <math.h>
#include <string.h>

struct V3 { float x, y, z; };
static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
static inline V3 norm(V3 a) { float l = len(a); return mul(a, 1.0f / (l > 0 ? l : 1.0f)); }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline V3 lerp(V3 a, V3 b, float t) { return add(a, mul(sub(b, a), t)); }
static inline float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static inline float ease(float t) { return t < .5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }

enum { WORLDS = 5 };
struct Planet { V3 C; float R; V3 albedo, bounce, atm; };
struct Shot { float az, el, d, x, y, fov, roll; };
struct Cam { V3 pos, f, r, u; float th; };           // th = tan(half vertical fov)
enum JumpKind { JUMP_STD, JUMP_SNAP, JUMP_SLING, JUMP_WRONG };

// Games, Homebrew, Media, Profile, System. albedo is a stand-in until the baked maps arrive (system 3).
static const Planet kPlanets[WORLDS] = {
    { {   0,  0,   0 }, 2.30f, { .46f, .27f, .14f }, { .50f, .30f, .18f }, { .95f, .62f, .38f } },
    { {  34,  5, -26 }, 1.10f, { .12f, .10f, .09f }, { .30f, .10f, .04f }, { 1.0f, .42f, .18f } },
    { { -30, -6, -38 }, 1.20f, { .10f, .15f, .24f }, { .20f, .24f, .30f }, { .36f, .62f, 1.0f } },
    { { -46,  8,  16 }, 0.90f, { .40f, .36f, .31f }, { .30f, .28f, .24f }, { 1.0f, 1.0f, 1.0f } },
    { {  22, -9,  40 }, 1.15f, { .22f, .12f, .10f }, { .34f, .07f, .05f }, { 1.0f, .30f, .20f } },
};
static const Shot kShots[WORLDS] = {
    { -1.28f, .15f, 2.30f, .60f, -.02f, .55f,  .16f },
    { -1.45f, .20f, 2.15f, .60f, -.10f, .55f, -.12f },
    { -1.80f, .10f, 1.95f, .64f, -.22f, .55f,  .14f },
    { -1.30f, .08f, 2.10f, .60f,  .06f, .55f, -.08f },
    { -1.62f, .06f, 1.98f, .62f, -.14f, .55f, -.10f },
};
static const float kSunColor[3] = { 3.0f, 2.45f, 2.0f };
static const float kShake = .6f, kFlightSeconds = 1.1f, kAspect = 16.0f / 9.0f;
static inline V3 sunDir() { return norm(v3(.86f, .17f, .48f)); }

static inline Cam shotCam(const Shot& s, int i, float dt)
{
    const Planet& p = kPlanets[i];
    const V3 sun = sunDir();
    const float az = atan2f(sun.z, sun.x) + s.az + dt, cl = cosf(s.el), d = s.d * p.R;
    Cam c;
    c.pos = add(p.C, v3(cosf(az) * cl * d, sinf(s.el) * d, sinf(az) * cl * d));
    V3 f = norm(sub(p.C, c.pos)), r = norm(cross(f, v3(0, 1, 0))), u = cross(r, f);
    const float th = s.fov, ta = th * kAspect;
    f = norm(sub(sub(f, mul(r, s.x * ta)), mul(u, s.y * th)));
    r = norm(cross(f, v3(0, 1, 0)));
    u = cross(r, f);
    const float cr = cosf(s.roll), sr = sinf(s.roll);
    c.f = f; c.r = add(mul(r, cr), mul(u, sr)); c.u = add(mul(u, cr), mul(r, -sr)); c.th = th;
    return c;
}

// The jump. P is distance covered, Z the lens, near how far past the resting shot we slam in.
static inline float jumpP(float t, JumpKind v)
{
    if (v == JUMP_SNAP) return t < .42f ? 0.0f : 1.0f;
    if (t < .13f) return 0;
    if (t < .20f) { float q = (t - .13f) / .07f; return .45f * q * q; }
    if (t < .62f) return .45f + .50f * (t - .20f) / .42f;
    if (t < .65f) return .95f + .05f * (t - .62f) / .03f;
    return 1;
}
static inline float jumpZ(float t, JumpKind v)
{
    if (v == JUMP_SNAP) return t < .42f ? 1 - .72f * (t / .42f) * (t / .42f) : 1 + .5f * expf(-(t - .42f) * 16);
    if (t < .10f) return 1 - .12f * ease(t / .10f);
    if (t < .13f) return .88f;
    if (t < .20f) return .88f + .72f * sqrtf((t - .13f) / .07f);
    if (t < .62f) return 1.60f - .06f * (t - .2f) / .42f;
    if (t < .65f) return 1.54f - .60f * (t - .62f) / .03f;
    return 1 - .06f * expf(-(t - .65f) * 14) * cosf((t - .65f) * 26);
}
static inline float jumpNear(float t, JumpKind v)
{
    const float a = v == JUMP_SNAP ? .42f : .65f;
    if (t < a) return .30f;
    const float x = (t - a) / (1 - a);
    return .30f * expf(-6.5f * x) * cosf(8 * x);
}

struct Flight { bool on, quick; Cam from; float t, rate, side; JumpKind kind; };

struct Director
{
    int tab; float time, kick, lastGo, shake; int jumps; unsigned rng; Flight fl;   // shake: 0..1, a setting
    void init() { memset(this, 0, sizeof *this); time = 20; lastGo = -9; shake = 1; rng = 0x1234567u; }
    float rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) * (1.0f / 16777216.0f); }

    Cam camera() const
    {
        Shot s = kShots[tab];
        if (fl.on) s.d *= 1 - jumpNear(fl.t, fl.kind);
        const Cam a = shotCam(s, tab, .022f * sinf(time * .07f));
        Cam c = a;
        if (fl.on)
        {
            const Cam& o = fl.from;
            const float k = jumpP(fl.t, fl.kind), mid = sinf(k * 3.14159265f);
            V3 pos = add(lerp(o.pos, a.pos, k), v3(0, mid * mid * 3.2f, 0));
            if (fl.kind == JUMP_SLING) pos = add(pos, mul(a.r, mid * 7));
            if (fl.t < .13f && !fl.quick) pos = add(pos, mul(o.f, -.10f * ease(sat(fl.t / .1f))));
            const V3 f = norm(add(lerp(o.f, a.f, k), mul(norm(sub(a.pos, o.pos)), mid * .9f)));
            V3 up = norm(lerp(o.u, a.u, k));
            const V3 r0 = norm(cross(f, up));
            const float bank = mid * (fl.kind == JUMP_SLING ? 1.1f : .10f) * fl.side;
            up = add(mul(up, cosf(bank)), mul(r0, sinf(bank)));
            c.pos = pos; c.f = f; c.r = norm(cross(f, up)); c.u = cross(c.r, f);
            c.th = lerp(o.th, a.th, k) * jumpZ(fl.t, fl.kind);
        }
        const float t = time, h = .0016f * kShake * shake;
        float x = h * (sinf(t * .9f) + .6f * sinf(t * 2.13f)), y = h * (cosf(t * .77f) + .6f * sinf(t * 1.71f));
        if (kick > .002f)
        {
            const float k = (kick * kick < 1 ? kick * kick : 1) * .0022f * shake;
            x += k * (sinf(t * 23) + .5f * sinf(t * 14.3f + 1));
            y += k * (sinf(t * 19 + 2) + .5f * sinf(t * 12.7f));
        }
        const V3 f = norm(add(c.f, add(mul(c.r, x), mul(c.u, y)))), r = norm(cross(f, c.u));
        c.f = f; c.r = r; c.u = cross(r, f);
        return c;
    }
    void go(int i)
    {
        i = (i + WORLDS) % WORLDS;
        if (i == tab) return;
        const Cam from = camera();
        const bool mid = fl.on, quick = mid || time - lastGo < 2.2f;
        lastGo = time; tab = i; jumps++;
        JumpKind k = JUMP_STD;
        if (!quick) { if (jumps % 6 == 3) k = JUMP_WRONG; else { float r = rnd(); k = r < .22f ? JUMP_SNAP : r < .48f ? JUMP_SLING : JUMP_STD; } }
        fl.on = true; fl.quick = mid; fl.from = from; fl.t = mid ? .13f : 0; fl.kind = k; fl.rate = quick ? 1.9f : 1; fl.side = rnd() < .5f ? -1.0f : 1.0f;
    }
    void step(float dt)
    {
        time += dt; kick *= expf(-dt * 3.6f);
        if (!fl.on) return;
        const float was = fl.t, land = fl.kind == JUMP_SNAP ? .42f : .65f;
        const bool stall = fl.kind == JUMP_WRONG && fl.t > .36f && fl.t < .42f;
        fl.t += dt / (fl.kind == JUMP_SNAP ? .62f : kFlightSeconds) * fl.rate * (stall ? .055f : 1);
        if (was < land && fl.t >= land) kick = 1.4f;
        if (fl.t >= 1) fl.on = false;
    }
};
