// The five worlds. draw() is the opaque body; blend() is everything see-through that belongs to a planet: ring and air.
// Bodies are lit in planet space in units of the radius. Maps: media/planetN.bin and ring.bin; tables and tiling detail: media/atmosphere.bin (tools/atmosphere.mjs).
#pragma once
#include "planet_vs.h"
#include "planet_gas_ps.h"
#include "planet_lava_ps.h"
#include "planet_ocean_ps.h"
#include "planet_rock_ps.h"
#include "planet_flesh_ps.h"
#include "planet_far_ps.h"
#include "planet_limb_vs.h"
#include "planet_limb_ps.h"
#include "planet_ring_vs.h"
#include "planet_ring_ps.h"
namespace planets
{
struct Look { float face, sway, relief, tone, grain, tiles, cloud[4], emitA[4], emitB[3], air; };   // emitA[3] = strength of the glow, cloud[3] = amount
static const Look kLook[WORLDS] = {   // face: which side is turned to us, from the prototype
    { .12f,  1.0f, 1.0f, .16f, .10f, 2.1f, { .62f, .46f, .32f, .22f }, { 1, .16f, .02f, 0 },      { 1, .55f, .20f }, 2 },
    { .55f,  1.0f, 1.0f, .85f, .55f, 2.3f, { .13f, .10f, .09f, .45f }, { 1, .10f, .008f, 2.8f },  { 1, .46f, .11f }, 2 },
    { 1.20f, 2.2f, 1.0f, .55f, .40f, 2.6f, { .62f, .59f, .55f, 1 },    { 1, .20f, .03f, 1.5f },   { 1, .66f, .30f }, 2 },
    { .45f,  1.0f, 1.0f, .50f, .42f, 2.0f, { 0, 0, 0, 0 },             { 0, 0, 0, 0 },            { 0, 0, 0 },       0 },
    { .40f,  2.2f, 1.0f, .75f, .55f, 2.4f, { .32f, .13f, .11f, .55f }, { 1, .02f, .012f, 2.6f },  { 1, .20f, .09f }, 2 },
};
struct Tables { float H, density, ext[3], top; D3DTexture *rg, *bt, *sun, *detN, *detT; };
struct Map { D3DTexture *colour, *normal, *masks; };
struct Lod { D3DVertexBuffer* vb; D3DIndexBuffer* ib; UINT verts, tris; };
struct Item { int world; float px, dist; V3 rel, eye; float cs, sn; };                      // one visible world; eye = eye in world axes, in radii

static float cities = 1;                                                                       // Media's own night lights; the blackout event turns them down
static Tables tab[WORLDS]; static Map map[WORLDS]; static D3DTexture *ringGrain, *ringMap; static Lod lod[3];
static D3DVertexBuffer* hoopVB; static D3DVertexDeclaration *decl2, *decl3;
static D3DVertexShader *vsBody, *vsLimb, *vsRing; static D3DPixelShader *psBody[WORLDS], *psFar, *psLimb, *psRing;
static Item items[WORLDS]; static int count; static float spinAt[WORLDS]; static V3 axisA[WORLDS], axisB[WORLDS], axisV[WORLDS];
enum { HOOP = 256 };                                                                         // quads round the ring and the air

static void makeLod(Lod& l, UINT seg, UINT rings)
{
    l.verts = (seg + 1) * (rings + 1); l.tris = seg * rings * 2; float* v; WORD* ix;
    CHECK(dev->CreateVertexBuffer(l.verts * 8, 0, 0, 0, &l.vb, NULL)); CHECK(dev->CreateIndexBuffer(l.tris * 6, 0, D3DFMT_INDEX16, 0, &l.ib, NULL));
    CHECK(l.vb->Lock(0, 0, (void**)&v, 0)); for (UINT j = 0; j <= rings; j++) for (UINT i = 0; i <= seg; i++) { *v++ = (float)i / seg; *v++ = (float)j / rings; } l.vb->Unlock();
    CHECK(l.ib->Lock(0, 0, (void**)&ix, 0));
    for (UINT j = 0; j < rings; j++) for (UINT i = 0; i < seg; i++)
    {   // counter-clockwise seen from outside
        const WORD a = (WORD)(j * (seg + 1) + i), b = (WORD)(a + seg + 1);
        *ix++ = a; *ix++ = a + 1; *ix++ = b; *ix++ = a + 1; *ix++ = b + 1; *ix++ = b;
    }
    l.ib->Unlock();
}

static void load()
{
    makeLod(lod[0], 256, 128); makeLod(lod[1], 96, 48); makeLod(lod[2], 32, 16);
    float* v; CHECK(dev->CreateVertexBuffer((HOOP + 1) * 2 * 12, 0, 0, 0, &hoopVB, NULL)); CHECK(hoopVB->Lock(0, 0, (void**)&v, 0));
    for (int i = 0; i <= HOOP; i++) for (int s = 0; s < 2; s++) { const float a = i * XM_2PI / HOOP; *v++ = cosf(a); *v++ = sinf(a); *v++ = (float)s; } hoopVB->Unlock();
    const D3DVERTEXELEMENT9 e2[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() }, e3[] = { { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e2, &decl2)); CHECK(dev->CreateVertexDeclaration(e3, &decl3));
    CHECK(dev->CreateVertexShader(g_planet_vs, &vsBody)); CHECK(dev->CreateVertexShader(g_planet_limb_vs, &vsLimb)); CHECK(dev->CreateVertexShader(g_planet_ring_vs, &vsRing));
    const DWORD* ps[WORLDS] = { g_planet_gas_ps, g_planet_lava_ps, g_planet_ocean_ps, g_planet_rock_ps, g_planet_flesh_ps };
    for (int i = 0; i < WORLDS; i++) CHECK(dev->CreatePixelShader(ps[i], &psBody[i]));
    CHECK(dev->CreatePixelShader(g_planet_far_ps, &psFar)); CHECK(dev->CreatePixelShader(g_planet_limb_ps, &psLimb)); CHECK(dev->CreatePixelShader(g_planet_ring_ps, &psRing));

    DWORD size; BYTE* file = readFile("game:\\media\\atmosphere.bin", size); const BYTE* p = file + 4; const UINT before = assets.bytes; if (*(DWORD*)file != WORLDS) die("atmosphere.bin");
    for (int i = 0; i < WORLDS; i++) { memcpy(&tab[i], p, 24); p += 24; }
    for (int i = 0; i < WORLDS; i++) { Tables& t = tab[i]; t.rg = loadTexture(p, assets); t.bt = loadTexture(p, assets); t.sun = loadTexture(p, assets); t.detN = loadTexture(p, assets); t.detT = loadTexture(p, assets); }
    ringGrain = loadTexture(p, assets); ringMap = loadTexture(p, assets); XPhysicalFree(file);   // the ring profile is media/ring.bin plus mips
    const UINT mine = assets.bytes - before;
    for (int i = 0; i < WORLDS; i++)
    {
        char n[40]; sprintf_s(n, "game:\\media\\planet%d.bin", i); file = readFile(n, size); p = file;
        map[i].colour = loadTexture(p, assets); map[i].normal = loadTexture(p, assets); map[i].masks = loadTexture(p, assets); XPhysicalFree(file);
        const V3 s = sunDir(); const Shot& k = kShots[i]; spinAt[i] = atan2f(s.z, s.x) + k.az + kLook[i].face;
        axisV[i] = v3(cosf(-kLook[i].face) * cosf(k.el), sinf(k.el), sinf(-kLook[i].face) * cosf(k.el));   // towards the resting camera, in planet space
        axisA[i] = norm(cross(axisV[i], v3(0, 1, 0))); axisB[i] = cross(axisA[i], axisV[i]);
    }
    char s[96]; sprintf_s(s, "planets: tables and detail %.2f MB, maps %.2f MB\n", mine / 1048576.0f, (assets.bytes - before - mine) / 1048576.0f); OutputDebugStringA(s);
}

static bool visible(const Cam& c, V3 o, float rad)
{
    const float z = dot(o, c.f), tx = c.th * kAspect, ty = c.th;
    return z > -rad && fabsf(dot(o, c.r)) < z * tx + rad * sqrtf(1 + tx * tx) && fabsf(dot(o, c.u)) < z * ty + rad * sqrtf(1 + ty * ty);
}

static void update(const Frame& f)                                                           // cull, and sort near to far
{
    count = 0;
    for (int i = 0; i < WORLDS; i++)
    {
        const Planet& P = kPlanets[i]; Item it; it.world = i; it.rel = sub(P.C, f.cam.pos); it.dist = len(it.rel) / P.R;
        if (it.dist < 1.02f || !visible(f.cam, it.rel, P.R * (i ? 1 + tab[i].top * tab[i].H : 2.36f))) continue; if (!(film_memory::there & film_memory::PLANET << i)) continue;   // after a film: its maps could not be read
        it.eye = mul(it.rel, -1 / P.R); it.px = 360 / (f.cam.th * sqrtf(it.dist * it.dist - 1));       // radius on screen
        const float a = spinAt[i] + sinf(f.time * .031f) * .035f * kLook[i].sway; it.cs = cosf(a); it.sn = sinf(a);
        int j = count++; while (j && items[j - 1].dist * kPlanets[items[j - 1].world].R > it.dist * P.R) { items[j] = items[j - 1]; j--; } items[j] = it;
    }
}

static V3 toPlanet(const Item& t, V3 v) { return v3(t.cs * v.x + t.sn * v.z, v.y, -t.sn * v.x + t.cs * v.z); }
static void sampler(DWORD i, D3DBaseTexture* t, DWORD minf, DWORD mip, DWORD u, DWORD v)
{
    dev->SetTexture(i, t); dev->SetSamplerState(i, D3DSAMP_MINFILTER, minf); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, mip);
    dev->SetSamplerState(i, D3DSAMP_MAXANISOTROPY, 4); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, u); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, v);
}

