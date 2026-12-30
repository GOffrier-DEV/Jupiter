/*
 * H.264, 8 bit 4:2:0: motion, transforms, weights and the loop filter with the Xbox 360's vector unit, for pictures that the CPU makes (xenon_av.c, soft).
 * LGPL 2.1 or later, as FFmpeg. The results are those of h264qpel_template.c, h264chroma_template.c, h264idct_template.c and h264dsp_template.c, bit for bit.
 * This processor's vector unit has no integer multiplication: everything is made of shifts and sums, the weights of tables. A value never goes from a general register to a vector register through memory where that can be
 * avoided: reading what was just written costs about 40 cycles. Rows of pictures are a multiple of 128 bytes apart (xenon_av.c, picture), so all rows of a block lie the same way in their 16 bytes
 */
#include "config.h"
#include <string.h>
#include "libavutil/attributes.h"
#include "libavutil/mem_internal.h"
#include "h264chroma.h"
#include "h264dsp.h"
#include "h264qpel.h"
#include "h264_parse.h"
#include "jx_h264_vmx.h"

int jx_h264_vmx = 223;     /* 1 luma motion, 2 chroma motion, 4 transforms, 8 loop filter, 16 weights, 64 rows an odd number of the cache's lines apart (xenon_av.c, picture), 128 the oldest picture gets the next free hardware thread.
                              For tests; 256, 512, 1024: motion, transforms, filter left out, to see what the rest costs. Fetching reference rows early and blanking output lines (dcbz128) were tried: no gain */

#if defined(__ALTIVEC__) && HAVE_BIGENDIAN
#include <altivec.h>
#undef bool
#undef pixel
#undef vector
#define IN static av_always_inline
typedef __vector unsigned char U8;
typedef __vector signed char S8;
typedef __vector unsigned short U16;
typedef __vector signed short S16;
typedef __vector unsigned int U32;

IN U8 load(const uint8_t *p, int n) { return vec_perm(vec_ld(0, p), vec_ld(n - 1, p), vec_lvsl(0, p)); }      /* n samples, and no 16 bytes that hold none of them: they may lie behind the memory */
/* a number of 8 bits in all bytes, without memory: lvsl makes the lower 4 bits of an address */
IN U8 all8(int n) { return vec_or(vec_splat(vec_lvsl(n, (const uint8_t *)0), 0), vec_sl(vec_splat(vec_lvsl(n >> 4, (const uint8_t *)0), 0), vec_splat_u8(4))); }
IN S16 all16(int n) { return (S16)vec_mergeh(all8(n >> 8), all8(n)); }
IN S16 high(U8 v) { return (S16)vec_mergeh(vec_splat_u8(0), v); }
IN S16 low(U8 v) { return (S16)vec_mergel(vec_splat_u8(0), v); }
IN S16 keep(S16 v) { __asm__("" : "+v"(v)); return v; }      /* without it clang sees a multiplication by 5 and makes it with the general registers, one by one; and constants through memory */
IN U8 floor_avg(U8 a, U8 b) { return vec_sub(vec_avg(a, b), vec_and(vec_xor(a, b), vec_splat_u8(1))); }
IN U8 gap(U8 a, U8 b) { return vec_or(vec_subs(a, b), vec_subs(b, a)); }

