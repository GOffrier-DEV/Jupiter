// Turns the HDR scene texture into the 10-bit picture: bloom at three scales, then one pass through a baked colour table with grain and dither.
// Leaves postRT bound so the HUD can draw over it.
//   scene 1280x720 -> bright 320x180 -> three Gaussians (sigma about 6, 18 and 50 pixels, the wide ones a little wider than tall), each made from the one before
//   -> mix 320x180 (rgb = bloom, a = exposure * vignette) -> postRT. 8 small resolves, 0.29 screens of 64-bit pixels in total.
//   Dust, lens streaks and the metered exposure all ride in the mix texture, so they cost no full-screen pass. Jumps add a 640x360 motion blur.
// EDRAM: postRT keeps tiles 0-719, the one bloom target sits behind it; the scene's own targets are finished and get overwritten.
// Test flags: TEST_POST replaces the scene with known content, POST_CLEAN turns grain and dither off, POST_TABLE=1 uses the prototype's grade, POST_NOBLOOM.
#pragma once
#include "post_vs.h"
#include "post_ps.h"
#include "post_down_ps.h"
#include "post_blur_ps.h"
#include "post_wide_ps.h"
#include "post_mix_ps.h"
#include "post_size_ps.h"
#include "post_jump_ps.h"
#include "post_streak_ps.h"
#include "post_air_ps.h"
#include "post_smear_ps.h"
#include "post_meter_ps.h"
#include "post_iris_ps.h"
#ifdef TEST_POST
#include "post_test_ps.h"
#endif
#ifndef POST_TABLE
#define POST_TABLE 0
#endif
namespace post
{
#ifndef AIR_GAIN
#define AIR_GAIN .9f                             // the prototype used .18, which cannot be seen here
#endif
#ifndef STREAK_GAIN
#define STREAK_GAIN .35f
#define STREAK_CUT .6f
#endif
enum { BW = W / 4, BH = H / 4 };
// Scene brightness each world is filmed at. The prototype's iris settled at 1.05 * 1.35 = 1.42 almost everywhere and lower when Games' lit ring fills the frame.
static const float kExposure[WORLDS] = { 1.20f, 1.35f, 1.40f, 1.40f, 1.42f };
static D3DVertexShader* vs; static D3DPixelShader *ps, *psDown, *psBlur, *psWide, *psMix;
static D3DSurface* bloomRT; static D3DTexture *wide[2][3], *grain; static D3DVolumeTexture* grade;   // wide[0] = half-done passes, wide[1] = results
enum { AIR = 1, STREAK = 2, IRIS = 4, SMEAR = 8 }; static UINT parts = 15;                // switched off one by one by the benchmark
static D3DPixelShader *psJump, *psStreak, *psAir, *psSmear, *psMeter, *psIris, *psSize; static D3DSurface* flatRT; static D3DTexture* flat; static D3DSurface* smearRT; static D3DVolumeTexture* dust;
static D3DTexture *depth, *smear, *air[2], *streak[2], *meter, *iris[2];
static D3DTexture *bright, sceneView; static float exposure; static bool irisReady; static UINT grainSize;

// Clumpy dust that repeats every 32 texels: value noise squared, broken up by finer noise.
static float lattice(int x, int y, int z, int n) { unsigned h = (unsigned)(x % n) * 73856093u ^ (unsigned)(y % n) * 19349663u ^ (unsigned)(z % n) * 83492791u ^ (unsigned)n * 2654435761u; h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return (h & 0xffff) / 65535.0f; }
static float smooth(float x, float y, float z, int n)
{
    const int i = (int)x, j = (int)y, k = (int)z; float f[3] = { x - i, y - j, z - k }, r = 0; for (int a = 0; a < 3; a++) f[a] = f[a] * f[a] * (3 - 2 * f[a]);
    for (int c = 0; c < 8; c++) r += lattice(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2), n) * (c & 1 ? f[0] : 1 - f[0]) * (c & 2 ? f[1] : 1 - f[1]) * (c & 4 ? f[2] : 1 - f[2]);
    return r;
}
static void makeDust()
{
    enum { N = 32 }; BYTE* v = new BYTE[N * N * N], *p = v; UINT base, mip;
    for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { const float a = smooth(x / 4.0f, y / 4.0f, z / 4.0f, 8), b = smooth(x / 2.0f, y / 2.0f, z / 2.0f, 16); *p++ = (BYTE)(255 * sat(a * a * (.4f + b) / 1.4f)); }
    dust = new D3DVolumeTexture; XGSetVolumeTextureHeaderEx(N, N, N, 1, 0, D3DFMT_L8, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, dust, &base, &mip); BYTE* mem = place(dust, base, mip, assets);
    XGTileVolumeTextureLevel(N, N, N, 0, XGGetGpuFormat(D3DFMT_L8), XGIsPackedTexture(dust) ? 0 : XGTILE_NONPACKED, mem, NULL, v, N, N * N, NULL); XGOffsetResourceAddress(dust, mem); delete[] v;
}

