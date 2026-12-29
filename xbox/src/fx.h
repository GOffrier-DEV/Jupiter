// The battle's damage, timed as in shared/war.js: tracer fire, hits, a ship breaking in two every few seconds, strikes on the ground.
// Everything in flight is a closed-form function of its start time: update() moves timers and writes a few dozen cards, nothing is simulated.
// draw(): lit scrap. blend(): torn edges, dust, grit, fire, gas, flashes, tracers.
// Test flags: TEST_FX_AGE=0.2f freezes one event that many seconds after its blast, TEST_FX_KIND=0 hit, 1 breakup, 2 ground strike.
#pragma once
#include "fx_state.h"
#include "fx_scrap_vs.h"
#include "fx_scrap_ps.h"
#include "fx_grit_vs.h"
#include "fx_grit_hot_vs.h"
#include "fx_grit_ps.h"
#include "fx_card_vs.h"
#include "fx_card_dust_ps.h"
#include "fx_card_fire_ps.h"
#include "fx_card_flash_ps.h"
#include "fx_card_jet_ps.h"
#include "fx_card_streak_ps.h"
#include "fx_glow_vs.h"
#include "fx_glow_ps.h"
#include "fx_light_vs.h"
#include "fx_light_ps.h"
namespace fx
{
enum Kind { BREAK, HIT, GROUND };
enum { SHAPES = 9, BIG_SHAPES = 6, BOOMS = 24, SHOTS = 48, CARDS = 160, POINTS = 128 };
enum Layer { L_DUST0, L_DUST1, L_FIRE, L_JET, L_FLASH, L_STREAK, LAYERS };

struct Shape { UINT verts, indices, firstVertex, firstIndex, copies, n[2], first[2]; };                          // n, first: copies thrown by a break and by a hit
struct Boom { bool on; Kind kind; V3 p, v, ax[3], J; float S, t, life, ecl, flash; UINT seed; int ship; };       // ax: local frame; z is the hull's long axis or the surface normal
struct Shot { bool on; V3 o, d; float t, speed, len, bright; bool hit; V3 n; int ship; };
struct Card { float p[4], x[4], y[4], c[4], l[4]; };                                                             // 80 bytes, see fx_card.hlsl

static Shape shape[SHAPES]; static UINT grit[4], gritFirst[4]; static V3 hullPoint[2][POINTS], hullNormal[2][POINTS];
static D3DVertexBuffer *shapeVB, *instVB, *gritVB; static D3DIndexBuffer* shapeIB; static D3DTexture* tex[6];    // dust break a b, dust hit a b, fire, jet
static D3DVertexDeclaration *scrapDecl, *gritDecl, *cardDecl, *glowDecl, *hullDecl;
static D3DVertexShader *scrapVS, *gritVS, *hotVS, *cardVS, *glowVS, *lightVS; static D3DPixelShader *scrapPS, *gritPS, *glowPS, *lightPS, *cardPS[LAYERS];
static Stream<Card> cards; static Card pool[LAYERS][CARDS]; static UINT cardN[LAYERS], cardFirst[LAYERS];

static Boom boom[BOOMS]; static Shot shot[SHOTS];
static V3 drift; static float seen = -1;                // the breakup ships.h is playing: its drift, and how far into it we have reacted
static int world = -1; static bool flying, flashOn; static UINT rng = 0x2f6e2b1u; static float now, lastFlash = -9, tShot, tHit, tBreak, tStrike;

// ---- random numbers: rnd() runs along with the battle, hash() belongs to one event so that it looks the same every frame
static float rnd() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) * (1.0f / 16777216.0f); }
static float hash(UINT s, UINT i) { UINT h = s * 374761393u + i * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h >> 8) * (1.0f / 16777216.0f); }
static V3 rv(float k) { const float a = rnd(), b = rnd(), c = rnd(); return v3((a - .5f) * k, (b - .5f) * k, (c - .5f) * k); }
static V3 hv(UINT s, UINT i) { return v3(hash(s, i) - .5f, hash(s, i + 1) - .5f, hash(s, i + 2) - .5f); }
static float smooth(float a, float b, float x) { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }
static V3 axisOf(const float* m, int k) { return v3(m[k], m[3 + k], m[6 + k]); }
static bool whole(const ShipState& s) { return s.mesh % 3 == 0 && s.s > 0; }                                     // the fleet, not old wrecks or a ship in pieces
static float unit() { return kPlanets[world].R * .5f; }
static float sunlight(V3 p) { const Planet& P = kPlanets[world]; const V3 c = sub(P.C, p), s = sunDir(); const float b = dot(c, s); return b > 0 ? smooth(.97f, 1.03f, len(sub(c, mul(s, b))) / P.R) : 1.0f; }

