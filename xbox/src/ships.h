// Warships: baked hulls, one sun shadow map for the hero of the current world, planetshine, hot nozzles, fighters, and the hull side of a breakup.
#pragma once
#include "surface_vs.h"
#include "surface_shadow_vs.h"
#include "surface_jet_vs.h"
#include "surface_ps.h"
#include "surface_lit_ps.h"
#include "surface_lit_shadow_ps.h"
#include "surface_burnt_ps.h"
#include "surface_burnt_shadow_ps.h"
#include "ship_depth_vs.h"
#include "ship_glow_vs.h"
#include "ship_glow_jet_vs.h"
#include "ship_glow_ps.h"
#include "collide.h"
struct ShipState { V3 pos; float m[9]; float s; UINT world, mesh; };                    // m rows, columns are right, up, bow. s = 0 means not there now
struct Breakup { int ship; float t; ShipState half[2]; };                               // ship -1 when nothing is breaking; half 0 bow, 1 stern; they appear at t 1.5, drift out over the top edge and are gone LEAVE_S later; the replacement comes after a pause
namespace ships
{
enum { SHADOW_W = 1024, SHADOW_H = 512, MAX_SHIPS = 32, JETS = 9 };
struct Jet { float world; V3 c, A, F, ph; float s; };                                   // Lissajous flight, straight from the prototype
struct Drawn { ShipState s; bool lit, shadow; float power, z; };
struct JetVertex { DWORD d[5]; short id, pad; };
struct GlowVertex { float x, y, z, id, u, v, kind, r; };

static D3DVertexDeclaration *shipDecl, *jetDecl, *glowDecl, *depthDecl; static D3DVertexShader *surfVS, *surfShadowVS, *surfJetVS, *depthVS, *glowVS, *glowJetVS;
static D3DPixelShader *plainPS, *litPS, *litShadowPS, *burntPS, *burntShadowPS, *glowPS;
static D3DTexture *detailTex, *maskTex, *shadowTex; static D3DSurface* shadowRT;
static D3DVertexBuffer *jetVB, *glowVB; static UINT jetVerts, glowFirst[4], glowCount[4];
static ShipState st[MAX_SHIPS]; static float power[MAX_SHIPS]; static UINT ships_; static Jet* jets; static UINT jetCount;
static Breakup brk; static V3 brkAxis, brkDrift; static Exit brkExit; static float brkWait; static Pilot pilot[JETS]; static int pilotWorld = -1;
static Balls rocks;                                                                      // filled by debris.h: what the fighters fly round
 static unsigned rngState = 77;
static Drawn list[MAX_SHIPS + 2]; static UINT drawn; static float jetM[JETS * 12]; static UINT jetsOn;
static float lightClip[12], lightUV[12], normalOffset; static int hero; static bool shadowDirty;

static const ShipState& ship(UINT i) { return st[i]; }
static UINT count() { return ships_; }
static const Breakup& breakup() { return brk; }
static float rnd() { rngState = rngState * 1664525u + 1013904223u; return (rngState >> 8) * (1.0f / 16777216.0f); }
// Every hull of a world that is there right now, except one.
static int hulls(int world, Hull* o, int except = -1)
{
    int n = 0; for (UINT i = 0; i < ships_; i++) if ((int)i != except && (int)st[i].world == world && st[i].s > 0) o[n++] = hullOf(st[i].pos, st[i].m, st[i].s, st[i].mesh);
    if (brk.ship >= 0 && brk.ship != except && (int)assets.ship[brk.ship].world == world) for (int q = 0; q < 2; q++) if (brk.half[q].s > 0 && n < MAX_SHIPS) o[n++] = hullOf(brk.half[q].pos, brk.half[q].m, brk.half[q].s, brk.half[q].mesh); return n;
}
// Tears a whole ship in two. Call from update(). Ignored for wrecks and while another ship is breaking. axis: unit vector the halves tumble about, drift: world units per second.
static void breakShip(UINT i, V3 axis, V3 drift) { if (i >= ships_ || assets.ship[i].mesh % 3) return;
    if (brk.ship >= 0)                                                                  // one at a time, but a new world does not wait for the old one
    {
        const Ship& h = assets.ship[brk.ship]; if (h.world == assets.ship[i].world) return;
        st[brk.ship].pos = h.pos; st[brk.ship].s = h.s; power[brk.ship] = h.lit; brk.half[0].s = brk.half[1].s = 0;
    }
    brk.ship = (int)i; brk.t = 0; brkAxis = axis; brkDrift = drift; brkWait = 4 + 5 * rnd();
    const Ship& h = assets.ship[i]; Hull o[MAX_SHIPS]; const int n = hulls(h.world, o, (int)i); brkExit = planExit(h.pos, h.m, h.s, h.mesh, drift, h.world, o, n);
}

static void spin(V3 a, float ang, const float* m, float* o)                             // rotation about a, applied after m
{
    const float c = cosf(ang), s = sinf(ang), t = 1 - c;
    const float r[9] = { t * a.x * a.x + c, t * a.x * a.y - s * a.z, t * a.x * a.z + s * a.y, t * a.x * a.y + s * a.z, t * a.y * a.y + c, t * a.y * a.z - s * a.x, t * a.x * a.z - s * a.y, t * a.y * a.z + s * a.x, t * a.z * a.z + c };
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o[i * 3 + j] = r[i * 3] * m[j] + r[i * 3 + 1] * m[3 + j] + r[i * 3 + 2] * m[6 + j];
}
static V3 col(const float* m, int i) { return v3(m[i], m[3 + i], m[6 + i]); }
static void rows(const float* m, float s, V3 o, float* w) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) w[i * 4 + j] = m[i * 3 + j] * s; w[3] = o.x; w[7] = o.y; w[11] = o.z; }

