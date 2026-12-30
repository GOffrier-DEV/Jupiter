// VC-1 / WMV3 pixel routines in VMX128, the same results as FFmpeg's vc1dsp.c. There is no integer multiply, so every weight is a sum of shifts in 16 bits. How this stays exact:
//  (8 H + L + 4) >> 3 = H + ((L + 4) >> 3): the big part H may wrap (the result is cut to 16 bits anyway), only the small part L has to fit. L is halved once more, floor((2 e + l + 4) / 8) = (e + (l >> 1) + 2) >> 2.
//  With |coefficient| <= 4096 all of it fits (|e| + |l| / 2 <= 8 |c|). The last step (>> 7) is H + (L >> 3) + 8 >> 4: the even half plus L is at most 28680, the odd half at most 20480 and is added with saturation as the very last
//  step, so a sum that does not fit ends at +-2047, which gives 0 or 255 like the true value. Bigger inputs (nothing a real encoder writes) go to the plain C code.
// No arrays of vectors and no loops over them: cl leaves such arrays in memory.
#ifndef WMV_DSP_H
#define WMV_DSP_H
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#include <vectorintrinsics.h>
typedef __vector4 V;
#define LV16 __lvx
#define SV16 __stvx
#define SE16 __stvewx
#define LW32(p) __lvx(p, 0)
#define LV32F(p) __lvx(p, 0)
#define LB16 __lvlx
#define NOI __declspec(noinline)
#define A16 __declspec(align(16))
#else
#include "emu_w.h"
#define LW32(p) LV32(p, 0)
#define LV32F(p) LV32(p, 0)
#define NOI __attribute__((noinline))
#define A16 __attribute__((aligned(16)))
#endif
#define INL static __forceinline
typedef unsigned char U; typedef short S;
#define ADD __vadduhm
#define SUB __vsubuhm
#define SRA __vsrah
#define SHL __vslh
#define HI __vmrghh
#define LO __vmrglh
static int clip8(int x) { return x < 0 ? 0 : x > 255 ? 255 : x; }
// ---- plain C, for the tests and for inputs out of range
static void c_row8(const S* s, int st, int* o, int r, int extra, int sh)
{
    int t1 = 12 * (s[0] + s[4*st]) + r, t2 = 12 * (s[0] - s[4*st]) + r, t3 = 16 * s[2*st] + 6 * s[6*st], t4 = 6 * s[2*st] - 16 * s[6*st]; const int t5 = t1 + t3, t6 = t2 + t4, t7 = t2 - t4, t8 = t1 - t3;
    t1 = 16 * s[st] + 15 * s[3*st] + 9 * s[5*st] + 4 * s[7*st]; t2 = 15 * s[st] - 4 * s[3*st] - 16 * s[5*st] - 9 * s[7*st]; t3 = 9 * s[st] - 16 * s[3*st] + 4 * s[5*st] + 15 * s[7*st]; t4 = 4 * s[st] - 9 * s[3*st] + 15 * s[5*st] - 16 * s[7*st];
    o[0] = (t5 + t1) >> sh; o[1] = (t6 + t2) >> sh; o[2] = (t7 + t3) >> sh; o[3] = (t8 + t4) >> sh; o[4] = (t8 - t4 + extra) >> sh; o[5] = (t7 - t3 + extra) >> sh; o[6] = (t6 - t2 + extra) >> sh; o[7] = (t5 - t1 + extra) >> sh;
}
static void c_row4(const S* s, int st, int* o, int r, int sh) { const int t1 = 17 * (s[0] + s[2*st]) + r, t2 = 17 * (s[0] - s[2*st]) + r, t3 = 22 * s[st] + 10 * s[3*st], t4 = 22 * s[3*st] - 10 * s[st]; o[0] = (t1 + t3) >> sh; o[1] = (t2 - t4) >> sh; o[2] = (t2 + t4) >> sh; o[3] = (t1 - t3) >> sh; }
NOI static void c_t88(S* b) { S t[64]; int o[8]; for (int i = 0; i < 8; i++) { c_row8(b + i, 8, o, 4, 0, 3); for (int k = 0; k < 8; k++) t[8*i + k] = (S)o[k]; } for (int i = 0; i < 8; i++) { c_row8(t + i, 8, o, 64, 1, 7); for (int k = 0; k < 8; k++) b[8*k + i] = (S)o[k]; } }
static void c_addb(U* d, int s, const S* b, int w, int h) { for (int y = 0; y < h; y++, d += s, b += 8) for (int x = 0; x < w; x++) d[x] = (U)clip8(d[x] + b[x]); }
NOI static void c_a88(U* d, int s, S* b) { c_t88(b); c_addb(d, s, b, 8, 8); }
NOI static void c_a84(U* d, int s, S* b) { int o[8]; for (int i = 0; i < 4; i++) { c_row8(b + 8*i, 1, o, 4, 0, 3); for (int k = 0; k < 8; k++) b[8*i + k] = (S)o[k]; } for (int i = 0; i < 8; i++) { c_row4(b + i, 8, o, 64, 7); for (int k = 0; k < 4; k++) d[k*s + i] = (U)clip8(d[k*s + i] + o[k]); } }
NOI static void c_a48(U* d, int s, S* b) { int o[8]; for (int i = 0; i < 8; i++) { c_row4(b + 8*i, 1, o, 4, 3); for (int k = 0; k < 4; k++) b[8*i + k] = (S)o[k]; } for (int i = 0; i < 4; i++) { c_row8(b + i, 8, o, 64, 1, 7); for (int k = 0; k < 8; k++) d[k*s + i] = (U)clip8(d[k*s + i] + o[k]); } }
NOI static void c_a44(U* d, int s, S* b) { int o[4]; for (int i = 0; i < 4; i++) { c_row4(b + 8*i, 1, o, 4, 3); for (int k = 0; k < 4; k++) b[8*i + k] = (S)o[k]; } for (int i = 0; i < 4; i++) { c_row4(b + i, 8, o, 64, 7); for (int k = 0; k < 4; k++) d[k*s + i] = (U)clip8(d[k*s + i] + o[k]); } }
// ---- vector transforms. Constants: K1 = 1, K2 = 2, K8 = 8, S3 = 3, S4 = 4 (halfwords)
#define T_CONST const V z = __vspltisw(0), K1 = __vspltish(1), K2 = __vspltish(2), K4 = __vspltish(4), K8 = __vspltish(8), S3 = __vspltish(3); (void)S3; (void)K1;
// eight point: common part. p: name for this pass
#define T8_PARTS(p, s0, s1, s2, s3, s4, s5, s6, s7) \
    const V p##a = ADD(s0, s4), p##b = SUB(s0, s4), p##d2 = ADD(s2, s2), p##d6 = ADD(s6, s6), p##d1 = ADD(s1, s1), p##d3 = ADD(s3, s3), p##d5 = ADD(s5, s5), p##d7 = ADD(s7, s7), \
        p##x = ADD(p##d2, s6), p##y = SUB(s2, p##d6), p##a2 = ADD(p##a, p##a), p##b2 = ADD(p##b, p##b), p##f1 = ADD(p##d1, p##d1), p##f3 = ADD(p##d3, p##d3), p##f5 = ADD(p##d5, p##d5), p##f7 = ADD(p##d7, p##d7), \
        p##E0 = ADD(p##a, p##x), p##E3 = SUB(p##a, p##x), p##E1 = ADD(p##b, p##y), p##E2 = SUB(p##b, p##y), p##e0 = SUB(p##a2, s6), p##e3 = ADD(p##a2, s6), p##e1 = SUB(p##b2, s2), p##e2 = ADD(p##b2, s2), \
        p##m0 = ADD(p##d1, s5), p##m1 = ADD(p##d5, s7), p##m2 = SUB(p##d7, p##d3), p##m3 = SUB(p##d5, s3), p##n0 = ADD(p##f7, s5), p##n1 = ADD(p##f3, s7), p##n2 = SUB(p##f5, s7), p##n3 = ADD(s3, s5), \
        p##O0 = ADD(p##m0, p##d3), p##O1 = SUB(p##d1, p##m1), p##O2 = ADD(p##m2, s1), p##O3 = SUB(p##m3, p##d7), p##l0 = SUB(p##n0, s3), p##l1 = ADD(p##n1, s1), p##l2 = ADD(p##n2, s1), p##l3 = SUB(p##f1, p##n3), \
        p##h0 = SRA(p##l0, K1), p##h1 = __vavgsh(p##l1, z), p##h2 = SRA(p##l2, K1), p##h3 = SRA(p##l3, K1);     /* l1 has the other sign: h1 = -(-l1 >> 1) */
