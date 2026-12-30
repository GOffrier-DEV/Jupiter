// See lace.h. The passes write with memory export from vertex shaders, as own/gpu does: no render target, no EDRAM, nothing that Jupiter has drawn is touched
#ifdef LACE_TEST
#include <xtl.h>
#else
#include "jupiter_plugin.h"
#include "jupiter_d3d.h"
#endif
#include <xgraphics.h>
#include "lace.h"
#include "bw_planar.h"
#include "bw_luma0.h"
#include "bw_luma1.h"
#include "bw_chroma0.h"
#include "bw_chroma1.h"
#include "bw_planar_in.h"
#include "bw_luma0_in.h"
#include "bw_luma1_in.h"
#include "bw_chroma0_in.h"
#include "bw_chroma1_in.h"
#include "bw_planar_out.h"
#include "bw_tall_out.h"
#include "bw_planar_bob.h"
#include "bw_tall_bob.h"
#include "bw_nothing.h"
struct Made { BYTE* p; DWORD size; D3DVertexBuffer vb; D3DTexture t[2]; float inv[4]; };      // two in turn: the GPU may still draw from the one before
static D3DDevice* dev; struct Pass { D3DVertexShader *all, *in; }; static Pass planar, luma[2], chroma[2];      // in: without the tests for the edges of the picture
static D3DPixelShader *planarOut, *tallOut, *planarBob, *tallBob, *nothing; static Made made[2]; static int now, id, field; static bool good, off, bobs; static DWORD fence;
void filmColours(int matrix, int full, float m[3][4])
{
    const float kr = matrix == 709 ? .2126f : .299f, kb = matrix == 709 ? .0722f : .114f, kg = 1 - kr - kb, ys = full ? 1 : 255 / 219.0f, cs = full ? 1 : 255 / 224.0f, y0 = full ? 0 : 16 / 255.0f, c0 = 128 / 255.0f, r = 2 * (1 - kr) * cs, b = 2 * (1 - kb) * cs, g1 = -2 * (1 - kb) * kb / kg * cs, g2 = -2 * (1 - kr) * kr / kg * cs;
    const float v[3][4] = { { ys, 0, r, -ys * y0 - r * c0 }, { ys, g1, g2, -ys * y0 - (g1 + g2) * c0 }, { ys, b, 0, -ys * y0 - b * c0 } }; memcpy(m, v, sizeof v);
}
template <class T> static void drop(T*& p) { if (p) p->Release(); p = NULL; }
static void drop(Pass& p) { drop(p.all); drop(p.in); } static bool make(Pass& p, const DWORD* all, const DWORD* in) { return SUCCEEDED(dev->CreateVertexShader(all, &p.all)) && SUCCEEDED(dev->CreateVertexShader(in, &p.in)); }
int laceBytes() { return made[0].size + made[1].size; }
void laceShut()
{
    if (!dev) return; bool idle = true; if (fence) { const DWORD t = GetTickCount(); while (dev->IsFencePending(fence) && GetTickCount() - t < 1000) Sleep(1); idle = !dev->IsFencePending(fence); } fence = 0;
    drop(planar); for (int i = 0; i < 2; i++) { drop(luma[i]); drop(chroma[i]); if (made[i].p && idle) XPhysicalFree(made[i].p); made[i].p = NULL; made[i].size = 0; } drop(planarOut); drop(tallOut); drop(planarBob); drop(tallBob); drop(nothing); dev = NULL; good = false;      // a GPU that hangs keeps its memory
}
bool laceOpen(D3DDevice* d)
{
    dev = d; now = 0; id = field = -1; good = off = bobs = false; fence = 0;
    if (make(planar, g_bw_planar, g_bw_planar_in) && make(luma[0], g_bw_luma0, g_bw_luma0_in) && make(luma[1], g_bw_luma1, g_bw_luma1_in) && make(chroma[0], g_bw_chroma0, g_bw_chroma0_in) && make(chroma[1], g_bw_chroma1, g_bw_chroma1_in) && SUCCEEDED(d->CreatePixelShader(g_bw_planar_out, &planarOut)) && SUCCEEDED(d->CreatePixelShader(g_bw_tall_out, &tallOut)) && SUCCEEDED(d->CreatePixelShader(g_bw_planar_bob, &planarBob)) && SUCCEEDED(d->CreatePixelShader(g_bw_tall_bob, &tallBob)) && SUCCEEDED(d->CreatePixelShader(g_bw_nothing, &nothing))) return true;
    laceShut(); return false;
}
static bool room(Made& m, DWORD size)                                        // no memory, or a film whose pictures grow: it plays on without
{
    if (m.p && m.size >= size) return true; if (off || m.p) { off = true; return false; } size = (size + 4095) & ~4095u; m.p = (BYTE*)XPhysicalAlloc(size, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!m.p) { off = true; return false; } m.size = size; XGSetVertexBufferHeader(size, 0, D3DPOOL_DEFAULT, 0, &m.vb); XGOffsetResourceAddress(&m.vb, m.p); return true;
}
static void linear(D3DTexture* t, void* p, int w, int h, int pitch, int whole) { ZeroMemory(t, sizeof *t); XGSetTextureHeaderEx(w, h, 1, 0, (D3DFORMAT)(6 | whole << 17 | 0x688 << 18), 0, 0, 0, 0, pitch, t, NULL, NULL); XGOffsetResourceAddress(t, p); }      // 4 samples a texel, x = the first byte; whole: 0 to 255
static void constant(UINT r, double a, double b, double c, double d) { const float v[4] = { (float)a, (float)b, (float)c, (float)d }; dev->SetVertexShaderConstantF(r, v, 1); }
static void target(void* p, DWORD texels) { GPU_MEMEXPORT_STREAM_CONSTANT c; GPU_SET_MEMEXPORT_STREAM_CONSTANT(&c, p, texels, SURFACESWAP_LOW_RED, GPUSURFACENUMBER_UINTEGER, GPUCOLORFORMAT_8_8_8_8, GPUENDIAN128_NONE); dev->SetVertexShaderConstantF(0, (float*)&c, 1); }
// one plane: w texels a row, h rows of n lines to make; first, line: where it begins in the source; to, step: in what is made; tall: height of the plane in lines. Rows with a line less than 4 from the top or the bottom, and pictures without neighbours, take the long shader
static float how[4]; static void rows(D3DVertexShader* s, int w, int from, int to) { if (to <= from) return; constant(3, how[0], how[1], 0, from); dev->SetVertexShader(s); dev->DrawVertices(D3DPT_POINTLIST, 0, w * (to - from)); }
static void plane(const Pass& s, int n, int w, int h, int first, int line, int to, int step, int miss, int tall)
{
    constant(1, w, 1.0 / w, first, line); constant(2, to, step, miss, tall); const int a = 4 / n + (n == 8), b = min(h, (tall - 4) / n); if (how[0] || b <= a) { rows(s.all, w, 0, h); return; }
    rows(s.all, w, 0, a); rows(s.in, w, a, b); rows(s.all, w, b, h);
}
bool lacePass(const FilmPicture& q, bool bob)
{
    if (bobs != bob) { bobs = bob; id = -1; } if (bob && q.lace && dev) return good = true;
    if (!q.lace || !dev || off) { id = -1; return good = false; } if (id == q.id && field == q.field) return good; id = q.id; field = q.field; good = false;
    const int k = now ^ 1, miss = q.miss, wide = (q.step + 255) & ~255, half = q.h / 2, cr = q.ch / 2, W = q.mbw * 16, WC = q.mbw * 8, sy = (W + 63) & ~63, sc = (WC + 63) & ~63, ty = q.top + q.h, ry = (ty + 7) / 8, rc = (ty / 2 + 3) / 4; const DWORD nY = (sy * ry * 4 + 4095) & ~4095; Made& m = made[k]; if (!room(m, q.gpu ? nY + sc * rc * 4 : wide * (half + cr))) return false; now = k;
    static D3DTexture src[2][3][2]; const bool alone = q.gpu ? !q.tex[1][0] || !q.tex[2][0] : !q.before || !q.after; D3DTexture* t[3][2];
    for (int i = 0; i < 3; i++) if (q.gpu) for (int c = 0; c < 2; c++) { t[i][c] = &src[k][i][c]; *t[i][c] = *(D3DTexture*)q.tex[alone ? 0 : i][c]; t[i][c]->Format.NumFormat = GPUNUMFORMAT_INTEGER; }      // samples 0 to 255, not 0 to 1
    else { const int pitch = q.step * 2, rows = (q.chroma + q.ch + 1) / 2; const BYTE* p = alone || !i ? q.y : i == 1 ? q.before : q.after; linear(&src[k][i][0], (void*)p, pitch / 4, rows, pitch, 1); t[i][0] = &src[k][i][0]; dev->InvalidateGpuCache((void*)p, (pitch * rows + 4095) & ~4095, 0); }
    dev->SetShaderGPRAllocation(0, 112, 16); dev->SetVertexDeclaration(NULL); dev->SetPixelShader(nothing); for (int i = 0; i < 4; i++) { const DWORD s = D3DVERTEXTEXTURESAMPLER0 + i; dev->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
    how[0] = alone; how[1] = (float)(q.step / 4); dev->BeginExport(0, &m.vb, D3DBEGINEXPORT_VERTEXSHADER);
    for (int c = 0; c < (q.gpu ? 2 : 1); c++)
    {
        for (int i = 0; i < 4; i++) dev->SetTexture(D3DVERTEXTEXTURESAMPLER0 + i, t[i == 3 ? q.field ? 2 : 1 : i][c]);
        if (q.gpu) { target(c ? m.p + nY : m.p, c ? sc * rc : sy * ry); if (c) plane(chroma[miss], 4, WC, rc, 0, 0, 0, sc, miss, ty / 2); else plane(luma[miss], 8, W, ry, 0, 0, 0, sy, miss, ty); }
        else { const int e = wide / 4, cw = (q.cw + 3) / 4; target(m.p, e * (half + cr)); plane(planar, 2, (q.w + 3) / 4, half, 0, 0, 0, e, miss, q.h); plane(planar, 2, cw, cr, 0, q.chroma, half * e, e, miss, q.ch); plane(planar, 2, cw, cr, q.step / 8, q.chroma, half * e + q.step / 8, e, miss, q.ch); }
    }
    dev->EndExport(0, &m.vb, 0); for (int i = 0; i < 4; i++) dev->SetTexture(D3DVERTEXTEXTURESAMPLER0 + i, NULL); dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetShaderGPRAllocation(0, 0, 0); fence = dev->InsertFence();      // EndExport: what is drawn from now on sees the new lines
    if (q.gpu) { linear(&m.t[0], m.p, W, ry, sy * 4, 0); linear(&m.t[1], m.p + nY, WC, rc, sc * 4, 0); m.inv[0] = 1.0f / W; m.inv[1] = 1.0f / ry; m.inv[2] = 1.0f / WC; m.inv[3] = 1.0f / rc; }
    else { ZeroMemory(&m.t[0], sizeof m.t[0]); XGSetTextureHeaderEx(wide, half + cr, 1, 0, D3DFMT_LIN_L8, 0, 0, 0, 0, wide, &m.t[0], NULL, NULL); XGOffsetResourceAddress(&m.t[0], m.p); m.inv[0] = 1.0f / wide; m.inv[1] = 1.0f / (half + cr); m.inv[2] = (float)half; }
    return good = true;
}
static void sampling(int i, D3DTEXTUREFILTERTYPE f) { dev->SetSamplerState(i, D3DSAMP_MINFILTER, f); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, f); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
void laceDraw(const FilmPicture& q, float x, float y, float w, float h, LaceQuad quad)
{
    static D3DTexture pic[4]; static int turn; Made& m = made[now]; const float there = (float)(1 - q.miss); float c[8][4]; ZeroMemory(c, sizeof c); filmColours(q.matrix, q.full, &c[2]);
    if (q.gpu)
    {
        const float a[2][4] = { { 1.0f / (q.mbw * 16), 1.0f / (q.mbh * 4 + 8), 1.0f / (q.mbw * 8 + 4), 1.0f / (q.mbh * 4 + 10) }, { (float)q.left, (float)(q.left + q.w - 1), (float)q.top, (float)(q.top + q.h - 1) } }, r[4] = { there, (float)((q.top + q.h) / 2 - 1), 0, 0 }, p[4] = { (float)q.left, (float)q.top, (float)q.w, (float)q.h };
        memcpy(c, a, sizeof a); memcpy(c[5], m.inv, 16); memcpy(c[6], r, 16); memcpy(c[7], p, 16); dev->SetPixelShader(bobs ? tallBob : tallOut); for (int i = 0; i < 2; i++) { dev->SetTexture(i, (D3DTexture*)q.tex[0][i]); dev->SetTexture(2 + i, bobs ? NULL : &m.t[i]); } for (int i = 0; i < 4; i++) sampling(i, D3DTEXF_LINEAR);
    }
    else
    {
        const int wide = q.step * 2, rows = (q.chroma + q.ch + 1) / 2; const float a[2][4] = { { 1.0f / wide, 1.0f / rows, (float)q.step, (float)q.chroma }, { (float)q.w, (float)q.h, (float)q.cw, (float)q.ch } }; memcpy(c, a, sizeof a); memcpy(c[5], m.inv, 16); c[5][3] = there;
        turn = (turn + 1) & 3; D3DTexture* t = &pic[turn]; ZeroMemory(t, sizeof *t); XGSetTextureHeaderEx(wide, rows, 1, 0, D3DFMT_LIN_L8, 0, 0, 0, 0, wide, t, NULL, NULL); XGOffsetResourceAddress(t, (void*)q.y); dev->SetPixelShader(bobs ? planarBob : planarOut); dev->SetTexture(0, t); dev->SetTexture(1, bobs ? NULL : &m.t[0]); sampling(0, D3DTEXF_POINT); sampling(1, D3DTEXF_POINT);
    }
    dev->SetPixelShaderConstantF(0, c[0], 8); quad(x, y, w, h, 1, 1); for (int i = 0; i < 4; i++) dev->SetTexture(i, NULL);
}