// ---- engines, positions from tools/hulls.mjs: x, y, radius
static const float ENG[3][5][3] = { { { -.058f, .035f, .036f }, { .058f, .035f, .036f }, { 0, -.035f, .040f } },
    { { -.09f, .03f, .040f }, { 0, .03f, .040f }, { .09f, .03f, .040f }, { -.05f, -.045f, .028f }, { .05f, -.045f, .028f } }, { { -.075f, 0, .044f }, { .075f, 0, .044f }, { 0, .012f, .026f } } };
static const UINT ENGN[3] = { 3, 5, 3 };
static void put(GlowVertex*& v, float x, float y, float z, float id, float a, float b, float kind, float r) { const GlowVertex g = { x, y, z, id, a, b, kind, r }; *v++ = g; }
static void halo(GlowVertex*& v, float x, float y, float z, float id, float r) { static const float q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } }; for (int i = 0; i < 6; i++) put(v, x, y, z, id, q[i][0], q[i][1], 0, r); }
static void buildGlow()
{
    enum { N = 16 }; UINT total = JETS * 12; for (int c = 0; c < 3; c++) total += ENGN[c] * (6 + N * 9);
    CHECK(dev->CreateVertexBuffer(total * sizeof(GlowVertex), 0, 0, 0, &glowVB, NULL)); GlowVertex *v, *v0; CHECK(glowVB->Lock(0, 0, (void**)&v, 0)); v0 = v;
    for (int c = 0; c < 3; c++)
    {
        glowFirst[c] = (UINT)(v - v0);
        for (UINT e = 0; e < ENGN[c]; e++)
        {
            const float x = ENG[c][e][0], y = ENG[c][e][1], R = ENG[c][e][2]; halo(v, x, y, -1.10f, 0, R * 3.3f);
            for (int i = 0; i < N; i++)
            {
                const float a = i * XM_2PI / N, b = (i + 1) * XM_2PI / N, ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b), r0 = R * .54f, r1 = R * .76f, z0 = -1.0045f, z1 = -1.030f;
                put(v, x, y, z0, 0, 0, 0, 1, 0); put(v, x + ca * r0, y + sa * r0, z0, 0, ca, sa, 1, 0); put(v, x + cb * r0, y + sb * r0, z0, 0, cb, sb, 1, 0);
                // wall: corner length 0 at the throat, 1 at the lip
                put(v, x + ca * r0, y + sa * r0, z0, 0, 0, 0, 2, 0); put(v, x + ca * r1, y + sa * r1, z1, 0, 1, 0, 2, 0); put(v, x + cb * r1, y + sb * r1, z1, 0, 1, 0, 2, 0);
                put(v, x + ca * r0, y + sa * r0, z0, 0, 0, 0, 2, 0); put(v, x + cb * r1, y + sb * r1, z1, 0, 1, 0, 2, 0); put(v, x + cb * r0, y + sb * r0, z0, 0, 0, 0, 2, 0);
            }
        }
        glowCount[c] = (UINT)(v - v0) - glowFirst[c];
    }
    glowFirst[3] = (UINT)(v - v0); for (int j = 0; j < JETS; j++) for (int s = -1; s < 2; s += 2) halo(v, s * .26f, .02f, -.92f, (float)(j * 3), .25f); glowCount[3] = (UINT)(v - v0) - glowFirst[3];
    glowVB->Unlock();
}

