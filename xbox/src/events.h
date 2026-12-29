// Horror: one small permanent wrongness and one rare event per world. Assets: tools/events.mjs. Everything hangs off the locked resting shots.
//   0 Games     a moon's shadow lies on the clouds and there is no moon       | the storm opens, turning against itself, and lightning shows what is under it
//   1 Homebrew  one rock never tumbles                                        | it turns round
//   2 Media     a perfect square of lamps, far out at sea                     | the night side goes dark district by district, the square last
//   3 Profile   craters in a dead straight line, evenly spaced                | a ship comes round the limb and does not stop coming
//   4 System    a drifting crewman's lamp still sends its message             | the night side answers
// Test flags: TEST_EVENT=<seconds>f holds the world's event at that age, TEST_EVENT_PLAY starts it at once, TEST_EVENT_FAST runs the scheduler 20 times faster, TEST_LAMP keeps the crewman's lamp and its answers lit for stills.
#pragma once
#include "event_mesh_vs.h"
#include "event_mesh_path_vs.h"
#include "event_mesh_under_vs.h"
#include "event_mesh_ps.h"
#include "event_mesh_long_ps.h"
#include "event_mesh_suit_ps.h"
#include "event_mesh_under_ps.h"
#include "event_shell_vs.h"
#include "event_shell_strip_vs.h"
#include "event_shell_shadow_ps.h"
#include "event_shell_storm_ps.h"
#include "event_shell_cities_ps.h"
#include "event_shell_answer_ps.h"
#include "event_shell_tracks_ps.h"
#include "event_shell_band_ps.h"
#include "event_glow_vs.h"
#include "event_glow_ps.h"
namespace events
{
struct Chunk { UINT first, count; float x0, x1; };
struct Part { D3DVertexBuffer* vb; D3DIndexBuffer* ib; UINT vertices, indices, chunks; float scale, extra[4]; Chunk chunk[16]; };
struct Patch { V3 n, t, b; };                                                          // a spot on a world: outward normal, right and up as the camera sees them
static D3DTexture *longTex[2], *rockTex[2], *lightTex[3], *stormTex, *craterTex, *clothTex; static Part longOne, rock, crew;
static D3DVertexDeclaration *meshDecl, *flatDecl; static D3DVertexBuffer *discVB, *stripVB; static D3DIndexBuffer *discIB, *stripIB;
static D3DVertexShader *meshVS, *pathVS, *underVS, *shellVS, *stripVS, *glowVS;
static D3DPixelShader *meshPS, *longPS, *suitPS, *underPS, *shadowPS, *stormPS, *citiesPS, *answerPS, *tracksPS, *bandPS, *glowPS;
enum { RINGS = 28, SEGS = 64, STRIP = 96 };
static const float kLength[WORLDS] = { 36, 50, 44, 68, 47 };                            // seconds
static Cam rest[WORLDS]; static Patch storm, shadowSpot, seaSpot, redSpot, trackSpot; static V3 orbit[3], under[4];

// ---- the scheduler. No random numbers: the same visits always give the same nights
static struct { int world, visit[WORLDS], run; float stay, next, age, since; bool on; } S;  // since: seconds after the last event here ended
static float roll(int w, int n) { return fmodf(fabsf(sinf(w * 12.9898f + n * 78.233f + 4.1f) * 43758.547f), 1.0f); }
static void schedule(int world, bool flying, float dt)
{
    if (world != S.world) { S.world = world; S.visit[world]++; S.stay = 0; S.on = false; S.run = 0; S.since = 1e6f; S.next = 38 + 8 * roll(world, S.visit[world]); }
    S.since += dt; if (S.on) { S.age += dt; if (S.age > kLength[world]) { S.on = false; S.since = 0; S.run++; S.next = S.stay + 170 + 90 * roll(world, S.visit[world] * 7 + S.run); } }
    if (flying) { if (!S.on) S.stay = 0, S.next = S.next < 60 ? S.next : 40; return; }  // the wait starts when the camera has landed
    S.stay += dt; if (!S.on && S.stay >= S.next) { S.on = true; S.age = 0; }
}

static float ramp(float t, float a, float b) { const float x = sat((t - a) / (b - a)); return x * x * (3 - 2 * x); }
static float hold(float t, float a, float b, float c, float d) { return ramp(t, a, b) * (1 - ramp(t, c, d)); }
static Patch spot(int w, float x, float y)                                              // where a pixel of the resting shot lands, x and y in -1..1
{
    const Cam& c = rest[w]; const Planet& p = kPlanets[w]; const V3 d = norm(add(c.f, add(mul(c.r, x * c.th * kAspect), mul(c.u, y * c.th)))), o = sub(c.pos, p.C);
    const float b = dot(o, d), h = b * b - dot(o, o) + p.R * p.R; Patch q; q.n = norm(add(o, mul(d, -b - sqrtf(h > 0 ? h : 0)))); q.t = norm(sub(c.r, mul(q.n, dot(c.r, q.n)))); q.b = cross(q.n, q.t); return q;
}
static V3 put(int w, float x, float y, float z) { const Cam& c = rest[w]; const float d = z * kPlanets[w].R * .5f; return add(c.pos, add(mul(c.f, d), add(mul(c.r, x * d * c.th * kAspect), mul(c.u, y * d * c.th)))); }   // same as the prototype's place()

static void loadPart(const BYTE*& p, Part& m)
{
    const DWORD* h = (const DWORD*)p; m.vertices = h[0]; m.indices = h[1]; m.chunks = h[2]; if (m.chunks > 16) die("event mesh chunks");
    memcpy(&m.scale, p + 12, 20); p += 32; memcpy(m.chunk, p, m.chunks * sizeof(Chunk)); p += m.chunks * sizeof(Chunk); const UINT nv = m.vertices * 24, ni = (m.indices * 2 + 3) & ~3; void* q;
    CHECK(dev->CreateVertexBuffer(nv, 0, 0, 0, &m.vb, NULL)); CHECK(m.vb->Lock(0, 0, &q, 0)); XMemCpyStreaming_WriteCombined(q, p, nv); m.vb->Unlock(); p += nv;
    CHECK(dev->CreateIndexBuffer(ni, 0, D3DFMT_INDEX16, 0, &m.ib, NULL)); CHECK(m.ib->Lock(0, 0, &q, 0)); XMemCpyStreaming_WriteCombined(q, p, ni); m.ib->Unlock(); p += ni; assets.bytes += nv + ni;
}
static void loadFile(const char* path, D3DTexture** t, UINT nt, Part* part)
{
    DWORD size; BYTE* f = readFile(path, size); const BYTE* p = f + 4; if (*(DWORD*)f != nt) die(path);
    for (UINT i = 0; i < nt; i++) t[i] = loadTexture(p, assets);
    const UINT parts = *(const DWORD*)p; p += 4; if (parts != (part ? 1u : 0u)) die(path); if (part) loadPart(p, *part);
    if (p != f + size) die(path); XPhysicalFree(f);
}
static void load()
{
    loadFile("game:\\media\\event_long.bin", longTex, 2, &longOne); loadFile("game:\\media\\event_rock.bin", rockTex, 2, &rock); loadFile("game:\\media\\event_lights.bin", lightTex, 3, NULL);
    loadFile("game:\\media\\event_storm.bin", &stormTex, 1, NULL); loadFile("game:\\media\\event_tracks.bin", &craterTex, 1, NULL); loadFile("game:\\media\\event_crew.bin", &clothTex, 1, &crew);
    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0 }, { 0, 12, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TANGENT, 0 },
        { 0, 16, D3DDECLTYPE_FLOAT16_2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 20, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 }, D3DDECL_END() };
    const D3DVERTEXELEMENT9 q[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &meshDecl)); CHECK(dev->CreateVertexDeclaration(q, &flatDecl));