static void load()
{
    CHECK(dev->CreateVertexShader(g_post_vs, &vs)); CHECK(dev->CreatePixelShader(g_post_ps, &ps)); CHECK(dev->CreatePixelShader(g_post_down_ps, &psDown));
    CHECK(dev->CreatePixelShader(g_post_blur_ps, &psBlur)); CHECK(dev->CreatePixelShader(g_post_wide_ps, &psWide)); CHECK(dev->CreatePixelShader(g_post_mix_ps, &psMix));
    D3DSURFACE_PARAMETERS sp; ZeroMemory(&sp, sizeof sp); sp.Base = XGSurfaceSize(outW, outH, D3DFMT_A2B10G10R10, D3DMULTISAMPLE_NONE);
    if (sp.Base + XGSurfaceSize(BW, BH, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE) > GPU_EDRAM_TILES) die("bloom does not fit EDRAM");
    CHECK(dev->CreateRenderTarget(BW, BH, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE, 0, FALSE, &bloomRT, &sp));
    CHECK(dev->CreateTexture(BW, BH, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &bright, NULL));   // the _EXPAND formats are the half floats that can be filtered
    for (int i = 0; i < 2; i++) for (int l = 0; l < 3; l++) CHECK(dev->CreateTexture(BW >> l, BH >> l, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &wide[i][l], NULL));

    CHECK(dev->CreatePixelShader(g_post_jump_ps, &psJump)); CHECK(dev->CreatePixelShader(g_post_streak_ps, &psStreak)); CHECK(dev->CreatePixelShader(g_post_air_ps, &psAir));
    CHECK(dev->CreatePixelShader(g_post_smear_ps, &psSmear)); CHECK(dev->CreatePixelShader(g_post_meter_ps, &psMeter)); CHECK(dev->CreatePixelShader(g_post_iris_ps, &psIris));
    if (sp.Base + XGSurfaceSize(W / 2, H / 2, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE) > GPU_EDRAM_TILES) die("smear does not fit EDRAM");
    CHECK(dev->CreateRenderTarget(W / 2, H / 2, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE, 0, FALSE, &smearRT, &sp));   // same tiles as the bloom target, never at the same time
    CHECK(dev->CreateTexture(W, H, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24FS8, 0, &depth, NULL)); CHECK(dev->CreateTexture(W / 2, H / 2, 1, 0, D3DFMT_A16B16G16R16, 0, &smear, NULL));
    CHECK(dev->CreateTexture(32, 32, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &meter, NULL));
    for (int i = 0; i < 2; i++) { CHECK(dev->CreateTexture(BW / 2, BH / 2, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &air[i], NULL)); CHECK(dev->CreateTexture(BW / 2, BH / 2, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &streak[i], NULL)); CHECK(dev->CreateTexture(32, 32, 1, 0, D3DFMT_A16B16G16R16F_EXPAND, 0, &iris[i], NULL)); }
    makeDust();
    if (outW != W || outH != H) { ZeroMemory(&sp, sizeof sp); CHECK(dev->CreateRenderTarget(W, H, D3DFMT_A2B10G10R10, D3DMULTISAMPLE_NONE, 0, FALSE, &flatRT, &sp)); CHECK(dev->CreateTexture(W, H, 1, 0, D3DFMT_A2B10G10R10, 0, &flat, NULL)); CHECK(dev->CreatePixelShader(g_post_size_ps, &psSize)); }   // another size: finished at 1280x720 first, then scaled by a pass that reads 32 bits a pixel. Scaling the 64 bit scene inside the last pass made the dashboard miss refreshes at 1080p

    DWORD size; BYTE* file = readFile("game:\\media\\grade.bin", size); const DWORD* h = (const DWORD*)file; const UINT n = h[1], bytes = n * n * n * 8; grainSize = h[3];
    if (h[0] != 'GRD1' || n != 32 || POST_TABLE >= h[2] || size != 16 + h[2] * bytes + grainSize * grainSize * 4) die("grade.bin layout");
    const BYTE* p = file + 16 + POST_TABLE * bytes; UINT base, mip;
    grade = new D3DVolumeTexture; XGSetVolumeTextureHeaderEx(n, n, n, 1, 0, D3DFMT_A16B16G16R16, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, grade, &base, &mip);
    BYTE* mem = place(grade, base, mip, assets);
    XGTileVolumeTextureLevel(n, n, n, 0, XGGetGpuFormat(D3DFMT_A16B16G16R16), XGIsPackedTexture(grade) ? 0 : XGTILE_NONPACKED, mem, NULL, p, n * 8, n * n * 8, NULL);
    XGOffsetResourceAddress(grade, mem);
#ifdef POST_CLEAN
    memset(file + 16 + h[2] * bytes, 128, grainSize * grainSize * 4);
#endif
    p = file + 16 + h[2] * bytes; grain = new D3DTexture; XGSetTextureHeaderEx(grainSize, grainSize, 1, 0, D3DFMT_A8B8G8R8, 0, 0, 0, XGHEADER_CONTIGUOUS_MIP_OFFSET, 0, grain, &base, &mip);
    mem = place(grain, base, mip, assets);
    XGTileTextureLevel(grainSize, grainSize, 0, XGGetGpuFormat(D3DFMT_A8B8G8R8), XGIsPackedTexture(grain) ? 0 : XGTILE_NONPACKED, mem, NULL, p, grainSize * 4, NULL);
    XGOffsetResourceAddress(grain, mem); XPhysicalFree(file);
}

