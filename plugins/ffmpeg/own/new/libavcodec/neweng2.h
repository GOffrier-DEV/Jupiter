// CABAC engine for the Xenon: 64 bit window, one table entry per range quarter and state, no register shift on the common path.
// Entry: LPS range << 24 | next state after LPS << 16 | next state after MPS << 8 | shift after LPS
#include "libavutil/intreadwrite.h"
extern uint64_t ff_h264_bin_table[512];   // upper half: the range after an LPS, already shifted
#ifdef __powerpc__   /* 32 bit mode: the hardware ignores the upper half of an address; the compiler would clear it each time */
#define JX_LBZ(r, p)     __asm__("lbz %0,0(%1)" : "=r"(r) : "b"(p), "m"(*(const uint8_t *)(p)))
#define JX_LWZX(r, b, i) __asm__("ldx %0,%1,%2" : "=r"(r) : "b"(b), "r"(i))
#define JX_INDEX(r, range, s) __asm__("rlwinm %0,%1,4,20,21\n\trlwimi %0,%2,3,22,28" : "=&r"(r) : "r"(range), "r"(s))
#define JX_BIT(b, s)     __asm__("rlwinm %0,%1,0,31,31" : "=r"(b) : "r"(s))       /* hidden, or the compiler tests it with andi., which is microcoded */
#define JX_SIGN(m, x)    __asm__("srawi %0,%1,31" : "=r"(m) : "r"(x) : "xer")   /* hidden, or the compiler makes a branch of it */
#else
#define JX_LBZ(r, p)     (r) = *(p)
#define JX_LWZX(r, b, i) (r) = *(const uint64_t *)((const char *)(b) + (i))
#define JX_INDEX(r, range, s) (r) = ((range) & 0xC0) << 4 | (s) << 3
#define JX_BIT(b, s)     (b) = (s) & 1
#define JX_SIGN(m, x)    (m) = (int64_t)(x) >> 63
#endif
static av_always_inline void jx_refill(CABACContext *c){ int n = (64 - c->bits) >> 3; c->val |= AV_RB64(c->bytestream) >> c->bits; c->bytestream += n; c->bits += n * 8; }
static av_always_inline int get_cabac_inline(CABACContext *c, uint8_t *const state){
    uint64_t s, i, e, m, range = (uint32_t)c->range, val = c->val, scaled; int64_t bits = c->bits; unsigned bit;
    JX_LBZ(s, state); JX_INDEX(i, range, s); JX_LWZX(e, ff_h264_bin_table, i);
    const uint64_t lps = (uint32_t)e >> 24; range -= lps; scaled = range << 55;
    if (__builtin_expect(val < scaled, 1)) { JX_SIGN(m, range - 256); *state = e >> 8; range += range & m; val += val & m; bits += (int64_t)m; }
    else { const int k = e & 7; val = (val - scaled) << k; range = e >> 32; bits -= k; *state = e >> 16; s ^= 1; }
    JX_BIT(bit, s);
    if (__builtin_expect(bits < 10, 0)) { const int n = (int)(64 - bits) >> 3; val |= AV_RB64(c->bytestream) >> bits; c->bytestream += n; bits += n * 8; }
    c->range = (int)range; c->val = val; c->bits = (int)bits; return bit; }
#define get_cabac_inline get_cabac_inline
av_unused av_noinline static int get_cabac_noinline(CABACContext *c, uint8_t *const state){ return get_cabac_inline(c, state); }
av_unused static int get_cabac(CABACContext *c, uint8_t *const state){ return get_cabac_inline(c, state); }
static av_always_inline int get_cabac_bypass(CABACContext *c){ const uint64_t s = (uint64_t)c->range << 54; const int b = c->val >= s; if (b) c->val -= s; c->val <<= 1; if (__builtin_expect(--c->bits < 10, 0)) jx_refill(c); return b; }
static av_always_inline int get_cabac_bypass_sign(CABACContext *c, int v){   /* v for 1, -v for 0, without a branch */
    const uint64_t s = (uint64_t)c->range << 54, d = c->val - s; const int64_t m = (int64_t)(c->val < s) * -1; c->val = (d + (s & m)) << 1; if (__builtin_expect(--c->bits < 10, 0)) jx_refill(c); return (v ^ (int)m) - (int)m; }
av_unused static int get_cabac_terminate(CABACContext *c){ c->range -= 2; if (c->val < (uint64_t)c->range << 55) { if (c->range < 256) { c->range <<= 1; c->val <<= 1; if (--c->bits < 10) jx_refill(c); } return 0; } return 1; }
av_unused static const uint8_t *skip_bytes(CABACContext *c, int n){ const uint8_t *p = c->bytestream - ((c->bits - 9) >> 3); if ((int)(c->bytestream_end - p) < n || ff_init_cabac_decoder(c, p + n, c->bytestream_end - p - n) < 0) return NULL; return p; }
