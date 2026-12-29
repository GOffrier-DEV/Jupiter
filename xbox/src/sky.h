// The sky, drawn after the opaques at clip z = 0 so everything solid hides it and early Z saves its cost:
// the baked Milky Way (one cube fetch), about 24000 stars from the same galaxy model, a far battle over every world, and the sun.
#pragma once
#include "sky_vs.h"
#include "sky_ps.h"
#include "sky_star_vs.h"
#include "sky_star_jump_vs.h"
#include "sky_star_ps.h"
#include "sky_sun_vs.h"
#include "sky_sun_ps.h"
namespace sky
{
struct Rec { SHORT x, y, z, r; HALF c[4]; };                                            // 16 bytes, as written by tools/sky.mjs
struct Cell { V3 c; float rad; UINT first, count; };
enum { FLASHES = 7, WAR = FLASHES * WORLDS };
static D3DCubeTexture* cube; static float range; static D3DVertexBuffer* vb; static D3DVertexDeclaration* decl; static Cell* cell; static UINT cells, stars;
static D3DVertexShader *skyVS, *starVS, *jumpVS, *sunVS; static D3DPixelShader *skyPS, *starPS, *sunPS;
static Stream<Rec> war; static V3 front[WORLDS];                                        // directions of the far battles

// loadCube() for DXT5: file order is level, then face; the chain stops at 32 pixels, above the packed mip tail
static D3DCubeTexture* loadCubeDXT5(const BYTE*& src, UINT n, UINT levels, Assets& a)
{
    D3DCubeTexture* t = new D3DCubeTexture; UINT base, mip;
    XGSetCubeTextureHeaderEx(n, levels, 0, D3DFMT_DXT5, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, t, &base, &mip);
    BYTE* mem = place(t, base, mip, a);
    for (UINT l = 0; l < levels; l++) for (UINT f = 0; f < 6; f++)
    {
        const UINT rows = (n >> l) / 4, pitch = rows * 16;
        XGTileTextureLevel(n, n, l, XGGetGpuFormat(D3DFMT_DXT5), 0, mem + (l ? base : 0) + XGGetMipLevelOffset(t, f, l), NULL, src, pitch, NULL);
        src += pitch * rows;
    }
    XGOffsetResourceAddress(t, mem); return t;
}

static void load()
{
    DWORD size; BYTE* file = readFile("game:\\media\\sky.bin", size); const DWORD* h = (const DWORD*)file; const UINT n = h[0], levels = h[1];
    stars = h[2]; cells = h[3]; range = *(const float*)(h + 4); const BYTE* p = file + 32;
    cell = new Cell[cells]; memcpy(cell, p, cells * sizeof(Cell)); p += cells * sizeof(Cell);
    void* v; CHECK(dev->CreateVertexBuffer(stars * sizeof(Rec), 0, 0, 0, &vb, NULL)); CHECK(vb->Lock(0, 0, &v, 0));
    XMemCpyStreaming_WriteCombined(v, p, stars * sizeof(Rec)); vb->Unlock(); p += stars * sizeof(Rec); assets.bytes += (stars + WAR * 3) * sizeof(Rec);
    cube = loadCubeDXT5(p, n, levels, assets); if (p != file + size) die("sky.bin layout"); XPhysicalFree(file);

    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT16_4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &decl)); war.create(WAR);
    CHECK(dev->CreateVertexShader(g_sky_vs, &skyVS)); CHECK(dev->CreatePixelShader(g_sky_ps, &skyPS));
    CHECK(dev->CreateVertexShader(g_sky_star_vs, &starVS)); CHECK(dev->CreateVertexShader(g_sky_star_jump_vs, &jumpVS)); CHECK(dev->CreatePixelShader(g_sky_star_ps, &starPS));
    CHECK(dev->CreateVertexShader(g_sky_sun_vs, &sunVS)); CHECK(dev->CreatePixelShader(g_sky_sun_ps, &sunPS));
    static const float at[WORLDS][2] = { { .31f, .085f }, { .43f, .80f }, { .36f, .88f }, { .43f, .74f }, { .40f, .09f } };   // open sky beside each world, clear of the interface
    for (int i = 0; i < WORLDS; i++) { const Cam c = shotCam(kShots[i], i, 0); front[i] = norm(add(c.f, add(mul(c.r, (at[i][0] * 2 - 1) * c.th * kAspect), mul(c.u, (1 - at[i][1] * 2) * c.th)))); }
}