// first pass, >> 3 with 4 to round
#define T8_FIRST(p, o) \
    const V p##r0 = ADD(p##e0, K2), p##r1 = ADD(p##e1, K2), p##r2 = ADD(p##e2, K2), p##r3 = ADD(p##e3, K2), p##g0 = __vavgsh(p##l0, z), p##g1 = SRA(p##l1, K1), p##g2 = __vavgsh(p##l2, z), p##g3 = __vavgsh(p##l3, z), \
        p##u0 = SRA(ADD(p##r0, p##h0), K2), p##u1 = SRA(SUB(p##r1, p##h1), K2), p##u2 = SRA(ADD(p##r2, p##h2), K2), p##u3 = SRA(ADD(p##r3, p##h3), K2), p##u4 = SRA(SUB(p##r3, p##g3), K2), p##u5 = SRA(SUB(p##r2, p##g2), K2), p##u6 = SRA(ADD(p##r1, p##g1), K2), p##u7 = SRA(SUB(p##r0, p##g0), K2), \
        p##v0 = ADD(p##E0, p##O0), p##v1 = ADD(p##E1, p##O1), p##v2 = ADD(p##E2, p##O2), p##v3 = ADD(p##E3, p##O3), p##v4 = SUB(p##E3, p##O3), p##v5 = SUB(p##E2, p##O2), p##v6 = SUB(p##E1, p##O1), p##v7 = SUB(p##E0, p##O0), \
        o##0 = ADD(p##v0, p##u0), o##1 = ADD(p##v1, p##u1), o##2 = ADD(p##v2, p##u2), o##3 = ADD(p##v3, p##u3), o##4 = ADD(p##v4, p##u4), o##5 = ADD(p##v5, p##u5), o##6 = ADD(p##v6, p##u6), o##7 = ADD(p##v7, p##u7);
// second pass, >> 7 with 64, 65 for the lower four
#define T8_LAST(p, o) \
    const V p##r0 = ADD(p##E0, K8), p##r1 = ADD(p##E1, K8), p##r2 = ADD(p##E2, K8), p##r3 = ADD(p##E3, K8), \
        p##u0 = SRA(ADD(p##e0, p##h0), K2), p##u1 = SRA(SUB(p##e1, p##h1), K2), p##u2 = SRA(ADD(p##e2, p##h2), K2), p##u3 = SRA(ADD(p##e3, p##h3), K2), p##u4 = SRA(SUB(p##e3, p##h3), K2), p##u5 = SRA(SUB(p##e2, p##h2), K2), p##u6 = SRA(ADD(p##e1, p##h1), K2), p##u7 = SRA(SUB(p##e0, p##h0), K2), \
        p##v0 = ADD(p##r0, p##u0), p##v1 = ADD(p##r1, p##u1), p##v2 = ADD(p##r2, p##u2), p##v3 = ADD(p##r3, p##u3), p##v4 = ADD(p##r3, p##u4), p##v5 = ADD(p##r2, p##u5), p##v6 = ADD(p##r1, p##u6), p##v7 = ADD(p##r0, p##u7), \
        o##0 = SRA(__vaddshs(p##v0, p##O0), K4), o##1 = SRA(__vaddshs(p##v1, p##O1), K4), o##2 = SRA(__vaddshs(p##v2, p##O2), K4), o##3 = SRA(__vaddshs(p##v3, p##O3), K4), \
        o##4 = SRA(__vsubshs(p##v4, p##O3), K4), o##5 = SRA(__vsubshs(p##v5, p##O2), K4), o##6 = SRA(__vsubshs(p##v6, p##O1), K4), o##7 = SRA(__vsubshs(p##v7, p##O0), K4);
// four point: 17 (s0 +- s2), 22 s1 + 10 s3, 10 s1 - 22 s3
#define T4_PARTS(p, s0, s1, s2, s3) \
    const V p##a = ADD(s0, s2), p##b = SUB(s0, s2), p##q = ADD(s1, s1), p##w = ADD(s3, s3), p##a2 = ADD(p##a, p##a), p##b2 = ADD(p##b, p##b), p##m = ADD(ADD(p##q, s1), s3), p##n = SUB(s1, ADD(p##w, s3)), \
        p##g = SUB(p##w, p##q), p##k = ADD(p##w, p##q), p##l0 = ADD(p##a, p##g), p##l3 = SUB(p##a, p##g), p##l1 = ADD(p##b, p##k), p##l2 = SUB(p##b, p##k);
#define T4_FIRST(p, o) \
    const V p##u0 = SRA(ADD(p##l0, K4), S3), p##u1 = SRA(ADD(p##l1, K4), S3), p##u2 = SRA(ADD(p##l2, K4), S3), p##u3 = SRA(ADD(p##l3, K4), S3), p##v0 = ADD(p##a2, p##m), p##v3 = SUB(p##a2, p##m), p##v1 = ADD(p##b2, p##n), p##v2 = SUB(p##b2, p##n), \
        o##0 = ADD(p##v0, p##u0), o##1 = ADD(p##v1, p##u1), o##2 = ADD(p##v2, p##u2), o##3 = ADD(p##v3, p##u3);
#define T4_LAST(p, o) \
    const V p##ra = ADD(p##a2, K8), p##rb = ADD(p##b2, K8), p##u0 = ADD(p##ra, SRA(p##l0, S3)), p##u1 = ADD(p##rb, SRA(p##l1, S3)), p##u2 = ADD(p##rb, SRA(p##l2, S3)), p##u3 = ADD(p##ra, SRA(p##l3, S3)), \
        o##0 = SRA(__vaddshs(p##u0, p##m), K4), o##1 = SRA(__vaddshs(p##u1, p##n), K4), o##2 = SRA(__vsubshs(p##u2, p##n), K4), o##3 = SRA(__vsubshs(p##u3, p##m), K4);
#define TURN8(p, i, o) \
    const V p##0 = HI(i##0, i##4), p##1 = LO(i##0, i##4), p##2 = HI(i##1, i##5), p##3 = LO(i##1, i##5), p##4 = HI(i##2, i##6), p##5 = LO(i##2, i##6), p##6 = HI(i##3, i##7), p##7 = LO(i##3, i##7), \
        p##8 = HI(p##0, p##4), p##9 = LO(p##0, p##4), p##A = HI(p##2, p##6), p##B = LO(p##2, p##6), p##C = HI(p##1, p##5), p##D = LO(p##1, p##5), p##E = HI(p##3, p##7), p##F = LO(p##3, p##7), \
        o##0 = HI(p##8, p##A), o##1 = LO(p##8, p##A), o##2 = HI(p##9, p##B), o##3 = LO(p##9, p##B), o##4 = HI(p##C, p##E), o##5 = LO(p##C, p##E), o##6 = HI(p##D, p##F), o##7 = LO(p##D, p##F);
