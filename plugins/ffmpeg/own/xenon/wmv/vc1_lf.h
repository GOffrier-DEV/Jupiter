// VC-1 / WMV3 loop filter for progressive pictures and fields, a whole macroblock row at a time, with VMX128. Same samples as FFmpeg's vc1dsp.c (vc1_loop_filter)
// called in the order of wmv/jx_wmv_pipe.c, filter_row(). The arithmetic is FFmpeg's (LGPL 2.1 or later), the vector code was written for this file.
//
//   void vc1_lf_row(const Vc1LfRow* a)
//
// does what filter_row(my) does: horizontal edges of this row (8 grid, then the middle lines of the row above and of the upper half of this one), then the vertical edges of the row above; with
// "last" also what is left of this row. Pictures lie on 16 bytes (y, cb and cr), steps are multiples of 16. Whole rows of 16 bytes are rewritten, also right of an odd number of macroblocks.
//
// Two kernels do everything: a pair of horizontal edges 16 samples wide, and a pair of vertical edges in two times 8 lines. For luma the two are 8 lines apart, for chroma they are cb and cr of two macroblocks.
// Four flag bytes belong to such a pair; f0..f3 point to them and advance by "step"; "shift" selects the kind of edge: 0 left, 2 upper, 4 middle column, 6 middle line.
// Few groups of four lines pass (16 to 34 % in real pictures) and few samples change (1 to 4 %): the even lines, among them the deciding third ones, come first, the odd ones only if a third one
// passes, and stores only where something changed. A version that always did everything was slower than single calls (13.4 against 11.1 ms per picture).
// The filter moves both samples next to the edge towards each other by at most half their distance: nothing can leave 0..255, so the change is applied in bytes.
#ifndef VC1_LF_H
#define VC1_LF_H
#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#include <vectorintrinsics.h>
typedef __vector4 LfV;
#define LF16 __lvx
#define LF_INL static __forceinline
#define LF_NOI static __declspec(noinline)
#define LF_A(n) __declspec(align(n))
#else
#include "emu_w.h"
typedef V LfV;
#define LF16 LV16
#define LF_INL static inline __attribute__((always_inline))
#define LF_NOI static __attribute__((noinline))
#define LF_A(n) __attribute__((aligned(n)))
#endif
typedef unsigned char u8;
struct Vc1LfRow { u8 *y, *cb, *cr; int ys, cs, w; const u8* f; int fs, pq, mode, first, last; };   // f: 6 flag bytes per macroblock of this row, fs bytes from one macroblock to the next, the row above lies w * fs before. mode 1: every edge of the 8 grid, 2: by the flags
// flags of four groups of four lines: two bits of one block (bit 1 first), two of the next. Lanes: lines 0 2 | 4 6 | 8 10 | 12 14 or the odd lines behind them
#define LF_G(i) { -((i) >> 3 & 1), -((i) >> 3 & 1), -((i) >> 2 & 1), -((i) >> 2 & 1), -((i) >> 1 & 1), -((i) >> 1 & 1), -((i) & 1), -((i) & 1) }
LF_A(128) static const short LF_FLAG[16][8] = { LF_G(0), LF_G(1), LF_G(2), LF_G(3), LF_G(4), LF_G(5), LF_G(6), LF_G(7), LF_G(8), LF_G(9), LF_G(10), LF_G(11), LF_G(12), LF_G(13), LF_G(14), LF_G(15) };
LF_A(16) static const short LF_THIRD[8] = { 0, -1, 0, -1, 0, -1, 0, -1 };                             // the third line of every four is an even one
LF_A(16) static const u8 LF_SPREAD[16] = { 2, 3, 2, 3, 6, 7, 6, 7, 10, 11, 10, 11, 14, 15, 14, 15 };
LF_A(16) static const u8 LF_EVEN[16] = { 16, 0, 16, 2, 16, 4, 16, 6, 16, 8, 16, 10, 16, 12, 16, 14 }, LF_ODD[16] = { 16, 1, 16, 3, 16, 5, 16, 7, 16, 9, 16, 11, 16, 13, 16, 15 }, LF_JOIN[16] = { 1, 17, 3, 19, 5, 21, 7, 23, 9, 25, 11, 27, 13, 29, 15, 31 };
LF_A(16) static const u8 LF_ALL[4] = { 3 | 3 << 2, 3 | 3 << 2, 3 | 3 << 2, 3 | 3 << 2 };              // mode 1: no middle lines
#define LF_CONST const LfV z = __vspltisw(0), K1 = __vspltish(1), K2 = __vspltish(2), K3 = __vspltish(3), K4 = __vspltish(4), K15 = __vspltish(15), third = LF16(LF_THIRD, 0), spread = __lvx(LF_SPREAD, 0);
#define LF_ABS(x) __vmaxsh(x, __vsubuhm(z, x))
#define LF_A0(n, x, y) const LfV n##y2 = __vadduhm(y, y), n##x4 = __vslh(x, K2), n##t1 = __vsubuhm(n##y2, n##x4), n##t2 = __vsubuhm(K4, x), n##t3 = __vadduhm(n##t1, n##t2), n##s = __vsrah(n##t3, K3);
// eight lines, 16 bit: n##own: the line itself would be filtered
#define LF_TEST(n, P1, P2, P3, P4, P5, P6, P7, P8, flag) \
    const LfV n##x = __vsubuhm(P4, P5), n##y = __vsubuhm(P3, P6), n##x1 = __vsubuhm(P2, P3), n##y1 = __vsubuhm(P1, P4), n##x2 = __vsubuhm(P6, P7), n##y2_ = __vsubuhm(P5, P8); \
    LF_A0(n##0, n##x, n##y) LF_A0(n##1, n##x1, n##y1) LF_A0(n##2, n##x2, n##y2_) \
    const LfV n##a0 = LF_ABS(n##0s), n##a1 = LF_ABS(n##1s), n##a2 = LF_ABS(n##2s), n##ax = LF_ABS(n##x), n##a3 = __vminsh(n##a1, n##a2), n##clip = __vsrah(n##ax, K1); \
    const LfV n##c1 = __vcmpgtsh(pq, n##a0), n##c2 = __vcmpgtsh(n##a0, n##a3), n##c3 = __vcmpgtsh(n##clip, z), n##o1 = __vand(n##c1, n##c2), n##o2 = __vand(n##c3, flag), n##own = __vand(n##o1, n##o2);
// n##r: what to take from P4 and add to P5; w: lines whose third line passed
#define LF_MOVE(n, w) \
    const LfV n##g = __vsubuhm(n##a0, n##a3), n##df = __vsrah(__vxor(n##0s, n##x), K15), n##g4 = __vslh(n##g, K2), n##m1 = __vand(n##own, w), n##g5 = __vadduhm(n##g4, n##g), n##m = __vand(n##m1, n##df), n##d1 = __vsrah(n##g5, K3), n##d = __vminsh(n##d1, n##clip), n##sx = __vsrah(n##x, K15); \
    const LfV n##e = __vand(n##d, n##m), n##r = __vsubuhm(__vxor(n##e, n##sx), n##sx);
#define LF_NONEOF(v, no) { unsigned cr_; __vcmpequwR(v, z, &cr_); if (cr_ & 0x80) no; }
#define LF_MASK(p, q, sh) LF16(LF_FLAG, ((unsigned)*(p) >> (sh) & 3) << 6 | ((unsigned)*(q) >> (sh) & 3) << 4)
#define LF_H(v) __vmrghb(z, v)
#define LF_L(v) __vmrglb(z, v)
#ifndef LF_FETCH
#define LF_FETCH 1                                                       // fetch the next 128 bytes of every line
#endif
#define LF_AHEAD(p) if (LF_FETCH) { __dcbt(128, p); __dcbt(128 + s, p); __dcbt(128 + s2, p); __dcbt(128 + s3, p); }
// one horizontal edge 16 wide; p: first line below it. Even samples first; only if a third one passes the odd ones too
#define LF_ACROSS(p, f, g) { \
        const LfV fl = LF_MASK(f, g, SH), a1 = __lvx(p, m4), a2 = __lvx(p, m3), a3 = __lvx(p, m2), a4 = __lvx(p, m1), a5 = __lvx(p, 0), a6 = __lvx(p, s), a7 = __lvx(p, s2), a8 = __lvx(p, s3); \
        const LfV i1 = __vperm(a1, z, even), i2 = __vperm(a2, z, even), i3 = __vperm(a3, z, even), i4 = __vperm(a4, z, even), i5 = __vperm(a5, z, even), i6 = __vperm(a6, z, even), i7 = __vperm(a7, z, even), i8 = __vperm(a8, z, even); \
        LF_TEST(A, i1, i2, i3, i4, i5, i6, i7, i8, fl) const LfV t = __vand(Aown, third); unsigned cr; __vcmpequwR(t, z, &cr); \
        if (!(cr & 0x80)) { \
            const LfV j1 = __vperm(a1, z, odd), j2 = __vperm(a2, z, odd), j3 = __vperm(a3, z, odd), j4 = __vperm(a4, z, odd), j5 = __vperm(a5, z, odd), j6 = __vperm(a6, z, odd), j7 = __vperm(a7, z, odd), j8 = __vperm(a8, z, odd), w = __vperm(t, t, spread); \
            LF_TEST(B, j1, j2, j3, j4, j5, j6, j7, j8, fl) LF_MOVE(A, w) LF_MOVE(B, w) const LfV r = __vperm(Ar, Br, join); unsigned cq; __vcmpequwR(r, z, &cq); if (!(cq & 0x80)) { __stvx(__vsububm(a4, r), p, m1); __stvx(__vaddubm(a5, r), p, 0); } } }