static float hash(UINT a) { a = (a ^ 61) ^ (a >> 16); a *= 9; a ^= a >> 4; a *= 0x27d4eb2d; a ^= a >> 15; return (a >> 8) * (1.0f / 16777216.0f); }

// Someone else's battle, too far away to have a shape: pinpricks that flare and die.
static void update(const Frame& f)
{
#if defined(TEST_SKY_JUMP) || defined(TEST_SKY_TIME)                                     // tests: hold the camera at one moment
    Director& d = *const_cast<Director*>(f.dir);
#ifdef TEST_SKY_JUMP                                                                    // flight time in thousandths, from the world before TEST_TAB
    if (!d.fl.on) { const int to = d.tab; d.tab = (to + WORLDS - 1) % WORLDS; d.fl.from = d.camera(); d.tab = to; d.fl.on = true; d.fl.kind = JUMP_STD; d.fl.side = 1; d.fl.rate = 0; d.fl.t = TEST_SKY_JUMP * .001f; }
#endif
#ifdef TEST_SKY_TIME                                                                    // director time in milliseconds
    d.time = TEST_SKY_TIME * .001f - .1f;
#endif
#endif
    Rec* v = war.lock();
    for (int w = 0; w < WORLDS; w++)
    {
        const V3 n = front[w], x = norm(cross(n, v3(.2f, 1, .1f))), y = cross(x, n);
        for (int i = 0; i < FLASHES; i++)
        {
            const UINT id = w * 64 + i; const float period = 1.1f + 3.4f * hash(id * 7 + 3), q = f.time / period + hash(id * 7 + 5); const UINT turn = (UINT)q, key = (id * 8191 + turn) * 16;
            const float age = (q - turn) * period, fade = .07f + .30f * hash(key + 1) * hash(key + 2), a = hash(key + 3) * 6.2832f, s = hash(key + 4) * .030f;
            const float big = hash(key + 5), light = (.35f + 5.5f * big * big * big * big) * sat(age * 30) * expf(-age / fade), heat = expf(-age / (fade * .8f));
            const V3 d = norm(add(n, add(mul(x, cosf(a) * s), mul(y, sinf(a) * s * .4f)))); Rec r;
            r.x = (SHORT)(d.x * 32767); r.y = (SHORT)(d.y * 32767); r.z = (SHORT)(d.z * 32767); r.r = (SHORT)((1.8f + .7f * big) * 4095);
            r.c[0] = XMConvertFloatToHalf(light); r.c[1] = XMConvertFloatToHalf(light * lerp(.48f, .86f, heat)); r.c[2] = XMConvertFloatToHalf(light * lerp(.20f, .66f, heat)); r.c[3] = 0;
            *v++ = r;
        }
    }
    war.unlock();
}

