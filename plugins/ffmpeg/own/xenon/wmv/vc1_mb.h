// VC-1 / WMV3: a whole macroblock (4:2:0, progressive pictures and fields) built in a compact tile with VMX128: prediction from one or two directions, bilinear or bicubic luma, bilinear chroma,
// then the residual, then four tiles into the picture at once, every row stored once. Same samples as FFmpeg's vc1dsp.c, hpeldsp.c and h264chroma (LGPL 2.1 or later); written for this file.
// Include it behind wmv/dsp.h, whose transform and filter macros it uses.
//
//   void vc1_mb(Vc1Tiles* t, const Vc1Job* a)        one macroblock; rows of a picture may be done by different threads, each with its own Vc1Tiles
//   void vc1_flush(Vc1Tiles* t)                      what is still in the tiles; needed before anything else reads or writes those macroblocks (a->last does it at the end of a row)
//
// Interlaced frames: VS_LINES (as JX_WMV_LINES: every second line, source step doubled by the caller) and fieldtx. Their loop filter and overlap are other steps.
// Neighbouring 8x8 squares with one vector are done as one 16x8, chroma 4x4 as 8x4.
// Blocks of an intra macroblock with overlap: leave them out (put = 0), their place in the picture is written by a later step and holds rubbish until then.
#ifndef VC1_MB_H
#define VC1_MB_H
struct Vc1Src { const U *s, *s2; int st; U at, frac, flags, spare; };      // like JxWmvPred with addresses: s: sample 0,0 of the square (luma, or cb with s2 = cr), st: step; a copy with repeated borders needs room of its own for every source of a macroblock
struct Vc1Job { const Vc1Src* src; int nsrc; int coded, intra; unsigned type, part, dc; S (*blk)[64]; int bilinear, rnd, put, offset, fieldtx; U *y, *cb, *cr; int ys, cs, x, last; };       // coded, intra, type, part, dc as in JxWmvMb, blk: its first block. put 1: write intra blocks, offset 1: + 128. x: macroblock column; y cb cr: its place
struct Vc1Tiles { __declspec(align(128)) U px[4][384]; S res[6][64]; U *y, *cb, *cr; int ys, cs, mask, pad[26]; };                                  // px: 16 rows of luma, then 8 rows of cb and cr side by side; res: residuals
enum { VS_CHROMA = 1, VS_8 = 2, VS_4 = 4, VS_AVG = 8, VS_LINES = 32 };                    // as JX_WMV_ in records.h
// ---- reading: every row two or three aligned loads and vperm
// bilinear luma, half samples. M: 1 across, 2 down. LESS: the other rounding. Two rows at a time
template <int W, int M, int AVG, int LESS> INL void vb_half(U* d, const U* s, const int st, const int rows, const int dt)
{
    const V one = __vspltisb(1), m0 = __lvsl(s, 0), m1 = __vaddubm(m0, one); const int X = M & 1, Y = M >> 1, s2 = 2 * st; int n = rows >> 1; V pa, pe;
#define VH_ROW(i, o) V a##i, e##i = one; { const V l = __lvx(s, o), r = __lvx(s, (o) + W - 1 + X); a##i = __vperm(l, r, m0); if (X) { const V q = __vperm(l, r, m1); e##i = __vand(__vxor(a##i, q), one); a##i = __vavgub(a##i, q); if (LESS) a##i = __vsububm(a##i, e##i); } }
#define VH_DOWN(t, a, e, b, f) V t = b; if (Y) { const V odd = __vand(__vxor(a, b), one); t = __vavgub(a, b); if (!X) { if (LESS) t = __vsububm(t, odd); } else t = __vsububm(t, LESS ? __vandc(odd, __vor(e, f)) : __vand(odd, __vor(e, f))); }
    if (Y) { VH_ROW(0, 0) pa = a0; pe = e0; s += st; }
    do {
        VH_ROW(1, 0) VH_ROW(2, st) VH_DOWN(t1, pa, pe, a1, e1) VH_DOWN(t2, a1, e1, a2, e2) if (Y) { pa = a2; pe = e2; } if (AVG) { if (W == 16) { t1 = __vavgub(t1, __lvx(d, 0)); t2 = __vavgub(t2, __lvx(d, dt)); } else { t1 = __vavgub(t1, __lvlx(d, 0)); t2 = __vavgub(t2, __lvlx(d, dt)); } }
        if (W == 16) { __stvx(t1, d, 0); __stvx(t2, d, dt); } else { left8(t1, d); left8(t2, d + dt); } s += s2; d += 2 * dt;
    } while (--n);
}
// bicubic. H, VV: 0 whole, 1 quarter, 2 half. Three quarters are one quarter from the other side: rows from the bottom up, or taps in the other order (masks)
A16 static const U VBT[7][16] = { { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17 }, { 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 }, { 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21 },
    { 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 }, { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 } };