template <int SH, int two> LF_INL void lf_flat(u8* a, u8* b, const int s, int n, const u8* f0, const u8* f1, const u8* f2, const u8* f3, const int step, const LfV pq)
{
    LF_CONST const LfV even = __lvx(LF_EVEN, 0), odd = __lvx(LF_ODD, 0), join = __lvx(LF_JOIN, 0); const int s2 = 2 * s, s3 = 3 * s, m1 = -s, m2 = -2 * s, m3 = -3 * s, m4 = -4 * s;
    for (; n > 0; n--, a += 16, b += 16, f0 += step, f1 += step, f2 += step, f3 += step) {
        if (SH == 2 && !((size_t)a & 127)) { LF_AHEAD(a + m4) LF_AHEAD(a) if (two) { LF_AHEAD(b + m4) LF_AHEAD(b) } }
        if ((*f0 | *f1) >> SH & 3) LF_ACROSS(a, f0, f1)
        if (two && ((*f2 | *f3) >> SH & 3)) LF_ACROSS(b, f2, f3)
    }
}
// eight lines of 16 samples to columns: n##0 columns 0 1, n##1 2 3 ... n##7 14 15
#define LF_TURN(n, r) \
    const LfV n##a0 = __vmrghb(r##0, r##4), n##a1 = __vmrghb(r##1, r##5), n##a2 = __vmrghb(r##2, r##6), n##a3 = __vmrghb(r##3, r##7), n##a4 = __vmrglb(r##0, r##4), n##a5 = __vmrglb(r##1, r##5), n##a6 = __vmrglb(r##2, r##6), n##a7 = __vmrglb(r##3, r##7); \
    const LfV n##b0 = __vmrghb(n##a0, n##a2), n##b1 = __vmrghb(n##a1, n##a3), n##b2 = __vmrglb(n##a0, n##a2), n##b3 = __vmrglb(n##a1, n##a3), n##b4 = __vmrghb(n##a4, n##a6), n##b5 = __vmrghb(n##a5, n##a7), n##b6 = __vmrglb(n##a4, n##a6), n##b7 = __vmrglb(n##a5, n##a7); \
    const LfV n##0 = __vmrghb(n##b0, n##b1), n##1 = __vmrglb(n##b0, n##b1), n##2 = __vmrghb(n##b2, n##b3), n##3 = __vmrglb(n##b2, n##b3), n##4 = __vmrghb(n##b4, n##b5), n##5 = __vmrglb(n##b4, n##b5), n##6 = __vmrghb(n##b6, n##b7), n##7 = __vmrglb(n##b6, n##b7);