static void draw(const Frame& f)
{
    const Cam& c = f.cam; const float half[4] = { W * .5f, H * .5f, 2.0f / W, 2.0f / H };
    float prev[12] = { 0 }, streak[4] = { 0, 110, .010f, 0 }, soft = 0;
    if (f.moving)
    {   // post blurs the picture with 6 reads along the same movement; each star only has to fill the gap between two reads
        const Cam& o = f.prev; const float sx = 1 / (o.th * kAspect), sy = 1 / o.th, turn = dot(o.f, c.f); const V3 m = mul(sub(c.pos, o.pos), 1 / 11.0f);      // like post, the sky counts as 11 away
        const float rows[12] = { o.r.x * sx, o.r.y * sx, o.r.z * sx, dot(o.r, m) * sx, o.u.x * sy, o.u.y * sy, o.u.z * sy, dot(o.u, m) * sy, o.f.x, o.f.y, o.f.z, dot(o.f, m) }; memcpy(prev, rows, sizeof prev);
        streak[0] = f.shutter / 6 * 1.4f; soft = sqrtf(max(0.0f, 2 - 2 * turn)) / c.th * (H * .5f);
    }

    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    const float ray[20] = { c.f.x, c.f.y, c.f.z, 0, c.r.x * c.th * kAspect, c.r.y * c.th * kAspect, c.r.z * c.th * kAspect, 0, c.u.x * c.th, c.u.y * c.th, c.u.z * c.th, 0, half[0], half[1], half[2], half[3], f.sun.x, f.sun.y, f.sun.z, 0 };
    float seen = 1;                                                                     // how much of the sun's disc the planets leave
    for (int i = 0; i < WORLDS; i++) { const V3 o = sub(kPlanets[i].C, c.pos); const float D = len(o), b = dot(o, f.sun) / D; if (b > 0 && D > kPlanets[i].R) seen *= sat((acosf(min(b, 1.0f)) - asinf(kPlanets[i].R / D)) / .02f + .5f); }
    const float haze = .35f + .65f * seen, red = .55f + .45f * seen, skyC[8] = { range, range, range, 0, haze, .72f * haze, .5f * haze, 0 };
    dev->SetVertexShader(skyVS); dev->SetPixelShader(skyPS); dev->SetVertexShaderConstantF(4, ray, 5); dev->SetPixelShaderConstantF(2, skyC, 2);
    float bias = min(4.0f, logf(1 + soft * .35f) * 1.4427f);                            // the band softens while it rushes past
    dev->SetTexture(0, cube); dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_MIPMAPLODBIAS, *(DWORD*)&bias);
    dev->DrawPrimitive(D3DPT_RECTLIST, 0, 1);
    bias = 0; dev->SetSamplerState(0, D3DSAMP_MIPMAPLODBIAS, *(DWORD*)&bias); dev->SetTexture(0, NULL);

    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
    dev->SetVertexDeclaration(decl); dev->SetVertexShader(streak[0] > 0 ? jumpVS : starVS); dev->SetPixelShader(starPS);
    dev->SetVertexShaderConstantF(4, prev, 3); dev->SetVertexShaderConstantF(7, half, 1); dev->SetVertexShaderConstantF(8, streak, 1);
    const float view = atanf(c.th * sqrtf(1 + kAspect * kAspect)); UINT from = 0, run = 0;
    for (UINT i = 0; i <= cells; i++)                                                   // neighbours in the buffer share a draw, up to the 65535 vertices one draw may have
    {
        const bool in = i < cells && acosf(max(-1.0f, min(1.0f, dot(cell[i].c, c.f)))) < view + cell[i].rad;
        if (run && (!in || run + cell[i].count > 16000)) { dev->SetStreamSource(0, vb, from * sizeof(Rec), sizeof(Rec)); dev->DrawPrimitive(D3DPT_QUADLIST, 0, run); run = 0; }
        if (in) { if (!run) from = cell[i].first; run += cell[i].count; }
    }
    war.bind(0); dev->DrawPrimitive(D3DPT_QUADLIST, 0, WAR);

    if (seen > 0 && dot(f.sun, c.f) > .25f)
    {
        const V3 s = f.sun, x = mul(norm(cross(s, v3(0, 1, 0))), .13f), y = mul(norm(cross(x, s)), .13f);
        const float axis[12] = { s.x, s.y, s.z, 0, x.x, x.y, x.z, 0, y.x, y.y, y.z, 0 }, col[4] = { 2.6f * seen, 2.0f * seen * red, 1.5f * seen * red * red, 0 };
        dev->SetVertexShader(sunVS); dev->SetPixelShader(sunPS); dev->SetVertexShaderConstantF(4, axis, 3); dev->SetPixelShaderConstantF(2, col, 1);
        dev->DrawPrimitive(D3DPT_QUADLIST, 0, 1);
    }
}
}