/* ---- motion. A block of 8 or 4 lies on a multiple of its width: its row is turned (vec_lvsr) to where it belongs in its 16 bytes */
IN void put(uint8_t *d, U8 v, int w, U8 turn, int avg)
{
    if (w < 16) v = vec_perm(v, v, turn);
    if (avg) v = vec_avg(v, vec_ld(0, d));
    if (w == 16) vec_st(v, 0, d); else { vec_ste((U32)v, 0, (uint32_t *)d); if (w == 8) vec_ste((U32)v, 4, (uint32_t *)d); }
}
IN S16 taps(S16 a, S16 b, S16 c) { const S16 t = vec_sub(vec_sl(c, vec_splat_u16(2)), b); return vec_add(a, vec_add(t, keep(vec_sl(t, vec_splat_u16(2))))); }      /* a - 5 b + 20 c */
IN S16 half(S16 v) { return vec_sra(vec_add(v, keep(vec_sl(vec_splat_s16(1), vec_splat_u16(4)))), vec_splat_u16(5)); }
/* both directions: ((a - b) / 4 - b + c) / 4 + c = (a - 5 b + 20 c) / 16, rounded down, and it stays in 16 bits; what is cut off at the ends becomes 0 or 255 anyway */
IN S16 both(S16 a, S16 b, S16 c) { const U16 two = vec_splat_u16(2); S16 t = vec_sra(vec_sub(a, b), two); t = vec_sra(vec_adds(vec_sub(t, b), c), two); t = vec_adds(t, c); return vec_sra(vec_adds(t, keep(vec_sl(vec_splat_s16(1), vec_splat_u16(5)))), vec_splat_u16(6)); }
typedef struct Row { S16 h, l; U8 at2, at3; } Row;      /* taps along the row, not rounded; the samples themselves and those one to the right */
IN Row along(const uint8_t *s, int w)
{
    const uint8_t *p = s - 2; const U8 m = vec_lvsl(0, p), a = vec_ld(0, p), b = vec_ld(w == 16 ? 16 : w + 4, p); U8 x, y, s0, s1, s2, s3, s4, s5; Row r;
    x = vec_perm(a, b, m); y = w == 16 ? vec_perm(b, vec_ld(20, p), m) : x;
    s0 = x; s1 = vec_sld(x, y, 1); s2 = vec_sld(x, y, 2); s3 = vec_sld(x, y, 3); s4 = vec_sld(x, y, 4); s5 = vec_sld(x, y, 5);
    r.h = taps(vec_add(high(s0), high(s5)), vec_add(high(s1), high(s4)), vec_add(high(s2), high(s3))); r.l = w == 16 ? taps(vec_add(low(s0), low(s5)), vec_add(low(s1), low(s4)), vec_add(low(s2), low(s3))) : r.h; r.at2 = s2; r.at3 = s3; return r;
}
IN U8 rounded(S16 h, S16 l) { return vec_packsu(half(h), half(l)); }
typedef struct Down { S16 h[6], l[6]; const uint8_t *next; } Down;
IN void down_first(Down *d, const uint8_t *s, ptrdiff_t stride, int w) { s -= 2 * stride; for (int i = 1; i < 6; i++, s += stride) { const U8 v = load(s, w); d->h[i] = high(v); if (w == 16) d->l[i] = low(v); } d->next = s; }
IN U8 down(Down *d, ptrdiff_t stride, int w)
{
    S16 h, l; U8 v; for (int i = 0; i < 5; i++) { d->h[i] = d->h[i + 1]; if (w == 16) d->l[i] = d->l[i + 1]; } v = load(d->next, w); d->next += stride; d->h[5] = high(v); if (w == 16) d->l[5] = low(v);
    h = l = taps(vec_add(d->h[0], d->h[5]), vec_add(d->h[1], d->h[4]), vec_add(d->h[2], d->h[3])); if (w == 16) l = taps(vec_add(d->l[0], d->l[5]), vec_add(d->l[1], d->l[4]), vec_add(d->l[2], d->l[3])); return rounded(h, l);
}
IN void luma(uint8_t *dst, const uint8_t *src, ptrdiff_t stride, int w, int x, int y, int avg)
{
    const U8 turn = vec_lvsr(0, dst); int i;
    if (!x && !y) { for (i = 0; i < w; i++, src += stride, dst += stride) put(dst, load(src, w), w, turn, avg); return; }
    if (!y) { for (i = 0; i < w; i++, src += stride, dst += stride) { const Row r = along(src, w); U8 v = rounded(r.h, r.l); if (x == 1) v = vec_avg(v, r.at2); if (x == 3) v = vec_avg(v, r.at3); put(dst, v, w, turn, avg); } return; }
    if (!x) { Down d; const uint8_t *s = src + (y == 3) * stride; down_first(&d, src, stride, w); for (i = 0; i < w; i++, s += stride, dst += stride) { U8 v = down(&d, stride, w); if (y != 2) v = vec_avg(v, load(s, w)); put(dst, v, w, turn, avg); } return; }
    if (x != 2 && y != 2) { Down d; const uint8_t *s = src + (y == 3) * stride; down_first(&d, src + (x == 3), stride, w); for (i = 0; i < w; i++, s += stride, dst += stride) { const Row r = along(s, w); put(dst, vec_avg(rounded(r.h, r.l), down(&d, stride, w)), w, turn, avg); } return; }
    {
        S16 h[21], l[21]; const uint8_t *s = src - 2 * stride; Down d; for (i = 0; i < w + 5; i++, s += stride) { const Row r = along(s, w); h[i] = r.h; if (w == 16) l[i] = r.l; }
        if (x != 2) down_first(&d, src + (x == 3), stride, w);
        for (i = 0; i < w; i++, dst += stride) {
            S16 a = both(vec_add(h[i], h[i + 5]), vec_add(h[i + 1], h[i + 4]), vec_add(h[i + 2], h[i + 3])), b = a; U8 v; if (w == 16) b = both(vec_add(l[i], l[i + 5]), vec_add(l[i + 1], l[i + 4]), vec_add(l[i + 2], l[i + 3])); v = vec_packsu(a, b);
            if (x != 2) v = vec_avg(v, down(&d, stride, w)); else if (y != 2) { const int k = i + 2 + (y == 3); v = vec_avg(v, rounded(h[k], w == 16 ? l[k] : h[k])); }
            put(dst, v, w, turn, avg);
        }
    }
}
#define L1(name, w, x, y, avg) static void name ## w ## _ ## x ## y(uint8_t *d, const uint8_t *s, ptrdiff_t n) { luma(d, s, n, w, x, y, avg); }
#define L4(name, w, y, avg) L1(name, w, 0, y, avg) L1(name, w, 1, y, avg) L1(name, w, 2, y, avg) L1(name, w, 3, y, avg)
#define L16(name, w, avg) L4(name, w, 0, avg) L4(name, w, 1, avg) L4(name, w, 2, avg) L4(name, w, 3, avg)
L16(put, 16, 0) L16(put, 8, 0) L16(put, 4, 0) L16(avg, 16, 1) L16(avg, 8, 1) L16(avg, 4, 1)
#define T4(name, w, y) name ## w ## _0 ## y, name ## w ## _1 ## y, name ## w ## _2 ## y, name ## w ## _3 ## y
#define T16(name, w) { T4(name, w, 0), T4(name, w, 1), T4(name, w, 2), T4(name, w, 3) }
static const qpel_mc_func puts_[3][16] = { T16(put, 16), T16(put, 8), T16(put, 4) }, avgs_[3][16] = { T16(avg, 16), T16(avg, 8), T16(avg, 4) };

