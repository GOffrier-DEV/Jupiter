// MPEG-1/2: prediction of a whole macroblock (16x16 luma, 8x8 cb and cr, 4:2:0) from one or two directions into a compact tile, every row stored once.
// Same results as FFmpeg's hpeldsp: half samples (a+b+1)>>1 and (a+b+c+d+2)>>2, two directions (forward+backward+1)>>1.
//
//   void mb_predict(u8* tile, const u8* const (*src)[3], const int* luma, const int* chroma, int dirs, int ys, int cs)
//
// tile: 384 bytes on 16 (4:2:2: 512): luma 16 rows of 16, then 8 (16) rows of cb (8) and cr (8) side by side. The kernels take the number of rows (in fours) and the step in the tile: halves and fields of a macroblock.
// src[i]: y, cb, cr of direction i, any address;
// luma[i], chroma[i]: half-sample position, 1 across + 2 down; dirs: 1 first, 2 second, 3 both. ys, cs: steps in the pictures.
// Only the bytes a prediction needs are read, plus the rest of the 16 bytes they lie in.
// Every reference row: two aligned loads and one vperm; the row one sample further right is a second vperm of the same two.
#ifndef MB_PREDICT_H
#define MB_PREDICT_H
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#include <vectorintrinsics.h>
#ifndef LV16
#define LV16 __lvx
#endif
#define MP_INL static __forceinline
#define MP_NOI static __declspec(noinline)
#else
#include "emu_mb.h"
static inline V __lvsl(const void* p, int o) { V d; for (int i = 0; i < 16; i++) d.b[i] = (((uintptr_t)p + o) & 15) + i; return d; }
#define MP_INL static inline __attribute__((always_inline))
#define MP_NOI static __attribute__((noinline))
#endif
typedef __vector4 MpV; typedef unsigned char u8; typedef short s16;
// names: d direction letter, i row. W: width. Row i lies at s + k_i
#define MP_LOAD(d, i, W) const MpV d##l##i = __lvx(d##s, d##k##i), d##r##i = __lvx(d##s, d##k##i + (W) - 1 + d##hx);
#define MP_LINE(d, i) const MpV d##a##i = __vperm(d##l##i, d##r##i, d##m); MpV d##p##i = d##a##i, d##e##i = d##a##i; if (d##hx) { const MpV t = __vperm(d##l##i, d##r##i, d##n); d##p##i = __vavgub(d##a##i, t); d##e##i = __vxor(d##a##i, t); }
// between line i and the next, j: average of averages, minus 1 where an inner average and the outer one were both rounded up
#define MP_MIX(d, o, i, j) MpV d##o = d##p##i; if (d##vy) { d##o = __vavgub(d##p##i, d##p##j); if (d##hx) d##o = __vsububm(d##o, __vand(__vand(__vxor(d##p##i, d##p##j), __vor(d##e##i, d##e##j)), one)); }
#define MP_BEGIN(d, W) MpV d##p0, d##e0; const int d##k1 = d##t, d##k2 = 2 * d##t, d##k3 = 3 * d##t, d##k4 = 4 * d##t; const MpV d##m = __lvsl(d##s, 0), d##n = __vaddubm(d##m, one); \
    if (d##vy) { const MpV l = __lvx(d##s, 0), r = __lvx(d##s, (W) - 1 + d##hx); d##p0 = d##e0 = __vperm(l, r, d##m); if (d##hx) { const MpV t = __vperm(l, r, d##n); d##e0 = __vxor(d##p0, t); d##p0 = __vavgub(d##p0, t); } }
// four rows of one direction: results do0 to do3
#define MP_LOADS(d, W) MP_LOAD(d, 1, W) MP_LOAD(d, 2, W) MP_LOAD(d, 3, W) MP_LOAD(d, 4, W)
#define MP_LINES(d) MP_LINE(d, 1) MP_LINE(d, 2) MP_LINE(d, 3) MP_LINE(d, 4)
#define MP_MIXES(d) MP_MIX(d, o0, 0, 1) MP_MIX(d, o1, 1, 2) MP_MIX(d, o2, 2, 3) MP_MIX(d, o3, 3, 4) if (d##vy) { d##p0 = d##p4; d##e0 = d##e4; }
// without "down" the rows 1 to 4 stand for 0 to 3: the pointer starts one row higher
#define MP_START(d) if (!d##vy) d##s -= d##t;
#define MP_NEXT(d) d##s += d##k4;
// not "down": row o is line 1..4
#define MP_FLAT(d) if (!d##vy) { d##o0 = d##p1; d##o1 = d##p2; d##o2 = d##p3; d##o3 = d##p4; }

// res: add a residual in the same pass. R: 16 bit residual of the left half, that of the right half 256 bytes behind it; the rows of one group of four lie at
// R, R + r1, R + r2, R + r3, the next group g bytes further (frame and field DCT differ only here)
MP_INL void mp_luma(u8* o, const u8* fs, const u8* bs, const int ft, const s16* R, const int field, const int fhx, const int fvy, const int bhx, const int bvy, const int both, const int res, const int rows4, const int dt)
{
    const MpV one = __vspltisb(1), z = __vspltisw(0); const int bt = ft, r1 = field ? 128 : 16, r2 = field ? 16 : 32, r3 = field ? 144 : 48, g = field ? 32 : 64, dt2 = 2 * dt, dt3 = 3 * dt; int h = rows4; MP_BEGIN(f, 16) MP_BEGIN(b, 16) MP_START(f) MP_START(b)
    do {
        MpV q0, q1, q2, q3; MP_LOADS(f, 16) if (both) {
            MP_LOADS(b, 16) MP_LINES(f) MP_LINES(b) MP_MIXES(f) MP_MIXES(b) MP_FLAT(f) MP_FLAT(b) q0 = __vavgub(fo0, bo0); q1 = __vavgub(fo1, bo1); q2 = __vavgub(fo2, bo2); q3 = __vavgub(fo3, bo3);
        } else { MP_LINES(f) MP_MIXES(f) MP_FLAT(f) q0 = fo0; q1 = fo1; q2 = fo2; q3 = fo3; }
        if (res) {
            const MpV l0 = LV16(R, 0), l1 = LV16(R, r1), l2 = LV16(R, r2), l3 = LV16(R, r3), m0 = LV16(R, 256), m1 = LV16(R, r1 + 256), m2 = LV16(R, r2 + 256), m3 = LV16(R, r3 + 256);
            const MpV a0 = __vmrghb(z, q0), a1 = __vmrghb(z, q1), a2 = __vmrghb(z, q2), a3 = __vmrghb(z, q3), b0 = __vmrglb(z, q0), b1 = __vmrglb(z, q1), b2 = __vmrglb(z, q2), b3 = __vmrglb(z, q3);
            const MpV c0 = __vaddshs(a0, l0), c1 = __vaddshs(a1, l1), c2 = __vaddshs(a2, l2), c3 = __vaddshs(a3, l3), d0 = __vaddshs(b0, m0), d1 = __vaddshs(b1, m1), d2 = __vaddshs(b2, m2), d3 = __vaddshs(b3, m3);
            q0 = __vpkshus(c0, d0); q1 = __vpkshus(c1, d1); q2 = __vpkshus(c2, d2); q3 = __vpkshus(c3, d3); R = (const s16*)((const u8*)R + g);
        }
        __stvx(q0, o, 0); __stvx(q1, o, dt); __stvx(q2, o, dt2); __stvx(q3, o, dt3); MP_NEXT(f) if (both) { MP_NEXT(b) } o += 4 * dt;
    } while (--h);
}
#define MP_JOIN(u, v) __vrlimi(u, v, 3, 2)                                  // left halves of both
MP_INL void mp_chroma(u8* o, const u8* fs, const u8* gs, const u8* bs, const u8* cs, const int ft, const int fhx, const int fvy, const int bhx, const int bvy, const int both, const int rows4, const int dt)
{   // f cb, g cr of the first direction, b cb, c cr of the second
    const MpV one = __vspltisb(1); const int gt = ft, bt = ft, ct = ft, ghx = fhx, gvy = fvy, chx = bhx, cvy = bvy, dt2 = 2 * dt, dt3 = 3 * dt; int h = rows4; MP_BEGIN(f, 8) MP_BEGIN(g, 8) MP_BEGIN(b, 8) MP_BEGIN(c, 8) MP_START(f) MP_START(g) MP_START(b) MP_START(c)
    do {
        MP_LOADS(f, 8) MP_LOADS(g, 8) if (both) {
            MP_LOADS(b, 8) MP_LOADS(c, 8) MP_LINES(f) MP_LINES(g) MP_MIXES(f) MP_MIXES(g) MP_FLAT(f) MP_FLAT(g) MP_LINES(b) MP_LINES(c) MP_MIXES(b) MP_MIXES(c) MP_FLAT(b) MP_FLAT(c)
            const MpV x0 = MP_JOIN(fo0, go0), x1 = MP_JOIN(fo1, go1), x2 = MP_JOIN(fo2, go2), x3 = MP_JOIN(fo3, go3), y0 = MP_JOIN(bo0, co0), y1 = MP_JOIN(bo1, co1), y2 = MP_JOIN(bo2, co2), y3 = MP_JOIN(bo3, co3);
            const MpV q0 = __vavgub(x0, y0), q1 = __vavgub(x1, y1), q2 = __vavgub(x2, y2), q3 = __vavgub(x3, y3); __stvx(q0, o, 0); __stvx(q1, o, dt); __stvx(q2, o, dt2); __stvx(q3, o, dt3);
        } else {
            MP_LINES(f) MP_LINES(g) MP_MIXES(f) MP_MIXES(g) MP_FLAT(f) MP_FLAT(g) const MpV x0 = MP_JOIN(fo0, go0), x1 = MP_JOIN(fo1, go1), x2 = MP_JOIN(fo2, go2), x3 = MP_JOIN(fo3, go3); __stvx(x0, o, 0); __stvx(x1, o, dt); __stvx(x2, o, dt2); __stvx(x3, o, dt3);
        }
        MP_NEXT(f) MP_NEXT(g) MP_NEXT(b) MP_NEXT(c) o += 4 * dt;
    } while (--h);
}
#define MP_L1(p) MP_NOI void mp_l##p(u8* o, const u8* f, const u8*, int t, int n, int dt) { mp_luma(o, f, f, t, 0, 0, (p) & 1, (p) >> 1, 0, 0, 0, 0, n, dt); } \
    MP_NOI void mp_r##p(u8* o, const u8* f, const u8*, int t, const s16* R, int field) { mp_luma(o, f, f, t, R, field, (p) & 1, (p) >> 1, 0, 0, 0, 1, 4, 16); }
#define MP_L2(p, q) MP_NOI void mp_l##p##q(u8* o, const u8* f, const u8* b, int t, int n, int dt) { mp_luma(o, f, b, t, 0, 0, (p) & 1, (p) >> 1, (q) & 1, (q) >> 1, 1, 0, n, dt); } \
    MP_NOI void mp_r##p##q(u8* o, const u8* f, const u8* b, int t, const s16* R, int field) { mp_luma(o, f, b, t, R, field, (p) & 1, (p) >> 1, (q) & 1, (q) >> 1, 1, 1, 4, 16); }
#define MP_C1(p) MP_NOI void mp_c##p(u8* o, const u8* f, const u8* g, const u8*, const u8*, int t, int n, int dt) { mp_chroma(o, f, g, f, g, t, (p) & 1, (p) >> 1, 0, 0, 0, n, dt); }
#define MP_C2(p, q) MP_NOI void mp_c##p##q(u8* o, const u8* f, const u8* g, const u8* b, const u8* c, int t, int n, int dt) { mp_chroma(o, f, g, b, c, t, (p) & 1, (p) >> 1, (q) & 1, (q) >> 1, 1, n, dt); }
#define MP_ALL(ONE, TWO) ONE(0) ONE(1) ONE(2) ONE(3) TWO(0, 0) TWO(0, 1) TWO(0, 2) TWO(0, 3) TWO(1, 1) TWO(1, 2) TWO(1, 3) TWO(2, 2) TWO(2, 3) TWO(3, 3)
MP_ALL(MP_L1, MP_L2) MP_ALL(MP_C1, MP_C2)
typedef void (*MpL)(u8*, const u8*, const u8*, int, int, int); typedef void (*MpR)(u8*, const u8*, const u8*, int, const s16*, int); typedef void (*MpC)(u8*, const u8*, const u8*, const u8*, const u8*, int, int, int);
// an average does not care which direction comes first: 10 pairs instead of 16, the smaller position first. Index: second direction's position + 1 (0: none), first position
#define MP_TAB(x) { { x##0, x##1, x##2, x##3 }, { x##00, 0, 0, 0 }, { x##01, x##11, 0, 0 }, { x##02, x##12, x##22, 0 }, { x##03, x##13, x##23, x##33 } }
static const MpL mp_lumas[5][4] = MP_TAB(mp_l); static const MpR mp_added[5][4] = MP_TAB(mp_r); static const MpC mp_chromas[5][4] = MP_TAB(mp_c);
#define MP_ORDER int i = dirs == 2, j = i, m = !i, n = m, p = 0, q = 0; if (dirs == 3) { i = luma[0] > luma[1]; j = chroma[0] > chroma[1]; m = !i; n = !j; p = luma[m] + 1; q = chroma[n] + 1; }
// a whole macroblock. R: residual of the luma blocks 0, 2, 1, 3 one behind the other, or 0. c4: rows of chroma in fours, 2 or 4
MP_INL void mb_predict_res(u8* tile, const u8* const (*src)[3], const int* luma, const int* chroma, int dirs, int ys, int cs, const s16* R, int field, const int c4)
{
    MP_ORDER if (R) mp_added[p][luma[i]](tile, src[i][0], src[m][0], ys, R, field); else mp_lumas[p][luma[i]](tile, src[i][0], src[m][0], ys, 4, 16); mp_chromas[q][chroma[j]](tile + 256, src[j][1], src[j][2], src[n][1], src[n][2], cs, c4, 16);
}
// half a macroblock, 16x8: at offset o (luma) and oc (chroma) in the tile, rows dt apart
MP_INL void mb_predict_half(u8* tile, const u8* const (*src)[3], const int* luma, const int* chroma, int dirs, int ys, int cs, int o, int oc, int dt, const int c4)
{
    MP_ORDER mp_lumas[p][luma[i]](tile + o, src[i][0], src[m][0], ys, 2, dt); mp_chromas[q][chroma[j]](tile + 256 + oc, src[j][1], src[j][2], src[n][1], src[n][2], cs, c4 >> 1, dt);
}
static void mb_predict(u8* tile, const u8* const (*src)[3], const int* luma, const int* chroma, int dirs, int ys, int cs) { mb_predict_res(tile, src, luma, chroma, dirs, ys, cs, 0, 0, 2); }
#endif