static void bar(int y, float frac, D3DCOLOR col)                                        // drawn with clears: no shader, no text
{
    const int w = (int)(400 * (frac > 1.5f ? 1.5f : frac));
    D3DRECT r = { 128, y, 128 + (w > 1 ? w : 1), y + 6 }, tick = { 528, y - 2, 530, y + 8 };
    dev->Clear(1, &r, D3DCLEAR_TARGET, col, 0, 0); dev->Clear(1, &tick, D3DCLEAR_TARGET, 0xffffffff, 0, 0);
}
static void bind(UINT s, D3DBaseTexture* t, D3DTEXTUREFILTERTYPE filter, D3DTEXTUREADDRESS address)
{
    dev->SetTexture(s, t); dev->SetSamplerState(s, D3DSAMP_MINFILTER, filter); dev->SetSamplerState(s, D3DSAMP_MAGFILTER, filter); dev->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(s, D3DSAMP_ADDRESSU, address); dev->SetSamplerState(s, D3DSAMP_ADDRESSV, address); dev->SetSamplerState(s, D3DSAMP_ADDRESSW, address);
}
static void pass(D3DPixelShader* shader, UINT w, UINT h, D3DTexture* to)                // one full rectangle, then out of EDRAM
{
    const D3DVIEWPORT9 v = { 0, 0, w, h, 0, 1 }; const D3DRECT r = { 0, 0, w, h };
    dev->SetViewport(&v); dev->SetPixelShader(shader); dev->DrawPrimitive(D3DPT_RECTLIST, 0, 1);
    if (to) dev->Resolve(D3DRESOLVE_RENDERTARGET0, &r, to, NULL, 0, 0, NULL, 0, 0, NULL);
}
// One direction of a Gaussian. dx, dy = distance between samples in uv, sigma in samples. The narrow kernel reads two texels per fetch, the wide one skips
// texels, which is safe because its source is already blurred. The weights are lowered to reach zero just past the last sample: no visible edge.
static void blur(D3DTexture* from, D3DTexture* to, UINT w, UINT h, float dx, float dy, float sigma, bool narrow, D3DPixelShader* shader = NULL)
{
    float k[7][4]; const int n = narrow ? 2 : 6, texels = narrow ? 4 : 6; float g[7], sum = 0; const float floor_ = expf(-.5f * (texels + 1) * (texels + 1) / (sigma * sigma));
    for (int i = 0; i <= texels; i++) { g[i] = expf(-.5f * i * i / (sigma * sigma)) - floor_; sum += i ? 2 * g[i] : g[i]; }
    k[0][0] = k[0][1] = k[0][3] = 0; k[0][2] = g[0] / sum;
    for (int i = 1; i <= n; i++)
    {
        float d = (float)i, q = g[i]; if (narrow) { const float a = g[2 * i - 1], b = g[2 * i]; q = a + b; d = 2 * i - 1 + b / q; }
        k[i][0] = dx * d; k[i][1] = dy * d; k[i][2] = q / sum; k[i][3] = 0;
    }
    bind(0, from, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); dev->SetPixelShaderConstantF(0, k[0], n + 1); pass(shader ? shader : narrow ? psBlur : psWide, w, h, to);
}