typedef struct Eighths { S16 one, two, four; } Eighths;      /* times 0 to 7: which of v, 2 v and 4 v count */
IN Eighths eighths(int n) { const S16 v = (S16)vec_mergeh(vec_splat_u8(0), vec_splat(vec_lvsl(n, (const uint8_t *)0), 0)), z = vec_splat_s16(0); Eighths e; e.one = (S16)vec_cmpgt(vec_and(v, vec_splat_s16(1)), z); e.two = (S16)vec_cmpgt(vec_and(v, vec_splat_s16(2)), z); e.four = (S16)vec_cmpgt(vec_and(v, vec_splat_s16(4)), z); return e; }
IN S16 times(S16 v, Eighths e) { const S16 w = vec_add(v, v); return vec_add(vec_add(vec_and(v, e.one), vec_and(w, e.two)), vec_and(vec_add(w, w), e.four)); }
IN S16 across(const uint8_t *s, int x, Eighths e) { const U8 v = load(s, 8 + !!x); const S16 a = high(v), b = vec_sl(a, vec_splat_u16(3)); return x ? vec_add(b, times(vec_sub(high(vec_sld(v, v, 1)), a), e)) : b; }
IN void chroma(uint8_t *dst, const uint8_t *src, ptrdiff_t stride, int h, int x, int y, int w, int avg)
{
    const U8 turn = vec_lvsr(0, dst); const Eighths ex = eighths(x), ey = eighths(y); const U16 three = vec_splat_u16(3); S16 a = across(src, x, ex);
    if (!y) { for (;;) { const S16 v = vec_sra(vec_add(a, vec_splat_s16(4)), three); put(dst, vec_packsu(v, v), w, turn, avg); if (!--h) return; src += stride; dst += stride; a = across(src, x, ex); } }
    { const S16 r = keep(vec_sl(vec_splat_s16(1), vec_splat_u16(5))); for (; h > 0; h--, dst += stride) { S16 b, v; src += stride; b = across(src, x, ex); v = vec_sra(vec_add(vec_add(vec_sl(a, three), times(vec_sub(b, a), ey)), r), vec_splat_u16(6)); put(dst, vec_packsu(v, v), w, turn, avg); a = b; } }
}
static void chroma_put8(uint8_t *d, const uint8_t *s, ptrdiff_t n, int h, int x, int y) { chroma(d, s, n, h, x, y, 8, 0); }
static void chroma_put4(uint8_t *d, const uint8_t *s, ptrdiff_t n, int h, int x, int y) { chroma(d, s, n, h, x, y, 4, 0); }
static void chroma_avg8(uint8_t *d, const uint8_t *s, ptrdiff_t n, int h, int x, int y) { chroma(d, s, n, h, x, y, 8, 1); }
static void chroma_avg4(uint8_t *d, const uint8_t *s, ptrdiff_t n, int h, int x, int y) { chroma(d, s, n, h, x, y, 4, 1); }

/* ---- weights. A sample is 16 a + b: two tables of 16 products */
typedef struct Table { U8 high, low; } Table;
static const DECLARE_ALIGNED(16, int16_t, bits)[3][8] = { { 0, -1, 0, -1, 0, -1, 0, -1 }, { 0, 0, -1, -1, 0, 0, -1, -1 }, { 0, 0, 0, 0, -1, -1, -1, -1 } };
IN Table table(int weight)
{
    const S16 w = all16(weight), w2 = vec_add(w, w), w4 = vec_add(w2, w2), a = vec_add(vec_add(vec_and(w, vec_ld(0, bits[0])), vec_and(w2, vec_ld(0, bits[1]))), vec_and(w4, vec_ld(0, bits[2]))), b = vec_add(a, vec_add(w4, w4)); const U16 e = vec_splat_u16(8); Table t;
    t.low = (U8)vec_pack((U16)a, (U16)b); t.high = (U8)vec_pack(vec_sr((U16)a, e), vec_sr((U16)b, e)); return t;
}
IN void product(U8 v, const Table t, S16 *h, S16 *l)
{
    const U8 b = vec_and(v, vec_splat_u8(15)), a = vec_sr(v, vec_splat_u8(4)), bh = vec_perm(t.high, t.high, b), bl = vec_perm(t.low, t.low, b), ah = vec_perm(t.high, t.high, a), al = vec_perm(t.low, t.low, a); const U16 four = vec_splat_u16(4);
    *h = vec_add((S16)vec_mergeh(bh, bl), vec_sl((S16)vec_mergeh(ah, al), four)); *l = vec_add((S16)vec_mergel(bh, bl), vec_sl((S16)vec_mergel(ah, al), four));
}
IN void weigh(uint8_t *d, ptrdiff_t stride, int h, int shift, int weight, int offset, int w)
{
    const Table t = table(weight); const S16 o = all16(offset * (1 << shift) + (shift ? 1 << (shift - 1) : 0)); const U16 s = (U16)all16(shift);
    for (; h > 0; h--, d += stride) { S16 a, b; U8 v; product(vec_ld(0, d), t, &a, &b); v = vec_packsu(vec_sra(vec_adds(a, o), s), vec_sra(vec_adds(b, o), s)); if (w == 16) vec_st(v, 0, d); else { vec_ste((U32)v, 0, (uint32_t *)d); vec_ste((U32)v, 4, (uint32_t *)d); } }
}
/* offset: (2 k + 1) << shift, so k can be added after the shift and everything stays in 16 bits */
IN void weigh2(uint8_t *d, uint8_t *src, ptrdiff_t stride, int h, int shift, int wd, int ws, int offset, int w)
{
    const Table td = table(wd), ts = table(ws); const S16 r = all16(1 << shift), k = all16((int)((offset + 1) | 1) >> 1); const U16 s = (U16)all16(shift + 1); const U8 m = vec_perm(vec_lvsl(0, src), vec_lvsl(0, src), vec_lvsr(0, d));
    for (; h > 0; h--, d += stride, src += stride) {
        S16 a, b, c, e; U8 v = vec_ld(0, src); if (w < 16) v = vec_perm(v, v, m); product(vec_ld(0, d), td, &a, &b); product(v, ts, &c, &e); a = vec_adds(vec_sra(vec_adds(vec_add(a, c), r), s), k); b = vec_adds(vec_sra(vec_adds(vec_add(b, e), r), s), k); v = vec_packsu(a, b);
        if (w == 16) vec_st(v, 0, d); else { vec_ste((U32)v, 0, (uint32_t *)d); vec_ste((U32)v, 4, (uint32_t *)d); }
    }
}
static void weight16(uint8_t *d, ptrdiff_t n, int h, int s, int w, int o) { weigh(d, n, h, s, w, o, 16); }
static void weight8(uint8_t *d, ptrdiff_t n, int h, int s, int w, int o) { weigh(d, n, h, s, w, o, 8); }
static void biweight16(uint8_t *d, uint8_t *s, ptrdiff_t n, int h, int l, int wd, int ws, int o) { weigh2(d, s, n, h, l, wd, ws, o, 16); }
static void biweight8(uint8_t *d, uint8_t *s, ptrdiff_t n, int h, int l, int wd, int ws, int o) { weigh2(d, s, n, h, l, wd, ws, o, 8); }

