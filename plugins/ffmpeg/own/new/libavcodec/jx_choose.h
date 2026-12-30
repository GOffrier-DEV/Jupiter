/* Whose routines a codec gets, in one place. FFmpeg's files are shared by all decoders, so the codec's number decides; every decoder listens only to its own switches (xenon.h). On the PC all of this is empty */
#ifndef JX_CHOOSE_H
#define JX_CHOOSE_H
#include "avcodec.h"
#include "blockdsp.h"
#include "hpeldsp.h"
#include "idctdsp.h"
#include "simple_idct.h"
#if HAVE_BIGENDIAN
#include "jx_wmv_fast.h"
extern int jx_m2_vmx, jx_m2_mem;
void jxv_m2_idct_put(uint8_t *d, ptrdiff_t s, int16_t *b); void jxv_m2_idct_add(uint8_t *d, ptrdiff_t s, int16_t *b); void jxv_m2_hpel(op_pixels_func (*put)[4], op_pixels_func (*avg)[4]); void jxv_m2_clear(int16_t *b);
static inline int jx_is_m2(enum AVCodecID id) { return id == AV_CODEC_ID_MPEG1VIDEO || id == AV_CODEC_ID_MPEG2VIDEO; }
static inline int jx_is_wmv(enum AVCodecID id) { return id == AV_CODEC_ID_WMV1 || id == AV_CODEC_ID_WMV2 || id == AV_CODEC_ID_WMV3 || id == AV_CODEC_ID_VC1; }
static av_unused av_cold void jx_choose_hpel(HpelDSPContext *c, enum AVCodecID id)
{
    if (jx_is_m2(id)) { if (jx_m2_vmx) jxv_m2_hpel(c->put_pixels_tab, c->avg_pixels_tab); }
    else if (jx_is_wmv(id)) { if (JX_WMV_ON(4)) jxv_wmv_hpel(c->put_pixels_tab, c->put_no_rnd_pixels_tab, c->avg_pixels_tab, c->avg_no_rnd_pixels_tab); }
}
static av_unused av_cold void jx_choose_clear(BlockDSPContext *c, enum AVCodecID id)
{
    if (jx_is_m2(id)) { if (jx_m2_mem & 8) c->clear_blocks = jxv_m2_clear; }
    else if (jx_is_wmv(id)) { if (JX_WMV_ON(256)) { c->clear_block = jxv_wmv_clear1; c->clear_blocks = jxv_wmv_clear6; } }
}
static av_unused av_cold void jx_choose_idct(IDCTDSPContext *c, const AVCodecContext *a)
{
    const int plain = !a->lowres && a->bits_per_raw_sample <= 8 && c->idct_put == ff_simple_idct_put_int16_8bit;
    if (jx_is_m2(a->codec_id)) { if (jx_m2_vmx && plain) { c->idct_put = jxv_m2_idct_put; c->idct_add = jxv_m2_idct_add; c->perm_type = FF_IDCT_PERM_TRANSPOSE; } return; }
    if (!jx_is_wmv(a->codec_id)) return;
    if (JX_WMV_ON(32)) { c->put_pixels_clamped = jxv_wmv_putu; c->put_signed_pixels_clamped = jxv_wmv_puts; c->add_pixels_clamped = jxv_wmv_adds; }
    if (JX_WMV_ON(128) && plain && a->codec_id == AV_CODEC_ID_WMV1) { c->idct_put = jxv_wmv_simple_put; c->idct_add = jxv_wmv_simple_add; c->perm_type = FF_IDCT_PERM_TRANSPOSE; }
}
#else
#define jx_choose_hpel(c, id) ((void)0)
#define jx_choose_clear(c, id) ((void)0)
#define jx_choose_idct(c, a) ((void)0)
#endif
#endif