static void load()
{
    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0 },
        { 0, 12, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TANGENT, 0 }, { 0, 16, D3DDECLTYPE_FLOAT16_2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 j[] = { e[0], e[1], e[2], e[3], { 0, 20, D3DDECLTYPE_SHORT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 g[] = { { 0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 16, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 z[] = { e[0], D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &shipDecl)); CHECK(dev->CreateVertexDeclaration(j, &jetDecl)); CHECK(dev->CreateVertexDeclaration(g, &glowDecl)); CHECK(dev->CreateVertexDeclaration(z, &depthDecl));
    CHECK(dev->CreateVertexShader(g_surface_vs, &surfVS)); CHECK(dev->CreateVertexShader(g_surface_shadow_vs, &surfShadowVS)); CHECK(dev->CreateVertexShader(g_surface_jet_vs, &surfJetVS));
    CHECK(dev->CreateVertexShader(g_ship_depth_vs, &depthVS)); CHECK(dev->CreateVertexShader(g_ship_glow_vs, &glowVS)); CHECK(dev->CreateVertexShader(g_ship_glow_jet_vs, &glowJetVS));
    CHECK(dev->CreatePixelShader(g_surface_ps, &plainPS)); CHECK(dev->CreatePixelShader(g_surface_lit_ps, &litPS)); CHECK(dev->CreatePixelShader(g_surface_lit_shadow_ps, &litShadowPS));
    CHECK(dev->CreatePixelShader(g_surface_burnt_ps, &burntPS)); CHECK(dev->CreatePixelShader(g_surface_burnt_shadow_ps, &burntShadowPS)); CHECK(dev->CreatePixelShader(g_ship_glow_ps, &glowPS));

    DWORD size; BYTE* file = readFile("game:\\media\\ship_detail.bin", size); { const BYTE* p = file; detailTex = loadTexture(p, assets); maskTex = loadTexture(p, assets); } XPhysicalFree(file);
    file = readFile("game:\\media\\ship_jets.bin", size); jetCount = ((DWORD*)file)[0]; jetVerts = ((DWORD*)file)[1];
    if (sizeof(Jet) != 56 || 8 + jetCount * 56 + jetVerts * 20 != size) die("ship_jets.bin layout");
    jets = new Jet[jetCount]; memcpy(jets, file + 8, jetCount * sizeof(Jet));
    {   // constant instancing: the fighter nine times over, each copy carrying the index of its matrix
        JetVertex* v; const DWORD* src = (const DWORD*)(file + 8 + jetCount * 56);
        CHECK(dev->CreateVertexBuffer(JETS * jetVerts * sizeof(JetVertex), 0, 0, 0, &jetVB, NULL)); CHECK(jetVB->Lock(0, 0, (void**)&v, 0));
        for (int n = 0; n < JETS; n++) for (UINT i = 0; i < jetVerts; i++) { const DWORD* d = src + i * 5; const JetVertex q = { { d[0], d[1], d[2], d[3], d[4] }, (short)(n * 3), 0 }; *v++ = q; }
        jetVB->Unlock(); assets.bytes += JETS * jetVerts * sizeof(JetVertex);
    }
    XPhysicalFree(file); buildGlow();

    // The shadow map borrows the start of EDRAM before the scene does: nothing there is alive between frames.
    D3DSURFACE_PARAMETERS sp; ZeroMemory(&sp, sizeof sp);
    if (XGSurfaceSize(SHADOW_W, SHADOW_H, D3DFMT_D24S8, D3DMULTISAMPLE_NONE) > GPU_EDRAM_TILES) die("shadow map does not fit EDRAM");
    CHECK(dev->CreateDepthStencilSurface(SHADOW_W, SHADOW_H, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &shadowRT, &sp));
    CHECK(dev->CreateTexture(SHADOW_W, SHADOW_H, 1, 0, D3DFMT_D24S8, 0, &shadowTex, NULL)); assets.bytes += SHADOW_W * SHADOW_H * 4;

    ships_ = assets.ships; if (ships_ > MAX_SHIPS) die("too many ships");
    for (UINT i = 0; i < ships_; i++) { const Ship& s = assets.ship[i]; st[i].pos = s.pos; memcpy(st[i].m, s.m, 36); st[i].s = s.s; st[i].world = s.world; st[i].mesh = s.mesh; power[i] = s.lit; }
    ZeroMemory(&brk, sizeof brk); brk.ship = -1; hero = -1; shadowDirty = true;
}

// Bow-to-stern power loss, two halves drifting apart and rolling, then a replacement arriving. Curves from examples/shared/war.js.
static void breakStep(float dt)
{
    if (brk.ship < 0) return;
    const Ship& h = assets.ship[brk.ship]; ShipState& s = st[brk.ship]; brk.t += dt; const float d = brk.t, r = kPlanets[h.world].R * .5f; const V3 bow = col(h.m, 2);
    const float gone = 1.5f + LEAVE_S, back = gone + brkWait;                            // the pause between the wreck leaving the picture and the next ship
    if (d >= gone && d < back) { brk.half[0].s = brk.half[1].s = 0; s.s = 0; return; }
    if (d < gone)
    {
        const float u = d - 1.5f; power[brk.ship] = d < 1.45f ? max(0.0f, 1 - floorf(d * 7) / 10) * (rnd() < .8f ? 1.0f : .6f) : 0;
        if (u > 0)
        {
            s.s = 0; const float e = 1 - expf(-min(u, 9.5f) * .5f), turn = u < 9.5f ? u : 9.5f + (u - 9.5f) * .6f;
            for (int q = 0; q < 2; q++)
            {
                const float g = q ? -.55f : 1.45f; ShipState& p = brk.half[q]; p.world = h.world; p.mesh = h.mesh + 1 + q; p.s = h.s;
                p.pos = halfAt(h.pos, bow, h.s, brkDrift, brkExit, q, u);
                spin(q ? brkAxis : norm(add(brkAxis, mul(bow, .6f))), g * (.022f * turn + .05f * e), h.m, p.m);
            }
        }
    }
    else if (d < back + 1.6f) { const float u = 1 - (d - back) / 1.6f; brk.half[0].s = brk.half[1].s = 0; s.s = h.s; power[brk.ship] = 1; s.pos = arriveAt(h.pos, bow, r, brkExit, u); }
    else { s.pos = h.pos; s.s = h.s; power[brk.ship] = h.lit; brk.half[0].s = brk.half[1].s = 0; brk.ship = -1; }
}

// Shadow map box: axes fixed by the sun and the hero's resting heading, long side along the hull, centre moved in whole texels so edges cannot crawl.
static void fitShadow(const Frame& f)
{
    int h = -1; for (UINT i = 0; i < ships_; i++) if ((int)assets.ship[i].world == f.world && assets.ship[i].mesh % 3 == 0 && (h < 0 || assets.ship[i].s > assets.ship[h].s)) h = (int)i;
    static V3 wasPos; static bool wasBroken; if (h < 0) { hero = -1; return; }
    const bool broken = brk.ship == h && brk.half[0].s > 0; const V3 now = broken ? mul(add(brk.half[0].pos, brk.half[1].pos), .5f) : st[h].pos; const float moved = len(sub(now, wasPos));
    shadowDirty = shadowDirty || h != hero || broken || broken != wasBroken || moved > 0; hero = h; wasPos = now; wasBroken = broken;
    const Ship& a = assets.ship[h]; const V3 L = f.sun, r = col(a.m, 0), u = col(a.m, 1), b = col(a.m, 2); const float s = a.s;
    V3 X = sub(b, mul(L, dot(b, L))); X = len(X) > .05f ? norm(X) : norm(cross(L, u)); const V3 Y = cross(L, X);
#define HALF(ax) ((fabsf(dot(ax, r)) * .21f + fabsf(dot(ax, u)) * .36f + fabsf(dot(ax, b)) * 1.09f + .02f) * s)
    float hx = HALF(X), hy = HALF(Y), hz = HALF(L) * 1.1f; if (broken) { hx *= 1.45f; hy += .7f * s; hz += .7f * s; }
#undef HALF
    const float tx = 2 * hx / SHADOW_W, ty = 2 * hy / SHADOW_H, cx = floorf(dot(now, X) / tx + .5f) * tx, cy = floorf(dot(now, Y) / ty + .5f) * ty, cz = dot(now, L);
    const V3 c = f.cam.pos; const float ix = 1 / hx, iy = 1 / hy, iz = .5f / hz;
    const float clip[12] = { X.x * ix, X.y * ix, X.z * ix, (dot(c, X) - cx) * ix,  Y.x * iy, Y.y * iy, Y.z * iy, (dot(c, Y) - cy) * iy,  -L.x * iz, -L.y * iz, -L.z * iz, .5f - (dot(c, L) - cz) * iz };
    memcpy(lightClip, clip, sizeof clip); memcpy(lightUV, clip, sizeof clip);
    for (int i = 0; i < 4; i++) { lightUV[i] *= .5f; lightUV[4 + i] *= -.5f; }
    lightUV[3] += .5f + .5f / SHADOW_W; lightUV[7] += .5f + .5f / SHADOW_H;                // pixel centres sit on whole numbers here, texel centres on halves
    normalOffset = 1.6f * max(tx, ty);
}

static void addDrawn(const Frame& f, const ShipState& s, float pw, bool shadow)
{
    if (!s.s || (int)s.world != f.world || drawn >= MAX_SHIPS + 2) return;
    const Cam& c = f.cam; const V3 o = sub(s.pos, c.pos); const float z = dot(o, c.f), rad = s.s * 1.25f, tx = c.th * kAspect, ty = c.th;
    if (z < -rad || fabsf(dot(o, c.r)) > z * tx + rad * sqrtf(1 + tx * tx) || fabsf(dot(o, c.u)) > z * ty + rad * sqrtf(1 + ty * ty)) return;
    UINT j = drawn++; while (j && list[j - 1].z > z) { list[j] = list[j - 1]; j--; }
    list[j].s = s; list[j].lit = s.mesh % 3 == 0; list[j].shadow = shadow; list[j].power = pw; list[j].z = z;
}

static void update(const Frame& f)
{
#ifdef TEST_BREAK                                                                       // tears the hero apart; the value is how many seconds in
    { static bool done; for (UINT i = 0; i < ships_ && !done; i++) if ((int)st[i].world == f.world) { breakShip(i, norm(v3(.4f, .7f, -.5f)), v3(0, 0, 0)); brk.t = TEST_BREAK; done = true; } }
#endif
#ifdef TEST_CLOSE                                                                       // brings every hull nearer along its own line of sight, to judge it close up
    for (UINT i = 0; i < ships_; i++) st[i].pos = add(f.cam.pos, add(mul(sub(assets.ship[i].pos, f.cam.pos), 1.0f / TEST_CLOSE), mul(f.cam.r, -.12f * kPlanets[st[i].world].R)));
#endif
    breakStep(f.dt); fitShadow(f);
    drawn = 0; for (UINT i = 0; i < ships_; i++) addDrawn(f, st[i], power[i], (int)i == hero);
    if (brk.ship >= 0) for (int q = 0; q < 2; q++) addDrawn(f, brk.half[q], 0, brk.ship == hero);

    Hull solid[MAX_SHIPS]; const int solids = hulls(f.world, solid); if (pilotWorld != f.world) { pilotWorld = f.world; ZeroMemory(pilot, sizeof pilot); }
    jetsOn = 0; const float t = f.time - 20;                                            // the scene clock starts at 20, the prototype's battle at 0
    for (UINT i = 0; i < jetCount && jetsOn < JETS; i++)
    {
        const Jet& j = jets[i]; if ((int)j.world != f.world) continue; Pilot& q = pilot[jetsOn];
        fly(q, pathOf(j.c, j.A, j.F, j.ph, t), pathOf(j.c, j.A, j.F, j.ph, t + .5f), j.s * .5f, f.dt, solid, solids, rocks.n ? &rocks : NULL, f.world, pilot, JETS, (int)jetsOn);
        const V3 b = q.dir, x = norm(cross(v3(0, 1, 0), b)), y = cross(b, x); const float bank = sinf(t * j.F.x * 2) * .9f;
        const V3 X = add(mul(x, cosf(bank)), mul(y, sinf(bank))), Y = cross(b, X); const float m[9] = { X.x, Y.x, b.x, X.y, Y.y, b.y, X.z, Y.z, b.z };
        rows(m, j.s, sub(q.pos, f.cam.pos), jetM + 12 * jetsOn++);
    }
}

static void drawMesh(UINT mesh) { const Mesh& m = assets.mesh[mesh]; dev->SetStreamSource(0, assets.vb, m.firstVertex * 20, 20); dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, m.vertices, m.firstIndex, m.indices / 3); }

// Only redrawn when the hero, its pose or the box changes. A hero at rest keeps last frame's map, which costs nothing.
static void preScene(const Frame& f)
{
    if (hero < 0 || !shadowDirty) return;
    shadowDirty = false; stateOpaque();
    dev->SetTexture(7, NULL); dev->SetRenderTarget(0, NULL); dev->SetDepthStencilSurface(shadowRT);
    const D3DVIEWPORT9 vp = { 0, 0, SHADOW_W, SHADOW_H, 0, 1 }; dev->SetViewport(&vp);
    dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    const float bias = .0004f, slope = 1.5f; dev->SetRenderState(D3DRS_DEPTHBIAS, *(const DWORD*)&bias); dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, *(const DWORD*)&slope);
    dev->ClearF(D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, NULL, NULL, 1.0f, 0);
    dev->SetVertexDeclaration(depthDecl); dev->SetVertexShader(depthVS); dev->SetPixelShader(NULL); dev->SetIndices(assets.ib); dev->SetVertexShaderConstantF(0, lightClip, 3);
    const ShipState* s[3] = { &st[hero], brk.ship == hero ? &brk.half[0] : NULL, brk.ship == hero ? &brk.half[1] : NULL };
    for (int i = 0; i < 3; i++) if (s[i] && s[i]->s) { float w[12]; rows(s[i]->m, s[i]->s, sub(s[i]->pos, f.cam.pos), w); dev->SetVertexShaderConstantF(4, w, 3); drawMesh(s[i]->mesh); }
    dev->Resolve(D3DRESOLVE_DEPTHSTENCIL, NULL, shadowTex, NULL, 0, 0, NULL, 1.0f, 0, NULL);
    dev->SetRenderState(D3DRS_DEPTHBIAS, 0); dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0); dev->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALL);
}