/* ---- transforms */
IN void residual(uint8_t *d, S16 v, U8 from, U8 to, int w) { const U8 p = vec_ld(0, d); U8 r = vec_packsu(vec_adds(high(vec_perm(p, p, from)), v), v); r = vec_perm(r, r, to); vec_ste((U32)r, 0, (uint32_t *)d); if (w == 8) vec_ste((U32)r, 4, (uint32_t *)d); }
IN void four(S16 *a, S16 *b, S16 *c, S16 *d) { const U16 one = vec_splat_u16(1); const S16 z0 = vec_add(*a, *c), z1 = vec_sub(*a, *c), z2 = vec_sub(vec_sra(*b, one), *d), z3 = vec_add(*b, vec_sra(*d, one)); *a = vec_add(z0, z3); *b = vec_add(z1, z2); *c = vec_sub(z1, z2); *d = vec_sub(z0, z3); }
IN void add4(uint8_t *d, int16_t *k, int stride)
{
    const U8 from = vec_lvsl(0, d), to = vec_lvsr(0, d); const S16 zero = vec_splat_s16(0), v = vec_ld(0, k), w = vec_ld(16, k); S16 a = v, b = vec_sld(v, v, 8), c = w, e = vec_sld(w, w, 8), t, u; const U16 six = vec_splat_u16(6);
    vec_st(zero, 0, k); vec_st(zero, 16, k); four(&a, &b, &c, &e);
    t = vec_mergeh(a, c); u = vec_mergeh(b, e); a = vec_mergeh(t, u); c = vec_mergel(t, u); b = vec_sld(a, a, 8); e = vec_sld(c, c, 8);      /* now by columns */
    a = vec_add(a, keep(vec_sl(vec_splat_s16(1), vec_splat_u16(5)))); four(&a, &b, &c, &e);
    residual(d, vec_sra(a, six), from, to, 4); residual(d + stride, vec_sra(b, six), from, to, 4); residual(d + 2 * stride, vec_sra(c, six), from, to, 4); residual(d + 3 * stride, vec_sra(e, six), from, to, 4);
}
IN void eight(S16 b[8])
{
    const U16 one = vec_splat_u16(1), two = vec_splat_u16(2); const S16 a0 = vec_add(b[0], b[4]), a2 = vec_sub(b[0], b[4]), a4 = vec_sub(vec_sra(b[2], one), b[6]), a6 = vec_add(vec_sra(b[6], one), b[2]), b0 = vec_add(a0, a6), b2 = vec_add(a2, a4), b4 = vec_sub(a2, a4), b6 = vec_sub(a0, a6),
        a1 = vec_sub(vec_sub(vec_sub(b[5], b[3]), b[7]), vec_sra(b[7], one)), a3 = vec_sub(vec_sub(vec_add(b[1], b[7]), b[3]), vec_sra(b[3], one)), a5 = vec_add(vec_add(vec_sub(b[7], b[1]), b[5]), vec_sra(b[5], one)), a7 = vec_add(vec_add(vec_add(b[3], b[5]), b[1]), vec_sra(b[1], one)),
        b1 = vec_add(vec_sra(a7, two), a1), b3 = vec_add(a3, vec_sra(a5, two)), b5 = vec_sub(vec_sra(a3, two), a5), b7 = vec_sub(a7, vec_sra(a1, two));
    b[0] = vec_add(b0, b7); b[7] = vec_sub(b0, b7); b[1] = vec_add(b2, b5); b[6] = vec_sub(b2, b5); b[2] = vec_add(b4, b3); b[5] = vec_sub(b4, b3); b[3] = vec_add(b6, b1); b[4] = vec_sub(b6, b1);
}
IN void add8(uint8_t *d, int16_t *k, int stride)
{
    const U8 from = vec_lvsl(0, d), to = vec_lvsr(0, d); const S16 zero = vec_splat_s16(0); S16 b[8], t[8], u[8]; const U16 six = vec_splat_u16(6); int i;
    for (i = 0; i < 8; i++) { b[i] = vec_ld(16 * i, k); vec_st(zero, 16 * i, k); } eight(b);
    for (i = 0; i < 4; i++) { t[2 * i] = vec_mergeh(b[i], b[i + 4]); t[2 * i + 1] = vec_mergel(b[i], b[i + 4]); }
    for (i = 0; i < 4; i++) { u[2 * i] = vec_mergeh(t[i], t[i + 4]); u[2 * i + 1] = vec_mergel(t[i], t[i + 4]); }
    for (i = 0; i < 4; i++) { b[2 * i] = vec_mergeh(u[i], u[i + 4]); b[2 * i + 1] = vec_mergel(u[i], u[i + 4]); }
    b[0] = vec_add(b[0], keep(vec_sl(vec_splat_s16(1), vec_splat_u16(5)))); eight(b); for (i = 0; i < 8; i++, d += stride) residual(d, vec_sra(b[i], six), from, to, 8);
}
IN void add_dc(uint8_t *d, int16_t *k, int stride, int w)
{
    S16 v = vec_splat(vec_ld(0, k), 0); U8 more, less; int i; k[0] = 0; v = vec_sra(vec_add(v, keep(vec_sl(vec_splat_s16(1), vec_splat_u16(5)))), vec_splat_u16(6)); more = vec_packsu(v, v); v = vec_sub(vec_splat_s16(0), v); less = vec_packsu(v, v);
    for (i = 0; i < w; i++, d += stride) { const U8 r = vec_subs(vec_adds(vec_ld(0, d), more), less); vec_ste((U32)r, 0, (uint32_t *)d); if (w == 8) vec_ste((U32)r, 4, (uint32_t *)d); }
}
static void idct4(uint8_t *d, int16_t *k, int stride) { add4(d, k, stride); }
static void idct8(uint8_t *d, int16_t *k, int stride) { add8(d, k, stride); }
static void dc4(uint8_t *d, int16_t *k, int stride) { add_dc(d, k, stride, 4); }
static void dc8(uint8_t *d, int16_t *k, int stride) { add_dc(d, k, stride, 8); }
static void idct_add16(uint8_t *d, const int *at, int16_t *k, int stride, const uint8_t n[5 * 8]) { for (int i = 0; i < 16; i++, k += 16) { const int c = n[scan8[i]]; if (c) { if (c == 1 && k[0]) dc4(d + at[i], k, stride); else idct4(d + at[i], k, stride); } } }
static void idct_add16intra(uint8_t *d, const int *at, int16_t *k, int stride, const uint8_t n[5 * 8]) { for (int i = 0; i < 16; i++, k += 16) if (n[scan8[i]]) idct4(d + at[i], k, stride); else if (k[0]) dc4(d + at[i], k, stride); }
static void idct8_add4(uint8_t *d, const int *at, int16_t *k, int stride, const uint8_t n[5 * 8]) { for (int i = 0; i < 16; i += 4, k += 64) { const int c = n[scan8[i]]; if (c) { if (c == 1 && k[0]) dc8(d + at[i], k, stride); else idct8(d + at[i], k, stride); } } }
static void idct_add8(uint8_t **d, const int *at, int16_t *block, int stride, const uint8_t n[15 * 8]) { for (int j = 1; j < 3; j++) for (int i = j * 16; i < j * 16 + 4; i++) { int16_t *k = block + i * 16; if (n[scan8[i]]) idct4(d[j - 1] + at[i], k, stride); else if (k[0]) dc4(d[j - 1] + at[i], k, stride); } }