#define LF_SIXTEEN(n, A) const LfV n##1 = LF_H(A##0), n##2 = LF_L(A##0), n##3 = LF_H(A##1), n##4 = LF_L(A##1), n##5 = LF_H(A##2), n##6 = LF_L(A##2), n##7 = LF_H(A##3), n##8 = LF_L(A##3), n##9 = LF_H(A##4), n##10 = LF_L(A##4), n##11 = LF_H(A##5), n##12 = LF_L(A##5), n##13 = LF_H(A##6), n##14 = LF_L(A##6), n##15 = LF_H(A##7), n##16 = LF_L(A##7);
#define LF_LINES(r, a, b, o) const LfV r##0 = __lvx(a, o), r##1 = __lvx(a, (o) + s2), r##2 = __lvx(a, (o) + s4), r##3 = __lvx(a, (o) + s6), r##4 = __lvx(b, o), r##5 = __lvx(b, (o) + s2), r##6 = __lvx(b, (o) + s4), r##7 = __lvx(b, (o) + s6);
#define LF_SHIFT(r, p, c) const LfV r##0 = __vsldoi(p##0, c##0, 12), r##1 = __vsldoi(p##1, c##1, 12), r##2 = __vsldoi(p##2, c##2, 12), r##3 = __vsldoi(p##3, c##3, 12), r##4 = __vsldoi(p##4, c##4, 12), r##5 = __vsldoi(p##5, c##5, 12), r##6 = __vsldoi(p##6, c##6, 12), r##7 = __vsldoi(p##7, c##7, 12);
// samples x - 1 and x of eight lines at p, seldom: even lines from n4 n5, odd ones from o4 o5; k: first lane
#define LF_BYTE(v, lane, p, o) { const LfV q_ = __vspltb(v, 2 * (lane) + 1); __stvebx(q_, p, o); }
#define LF_PUT8(p, x, n4, n5, o4, o5, k) { u8* const e_ = (p) + (x); LF_BYTE(n4, k, e_, -1) LF_BYTE(n5, k, e_, 0) LF_BYTE(o4, k, e_, s - 1) LF_BYTE(o5, k, e_, s) LF_BYTE(n4, k + 1, e_, s2 - 1) LF_BYTE(n5, k + 1, e_, s2) LF_BYTE(o4, k + 1, e_, s3 - 1) LF_BYTE(o5, k + 1, e_, s3) \
    LF_BYTE(n4, k + 2, e_, s4 - 1) LF_BYTE(n5, k + 2, e_, s4) LF_BYTE(o4, k + 2, e_, s5 - 1) LF_BYTE(o5, k + 2, e_, s5) LF_BYTE(n4, k + 3, e_, s6 - 1) LF_BYTE(n5, k + 3, e_, s6) LF_BYTE(o4, k + 3, e_, s7 - 1) LF_BYTE(o5, k + 3, e_, s7) }