static void draw(const Frame& f)
{
    const DWORD W_ = D3DTADDRESS_WRAP, C_ = D3DTADDRESS_CLAMP, LIN = D3DTEXF_LINEAR, ANI = D3DTEXF_ANISOTROPIC;
    dev->SetVertexDeclaration(decl2); dev->SetVertexShader(vsBody);
    for (int n = 0; n < count; n++)
    {
        const Item& t = items[n]; const int i = t.world; const Planet& P = kPlanets[i]; const Look& k = kLook[i]; const Tables& a = tab[i]; const bool close = t.px > 60;
        const V3 e = toPlanet(t, t.eye), s = toPlanet(t, f.sun), A = axisA[i], B = axisB[i], V = axisV[i];
        const float beat = f.time * .42f - floorf(f.time * .42f), p0 = (beat - .12f) * 11, p1 = (beat - .36f) * 11;                     // world 4 has a pulse; you notice it late
        const float pulse = i == 4 ? .62f + .55f * (expf(-p0 * p0) + .6f * expf(-p1 * p1)) : i == 1 ? 1 + .06f * sinf(f.time * .7f) + .04f * sinf(f.time * 1.9f) : 1;
        const float lamp = i == 2 ? cities : 1.0f;
        const float vc[20] = { t.rel.x, t.rel.y, t.rel.z, P.R,  t.cs, t.sn, 0, 0,  A.x, A.y, A.z, k.tiles,  B.x, B.y, B.z, 0,  V.x, V.y, V.z, 0 };
        const float pc[40] = { e.x, e.y, e.z, t.dist * t.dist - 1,  s.x, s.y, s.z, 0,  a.H, sqrtf(1.5707963f * a.H), 0, k.air,  a.ext[0], a.ext[1], a.ext[2], k.relief,
            k.emitA[0] * lamp, k.emitA[1] * lamp, k.emitA[2] * lamp, k.emitA[3],  k.emitB[0] * lamp, k.emitB[1] * lamp, k.emitB[2] * lamp, 0,  k.cloud[0], k.cloud[1], k.cloud[2], k.cloud[3],
            f.time * .00035f, k.tone, k.grain, pulse,  A.x, A.y, A.z, 0,  B.x, B.y, B.z, 0 };
        dev->SetVertexShaderConstantF(4, vc, 5); dev->SetPixelShaderConstantF(2, pc, 10);
        sampler(0, map[i].colour, close ? ANI : LIN, LIN, W_, C_); sampler(2, map[i].masks, LIN, LIN, W_, C_); sampler(5, a.sun, LIN, D3DTEXF_POINT, C_, C_);
        sampler(3, a.rg, LIN, D3DTEXF_POINT, C_, C_); sampler(4, a.bt, LIN, D3DTEXF_POINT, C_, C_);
        if (close) { sampler(1, map[i].normal, ANI, LIN, W_, C_); sampler(6, a.detN, LIN, LIN, W_, W_); sampler(7, a.detT, LIN, LIN, W_, W_); sampler(8, ringMap, LIN, LIN, C_, C_); }
        dev->SetPixelShader(close && !f.rushing ? psBody[i] : psFar);
        const Lod& l = lod[t.px > 200 ? 0 : t.px > 30 ? 1 : 2]; dev->SetStreamSource(0, l.vb, 0, 8); dev->SetIndices(l.ib);
        dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, l.verts, 0, l.tris);
    }
}