#define VS(n, v) CHECK(dev->CreateVertexShader(n, &v))
#define PS(n, v) CHECK(dev->CreatePixelShader(n, &v))
    VS(g_event_mesh_vs, meshVS); VS(g_event_mesh_path_vs, pathVS); VS(g_event_mesh_under_vs, underVS); VS(g_event_shell_vs, shellVS); VS(g_event_shell_strip_vs, stripVS); VS(g_event_glow_vs, glowVS);
    PS(g_event_mesh_ps, meshPS); PS(g_event_mesh_long_ps, longPS); PS(g_event_mesh_suit_ps, suitPS); PS(g_event_mesh_under_ps, underPS); PS(g_event_glow_ps, glowPS);
    PS(g_event_shell_shadow_ps, shadowPS); PS(g_event_shell_storm_ps, stormPS); PS(g_event_shell_cities_ps, citiesPS); PS(g_event_shell_answer_ps, answerPS); PS(g_event_shell_tracks_ps, tracksPS); PS(g_event_shell_band_ps, bandPS);
#undef VS
#undef PS
    float* v; WORD* ix;                                                                 // a flat disc and a flat strip; the vertex shader lays them on a world
    CHECK(dev->CreateVertexBuffer((RINGS + 1) * (SEGS + 1) * 8, 0, 0, 0, &discVB, NULL)); CHECK(discVB->Lock(0, 0, (void**)&v, 0));
    for (int j = 0; j <= RINGS; j++) for (int i = 0; i <= SEGS; i++) { const float r = (float)j / RINGS, a = i * XM_2PI / SEGS; *v++ = r * cosf(a); *v++ = r * sinf(a); } discVB->Unlock();
    CHECK(dev->CreateIndexBuffer(RINGS * SEGS * 12, 0, D3DFMT_INDEX16, 0, &discIB, NULL)); CHECK(discIB->Lock(0, 0, (void**)&ix, 0));
    for (int j = 0; j < RINGS; j++) for (int i = 0; i < SEGS; i++) { const WORD a = (WORD)(j * (SEGS + 1) + i), b = (WORD)(a + SEGS + 1); *ix++ = a; *ix++ = b; *ix++ = (WORD)(b + 1); *ix++ = a; *ix++ = (WORD)(b + 1); *ix++ = (WORD)(a + 1); } discIB->Unlock();
    CHECK(dev->CreateVertexBuffer((STRIP + 1) * 5 * 8, 0, 0, 0, &stripVB, NULL)); CHECK(stripVB->Lock(0, 0, (void**)&v, 0));
    for (int i = 0; i <= STRIP; i++) for (int j = 0; j < 5; j++) { *v++ = (float)i / STRIP; *v++ = j * .5f - 1; } stripVB->Unlock();
    CHECK(dev->CreateIndexBuffer(STRIP * 4 * 12, 0, D3DFMT_INDEX16, 0, &stripIB, NULL)); CHECK(stripIB->Lock(0, 0, (void**)&ix, 0));
    for (int i = 0; i < STRIP; i++) for (int j = 0; j < 4; j++) { const WORD a = (WORD)(i * 5 + j), b = (WORD)(a + 5); *ix++ = a; *ix++ = b; *ix++ = (WORD)(b + 1); *ix++ = a; *ix++ = (WORD)(b + 1); *ix++ = (WORD)(a + 1); } stripIB->Unlock();
    assets.bytes += (RINGS + 1) * (SEGS + 1) * 8 + RINGS * SEGS * 12 + (STRIP + 1) * 40 + STRIP * 48;

    for (int i = 0; i < WORLDS; i++) rest[i] = shotCam(kShots[i], i, 0);
    storm = spot(0, .55f, .06f); shadowSpot = spot(0, .30f, .20f); seaSpot = spot(2, .78f, -.06f); redSpot = spot(4, .86f, -.10f); trackSpot = spot(3, .50f, -.42f);
    { const Patch m = spot(3, .56f, -.24f); const float a = -.28f; orbit[0] = m.n; orbit[1] = add(mul(m.t, cosf(a)), mul(m.b, sinf(a))); orbit[2] = cross(orbit[0], orbit[1]); }
    // under the storm: a wide circle lying flat on the cloud deck. under[0] centre from the planet, then the circle's axes
    { const float a = .30f; const V3 go = add(mul(storm.t, cosf(a)), mul(storm.b, sinf(a))), side = cross(storm.n, go); under[1] = side; under[2] = go; under[3] = cross(under[1], under[2]); under[0] = sub(mul(storm.n, kPlanets[0].R), mul(side, 2.1f)); }
    S.world = -1;
}

