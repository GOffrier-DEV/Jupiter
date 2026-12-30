/* VC-1 / WMV3 coefficients for in-order PowerPC, included by vc1_block.c. Same results as the loops around vc1_decode_ac_coeff, bit for bit; also built on the PC, to prove it.
 * One table word per code, no shift by a register amount. Entry: 24-31 level, 22 last, 16-21 run, 15 look further (0-14: which piece of far_), 14 ask FFmpeg's reader (no such code), 13 with 14: escape, its length in 1-5, 1-5 length with sign, 0 sign */
enum { JX_WMV_FAR = 0x8000, JX_WMV_ASK = 0x4000, JX_WMV_ESC = 0x2000, JX_WMV_FARBITS = 7, JX_WMV_PIECES = 96 };
typedef struct JxWmvAc { uint32_t near_[1024], far_[JX_WMV_PIECES << JX_WMV_FARBITS]; } JxWmvAc;
static JxWmvAc jx_wmv_ac[AC_MODES]; static int jx_wmv_ac_ok;
static av_cold uint32_t jx_wmv_ac_entry(int cs, uint32_t c)                     /* c: 32 bits of stream; what FFmpeg's reader finds there */
{
    const VLCElem *t = ff_vc1_ac_coeff_table[cs]; unsigned n = 0, bits = AC_VLC_BITS, k = c >> (32 - AC_VLC_BITS); int depth = 0;
    while (t[k].len < 0) { if (++depth == 3) return JX_WMV_ASK; n += bits; bits = -t[k].len; k = ((c << n) >> (32 - bits)) + t[k].sym; }
    if (t[k].len <= 0 || t[k].sym < 0 || t[k].sym >= ff_vc1_ac_sizes[cs]) return JX_WMV_ASK; if (t[k].sym == ff_vc1_ac_sizes[cs] - 1) return JX_WMV_ASK | JX_WMV_ESC | (n + t[k].len) << 1;
    { const int i = t[k].sym; n += t[k].len; if (n > 30) return JX_WMV_ASK; return (uint32_t)vc1_index_decode_table[cs][i][1] << 24 | (uint32_t)(i >= vc1_last_decode_table[cs]) << 22 | (uint32_t)vc1_index_decode_table[cs][i][0] << 16 | (n + 1) << 1 | (c << n) >> 31; }
}
static av_cold void jx_wmv_ac_init(void)
{
    if (jx_wmv_ac_ok) return;
    for (int cs = 0; cs < AC_MODES; cs++) { unsigned pieces = 0; for (uint32_t i = 0; i < 1024; i++) {
        const uint32_t lo = i << 22, e = jx_wmv_ac_entry(cs, lo), h = jx_wmv_ac_entry(cs, lo | 0x3FFFFF); int same = e == h && ((e & JX_WMV_ASK) || ((e >> 1) & 31) <= 10);
        if (same && (e & JX_WMV_ASK)) for (uint32_t j = 0; j < 1 << JX_WMV_FARBITS; j++) same &= jx_wmv_ac_entry(cs, lo | j << (22 - JX_WMV_FARBITS)) == e;
        if (same) { jx_wmv_ac[cs].near_[i] = e; continue; } if (pieces == JX_WMV_PIECES) { jx_wmv_ac[cs].near_[i] = JX_WMV_ASK; continue; }
        for (uint32_t j = 0; j < 1 << JX_WMV_FARBITS; j++) { const uint32_t b = lo | j << (22 - JX_WMV_FARBITS), x = jx_wmv_ac_entry(cs, b), y = jx_wmv_ac_entry(cs, b | ((1 << (22 - JX_WMV_FARBITS)) - 1)); jx_wmv_ac[cs].far_[pieces << JX_WMV_FARBITS | j] = x == y ? x : JX_WMV_ASK; }
        jx_wmv_ac[cs].near_[i] = JX_WMV_FAR | pieces++; } }
    jx_wmv_ac_ok = 1;
}
#define JX_WMV_ROOM (64 * 40)                                                   /* closer to the end of the data FFmpeg's checked reader does the work */
static av_always_inline int jx_wmv_ac_room(const VC1Context *v) { return JX_WMV_ON(64) && v->gb.size_in_bits - v->gb.index > JX_WMV_ROOM; }
/* reads from scan position i up to a coefficient marked last, or beyond end. Value: level * scale + add with the sign. Returns the position after the last one, or a negative error */
static av_always_inline int jx_wmv_ac_read(VC1Context *v, const int cs, int16_t *block, const uint8_t *zz, int i, const int end, const uint32_t scale, const uint32_t add)
{
    GetBitContext *const gb = &v->gb; const JxWmvAc *const t = &jx_wmv_ac[cs]; const uint8_t *const p = gb->buffer; uint32_t at = gb->index;
    for (;;) {
        const uint32_t c = AV_RB32(p + (at >> 3)) * ff_jx_pow[at & 7]; uint32_t x = t->near_[c >> 22], a, g; int last;
        if (__builtin_expect(x & (JX_WMV_FAR | JX_WMV_ASK), 0)) {
            if (x & JX_WMV_FAR) x = t->far_[(x & 0x7FFF) << JX_WMV_FARBITS | ((c >> (22 - JX_WMV_FARBITS)) & ((1 << JX_WMV_FARBITS) - 1))];
            if ((x & (JX_WMV_ASK | JX_WMV_ESC)) == (JX_WMV_ASK | JX_WMV_ESC)) {              /* escape, then 1: level is larger, 01: run is longer, 00: plain numbers (FFmpeg's reader does those) */
                uint32_t b = at + ((x >> 1) & 31), d = AV_RB32(p + (b >> 3)) * ff_jx_pow[b & 7]; const int longer = !(d >> 31);
                if (d >> 30) {
                    uint32_t y; b += 1 + longer; d = AV_RB32(p + (b >> 3)) * ff_jx_pow[b & 7]; y = t->near_[d >> 22]; if (y & JX_WMV_FAR) y = t->far_[(y & 0x7FFF) << JX_WMV_FARBITS | ((d >> (22 - JX_WMV_FARBITS)) & ((1 << JX_WMV_FARBITS) - 1))];
                    if (!(y & JX_WMV_ASK)) {
                        unsigned run = (y >> 16) & 63, level = y >> 24; last = !!(y & 0x400000); if (longer) run += (last ? vc1_last_delta_run_table[cs][level] : vc1_delta_run_table[cs][level]) + 1; else level += last ? vc1_last_delta_level_table[cs][run] : vc1_delta_level_table[cs][run];
                        i += run; at = b + ((y >> 1) & 31); if (i > end) break; a = level * scale + add; g = -(y & 1); block[zz[i++]] = (a ^ g) - g; if (last) break; continue;
                    }
                }
            }
            if (x & JX_WMV_ASK) {
                int skip, value, ret; gb->index = at; ret = vc1_decode_ac_coeff(v, &last, &skip, &value, cs); at = gb->index; if (ret < 0) return ret;
                i += skip; if (i > end) break; value = (int16_t)(value * scale); if (add) value += value < 0 ? -(int)add : (int)add; block[zz[i++]] = value; if (last) break; continue;
            }
        }
        i += (x >> 16) & 63; at += (x >> 1) & 31; if (__builtin_expect(i > end, 0)) break;
        a = (x >> 24) * scale + add; g = -(x & 1); block[zz[i++]] = (a ^ g) - g; if (x & 0x400000) break;
    }
    gb->index = at; return i;
}
/* the levels of an intra block times scale, add with their sign; DC stays */
static av_always_inline void jx_wmv_ac_scale(int16_t *block, int scale, int add)
{
#if JX_WMV_VMX
    jxv_wmv_scale(block, scale, add);
#else
    for (int k = 1; k < 64; k++) if (block[k]) { block[k] *= scale; if (add) block[k] += block[k] < 0 ? -add : add; }
#endif
}
#define JX_WMV_STEP(sh) ff_jx_pow[sh]                                           /* 1 << sh; from the table, or the compiler makes it a shift by a register again */
