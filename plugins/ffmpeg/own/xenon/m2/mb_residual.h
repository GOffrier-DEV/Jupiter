// MPEG-1/2: the residual of a whole macroblock for the Xenon with VMX128, bit for bit equal to FFmpeg's 8 bit simple_idct (LGPL 2.1 or
// later; weights and shifts come from simple_idct_template.c, the vector code was written for this file).
//
//   void mb_residual(u8* y, u8* cb, u8* cr, int ys, int cs, s16 (*blocks)[64], const u8* kind, int intra, int interlaced, int chroma422)
//
// blocks: 6 (4:2:0) or 8 (4:2:2: cb, cr, lower cb, lower cr) times 64 coefficients, TRANSPOSED (FF_IDCT_PERM_TRANSPOSE), on 128 bytes.
//   Coded blocks are used as work space and are ZERO afterwards: the caller must not clear them again.
// kind: 0 any block; 1 only the upper left 4x4 (coefficient 63 is zero); 2 DC only; 3 as 1, but coefficient 63 is +1; 4 as 2, but
//   coefficient 63 is +1; 255 not coded (contents ignored and left alone; only
//   when adding: an intra macroblock always has all its blocks). MPEG-2's mismatch control turns a zero coefficient 63 into +1,
//   never into -1. A wrong kind gives a wrong picture, kind 0 is always right.
// intra: write, else add to what is there. interlaced: field DCT, luma and in 4:2:2 also chroma. y on 16 bytes, cb and cr on 8, ys and cs multiples of 16.
//
// How it works. FFmpeg's weights have 15 bits and there is no integer multiply. One single precision sum per output is exact as long as
// it stays below 2^24; two sums (weight = 128 h + l) are exact always but cost twice as much. So:
//  - DC is taken out of the rows (16383 dc + 1024 = 2048 * 8 dc + 1024 - dc) and comes back as a constant in the columns.
//  - rows: if the energy E = dc^2/64 + sum of the squares of all other coefficients is at most 130000, every partial sum is below
//    46341 * sqrt(E) + 2^13 < 2^24 (Cauchy-Schwarz, 46341 = root of the sum of the squared weights): exact, floor included.
//  - columns: sums reach 2^29, so rounding errors do occur, at most 9 units of 2^-16 of a sample. 10 units are taken off, and if any of the 64
//    fractions lies in the last 20 units before the next integer the block is done again with two sums. The same when E is too big.
//    Real pictures: E too big in about 0.1 %, fraction too close in about 2 % of the full blocks.
// NEVER put vectors into arrays with a loop index here: cl does not unroll such loops, everything goes through the stack (2500 cycles a block).
#ifndef MB_RESIDUAL_H
#define MB_RESIDUAL_H
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#include <vectorintrinsics.h>
typedef __vector4 V;
#define LV16 __lvx
#define LVF __lvx
#define SV16 __stvx
#define MB_INL static __forceinline
#define MB_NOI static __declspec(noinline)
#define MB_ALIGN(n) __declspec(align(n))
#else
#include "emu_mb.h"
#define MB_INL static inline __attribute__((always_inline))
#define MB_NOI static __attribute__((noinline))
#define MB_ALIGN(n) __attribute__((aligned(n)))
#endif
typedef unsigned char u8; typedef short s16;
#ifndef MB_CLEAR
#define MB_CLEAR 1                                                       // 0 leave the blocks (tests), 1 dcbz128, 2 stores
#endif
#define MQ(x) x, x, x, x
#define MW(w) MQ((float)((w) / 2048.0))
#define MHI(w) (((w) + 64) >> 7)
#define MH(w) MQ((float)MHI(w))
#define ML(w) MQ((float)((w) - 128 * MHI(w)))
// ---- constants. K: fast way. X: two sums
MB_ALIGN(128) static const float mb_K[64] = { MW(22725), MW(21407), MW(19266), MW(16383), MW(12873), MW(8867), MW(4520), MQ(0.5f),
    MQ(1/2048.0f), MQ(1/64.0f), MQ((float)(16383 * 8 / 2048.0)), MQ((float)(16383 * 32 / 2048.0 - 10 / 128.0)), MQ(130000.0f), MQ(1.0f), 2, -6, 9, -11, 11, -9, 6, -2 };
