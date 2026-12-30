/* MPEG-2 coefficients for in-order PowerPC, included by mpeg12dec.c. Same results as mpeg2_decode_block_intra / _non_intra, bit for bit.
 * No shift by a register amount and no sign-extending load (both microcoded on the Xenon): a multiplication by a power of two shifts, tables hold unsigned words.
 * Table entry: bits 24-31 twice the level, 16-23 run + 1, 15 special (0x8000 look in the long table, 0xC000 end of block, 0xA000 escape), 1-5 length with sign, 0 sign */
#include "libavutil/mem.h"
enum { JX_M2_LONG = 0x8000, JX_M2_END = 0xC000, JX_M2_ESC = 0xA000 };
typedef struct JxM2Tables { uint32_t near_[1024], far_[2048]; } JxM2Tables;    /* by 10 bits; by 17 bits when the first 6 are zero */
typedef struct JxM2Scan { uint32_t e[113][4][64]; uint8_t ready[113]; uint16_t m[4][64]; uint8_t scan[64]; } JxM2Scan;   /* by scale and kind: factor << 16 | position */
static JxM2Tables jx_m2_tables[2]; static int jx_m2_tables_ok;
static const uint32_t jx_m2_pow[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };

static av_cold uint32_t jx_m2_entry(const RL_VLC_ELEM *t, uint32_t c)          /* c: 32 bits of stream. What FFmpeg's reader would find */
{
    unsigned n = 0, k = c >> (32 - TEX_VLC_BITS); int len = t[k].len8, level = t[k].level;
    if (len < 0) { n = TEX_VLC_BITS; k = ((c << n) >> (32 + len)) + level; len = t[k].len8; level = t[k].level; }
    if (len <= 0) return JX_M2_ESC | 0x10000u * 65;                            /* no such code: a run past the end, the caller reports it */
    n += len; if (level == 127) return JX_M2_END | n << 1; if (!level) return JX_M2_ESC | n << 1; if (level > 126) return 0;
    return (uint32_t)level << 25 | (uint32_t)t[k].run << 16 | (n + 1) << 1 | ((c << n) >> 31);
}
static av_cold void jx_m2_init_tables(void)
{
    int ok = 1; for (int f = 0; f < 2; f++) { const RL_VLC_ELEM *t = f ? ff_mpeg2_rl_vlc : ff_mpeg1_rl_vlc;
        for (uint32_t i = 0; i < 1024; i++) { uint32_t a = jx_m2_entry(t, i << 22), b = jx_m2_entry(t, i << 22 | 0x3FFFFF); const int same = a == b && ((a >> 1) & 31) <= 10 && ((a >> 1) & 31); jx_m2_tables[f].near_[i] = same ? a : JX_M2_LONG; if (!same && i >= 16) ok = 0; }
        for (uint32_t i = 0; i < 2048; i++) { uint32_t a = jx_m2_entry(t, i << 15), b = jx_m2_entry(t, i << 15 | 0x7FFF); if (a != b) ok = 0; jx_m2_tables[f].far_[i] = a; } }
    jx_m2_tables_ok = ok;                                                      /* a table that does not fit: FFmpeg's own code is used */
}
static void jx_m2_scale(JxM2Scan *q, int scale) { for (int k = 0; k < 4; k++) for (int i = 0; i < 64; i++) { const int j = q->scan[i]; q->e[scale][k][i] = (uint32_t)(q->m[k][j] * scale) << 16 | j; } q->ready[scale] = 1; }
/* before the slices of a picture, on one thread: forget the scaled tables when a matrix or the scan has changed, prepare every scale the picture may use */
static void jx_m2_picture(MPVContext *c, JxM2Scan *q)
{
    const uint16_t *m[4] = { c->intra_matrix, c->chroma_intra_matrix, c->inter_matrix, c->chroma_inter_matrix }; int same = !memcmp(q->scan, c->intra_scantable.permutated, 64); for (int k = 0; k < 4; k++) same &= !memcmp(q->m[k], m[k], 128);
    if (!same) { memset(q->ready, 0, sizeof q->ready); memcpy(q->scan, c->intra_scantable.permutated, 64); for (int k = 0; k < 4; k++) memcpy(q->m[k], m[k], 128); }
    for (int i = 1; i < 32; i++) { const int s = c->q_scale_type ? ff_mpeg2_non_linear_qscale[i] : i * 2; if (!q->ready[s]) jx_m2_scale(q, s); }
}
#define JX_M2_ROOM (64 * 24 + 64)                                              /* bits one block can take at most: closer to the end FFmpeg's checked reader does the work */
/* what the inverse transform may leave out: 0 nothing, 1 only the first four rows and columns are used, 2 only DC; 3 and 4: the same plus coefficient 63 = 1 (mismatch control) */
static av_always_inline int jx_m2_kind(uint32_t seen) { return seen ? (seen & 0x24 ? 0 : 1) : 2; }
/* e: table of the block's kind, i: scan position before the next coefficient, odd: 1 for inter blocks. Returns the last scan position, or 64 and more for damage. *seen: the kind of block */
static av_always_inline unsigned jx_m2_coefficients(GetBitContext *gb, int16_t *block, const uint32_t *e, const JxM2Tables *t, int i, const uint32_t odd, uint32_t mismatch, uint32_t *seen, const int first)
{
    const uint8_t *const p = gb->buffer; uint32_t at = gb->index, all = 0;
    if (first) {                                                            /* an inter block's first coefficient has a short code of its own */
        const uint32_t c = AV_RB32(p + (at >> 3)) * jx_m2_pow[at & 7];
        if (c >> 31) { const uint32_t f = e[0]; const int v = (int)(3 * (f >> 16)) >> 5, g = -(int)((c >> 30) & 1), w = (v ^ g) - g; block[0] = w; mismatch ^= w; i = 0; at += 2; }
    }
    for (;;) {
        const uint32_t c = AV_RB32(p + (at >> 3)) * jx_m2_pow[at & 7]; uint32_t x = t->near_[c >> 22], f; int v, g;
        if (__builtin_expect(!!(x & 0x8000), 0)) {
            if (x == JX_M2_LONG) x = t->far_[c >> 15];
            if ((x & 0xE000) == 0xC000) { at += (x >> 1) & 31; break; }
            if (x & 0x8000) {
                if (x >> 16) { i = 64; break; }
                i += ((c >> 20) & 63) + 1; if (i > 63) break;
                v = (int)(c << 12) >> 20; at += 24; g = v >> 31; v = (v ^ g) - g; f = e[i]; v = (int)((2 * (uint32_t)v + odd) * (f >> 16)) >> 5; goto put;
            }
        }
        i += (x >> 16) & 255; at += (x >> 1) & 31; if (__builtin_expect(!!(i > 63), 0)) break;
        f = e[i]; v = (int)(((x >> 24) + odd) * (f >> 16)) >> 5; g = -(int)(x & 1);
put:    v = (v ^ g) - g; all |= f; mismatch ^= v; block[f & 0xFFFF] = v;
    }
    gb->index = at; { int k = jx_m2_kind(all & 63); if (mismatch & 1) { block[63] ^= 1; if (k) k += 2; } *seen = k; } return i;
}