#define HALF2(v) __vsldoi(v, v, 8)
// is any of the eight values outside -4096..4095 (T_WIDE) ; sum of (x + 4096) with or
#define T_SEEN8(r, c) __vor(__vor(__vor(ADD(r##0, c), ADD(r##1, c)), __vor(ADD(r##2, c), ADD(r##3, c))), __vor(__vor(ADD(r##4, c), ADD(r##5, c)), __vor(ADD(r##6, c), ADD(r##7, c))))
#define T_SEEN4(r, c) __vor(__vor(ADD(r##0, c), ADD(r##1, c)), __vor(ADD(r##2, c), ADD(r##3, c)))
#define T_LIMIT const V c4096 = SHL(K1, __vspltish(12)), top3 = SHL(__vspltish(-1), __vspltish(13));      /* bits above 8191 */
#define T_IFBAD(seen) unsigned cr; __vcmpequwR(__vand(seen, top3), z, &cr); if (!(cr & 0x80))
INL void left8(V p, U* d) { const V f = __vspltw(p, 0), g = __vspltw(p, 1); __stvewx(f, d, 0); __stvewx(g, d, 4); }      // the left 8 bytes
#define ROWS8(d, s) U *d##0 = d, *d##1 = d##0 + s, *d##2 = d##1 + s, *d##3 = d##2 + s, *d##4 = d##3 + s, *d##5 = d##4 + s, *d##6 = d##5 + s, *d##7 = d##6 + s;
#define ROWS4(d, s) U *d##0 = d, *d##1 = d##0 + s, *d##2 = d##1 + s, *d##3 = d##2 + s;
#define OLD(i) const V w##i = __vmrghb(z, __lvlx(d##i, 0));
#define SUM(i, r) const V x##i = __vaddshs(w##i, r);
#define PK(i) const V y##i = __vpkshus(x##i, x##i);
// block of coefficients -> residual in place (vc1_inv_trans_8x8)
NOI void w_t88(S* b)
{
    T_CONST T_LIMIT const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48), r4 = LV16(b, 64), r5 = LV16(b, 80), r6 = LV16(b, 96), r7 = LV16(b, 112);
    T8_PARTS(p, r0, r1, r2, r3, r4, r5, r6, r7) T8_FIRST(p, m) TURN8(t, m, n) T8_PARTS(q, n0, n1, n2, n3, n4, n5, n6, n7) T8_LAST(q, o)
    const V c1024 = SHL(K1, __vspltish(10)), s2 = __vspltish(2); const V seen = __vor(__vor(T_SEEN8(r, c4096), T_SEEN8(m, c4096)), SHL(T_SEEN8(o, c1024), s2));      // a residual beyond +-1024 may be a cut one
    T_IFBAD(seen) { c_t88(b); return; } SV16(o0, b, 0); SV16(o1, b, 16); SV16(o2, b, 32); SV16(o3, b, 48); SV16(o4, b, 64); SV16(o5, b, 80); SV16(o6, b, 96); SV16(o7, b, 112);
}
// transform and add, d: 8 bytes aligned
NOI void w_a88(U* d, int s, S* b)
{
    T_CONST T_LIMIT const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48), r4 = LV16(b, 64), r5 = LV16(b, 80), r6 = LV16(b, 96), r7 = LV16(b, 112); ROWS8(d, s)
    T8_PARTS(p, r0, r1, r2, r3, r4, r5, r6, r7) T8_FIRST(p, m) TURN8(t, m, n) T8_PARTS(q, n0, n1, n2, n3, n4, n5, n6, n7) T8_LAST(q, o) const V seen = __vor(T_SEEN8(r, c4096), T_SEEN8(m, c4096));
    OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) SUM(0, o0) SUM(1, o1) SUM(2, o2) SUM(3, o3) SUM(4, o4) SUM(5, o5) SUM(6, o6) SUM(7, o7) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7)
    T_IFBAD(seen) { c_a88(d, s, b); return; }