MB_ALIGN(128) static const float mb_X[64] = { MH(22725), MH(21407), MH(19266), MQ(128.0f), MH(12873), MH(8867), MH(4520), MQ(1024.0f),
    ML(22725), ML(21407), ML(19266), ML(16383), ML(12873), ML(8867), ML(4520), MQ(16383.0f * 32) };
// kind 4: what coefficient 63 = 1 adds to the column sums. Row 7 of the rows' result is A..D = 2 -6 9 -11 and its mirror image with the other sign
#define MR(w) (w)*2, (w)*-6, (w)*9, (w)*-11, (w)*11, (w)*-9, (w)*6, (w)*-2
MB_ALIGN(128) static const int mb_T[64] = { MR(4520), MR(-12873), MR(19266), MR(-22725), MR(22725), MR(-19266), MR(12873), MR(-4520) };
MB_ALIGN(16) static const u8 mb_hi[16] = { 0, 1, 4, 5, 8, 9, 12, 13, 16, 17, 20, 21, 24, 25, 28, 29 };
MB_ALIGN(128) static const s16 mb_zero[64] = { 0 };

// ---- the always exact way, in place (coefficients in, residual out). Seldom used
#define X_HALF(o, UN, i0, i1, i2, i3, i4, i5, i6, i7, RL, SH) { \
    const V x0 = __vcfsx(UN(i0), 0), x1 = __vcfsx(UN(i1), 0), x2 = __vcfsx(UN(i2), 0), x3 = __vcfsx(UN(i3), 0), x4 = __vcfsx(UN(i4), 0), x5 = __vcfsx(UN(i5), 0), x6 = __vcfsx(UN(i6), 0), x7 = __vcfsx(UN(i7), 0); \
    X_PART(h, h1, h2, h3, h4, h5, h6, h7, z) X_PART(l, l1, l2, l3, l4, l5, l6, l7, RL) \
    X_JOIN(a0) X_JOIN(a1) X_JOIN(a2) X_JOIN(a3) X_JOIN(b0) X_JOIN(b1) X_JOIN(b2) X_JOIN(b3) \
    o##0 = __vsraw(__vadduwm(a0, b0), SH); o##7 = __vsraw(__vsubuwm(a0, b0), SH); o##1 = __vsraw(__vadduwm(a1, b1), SH); o##6 = __vsraw(__vsubuwm(a1, b1), SH); \
    o##2 = __vsraw(__vadduwm(a2, b2), SH); o##5 = __vsraw(__vsubuwm(a2, b2), SH); o##3 = __vsraw(__vadduwm(a3, b3), SH); o##4 = __vsraw(__vsubuwm(a3, b3), SH); }
#define X_JOIN(n) const V n = __vadduwm(__vctsxs(h##n, 7), __vctsxs(l##n, 0));
#define X_PART(p, w1, w2, w3, w4, w5, w6, w7, c) \
    const V p##p = __vmaddfp(x0, w4, c), p##e = __vmaddfp(x4, w4, p##p), p##f = __vnmsubfp(x4, w4, p##p), p##q = __vmaddfp(x6, w6, __vmaddfp(x2, w2, z)), p##r = __vnmsubfp(x6, w2, __vmaddfp(x2, w6, z)), \
        p##a0 = __vaddfp(p##e, p##q), p##a3 = __vsubfp(p##e, p##q), p##a1 = __vaddfp(p##f, p##r), p##a2 = __vsubfp(p##f, p##r), \
        p##b0 = __vmaddfp(x7, w7, __vmaddfp(x5, w5, __vmaddfp(x3, w3, __vmaddfp(x1, w1, z)))), p##b1 = __vnmsubfp(x7, w5, __vnmsubfp(x5, w1, __vnmsubfp(x3, w7, __vmaddfp(x1, w3, z)))), \
        p##b2 = __vmaddfp(x7, w3, __vmaddfp(x5, w7, __vnmsubfp(x3, w1, __vmaddfp(x1, w5, z)))), p##b3 = __vnmsubfp(x7, w1, __vmaddfp(x5, w3, __vnmsubfp(x3, w5, __vmaddfp(x1, w7, z))));