static void sampler(DWORD i, D3DBaseTexture* t, DWORD minf, DWORD u, DWORD v)
{
    dev->SetTexture(i, t); dev->SetSamplerState(i, D3DSAMP_MINFILTER, minf); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, minf == D3DTEXF_POINT ? D3DTEXF_POINT : D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, minf == D3DTEXF_POINT ? D3DTEXF_NONE : D3DTEXF_LINEAR);
    dev->SetSamplerState(i, D3DSAMP_MAXANISOTROPY, 4); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, u); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, v);
}

static void draw(const Frame& f)
{
    const Planet& P = kPlanets[f.world]; const V3 pc = sub(P.C, f.cam.pos);
    const float vsC[8] = { pc.x, pc.y, pc.z, P.R, f.sun.x, f.sun.y, f.sun.z, normalOffset }; dev->SetVertexShaderConstantF(7, vsC, 2); dev->SetVertexShaderConstantF(9, lightUV, 3);
    const DWORD W = D3DTADDRESS_WRAP, C = D3DTADDRESS_CLAMP;
    sampler(0, assets.albedo, D3DTEXF_ANISOTROPIC, W, C); sampler(1, assets.normal, D3DTEXF_ANISOTROPIC, W, C); sampler(2, assets.gloss, D3DTEXF_LINEAR, W, C); sampler(3, assets.emit, D3DTEXF_LINEAR, W, C);
    sampler(4, assets.env[f.world], D3DTEXF_LINEAR, C, C); sampler(5, detailTex, D3DTEXF_LINEAR, W, W); sampler(6, maskTex, D3DTEXF_LINEAR, W, W); sampler(7, shadowTex, D3DTEXF_POINT, C, C);

    // planetshine, the prototype's terms: bounce falls with the square of distance, the lava world adds its own light
    static const float glow[WORLDS][3] = { { 0 }, { 1.15f, .28f, .055f }, { 0 }, { 0 }, { 0 } };
    const float t = f.time, fl = sinf(t * 31) + sinf(t * 47.3f) + sinf(t * 7.1f), flicker = fl > .4f ? 1.0f : .12f, scroll = t * .0021f;
    dev->SetVertexDeclaration(shipDecl); dev->SetIndices(assets.ib);
    for (UINT i = 0; i < drawn; i++)
    {
        const Drawn& d = list[i]; const ShipState& s = d.s; float w[12]; rows(s.m, s.s, sub(s.pos, f.cam.pos), w);
        const V3 q = sub(P.C, s.pos); const float dd = max(1.0f, dot(q, q) / (P.R * P.R)), k = 1.2f / dd; const V3 n = norm(q);
        const float g = 1 / (.15f + max(0.0f, len(q) - P.R * .4f) * max(0.0f, len(q) - P.R * .4f)), b[3] = { P.bounce.x * k + glow[f.world][0] * g, P.bounce.y * k + glow[f.world][1] * g, P.bounce.z * k + glow[f.world][2] * g };
        const float ps[20] = { 2.5f, 1.6f, .7f, d.power,  n.x, n.y, n.z, .9f,  b[0], b[1], b[2], flicker,  P.bounce.x * k * .30f + .030f, P.bounce.y * k * .30f + .032f, P.bounce.z * k * .30f + .034f, 0,  2 + b[0] * 3, 2 + b[1] * 3, 2 + b[2] * 3, scroll };
        const float a = s.s * 71.3f, e = s.s * 37.9f + s.world * .37f, sd[4] = { a - floorf(a), e - floorf(e), 0, 0 };     // from things that never move, so a hull and its halves keep their markings
        dev->SetVertexShaderConstantF(4, w, 3); dev->SetVertexShaderConstantF(12, sd, 1); dev->SetPixelShaderConstantF(2, ps, 5);
        dev->SetVertexShader(d.shadow ? surfShadowVS : surfVS); dev->SetPixelShader(d.lit ? d.shadow ? litShadowPS : litPS : d.shadow ? burntShadowPS : burntPS);
        drawMesh(s.mesh);
    }
    if (jetsOn)
    {
        const V3 n = norm(pc); const float k = .55f, ps[20] = { 0, 0, 0, 0,  n.x, n.y, n.z, .9f,  P.bounce.x * k + glow[f.world][0] * .5f, P.bounce.y * k + glow[f.world][1] * .5f, P.bounce.z * k + glow[f.world][2] * .5f, 0,  P.bounce.x * .17f + .03f, P.bounce.y * .17f + .032f, P.bounce.z * .17f + .034f, 0,  2, 2, 2, 0 }, sd[4] = { 0, 0, 0, 0 };
        dev->SetVertexShaderConstantF(12, sd, 1); dev->SetVertexShaderConstantF(16, jetM, jetsOn * 3); dev->SetPixelShaderConstantF(2, ps, 5);
        dev->SetVertexDeclaration(jetDecl); dev->SetVertexShader(surfJetVS); dev->SetPixelShader(plainPS); dev->SetStreamSource(0, jetVB, 0, sizeof(JetVertex)); dev->DrawPrimitive(D3DPT_TRIANGLELIST, 0, jetsOn * jetVerts / 3);
    }
    dev->SetTexture(7, NULL);                                                           // it is a resolve target
}