static float age;                                                                       // of the running event, or -1
static float blackout()                                                                  // Media: how many districts are out, 0..1.05. Only lights go out: nothing is painted over the ground or the air above it
{
    static const float at[6] = { 2, 6.5f, 10.5f, 13.8f, 16.4f, 18.4f }; if (age < 0 || age > 39.5f) return 0; if (age > 33) return 1.05f;
    float dark = 0; for (int i = 0; i < 6; i++) dark = lerp(dark, .03f + .13f * (i + 1), ramp(age, at[i], at[i] + .5f)); return lerp(dark, .97f, sat((age - 21) / 8));
}
static void update(const Frame& f)
{
#ifdef TEST_EVENT_FAST
    const float dt = f.dt * 20;
#else
    const float dt = f.dt;
#endif
    const bool was = S.on; schedule(f.world, f.dir->fl.on, dt); if (!settings::now.horror) { S.on = false; S.stay = 0; S.since = 1e6f; }
#ifdef TEST_EVENT_PLAY
    if (S.stay < 1 && !S.on && !S.run) S.next = 0;
#endif
    if (S.on != was) { char s[80]; sprintf_s(s, "event %d %s, %.1f s on this world\n", S.world, S.on ? "begins" : "ends", S.stay); OutputDebugStringA(s); }
    age = S.on ? S.age : -1;
    planets::cities += ((f.world == 2 ? 1 - sat(blackout()) : 1.0f) - planets::cities) * min(1.0f, dt * 9);
#ifdef TEST_EVENT
    age = TEST_EVENT; S.since = 1e6f;
#endif
}