MB_NOI void mb_exact(s16* b)
{
#ifdef MB_COUNT
    bad_calls++;
#endif
    const V z = __vspltisw(0), s11 = __vspltisw(11), s20 = __vadduwm(__vspltisw(10), __vspltisw(10));
    const V h1 = LVF(mb_X, 0), h2 = LVF(mb_X, 16), h3 = LVF(mb_X, 32), h4 = LVF(mb_X, 48), h5 = LVF(mb_X, 64), h6 = LVF(mb_X, 80), h7 = LVF(mb_X, 96), c1 = LVF(mb_X, 112);
    const V l1 = LVF(mb_X, 128), l2 = LVF(mb_X, 144), l3 = LVF(mb_X, 160), l4 = LVF(mb_X, 176), l5 = LVF(mb_X, 192), l6 = LVF(mb_X, 208), l7 = LVF(mb_X, 224), c2 = LVF(mb_X, 240);
    const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48), r4 = LV16(b, 64), r5 = LV16(b, 80), r6 = LV16(b, 96), r7 = LV16(b, 112);
    // rows without AC take dc*8; the general formula gives one less when |dc| > 1024
    const V only = __vcmpequh(__vor(__vor(__vor(r1, r2), __vor(r3, r4)), __vor(__vor(r5, r6), r7)), z), dc = __vslh(r0, __vspltish(3));
    V m0, m1, m2, m3, m4, m5, m6, m7, n0, n1, n2, n3, n4, n5, n6, n7;
    X_HALF(m, __vupkhsh, r0, r1, r2, r3, r4, r5, r6, r7, c1, s11) X_HALF(n, __vupklsh, r0, r1, r2, r3, r4, r5, r6, r7, c1, s11)
#define X_PK(i) const V t##i = __vsel(__vpkuwum(m##i, n##i), dc, only);
    X_PK(0) X_PK(1) X_PK(2) X_PK(3) X_PK(4) X_PK(5) X_PK(6) X_PK(7)
    const V a0 = __vmrghh(t0, t4), a1 = __vmrglh(t0, t4), a2 = __vmrghh(t1, t5), a3 = __vmrglh(t1, t5), a4 = __vmrghh(t2, t6), a5 = __vmrglh(t2, t6), a6 = __vmrghh(t3, t7), a7 = __vmrglh(t3, t7);
    const V b0 = __vmrghh(a0, a4), b1 = __vmrglh(a0, a4), b2 = __vmrghh(a2, a6), b3 = __vmrglh(a2, a6), b4 = __vmrghh(a1, a5), b5 = __vmrglh(a1, a5), b6 = __vmrghh(a3, a7), b7 = __vmrglh(a3, a7);
    const V u0 = __vmrghh(b0, b2), u1 = __vmrglh(b0, b2), u2 = __vmrghh(b1, b3), u3 = __vmrglh(b1, b3), u4 = __vmrghh(b4, b6), u5 = __vmrglh(b4, b6), u6 = __vmrghh(b5, b7), u7 = __vmrglh(b5, b7);
    X_HALF(m, __vupkhsh, u0, u1, u2, u3, u4, u5, u6, u7, c2, s20) X_HALF(n, __vupklsh, u0, u1, u2, u3, u4, u5, u6, u7, c2, s20)
#define X_ST(i) SV16(__vpkswss(m##i, n##i), b, 16 * i);
    X_ST(0) X_ST(1) X_ST(2) X_ST(3) X_ST(4) X_ST(5) X_ST(6) X_ST(7)
}

// ---- the fast way
#define M_CONSTANTS \
    const V z = __vspltisw(0), w1 = LVF(mb_K, 0), w2 = LVF(mb_K, 16), w3 = LVF(mb_K, 32), w4 = LVF(mb_K, 48), w5 = LVF(mb_K, 64), w6 = LVF(mb_K, 80), w7 = LVF(mb_K, 96), \
        chalf = LVF(mb_K, 112), c2048 = LVF(mb_K, 128), c64 = LVF(mb_K, 144), cdc = LVF(mb_K, 160), crnd = LVF(mb_K, 176), climit = LVF(mb_K, 192), cone = LVF(mb_K, 208), \
        hi = __lvx(mb_hi, 0), last = __vsubuhm(__vspltish(-10), __vspltish(11));