#define LF_PUT16(x, even_, odd_, p4, p5, q4, q5) { const LfV any_ = __vor(even_, odd_); unsigned cr_; __vcmpequwR(any_, z, &cr_); if (!(cr_ & 0x80)) { \
    const LfV n4 = __vsubuhm(p4, even_), n5 = __vadduhm(p5, even_), o4 = __vsubuhm(q4, odd_), o5 = __vadduhm(q5, odd_); __vcmpequwR(__vmrghw(any_, any_), z, &cr_); if (!(cr_ & 0x80)) LF_PUT8(a, x, n4, n5, o4, o5, 0) __vcmpequwR(__vmrglw(any_, any_), z, &cr_); if (!(cr_ & 0x80)) LF_PUT8(b, x, n4, n5, o4, o5, 4) } }
// two vertical edges in every 16 samples, eight lines at a and eight at b. MID 0: at 0 and 8, 1: at 4 and 12
template <int SH, int MID> LF_INL void lf_upright(u8* a, u8* b, const int s, int n, const u8* f0, const u8* f1, const u8* f2, const u8* f3, const int step, const LfV pq)
{
    LF_CONST const int s2 = 2 * s, s3 = 3 * s, s4 = 4 * s, s5 = 5 * s, s6 = 6 * s, s7 = 7 * s; LfV edge = MID ? __vspltisw(-1) : z, p0 = z, p1 = z, p2 = z, p3 = z, p4 = z, p5 = z, p6 = z, p7 = z; int have = 1, first = 1;     // p: even lines of the 16 samples before, as they were
    for (; n > 0; n--, a += 16, b += 16, f0 += step, f1 += step, f2 += step, f3 += step) {
        if (!MID && !((size_t)a & 127)) { u8 *const c = a + s4, *const d = b + s4; LF_AHEAD(a) LF_AHEAD(c) LF_AHEAD(b) LF_AHEAD(d) }
        if (!((*f0 | *f1 | *f2 | *f3) >> SH & 3)) { have = first = 0; edge = __vspltisw(-1); continue; }
        LF_LINES(c, a, b, 0) if (!MID && !have) { p0 = __lvx(a, -16); p1 = __lvx(a, s2 - 16); p2 = __lvx(a, s4 - 16); p3 = __lvx(a, s6 - 16); p4 = __lvx(b, -16); p5 = __lvx(b, s2 - 16); p6 = __lvx(b, s4 - 16); p7 = __lvx(b, s6 - 16); }
        const LfV fa = __vand(LF_MASK(f0, f2, SH), edge), fb = LF_MASK(f1, f3, SH); LfV t, u; unsigned cr;
#define LF_BOTH(c, p) \
            LF_TURN(A, c) LF_SIXTEEN(e, A) LF_TEST(E, e1, e2, e3, e4, e5, e6, e7, e8, fa) LF_TEST(G, e9, e10, e11, e12, e13, e14, e15, e16, fb) t = __vand(Eown, third); u = __vand(Gown, third); __vcmpequwR(__vor(t, u), z, &cr); \
            if (!(cr & 0x80)) { u8 *const ao = a + s, *const bo = b + s; LF_LINES(d, ao, bo, 0)
#define LF_LAST(h, x0, x1) \
                LF_TURN(B, h) LF_SIXTEEN(g, B) LF_TEST(H, g1, g2, g3, g4, g5, g6, g7, g8, fa) LF_TEST(K, g9, g10, g11, g12, g13, g14, g15, g16, fb) const LfV v = __vperm(t, t, spread), w = __vperm(u, u, spread); LF_MOVE(E, v) LF_MOVE(H, v) LF_MOVE(G, w) LF_MOVE(K, w) \
                LF_PUT16(x0, Er, Hr, e4, e5, g4, g5) LF_PUT16(x1, Gr, Kr, e12, e13, g12, g13) }
        if (MID) { LF_BOTH(c, c) LF_LAST(d, 4, 12) }
        else {
            LF_SHIFT(q, p, c) LF_BOTH(q, p) LfV o0 = z, o1 = z, o2 = z, o3 = z, o4 = z, o5 = z, o6 = z, o7 = z; if (!first) { o0 = __lvx(ao, -16); o1 = __lvx(ao, s2 - 16); o2 = __lvx(ao, s4 - 16); o3 = __lvx(ao, s6 - 16); o4 = __lvx(bo, -16); o5 = __lvx(bo, s2 - 16); o6 = __lvx(bo, s4 - 16); o7 = __lvx(bo, s6 - 16); }
            LF_SHIFT(h, o, d) LF_LAST(h, 0, 8) p0 = c0; p1 = c1; p2 = c2; p3 = c3; p4 = c4; p5 = c5; p6 = c6; p7 = c7;
        }
        have = 1; first = 0; edge = __vspltisw(-1);
    }
}
// each kernel once in memory; luma and chroma share them
#define LF_ARGS u8 *a, u8 *b, int s, int n, const LfFlags *f, int step, int pq
#define LF_REST f->p[0], f->p[1], f->p[2], f->p[3], step, LF16(LF_PQ[pq & 31], 0)
struct LfFlags { const u8* p[4]; };
LF_A(16) static const short LF_PQ[32][8] = {
#define LF_Q(n) { n, n, n, n, n, n, n, n }
    LF_Q(0), LF_Q(1), LF_Q(2), LF_Q(3), LF_Q(4), LF_Q(5), LF_Q(6), LF_Q(7), LF_Q(8), LF_Q(9), LF_Q(10), LF_Q(11), LF_Q(12), LF_Q(13), LF_Q(14), LF_Q(15), LF_Q(16), LF_Q(17), LF_Q(18), LF_Q(19), LF_Q(20), LF_Q(21), LF_Q(22), LF_Q(23), LF_Q(24), LF_Q(25), LF_Q(26), LF_Q(27), LF_Q(28), LF_Q(29), LF_Q(30), LF_Q(31) };