static void load()
{
    DWORD size; BYTE* file = readFile("game:\\media\\fx_mesh.bin", size); const DWORD* h = (const DWORD*)file; if (h[0] != SHAPES) die("fx_mesh.bin"); UINT nv = 0, ni = 0, bi = 0, total[2] = { 0, 0 };
    for (int i = 0; i < 4; i++) grit[i] = h[1 + i];
    for (int i = 0; i < SHAPES; i++)
    {
        const DWORD* q = h + 5 + i * 4; Shape& s = shape[i]; s.verts = q[0]; s.indices = q[1]; s.n[0] = q[2]; s.n[1] = q[3]; s.firstVertex = nv; s.firstIndex = bi; for (int k = 0; k < 2; k++) { s.first[k] = total[k]; total[k] += s.n[k]; }
        s.copies = min(s.n[0], 65535 / s.verts); nv += s.verts; ni += s.indices; bi += s.indices * s.copies;
    }
    for (int i = 0; i < SHAPES; i++) shape[i].first[1] += total[0];                                             // breaks first, then hits, in one buffer
    const BYTE* p = (const BYTE*)(h + 5 + SHAPES * 4); void* m; const UINT inst = total[0] + total[1], gn = grit[0] + grit[1] + grit[2] + grit[3];
    CHECK(dev->CreateVertexBuffer(nv * 20, 0, 0, 0, &shapeVB, NULL)); CHECK(shapeVB->Lock(0, 0, &m, 0)); XMemCpyStreaming_WriteCombined(m, p, nv * 20); shapeVB->Unlock(); p += nv * 20;
    CHECK(dev->CreateIndexBuffer(bi * 2, 0, D3DFMT_INDEX16, 0, &shapeIB, NULL)); CHECK(shapeIB->Lock(0, 0, &m, 0)); WORD* ix = (WORD*)m;
    for (int i = 0; i < SHAPES; i++) { const Shape& s = shape[i]; const WORD* q = (const WORD*)p; for (UINT c = 0; c < s.copies; c++) for (UINT k = 0; k < s.indices; k++) *ix++ = (WORD)(q[k] + c * s.verts); p += (s.indices * 2 + 3) & ~3; }
    shapeIB->Unlock();
    CHECK(dev->CreateVertexBuffer(inst * 24, 0, 0, 0, &instVB, NULL)); CHECK(instVB->Lock(0, 0, &m, 0)); XMemCpyStreaming_WriteCombined(m, p, inst * 24); instVB->Unlock(); p += inst * 24;
    CHECK(dev->CreateVertexBuffer(gn * 16, 0, 0, 0, &gritVB, NULL)); CHECK(gritVB->Lock(0, 0, &m, 0)); XMemCpyStreaming_WriteCombined(m, p, gn * 16); gritVB->Unlock(); p += gn * 16;
    for (int i = 0, a = 0; i < 4; i++) { gritFirst[i] = a; a += grit[i]; }
    const float* f = (const float*)p; for (int k = 0; k < 2; k++) for (int i = 0; i < POINTS; i++, f += 6) { hullPoint[k][i] = v3(f[0], f[1], f[2]); hullNormal[k][i] = v3(f[3], f[4], f[5]); }
    if ((const BYTE*)f != file + size) die("fx_mesh.bin layout"); XPhysicalFree(file); const UINT before = assets.bytes;
    file = readFile("game:\\media\\fx_tex.bin", size); { const BYTE* q = file + 4; if (*(DWORD*)file != 6) die("fx_tex.bin"); for (int i = 0; i < 6; i++) tex[i] = loadTexture(q, assets); } XPhysicalFree(file);
    assets.bytes += nv * 20 + bi * 2 + inst * 24 + gn * 16; cards.create(CARDS);
    { char s[96]; sprintf_s(s, "fx: %.2f MB\n", (assets.bytes - before + 3 * CARDS * sizeof(Card)) / 1048576.0f); OutputDebugStringA(s); }

    const DWORD D = D3DDECLMETHOD_DEFAULT, T = D3DDECLUSAGE_TEXCOORD, P0 = D3DDECLUSAGE_POSITION;
    const D3DVERTEXELEMENT9 e0[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D, P0, 0 }, { 0, 8, D3DDECLTYPE_DEC3N, D, D3DDECLUSAGE_NORMAL, 0 }, { 0, 12, D3DDECLTYPE_SHORT2N, D, T, 0 }, { 0, 16, D3DDECLTYPE_FLOAT16_2, D, T, 1 },
        { 1, 0, D3DDECLTYPE_SHORT4N, D, T, 2 }, { 1, 8, D3DDECLTYPE_SHORT4N, D, T, 3 }, { 1, 16, D3DDECLTYPE_SHORT4N, D, T, 4 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 e1[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D, P0, 0 }, { 0, 8, D3DDECLTYPE_SHORT4N, D, T, 0 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 e2[] = { { 0, 0, D3DDECLTYPE_FLOAT4, D, P0, 0 }, { 0, 16, D3DDECLTYPE_FLOAT4, D, T, 0 }, { 0, 32, D3DDECLTYPE_FLOAT4, D, T, 1 }, { 0, 48, D3DDECLTYPE_FLOAT4, D, T, 2 }, { 0, 64, D3DDECLTYPE_FLOAT4, D, T, 3 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 e3[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D, P0, 0 }, D3DDECL_END() }; const D3DVERTEXELEMENT9 e4[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D, P0, 0 }, { 0, 8, D3DDECLTYPE_DEC3N, D, D3DDECLUSAGE_NORMAL, 0 }, { 0, 16, D3DDECLTYPE_FLOAT16_2, D, T, 0 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e4, &hullDecl)); CHECK(dev->CreateVertexShader(g_fx_light_vs, &lightVS)); CHECK(dev->CreatePixelShader(g_fx_light_ps, &lightPS)); CHECK(dev->CreateVertexDeclaration(e0, &scrapDecl)); CHECK(dev->CreateVertexDeclaration(e1, &gritDecl)); CHECK(dev->CreateVertexDeclaration(e2, &cardDecl)); CHECK(dev->CreateVertexDeclaration(e3, &glowDecl));
    CHECK(dev->CreateVertexShader(g_fx_scrap_vs, &scrapVS)); CHECK(dev->CreateVertexShader(g_fx_grit_vs, &gritVS)); CHECK(dev->CreateVertexShader(g_fx_grit_hot_vs, &hotVS)); CHECK(dev->CreateVertexShader(g_fx_card_vs, &cardVS)); CHECK(dev->CreateVertexShader(g_fx_glow_vs, &glowVS));
    CHECK(dev->CreatePixelShader(g_fx_scrap_ps, &scrapPS)); CHECK(dev->CreatePixelShader(g_fx_grit_ps, &gritPS)); CHECK(dev->CreatePixelShader(g_fx_glow_ps, &glowPS));
    const DWORD* ps[LAYERS] = { g_fx_card_dust_ps, g_fx_card_dust_ps, g_fx_card_fire_ps, g_fx_card_jet_ps, g_fx_card_flash_ps, g_fx_card_streak_ps }; for (int i = 0; i < LAYERS; i++) CHECK(dev->CreatePixelShader(ps[i], &cardPS[i]));
}

// ---- events
static void blast(Kind kind, V3 p, float S, V3 axis, V3 drift, int ship)
{
    int k = 0; float old = -1; for (int i = 0; i < BOOMS; i++) { if (!boom[i].on) { k = i; break; } const float a = boom[i].t / boom[i].life; if (a > old) { old = a; k = i; } }
    Boom& b = boom[k]; b.on = true; b.kind = kind; b.p = p; b.v = drift; b.S = S; b.t = 0; b.ship = ship; b.seed = (UINT)(rnd() * 16777216.0f) + 1; b.J = norm(rv(1)); b.life = kind == BREAK ? 15.0f : 3.5f + rnd() * 1.5f; b.ecl = sunlight(p);
    const V3 any = rv(1); b.ax[2] = norm(axis); b.ax[0] = norm(cross(any, b.ax[2])); b.ax[1] = cross(b.ax[2], b.ax[0]);
    b.flash = 1; if (kind != BREAK && now - lastFlash < 1.3f) b.flash = .35f; else lastFlash = now;             // full flashes stay apart: nothing strobes
}
static bool hullSpot(int i, const Cam& c, V3& p, V3& n)                                                         // a point on the side of the ship that we can see
{
    const ShipState& s = ships::ship(i); const int m = s.mesh == 3;
    for (int k = 0; k < 12; k++)
    {
        const int q = (int)(rnd() * POINTS) & (POINTS - 1); const V3 a = hullPoint[m][q], b = hullNormal[m][q]; const float* o = s.m;
        p = add(s.pos, mul(v3(o[0] * a.x + o[1] * a.y + o[2] * a.z, o[3] * a.x + o[4] * a.y + o[5] * a.z, o[6] * a.x + o[7] * a.y + o[8] * a.z), s.s)); n = v3(o[0] * b.x + o[1] * b.y + o[2] * b.z, o[3] * b.x + o[4] * b.y + o[5] * b.z, o[6] * b.x + o[7] * b.y + o[8] * b.z);
        const float d = dot(n, norm(sub(c.pos, p))); if (d > .05f && d < .85f) return true;
    }
    return false;
}
static int pick(float minSize)
{
    int list[32], n = 0; for (UINT i = 0; i < ships::count() && i < 32; i++) { const ShipState& s = ships::ship(i); if ((int)s.world == world && whole(s) && (int)i != ships::breakup().ship && s.s > minSize) list[n++] = i; }
    return n ? list[(int)(rnd() * n) % n] : -1;
}
static void fire(V3 o, V3 e, float v, bool hit, V3 n, int ship, float wait)
{
    for (int i = 0; i < SHOTS; i++) if (!shot[i].on) { Shot& s = shot[i]; s.on = true; s.o = o; s.d = sub(e, o); s.len = len(s.d); s.t = -wait; s.speed = v; s.hit = hit; s.n = n; s.ship = ship; s.bright = .5f + rnd(); return; }
}
static bool killShip(int i) { const V3 v = rv(.05f * unit()); ships::breakShip(i, norm(rv(1)), v); if (ships::breakup().ship != i) return false; drift = v; seen = 0; return true; }
static void strike(const Cam& c) { const Planet& P = kPlanets[world]; const V3 n = norm(add(norm(sub(c.pos, P.C)), add(mul(c.r, (rnd() - .5f) * 1.1f), mul(c.u, (rnd() - .3f) * .9f)))); blast(GROUND, add(P.C, mul(n, P.R * 1.004f)), P.R * .075f, n, v3(0, 0, 0), -1); }

static void breakUp()                                                                                           // ships.h moves the hull; this throws three hits, the blow that parts it, and two late ones
{
    const Breakup& B = ships::breakup(); if (B.ship < 0) { seen = -1; return; } const ShipState& s = ships::ship(B.ship); if (seen < 0 || (int)s.world != world) return;
    const float was = seen, d = seen = B.t, size = d > 1.5f ? B.half[0].s : s.s; if (size <= 0) return;
    static const struct { float t, z, k; } hits[6] = { { .02f, .30f, .30f }, { .52f, -.12f, .36f }, { 1.18f, .06f, .42f }, { 1.5f, .02f, 1 }, { 2.35f, -.42f, .34f }, { 3.9f, .46f, .30f } };
    for (int k = 0; k < 6; k++) if (was < hits[k].t && d >= hits[k].t)
    {
        const ShipState& h = k > 3 ? B.half[hits[k].z < 0] : s; const V3 f = axisOf(h.m, 2), at = add(h.pos, mul(f, hits[k].z * size)); if (k == 3) { blast(BREAK, at, size, f, drift, B.ship); continue; }
        const V3 side = norm(add(cross(f, norm(rv(1))), mul(axisOf(h.m, k & 1), .6f))); blast(HIT, add(at, mul(side, size * .115f)), size * hits[k].k, side, k > 3 ? drift : v3(0, 0, 0), B.ship);
    }
}
static void reset() { for (int i = 0; i < BOOMS; i++) boom[i].on = false; for (int i = 0; i < SHOTS; i++) shot[i].on = false; seen = -1; tShot = 0; tHit = .4f; tBreak = .6f; tStrike = 6; }

static void battle(const Frame& f, float dt, bool quiet)
{
    const float r = unit(), heat = 1.35f; now += dt;
    if (!quiet)
    {
        tShot -= dt * heat; tHit -= dt * heat; if (ships::breakup().ship < 0 || (int)ships::ship(ships::breakup().ship).world != world) tBreak -= dt; tStrike -= dt; int s;
        if (tStrike < 0) { strike(f.cam); tStrike = 5 + rnd() * 5; }
        if (tShot < 0 && (s = pick(0)) >= 0)                                                                    // a burst of tracer from one ship at another, or at the ground
        {
            const V3 from = ships::ship(s).pos, o = add(from, rv(.8f * ships::ship(s).s)); const Planet& P = kPlanets[world]; const bool down = rnd() < .45f; const int t = pick(0); V3 e, n;
            bool land = false; int target = -1; if (!down && t != s && t >= 0) { target = t; if (!hullSpot(t, f.cam, e, n)) e = ships::ship(t).pos, n = norm(sub(o, e)); } else { n = norm(add(norm(sub(from, P.C)), rv(.55f))); e = add(P.C, mul(n, P.R * 1.004f)); land = true; }
            const int k = 3 + (int)(rnd() * 6); const float v = r * (1.6f + rnd() * .3f), L = len(sub(e, o)); float gap = 0; for (int i = 0; i < k; i++) { fire(o, i || land ? add(e, rv(L * .03f)) : e, v, i == 0, n, target, gap); gap += .05f + rnd() * .09f; }
            tShot = .16f + rnd() * .8f;
        }
        if (tHit < 0) { V3 p, n; if ((s = pick(0)) >= 0 && hullSpot(s, f.cam, p, n)) blast(HIT, p, r * (.050f + rnd() * .055f), n, v3(0, 0, 0), s); tHit = .7f + rnd() * 1.7f; }
        if (tBreak < 0) { if ((s = pick(.15f * r)) < 0) s = pick(0); tBreak = s >= 0 && killShip(s) ? 1 + rnd() * 2 : .5f; }                    // ships.h plays one at a time, about 22 s each: go again soon after
    }
    breakUp();
    for (int i = 0; i < SHOTS; i++) if (shot[i].on) { Shot& s = shot[i]; s.t += dt; if (s.t * s.speed >= s.len) { s.on = false; const V3 e = add(s.o, s.d); if (s.hit) blast(s.ship < 0 ? GROUND : HIT, e, r * (.030f + rnd() * .040f), s.n, v3(0, 0, 0), s.ship); } }
    for (int i = 0; i < BOOMS; i++) if (boom[i].on && (boom[i].t += dt) >= boom[i].life) boom[i].on = false;
}

// ---- cards
static const Frame* F_; static V3 view;                                                                         // set for the length of update()
static Card* card(Layer l, V3 p, V3 x, V3 y, float frame, float seed, float r, float g, float b, float a, float w)
{
    if (cardN[l] >= CARDS) return NULL; Card& c = pool[l][cardN[l]++]; const V3 q = sub(p, F_->cam.pos), z = norm(cross(x, y)), nx = norm(x), ny = norm(y), s = F_->sun;
    c.p[0] = q.x; c.p[1] = q.y; c.p[2] = q.z; c.p[3] = frame; c.x[0] = x.x; c.x[1] = x.y; c.x[2] = x.z; c.x[3] = seed; c.y[0] = y.x; c.y[1] = y.y; c.y[2] = y.z; c.y[3] = 0; c.c[0] = r; c.c[1] = g; c.c[2] = b; c.c[3] = a;
    c.l[0] = dot(nx, s); c.l[1] = dot(ny, s); c.l[2] = dot(z, s); c.l[3] = w; return &c;
}
// Axes of a card facing us, its y along the given direction as seen from here. slant: 1 side on, 0 end on
static void facing(V3 p, V3 dir, V3& x, V3& y, float& slant) { view = norm(sub(F_->cam.pos, p)); y = sub(dir, mul(view, dot(dir, view))); slant = len(y); y = slant > .02f ? mul(y, 1 / slant) : F_->cam.u; x = cross(y, view); }
static float shine(float t) { return t < .05f ? 1.0f : expf(-(t - .05f) * 26); }                                // the flash: three frames, then gone

static void lick(V3 p, V3 dir, float size, float t, float life, float strength, float ecl)                      // one tongue of burning gas
{
    if (t <= 0 || t >= life) return; V3 x, y; float sl; facing(p, dir, x, y, sl); const float h = size * (.45f + .55f * sl);
    card(L_FIRE, add(add(p, mul(y, h * .80f)), mul(view, size * .25f)), mul(x, size), mul(y, h), t / life * 63, 0, .10f * ecl, .088f * ecl, .078f * ecl, strength, 1);
}
static void jet(V3 p, V3 dir, float L, float t, float life, float strength, float ecl, float seed)              // gas escaping through a hole until the tank is empty
{
    if (t <= 0 || t >= life) return; V3 x, y; float sl; facing(p, dir, x, y, sl); const float a = strength * smooth(0, .12f, t) * (1 - smooth(life * .35f, life, t)), l = L * (.35f + .65f * sl) * (.75f + .25f * smooth(0, .4f, t));
    Card* c = card(L_JET, add(p, mul(y, l)), mul(x, l * .85f), mul(y, l), 0, 0, .50f * ecl, .50f * ecl, .50f * ecl, a, 0); if (c) { c->l[0] = fmodf(t * 1.9f, 64); c->l[1] = seed; }
}
static void dress(const Boom& b)
{
    const float t = b.t, S = b.S; const V3 o = add(b.p, mul(b.v, t)); V3 x, y; float sl; const UINT h = b.seed; const Cam& c = F_->cam;
    const float fr = min(15.0f, 15 * powf(t / (b.kind == BREAK ? 5.0f : 2.6f), .74f));
    if (b.kind == BREAK)
    {
        facing(o, b.ax[2], x, y, sl);                                                                          // the sheet's x runs along the hull
        const float R = S * (.21f + .21f * t), fade = 1 / (1 + t * t * .32f), heat = 6 * expf(-t * 5) + .5f * expf(-t * 1.8f); if (t < 5.5f) for (int i = 0; i < 2; i++)
        {
            const float g = i ? .72f : 1.0f, a = i ? 2.4f : 0.0f; const V3 X = add(mul(y, cosf(a)), mul(x, sinf(a))), Y = add(mul(x, -cosf(a)), mul(y, sinf(a)));
            card(L_DUST0, add(add(o, mul(view, i ? R * .32f : -R * .15f)), mul(add(mul(x, hash(h, 3 + i) - .5f), mul(y, hash(h, 5 + i) - .5f)), S * .14f)), mul(X, R * g * .92f), mul(Y, R * g), fr, 0, .50f * b.ecl, .475f * b.ecl, .445f * b.ecl, (i ? 1.0f : 1.6f) * fade * (1 - smooth(3.0f, 5.5f, t)), heat);
        }
        for (int i = 0; i < 11; i++)                                                                           // fire sits inside the wound and starves
        {
            const float a = hash(h, 20 + i) * 6.2831853f, start = i < 5 ? .012f * i : .85f * hash(h, 40 + i), z = (hash(h, 60 + i) - .5f) * .16f; const V3 d = add(mul(b.ax[0], cosf(a)), mul(b.ax[1], sinf(a)));
            lick(add(o, add(mul(d, S * .07f), mul(b.ax[2], S * (z + (z > 0 ? .05f : -.05f) * t)))), add(d, mul(b.ax[2], z * 5)), S * (.09f + .13f * hash(h, 80 + i)), t - start, .50f + .42f * hash(h, 100 + i), .55f + .6f * hash(h, 120 + i), b.ecl);
        }
        const Breakup& w = ships::breakup(); if (w.ship == b.ship && w.half[0].s > 0) for (int i = 0; i < 6; i++)  // gas and the odd flame out of the open ends, carried by the halves
        {
            const int q = i & 1; const float* m = w.half[q].m; const V3 f = axisOf(m, 2), out = mul(f, q ? 1.0f : -1.0f), p = add(w.half[q].pos, add(mul(f, S * (.02f + (q ? .01f : -.01f))), add(mul(axisOf(m, 0), S * .17f * (hash(h, 140 + i) - .5f)), mul(axisOf(m, 1), S * .14f * (hash(h, 150 + i) - .5f)))));
            const V3 d = norm(add(out, mul(hv(h, 160 + i * 3), 1.5f))); jet(p, d, S * (.24f + .26f * hash(h, 190 + i)), t - .10f - .5f * hash(h, 200 + i), 2.2f + 4 * hash(h, 210 + i), .9f, b.ecl, hash(h, 220 + i));
            lick(p, d, S * .10f, t - .9f - 2.2f * hash(h, 230 + i), .55f, .75f, b.ecl);
        }
    }
    else
    {
        const bool gr = b.kind == GROUND; const V3 n = b.ax[2]; facing(o, n, x, y, sl); const float R = S * (.30f + (gr ? .55f : .95f) * t), hgt = R * (.45f + .55f * sl);
        const float last = gr ? 3.2f : 2.2f; if (t < last) card(L_DUST1, add(add(o, mul(y, hgt * .84f)), mul(view, R * .22f)), mul(x, R * (hash(h, 2) < .5f ? -1.0f : 1.0f)), mul(y, hgt), fr, 0, .50f * b.ecl, .475f * b.ecl, .445f * b.ecl, 1.1f / (1 + t * t * 2.2f) * (1 - smooth(last * .4f, last, t)), 5 * expf(-t * 7));
        const int m = gr ? 1 : 3; for (int i = 0; i < m; i++) lick(add(o, mul(add(mul(b.ax[0], hash(h, 9 + i) - .5f), mul(b.ax[1], hash(h, 13 + i) - .5f)), S * .16f)), add(n, mul(hv(h, 20 + i * 3), .9f)), S * (.24f + .20f * hash(h, 30 + i)), t - .07f * i * hash(h, 33 + i), .34f + .34f * hash(h, 36 + i), .75f, b.ecl);
        if (!gr && hash(h, 50) < .6f) jet(o, add(n, mul(hv(h, 51), .8f)), S * (.45f + .5f * hash(h, 54)), t - .12f, 1.4f + 2.4f * hash(h, 55), .85f, b.ecl, hash(h, 56));
    }
    const float I = shine(t); if (t < .16f)
    {
        facing(o, b.ax[2], x, y, sl); const float big = b.kind == BREAK ? .36f : .30f, R = S * big * (.8f + 3 * t), q = 34 * b.flash * I; const V3 off = b.kind == BREAK ? v3(0, 0, 0) : mul(b.ax[2], R * .35f);
        card(L_FLASH, add(add(o, off), mul(view, S * .16f)), mul(y, R), mul(x, -R), 1 + hash(h, 70) * 4, 0, q, q * .86f, q * .68f, 1.3f, 0);
    }
    const float glow = I * b.flash + (b.kind == BREAK ? .030f * expf(-t * 1.6f) : .02f * expf(-t * 5)), pw = glow * S * S;   // light it throws: white at first, then the colour of the fire
    const float mixw = sat(I * 1.5f); if (pw * 20 > light.col[0])
    { flashOn = I > .02f || (b.kind == BREAK && t < .8f); light.pos = add(o, b.kind == BREAK ? mul(norm(sub(c.pos, o)), S * .10f) : mul(b.ax[2], S * .16f)); light.col[0] = pw * 20; light.col[1] = pw * 20 * lerp(.42f, .84f, mixw); light.col[2] = pw * 20 * lerp(.13f, .64f, mixw); light.r2 = S * S * .07f; }
}

static void update(const Frame& f)
{
    F_ = &f; if (f.world != world) { world = f.world; reset(); }
    if (flying && !f.dir->fl.on) { tBreak = min(tBreak, .25f); tStrike = 3.5f; } flying = f.dir->fl.on;         // a ship dies as we arrive
#ifdef TEST_FX_AGE
#ifndef TEST_FX_KIND
#define TEST_FX_KIND 1
#endif
    { static bool done; if (!done) { done = true; rng = 77; float left = TEST_FX_AGE; int big = -1; for (UINT i = 0; i < ships::count(); i++) if ((int)ships::ship(i).world == world && whole(ships::ship(i)) && (big < 0 || ships::ship(i).s > ships::ship(big).s)) big = i;
        if (TEST_FX_KIND == 1) { killShip(big); left += 1.5f; } else if (TEST_FX_KIND == 0) { V3 p, n; hullSpot(big, f.cam, p, n); blast(HIT, p, unit() * .085f, n, v3(0, 0, 0), big); } else strike(f.cam);
        for (; left > 0; left -= 1.0f / 120) { if (TEST_FX_KIND == 1) ships::breakStep(min(left, 1.0f / 120)); battle(f, min(left, 1.0f / 120), true); } } else if (TEST_FX_KIND == 1) { ships::brk.t = 1.5f + TEST_FX_AGE; seen = ships::brk.t; } battle(f, 0, true); }
#else
    battle(f, f.dt, flying);
#endif
    for (int i = 0; i < LAYERS; i++) cardN[i] = 0; memset(&light, 0, sizeof light); light.r2 = 1; flashOn = false;
    for (int i = 0; i < BOOMS; i++) if (boom[i].on) dress(boom[i]);
    for (int i = 0; i < SHOTS; i++) if (shot[i].on && shot[i].t > 0)                                             // tracer: a short streak, never a beam
    {
        const Shot& s = shot[i]; const float r = unit(), L = .025f * r, u = s.t * s.speed; const V3 d = mul(s.d, 1 / s.len), p = add(s.o, mul(d, u)), to = sub(p, f.cam.pos); const float z = max(.05f, dot(to, f.cam.f)), px = f.cam.th / 360 * z;
        const V3 side = norm(cross(d, norm(to))); const float w = max(.0010f * r, .8f * px), q = 6 * s.bright * min(1.0f, .0010f * r / (.8f * px) + .35f); card(L_STREAK, sub(p, mul(d, min(u, L) * .5f)), mul(d, min(u, L) * .5f + px), mul(side, w), 0, 0, q, q * .70f, q * .42f, 0, 0);
    }
    UINT n = 0; Card* out = cards.lock(); for (int l = 0; l < LAYERS; l++) { cardFirst[l] = n; if (cardN[l] > CARDS - n) cardN[l] = CARDS - n; if (cardN[l]) XMemCpyStreaming_WriteCombined(out + n, pool[l], cardN[l] * sizeof(Card)); n += cardN[l]; } cards.unlock();
}

// ---- drawing
static void sampler(DWORD i, D3DBaseTexture* t, DWORD addr) { dev->SetTexture(i, t); dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, addr); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, addr); }
static bool constants(const Frame& f, const Boom& b, float w5, float w6, float w7)                              // c4..c12 for scrap and grit; false when it is behind us
{
    const V3 o = sub(add(b.p, mul(b.v, b.t)), f.cam.pos), l = sub(light.pos, f.cam.pos); if (dot(o, f.cam.f) < -b.S * (.3f + 2 * b.t)) return false; const V3 *a = b.ax, s = f.sun;
    const float c[36] = { o.x, o.y, o.z, b.S, a[0].x, a[1].x, a[2].x, w5, a[0].y, a[1].y, a[2].y, w6, a[0].z, a[1].z, a[2].z, w7, b.J.x, b.J.y, b.J.z, b.ecl, s.x, s.y, s.z, 0,
        l.x, l.y, l.z, light.r2, light.col[0], light.col[1], light.col[2], hash(b.seed, 1), b.v.x, b.v.y, b.v.z, f.cam.th };
    dev->SetVertexShaderConstantF(4, c, 9); return true;
}
static void draw(const Frame& f)
{
    dev->SetVertexDeclaration(scrapDecl); dev->SetVertexShader(scrapVS); dev->SetPixelShader(scrapPS); dev->SetIndices(shapeIB); dev->SetPixelShaderConstantF(4, assets.sh[world], 3);
    sampler(0, assets.albedo, D3DTADDRESS_WRAP); sampler(1, assets.gloss, D3DTADDRESS_WRAP);
    for (int i = 0; i < BOOMS; i++) if (boom[i].on && boom[i].kind != GROUND)
    {
        const Boom& b = boom[i]; const int k = b.kind == HIT; const float left = sat((b.life - b.t) / 2.5f); if (!constants(f, b, b.t, left, 0)) continue;
        for (int j = 0; j < SHAPES; j++)
        {
            const Shape& s = shape[j]; UINT n = s.n[k]; if (!n) continue; UINT part = k ? n : n * 7 / 10; const UINT all = j >= BIG_SHAPES && b.t > 7 ? n * 7 / 10 : n;                                       // slow copies come first. The fast ones get a draw of their own, so the tiler can skip the slow ones where they are not
            const V3 *a = b.ax, sn = f.sun; const float c[4] = { a[0].z, a[1].z, a[2].z, 1.0f / s.verts }, d[4] = { sn.x, sn.y, sn.z, (float)s.verts }; dev->SetVertexShaderConstantF(7, c, 1); dev->SetVertexShaderConstantF(9, d, 1);
            dev->SetStreamSource(0, shapeVB, s.firstVertex * 20, 20);
            for (UINT q = 0; q < all; ) { const UINT stop = q < part ? min(part, all) : all, m = min(s.copies, stop - q); dev->SetStreamSource(1, instVB, (s.first[k] + q) * 24, 24); dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, s.verts * m, s.firstIndex, s.indices / 3 * m); q += m; }
        }
    }
}
static void layer(Layer l, D3DTexture* a, D3DTexture* b, float cells)
{
    if (!cardN[l]) return; const float g[4] = { cells, 1 / cells, cells * cells - 1, 0 }; dev->SetVertexShaderConstantF(4, g, 1); dev->SetPixelShader(cardPS[l]);
    if (a) sampler(0, a, l == L_JET ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP); if (b) sampler(1, b, D3DTADDRESS_CLAMP); 
    dev->SetStreamSource(0, cards.vb[cards.cur], cardFirst[l] * sizeof(Card), sizeof(Card)); dev->DrawPrimitive(D3DPT_QUADLIST, 0, cardN[l]);
}
static void hull(const Frame& f, const ShipState& s)
{
    const Mesh& m = assets.mesh[s.mesh]; const V3 o = sub(s.pos, f.cam.pos); const float k = s.s, *a = s.m; const float c[16] = { a[0] * k, a[1] * k, a[2] * k, o.x, a[3] * k, a[4] * k, a[5] * k, o.y, a[6] * k, a[7] * k, a[8] * k, o.z, .02f, 0, 0, 0 };
    dev->SetVertexShaderConstantF(4, c, 4); dev->SetStreamSource(0, assets.vb, m.firstVertex * 20, 20); dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, m.vertices, m.firstIndex, m.indices / 3);
}
static bool reached(const ShipState& s) { return s.s > 0 && (int)s.world == world && len(sub(s.pos, light.pos)) < s.s * 1.3f; }
static void glow(const Frame& f)                                                                                // light added over hulls that ships.h has already drawn
{
    const Breakup& B = ships::breakup(); const bool torn = B.ship >= 0 && B.half[0].s > 0 && (int)B.half[0].world == world; dev->SetIndices(assets.ib);
    if (torn && B.t < 9)
    {
        dev->SetVertexDeclaration(glowDecl); dev->SetVertexShader(glowVS); dev->SetPixelShader(glowPS); sampler(0, tex[5], D3DTADDRESS_WRAP);
        const float p[4] = { B.t - 1.5f, 1.08f, 0, 0 }; dev->SetPixelShaderConstantF(2, p, 1); for (int q = 0; q < 2; q++) hull(f, B.half[q]);
    }
    if (flashOn)
    {
        const V3 l = sub(light.pos, f.cam.pos); const float p[8] = { l.x, l.y, l.z, light.r2, light.col[0] * .45f, light.col[1] * .45f, light.col[2] * .45f, 0 }; dev->SetPixelShaderConstantF(2, p, 2);
        dev->SetVertexDeclaration(hullDecl); dev->SetVertexShader(lightVS); dev->SetPixelShader(lightPS); sampler(0, assets.albedo, D3DTADDRESS_WRAP);
        if (torn) for (int q = 0; q < 2; q++) if (reached(B.half[q])) hull(f, B.half[q]);
        for (UINT i = 0; i < ships::count(); i++) if (reached(ships::ship(i))) hull(f, ships::ship(i));
    }
}
static void specks(const Frame& f, bool hot)
{
    dev->SetVertexDeclaration(gritDecl); dev->SetVertexShader(hot ? hotVS : gritVS); dev->SetPixelShader(gritPS);
    for (int i = 0; i < BOOMS; i++) if (boom[i].on)
    {
        const Boom& b = boom[i]; if (hot && b.t > 8) continue; const float left = sat((b.life - b.t) / 2.5f); if (!constants(f, b, b.t, left, min(b.t, 1.0f / 48))) continue;
        const float c[4] = { kSunColor[0], kSunColor[1], kSunColor[2], b.kind == BREAK ? 1.0f : 2.4f }; dev->SetVertexShaderConstantF(13, c, 1);
        const int k = (b.kind == BREAK ? 0 : 2) + hot; const UINT n = grit[k], part = k ? n : n * 7 / 10; dev->SetStreamSource(0, gritVB, gritFirst[k] * 16, 16); dev->DrawPrimitive(D3DPT_QUADLIST, 0, part);
        if (part < n && b.t < 7) { dev->SetStreamSource(0, gritVB, (gritFirst[k] + part) * 16, 16); dev->DrawPrimitive(D3DPT_QUADLIST, 0, n - part); }
    }
}
static void blend(const Frame& f)
{
    const float* sh = assets.sh[world]; const float amb[4] = { max(0.0f, sh[3]) * .4f, max(0.0f, sh[7]) * .4f, max(0.0f, sh[11]) * .4f, 0 };
    glow(f); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetPixelShaderConstantF(2, amb, 1);
#define CARD_STATE dev->SetVertexDeclaration(cardDecl); dev->SetVertexShader(cardVS)
    CARD_STATE; layer(L_JET, tex[5], NULL, 1); layer(L_DUST0, tex[0], tex[1], 4); layer(L_DUST1, tex[2], tex[3], 4);
    specks(f, false);
    CARD_STATE; layer(L_FIRE, tex[4], NULL, 8);
    specks(f, true);
    CARD_STATE; layer(L_FLASH, tex[0], NULL, 4); layer(L_STREAK, NULL, NULL, 1);
}
}