// eight point transform of four lanes: x0..x7 in (names p0..p7), sums s0..s7 out; c: constant term
#define M_ODD8(q_, o) \
    const V o##b0 = __vmaddfp(q_##7, w7, __vmaddfp(q_##5, w5, __vmaddfp(q_##3, w3, __vmulfp(q_##1, w1)))), o##b1 = __vnmsubfp(q_##7, w5, __vnmsubfp(q_##5, w1, __vnmsubfp(q_##3, w7, __vmulfp(q_##1, w3)))), \
        o##b2 = __vmaddfp(q_##7, w3, __vmaddfp(q_##5, w7, __vnmsubfp(q_##3, w1, __vmulfp(q_##1, w5)))), o##b3 = __vnmsubfp(q_##7, w1, __vmaddfp(q_##5, w3, __vnmsubfp(q_##3, w5, __vmulfp(q_##1, w7))));
#define M_ODD4(q_, o) \
    const V o##b0 = __vmaddfp(q_##3, w3, __vmulfp(q_##1, w1)), o##b1 = __vnmsubfp(q_##3, w7, __vmulfp(q_##1, w3)), o##b2 = __vnmsubfp(q_##3, w1, __vmulfp(q_##1, w5)), o##b3 = __vnmsubfp(q_##3, w5, __vmulfp(q_##1, w7));
#define M_ODD5(q_, o) /* 1, 3 and 7 */ \
    const V o##b0 = __vmaddfp(q_##7, w7, __vmaddfp(q_##3, w3, __vmulfp(q_##1, w1))), o##b1 = __vnmsubfp(q_##7, w5, __vnmsubfp(q_##3, w7, __vmulfp(q_##1, w3))), \
        o##b2 = __vmaddfp(q_##7, w3, __vnmsubfp(q_##3, w1, __vmulfp(q_##1, w5))), o##b3 = __vnmsubfp(q_##7, w1, __vnmsubfp(q_##3, w5, __vmulfp(q_##1, w7)));
#define M_EVEN8(q_, o, c) \
    const V o##p = __vmaddfp(q_##0, w4, c), o##e = __vmaddfp(q_##4, w4, o##p), o##f = __vnmsubfp(q_##4, w4, o##p), o##q = __vmaddfp(q_##6, w6, __vmulfp(q_##2, w2)), o##r = __vnmsubfp(q_##6, w2, __vmulfp(q_##2, w6)), \
        o##a0 = __vaddfp(o##e, o##q), o##a3 = __vsubfp(o##e, o##q), o##a1 = __vaddfp(o##f, o##r), o##a2 = __vsubfp(o##f, o##r);
#define M_EVEN4(q_, o, c) \
    const V o##p = __vmaddfp(q_##0, w4, c), o##q = __vmulfp(q_##2, w2), o##r = __vmulfp(q_##2, w6), o##a0 = __vaddfp(o##p, o##q), o##a3 = __vsubfp(o##p, o##q), o##a1 = __vaddfp(o##p, o##r), o##a2 = __vsubfp(o##p, o##r);
#define M_ENDS(o, F) \
    const V o##0 = F(__vaddfp(o##a0, o##b0)), o##7 = F(__vsubfp(o##a0, o##b0)), o##1 = F(__vaddfp(o##a1, o##b1)), o##6 = F(__vsubfp(o##a1, o##b1)), \
        o##2 = F(__vaddfp(o##a2, o##b2)), o##5 = F(__vsubfp(o##a2, o##b2)), o##3 = F(__vaddfp(o##a3, o##b3)), o##4 = F(__vsubfp(o##a3, o##b3));
#define M_FIX(v) __vctsxs(v, 7)
#define M_TURN(d, i0, i1, i2, i3, s0, s1, s2, s3) /* four by four, words */ \
    const V d##s##i0 = __vmrghw(s0, s2), d##t##i0 = __vmrglw(s0, s2), d##u##i0 = __vmrghw(s1, s3), d##v##i0 = __vmrglw(s1, s3), \
        d##i0 = __vmrghw(d##s##i0, d##u##i0), d##i1 = __vmrglw(d##s##i0, d##u##i0), d##i2 = __vmrghw(d##t##i0, d##v##i0), d##i3 = __vmrglw(d##t##i0, d##v##i0);