// ---- drawing
static void vsc(UINT r, const float* v, UINT n) { dev->SetVertexShaderConstantF(r, v, n); }
static void vs4(UINT r, float x, float y, float z, float w) { const float v[4] = { x, y, z, w }; dev->SetVertexShaderConstantF(r, v, 1); }
static void vs4(UINT r, V3 a, float w) { vs4(r, a.x, a.y, a.z, w); }
static void ps4(UINT r, float x, float y, float z, float w) { const float v[4] = { x, y, z, w }; dev->SetPixelShaderConstantF(r, v, 1); }
static void sampler(DWORD i, D3DTexture* t, DWORD addr, bool aniso = false)
{
    dev->SetTexture(i, t); dev->SetSamplerState(i, D3DSAMP_MINFILTER, aniso ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MAXANISOTROPY, 4); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(i, D3DSAMP_ADDRESSU, addr); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, addr);
}
static void meshCommon(const Frame& f, const Part& m, D3DVertexShader* v, D3DPixelShader* p, float out)
{
    const Planet& P = kPlanets[f.world]; vs4(7, sub(P.C, f.cam.pos), P.R); vs4(8, f.sun, out); vs4(13, m.scale, 0, 0, 0); dev->SetPixelShaderConstantF(4, assets.sh[f.world], 3);
    dev->SetVertexDeclaration(meshDecl); dev->SetVertexShader(v); dev->SetPixelShader(p); dev->SetIndices(m.ib); dev->SetStreamSource(0, m.vb, 0, 24);
}
static void place(const Frame& f, V3 pos, V3 x, V3 y, V3 z, float s)
{
    const V3 o = sub(pos, f.cam.pos); const float w[12] = { x.x * s, y.x * s, z.x * s, o.x, x.y * s, y.y * s, z.y * s, o.y, x.z * s, y.z * s, z.z * s, o.z }; vsc(4, w, 3);
}
static bool hidden(const Frame& f, V3 p, float rad)                                     // outside the view, or wholly behind the world
{
    const Cam& c = f.cam; const V3 o = sub(p, c.pos); const float z = dot(o, c.f), tx = c.th * kAspect, ty = c.th;
    if (z < -rad || fabsf(dot(o, c.r)) > z * tx + rad * sqrtf(1 + tx * tx) || fabsf(dot(o, c.u)) > z * ty + rad * sqrtf(1 + ty * ty)) return true;
    const Planet& P = kPlanets[f.world]; const V3 q = sub(P.C, c.pos); const float d = len(o), D = len(q), a = asinf(P.R / D); if (d < D * cosf(a)) return false;
    return acosf(sat(dot(o, q) / (d * D))) + asinf(sat(rad / d)) < a;
}
// The long one follows a circle: centre, its axes, radius, head angle. seen > 0: only what lies that close to at is worth drawing.
static void drawPath(const Frame& f, V3 C, const V3* e, float R, float head, float scale, float sway, float seen, V3 at)
{
    vs4(4, sub(C, f.cam.pos), R); vs4(5, e[0], 0); vs4(6, e[1], 0); vs4(9, e[2], head); vs4(10, scale, 1 / R, sway, fmodf(f.time * .55f, XM_2PI));
    for (UINT i = 0; i < longOne.chunks; i++)
    {
        const Chunk& k = longOne.chunk[i]; const float a = head - (k.x0 + k.x1) * .5f * scale / R; const V3 p = add(C, mul(add(mul(e[0], cosf(a)), mul(e[1], sinf(a))), R));
        const float rad = ((k.x1 - k.x0) * .5f + 2.6f) * scale + sway; if (seen > 0 ? len(sub(p, at)) > seen + rad : hidden(f, p, rad)) continue;
        dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, longOne.vertices, k.first, k.count / 3);
    }
}
static void cap(const Frame& f, const Patch& q, float size, float lift, D3DPixelShader* p, float high = 1)
{
    const Planet& P = kPlanets[f.world]; vs4(4, sub(P.C, f.cam.pos), P.R * lift); vs4(5, q.n, size); vs4(6, q.t, 0); vs4(7, q.b, high);
    dev->SetVertexDeclaration(flatDecl); dev->SetVertexShader(shellVS); dev->SetPixelShader(p); dev->SetIndices(discIB); dev->SetStreamSource(0, discVB, 0, 8);
    dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, (RINGS + 1) * (SEGS + 1), 0, RINGS * SEGS * 2);
}

