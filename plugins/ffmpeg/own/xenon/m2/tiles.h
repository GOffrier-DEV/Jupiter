// A macroblock is built in a small tile (luma 16 x 16, then 8 rows, in 4:2:2 16, of Cb and Cr side by side), four tiles are written to the picture together, every row once: the L1 cache writes
// everything through, so each separate store costs up to 60 cycles with five threads, while neighbours within 64 bytes join. Needs mc_fast.h and jxv_m2_put / jxv_m2_add
#include "mb_build.h"
#include "mb_residual3.h"                                                  // with mb_kernels.cpp, a file of its own (mb/frozen, tested there)
struct JxM2Tiles { __declspec(align(128)) U px[4][512]; U *y, *cb, *cr; int ys, cs, mask, c422, pad[25]; };                          // the same in patch.py
struct JxM2Mb { const U* src[2][3]; int luma[2], chroma[2], dirs; U *y, *cb, *cr; int ys, cs, x, last, intra, interlaced; short (*block)[64]; const U* kind; const int* index; int c422, split; const U* src2[2][3]; int luma2[2], chroma2[2]; };       // luma, chroma: half-sample position 0..3; dirs: 1 forward, 2 backward; split and the second part: see mb_build.h; the same in patch.py
#define T_(n, w, x, y, g) static void n(U* d, const U* s, int t) { mc4(d, s, 16, t, w ? 16 : 8, w, x, y, g); }
T_(tp16_0, 1, 0, 0, 0) T_(tp16_h, 1, 1, 0, 0) T_(tp16_v, 1, 0, 1, 0) T_(tp16_hv, 1, 1, 1, 0) T_(ta16_0, 1, 0, 0, 1) T_(ta16_h, 1, 1, 0, 1) T_(ta16_v, 1, 0, 1, 1) T_(ta16_hv, 1, 1, 1, 1)
T_(tp8_0, 0, 0, 0, 0) T_(tp8_h, 0, 1, 0, 0) T_(tp8_v, 0, 0, 1, 0) T_(tp8_hv, 0, 1, 1, 0) T_(ta8_0, 0, 0, 0, 1) T_(ta8_h, 0, 1, 0, 1) T_(ta8_v, 0, 0, 1, 1) T_(ta8_hv, 0, 1, 1, 1)
typedef void (*Tp)(U*, const U*, int); static const Tp tileP[2][2][4] = { { { tp16_0, tp16_h, tp16_v, tp16_hv }, { tp8_0, tp8_h, tp8_v, tp8_hv } }, { { ta16_0, ta16_h, ta16_v, ta16_hv }, { ta8_0, ta8_h, ta8_v, ta8_hv } } };
A16 static const U PCB[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 }, PCR[16] = { 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 28, 29, 30, 31 };
static void whole(const JxM2Tiles* t)                                          // all four
{
    const U *a = t->px[0], *b = t->px[1], *c = t->px[2], *e = t->px[3]; U* d = t->y; const int s = t->ys, s2 = 2 * s, s3 = 3 * s;
#define ROW4(o, k) { const V p = __lvx(a, o), q = __lvx(b, o), r = __lvx(c, o), w = __lvx(e, o); __stvx(p, d, k); __stvx(q, d, (k) + 16); __stvx(r, d, (k) + 32); __stvx(w, d, (k) + 48); }
    ROW4(0, 0) ROW4(16, s) ROW4(32, s2) ROW4(48, s3) d += 4 * s; ROW4(64, 0) ROW4(80, s) ROW4(96, s2) ROW4(112, s3) d += 4 * s; ROW4(128, 0) ROW4(144, s) ROW4(160, s2) ROW4(176, s3) d += 4 * s; ROW4(192, 0) ROW4(208, s) ROW4(224, s2) ROW4(240, s3)
    U *u = t->cb, *v = t->cr; const int z = t->cs, z2 = 2 * z, z3 = 3 * z; const V mb = __lvx(PCB, 0), mr = __lvx(PCR, 0);
#define ROWC(o, k) { const V p = __lvx(a, o), q = __lvx(b, o), r = __lvx(c, o), w = __lvx(e, o), b0 = __vperm(p, q, mb), b1 = __vperm(r, w, mb), r0 = __vperm(p, q, mr), r1 = __vperm(r, w, mr); __stvx(b0, u, k); __stvx(b1, u, (k) + 16); __stvx(r0, v, k); __stvx(r1, v, (k) + 16); }
    ROWC(256, 0) ROWC(272, z) ROWC(288, z2) ROWC(304, z3) u += 4 * z; v += 4 * z; ROWC(320, 0) ROWC(336, z) ROWC(352, z2) ROWC(368, z3)
    if (t->c422) { u += 4 * z; v += 4 * z; ROWC(384, 0) ROWC(400, z) ROWC(416, z2) ROWC(432, z3) u += 4 * z; v += 4 * z; ROWC(448, 0) ROWC(464, z) ROWC(480, z2) ROWC(496, z3) }
}
extern "C" void jxv_m2_flush(JxM2Tiles* t)
{
    const int m = t->mask, rows = t->c422 ? 16 : 8; if (!m) return; t->mask = 0; if (m == 15) { whole(t); return; }
    for (int k = 0; k < 4; k++) if (m >> k & 1) { const U* p = t->px[k]; U* d = t->y + 16 * k; for (int i = 0; i < 16; i++, d += t->ys) __stvx(__lvx(p, 16 * i), d, 0); U *u = t->cb + 8 * k, *v = t->cr + 8 * k; for (int i = 0; i < rows; i++, u += t->cs, v += t->cs) { const V r = __lvx(p, 256 + 16 * i); out8(u, 0, r); out8(v, 0, __vsldoi(r, r, 8)); } }
}
// one macroblock's share of the reference lines, as jxv_m2_fetch, for sources of any height: n rows of luma spread over 8 macroblocks, m of chroma over 16
extern "C" void jxv_m2_fetch2(const U* y, const U* cb, const U* cr, int ys, int cs, int x, int n, int m)
{
    const int k = x & 7, c = x & 15; y += jx_m2_ahead; if (n == 16) { y += 2 * k * ys; __dcbt(0, y); __dcbt(ys, y); if (k == 7) __dcbt(2 * ys, y); } else { y += k * ys; __dcbt(0, y); if (k == 7) __dcbt(ys, y); }
    if (c <= m) { const int o = (jx_m2_ahead >> 1) + c * cs; __dcbt(o, cb); __dcbt(o, cr); if (c == 15) { __dcbt(o + cs, cb); __dcbt(o + cs, cr); } }
}
extern "C" void jxv_m2_mb(JxM2Tiles* t, const JxM2Mb* a)
{
    const int k = a->x & 3; U* const p = t->px[k]; if (t->mask && (t->y != a->y - 16 * k)) jxv_m2_flush(t); if (!t->mask) { t->y = a->y - 16 * k; t->cb = a->cb - 8 * k; t->cr = a->cr - 8 * k; t->ys = a->ys; t->cs = a->cs; t->c422 = a->c422; }
    if (jx_m2_mem & 2048) { __declspec(align(128)) U work[MB_WORK]; mb_build(p, (const MbJob*)a, work); t->mask |= 1 << k; if (k == 3 || a->last) jxv_m2_flush(t); return; }      // prediction and residual in one pass; the lines below know only 4:2:0 with one part
    if (!a->intra) { int g = 0; for (int i = 0; i < 2; i++) if (a->dirs >> i & 1) { const int c = a->chroma[i]; tileP[g][0][a->luma[i]](p, a->src[i][0], a->ys); tileP[g][1][c](p + 256, a->src[i][1], a->cs); tileP[g][1][c](p + 264, a->src[i][2], a->cs); g = 1; } }
    if (jx_m2_mem & 1024) { U kind[6]; int any = 0; for (int i = 0; i < 6; i++) { const int c = a->intra || a->index[i] >= 0; kind[i] = c ? a->kind[i] : 255; any |= c; } if (any) mb_residual(p, p + 256, p + 264, 16, 16, a->block, kind, a->intra, a->interlaced, 0); }
    else { const int s = a->interlaced ? 32 : 16, o = a->interlaced ? 16 : 128; U* const to[6] = { p, p + 8, p + o, p + o + 8, p + 256, p + 264 }; for (int i = 0; i < 6; i++) { const int st = i < 4 ? s : 16; if (a->intra) jxv_m2_put(to[i], st, a->block[i], a->kind[i]); else if (a->index[i] >= 0) jxv_m2_add(to[i], st, a->block[i], a->kind[i]); } }
    t->mask |= 1 << k; if (k == 3 || a->last) jxv_m2_flush(t);
}