/* ---- the loop filter */
IN U8 edge(U8 p1, U8 p0, U8 q0, U8 q1, U8 alpha, U8 beta) { return (U8)vec_and(vec_and(vec_cmpgt(alpha, gap(p0, q0)), vec_cmpgt(beta, gap(p1, p0))), vec_cmpgt(beta, gap(q1, q0))); }
/* p0 + d, q0 - d with d = (4 (q0 - p0) + p1 - q1 + 4) / 8, at most tc */
IN void middle(U8 p1, U8 *p0, U8 *q0, U8 q1, U8 tc)
{
    const U16 two = vec_splat_u16(2), three = vec_splat_u16(3); const S16 r = vec_splat_s16(4), h = vec_sra(vec_add(vec_add(vec_sl(vec_sub(high(*q0), high(*p0)), two), vec_sub(high(p1), high(q1))), r), three), l = vec_sra(vec_add(vec_add(vec_sl(vec_sub(low(*q0), low(*p0)), two), vec_sub(low(p1), low(q1))), r), three);
    const U8 up = vec_min(vec_packsu(h, l), tc), dn = vec_min(vec_packsu(vec_sub(vec_splat_s16(0), h), vec_sub(vec_splat_s16(0), l)), tc); *p0 = vec_subs(vec_adds(*p0, up), dn); *q0 = vec_subs(vec_adds(*q0, dn), up);
}
static const DECLARE_ALIGNED(16, uint8_t, spread)[2][16] = { { 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3 }, { 0, 0, 1, 1, 2, 2, 3, 3, 0, 0, 1, 1, 2, 2, 3, 3 } };
IN S8 limits(const int8_t *tc0, int which) { const uint8_t *p = (const uint8_t *)tc0; const U8 v = vec_perm(vec_ld(0, p), vec_ld(3, p), vec_lvsl(0, p)); return (S8)vec_perm(v, v, vec_ld(0, spread[which])); }
IN int luma_edge(U8 v[8], int alpha, int beta, const int8_t *tc0)      /* v: p3 to q3. 0: nothing changes */
{
    const U8 b = all8(beta), p2 = v[1], p1 = v[2], p0 = v[3], q0 = v[4], q1 = v[5], q2 = v[6]; const S8 t = limits(tc0, 0); U8 on = vec_and(edge(p1, p0, q0, q1, all8(alpha), b), (U8)vec_cmpgt(t, vec_splat_s8(-1))), tc, mp, mq, m, x; if (vec_all_eq(on, vec_splat_u8(0))) return 0;
    tc = vec_and((U8)t, on); mp = vec_and((U8)vec_cmpgt(b, gap(p2, p0)), on); mq = vec_and((U8)vec_cmpgt(b, gap(q2, q0)), on); m = vec_avg(p0, q0);
    x = floor_avg(p2, m); x = vec_min(vec_max(x, vec_subs(p1, tc)), vec_adds(p1, tc)); v[2] = vec_sel(p1, x, mp); x = floor_avg(q2, m); x = vec_min(vec_max(x, vec_subs(q1, tc)), vec_adds(q1, tc)); v[5] = vec_sel(q1, x, mq);
    tc = vec_sub(vec_sub(tc, mp), mq); middle(p1, &v[3], &v[4], q1, tc); return 1;
}
IN U8 quarter(U8 a, U8 b, U8 c) { return vec_avg(a, floor_avg(b, c)); }      /* (2 a + b + c + 2) / 4 */
#define HALVES(f) vec_pack((U16)f(high), (U16)f(low))
IN void strong(U8 *o0, U8 *o1, U8 *o2, U8 p3, U8 p2, U8 p1, U8 p0, U8 q0, U8 q1)
{
    const U16 one = vec_splat_u16(1), two = vec_splat_u16(2), three = vec_splat_u16(3); S16 a[2], b[2], c[2];
#define SIDE(i, f) { const S16 s = vec_add(vec_add(f(p2), f(p1)), vec_add(f(p0), f(q0))), r = vec_splat_s16(2); b[i] = vec_sra(vec_add(s, r), two); a[i] = vec_sra(vec_add(vec_add(vec_add(s, s), vec_sub(f(q1), f(p2))), vec_splat_s16(4)), three); c[i] = vec_sra(vec_add(vec_add(s, vec_sl(vec_add(f(p3), f(p2)), one)), vec_splat_s16(4)), three); }
    SIDE(0, high) SIDE(1, low) *o0 = vec_packsu(a[0], a[1]); *o1 = vec_packsu(b[0], b[1]); *o2 = vec_packsu(c[0], c[1]);
}
IN int luma_strong(U8 v[8], int alpha, int beta)
{
    const U8 b = all8(beta), p3 = v[0], p2 = v[1], p1 = v[2], p0 = v[3], q0 = v[4], q1 = v[5], q2 = v[6], q3 = v[7], on = edge(p1, p0, q0, q1, all8(alpha), b); U8 near, mp, mq, a0, a1, a2; if (vec_all_eq(on, vec_splat_u8(0))) return 0;
    near = vec_and(on, (U8)vec_cmpgt(all8((alpha >> 2) + 2), gap(p0, q0))); mp = vec_and(near, (U8)vec_cmpgt(b, gap(p2, p0))); mq = vec_and(near, (U8)vec_cmpgt(b, gap(q2, q0)));
    strong(&a0, &a1, &a2, p3, p2, p1, p0, q0, q1); v[3] = vec_sel(p0, vec_sel(quarter(p1, p0, q1), a0, mp), on); v[2] = vec_sel(p1, a1, mp); v[1] = vec_sel(p2, a2, mp);
    strong(&a0, &a1, &a2, q3, q2, q1, q0, p0, p1); v[4] = vec_sel(q0, vec_sel(quarter(q1, q0, p1), a0, mq), on); v[5] = vec_sel(q1, a1, mq); v[6] = vec_sel(q2, a2, mq); return 1;
}
IN void turn_in(U8 v[8], const uint8_t *p, ptrdiff_t stride)      /* 16 rows of 8 samples: 8 columns */
{
    const U8 m = vec_lvsl(0, p); U8 r[16], a[8], b[8], c[8]; int i; for (i = 0; i < 16; i++, p += stride) r[i] = vec_perm(vec_ld(0, p), vec_ld(7, p), m);
    for (i = 0; i < 8; i++) a[i] = vec_mergeh(r[i], r[i + 8]); for (i = 0; i < 4; i++) { b[2 * i] = vec_mergeh(a[i], a[i + 4]); b[2 * i + 1] = vec_mergel(a[i], a[i + 4]); }
    c[0] = vec_mergeh(b[0], b[4]); c[1] = vec_mergel(b[0], b[4]); c[2] = vec_mergeh(b[2], b[6]); c[3] = vec_mergel(b[2], b[6]); c[4] = vec_mergeh(b[1], b[5]); c[5] = vec_mergel(b[1], b[5]); c[6] = vec_mergeh(b[3], b[7]); c[7] = vec_mergel(b[3], b[7]);
    v[0] = vec_mergeh(c[0], c[2]); v[1] = vec_mergel(c[0], c[2]); v[2] = vec_mergeh(c[1], c[3]); v[3] = vec_mergel(c[1], c[3]); v[4] = vec_mergeh(c[4], c[6]); v[5] = vec_mergel(c[4], c[6]); v[6] = vec_mergeh(c[5], c[7]); v[7] = vec_mergel(c[5], c[7]);
}
IN void two_rows(uint8_t *p, ptrdiff_t stride, U8 v, U8 to) { U8 r = vec_perm(v, v, to); vec_ste((U32)r, 0, (uint32_t *)p); vec_ste((U32)r, 4, (uint32_t *)p); r = vec_sld(r, r, 8); p += stride; vec_ste((U32)r, 0, (uint32_t *)p); vec_ste((U32)r, 4, (uint32_t *)p); }
IN void turn_out(uint8_t *p, ptrdiff_t stride, const U8 k[8])      /* p lies on a multiple of 4 */
{
    const U8 to = vec_lvsr(0, p); for (int half_ = 0; half_ < 2; half_++) { U8 h[4], m0, m1, m2, m3; for (int i = 0; i < 4; i++) h[i] = half_ ? vec_mergel(k[i], k[i + 4]) : vec_mergeh(k[i], k[i + 4]);
        m0 = vec_mergeh(h[0], h[2]); m1 = vec_mergeh(h[1], h[3]); m2 = vec_mergel(h[0], h[2]); m3 = vec_mergel(h[1], h[3]);
        two_rows(p, stride, vec_mergeh(m0, m1), to); two_rows(p + 2 * stride, stride, vec_mergel(m0, m1), to); two_rows(p + 4 * stride, stride, vec_mergeh(m2, m3), to); two_rows(p + 6 * stride, stride, vec_mergel(m2, m3), to); p += 8 * stride; }
}
static void v_luma(uint8_t *p, ptrdiff_t n, int alpha, int beta, int8_t *tc0) { U8 v[8]; v[1] = vec_ld(0, p - 3 * n); v[2] = vec_ld(0, p - 2 * n); v[3] = vec_ld(0, p - n); v[4] = vec_ld(0, p); v[5] = vec_ld(0, p + n); v[6] = vec_ld(0, p + 2 * n); if (luma_edge(v, alpha, beta, tc0)) { vec_st(v[2], 0, p - 2 * n); vec_st(v[3], 0, p - n); vec_st(v[4], 0, p); vec_st(v[5], 0, p + n); } }
static void h_luma(uint8_t *p, ptrdiff_t n, int alpha, int beta, int8_t *tc0) { U8 v[8]; turn_in(v, p - 4, n); if (luma_edge(v, alpha, beta, tc0)) turn_out(p - 4, n, v); }
static void v_luma_intra(uint8_t *p, ptrdiff_t n, int alpha, int beta) { U8 v[8]; int i; for (i = 0; i < 8; i++) v[i] = vec_ld(0, p + (i - 4) * n); if (luma_strong(v, alpha, beta)) for (i = 1; i < 7; i++) vec_st(v[i], 0, p + (i - 4) * n); }
static void h_luma_intra(uint8_t *p, ptrdiff_t n, int alpha, int beta) { U8 v[8]; turn_in(v, p - 4, n); if (luma_strong(v, alpha, beta)) turn_out(p - 4, n, v); }
IN int chroma_edge(U8 p1, U8 *p0, U8 *q0, U8 q1, int alpha, int beta, U8 tc, int intra)
{
    const U8 on = edge(p1, *p0, *q0, q1, all8(alpha), all8(beta)), p = *p0, q = *q0; if (vec_all_eq(on, vec_splat_u8(0))) return 0;
    if (intra) { *p0 = vec_sel(p, quarter(p1, p, q1), on); *q0 = vec_sel(q, quarter(q1, q, p1), on); } else middle(p1, p0, q0, q1, vec_and(tc, on)); return 1;
}
IN void v_chroma_(uint8_t *p, ptrdiff_t n, int alpha, int beta, const int8_t *tc0, int intra)      /* 8 samples, on a multiple of 8. tc has the same 8 bytes twice, so it fits either half */
{
    U8 p0 = vec_ld(0, p - n), q0 = vec_ld(0, p), tc = vec_splat_u8(0); if (!intra) tc = (U8)vec_max(limits(tc0, 1), vec_splat_s8(0));
    if (chroma_edge(vec_ld(0, p - 2 * n), &p0, &q0, vec_ld(0, p + n), alpha, beta, tc, intra)) { vec_ste((U32)p0, 0, (uint32_t *)(p - n)); vec_ste((U32)p0, 4, (uint32_t *)(p - n)); vec_ste((U32)q0, 0, (uint32_t *)p); vec_ste((U32)q0, 4, (uint32_t *)p); }
}
IN void h_chroma_(uint8_t *p, ptrdiff_t n, int alpha, int beta, const int8_t *tc0, int intra)
{
    const uint8_t *s = p - 2; const U8 m = vec_lvsl(0, s); U8 r[8], a[4], b0, b1, c0, c1, p1, p0, q0, q1, tc = vec_splat_u8(0); int i; for (i = 0; i < 8; i++, s += n) r[i] = vec_perm(vec_ld(0, s), vec_ld(3, s), m);
    for (i = 0; i < 4; i++) a[i] = vec_mergeh(r[i], r[i + 4]); b0 = vec_mergeh(a[0], a[2]); b1 = vec_mergeh(a[1], a[3]); c0 = vec_mergeh(b0, b1); c1 = vec_mergel(b0, b1); p1 = c0; p0 = vec_sld(c0, c0, 8); q0 = c1; q1 = vec_sld(c1, c1, 8);
    if (!intra) tc = (U8)vec_max(limits(tc0, 1), vec_splat_s8(0)); if (!chroma_edge(p1, &p0, &q0, q1, alpha, beta, tc, intra)) return;
    { const U16 x = (U16)vec_mergeh(p1, p0), y = (U16)vec_mergeh(q0, q1); uint16_t *l = (uint16_t *)(p - 2), *h = (uint16_t *)p; n >>= 1;
#define ONE(i) vec_ste(vec_splat(x, i), 0, l); vec_ste(vec_splat(y, i), 0, h); l += n; h += n;
      ONE(0) ONE(1) ONE(2) ONE(3) ONE(4) ONE(5) ONE(6) ONE(7) }
}
static void v_chroma(uint8_t *p, ptrdiff_t n, int alpha, int beta, int8_t *tc0) { v_chroma_(p, n, alpha, beta, tc0, 0); }
static void h_chroma(uint8_t *p, ptrdiff_t n, int alpha, int beta, int8_t *tc0) { h_chroma_(p, n, alpha, beta, tc0, 0); }
static void v_chroma_intra(uint8_t *p, ptrdiff_t n, int alpha, int beta) { v_chroma_(p, n, alpha, beta, NULL, 1); }
static void h_chroma_intra(uint8_t *p, ptrdiff_t n, int alpha, int beta) { h_chroma_(p, n, alpha, beta, NULL, 1); }