static const float kShipScale = .040f, kUnit = .20f, kPeriod = 35 * .20f;               // one unit of the message is a fifth of a second
static float shipHead() { return -1.45f + age * .0615f; }
static float message(float t) {
#ifdef TEST_LAMP
    return 1;                                                                           // stills: caught in the middle of a flash
#endif
    static const char code[] = "10101000111011101110001010100000000"; const float u = fmodf(t, kPeriod) / kUnit; return code[(int)u % 35] == '1' ? 1.0f : 0.0f; }
static bool lampDead() { return age > 31 || (age < 0 && S.since < 75); }
static V3 crewAt(const Frame& f, V3* a)                                                 // drifts and turns very slowly
{
    const Cam& c = rest[4]; const float t = f.time, y = -.72f + .16f * sinf(t * .043f), p = .30f + .10f * sinf(t * .031f + 1), r = -.42f + .08f * sinf(t * .037f + 2); const V3 b = mul(c.f, -1);
    const V3 x0 = add(mul(c.r, cosf(y)), mul(b, -sinf(y))), z0 = add(mul(c.r, sinf(y)), mul(b, cosf(y))), y1 = add(mul(c.u, cosf(p)), mul(z0, sinf(p))); a[2] = add(mul(z0, cosf(p)), mul(c.u, -sinf(p)));
    a[0] = add(mul(x0, cosf(r)), mul(y1, sinf(r))); a[1] = add(mul(y1, cosf(r)), mul(x0, -sinf(r)));
    return add(put(4, .60f, .13f, .74f), mul(c.u, .003f * sinf(t * .05f)));
}
static V3 lampAt(V3 p, const V3* a, float s) { return add(p, mul(add(mul(a[0], crew.extra[0]), add(mul(a[1], crew.extra[1]), mul(a[2], crew.extra[2]))), s)); }
static const float kCrewSize = .046f;