#ifdef TEST_POST
static void testScene(const Frame& f)                                                   // draws over the finished scene: 1440 of 2048 EDRAM tiles, test builds only
{
    static D3DSurface* rt; static D3DPixelShader* psTest;
    if (!rt) { D3DSURFACE_PARAMETERS sp; ZeroMemory(&sp, sizeof sp); CHECK(dev->CreateRenderTarget(W, H, D3DFMT_A16B16G16R16F, D3DMULTISAMPLE_NONE, 0, FALSE, &rt, &sp)); CHECK(dev->CreatePixelShader(g_post_test_ps, &psTest)); }
    const float k[4] = { f.time, 0, 0, 0 }; dev->SetRenderTarget(0, rt); dev->SetPixelShaderConstantF(0, k, 1); pass(psTest, W, H, scene);
}
#endif

static void resolveDepth()                                                              // inside tiling, once per tile, before EndTiling clears it
{
    for (int i = 0; i < 2; i++) { dev->SetPredication(D3DPRED_TILE(i)); dev->Resolve(D3DRESOLVE_DEPTHSTENCIL | D3DRESOLVE_FRAGMENT0, NULL, depth, NULL, 0, 0, NULL, 0, 0, NULL); }
    dev->SetPredication(0);
}
static void lens(float* k, const Cam& c) { const float x = c.th * kAspect, y = c.th; const float v[12] = { c.r.x * x, c.r.y * x, c.r.z * x, 0, c.u.x * y, c.u.y * y, c.u.z * y, 0, c.f.x, c.f.y, c.f.z, 0 }; memcpy(k, v, sizeof v); }

static void render(const Frame& f, float gpuMs, bool dropped, bool stats)
{
    const float target = kExposure[f.world]; const float s = 1 - expf(-f.dt * 2.2f);     // the iris: slow, never reads the picture back
    exposure = exposure > 0 ? exposure + (target - exposure) * s : target;

    dev->SetDepthStencilSurface(NULL); dev->SetRenderTarget(0, bloomRT);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); dev->SetRenderState(D3DRS_HALFPIXELOFFSET, TRUE);
    dev->SetVertexShader(vs);
#ifdef TEST_POST
    testScene(f); dev->SetRenderTarget(0, bloomRT);
#endif

    // the same memory as the scene, read through the filterable format; copied every frame so that Direct3D's cache bookkeeping comes along
    sceneView = *scene; sceneView.Format.DataFormat = GPUTEXTUREFORMAT_16_16_16_16_EXPAND;
    const float two[4] = { 2.0f / W, 2.0f / H, 0, 0 }; dev->SetPixelShaderConstantF(0, two, 1);
    bind(0, &sceneView, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); pass(psDown, BW, BH, bright);

    const float x = 4.0f / W, y = 4.0f / H;                                             // one bloom pixel
    blur(bright,     wide[0][0], BW, BH, x, 0, 1.7f, true);              blur(wide[0][0], wide[1][0], BW, BH, 0, y, 1.6f, true);
    blur(wide[1][0], wide[0][1], BW / 2, BH / 2, 2.2f * x, 0, 2.3f, false); blur(wide[0][1], wide[1][1], BW / 2, BH / 2, 0, 2 * y, 2.2f, false);
    blur(wide[1][1], wide[0][2], BW / 4, BH / 4, 7.5f * x, 0, 2.3f, false); blur(wide[0][2], wide[1][2], BW / 4, BH / 4, 0, 5.5f * y, 2.3f, false);

    const Cam& c = f.cam; const Planet& P = kPlanets[f.world]; const V3 rel = mul(sub(c.pos, P.C), 1 / P.R); float a[28]; lens(a, c);
    if (parts & AIR)
    {
        const float gain = AIR_GAIN * settings::dust(), sun = gain * .0052f * 1.4f, all = gain * .0009f * 1.4f;     // 1.4 undoes the scaling in makeDust
        const float v[16] = { rel.x, rel.y, rel.z, kNear / P.R, kSunColor[0] * sun, kSunColor[1] * .74f * sun, kSunColor[2] * .55f * sun, f.time * .0007f, P.bounce.x * all, P.bounce.y * all, P.bounce.z * all, 0, f.sun.x, f.sun.y, f.sun.z, 0 };
        memcpy(a + 12, v, sizeof v); dev->SetPixelShaderConstantF(0, a, 7);
        bind(0, depth, D3DTEXF_POINT, D3DTADDRESS_CLAMP); bind(1, dust, D3DTEXF_LINEAR, D3DTADDRESS_WRAP); bind(3, grain, D3DTEXF_POINT, D3DTADDRESS_WRAP); pass(psAir, BW / 2, BH / 2, air[0]);
        blur(air[0], air[1], BW / 2, BH / 2, 2 * x, 0, 1.5f, true); blur(air[1], air[0], BW / 2, BH / 2, 0, 2 * y, 1.5f, true);
    }
    if (parts & STREAK)
    {
        const float cut[4] = { STREAK_CUT, 0, 0, 0 }; dev->SetPixelShaderConstantF(7, cut, 1);
        blur(wide[1][0], streak[0], BW / 2, BH / 2, .006f, 0, 2.6f, false, psStreak); blur(streak[0], streak[1], BW / 2, BH / 2, .022f, 0, 2.6f, false);
    }
    if (parts & IRIS)
    {
        static int now; const float rate[4] = { irisReady ? 1 - expf(-f.dt * 1.6f) : 1, 0, 0, 0 }; irisReady = true;
        bind(0, &sceneView, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); pass(psMeter, 32, 32, meter);
        bind(0, meter, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); bind(1, iris[now], D3DTEXF_POINT, D3DTADDRESS_CLAMP); dev->SetPixelShaderConstantF(0, rate, 1); pass(psIris, 32, 32, iris[now ^ 1]);
        now ^= 1; bind(3, iris[now], D3DTEXF_POINT, D3DTADDRESS_CLAMP);
    } else bind(3, iris[0], D3DTEXF_POINT, D3DTADDRESS_CLAMP);

    // a tight core, a glow, a veil. The core is redder: light that went through the emulsion and came back.
    const float sg = parts & STREAK ? STREAK_GAIN * settings::dust() : 0;
    float m[16] = { .115f, .092f, .080f, exposure,  .100f, .090f, .084f, 0,  .098f, .092f, .090f, 0,  .75f * sg, .85f * sg, sg, parts & IRIS ? 1.0f : 0.0f };