static void blend(const Frame& f)
{
    const Cam& c = f.cam; dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetVertexDeclaration(glowDecl); dev->SetStreamSource(0, glowVB, 0, sizeof(GlowVertex)); dev->SetPixelShader(glowPS); dev->SetVertexShader(glowVS);
    for (UINT i = 0; i < drawn; i++)
    {
        const Drawn& d = list[i]; if (!d.lit || d.power <= 0) continue; float w[12]; rows(d.s.m, d.s.s, sub(d.s.pos, c.pos), w);
        const float n = d.power * d.power * (1 + .05f * sinf(f.time * 17 + i * 2.1f) + .03f * sinf(f.time * 41)), cam[8] = { c.r.x, c.r.y, c.r.z, n, c.u.x, c.u.y, c.u.z, 0 };
        dev->SetVertexShaderConstantF(4, w, 3); dev->SetVertexShaderConstantF(8, cam, 2); dev->DrawPrimitive(D3DPT_TRIANGLELIST, glowFirst[d.s.mesh / 3], glowCount[d.s.mesh / 3] / 3);
    }
    if (jetsOn)
    {
        const float cam[8] = { c.r.x, c.r.y, c.r.z, 1, c.u.x, c.u.y, c.u.z, 0 }; dev->SetVertexShader(glowJetVS); dev->SetVertexShaderConstantF(8, cam, 2); dev->SetVertexShaderConstantF(16, jetM, jetsOn * 3);
        dev->DrawPrimitive(D3DPT_TRIANGLELIST, glowFirst[3], jetsOn * 4);
    }
}
}