static void draw(const Frame& f)
{
    if (f.world == 1)
    {   // the rock keeps one side to us. When the event comes it turns right round, once
        const Cam& c = rest[1]; const float turn = 2.30f * ramp(age, 2, 20) + (XM_2PI - 2.30f) * ramp(age, 35, 49.5f), a = turn, s = .155f; const V3 up = norm(add(c.u, mul(c.r, .22f))), away = norm(sub(c.f, mul(up, dot(c.f, up)))), side = cross(up, away);
        const V3 z = add(mul(away, cosf(a)), mul(side, sinf(a))), x = cross(up, z); const float out = age < 0 ? 0 : 1.0f * sat((age - 21) / 11) * .985f;
        meshCommon(f, rock, meshVS, meshPS, out); place(f, put(1, .60f, .20f, 1.75f), x, up, z, s); ps4(2, 2.3f, 1.35f, .55f, 0); ps4(3, 1, .97f, .92f, .015f);
        sampler(0, rockTex[0], D3DTADDRESS_CLAMP, true); sampler(1, rockTex[1], D3DTADDRESS_CLAMP, true);
        dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, rock.vertices, 0, rock.indices / 3);
    }
    else if (f.world == 3 && age >= 0)
    {
        const Planet& P = kPlanets[3]; meshCommon(f, longOne, pathVS, longPS, 0); ps4(2, 2.6f, 1.75f, .85f, 0); ps4(3, .72f, .70f, .68f, .05f);
        sampler(0, longTex[0], D3DTADDRESS_WRAP, true); sampler(1, longTex[1], D3DTADDRESS_WRAP, true);
        drawPath(f, P.C, orbit, P.R * 1.10f, shipHead(), kShipScale * P.R, .020f * P.R, 0, P.C);
    }
    else if (f.world == 4)
    {
        V3 a[3]; const V3 p = crewAt(f, a), l = sub(lampAt(p, a, kCrewSize), f.cam.pos); const float on = lampDead() ? 0 : message(f.time);
        meshCommon(f, crew, meshVS, suitPS, 0); place(f, p, a[0], a[1], a[2], kCrewSize); ps4(2, 1.7f * on, 2.0f * on, 2.3f * on, 0); ps4(3, .52f, .50f, .47f, .02f); ps4(7, l.x, l.y, l.z, 1 / (.010f * .010f));
        sampler(1, clothTex, D3DTADDRESS_WRAP); dev->SetTexture(0, NULL);
        dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, crew.vertices, 0, crew.indices / 3);
    }
}