#ifdef POST_NOBLOOM
    for (int i = 0; i < 12; i++) if (i != 3) m[i] = 0;
#endif
    dev->SetPixelShaderConstantF(0, m, 4); bind(4, parts & AIR ? (D3DBaseTexture*)air[0] : NULL, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); bind(5, streak[1], D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
    for (int i = 0; i < 3; i++) bind(i, wide[1][i], D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
    pass(psMix, BW, BH, bright);                                                        // the bright pass is no longer needed: reuse it

    // Jump motion blur. The snap is a cut, not a movement, so the frame that crosses it stays sharp.
    const bool jumping = (parts & SMEAR) && f.moving;
    if (jumping)
    {
        const Cam& b = f.prev; const V3 move = sub(c.pos, b.pos); const float px = 1 / (b.th * kAspect), py = 1 / b.th;
        const float v[16] = { move.x, move.y, move.z, f.shutter, b.r.x * px, b.r.y * px, b.r.z * px, 0, b.u.x * py, b.u.y * py, b.u.z * py, 0, b.f.x, b.f.y, b.f.z, 0 };
        lens(a, c); memcpy(a + 12, v, sizeof v); dev->SetRenderTarget(0, smearRT); dev->SetPixelShaderConstantF(0, a, 7);
        bind(0, &sceneView, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); bind(1, depth, D3DTEXF_POINT, D3DTADDRESS_CLAMP); bind(3, grain, D3DTEXF_POINT, D3DTADDRESS_WRAP); pass(psSmear, W / 2, H / 2, smear);
        bind(4, smear, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
    }

    dev->SetRenderTarget(0, flatRT ? flatRT : postRT);
    const UINT r = (UINT)(f.time * 24) * 2654435761u;                                   // new grain 24 times a second, moved by whole texels
    float g[4] = { (float)(r >> 24) / grainSize, (float)(r >> 12 & 255) / grainSize, (float)W / grainSize, (float)H / grainSize }; dev->SetPixelShaderConstantF(0, g, 1);
    bind(0, scene, D3DTEXF_POINT, D3DTADDRESS_CLAMP); bind(1, bright, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
    bind(2, grade, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); bind(3, grain, D3DTEXF_POINT, D3DTADDRESS_WRAP);
    pass(jumping ? psJump : ps, W, H, flat); if (flatRT) { dev->SetRenderTarget(0, postRT); bind(0, flat, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); pass(psSize, outW, outH, NULL); }
    for (int i = 0; i < 6; i++) dev->SetTexture(i, NULL);
    dev->SetRenderState(D3DRS_HALFPIXELOFFSET, FALSE);
    if (stats) bar(640, gpuMs / 16.667f, dropped ? 0xffff2010 : gpuMs > 14.5f ? 0xffffb020 : 0xff40c060);  // white tick = 16.67 ms
}
}