/* left out, for measuring */
static void no_mc(uint8_t *d, const uint8_t *s, ptrdiff_t n) { } static void no_chroma(uint8_t *d, const uint8_t *s, ptrdiff_t n, int h, int x, int y) { }
static void no_add16(uint8_t *d, const int *at, int16_t *k, int stride, const uint8_t n[5 * 8]) { memset(k, 0, 512); } static void no_add8(uint8_t **d, const int *at, int16_t *k, int stride, const uint8_t n[15 * 8]) { memset(k + 256, 0, 128); memset(k + 512, 0, 128); } static void no_add(uint8_t *d, int16_t *k, int stride) { memset(k, 0, 32); } static void no_add8x8(uint8_t *d, int16_t *k, int stride) { memset(k, 0, 128); }
static void no_edge(uint8_t *p, ptrdiff_t n, int alpha, int beta, int8_t *tc0) { } static void no_edge4(uint8_t *p, ptrdiff_t n, int alpha, int beta) { }

/* clang takes v14 to v19 for free, the console's own compiler wants them unchanged after a call: kept around each packet (h264dec.c) */
#define REGS(f) f(14, 0) f(15, 16) f(16, 32) f(17, 48) f(18, 64) f(19, 80)
void jx_vmx_keep(uint8_t *p) {
#define F(r, at) __asm__ volatile("stvx " #r ",0,%0" : : "b"(p + at) : "memory");
    REGS(F) }