#define OUT(i) __stvewx(y##i, d##i, 0); __stvewx(y##i, d##i, 4);
    OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7)
}
// four rows of eight coefficients
NOI void w_a84(U* d, int s, S* b)
{
    T_CONST T_LIMIT const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48); ROWS4(d, s)
    const V a0 = HI(r0, r2), a1 = LO(r0, r2), a2 = HI(r1, r3), a3 = LO(r1, r3), c0 = HI(a0, a2), c2 = LO(a0, a2), c4 = HI(a1, a3), c6 = LO(a1, a3), c1 = HALF2(c0), c3 = HALF2(c2), c5 = HALF2(c4), c7 = HALF2(c6);
    T8_PARTS(p, c0, c1, c2, c3, c4, c5, c6, c7) T8_FIRST(p, m)
    const V e0 = HI(m0, m4), e1 = HI(m1, m5), e2 = HI(m2, m6), e3 = HI(m3, m7), f0 = HI(e0, e2), f1 = LO(e0, e2), f2 = HI(e1, e3), f3 = LO(e1, e3), n0 = HI(f0, f2), n1 = LO(f0, f2), n2 = HI(f1, f3), n3 = LO(f1, f3);
    T4_PARTS(q, n0, n1, n2, n3) T4_LAST(q, o) const V seen = __vor(T_SEEN4(r, c4096), T_SEEN4(n, c4096)); OLD(0) OLD(1) OLD(2) OLD(3) SUM(0, o0) SUM(1, o1) SUM(2, o2) SUM(3, o3) PK(0) PK(1) PK(2) PK(3)
    T_IFBAD(seen) { c_a84(d, s, b); return; } OUT(0) OUT(1) OUT(2) OUT(3)
}
#define SUM2(i, r) const V x##i = __vaddshs(w##i, r);
#define OUT4(i) const V k##i = __vspltw(y##i, 0);
#define ST4(i) __stvewx(k##i, d##i, 0);
// eight rows of four; d: 4 bytes aligned, b: 8 bytes aligned
NOI void w_a48(U* d, int s, S* b)
{
    T_CONST T_LIMIT const V r0 = LB16(b, 0), r1 = LB16(b, 16), r2 = LB16(b, 32), r3 = LB16(b, 48), r4 = LB16(b, 64), r5 = LB16(b, 80), r6 = LB16(b, 96), r7 = LB16(b, 112); ROWS8(d, s)
    const V a0 = HI(r0, r4), a1 = HI(r1, r5), a2 = HI(r2, r6), a3 = HI(r3, r7), e0 = HI(a0, a2), e1 = LO(a0, a2), e2 = HI(a1, a3), e3 = LO(a1, a3), c0 = HI(e0, e2), c1 = LO(e0, e2), c2 = HI(e1, e3), c3 = LO(e1, e3);
    T4_PARTS(p, c0, c1, c2, c3) T4_FIRST(p, m) const V f0 = HI(m0, m2), f1 = LO(m0, m2), f2 = HI(m1, m3), f3 = LO(m1, m3), n0 = HI(f0, f2), n2 = LO(f0, f2), n4 = HI(f1, f3), n6 = LO(f1, f3), n1 = HALF2(n0), n3 = HALF2(n2), n5 = HALF2(n4), n7 = HALF2(n6);
    T8_PARTS(q, n0, n1, n2, n3, n4, n5, n6, n7) T8_LAST(q, o) const V seen = __vor(T_SEEN4(c, c4096), T_SEEN4(m, c4096));
    OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) SUM(0, o0) SUM(1, o1) SUM(2, o2) SUM(3, o3) SUM(4, o4) SUM(5, o5) SUM(6, o6) SUM(7, o7) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7) OUT4(0) OUT4(1) OUT4(2) OUT4(3) OUT4(4) OUT4(5) OUT4(6) OUT4(7)
    T_IFBAD(seen) { c_a48(d, s, b); return; } ST4(0) ST4(1) ST4(2) ST4(3) ST4(4) ST4(5) ST4(6) ST4(7)
}
NOI void w_a44(U* d, int s, S* b)
{
    T_CONST T_LIMIT const V r0 = LB16(b, 0), r1 = LB16(b, 16), r2 = LB16(b, 32), r3 = LB16(b, 48), a0 = HI(r0, r2), a1 = HI(r1, r3), c0 = HI(a0, a1), c2 = LO(a0, a1), c1 = HALF2(c0), c3 = HALF2(c2); ROWS4(d, s)
    T4_PARTS(p, c0, c1, c2, c3) T4_FIRST(p, m) const V e0 = HI(m0, m2), e1 = HI(m1, m3), n0 = HI(e0, e1), n2 = LO(e0, e1), n1 = HALF2(n0), n3 = HALF2(n2); T4_PARTS(q, n0, n1, n2, n3) T4_LAST(q, o)
    const V seen = __vor(__vor(ADD(c0, c4096), ADD(c2, c4096)), __vor(ADD(n0, c4096), ADD(n2, c4096))); OLD(0) OLD(1) OLD(2) OLD(3) SUM(0, o0) SUM(1, o1) SUM(2, o2) SUM(3, o3) PK(0) PK(1) PK(2) PK(3) OUT4(0) OUT4(1) OUT4(2) OUT4(3)
    T_IFBAD(seen) { c_a44(d, s, b); return; } ST4(0) ST4(1) ST4(2) ST4(3)
}
// only DC. 32 bit sums; first step (3 dc + 1) >> 1 or (17 dc + 4) >> 3, second (3 x + 16) >> 5, (12 x + 64) >> 7 which is the same, or (17 x + 64) >> 7
INL V dc_first(const S* b, const int four)
{
    const V x = __vupkhsh(__vsplth(LB16(b, 0), 0)), one = __vspltisw(1); return four ? __vsraw(__vadduwm(__vadduwm(__vslw(x, __vspltisw(4)), x), __vspltisw(4)), __vspltisw(3)) : __vsraw(__vadduwm(__vadduwm(__vadduwm(x, x), x), one), one);
}
INL V dc_last(V x, const int four) { V r = four ? __vsraw(__vadduwm(__vadduwm(__vslw(x, __vspltisw(4)), x), __vslw(__vspltisw(1), __vspltisw(6))), __vspltisw(7)) : __vsraw(__vadduwm(__vadduwm(__vadduwm(x, x), x), __vslw(__vspltisw(1), __vspltisw(4))), __vspltisw(5)); return __vpkswss(r, r); }
NOI void w_d88(U* d, int s, S* b) { const V z = __vspltisw(0), v = dc_last(dc_first(b, 0), 0); ROWS8(d, s) OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) SUM(0, v) SUM(1, v) SUM(2, v) SUM(3, v) SUM(4, v) SUM(5, v) SUM(6, v) SUM(7, v) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7) }
NOI void w_d84(U* d, int s, S* b) { const V z = __vspltisw(0), v = dc_last(dc_first(b, 0), 1); ROWS4(d, s) OLD(0) OLD(1) OLD(2) OLD(3) SUM(0, v) SUM(1, v) SUM(2, v) SUM(3, v) PK(0) PK(1) PK(2) PK(3) OUT(0) OUT(1) OUT(2) OUT(3) }
NOI void w_d48(U* d, int s, S* b) { const V z = __vspltisw(0), v = dc_last(dc_first(b, 1), 0); ROWS8(d, s) OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) SUM(0, v) SUM(1, v) SUM(2, v) SUM(3, v) SUM(4, v) SUM(5, v) SUM(6, v) SUM(7, v) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7) OUT4(0) OUT4(1) OUT4(2) OUT4(3) OUT4(4) OUT4(5) OUT4(6) OUT4(7) ST4(0) ST4(1) ST4(2) ST4(3) ST4(4) ST4(5) ST4(6) ST4(7) }
NOI void w_d44(U* d, int s, S* b) { const V z = __vspltisw(0), v = dc_last(dc_first(b, 1), 1); ROWS4(d, s) OLD(0) OLD(1) OLD(2) OLD(3) SUM(0, v) SUM(1, v) SUM(2, v) SUM(3, v) PK(0) PK(1) PK(2) PK(3) OUT4(0) OUT4(1) OUT4(2) OUT4(3) ST4(0) ST4(1) ST4(2) ST4(3) }
// ---- bicubic prediction. 53 b + 18 c - 4 a - 3 d = 4 X + Y, X = 4 (3 b + c) + b - a - d, Y = b + d + 2 c; the 3/4 filter is the same from the other side; 9 (b + c) - (a + d) = 8 s + (s - t). Rounding goes to the small part, as above
#define F_X(a, b, c, d, w) SUB(ADD(SHL(ADD(ADD(ADD(b, b), b), c), K2), b), w)
#define F_Y(b, c, d) ADD(ADD(b, d), ADD(c, c))
// one filter step of eight values. kind: 1, 2, 3. big: 1 = the end of a filter in 8 bit range (>> 6 / >> 4), 2 = the end after a first pass (>> 7), 0 = first pass, shift sh, R in full
INL V filt(V a, V b, V c, V d, const int kind, const int end, const V R, const V sh, const V K1, const V K2, const V K3, const V K4)
{
    const V w = ADD(a, d); if (kind == 2) { const V s = ADD(b, c), u = ADD(SUB(s, w), R); return end == 2 ? SRA(ADD(s, SRA(u, K3)), K4) : SRA(ADD(SHL(s, K3), u), end ? K4 : sh); }
    const V x = kind == 1 ? F_X(a, b, c, d, w) : F_X(d, c, b, a, w), y = ADD(kind == 1 ? F_Y(b, c, d) : F_Y(c, b, a), R); if (!end) return SRA(ADD(SHL(x, K2), y), sh); const V v = ADD(x, SRA(y, K2)); return SRA(v, end == 2 ? ADD(K4, K1) : K4);
}
A16 static const S MCR[8][8] = { { 32, 32, 32, 32, 32, 32, 32, 32 }, { 31, 31, 31, 31, 31, 31, 31, 31 }, { 8, 8, 8, 8, 8, 8, 8, 8 }, { 7, 7, 7, 7, 7, 7, 7, 7 }, { 64, 64, 64, 64, 64, 64, 64, 64 }, { 63, 63, 63, 63, 63, 63, 63, 63 }, { 0 }, { 1, 1, 1, 1, 1, 1, 1, 1 } };
template <int W16, int H, int VV, int AVG> INL void mc(U* d, const U* s, int st, int rnd)
{
    const V z = __vspltisw(0), K1 = __vspltish(1), K2 = __vspltish(2), K3 = __vspltish(3), K4 = __vspltish(4); int n = W16 ? 16 : 8;
    if (!H && !VV) { do { V p = __vor(__lvlx(s, 0), __lvrx(s, 16)); s += st; if (W16) { if (AVG) p = __vavgub(p, __lvx(d, 0)); __stvx(p, d, 0); } else { if (AVG) p = __vavgub(p, __lvlx(d, 0)); left8(p, d); } d += st; } while (--n); return; }
    // rounding: only across: r = rnd, only down: r = 1 - rnd, both: first pass (1 << (shift - 1)) + rnd - 1, then 64 - rnd
    const int shift = (H == 2 ? 1 : 5) + (VV == 2 ? 1 : 5) >> 1; const V Rf = ADD(LV16(MCR[6 + rnd], 0), SUB(SHL(K1, __vspltish(shift - 1)), K1)), sh = __vspltish(shift);
    const V Rl = H && VV ? LV16(MCR[4 + rnd], 0) : H ? LV16(MCR[(H == 2 ? 2 : 0) + rnd], 0) : LV16(MCR[(VV == 2 ? 2 : 0) + 1 - rnd], 0); const U* q = H ? s - 1 : s; V a0, a1, a2, b0, b1, b2, c0, c1, c2;
#define MC_LOAD(p, n) const V p = __vor(__lvlx(q, 0), __lvrx(q, 16)); n##0 = __vmrghb(z, p); n##1 = __vmrglb(z, p); if (W16 && H) { const V p2 = __vor(__lvlx(q, 16), __lvrx(q, 32)); n##2 = __vmrghb(z, p2); } q += st;
    if (VV) { q -= st; { MC_LOAD(p, a) } { MC_LOAD(p, b) } { MC_LOAD(p, c) } }
    do
    {
        V t0, t1, t2, o0, o1;
        if (VV) { V e0, e1, e2; MC_LOAD(p, e) const int end = H ? 0 : 1; const V R = H ? Rf : Rl; t0 = filt(a0, b0, c0, e0, VV, end, R, sh, K1, K2, K3, K4); if (W16 || H) t1 = filt(a1, b1, c1, e1, VV, end, R, sh, K1, K2, K3, K4); if (W16 && H) t2 = filt(a2, b2, c2, e2, VV, end, R, sh, K1, K2, K3, K4); a0 = b0; a1 = b1; a2 = b2; b0 = c0; b1 = c1; b2 = c2; c0 = e0; c1 = e1; c2 = e2; }
        else { MC_LOAD(p, t) }
        if (H) { const int end = VV ? 2 : 1; o0 = filt(t0, __vsldoi(t0, t1, 2), __vsldoi(t0, t1, 4), __vsldoi(t0, t1, 6), H, end, Rl, sh, K1, K2, K3, K4); if (W16) o1 = filt(t1, __vsldoi(t1, t2, 2), __vsldoi(t1, t2, 4), __vsldoi(t1, t2, 6), H, end, Rl, sh, K1, K2, K3, K4); } else { o0 = t0; o1 = t1; }
        if (W16) { V r = __vpkshus(o0, o1); if (AVG) r = __vavgub(r, __lvx(d, 0)); __stvx(r, d, 0); } else { V r = __vpkshus(o0, o0); if (AVG) left8(__vavgub(r, __lvlx(d, 0)), d); else { __stvewx(r, d, 0); __stvewx(r, d, 4); } }
        d += st;
    } while (--n);
}
// ---- chroma, bilinear, x and y in quarters (0..3): (16 sums + 8 or 7) >> 4 is FFmpeg's (.. + 32 or 28) >> 6, because all its weights divide by 4
A16 static const S CM[4][2][8] = { { { 0 }, { 0 } }, { { -1, -1, -1, -1, -1, -1, -1, -1 }, { 0 } }, { { 0 }, { -1, -1, -1, -1, -1, -1, -1, -1 } }, { { -1, -1, -1, -1, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1, -1, -1, -1 } } };
template <int AVG> INL void chroma(U* d, const U* s, int st, int n, int x, int y, int less, const int w8)
{
    const V z = __vspltisw(0), K2 = __vspltish(2), K4 = __vspltish(4), R = ADD(__vspltish(8), less ? __vspltish(-1) : z), h1 = LV16(CM[x][0], 0), h2 = LV16(CM[x][1], 0), v1 = LV16(CM[y][0], 0), v2 = LV16(CM[y][1], 0);
#define CH_ROW(o) { const V p = __vor(__lvlx(s, 0), __lvrx(s, 16)), P = __vmrghb(z, p), D = SUB(__vmrghb(z, __vsldoi(p, p, 1)), P); o = ADD(SHL(P, K2), ADD(__vand(D, h1), __vand(ADD(D, D), h2))); s += st; }
    V a, b; CH_ROW(a) do { CH_ROW(b) const V D = SUB(b, a), t = ADD(ADD(SHL(a, K2), R), ADD(__vand(D, v1), __vand(ADD(D, D), v2))), o = SRA(t, K4); V r = __vpkshus(o, o); if (AVG) { const V k = __lvlx(d, 0); r = __vavgub(r, k); } a = b; const V f = __vspltw(r, 0), g = __vspltw(r, 1); __stvewx(f, d, 0); if (w8) __stvewx(g, d, 4); d += st; } while (--n);
}
// ---- blocks into the picture, 8 bytes aligned
NOI void w_puts(const S* b, U* d, int s)                                   // residual + 128
{
    const V z = __vspltisw(0), k = SHL(__vspltish(1), __vspltish(7)); ROWS8(d, s)
#define PS(i) const V r##i = __vaddshs(LV16(b, 16 * i), k), y##i = __vpkshus(r##i, r##i);
    PS(0) PS(1) PS(2) PS(3) PS(4) PS(5) PS(6) PS(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7)
}
NOI void w_putu(const S* b, U* d, int s)
{
    ROWS8(d, s)
#define PU(i) const V r##i = LV16(b, 16 * i), y##i = __vpkshus(r##i, r##i);
    PU(0) PU(1) PU(2) PU(3) PU(4) PU(5) PU(6) PU(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7)
}
NOI void w_adds(const S* b, U* d, int s)
{
    const V z = __vspltisw(0); ROWS8(d, s)
#define PA(i) const V x##i = __vaddshs(w##i, LV16(b, 16 * i));
    OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) PA(0) PA(1) PA(2) PA(3) PA(4) PA(5) PA(6) PA(7) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7)
}
// ---- overlap smoothing between blocks of 16 bit residuals: a - ((d1 + 7 - r) >> 3) and so on, as (8 a - d1 + r) >> 3 = a + ((r - d1) >> 3)
A16 static const S OVR[4][8] = { { 4, 4, 4, 4, 4, 4, 4, 4 }, { 4, 3, 4, 3, 4, 3, 4, 3 }, { 3, 3, 3, 3, 3, 3, 3, 3 }, { 3, 4, 3, 4, 3, 4, 3, 4 } };
#define OV_CORE(a, b, c, d, r1) const V S3 = __vspltish(3), qr = SUB(__vspltish(7), r1), d1 = SUB(a, d), d2 = ADD(d1, SUB(b, c)), \
    na = ADD(a, SRA(SUB(r1, d1), S3)), nb = ADD(b, SRA(SUB(qr, d2), S3)), nc = ADD(c, SRA(ADD(d2, r1), S3)), nd = ADD(d, SRA(ADD(d1, qr), S3));