// 16.16 numbers g (left half) and h (right half) to 16 bit; returns not zero if the result cannot be trusted. Otherwise the residual is in b
#define M_OUT(i) SV16(__vperm(g##i, h##i, hi), b, 16 * i);
#define M_LOW(i) __vpkuwum(g##i, h##i)
#define M_CLOSE __vcmpgtuh(__vmaxuh(__vmaxuh(__vmaxuh(M_LOW(0), M_LOW(1)), __vmaxuh(M_LOW(2), M_LOW(3))), __vmaxuh(__vmaxuh(M_LOW(4), M_LOW(5)), __vmaxuh(M_LOW(6), M_LOW(7)))), last)
#define M_FINISH(energy) { unsigned cr; const V bad = __vor(M_CLOSE, __vcmpgtfp(__vmsum4fp(energy, cone), climit)); __vcmpequwR(bad, z, &cr); \
    if (!(cr & 0x80)) mb_exact(b); else { M_OUT(0) M_OUT(1) M_OUT(2) M_OUT(3) M_OUT(4) M_OUT(5) M_OUT(6) M_OUT(7) } }
// FFmpeg takes 8 dc for a row without AC, the formula gives one less or more when |dc| > 1024: then the first row is 0 here
#define M_ROW0 const V none = __vspltw(__vcmpeqfp(ac, z), 0), p0 = __vandc(P0, none), q0 = __vandc(Q0, none), p1 = P1, p2 = P2, p3 = P3, q1 = Q1, q2 = Q2, q3 = Q3;
#define M_FULL(b) { \
    const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48), r4 = LV16(b, 64), r5 = LV16(b, 80), r6 = LV16(b, 96), r7 = LV16(b, 112); \
    const V i0 = __vcfsx(__vupkhsh(r0), 0), x1 = __vcfsx(__vupkhsh(r1), 0), x2 = __vcfsx(__vupkhsh(r2), 0), x3 = __vcfsx(__vupkhsh(r3), 0), x4 = __vcfsx(__vupkhsh(r4), 0), x5 = __vcfsx(__vupkhsh(r5), 0), x6 = __vcfsx(__vupkhsh(r6), 0), x7 = __vcfsx(__vupkhsh(r7), 0); \
    const V v0 = __vcfsx(__vupklsh(r0), 0), v1 = __vcfsx(__vupklsh(r1), 0), v2 = __vcfsx(__vupklsh(r2), 0), v3 = __vcfsx(__vupklsh(r3), 0), v4 = __vcfsx(__vupklsh(r4), 0), v5 = __vcfsx(__vupklsh(r5), 0), v6 = __vcfsx(__vupklsh(r6), 0), v7 = __vcfsx(__vupklsh(r7), 0); \
    const V dc = __vrlimi(z, i0, 8, 0), x0 = __vrlimi(i0, z, 8, 0), c = __vnmsubfp(dc, c2048, chalf), cc = __vmaddfp(__vspltw(i0, 0), cdc, crnd); \
    const V e1 = __vmaddfp(x7, x7, __vmaddfp(x5, x5, __vmaddfp(x3, x3, __vmulfp(x1, x1)))), e2 = __vmaddfp(x6, x6, __vmaddfp(x4, x4, __vmaddfp(x2, x2, __vmulfp(x0, x0)))); \
    const V e3 = __vmaddfp(v7, v7, __vmaddfp(v5, v5, __vmaddfp(v3, v3, __vmulfp(v1, v1)))), e4 = __vmaddfp(v6, v6, __vmaddfp(v4, v4, __vmaddfp(v2, v2, __vmulfp(v0, v0)))), ac = __vaddfp(e1, e2), energy = __vmaddfp(__vmulfp(dc, c64), dc, __vaddfp(ac, __vaddfp(e3, e4))); \
    M_EVEN8(x, m, c) M_ODD8(x, m) M_EVEN8(v, n, chalf) M_ODD8(v, n) M_ENDS(m, __vrfim) M_ENDS(n, __vrfim) \
    M_TURN(P, 0, 1, 2, 3, m0, m1, m2, m3) M_TURN(p, 4, 5, 6, 7, n0, n1, n2, n3) M_TURN(Q, 0, 1, 2, 3, m4, m5, m6, m7) M_ROW0 M_TURN(q, 4, 5, 6, 7, n4, n5, n6, n7) \
    M_EVEN8(p, g, cc) M_ODD8(p, g) M_EVEN8(q, h, cc) M_ODD8(q, h) M_ENDS(g, M_FIX) M_ENDS(h, M_FIX) M_FINISH(energy) }