static void flash(float t, float at, float& f) { const float x = t - at; if (x >= 0 && x < 1.1f) f += expf(-x * 7) + (x > .16f ? .8f * expf(-(x - .16f) * 6) : 0) + (x > .5f ? .35f * expf(-(x - .5f) * 9) : 0); }
static void blend(const Frame& f)
{
    if (f.world == 0)
    {
        const float open = age < 0 ? 0 : hold(age, 0, 10, 29, 35.5f);
        if (open < .99f) { ps4(2, .93f * (1 - open), 0, 0, 0); cap(f, shadowSpot, .058f, 1.0035f, shadowPS); }
        if (open <= 0) return;
        // lightning walks from left to right, each stroke further along
        static const float at[8] = { 10.5f, 13.2f, 15.6f, 17.6f, 19.6f, 21.8f, 24.4f, 27.2f }, px[8] = { -.42f, .30f, -.20f, .02f, .24f, .10f, .34f, -.05f }, py[8] = { .22f, .20f, -.18f, .20f, -.10f, .16f, .06f, .02f };
        float s[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } }; for (int i = 0; i < 8; i++) { float q = 0; flash(age, at[i], q); if (q > .01f) { float* d = s[i & 1]; d[0] = px[i]; d[1] = py[i]; d[2] = q * (i == 7 ? 1.3f : .75f); } }
        const float a = age * .050f, b = age * .110f + 1, k = .40f; const float R = kPlanets[0].R; sampler(0, stormTex, D3DTADDRESS_WRAP);
        ps4(2, cosf(a), sinf(a), open, age); ps4(3, cosf(b), sinf(b), 0, 0); ps4(4, s[0][0], s[0][1], s[0][2], 7); ps4(5, s[1][0], s[1][1], s[1][2], 7); ps4(6, .52f, .33f, .19f, 0); ps4(7, .62f, .74f, .98f, 0);
        cap(f, storm, k, 1.0035f, stormPS);
        // what the lightning shows. It is already halfway through when the first stroke finds it, and gone by the last
        const float head = 1.35f + (age - 20) * .062f, scale = .088f, rad = 2.1f; const V3 C = add(kPlanets[0].C, under[0]); if (age > 11.8f && age < 26.5f)
        {
            const float *big = s[0][2] > s[1][2] ? s[0] : s[1]; meshCommon(f, longOne, underVS, underPS, 0); const float m = 1 / (R * sinf(k) * 1.0045f);
            vs4(11, mul(storm.t, m), 0); vs4(12, mul(storm.b, m), 0); ps4(2, 1.15f, 1.35f, 1.75f, 0); ps4(7, cosf(b), sinf(b), open * ramp(age, 11.8f, 12.8f) * (1 - ramp(age, 25.2f, 26.4f)), 0); ps4(8, big[0], big[1], big[2], 0);
            drawPath(f, C, under + 1, rad, head, scale, .05f, .52f * R * sinf(k), add(kPlanets[0].C, mul(storm.n, R)));
        }
    }
    else if (f.world == 2)
    {   // districts go out in steps with a wait between them, each wait a little shorter
        const bool gone = age < 0 && S.since < 110; const float dark = blackout();
        const float jitter = age > 0 && age < 33 ? .5f * sat(sinf(f.time * 37) * sinf(f.time * 23.3f) * 2) : 0; ps4(2, dark, 0, gone || age > 39.5f ? 1.0f : 0, jitter); ps4(3, 1.9f, 1.18f, .56f, 0);
        sampler(0, lightTex[0], D3DTADDRESS_CLAMP); cap(f, seaSpot, .62f, 1.004f, citiesPS);
    }
    else if (f.world == 3)
    {
        ps4(2, 26, -13, (float)(9 + S.run), 1.05f); ps4(3, .40f, .36f, .31f, 0); { const float a = .47f; Patch q = trackSpot; q.t = add(mul(trackSpot.t, cosf(a)), mul(trackSpot.b, sinf(a))); q.b = cross(q.n, q.t); ps4(6, q.t.x, q.t.y, q.t.z, 0); ps4(7, q.b.x, q.b.y, q.b.z, 0);
            sampler(0, craterTex, D3DTADDRESS_CLAMP); cap(f, q, .50f, 1.0035f, tracksPS, .07f); }
        if (age >= 0)
        {   // its shadow crosses the ground under it
            const Planet& P = kPlanets[3]; const float R = P.R * 1.10f, scale = kShipScale * P.R; vs4(4, sub(P.C, f.cam.pos), P.R * 1.0045f); vs4(8, orbit[0], R); vs4(9, orbit[1], shipHead()); vs4(10, orbit[2], scale * 1.35f); vs4(11, f.sun, longOne.extra[0] * scale / R);
            dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); ps4(2, .95f, 0, 0, 0); dev->SetVertexDeclaration(flatDecl); dev->SetVertexShader(stripVS); dev->SetPixelShader(bandPS); dev->SetIndices(stripIB); dev->SetStreamSource(0, stripVB, 0, 8);
            dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, (STRIP + 1) * 5, 0, STRIP * 8);
        }
    }
    else if (f.world == 4)
    {
        if (age > 6)
        {   // one answer, then a few, then all of them; they stop sending and simply burn; then nothing
            const float reach = .015f + .985f * powf(sat((age - 13) / 17), 1.6f), steady = age > 38 ? 1.0f : message(0) * message(kPeriod * .1f), gone = age > 44.5f ? 0.0f : 1.0f;
            ps4(2, age < 13 ? .015f : reach + .03f, fmodf(f.time, kPeriod) / kPeriod + 1, .34f, steady); ps4(3, 2.1f * gone, 2.5f * gone, 2.9f * gone, 0); sampler(0, lightTex[1], D3DTADDRESS_CLAMP); sampler(1, lightTex[2], D3DTADDRESS_WRAP); cap(f, redSpot, .66f, 1.004f, answerPS);
        }
        const float on = lampDead() ? 0 : message(f.time); if (on > 0)
        {
            V3 a[3]; const V3 p = crewAt(f, a), l = sub(lampAt(p, a, kCrewSize), f.cam.pos), t = mul(norm(l), -.004f); const Cam& c = f.cam; vs4(4, add(l, t), .030f); vs4(5, c.r, 0); vs4(6, c.u, 0); ps4(2, 1.7f * on, 2.0f * on, 2.3f * on, 0);
            dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetVertexShader(glowVS); dev->SetPixelShader(glowPS); dev->DrawPrimitive(D3DPT_QUADLIST, 0, 1);
        }
    }
}
}