NOI void w_ovv(S* t, S* b) { const V a = LV16(t, 96), e = LV16(t, 112), c = LV16(b, 0), d = LV16(b, 16), r1 = LV16(OVR[1], 0); OV_CORE(a, e, c, d, r1) SV16(na, t, 96); SV16(nb, t, 112); SV16(nc, b, 0); SV16(nd, b, 16); }
NOI void w_ovh(S* l, S* r, int ls, int rs, int flags)
{
    ls *= 2; rs *= 2;
#define OH(i) const V r##i = __vsldoi(LV16(l, i * ls), LV16(r, i * rs), 12);
    OH(0) OH(1) OH(2) OH(3) OH(4) OH(5) OH(6) OH(7)
    const V a0 = HI(r0, r4), a1 = HI(r1, r5), a2 = HI(r2, r6), a3 = HI(r3, r7), e0 = HI(a0, a2), e1 = LO(a0, a2), e2 = HI(a1, a3), e3 = LO(a1, a3), a = HI(e0, e2), b = LO(e0, e2), c = HI(e1, e3), d = LO(e1, e3), q = LV16(OVR[flags & 3], 0); OV_CORE(a, b, c, d, q)
    const V f0 = HI(na, nb), f1 = LO(na, nb), g0 = HI(nc, nd), g1 = LO(nc, nd);
#define OS(v, k, p, o) { const V w = __vspltw(v, k); SE16(w, p, o); }
    OS(f0, 0, l, 12) OS(f0, 1, l, ls + 12) OS(f0, 2, l, 2*ls + 12) OS(f0, 3, l, 3*ls + 12) OS(f1, 0, l, 4*ls + 12) OS(f1, 1, l, 5*ls + 12) OS(f1, 2, l, 6*ls + 12) OS(f1, 3, l, 7*ls + 12)
    OS(g0, 0, r, 0) OS(g0, 1, r, rs) OS(g0, 2, r, 2*rs) OS(g0, 3, r, 3*rs) OS(g1, 0, r, 4*rs) OS(g1, 1, r, 5*rs) OS(g1, 2, r, 6*rs) OS(g1, 3, r, 7*rs)
}
// ---- loop filter. Eight lines across an edge (P4 | P5) at once; the third line of every four decides for the other three
A16 static const U THIRD[16] = { 4, 5, 4, 5, 4, 5, 4, 5, 12, 13, 12, 13, 12, 13, 12, 13 };
#define F5(x) ADD(SHL(x, K2), x)
INL V fabs16(V v, V z) { return __vmaxsh(v, SUB(z, v)); }
INL V deblock(V P1, V P2, V P3, V P4, V P5, V P6, V P7, V P8, V pq, V z, V third)          // what to add to P4 and take from P5
{
    const V K1 = __vspltish(1), K2 = __vspltish(2), K3 = __vspltish(3), K4 = __vspltish(4), x = SUB(P4, P5), y = SUB(P3, P6), x1 = SUB(P2, P3), y1 = SUB(P1, P4), x2 = SUB(P6, P7), y2 = SUB(P5, P8);
    const V s = SRA(ADD(SUB(ADD(y, y), F5(x)), K4), K3), a1 = fabs16(SRA(ADD(SUB(ADD(y1, y1), F5(x1)), K4), K3), z), a2 = fabs16(SRA(ADD(SUB(ADD(y2, y2), F5(x2)), K4), K3), z), a0 = fabs16(s, z), a3 = __vminsh(a1, a2), clip = SRA(fabs16(x, z), K1);
    const V own = __vand(__vand(__vcmpgtsh(pq, a0), __vcmpgtsh(a0, a3)), __vcmpgtsh(clip, z)), g = SUB(a0, a3), d = __vminsh(SRA(F5(g), K3), clip), neg = __vcmpgtsh(z, s), differ = __vxor(neg, __vcmpgtsh(z, x));
    const V m = __vand(__vand(own, __vperm(own, own, third)), differ), e = __vand(d, m); return SUB(__vxor(e, neg), neg);      // e or -e
}
A16 static const S PQV[32][8] = {
#define Q8(n) { n, n, n, n, n, n, n, n }
    Q8(0), Q8(1), Q8(2), Q8(3), Q8(4), Q8(5), Q8(6), Q8(7), Q8(8), Q8(9), Q8(10), Q8(11), Q8(12), Q8(13), Q8(14), Q8(15), Q8(16), Q8(17), Q8(18), Q8(19), Q8(20), Q8(21), Q8(22), Q8(23), Q8(24), Q8(25), Q8(26), Q8(27), Q8(28), Q8(29), Q8(30), Q8(31) };
A16 static const int PWV[64][4] = {
#define W4_(n) { n, n, n, n }, { n + 1, n + 1, n + 1, n + 1 }, { n + 2, n + 2, n + 2, n + 2 }, { n + 3, n + 3, n + 3, n + 3 }
    W4_(0), W4_(4), W4_(8), W4_(12), W4_(16), W4_(20), W4_(24), W4_(28), W4_(32), W4_(36), W4_(40), W4_(44), W4_(48), W4_(52), W4_(56), W4_(60) };