LF_NOI void lf_grid2(LF_ARGS) { lf_flat<2, 1>(a, b, s, n, LF_REST); }
LF_NOI void lf_grid1(LF_ARGS) { lf_flat<2, 0>(a, b, s, n, LF_REST); }
LF_NOI void lf_line2(LF_ARGS) { lf_flat<6, 1>(a, b, s, n, LF_REST); }
LF_NOI void lf_line1(LF_ARGS) { lf_flat<6, 0>(a, b, s, n, LF_REST); }
LF_NOI void lf_left(LF_ARGS) { lf_upright<0, 0>(a, b, s, n, LF_REST); }
LF_NOI void lf_column(LF_ARGS) { lf_upright<4, 1>(a, b, s, n, LF_REST); }
// chroma: pairs of macroblocks. With an odd number the last pair has a right half that does not exist: a list of the flags with a 0 at its end
enum { LF_MOST = 512 };                                                  // macroblocks across
LF_INL LfFlags lf_chroma(const u8* m, int w, int fs, int o, u8 (*own)[LF_MOST + 2], int* step)
{
    LfFlags q; if (!(w & 1)) { q.p[0] = m + 4*o; q.p[1] = m + 4*o + fs; q.p[2] = m + 5*o; q.p[3] = m + 5*o + fs; *step = 2 * fs; return q; }
    for (int i = 0; i < w; i++) { own[0][i] = m[i * fs + 4*o]; own[1][i] = m[i * fs + 5*o]; } own[0][w] = own[1][w] = 0; q.p[0] = own[0]; q.p[1] = own[0] + 1; q.p[2] = own[1]; q.p[3] = own[1] + 1; *step = 2; return q;
}
static void vc1_lf_row(const Vc1LfRow* a)
{
    const int ys = a->ys, cs = a->cs, w = a->w, c = (w + 1) >> 1, pq = a->pq, all = a->mode == 1, fs = all ? 0 : a->fs, o = !all; const u8 *const m = all ? LF_ALL : a->f, *const t = all ? LF_ALL : a->f - w * a->fs; u8 *const y = a->y, *const cb = a->cb, *const cr = a->cr;
    u8 own[4][LF_MOST + 2]; int step; const LfFlags uv = lf_chroma(m, w, fs, o, own, &step), uvt = a->first ? uv : lf_chroma(t, w, fs, o, own + 2, &step), lu = { { m, m + o, m + 2*o, m + 3*o } }, lut = { { t, t + o, t + 2*o, t + 3*o } }, low = { { m + 2*o, m + 3*o, m, m } };
    if (a->first) lf_grid1(y + 8 * ys, 0, ys, w, &low, fs, pq); else { lf_grid2(y, y + 8 * ys, ys, w, &lu, fs, pq); lf_grid2(cb, cr, cs, c, &uv, step, pq); }
    if (!all) {
        if (a->first) lf_line1(y + 4 * ys, 0, ys, w, &lu, fs, pq); else { const LfFlags mix = { { t + 2, t + 3, m, m + 1 } }; lf_line2(y - 4 * ys, y + 4 * ys, ys, w, &mix, fs, pq); lf_line2(cb - 4 * cs, cr - 4 * cs, cs, c, &uvt, step, pq); }
        if (a->last) { lf_line1(y + 12 * ys, 0, ys, w, &low, fs, pq); lf_line2(cb + 4 * cs, cr + 4 * cs, cs, c, &uv, step, pq); }
    }
#define LF_SIDES(q, qc, y, cb, cr) { lf_left(y, (y) + 8 * ys, ys, w, &q, fs, pq); lf_left(cb, cr, cs, c, &qc, step, pq); if (!all) { lf_column(y, (y) + 8 * ys, ys, w, &q, fs, pq); lf_column(cb, cr, cs, c, &qc, step, pq); } }
    if (!a->first) LF_SIDES(lut, uvt, y - 16 * ys, cb - 8 * cs, cr - 8 * cs) if (a->last) LF_SIDES(lu, uv, y, cb, cr)
}
#endif