template <int W16, int H, int VV, int AVG> INL void vb_cubic(U* d, const U* s, int st, const int fx, const int fy, const int rnd, const int rows, int dt)
{
    const V z = __vspltisw(0), K1 = __vspltish(1), K2 = __vspltish(2), K3 = __vspltish(3), K4 = __vspltish(4); int n = rows >> 1;
    const int shift = (H == 2 ? 1 : 5) + (VV == 2 ? 1 : 5) >> 1; const V Rf = ADD(LV16(MCR[6 + rnd], 0), SUB(SHL(K1, __vspltish(shift - 1)), K1)), sh = __vspltish(shift), Rl = H && VV ? LV16(MCR[4 + rnd], 0) : H ? LV16(MCR[(H == 2 ? 2 : 0) + rnd], 0) : LV16(MCR[(VV == 2 ? 2 : 0) + 1 - rnd], 0);
    if (VV == 1 && fy == 3) { s += rows * st; st = -st; d += dt * (rows - 1); dt = -dt; }
    const int back = H == 1 && fx == 3 ? 3 : 0; const V ta = __lvx(VBT[back], 0), tb = __lvx(VBT[back + 1], 0), tc = __lvx(VBT[back + 2], 0), td = __lvx(VBT[back + 3], 0);      // 0 2 4 6 or 6 4 2 0
    const U* q = H ? s - 1 : s; const int span = (W16 ? 15 : 7) + (H ? 3 : 0); const V m0 = __lvsl(q, 0); V a0 = z, a1 = z, a2 = z, b0 = z, b1 = z, b2 = z, c0 = z, c1 = z, c2 = z;
#define VC_LOAD(n, o) { const V l = __lvx(q, o), r = __lvx(q, W16 && H ? (o) + 15 : (o) + span), p = __vperm(l, r, m0); n##0 = __vmrghb(z, p); n##1 = __vmrglb(z, p); if (W16 && H) { const V k = __lvx(q, (o) + span), p2 = __vperm(__lvx(q, (o) + 16), k, m0); n##2 = __vmrghb(z, p2); } }
    if (VV) { VC_LOAD(a, -st) VC_LOAD(b, 0) VC_LOAD(c, st) q += 2 * st; }
    do {
        V t0, t1 = z, t2 = z, u0, u1 = z, u2 = z, o0, o1 = z, w0, w1 = z; const int end = H ? 0 : 1, kv = VV; const V R = H ? Rf : Rl;
        if (VV) {
            V e0, e1, e2 = z, f0, f1, f2 = z; VC_LOAD(e, 0) VC_LOAD(f, st)
            t0 = filt(a0, b0, c0, e0, kv, end, R, sh, K1, K2, K3, K4); u0 = filt(b0, c0, e0, f0, kv, end, R, sh, K1, K2, K3, K4);
            if (W16 || H) { t1 = filt(a1, b1, c1, e1, kv, end, R, sh, K1, K2, K3, K4); u1 = filt(b1, c1, e1, f1, kv, end, R, sh, K1, K2, K3, K4); } if (W16 && H) { t2 = filt(a2, b2, c2, e2, kv, end, R, sh, K1, K2, K3, K4); u2 = filt(b2, c2, e2, f2, kv, end, R, sh, K1, K2, K3, K4); }
            a0 = c0; a1 = c1; a2 = c2; b0 = e0; b1 = e1; b2 = e2; c0 = f0; c1 = f1; c2 = f2;
        } else { VC_LOAD(t, 0) VC_LOAD(u, st) }
        if (H) {
            const int eh = VV ? 2 : 1; o0 = filt(__vperm(t0, t1, ta), __vperm(t0, t1, tb), __vperm(t0, t1, tc), __vperm(t0, t1, td), H, eh, Rl, sh, K1, K2, K3, K4); w0 = filt(__vperm(u0, u1, ta), __vperm(u0, u1, tb), __vperm(u0, u1, tc), __vperm(u0, u1, td), H, eh, Rl, sh, K1, K2, K3, K4);
            if (W16) { o1 = filt(__vperm(t1, t2, ta), __vperm(t1, t2, tb), __vperm(t1, t2, tc), __vperm(t1, t2, td), H, eh, Rl, sh, K1, K2, K3, K4); w1 = filt(__vperm(u1, u2, ta), __vperm(u1, u2, tb), __vperm(u1, u2, tc), __vperm(u1, u2, td), H, eh, Rl, sh, K1, K2, K3, K4); }
        } else { o0 = t0; o1 = t1; w0 = u0; w1 = u1; }
        V r0 = __vpkshus(o0, W16 ? o1 : o0), r1 = __vpkshus(w0, W16 ? w1 : w0);
        if (W16) { if (AVG) { r0 = __vavgub(r0, __lvx(d, 0)); r1 = __vavgub(r1, __lvx(d, dt)); } __stvx(r0, d, 0); __stvx(r1, d, dt); }
        else { if (AVG) { const V k = __lvx(d, 0), l = __lvx(d, dt), kk = (size_t)d & 8 ? __vsldoi(k, k, 8) : k, ll = (size_t)d & 8 ? __vsldoi(l, l, 8) : l; r0 = __vavgub(r0, kk); r1 = __vavgub(r1, ll); r0 = __vpermwi(r0, 0x11); r1 = __vpermwi(r1, 0x11); } __stvewx(r0, d, 0); __stvewx(r0, d, 4); __stvewx(r1, d, dt); __stvewx(r1, d, dt + 4); }
        q += 2 * st; d += 2 * dt;
    } while (--n);
}
template <int W16, int AVG> INL void vb_whole(U* d, const U* s, const int st, const int rows, const int dt)
{
    const V m0 = __lvsl(s, 0); const int s2 = 2 * st, s3 = 3 * st, t2 = 2 * dt, t3 = 3 * dt; int n = rows >> 2; const int e = W16 ? 15 : 7;
    do {
        V p0 = __vperm(__lvx(s, 0), __lvx(s, e), m0), p1 = __vperm(__lvx(s, st), __lvx(s, st + e), m0), p2 = __vperm(__lvx(s, s2), __lvx(s, s2 + e), m0), p3 = __vperm(__lvx(s, s3), __lvx(s, s3 + e), m0);
        if (W16) { if (AVG) { p0 = __vavgub(p0, __lvx(d, 0)); p1 = __vavgub(p1, __lvx(d, dt)); p2 = __vavgub(p2, __lvx(d, t2)); p3 = __vavgub(p3, __lvx(d, t3)); } __stvx(p0, d, 0); __stvx(p1, d, dt); __stvx(p2, d, t2); __stvx(p3, d, t3); }
        else { if (AVG) { p0 = __vavgub(p0, __lvlx(d, 0)); p1 = __vavgub(p1, __lvlx(d, dt)); p2 = __vavgub(p2, __lvlx(d, t2)); p3 = __vavgub(p3, __lvlx(d, t3)); } left8(p0, d); left8(p1, d + dt); left8(p2, d + t2); left8(p3, d + t3); }
        s += 4 * st; d += 4 * dt;
    } while (--n);
}
// chroma: both planes in one vector (cb left, cr right). x, y in quarters; (16 a + 4 y (b - a) + ...) >> 4 as chroma() in dsp.h. N: 8 or 4 rows and columns
A16 static const U VBJ[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 };
template <int N, int XF, int YF, int AVG> INL void vb_chroma(U* d, const U* s, const U* t, const int st, const int x, const int y, const int less, const int rows, const int dt)
{
    const V z = __vspltisw(0), K2 = __vspltish(2), K4 = __vspltish(4), R = ADD(__vspltish(8), less ? __vspltish(-1) : z), h1 = LV16(CM[x][0], 0), h2 = LV16(CM[x][1], 0), v1 = LV16(CM[y][0], 0), v2 = LV16(CM[y][1], 0), m0 = __lvsl(s, 0), k0 = __lvsl(t, 0), join = __lvx(VBJ, 0), one = __vspltisb(1), m1 = __vaddubm(m0, one), k1 = __vaddubm(k0, one); int n = rows >> 1; const int e = N - 1 + XF, s2 = 2 * st;
#define VK_ROW(i, o) const V i##l = __lvx(s, o), i##r = __lvx(s, (o) + e), i##L = __lvx(t, o), i##R = __lvx(t, (o) + e), i##p = __vperm(__vperm(i##l, i##r, m0), __vperm(i##L, i##R, k0), join); V i##0, i##1; if (XF || YF) { const V P = __vmrghb(z, i##p), Q = __vmrglb(z, i##p); i##0 = SHL(P, K2); i##1 = SHL(Q, K2); \
        if (XF) { const V q = __vperm(__vperm(i##l, i##r, m1), __vperm(i##L, i##R, k1), join), D = SUB(__vmrghb(z, q), P), E = SUB(__vmrglb(z, q), Q); i##0 = ADD(i##0, ADD(__vand(D, h1), __vand(ADD(D, D), h2))); i##1 = ADD(i##1, ADD(__vand(E, h1), __vand(ADD(E, E), h2))); } }
#define VK_OUT(r, a, b) V r = b##p; if (YF) { const V D = SUB(b##0, a##0), E = SUB(b##1, a##1), o = ADD(ADD(SHL(a##0, K2), R), ADD(__vand(D, v1), __vand(ADD(D, D), v2))), w = ADD(ADD(SHL(a##1, K2), R), ADD(__vand(E, v1), __vand(ADD(E, E), v2))); r = __vpkshus(SRA(o, K4), SRA(w, K4)); } else if (XF) r = __vpkshus(SRA(ADD(SHL(b##0, K2), R), K4), SRA(ADD(SHL(b##1, K2), R), K4));
    V a0, a1; if (YF) { VK_ROW(f, 0) a0 = f0; a1 = f1; s += st; t += st; }
    do {
        VK_ROW(b, 0) VK_ROW(c, st) VK_OUT(r, a, b) VK_OUT(q, b, c) if (YF) { a0 = c0; a1 = c1; }
        if (N == 8) { if (AVG) { r = __vavgub(r, __lvx(d, 0)); q = __vavgub(q, __lvx(d, dt)); } __stvx(r, d, 0); __stvx(q, d, dt); }
        else { const int c4 = (int)((size_t)d & 4); U* const g = d - c4; if (c4) { r = __vpermwi(r, 0x0A); q = __vpermwi(q, 0x0A); } if (AVG) { r = __vavgub(r, __lvx(g, 0)); q = __vavgub(q, __lvx(g, dt)); } __stvewx(r, d, 0); __stvewx(r, d, 8); __stvewx(q, d, dt); __stvewx(q, d, dt + 8); }
        s += s2; t += s2; d += 2 * dt;
    } while (--n);
}
// ---- residual of a block into 8 rows of 8, r. b: coefficients as records.h describes them
static int vr_cut(int x) { return x < -32768 ? -32768 : x > 32767 ? 32767 : x; }
NOI static void vr_plain(int type, const S* b, S* r)                        // one part in plain C, for coefficients out of range
{
    S t[64]; int o[8]; if (type == 1) { for (int i = 0; i < 4; i++) { c_row8(b + 8*i, 1, o, 4, 0, 3); for (int k = 0; k < 8; k++) t[8*i + k] = (S)o[k]; } for (int i = 0; i < 8; i++) { c_row4(t + i, 8, o, 64, 7); for (int k = 0; k < 4; k++) r[8*k + i] = (S)vr_cut(o[k]); } return; }
    const int n = type == 2 ? 8 : 4; for (int i = 0; i < n; i++) { c_row4(b + 8*i, 1, o, 4, 3); for (int k = 0; k < 4; k++) t[8*i + k] = (S)o[k]; } for (int i = 0; i < 4; i++) { if (type == 2) c_row8(t + i, 8, o, 64, 1, 7); else c_row4(t + i, 8, o, 64, 7); for (int k = 0; k < n; k++) r[8*k + i] = (S)vr_cut(o[k]); }
}
#define VR_HALF(v, i) { const V h_ = right ? __vsldoi(v, v, 8) : v; SE16(h_, r, 16 * (i)); SE16(h_, r, 16 * (i) + 4); }       // four values, left or right half of a row
NOI static void vr_84(const S* b, S* r)
{
    T_CONST T_LIMIT const V r0 = LV16(b, 0), r1 = LV16(b, 16), r2 = LV16(b, 32), r3 = LV16(b, 48), a0 = HI(r0, r2), a1 = LO(r0, r2), a2 = HI(r1, r3), a3 = LO(r1, r3), c0 = HI(a0, a2), c2 = LO(a0, a2), c4 = HI(a1, a3), c6 = LO(a1, a3), c1 = HALF2(c0), c3 = HALF2(c2), c5 = HALF2(c4), c7 = HALF2(c6);
    T8_PARTS(p, c0, c1, c2, c3, c4, c5, c6, c7) T8_FIRST(p, m) const V e0 = HI(m0, m4), e1 = HI(m1, m5), e2 = HI(m2, m6), e3 = HI(m3, m7), f0 = HI(e0, e2), f1 = LO(e0, e2), f2 = HI(e1, e3), f3 = LO(e1, e3), n0 = HI(f0, f2), n1 = LO(f0, f2), n2 = HI(f1, f3), n3 = LO(f1, f3);
    T4_PARTS(q, n0, n1, n2, n3) T4_LAST(q, o) const V seen = __vor(T_SEEN4(r, c4096), T_SEEN4(n, c4096)); T_IFBAD(seen) { vr_plain(1, b, r); return; } SV16(o0, r, 0); SV16(o1, r, 16); SV16(o2, r, 32); SV16(o3, r, 48);
}
NOI static void vr_48(const S* b, S* r)
{
    const int right = (int)((size_t)r & 8); T_CONST T_LIMIT const V r0 = LB16(b, 0), r1 = LB16(b, 16), r2 = LB16(b, 32), r3 = LB16(b, 48), r4 = LB16(b, 64), r5 = LB16(b, 80), r6 = LB16(b, 96), r7 = LB16(b, 112);
    const V a0 = HI(r0, r4), a1 = HI(r1, r5), a2 = HI(r2, r6), a3 = HI(r3, r7), e0 = HI(a0, a2), e1 = LO(a0, a2), e2 = HI(a1, a3), e3 = LO(a1, a3), c0 = HI(e0, e2), c1 = LO(e0, e2), c2 = HI(e1, e3), c3 = LO(e1, e3);
    T4_PARTS(p, c0, c1, c2, c3) T4_FIRST(p, m) const V f0 = HI(m0, m2), f1 = LO(m0, m2), f2 = HI(m1, m3), f3 = LO(m1, m3), n0 = HI(f0, f2), n2 = LO(f0, f2), n4 = HI(f1, f3), n6 = LO(f1, f3), n1 = HALF2(n0), n3 = HALF2(n2), n5 = HALF2(n4), n7 = HALF2(n6);
    T8_PARTS(q, n0, n1, n2, n3, n4, n5, n6, n7) T8_LAST(q, o) const V seen = __vor(T_SEEN4(c, c4096), T_SEEN4(m, c4096)); T_IFBAD(seen) { vr_plain(2, b, r); return; } VR_HALF(o0, 0) VR_HALF(o1, 1) VR_HALF(o2, 2) VR_HALF(o3, 3) VR_HALF(o4, 4) VR_HALF(o5, 5) VR_HALF(o6, 6) VR_HALF(o7, 7)
}
NOI static void vr_44(const S* b, S* r)
{
    const int right = (int)((size_t)r & 8); T_CONST T_LIMIT const V r0 = LB16(b, 0), r1 = LB16(b, 16), r2 = LB16(b, 32), r3 = LB16(b, 48), a0 = HI(r0, r2), a1 = HI(r1, r3), c0 = HI(a0, a1), c2 = LO(a0, a1), c1 = HALF2(c0), c3 = HALF2(c2);
    T4_PARTS(p, c0, c1, c2, c3) T4_FIRST(p, m) const V e0 = HI(m0, m2), e1 = HI(m1, m3), n0 = HI(e0, e1), n2 = LO(e0, e1), n1 = HALF2(n0), n3 = HALF2(n2); T4_PARTS(q, n0, n1, n2, n3) T4_LAST(q, o)
    const V seen = __vor(__vor(ADD(c0, c4096), ADD(c2, c4096)), __vor(ADD(n0, c4096), ADD(n2, c4096))); T_IFBAD(seen) { vr_plain(3, b, r); return; } VR_HALF(o0, 0) VR_HALF(o1, 1) VR_HALF(o2, 2) VR_HALF(o3, 3)
}
INL void vr_zero(S* r) { const V z = __vspltisw(0); SV16(z, r, 0); SV16(z, r, 16); SV16(z, r, 32); SV16(z, r, 48); SV16(z, r, 64); SV16(z, r, 80); SV16(z, r, 96); SV16(z, r, 112); }
INL void vr_wide(const V v, S* r) { SV16(v, r, 0); SV16(v, r, 16); SV16(v, r, 32); SV16(v, r, 48); }
INL void vr_thin(const V v, S* r) { const int right = 0; VR_HALF(v, 0) VR_HALF(v, 1) VR_HALF(v, 2) VR_HALF(v, 3) }
// any block; returns where the residual is: 8x8 blocks are transformed in place
NOI static const S* vr_block(int type, int part, int dc, S* b, S* r)
{
    if (type == 0) { if (!dc) { w_t88(b); return b; } const V v = dc_last(dc_first(b, 0), 0); vr_wide(v, r); vr_wide(v, r + 32); return r; }
    vr_zero(r);
    if (type == 1) { if (part & 8) { if (dc & 8) vr_wide(dc_last(dc_first(b, 0), 1), r); else vr_84(b, r); } if (part & 1) { if (dc & 1) vr_wide(dc_last(dc_first(b + 32, 0), 1), r + 32); else vr_84(b + 32, r + 32); } return r; }
    if (type == 2) { if (part & 8) { if (dc & 8) { const V v = dc_last(dc_first(b, 1), 0); vr_thin(v, r); vr_thin(v, r + 32); } else vr_48(b, r); } if (part & 1) { if (dc & 1) { const V v = dc_last(dc_first(b + 4, 1), 0); vr_thin(v, r + 4); vr_thin(v, r + 36); } else vr_48(b + 4, r + 4); } return r; }
#define VR_Q(bit, o) if (part & bit) { if (dc & bit) vr_thin(dc_last(dc_first(b + (o), 1), 1), r + (o)); else vr_44(b + (o), r + (o)); }
    VR_Q(8, 0) VR_Q(4, 4) VR_Q(2, 32) VR_Q(1, 36) return r;
}
// two blocks side by side into rows of 16. whole: 1 = nothing is there yet, base (0 or 128) instead
template <int whole> NOI static void vb_pair(U* d, const S* l, const S* r, int base, const int ds)
{
    const V z = __vspltisw(0), k = base ? SHL(__vspltish(1), __vspltish(7)) : z;
#define VP_IN(i) const V l##i = LV16(l, 16 * i), r##i = LV16(r, 16 * i); V o##i = z; if (!whole) o##i = __lvx(d, ds * i);
#define VP_SUM(i) const V p##i = __vaddshs(whole ? k : __vmrghb(z, o##i), l##i), q##i = __vaddshs(whole ? k : __vmrglb(z, o##i), r##i);
#define VP_OUT(i) __stvx(__vpkshus(p##i, q##i), d, ds * i);
#define VP_ALL(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7)
    VP_ALL(VP_IN) VP_ALL(VP_SUM) VP_ALL(VP_OUT)
}
INL void vm_base(U* d, int o, int ds) { const V v = o ? __vslb(__vspltisb(1), __vspltisb(7)) : __vspltisw(0); for (int i = 0; i < 8; i++) { __stvewx(v, d, ds * i); __stvewx(v, d, ds * i + 4); } }      // an intra block among predicted ones: constant, then add
// ---- tiles
A16 static const U VTB[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 }, VTR[16] = { 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 28, 29, 30, 31 };
static void vc1_flush(Vc1Tiles* t)
{
    const int m = t->mask, s = t->ys, z = t->cs; if (!m) return; t->mask = 0; const U *a = t->px[0], *b = t->px[1], *c = t->px[2], *e = t->px[3]; U *d = t->y, *u = t->cb, *v = t->cr;
    if (m == 15) {
        const int s2 = 2 * s, s3 = 3 * s, z2 = 2 * z, z3 = 3 * z; const V mb = __lvx(VTB, 0), mr = __lvx(VTR, 0);
#define VT_ROW(o, k) { const V p = __lvx(a, o), q = __lvx(b, o), r = __lvx(c, o), w = __lvx(e, o); __stvx(p, d, k); __stvx(q, d, (k) + 16); __stvx(r, d, (k) + 32); __stvx(w, d, (k) + 48); }
#define VT_FOUR(o) VT_ROW(o, 0) VT_ROW((o) + 16, s) VT_ROW((o) + 32, s2) VT_ROW((o) + 48, s3) d += 4 * s;
        VT_FOUR(0) VT_FOUR(64) VT_FOUR(128) VT_FOUR(192)
#define VT_UV(o, k) { const V p = __lvx(a, o), q = __lvx(b, o), r = __lvx(c, o), w = __lvx(e, o), b0 = __vperm(p, q, mb), b1 = __vperm(r, w, mb), r0 = __vperm(p, q, mr), r1 = __vperm(r, w, mr); __stvx(b0, u, k); __stvx(b1, u, (k) + 16); __stvx(r0, v, k); __stvx(r1, v, (k) + 16); }
        VT_UV(256, 0) VT_UV(272, z) VT_UV(288, z2) VT_UV(304, z3) u += 4 * z; v += 4 * z; VT_UV(320, 0) VT_UV(336, z) VT_UV(352, z2) VT_UV(368, z3) return;
    }
    for (int k = 0; k < 4; k++) if (m >> k & 1) { const U* p = t->px[k]; U *y = d + 16 * k, *f = u + 8 * k, *g = v + 8 * k; for (int i = 0; i < 16; i++, y += s) __stvx(__lvx(p, 16 * i), y, 0); for (int i = 0; i < 8; i++, f += z, g += z) { const V r = __lvx(p, 256 + 16 * i); left8(r, f); left8(HALF2(r), g); } }
}
// ---- tables of the predictions
typedef void (*Vh)(U*, const U*, int, int, int); typedef void (*Vc)(U*, const U*, int, int, int, int, int, int); typedef void (*Vk)(U*, const U*, const U*, int, int, int, int, int, int);
template <int W, int M, int A, int L> NOI static void vhf(U* d, const U* s, int st, int n, int dt) { vb_half<W, M, A, L>(d, s, st, n, dt); }
template <int W, int A> NOI static void vwf(U* d, const U* s, int st, int n, int dt) { vb_whole<W, A>(d, s, st, n, dt); }
template <int W, int H, int VV, int A> NOI static void vcf(U* d, const U* s, int st, int fx, int fy, int rnd, int n, int dt) { vb_cubic<W, H, VV, A>(d, s, st, fx, fy, rnd, n, dt); }
template <int N, int X, int Y, int A> NOI static void vkf(U* d, const U* s, const U* t, int st, int x, int y, int less, int n, int dt) { vb_chroma<N, X, Y, A>(d, s, t, st, x, y, less, n, dt); }
#define VH4(W, A, L) { vwf<(W) == 16, A>, vhf<W, 1, A, L>, vhf<W, 2, A, L>, vhf<W, 3, A, L> }
static const Vh VHT[8][4] = { VH4(16, 0, 0), VH4(16, 0, 1), VH4(16, 1, 0), VH4(16, 1, 1), VH4(8, 0, 0), VH4(8, 0, 1), VH4(8, 1, 0), VH4(8, 1, 1) };     // 4 for 8 wide + 2 avg + less
#define VC9(W, A) { 0, vcf<W, 1, 0, A>, vcf<W, 2, 0, A>, vcf<W, 0, 1, A>, vcf<W, 1, 1, A>, vcf<W, 2, 1, A>, vcf<W, 0, 2, A>, vcf<W, 1, 2, A>, vcf<W, 2, 2, A> }
static const Vc VCT[4][9] = { VC9(1, 0), VC9(1, 1), VC9(0, 0), VC9(0, 1) };
#define VK4(N, A) { vkf<N, 0, 0, A>, vkf<N, 1, 0, A>, vkf<N, 0, 1, A>, vkf<N, 1, 1, A> }
static const Vk VKT[4][4] = { VK4(8, 0), VK4(8, 1), VK4(4, 0), VK4(4, 1) };
A16 static const S VNO[64] = { 0 };
#ifndef VB_FETCH
#define VB_FETCH 7                                                       // 1 luma, 2 chroma of the references, spread over 8 and 16 macroblocks; 4 coefficient blocks, which lie one behind the other
#endif
#ifndef VB_BLOCKS
#define VB_BLOCKS 8                                                      // so many blocks ahead
#endif
static void vc1_mb(Vc1Tiles* t, const Vc1Job* a)
{
    const int k = a->x & 3, coded = a->coded, intra = a->intra; U* const p = t->px[k]; if (t->mask && t->y != a->y - 16 * k) vc1_flush(t); if (!t->mask) { t->y = a->y - 16 * k; t->cb = a->cb - 8 * k; t->cr = a->cr - 8 * k; t->ys = a->ys; t->cs = a->cs; }
    const Vc1Src* q = a->src; const int bil = a->bilinear, rnd = a->rnd;
    for (int n = a->nsrc; n > 0; n--, q++) {
        // joining only from the left column: with VS_LINES the right square of one field (8) and the left one of the other (16) also lie 8 apart
        const int f = q->flags, fx = q->frac & 3, fy = q->frac >> 2, st = q->st, avg = f >> 3 & 1, dt = f & VS_LINES ? 32 : 16, at = q->at; const U* const s = q->s;
        if (f & VS_CHROMA) {
            if ((VB_FETCH & 2) && !at) { const int c = a->x & 15; if (c < 9) { const int o = 96 + c * st; __dcbt(o, s); __dcbt(o, q->s2); } }
            int four = f & VS_4, rows = four ? 4 : 8; const U* const s2 = q->s2; if (four && !(at & 4) && n > 1 && q[1].s == s + 4 && q[1].s2 == s2 + 4 && q[1].at == at + 4 && q[1].flags == f && q[1].frac == q->frac) { four = 0; n--; q++; }
            VKT[four >> 1 | avg][(fx != 0) | (fy != 0) << 1](p + 256 + at, s, s2, st, fx, fy, rnd, rows, dt); continue;
        }
        int w8 = f >> 1 & 1; const int rows = w8 ? 8 : 16, frac = q->frac; U* const d = p + at; if (w8 && !(at & 8) && n > 1 && q[1].s == s + 8 && q[1].at == at + 8 && q[1].flags == f && q[1].frac == frac) { w8 = 0; n--; q++; }
        if (VB_FETCH && !at) { const int c = a->x & 7; const U* const y = s + 192 + 2 * c * st; __dcbt(0, y); __dcbt(st, y); if (c == 7) __dcbt(2 * st, y); }
        if (bil) VHT[4 * w8 + 2 * avg + rnd][(fy & 2) | fx >> 1](d, s, st, rows, dt);
        else if (!frac) { static const Vh W[2][2] = { { vwf<1, 0>, vwf<1, 1> }, { vwf<0, 0>, vwf<0, 1> } }; W[w8][avg](d, s, st, rows, dt); }
        else { const int h = fx == 3 ? 1 : fx, v = fy == 3 ? 1 : fy; VCT[2 * w8 + avg][3 * v + h](d, s, st, fx, fy, rnd, rows, dt); }
    }
    if (coded | intra) {
        S (*b)[64] = a->blk; if (VB_FETCH & 4) { const S* const g = b[VB_BLOCKS]; __dcbt(0, g); __dcbt(128, g); if ((coded | intra) & ((coded | intra) - 1) & 0x3C) { __dcbt(256, g); __dcbt(384, g); } if (((coded | intra) & 48) == 48) { __dcbt(512, g); __dcbt(640, g); } } const int late = a->put ? 0 : intra, use = (coded | intra) & ~late; const S *r0 = VNO, *r1 = VNO, *r2 = VNO, *r3 = VNO, *r4 = VNO, *r5 = VNO;
#define VM_BLOCK(i) if ((coded | intra) & 1 << i) { if (intra & 1 << i) { w_t88(*b); if (!late) r##i = *b; } else r##i = vr_block(a->type >> 4 * i & 15, a->part >> 4 * i & 15, a->dc >> 4 * i & 15, *b, t->res[i]); b++; }
        VM_BLOCK(0) VM_BLOCK(1) VM_BLOCK(2) VM_BLOCK(3) VM_BLOCK(4) VM_BLOCK(5)
        const int o = a->offset;
#define VM_PAIR(bit, l, r, d, ds) if (use & 3 << bit) { if ((intra >> bit & 3) == 3) vb_pair<1>(d, l, r, o, ds); else { if (intra & use & 1 << bit) vm_base(d, o, ds); if (intra & use & 2 << bit) vm_base((d) + 8, o, ds); vb_pair<0>(d, l, r, 0, ds); } }
        const int fs = a->fieldtx ? 32 : 16, fo = a->fieldtx ? 16 : 128; VM_PAIR(0, r0, r1, p, fs) VM_PAIR(2, r2, r3, p + fo, fs) VM_PAIR(4, r4, r5, p + 256, 16)
    }
    t->mask |= 1 << k; if (k == 3 || a->last) vc1_flush(t);
}
#endif
