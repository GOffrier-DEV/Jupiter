// Prototype: idct8 of idct_vmx.h without arrays and loops, all values in registers. Same arithmetic, same bits. Include after idct_vmx.h
#define SIDE_(n, w1, w2, w3, w4, w5, w6, w7, C) \
    V n##p = C, n##q = __vmaddfp(x2, w2, z), n##r = __vmaddfp(x2, w6, z), n##b0 = __vmaddfp(x1, w1, z), n##b1 = __vmaddfp(x1, w3, z), n##b2 = __vmaddfp(x1, w5, z), n##b3 = __vmaddfp(x1, w7, z), n##e = n##p, n##f = n##p; \
    n##b0 = __vmaddfp(x3, w3, n##b0); n##b1 = __vnmsubfp(x3, w7, n##b1); n##b2 = __vnmsubfp(x3, w1, n##b2); n##b3 = __vnmsubfp(x3, w5, n##b3); \
    if (!four) { n##e = __vmaddfp(x4, w4, n##p); n##f = __vnmsubfp(x4, w4, n##p); n##q = __vmaddfp(x6, w6, n##q); n##r = __vnmsubfp(x6, w2, n##r); \
        n##b0 = __vmaddfp(x5, w5, n##b0); n##b1 = __vnmsubfp(x5, w1, n##b1); n##b2 = __vmaddfp(x5, w7, n##b2); n##b3 = __vmaddfp(x5, w3, n##b3); \
        n##b0 = __vmaddfp(x7, w7, n##b0); n##b1 = __vnmsubfp(x7, w5, n##b1); n##b2 = __vmaddfp(x7, w3, n##b2); n##b3 = __vnmsubfp(x7, w1, n##b3); } \
    V n##a0 = __vaddfp(n##e, n##q), n##a3 = __vsubfp(n##e, n##q), n##a1 = __vaddfp(n##f, n##r), n##a2 = __vsubfp(n##f, n##r);
#define SUM_(n) V n = __vadduwm(__vctsxs(h##n, 7), __vctsxs(l##n, 0));
#define HALF_(o, U, rnd, sh) V o##0, o##1, o##2, o##3, o##4, o##5, o##6, o##7; { V x0 = __vcfsx(U(r0), 0), x1 = __vcfsx(U(r1), 0), x2 = __vcfsx(U(r2), 0), x3 = __vcfsx(U(r3), 0); V x4, x5, x6, x7; if (!four) { x4 = __vcfsx(U(r4), 0); x5 = __vcfsx(U(r5), 0); x6 = __vcfsx(U(r6), 0); x7 = __vcfsx(U(r7), 0); } \
    SIDE_(h, k1, k2, k3, k4, k5, k6, k7, __vmaddfp(x0, k4, z)) SIDE_(l, k9, k10, k11, k0, k13, k14, k15, __vmaddfp(x0, k0, rnd)) SUM_(a0) SUM_(a1) SUM_(a2) SUM_(a3) SUM_(b0) SUM_(b1) SUM_(b2) SUM_(b3) \
    o##0 = __vsraw(__vadduwm(a0, b0), sh); o##7 = __vsraw(__vsubuwm(a0, b0), sh); o##1 = __vsraw(__vadduwm(a1, b1), sh); o##6 = __vsraw(__vsubuwm(a1, b1), sh); o##2 = __vsraw(__vadduwm(a2, b2), sh); o##5 = __vsraw(__vsubuwm(a2, b2), sh); o##3 = __vsraw(__vadduwm(a3, b3), sh); o##4 = __vsraw(__vsubuwm(a3, b3), sh); }
#define K_(i) V k##i = LVF(KW + 4*i, 0);
#define ROW_(i) V v##i = __vpkswss(m##i, n##i);
#define OLD_(i, p) v##i = __vaddshs(__vmrghb(z, __lvlx(p, 0)), v##i);
#define PK_(i) v##i = __vpkshus(v##i, z); V c##i = __vspltw(v##i, 0), g##i = __vspltw(v##i, 1);
#define PUT_(i, p) __stvewx(c##i, p, 0); __stvewx(g##i, p, 4);
INL void idct8f(u8* d, const s16* in, int s, const int add, const int four)
{
    const V z = __vspltisw(0), s11 = __vspltisw(11), s20 = __vadduwm(__vspltisw(10), __vspltisw(10)); K_(0) K_(1) K_(2) K_(3) K_(4) K_(5) K_(6) K_(7) K_(8) K_(9) K_(10) K_(11) K_(12) K_(13) K_(14) K_(15)
    V r0 = LV16(in, 0), r1 = LV16(in, 16), r2 = LV16(in, 32), r3 = LV16(in, 48), r4, r5, r6, r7; if (!four) { r4 = LV16(in, 64); r5 = LV16(in, 80); r6 = LV16(in, 96); r7 = LV16(in, 112); }
    V only = __vor(__vor(r1, r2), r3); if (!four) only = __vor(only, __vor(__vor(r4, r5), __vor(r6, r7))); only = __vcmpequh(only, z); const V dc = __vslh(r0, __vspltish(3));
    HALF_(p, __vupkhsh, k8, s11) V q0, q1, q2, q3, q4, q5, q6, q7; if (!four) { HALF_(t, __vupklsh, k8, s11) q0 = t0; q1 = t1; q2 = t2; q3 = t3; q4 = t4; q5 = t5; q6 = t6; q7 = t7; } else q0 = q1 = q2 = q3 = q4 = q5 = q6 = q7 = z;
    r0 = __vsel(__vpkuwum(p0, q0), dc, only); r1 = __vsel(__vpkuwum(p1, q1), dc, only); r2 = __vsel(__vpkuwum(p2, q2), dc, only); r3 = __vsel(__vpkuwum(p3, q3), dc, only); r4 = __vsel(__vpkuwum(p4, q4), dc, only); r5 = __vsel(__vpkuwum(p5, q5), dc, only); r6 = __vsel(__vpkuwum(p6, q6), dc, only); r7 = __vsel(__vpkuwum(p7, q7), dc, only);
    { V a0 = __vmrghh(r0, r4), a1 = __vmrglh(r0, r4), a2 = __vmrghh(r1, r5), a3 = __vmrglh(r1, r5), a4 = __vmrghh(r2, r6), a5 = __vmrglh(r2, r6), a6 = __vmrghh(r3, r7), a7 = __vmrglh(r3, r7);
      V b0 = __vmrghh(a0, a4), b1 = __vmrglh(a0, a4), b2 = __vmrghh(a2, a6), b3 = __vmrglh(a2, a6), b4 = __vmrghh(a1, a5), b5 = __vmrglh(a1, a5), b6 = __vmrghh(a3, a7), b7 = __vmrglh(a3, a7);
      r0 = __vmrghh(b0, b2); r1 = __vmrglh(b0, b2); r2 = __vmrghh(b1, b3); r3 = __vmrglh(b1, b3); if (!four) { r4 = __vmrghh(b4, b6); r5 = __vmrglh(b4, b6); r6 = __vmrghh(b5, b7); r7 = __vmrglh(b5, b7); } }
    HALF_(m, __vupkhsh, k12, s20) HALF_(n, __vupklsh, k12, s20)
    u8 *d1 = d + s, *d2 = d1 + s, *d3 = d2 + s, *d4 = d3 + s, *d5 = d4 + s, *d6 = d5 + s, *d7 = d6 + s;
    ROW_(0) ROW_(1) ROW_(2) ROW_(3) ROW_(4) ROW_(5) ROW_(6) ROW_(7) if (add) { OLD_(0, d) OLD_(1, d1) OLD_(2, d2) OLD_(3, d3) OLD_(4, d4) OLD_(5, d5) OLD_(6, d6) OLD_(7, d7) }
    PK_(0) PK_(1) PK_(2) PK_(3) PK_(4) PK_(5) PK_(6) PK_(7) PUT_(0, d) PUT_(1, d1) PUT_(2, d2) PUT_(3, d3) PUT_(4, d4) PUT_(5, d5) PUT_(6, d6) PUT_(7, d7)
}
NOI void idct_addf(u8* d, const s16* in, int s) { idct8f(d, in, s, 1, 0); }
NOI void idct_putf(u8* d, const s16* in, int s) { idct8f(d, in, s, 0, 0); }
NOI void idct_add44f(u8* d, const s16* in, int s) { idct8f(d, in, s, 1, 1); }
NOI void idct_put44f(u8* d, const s16* in, int s) { idct8f(d, in, s, 0, 1); }