#define M_SMALL(b, ODD, MORE) { \
    const V i0 = __vcfsx(__vupkhsh(LV16(b, 0)), 0), x1 = __vcfsx(__vupkhsh(LV16(b, 16)), 0), x2 = __vcfsx(__vupkhsh(LV16(b, 32)), 0), x3 = __vcfsx(__vupkhsh(LV16(b, 48)), 0); \
    const V dc = __vrlimi(z, i0, 8, 0), x0 = __vrlimi(i0, z, 8, 0), c = __vnmsubfp(dc, c2048, chalf), cc = __vmaddfp(__vspltw(i0, 0), cdc, crnd); \
    const V ac = __vaddfp(__vmaddfp(x3, x3, __vmulfp(x1, x1)), __vmaddfp(x2, x2, __vmulfp(x0, x0))), energy = __vmaddfp(__vmulfp(dc, c64), dc, ac); MORE \
    M_EVEN4(x, m, c) M_ODD4(x, m) M_ENDS(m, __vrfim) M_TURN(P, 0, 1, 2, 3, m0, m1, m2, m3) M_TURN(Q, 0, 1, 2, 3, m4, m5, m6, m7) M_ROW0 \
    M_EVEN4(p, g, cc) ODD(p, g) M_EVEN4(q, h, cc) ODD(q, h) M_ENDS(g, M_FIX) M_ENDS(h, M_FIX) M_FINISH(energy) }
// the row result of coefficient 63 = 1 is known: (weight + 1024) >> 11
#define M_ROW7 const V p7 = LVF(mb_K, 224), q7 = LVF(mb_K, 240);
// DC only: (16383 (8 dc + 32)) >> 20 = (8 dc + 32 - (1 if positive)) >> 6 for every 16 bit dc (tested)
#define M_DC(b) { const V x = __vaddshs(__vslh(__vsplth(LV16(b, 0), 0), __vspltish(3)), __vslh(__vspltish(1), __vspltish(5))), v = __vsrah(__vadduhm(x, __vcmpgtsh(x, z)), __vspltish(6)); \
    SV16(v, b, 0); SV16(v, b, 16); SV16(v, b, 32); SV16(v, b, 48); SV16(v, b, 64); SV16(v, b, 80); SV16(v, b, 96); SV16(v, b, 112); }
// DC and 63: 16383 (8 dc + 32) = 16384 x - x, and the table
#define M_T(i) SV16(__vsrah(__vperm(__vadduwm(c, LVF(mb_T, 32 * i)), __vadduwm(c, LVF(mb_T, 32 * i + 16)), hi), four), b, 16 * i);
#define M_DC63(b) { const V four = __vspltish(4), x = __vadduwm(__vupkhsh(__vslh(__vsplth(LV16(b, 0), 0), __vspltish(3))), __vslw(__vspltisw(1), __vspltisw(5))), c = __vsubuwm(__vslw(x, __vspltisw(14)), x); \
    M_T(0) M_T(1) M_T(2) M_T(3) M_T(4) M_T(5) M_T(6) M_T(7) }

