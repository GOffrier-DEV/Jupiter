// VMX128 routines and memory for the WMV and VC-1 decoders: the outside of dsp.h, see jx_wmv_fast.h
#include <stdio.h>
#ifdef _XBOX
#include <xtl.h>
#else
#include <stdlib.h>
#endif
#include "dsp.h"
#include "check.h"
#include "mb_residual.h"
#ifdef _XBOX
#include "../picmem.h"
#endif
#include "records.h"
#include "vc1_lf.h"
#include "vc1_mb.h"
extern "C" {
#ifdef _XBOX
int jx_wmv_sw = 0;
#endif
extern const Add jxv_wmv_add[8] = { w_a88, w_a84, w_a48, w_a44, w_d88, w_d84, w_d48, w_d44 };
typedef void (*Lf)(U*, int, int); extern const Lf jxv_wmv_lf[6] = { w_lv4, w_lv8, w_lv16, w_lh4, w_lh8, w_lh16 };
void jxv_wmv_t88(S* b) { w_t88(b); } void jxv_wmv_ovv(S* t, S* b) { w_ovv(t, b); } void jxv_wmv_ovh(S* l, S* r, int ls, int rs, int f) { w_ovh(l, r, ls, rs, f); }
void jxv_wmv_puts(const S* b, U* d, int s) { w_puts(b, d, s); } void jxv_wmv_putu(const S* b, U* d, int s) { w_putu(b, d, s); } void jxv_wmv_adds(const S* b, U* d, int s) { w_adds(b, d, s); }
void jxv_wmv_mspel(Mc (*put)[16], Mc (*avg)[16]) { for (int w = 0; w < 2; w++) for (int i = 0; i < 16; i++) { put[w][i] = MCT[w][0][i]; avg[w][i] = MCT[w][1][i]; } }
typedef void (*Ch)(U*, const U*, int, int, int, int);
#define CHF(n, g, w, l) static void n(U* d, const U* s, int st, int h, int x, int y) { chroma<g>(d, s, st, h, x >> 1, y >> 1, l, w); }
CHF(chp8, 0, 1, 0) CHF(chp4, 0, 0, 0) CHF(cha8, 1, 1, 0) CHF(cha4, 1, 0, 0) CHF(chp8l, 0, 1, 1) CHF(chp4l, 0, 0, 1) CHF(cha8l, 1, 1, 1) CHF(cha4l, 1, 0, 1)
void jxv_wmv_chroma(Ch* put, Ch* avg, int less) { put[0] = less ? chp8l : chp8; put[1] = less ? chp4l : chp4; avg[0] = less ? cha8l : cha8; avg[1] = less ? cha4l : cha4; }
void jxv_wmv_hpel(Mc (*put)[4], Mc (*less)[4], Mc (*avg)[4], Mc* avgLess) { for (int i = 0; i < 4; i++) { for (int w = 0; w < 2; w++) { const int k = i + (w ? 0 : 16); put[w][i] = HPT[k]; avg[w][i] = HPT[k + 4]; less[w][i] = HPT[k + 8]; } avgLess[i] = HPT[i + 16 + 12]; } }
void jxv_wmv_wmv2_mspel(Ms* t) { for (int i = 1; i < 8; i++) t[i] = MST[i]; }
// FFmpeg's simple 8 bit transform of one block with transposed scan, by mb_residual.h's exact kernel
static void simple(U* d, int s, S* b, int add) { M_CONSTANTS M_FULL(b) if (add) w_adds(b, d, s); else w_putu(b, d, s); }
void jxv_wmv_simple_put(U* d, int s, S* b) { simple(d, s, b, 0); } void jxv_wmv_simple_add(U* d, int s, S* b) { simple(d, s, b, 1); }
void jxv_wmv_scale(S* b, int s, int a) { w_scale(b, s, a); } void jxv_wmv_clear1(S* b) { if ((size_t)b & 127) memset(b, 0, 128); else __dcbz128(0, b); } void jxv_wmv_clear6(S* b) { if ((size_t)b & 127) memset(b, 0, 768); else for (int i = 0; i < 768; i += 128) __dcbz128(i, b); }
void jxv_wmv_w2put(U* d, int s, S* b) { w_w2put(d, s, b); } void jxv_wmv_w2add(U* d, int s, S* b) { w_w2add(d, s, b); }
#ifdef _XBOX
// coefficient blocks sorted by type (at: new number) and in the order of residual.hlsl: rows 0-3 column after column, then rows 4-7, halfwords of a word swapped. Below 'whole' lie 8x8 blocks, which FFmpeg keeps transposed
A16 static const U SWAP[2][16] = { { 2, 3, 0, 1, 6, 7, 4, 5, 18, 19, 16, 17, 22, 23, 20, 21 }, { 10, 11, 8, 9, 14, 15, 12, 13, 26, 27, 24, 25, 30, 31, 28, 29 } };
void jxv_wmv_gpu_blocks(const S* f, const unsigned short* at, S* to, int n, int whole)
{
    const V a = __lvx(SWAP[0], 0), b = __lvx(SWAP[1], 0);
    for (int k = 0; k < n; k++, f += 64) { S* d = to + 64 * at[k]; __dcbt(512, f); __dcbz128(0, d); const V r0 = __lvx(f, 0), r1 = __lvx(f, 16), r2 = __lvx(f, 32), r3 = __lvx(f, 48), r4 = __lvx(f, 64), r5 = __lvx(f, 80), r6 = __lvx(f, 96), r7 = __lvx(f, 112);
#define GO(i) __stvx(__vperm(i##0, i##1, a), d, 0); __stvx(__vperm(i##2, i##3, a), d, 16); __stvx(__vperm(i##4, i##5, a), d, 32); __stvx(__vperm(i##6, i##7, a), d, 48); __stvx(__vperm(i##0, i##1, b), d, 64); __stvx(__vperm(i##2, i##3, b), d, 80); __stvx(__vperm(i##4, i##5, b), d, 96); __stvx(__vperm(i##6, i##7, b), d, 112);
        if (at[k] < whole) { GO(r) } else { TURN8(t, r, c) GO(c) } }
}
void jxv_wmv_write_back(const void* p, int n) { for (int i = 0; i < n; i += 128) __dcbst(i, p); }
#else
void jxv_wmv_gpu_blocks(const S* f, const unsigned short* at, S* to, int n, int whole) { for (int k = 0; k < n; k++) memcpy(to + 64 * at[k], f + 64 * k, 128); } void jxv_wmv_write_back(const void* p, int n) {}
#endif
// marks of a row of macroblocks for up_edge and side_edges16, see records.h. mode: JxWmvSeg.filter
enum { WIDE = 260 }; static const U TWO[4] = { 0, 3, 12, 15 };                 // two groups of eight samples -> four of four
#define HALF2_(b, hi, lo) (U)(((b) & (hi) ? 1 : 0) | ((b) & (lo) ? 2 : 0))
void jxv_wmv_up(U* y, U* cb, U* cr, int ys, int cs, const JxWmvMb* m, int w, int pq, int mode, int first, int last)
{
    __declspec(align(16)) U a[8][WIDE]; U* const c[2] = { cb, cr }; const int u = (w + 1) >> 1; if (w > WIDE) return;
    if (mode == 1) { memset(a[0], 15, w); if (!first) { up_edge(y, ys, a[0], 1, w, pq); if (w & 1) a[0][u - 1] = 3; up_edge(cb, cs, a[0], 1, u, pq); up_edge(cr, cs, a[0], 1, u, pq); a[0][u - 1] = 15; } up_edge(y + 8 * ys, ys, a[0], 1, w, pq); return; }
    if (mode == 3)
    {
        for (int x = 0; x < w; x++) { const unsigned f = m[x].frame.up; for (int e = 0; e < 4; e++) { a[2*e][x] = TWO[f >> 4*e & 3]; a[2*e + 1][x] = TWO[f >> (4*e + 2) & 3]; } } for (int e = 0; e < 4; e++) for (int f = 0; f < 2; f++) up_edge(y + (4*e + 4 + f) * ys, 2 * ys, a[2*e + f], 1, w, pq);
        for (int k = 0; k < 2; k++) { for (int x = 0; x < u; x++) { const unsigned p = m[2*x].frame.chroma[k], r = 2*x + 1 < w ? m[2*x + 1].frame.chroma[k] : 0; for (int e = 0; e < 4; e++) a[e][x] = (U)((p >> e & 1) * 3 + (r >> e & 1) * 12); } for (int e = 0; e < 4; e++) up_edge(c[k] + (4 * (e >> 1) + 4 + (e & 1)) * cs, 2 * cs, a[e], 1, u, pq); } return;
    }
    const JxWmvMb* t = m - w; for (int x = 0; x < w; x++) { const U *f = m[x].filter; a[0][x] = (U)(HALF2_(f[0], 8, 4) | HALF2_(f[1], 8, 4) << 2); a[1][x] = (U)(HALF2_(f[2], 8, 4) | HALF2_(f[3], 8, 4) << 2); a[2][x] = (U)(HALF2_(f[0], 128, 64) | HALF2_(f[1], 128, 64) << 2); a[3][x] = (U)(HALF2_(f[2], 128, 64) | HALF2_(f[3], 128, 64) << 2); a[4][x] = first ? 0 : (U)(HALF2_(t[x].filter[2], 128, 64) | HALF2_(t[x].filter[3], 128, 64) << 2); }
    up_edge(y, ys, a[0], 1, w, pq); if (!first) up_edge(y - 4 * ys, ys, a[4], 1, w, pq); up_edge(y + 8 * ys, ys, a[1], 1, w, pq); up_edge(y + 4 * ys, ys, a[2], 1, w, pq); if (last) up_edge(y + 12 * ys, ys, a[3], 1, w, pq);
    for (int k = 0; k < 2; k++) { for (int x = 0; x < u; x++) { const int two = 2*x + 1 < w, p = m[2*x].filter[4 + k], r = two ? m[2*x + 1].filter[4 + k] : 0, tp = first ? 0 : t[2*x].filter[4 + k], tr = first || !two ? 0 : t[2*x + 1].filter[4 + k]; a[0][x] = (U)(HALF2_(p, 8, 4) | HALF2_(r, 8, 4) << 2); a[1][x] = (U)(HALF2_(tp, 128, 64) | HALF2_(tr, 128, 64) << 2); a[2][x] = (U)(HALF2_(p, 128, 64) | HALF2_(r, 128, 64) << 2); }
        up_edge(c[k], cs, a[0], 1, u, pq); if (!first) up_edge(c[k] - 4 * cs, cs, a[1], 1, u, pq); if (last) up_edge(c[k] + 4 * cs, cs, a[2], 1, u, pq); }
}
void jxv_wmv_side(U* y, U* cb, U* cr, int ys, int cs, const JxWmvMb* m, int w, int pq, int mode)
{
    static const int FIELD[16] = { 0, 2, 4, 6, 1, 3, 5, 7, 8, 10, 12, 14, 9, 11, 13, 15 }; U a[4 * WIDE + 4], b[2 * WIDE + 8]; int off[16], ofc[16]; const int u = (w + 1) >> 1; if (w > WIDE) return;
    for (int i = 0; i < 16; i++) { const int k = mode == 3 ? FIELD[i] : i; off[i] = k * ys; ofc[i] = (k & 7) * cs + (k > 7 ? (int)(cr - cb) : 0); }
    a[0] = b[0] = 0; b[4*u - 1] = b[4*u - 2] = b[4*u - 3] = 0;
    for (int x = 0; x < w; x++)
    {
        U *p = a + 4*x, *q = b + 2*x; const JxWmvMb* k = m + x;
        if (mode == 1) { p[0] = q[0] = x ? 15 : 0; p[1] = p[3] = q[1] = 0; p[2] = 15; }
        else if (mode == 2) { const U* f = k->filter; p[0] = (U)(HALF2_(f[0], 2, 1) | HALF2_(f[2], 2, 1) << 2); p[2] = (U)(HALF2_(f[1], 2, 1) | HALF2_(f[3], 2, 1) << 2); p[1] = (U)(HALF2_(f[0], 32, 16) | HALF2_(f[2], 32, 16) << 2); p[3] = (U)(HALF2_(f[1], 32, 16) | HALF2_(f[3], 32, 16) << 2); q[0] = (U)(HALF2_(f[4], 2, 1) | HALF2_(f[5], 2, 1) << 2); q[1] = (U)(HALF2_(f[4], 32, 16) | HALF2_(f[5], 32, 16) << 2); }
        else { const unsigned f = k->frame.side, c = k->frame.chroma[0] >> 4, d = k->frame.chroma[1] >> 4; p[1] = f & 15; p[2] = f >> 4 & 15; p[3] = f >> 8 & 15; p[4] = f >> 12 & 15; q[1] = (U)((c & 3) | (d & 3) << 2); q[2] = (U)(c >> 2 | d >> 2 << 2); }     // p[4], q[2]: the border to the next macroblock
    }
    side_edges16(y, off, a, w, pq, mode != 3); side_edges16(cb, ofc, b, u, pq, mode != 3);
}
void jxv_wmv_lf_row(U* y, U* cb, U* cr, int ys, int cs, int w, const JxWmvMb* m, int pq, int mode, int first, int last) { const Vc1LfRow a = { y, cb, cr, ys, cs, w, m[0].filter, sizeof(JxWmvMb), pq, mode, first, last }; vc1_lf_row(&a); }
typedef char tiles_fit[sizeof(Vc1Tiles) <= 8192 && (sizeof(void*) != 4 || (sizeof(Vc1Src) == 16 && sizeof(Vc1Job) == 80)) ? 1 : -1];
void jxv_wmv_mb(void* t, const Vc1Job* a) { vc1_mb((Vc1Tiles*)t, a); } void jxv_wmv_flush(void* t) { vc1_flush((Vc1Tiles*)t); }
int jx_wmv_check(char* out, int room) { check_all(out, room, 400); return 1; }
}