#undef F
void jx_vmx_back(const uint8_t *p) {
#define F(r, at) __asm__ volatile("lvx " #r ",0,%0" : : "b"(p + at) : "memory", "v" #r);
    REGS(F) }
#undef F
av_cold void jx_h264qpel_vmx(H264QpelContext *c, int depth)
{
    if (depth > 8) return; if (jx_h264_vmx & 1) for (int i = 0; i < 3; i++) for (int k = 0; k < 16; k++) { c->put_h264_qpel_pixels_tab[i][k] = puts_[i][k]; c->avg_h264_qpel_pixels_tab[i][k] = avgs_[i][k]; }
    if (jx_h264_vmx & 256) for (int i = 0; i < 3; i++) for (int k = 0; k < 16; k++) c->put_h264_qpel_pixels_tab[i][k] = c->avg_h264_qpel_pixels_tab[i][k] = no_mc;
}
av_cold void jx_h264chroma_vmx(H264ChromaContext *c, int depth)
{
    if (depth > 8) return; if (jx_h264_vmx & 2) { c->put_h264_chroma_pixels_tab[0] = chroma_put8; c->put_h264_chroma_pixels_tab[1] = chroma_put4; c->avg_h264_chroma_pixels_tab[0] = chroma_avg8; c->avg_h264_chroma_pixels_tab[1] = chroma_avg4; }
    if (jx_h264_vmx & 256) for (int i = 0; i < 3; i++) c->put_h264_chroma_pixels_tab[i] = c->avg_h264_chroma_pixels_tab[i] = no_chroma;
}
av_cold void jx_h264dsp_vmx(H264DSPContext *c, int depth, int chroma)
{
    if (depth > 8 || chroma > 1) return;
    if (jx_h264_vmx & 4) { c->idct_add = idct4; c->idct8_add = idct8; c->idct_dc_add = dc4; c->idct8_dc_add = dc8; c->idct_add16 = idct_add16; c->idct_add16intra = idct_add16intra; c->idct8_add4 = idct8_add4; c->idct_add8 = idct_add8; }
    if (jx_h264_vmx & 8) { c->v_loop_filter_luma = v_luma; c->h_loop_filter_luma = h_luma; c->v_loop_filter_luma_intra = v_luma_intra; c->h_loop_filter_luma_intra = h_luma_intra; c->v_loop_filter_chroma = v_chroma; c->h_loop_filter_chroma = h_chroma; c->v_loop_filter_chroma_intra = v_chroma_intra; c->h_loop_filter_chroma_intra = h_chroma_intra; }
    if (jx_h264_vmx & 16) { c->weight_pixels_tab[0] = weight16; c->weight_pixels_tab[1] = weight8; c->biweight_pixels_tab[0] = biweight16; c->biweight_pixels_tab[1] = biweight8; }
    if (jx_h264_vmx & 512) { c->idct_add = c->idct_dc_add = no_add; c->idct8_add = c->idct8_dc_add = no_add8x8; c->idct_add16 = c->idct_add16intra = c->idct8_add4 = no_add16; c->idct_add8 = no_add8; }
    if (jx_h264_vmx & 1024) { c->v_loop_filter_luma = c->h_loop_filter_luma = c->v_loop_filter_chroma = c->h_loop_filter_chroma = no_edge; c->v_loop_filter_luma_intra = c->h_loop_filter_luma_intra = c->v_loop_filter_chroma_intra = c->h_loop_filter_chroma_intra = no_edge4; }
}
#else
void jx_h264qpel_vmx(H264QpelContext *c, int depth) { }
void jx_h264chroma_vmx(H264ChromaContext *c, int depth) { }
void jx_h264dsp_vmx(H264DSPContext *c, int depth, int chroma) { }
void jx_vmx_keep(uint8_t *p) { }
void jx_vmx_back(const uint8_t *p) { }
#endif
