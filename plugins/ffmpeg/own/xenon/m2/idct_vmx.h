// MPEG-1/2 block reconstruction for the Xenon with VMX128, bit for bit equal to FFmpeg's 8 bit simple_idct (LGPL 2.1 or later; the
// weights and shifts are taken from simple_idct_template.c, the vector code was written for this file).
//
// Input: 64 signed 16 bit coefficients stored TRANSPOSED (FF_IDCT_PERM_TRANSPOSE), dequantised, saturated, mismatch applied.
// Weights have 15 bits and there is no integer multiply on this processor. So every weight is split, w = 128*h + l with |l| <= 64;
// sums of four products with h or with l stay below 2^24 for any 16 bit input and are exact in single precision. vctsxs with scale 7
// turns the h sum into an integer times 128 in one instruction; the largest h sum, 492 * 2^15 * 128, still fits 32 bits.
//
//   idct_add / idct_put          any block
//   idct_add44 / idct_put44      coefficients only in the upper left 4x4 (both scans: last index <= 9)
//   idct_add0 / idct_put0        DC only
// put writes the block, add adds it to the prediction. d must lie on 8 bytes.
#ifndef IDCT_VMX_H
#define IDCT_VMX_H
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#include <vectorintrinsics.h>
typedef __vector4 V; typedef unsigned char u8; typedef short s16;
#define LV16 __lvx
#define LVF __lvx
#define INL static __forceinline
#define NOI __declspec(noinline)
#define A16 __declspec(align(16))
#else
#include "vmx_pc.h"
#define INL static inline __attribute__((always_inline))
#define NOI __attribute__((noinline))
#define A16 __attribute__((aligned(16)))
#endif
#define HI_(w) (((w) + 64) >> 7)
#define Q_(x) x, x, x, x
#define H_(w) Q_((float)HI_(w))
#define L_(w) Q_((float)((w) - 128*HI_(w)))
A16 static const float KW[64] = { L_(16383), H_(22725), H_(21407), H_(19266), Q_(128.f), H_(12873), H_(8867), H_(4520), Q_(1024.f), L_(22725), L_(21407), L_(19266), Q_(16383.f*32), L_(12873), L_(8867), L_(4520) };
typedef struct { V a0, a1, a2, a3, b0, b1, b2, b3; } Sum;
// one half sum (h or l) of the eight point transform; c0 already contains the rounding term
INL void part(Sum* o, const V* x, const V c0, const V w1, const V w2, const V w3, const V w4, const V w5, const V w6, const V w7, const V z, const int four)
{
    V p = c0, q = __vmaddfp(x[2], w2, z), r = __vmaddfp(x[2], w6, z), b0 = __vmaddfp(x[1], w1, z), b1 = __vmaddfp(x[1], w3, z), b2 = __vmaddfp(x[1], w5, z), b3 = __vmaddfp(x[1], w7, z), e = p, f = p;
    b0 = __vmaddfp(x[3], w3, b0); b1 = __vnmsubfp(x[3], w7, b1); b2 = __vnmsubfp(x[3], w1, b2); b3 = __vnmsubfp(x[3], w5, b3);
    if (!four) {
        e = __vmaddfp(x[4], w4, p); f = __vnmsubfp(x[4], w4, p); q = __vmaddfp(x[6], w6, q); r = __vnmsubfp(x[6], w2, r);
        b0 = __vmaddfp(x[5], w5, b0); b1 = __vnmsubfp(x[5], w1, b1); b2 = __vmaddfp(x[5], w7, b2); b3 = __vmaddfp(x[5], w3, b3);
        b0 = __vmaddfp(x[7], w7, b0); b1 = __vnmsubfp(x[7], w5, b1); b2 = __vmaddfp(x[7], w3, b2); b3 = __vnmsubfp(x[7], w1, b3);
    }
    o->a0 = __vaddfp(e, q); o->a3 = __vsubfp(e, q); o->a1 = __vaddfp(f, r); o->a2 = __vsubfp(f, r); o->b0 = b0; o->b1 = b1; o->b2 = b2; o->b3 = b3;
}
// four columns: in[] 16 bit, out[] 32 bit
INL void half(V* out, const V* in, const int low, const V rnd, const V sh, const V* k, const V z, const int four)
{
    V x[8]; int i; Sum h, l; for (i = 0; i < (four ? 4 : 8); i++) x[i] = __vcfsx(low ? __vupklsh(in[i]) : __vupkhsh(in[i]), 0);
    part(&h, x, __vmaddfp(x[0], k[4], z), k[1], k[2], k[3], k[4], k[5], k[6], k[7], z, four); part(&l, x, __vmaddfp(x[0], k[0], rnd), k[9], k[10], k[11], k[0], k[13], k[14], k[15], z, four);
#define J_(n) __vadduwm(__vctsxs(h.n, 7), __vctsxs(l.n, 0))
    { V a0 = J_(a0), a1 = J_(a1), a2 = J_(a2), a3 = J_(a3), b0 = J_(b0), b1 = J_(b1), b2 = J_(b2), b3 = J_(b3);
    out[0] = __vsraw(__vadduwm(a0, b0), sh); out[7] = __vsraw(__vsubuwm(a0, b0), sh); out[1] = __vsraw(__vadduwm(a1, b1), sh); out[6] = __vsraw(__vsubuwm(a1, b1), sh);
    out[2] = __vsraw(__vadduwm(a2, b2), sh); out[5] = __vsraw(__vsubuwm(a2, b2), sh); out[3] = __vsraw(__vadduwm(a3, b3), sh); out[4] = __vsraw(__vsubuwm(a3, b3), sh); }
}
INL void turn(V* r)
{
    V a0 = __vmrghh(r[0], r[4]), a1 = __vmrglh(r[0], r[4]), a2 = __vmrghh(r[1], r[5]), a3 = __vmrglh(r[1], r[5]), a4 = __vmrghh(r[2], r[6]), a5 = __vmrglh(r[2], r[6]), a6 = __vmrghh(r[3], r[7]), a7 = __vmrglh(r[3], r[7]);
    V b0 = __vmrghh(a0, a4), b1 = __vmrglh(a0, a4), b2 = __vmrghh(a2, a6), b3 = __vmrglh(a2, a6), b4 = __vmrghh(a1, a5), b5 = __vmrglh(a1, a5), b6 = __vmrghh(a3, a7), b7 = __vmrglh(a3, a7);
    r[0] = __vmrghh(b0, b2); r[1] = __vmrglh(b0, b2); r[2] = __vmrghh(b1, b3); r[3] = __vmrglh(b1, b3); r[4] = __vmrghh(b4, b6); r[5] = __vmrglh(b4, b6); r[6] = __vmrghh(b5, b7); r[7] = __vmrglh(b5, b7);
}
INL void put8(u8* d, V p) { p = __vmrghw(__vspltw(p, 0), __vspltw(p, 1)); __stvewx(p, d, 0); __stvewx(p, d, 4); }
INL void store(u8* d, int s, const V* a, const V* b, const V z, const int add)
{ int i; for (i = 0; i < 8; i++, d += s) { V v = __vpkswss(a[i], b[i]); if (add) v = __vaddshs(__vmrghb(z, __lvlx(d, 0)), v); put8(d, __vpkshus(v, z)); } }
INL void idct8(u8* d, const s16* in, int s, const int add, const int four)
{
    const V z = __vspltisw(0), s11 = __vspltisw(11), s20 = __vadduwm(__vspltisw(10), __vspltisw(10)); V k[16], r[8], a[8], b[8], only, dc; int i; const int n = four ? 4 : 8;
    for (i = 0; i < 16; i++) k[i] = LVF(KW + 4*i, 0);
    for (i = 0; i < n; i++) r[i] = LV16(in + 8*i, 0); // r[i] = coefficient column i, eight rows
    // rows without AC take dc*8; the general formula gives one less when |dc| > 1024
    only = __vor(__vor(r[1], r[2]), r[3]); if (!four) only = __vor(only, __vor(__vor(r[4], r[5]), __vor(r[6], r[7]))); only = __vcmpequh(only, z); dc = __vslh(r[0], __vspltish(3));
    half(a, r, 0, k[8], s11, k, z, four); if (!four) half(b, r, 1, k[8], s11, k, z, four);
    for (i = 0; i < 8; i++) r[i] = __vsel(__vpkuwum(a[i], four ? z : b[i]), dc, only);
    turn(r); // four: rows 4 to 7 are zero
    half(a, r, 0, k[12], s20, k, z, four); half(b, r, 1, k[12], s20, k, z, four); store(d, s, a, b, z, add);
}
NOI void idct_add(u8* d, const s16* in, int s) { idct8(d, in, s, 1, 0); }
NOI void idct_put(u8* d, const s16* in, int s) { idct8(d, in, s, 0, 0); }
NOI void idct_add44(u8* d, const s16* in, int s) { idct8(d, in, s, 1, 1); }
NOI void idct_put44(u8* d, const s16* in, int s) { idct8(d, in, s, 0, 1); }
INL void dc8(u8* d, int dc, int s, const int add)
{ // row pass dc*8, column pass (16383*(8*dc + 32)) >> 20
    A16 short t[8]; const V z = __vspltisw(0); V v; int i; dc = (short)(dc*8); t[0] = (short)((16383*(dc + 32)) >> 20); v = __vsplth(LV16(t, 0), 0);
    for (i = 0; i < 8; i++, d += s) put8(d, __vpkshus(add ? __vaddshs(__vmrghb(z, __lvlx(d, 0)), v) : v, z));
}
NOI void idct_add0(u8* d, const s16* in, int s) { dc8(d, in[0], s, 1); }
NOI void idct_put0(u8* d, const s16* in, int s) { dc8(d, in[0], s, 0); }
// ---- prediction: 16 or 8 samples wide, whole, h, v, hv, exact rounding (a+b+c+d+2)>>2; avg: (old + new + 1)>>1 -----------------------
#define LU8(p, o) __vor(__lvlx(p, o), __lvrx(p, (o) + 16))
INL V hv4(V a, V b, V c, V d, V one)
{ // average of averages, minus 1 where one of the inner averages was rounded up and the outer one too
    V p = __vavgub(a, b), q = __vavgub(c, d), r = __vavgub(p, q); return __vsububm(r, __vand(__vand(__vor(__vxor(a, b), __vxor(c, d)), __vxor(p, q)), one));
}
INL void mc(u8* d, const u8* s, int ds, int ss, int down, int h, const int w16, const int hx, const int vy, const int avg)
{ // ss: step from row to row in s, down: distance of the row used for v (= ss)
    V one = __vspltisb(1), a, b, t; int y; if (vy) { a = LU8(s, 0); if (hx) b = LU8(s, 1); }
    for (y = 0; y < h; y++, d += ds, s += ss) {
        if (vy) { V c = LU8(s, down); if (hx) { V e = LU8(s, down + 1); t = hv4(a, b, c, e, one); b = e; } else t = __vavgub(a, c); a = c; }
        else { t = LU8(s, 0); if (hx) t = __vavgub(t, LU8(s, 1)); }
        if (w16) { if (avg) t = __vavgub(t, __lvx(d, 0)); __stvx(t, d, 0); } else { if (avg) t = __vavgub(t, __lvlx(d, 0)); put8(d, t); }
    }
}
#define MC_(n, w, x, y, g) NOI void n(u8* d, const u8* s, int ds, int ss, int h) { mc(d, s, ds, ss, ss, h, w, x, y, g); }
MC_(put16_0, 1, 0, 0, 0) MC_(put16_h, 1, 1, 0, 0) MC_(put16_v, 1, 0, 1, 0) MC_(put16_hv, 1, 1, 1, 0) MC_(avg16_0, 1, 0, 0, 1) MC_(avg16_h, 1, 1, 0, 1) MC_(avg16_v, 1, 0, 1, 1) MC_(avg16_hv, 1, 1, 1, 1)
MC_(put8_0, 0, 0, 0, 0) MC_(put8_h, 0, 1, 0, 0) MC_(put8_v, 0, 0, 1, 0) MC_(put8_hv, 0, 1, 1, 0) MC_(avg8_0, 0, 0, 0, 1) MC_(avg8_h, 0, 1, 0, 1) MC_(avg8_v, 0, 0, 1, 1) MC_(avg8_hv, 0, 1, 1, 1)
#endif