static void drawRing(const Item& t, bool nearHalf)
{
    const float R = kPlanets[0].R, l = sqrtf(t.eye.x * t.eye.x + t.eye.z * t.eye.z), q = l > 1e-4f ? 1 / l : 0, grow = 1.0001f / cosf(XM_PI / HOOP);
    const float vc[12] = { t.rel.x, t.rel.y, t.rel.z, R,  -t.eye.x * q, -t.eye.z * q, 0, 0,  1.32f, 2.35f * grow, 0, 0 }, pc[4] = { t.eye.x, t.eye.y, t.eye.z, 0 };
    dev->SetVertexShader(vsRing); dev->SetPixelShader(psRing); dev->SetVertexShaderConstantF(4, vc, 3); dev->SetPixelShaderConstantF(2, pc, 1);
    sampler(0, ringMap, D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP); sampler(1, ringGrain, D3DTEXF_ANISOTROPIC, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
    if (nearHalf) dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, HOOP / 4 * 2, HOOP);              // vertex 0 points away from the eye: the middle half of the strip is the near side
    else { dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, HOOP / 2); dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, HOOP * 3 / 4 * 2, HOOP / 2); }
}

static void blend(const Frame&)                                                              // far to near; the air of a ringed world sits between the far and the near half of the ring
{
    dev->SetVertexDeclaration(decl3); dev->SetStreamSource(0, hoopVB, 0, 12); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    for (int n = count - 1; n >= 0; n--)
    {
        const Item& t = items[n]; const int i = t.world; const Tables& a = tab[i]; const float top = 1 + a.top * a.H;
        if (i == 0) drawRing(t, false);
        if (kLook[i].air > 0 && t.dist > top * 1.01f)
        {
            const V3 z = mul(t.eye, -1 / t.dist), x = norm(cross(z, fabsf(z.y) < .9f ? v3(0, 1, 0) : v3(1, 0, 0))), y = cross(x, z);
            const float vc[20] = { t.rel.x, t.rel.y, t.rel.z, kPlanets[i].R,  x.x, x.y, x.z, t.dist,  y.x, y.y, y.z, 0,  z.x, z.y, z.z, 0,  .996f, top / cosf(XM_PI / HOOP), 0, 0 };
            const float pc[8] = { t.eye.x, t.eye.y, t.eye.z, t.dist * t.dist,  1 / (top - 1), 0, 0, kLook[i].air };
            dev->SetVertexShader(vsLimb); dev->SetPixelShader(psLimb); dev->SetVertexShaderConstantF(4, vc, 5); dev->SetPixelShaderConstantF(2, pc, 2);
            sampler(0, a.rg, D3DTEXF_LINEAR, D3DTEXF_POINT, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP); sampler(1, a.bt, D3DTEXF_LINEAR, D3DTEXF_POINT, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
            dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, HOOP * 2);
        }
        if (i == 0) drawRing(t, true);
    }
}
}