template <int N> INL void lfv(U* d, int s, int pq)                          // horizontal edge, N wide
{
    const V z = __vspltisw(0), q = LV16(PQV[pq & 31], 0), third = __lvx(THIRD, 0); const U* p = d - 4 * s;
#define LFL(i) const V b##i = N == 16 ? __lvx(p, i * s) : __lvlx(p, i * s);
    LFL(0) LFL(1) LFL(2) LFL(3) LFL(4) LFL(5) LFL(6) LFL(7)
#define UH(i) __vmrghb(z, b##i)
#define UL(i) __vmrglb(z, b##i)
    const V e = deblock(UH(0), UH(1), UH(2), UH(3), UH(4), UH(5), UH(6), UH(7), q, z, third); V f = z; if (N == 16) f = deblock(UL(0), UL(1), UL(2), UL(3), UL(4), UL(5), UL(6), UL(7), q, z, third);
    { unsigned cr; __vcmpequwR(__vor(e, f), z, &cr); if (cr & 0x80) return; }
    const V n4 = __vpkshus(ADD(UH(3), e), N == 16 ? ADD(UL(3), f) : z), n5 = __vpkshus(SUB(UH(4), e), N == 16 ? SUB(UL(4), f) : z);
    if (N == 16) { __stvx(n4, d, -s); __stvx(n5, d, 0); } else if (N == 8) { left8(n4, d - s); left8(n5, d); } else { const V g = __vspltw(n4, 0), h = __vspltw(n5, 0); __stvewx(g, d, -s); __stvewx(h, d, 0); }
}
template <int N> INL void lfh8(U* d, int s, int pq)                         // vertical edge, N = 4 or 8 lines
{
    const V z = __vspltisw(0), q = LV16(PQV[pq & 31], 0), third = __lvx(THIRD, 0); const U* p = d - 4;
#define LHL(i) const V r##i = i < N ? __vor(__lvlx(p, i * s), __lvrx(p, i * s + 16)) : z;
    LHL(0) LHL(1) LHL(2) LHL(3) LHL(4) LHL(5) LHL(6) LHL(7)
    const V t0 = __vmrghb(r0, r4), t1 = __vmrghb(r1, r5), t2 = __vmrghb(r2, r6), t3 = __vmrghb(r3, r7), u0 = __vmrghb(t0, t2), u1 = __vmrglb(t0, t2), u2 = __vmrghb(t1, t3), u3 = __vmrglb(t1, t3), v0 = __vmrghb(u0, u2), v1 = __vmrglb(u0, u2), v2 = __vmrghb(u1, u3), v3 = __vmrglb(u1, u3);
    const V p4 = __vmrglb(z, v1), p5 = __vmrghb(z, v2), e = deblock(__vmrghb(z, v0), __vmrglb(z, v0), __vmrghb(z, v1), p4, p5, __vmrglb(z, v2), __vmrghb(z, v3), __vmrglb(z, v3), q, z, third);
    { unsigned cr; __vcmpequwR(e, z, &cr); if (cr & 0x80) return; } const V n4 = __vpkshus(ADD(p4, e), z), n5 = __vpkshus(SUB(p5, e), z);
#define LHS(i) if (i < N) { const V g = __vspltb(n4, i), h = __vspltb(n5, i); __stvebx(g, d, i * s - 1); __stvebx(h, d, i * s); }
    LHS(0) LHS(1) LHS(2) LHS(3) LHS(4) LHS(5) LHS(6) LHS(7)
}
NOI void w_lv4(U* d, int s, int pq) { lfv<4>(d, s, pq); } NOI void w_lv8(U* d, int s, int pq) { lfv<8>(d, s, pq); } NOI void w_lv16(U* d, int s, int pq) { lfv<16>(d, s, pq); }
NOI void w_lh4(U* d, int s, int pq) { lfh8<4>(d, s, pq); } NOI void w_lh8(U* d, int s, int pq) { lfh8<8>(d, s, pq); } NOI void w_lh16(U* d, int s, int pq) { lfh8<8>(d, s, pq); lfh8<8>(d + 8 * s, s, pq); }
// ---- half sample prediction with both roundings (WMV1, WMV2 chroma, VC-1's bilinear mode)
template <int W16, int M, int AVG, int LESS> INL void hpel(U* d, const U* s, int st, int n)
{
    const V one = __vspltisb(1); const int X = M & 1, Y = M >> 1; V pa, pe;
#define HP_ROW(a, e) { const V p = __vor(__lvlx(s, 0), __lvrx(s, 16)); s += st; if (X) { const V q = __vor(__lvlx(s, 1 - st), __lvrx(s, 17 - st)); a = __vavgub(p, q); e = __vand(__vxor(p, q), one); if (LESS) a = __vsububm(a, e); } else { a = p; e = one; } }
    if (Y) HP_ROW(pa, pe)
    do
    {
        V a, e, t; HP_ROW(a, e) if (!Y) t = a; else { t = __vavgub(pa, a); const V odd = __vand(__vxor(pa, a), one); if (!X) { if (LESS) t = __vsububm(t, odd); } else t = __vsububm(t, LESS ? __vandc(odd, __vor(pe, e)) : __vand(odd, __vor(pe, e))); pa = a; pe = e; }
        if (W16) { if (AVG) t = __vavgub(t, __lvx(d, 0)); __stvx(t, d, 0); } else { if (AVG) t = __vavgub(t, __lvlx(d, 0)); left8(t, d); } d += st;
    } while (--n);
}
// ---- WMV2 luma: 8x8, the half filter 9 9 -1 -1, cut to 8 bits after each direction, quarter positions averaged. M: 0..7 as in wmv2dec.c
INL V half8(V a, V b, V c, V d, const V K3, const V K4, const V K8) { const V s = ADD(b, c); return SRA(ADD(ADD(SHL(s, K3), SUB(s, ADD(a, d))), K8), K4); }
template <int M> INL void mspel(U* d, const U* s, int st)
{
    const V z = __vspltisw(0), K3 = __vspltish(3), K4 = __vspltish(4), K8 = __vspltish(8); int n = 8;
#define MS_IN(p, h, v) const V p = __vor(__lvlx(s, -1), __lvrx(s, 15)); s += st; { if (M < 4 || M > 4) { const V a = __vmrghb(z, p), b = __vmrghb(z, __vsldoi(p, p, 1)), c = __vmrghb(z, __vsldoi(p, p, 2)), e = __vmrghb(z, __vsldoi(p, p, 3)); h = half8(a, b, c, e, K3, K4, K8); h = __vmrghb(z, __vpkshus(h, h)); } v = __vmrghb(z, __vsldoi(p, p, M == 7 ? 2 : 1)); }
    if (M < 4) { do { V h, v; const U* q = s; (void)q; MS_IN(p, h, v) V r = __vpkshus(h, h); if (M == 1) r = __vavgub(r, __vsldoi(p, p, 1)); if (M == 3) r = __vavgub(r, __vsldoi(p, p, 2)); left8(r, d); d += st; } while (--n); return; }
    V h0, h1, h2, v0, v1, v2; s -= st; { MS_IN(p, h0, v0) } { MS_IN(p, h1, v1) } { MS_IN(p, h2, v2) }
    do { V h3, v3, r; MS_IN(p, h3, v3) if (M == 4) { r = half8(v0, v1, v2, v3, K3, K4, K8); r = __vpkshus(r, r); } else { r = half8(h0, h1, h2, h3, K3, K4, K8); r = __vpkshus(r, r); if (M != 6) { const V t = half8(v0, v1, v2, v3, K3, K4, K8); r = __vavgub(r, __vpkshus(t, t)); } } left8(r, d); d += st; h0 = h1; h1 = h2; h2 = h3; v0 = v1; v1 = v2; v2 = v3; } while (--n);
}
// ---- levels of an intra block: times scale (up to 63), then add with the sign; zeros and DC stay. Floats are exact: 32768 * 63 < 2^24. The product is cut to 16 bits before its sign is taken, as in C
NOI void w_scale(S* b, int scale, int add)
{
    A16 static const S ONE[8] = { -1, 0, 0, 0, 0, 0, 0, 0 }; const V z = __vspltisw(0), q = LV16(PQV[add & 31], 0), k = __vcfsx(LW32(PWV[scale & 63]), 0), dc = LV16(b, 0);
#define SC(i) const V r##i = LV16(b, 16 * i), h##i = __vcfsx(__vupkhsh(r##i), 0), l##i = __vcfsx(__vupklsh(r##i), 0), H##i = __vctsxs(__vmulfp(h##i, k), 0), L##i = __vctsxs(__vmulfp(l##i, k), 0), p##i = __vpkuwum(H##i, L##i), n##i = __vcmpgtsh(z, p##i), a##i = SUB(__vxor(q, n##i), n##i), o##i = ADD(p##i, __vandc(a##i, __vcmpequh(r##i, z)));
    SC(0) SC(1) SC(2) SC(3) SC(4) SC(5) SC(6) SC(7) const V o = __vsel(o0, dc, LV16(ONE, 0)); SV16(o, b, 0); SV16(o1, b, 16); SV16(o2, b, 32); SV16(o3, b, 48); SV16(o4, b, 64); SV16(o5, b, 80); SV16(o6, b, 96); SV16(o7, b, 112);
}
// ---- WMV2's own 8x8 transform. Products in floats: 4017 * 4096 < 2^24, so with |coefficient| <= 4096 (all but 0 and 4 of a line, which are only shifted) they are exact; sums and the factor 181 in 32 bit integers
A16 static const float W2K[8][4] = {
#define F4(x) { x, x, x, x }
    F4(0.f), F4(2841.f), F4(2676.f), F4(2408.f), F4(2048.f), F4(1609.f), F4(1108.f), F4(565.f) };