// ---- into the picture. All loads first, then the sums, then the stores: cl keeps a load behind every store it cannot prove apart
#define M_EIGHT(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7)
#define M_ROWS(d, s) u8 *d##0 = d, *d##1 = d##0 + s, *d##2 = d##1 + s, *d##3 = d##2 + s, *d##4 = d##3 + s, *d##5 = d##4 + s, *d##6 = d##5 + s, *d##7 = d##6 + s;
#define M_LR(i) const V l##i = LV16(l, 16 * i), r##i = LV16(r, 16 * i);
#define M_OLD16(i) const V o##i = __lvx(d##i, 0);
#define M_SUM16(i) const V p##i = __vaddshs(__vmrghb(z, o##i), l##i), q##i = __vaddshs(__vmrglb(z, o##i), r##i);
#define M_PACK16(i) const V t##i = __vpkshus(p##i, q##i);
#define M_PUT16(i) const V t##i = __vpkshus(l##i, r##i);
#define M_STORE16(i) __stvx(t##i, d##i, 0);
// two blocks side by side: whole rows of 16
MB_INL void mb_pair(u8* d, int s, const s16* l, const s16* r, int intra, const V z)
{
    M_ROWS(d, s) M_EIGHT(M_LR) if (intra) { M_EIGHT(M_PUT16) M_EIGHT(M_STORE16) } else { M_EIGHT(M_OLD16) M_EIGHT(M_SUM16) M_EIGHT(M_PACK16) M_EIGHT(M_STORE16) }
}
// one block in each of two planes, rows of 8: cb and cr. l and r: residuals, a zero block leaves the picture as it is (only when adding)
#define M_OLD8(i) const V o##i = __lvlx(d##i, 0), e##i = __lvlx(f##i, 0);
#define M_SUM8(i) const V p##i = __vaddshs(__vmrghb(z, o##i), l##i), q##i = __vaddshs(__vmrghb(z, e##i), r##i);
#define M_PACK8(i) const V t##i = __vpkshus(p##i, p##i), u##i = __vpkshus(q##i, q##i);
#define M_PUT8(i) const V t##i = __vpkshus(l##i, l##i), u##i = __vpkshus(r##i, r##i);
#define M_STORE8(i) __stvewx(t##i, d##i, 0); __stvewx(t##i, d##i, 4); __stvewx(u##i, f##i, 0); __stvewx(u##i, f##i, 4);
MB_INL void mb_two(u8* d, u8* f, int s, const s16* l, const s16* r, int intra, const V z)
{
    M_ROWS(d, s) M_ROWS(f, s) M_EIGHT(M_LR) if (intra) { M_EIGHT(M_PUT8) M_EIGHT(M_STORE8) } else { M_EIGHT(M_OLD8) M_EIGHT(M_SUM8) M_EIGHT(M_PACK8) M_EIGHT(M_STORE8) }
}

static void mb_residual(u8* y, u8* cb, u8* cr, int ys, int cs, s16 (*blocks)[64], const u8* kind, int intra, int interlaced, int chroma422)
{
    M_CONSTANTS const int n = chroma422 ? 8 : 6; int i; const s16* at[8];
    for (i = 0; i < n; i++) {
        s16* b = blocks[i]; const unsigned k = kind[i]; at[i] = b;
        if (k == 0) M_FULL(b)
        else if (k == 3) { M_SMALL(b, M_ODD5, M_ROW7) }
        else if (k == 1) { M_SMALL(b, M_ODD4, ) }
        else if (k == 4) M_DC63(b)
        else if (k == 2) M_DC(b)
        else at[i] = mb_zero;
    }
    { const int s = interlaced ? 2 * ys : ys, o = interlaced ? ys : 8 * ys; if ((kind[0] & kind[1]) != 255) mb_pair(y, s, at[0], at[1], intra, z); if ((kind[2] & kind[3]) != 255) mb_pair(y + o, s, at[2], at[3], intra, z); }
    { const int f = interlaced && chroma422, s = f ? 2 * cs : cs, o = f ? cs : 8 * cs;
      for (i = 4; i < n; i += 2) if ((kind[i] & kind[i + 1]) != 255) mb_two(cb + (i > 5 ? o : 0), cr + (i > 5 ? o : 0), s, at[i], at[i + 1], intra, z); }
#if MB_CLEAR == 1
    for (i = 0; i < n; i++) if (kind[i] != 255) __dcbz128(0, blocks[i]);
#elif MB_CLEAR == 2
    for (i = 0; i < n; i++) if (kind[i] != 255) { s16* b = blocks[i]; __stvx(z, b, 0); __stvx(z, b, 16); __stvx(z, b, 32); __stvx(z, b, 48); __stvx(z, b, 64); __stvx(z, b, 80); __stvx(z, b, 96); __stvx(z, b, 112); }
#endif
}
#endif