#define AW __vadduwm
#define SW __vsubuwm
#define X181(x) AW(AW(AW(__vslw(x, c7), __vslw(x, c5)), AW(__vslw(x, c4), __vslw(x, c2))), x)
#define W2_ROWS const int w1 = 2841, w2 = 2676, w3 = 2408, w5 = 1609, w6 = 1108, w7 = 565;
NOI static void c_w2(U* d, int s, S* b, int add)
{
    W2_ROWS int i, a0, a1, a2, a3, a4, a5, a6, a7, s1, s2;
    for (i = 0; i < 8; i++) { S* p = b + 8*i; a1 = w1*p[1] + w7*p[7]; a7 = w7*p[1] - w1*p[7]; a5 = w5*p[5] + w3*p[3]; a3 = w3*p[5] - w5*p[3]; a2 = w2*p[2] + w6*p[6]; a6 = w6*p[2] - w2*p[6]; a0 = 2048*p[0] + 2048*p[4]; a4 = 2048*p[0] - 2048*p[4]; s1 = (int)(181U*(a1 - a5 + a7 - a3) + 128) >> 8; s2 = (int)(181U*(a1 - a5 - a7 + a3) + 128) >> 8;
        p[0] = (S)((a0 + a2 + a1 + a5 + 128) >> 8); p[1] = (S)((a4 + a6 + s1 + 128) >> 8); p[2] = (S)((a4 - a6 + s2 + 128) >> 8); p[3] = (S)((a0 - a2 + a7 + a3 + 128) >> 8); p[4] = (S)((a0 - a2 - a7 - a3 + 128) >> 8); p[5] = (S)((a4 - a6 - s2 + 128) >> 8); p[6] = (S)((a4 + a6 - s1 + 128) >> 8); p[7] = (S)((a0 + a2 - a1 - a5 + 128) >> 8); }
    for (i = 0; i < 8; i++) { S* p = b + i; a1 = (w1*p[8] + w7*p[56] + 4) >> 3; a7 = (w7*p[8] - w1*p[56] + 4) >> 3; a5 = (w5*p[40] + w3*p[24] + 4) >> 3; a3 = (w3*p[40] - w5*p[24] + 4) >> 3; a2 = (w2*p[16] + w6*p[48] + 4) >> 3; a6 = (w6*p[16] - w2*p[48] + 4) >> 3; a0 = (2048*p[0] + 2048*p[32]) >> 3; a4 = (2048*p[0] - 2048*p[32]) >> 3; s1 = (int)(181U*(a1 - a5 + a7 - a3) + 128) >> 8; s2 = (int)(181U*(a1 - a5 - a7 + a3) + 128) >> 8;
        const int o[8] = { a0 + a2 + a1 + a5, a4 + a6 + s1, a4 - a6 + s2, a0 - a2 + a7 + a3, a0 - a2 - a7 - a3, a4 - a6 - s2, a4 + a6 - s1, a0 + a2 - a1 - a5 }; for (int k = 0; k < 8; k++) { U* q = d + k*s + i; *q = (U)clip8((S)((o[k] + 8192) >> 14) + (add ? *q : 0)); } }
}
// one direction, four lanes. U: unpack left or right half; pass 0: >> 8, pass 1: products >> 3, sums >> 14
#define W2_HALF(o, UN, r, pass) V o##0, o##1, o##2, o##3, o##4, o##5, o##6, o##7; { \
    const V x1 = __vcfsx(UN(r##1), 0), x2 = __vcfsx(UN(r##2), 0), x3 = __vcfsx(UN(r##3), 0), x5 = __vcfsx(UN(r##5), 0), x6 = __vcfsx(UN(r##6), 0), x7 = __vcfsx(UN(r##7), 0), in0_ = UN(r##0), in4_ = UN(r##4); \
    const V p1 = __vmulfp(x1, k1), p7 = __vmulfp(x1, k7), p5 = __vmulfp(x3, k3), p3 = __vmulfp(x3, k5), p2 = __vmulfp(x2, k2), p6 = __vmulfp(x2, k6); \
    V a1 = __vctsxs(__vmaddfp(x7, k7, p1), 0), a7 = __vctsxs(__vnmsubfp(x7, k1, p7), 0), a5 = __vctsxs(__vmaddfp(x5, k5, p5), 0), a3 = SW(__vctsxs(__vmulfp(x5, k3), 0), __vctsxs(p3, 0)), a2 = __vctsxs(__vmaddfp(x6, k6, p2), 0), a6 = __vctsxs(__vnmsubfp(x6, k2, p6), 0); \
    if (pass) { a1 = __vsraw(AW(a1, c4), c3); a7 = __vsraw(AW(a7, c4), c3); a5 = __vsraw(AW(a5, c4), c3); a3 = __vsraw(AW(a3, c4), c3); a2 = __vsraw(AW(a2, c4), c3); a6 = __vsraw(AW(a6, c4), c3); } \
    const V a0 = AW(__vslw(AW(in0_, in4_), pass ? c8 : c11), rnd##pass), a4 = AW(__vslw(SW(in0_, in4_), pass ? c8 : c11), rnd##pass), t = SW(a1, a5), u = SW(a7, a3), tu = AW(t, u), tv = SW(t, u), s1 = __vsraw(AW(X181(tu), c128), c8), s2 = __vsraw(AW(X181(tv), c128), c8); \
    const V e = AW(a0, a2), f = SW(a0, a2), g = AW(a4, a6), h = SW(a4, a6), m = AW(a1, a5), n = AW(a7, a3), sh = pass ? c14 : c8; \
    o##0 = __vsraw(AW(e, m), sh); o##1 = __vsraw(AW(g, s1), sh); o##2 = __vsraw(AW(h, s2), sh); o##3 = __vsraw(AW(f, n), sh); o##4 = __vsraw(SW(f, n), sh); o##5 = __vsraw(SW(h, s2), sh); o##6 = __vsraw(SW(g, s1), sh); o##7 = __vsraw(SW(e, m), sh); }
#define W2_PACK(o, a, b) const V o##0 = __vpkuwum(a##0, b##0), o##1 = __vpkuwum(a##1, b##1), o##2 = __vpkuwum(a##2, b##2), o##3 = __vpkuwum(a##3, b##3), o##4 = __vpkuwum(a##4, b##4), o##5 = __vpkuwum(a##5, b##5), o##6 = __vpkuwum(a##6, b##6), o##7 = __vpkuwum(a##7, b##7);
#define SEEN6(r) __vor(__vor(__vor(ADD(r##1, c4096), ADD(r##2, c4096)), __vor(ADD(r##3, c4096), ADD(r##5, c4096))), __vor(ADD(r##6, c4096), ADD(r##7, c4096)))
INL void w2(U* d, int s, S* b, const int add)
{
    const V K1 = __vspltish(1), z = __vspltisw(0); T_LIMIT ROWS8(d, s) const V b0 = LV16(b, 0), b1 = LV16(b, 16), b2 = LV16(b, 32), b3 = LV16(b, 48), b4 = LV16(b, 64), b5 = LV16(b, 80), b6 = LV16(b, 96), b7 = LV16(b, 112);
    const V k1 = LV32F(W2K[1]), k2 = LV32F(W2K[2]), k3 = LV32F(W2K[3]), k5 = LV32F(W2K[5]), k6 = LV32F(W2K[6]), k7 = LV32F(W2K[7]);
    const V c2 = __vspltisw(2), c3 = __vspltisw(3), c4 = __vspltisw(4), c5 = __vspltisw(5), c7 = __vspltisw(7), c8 = __vspltisw(8), c11 = __vspltisw(11), c14 = __vspltisw(14), one = __vspltisw(1), c128 = __vslw(one, c7), rnd0 = c128, rnd1 = __vslw(one, __vspltisw(13));
    TURN8(t, b, r) W2_HALF(g, __vupkhsh, r, 0) W2_HALF(h, __vupklsh, r, 0) W2_PACK(m, g, h) TURN8(v, m, n) W2_HALF(i, __vupkhsh, n, 1) W2_HALF(j, __vupklsh, n, 1) W2_PACK(o, i, j) const V seen = __vor(SEEN6(r), SEEN6(n));
    T_IFBAD(seen) { c_w2(d, s, b, add); return; }
    if (add) { OLD(0) OLD(1) OLD(2) OLD(3) OLD(4) OLD(5) OLD(6) OLD(7) SUM(0, o0) SUM(1, o1) SUM(2, o2) SUM(3, o3) SUM(4, o4) SUM(5, o5) SUM(6, o6) SUM(7, o7) PK(0) PK(1) PK(2) PK(3) PK(4) PK(5) PK(6) PK(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7) }
    else {
#define PO(i) const V y##i = __vpkshus(o##i, o##i);
        PO(0) PO(1) PO(2) PO(3) PO(4) PO(5) PO(6) PO(7) OUT(0) OUT(1) OUT(2) OUT(3) OUT(4) OUT(5) OUT(6) OUT(7) }
}
NOI void w_w2add(U* d, int s, S* b) { w2(d, s, b, 1); } NOI void w_w2put(U* d, int s, S* b) { w2(d, s, b, 0); }
// ---- loop filter by whole rows of macroblocks. Marks: 4 bits per 16 samples of an edge, bit 0 = the first group of four
A16 static const S GROUPS[4][8] = { { 0 }, { -1, -1, -1, -1, 0, 0, 0, 0 }, { 0, 0, 0, 0, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1, -1, -1, -1 } };
#define H_(a) __vmrghb(z, a)
#define L_(a) __vmrglb(z, a)
#define ACROSS(n, p1, p2, p3, p4, p5, p6, p7, p8) { const V e = __vand(deblock(H_(p1), H_(p2), H_(p3), H_(p4), H_(p5), H_(p6), H_(p7), H_(p8), q, z, third), LV16(GROUPS[(n) & 3], 0)), f = __vand(deblock(L_(p1), L_(p2), L_(p3), L_(p4), L_(p5), L_(p6), L_(p7), L_(p8), q, z, third), LV16(GROUPS[(n) >> 2], 0)); \
    const V a4 = __vpkshus(ADD(H_(p4), e), ADD(L_(p4), f)), a5 = __vpkshus(SUB(H_(p5), e), SUB(L_(p5), f)); moved = __vor(moved, __vor(e, f)); p4 = a4; p5 = a5; }
// one horizontal edge in front of the line d, n units of 16 samples; marks: one byte per unit, every 'step' bytes
NOI void up_edge(U* d, int st, const U* marks, int step, int n, int pq)
{
    const V z = __vspltisw(0), q = LV16(PQV[pq & 31], 0), third = __lvx(THIRD, 0); const U* a = d - 4 * st;
    for (; n--; marks += step, a += 16) { const int m = *marks; if (!m) continue; const U* b = a + 4 * st; V p1 = __lvx(a, 0), p2 = __lvx(a, st), p3 = __lvx(a, 2 * st), p4 = __lvx(a, 3 * st), p5 = __lvx(b, 0), p6 = __lvx(b, st), p7 = __lvx(b, 2 * st), p8 = __lvx(b, 3 * st); V moved = z; ACROSS(m, p1, p2, p3, p4, p5, p6, p7, p8) unsigned cr; __vcmpequwR(moved, z, &cr); if (cr & 0x80) continue; __stvx(p4, (U*)a, 3 * st); __stvx(p5, (U*)b, 0); }
}
#define SHUF(o, i) \
    const V o##0 = __vmrghb(i##0, i##8), o##1 = __vmrglb(i##0, i##8), o##2 = __vmrghb(i##1, i##9), o##3 = __vmrglb(i##1, i##9), o##4 = __vmrghb(i##2, i##10), o##5 = __vmrglb(i##2, i##10), o##6 = __vmrghb(i##3, i##11), o##7 = __vmrglb(i##3, i##11), \
        o##8 = __vmrghb(i##4, i##12), o##9 = __vmrglb(i##4, i##12), o##10 = __vmrghb(i##5, i##13), o##11 = __vmrglb(i##5, i##13), o##12 = __vmrghb(i##6, i##14), o##13 = __vmrglb(i##6, i##14), o##14 = __vmrghb(i##7, i##15), o##15 = __vmrglb(i##7, i##15);
#define ALL_(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15)
#define SI_LOAD(i) const V r##i = __lvx(d, o##i);
#define SI_STORE(i) __stvx(k##i, d, o##i - 16);
#define SI_KEEP(i) p##i = t##i;
#define SI_TAKE(i) V t##i = c##i;
// all vertical edges of 16 lines (at the offsets off[0..15]; four that follow each other decide together). marks: 4 bytes per 16 samples, the edges at 0, 4, 8, 12. late: the edges at 0 and 8 come before those at 4 and 12 (progressive)
NOI void side_edges16(U* d, const int* off, const U* marks, int n, int pq, int late)
{
    const V z = __vspltisw(0), q = LV16(PQV[pq & 31], 0), third = __lvx(THIRD, 0); const int o0 = off[0], o1 = off[1], o2 = off[2], o3 = off[3], o4 = off[4], o5 = off[5], o6 = off[6], o7 = off[7], o8 = off[8], o9 = off[9], o10 = off[10], o11 = off[11], o12 = off[12], o13 = off[13], o14 = off[14], o15 = off[15];
    V p0 = z, p1 = z, p2 = z, p3 = z, p4 = z, p5 = z, p6 = z, p7 = z, p8 = z, p9 = z, p10 = z, p11 = z, p12 = z, p13 = z, p14 = z, p15 = z; V moved = z, was = z; int had = 0;       // the 16 columns before; had: marks of their middle edge still to do; was, moved: not zero if something changed in them, in the new ones
    for (int x = 0; x <= n; x++, d += 16, marks += 4)
    {
        unsigned cr; if (x == n) { moved = was; if (had) ACROSS(had, p8, p9, p10, p11, p12, p13, p14, p15) __vcmpequwR(moved, z, &cr); if (!(cr & 0x80)) { SHUF(w, p) SHUF(y, w) SHUF(v, y) SHUF(k, v) ALL_(SI_STORE) } return; }
        const int e0 = marks[0], e4 = marks[1], e8 = marks[2], e12 = marks[3]; ALL_(SI_LOAD) SHUF(a, r) SHUF(b, a) SHUF(g, b) SHUF(c, g) ALL_(SI_TAKE)
        moved = z; if (e0) ACROSS(e0, p12, p13, p14, p15, t0, t1, t2, t3) const V border = moved; moved = __vor(moved, was); if (had) ACROSS(had, p8, p9, p10, p11, p12, p13, p14, p15) __vcmpequwR(moved, z, &cr); if (!(cr & 0x80) && x) { SHUF(w, p) SHUF(y, w) SHUF(v, y) SHUF(k, v) ALL_(SI_STORE) }
        moved = border; if (late) { if (e8) ACROSS(e8, t4, t5, t6, t7, t8, t9, t10, t11) if (e4) ACROSS(e4, t0, t1, t2, t3, t4, t5, t6, t7) had = e12; }
        else { if (e4) ACROSS(e4, t0, t1, t2, t3, t4, t5, t6, t7) if (e8) ACROSS(e8, t4, t5, t6, t7, t8, t9, t10, t11) if (e12) ACROSS(e12, t8, t9, t10, t11, t12, t13, t14, t15) had = 0; }
        was = moved; ALL_(SI_KEEP)
    }
}
#endif
