/* The player's way into the patched H.264 decoder (jxh264.h) */
#define JX_GPU_FIELDS 1                 /* set by merge/patch.py: the GPU library does field pictures (8 bit) and 10 bit frames. No compiler switch needed */
#define JX_GPU_MBAFF 1                  /* and 8 bit MBAFF frames */
#include "avcodec.h"
#include "h264dec.h"
#include "h264_ps.h"
#include "libavutil/mem.h"
#include "jxh264.h"
static void gone(void *o, uint8_t *d) { jxh_unref((JxHandle *)d); }
static int get_buffer(AVCodecContext *c, AVFrame *f, int flags)        /* no samples: every plane pointer is the handle */
{
    JxHandle *h = jxh_new(); if (!h) return AVERROR(ENOMEM); if (!(f->buf[0] = av_buffer_create((uint8_t *)h, sizeof *h, gone, NULL, 0))) { jxh_unref(h); return AVERROR(ENOMEM); }
    f->data[0] = f->data[1] = f->data[2] = (uint8_t *)h; f->linesize[0] = FFALIGN(c->coded_width, 32) << (f->format == AV_PIX_FMT_YUV420P10); f->linesize[1] = f->linesize[2] = f->linesize[0] / 2; f->extended_data = f->data; return 0;
}
/* Both fields of a frame can come in one packet; then the first one is decoded while FFmpeg's setup is still held, and waits there for a job (jxh_jobs, 16). FFmpeg gives a frame out only `pictures` packets later, and the display must let it go before a slot is free: with more than jobs / 2 picture threads both could wait for each other */
void jxh_decoder(AVCodecContext *c, const JxhInfo *info, int pictures) { c->get_buffer2 = get_buffer; c->thread_count = info && info->fields ? FFMIN(pictures / 2, 8) : pictures; c->thread_type = FF_THREAD_FRAME; }
int jxh_slot(const AVFrame *f, float *left, float *top)
{
    const JxHandle *h; int off; if (!f->buf[0]) return -1; h = (const JxHandle *)f->buf[0]->data; off = (int)(f->data[0] - f->buf[0]->data); if (left) *left = off % f->linesize[0] >> (f->format == AV_PIX_FMT_YUV420P10); if (top) *top = off / f->linesize[0]; switch (jxh_ready(h)) { case 0: return -1; case 1: return h->slot; default: return -2; }
}
#ifdef JX_GPU_MBAFF           /* and macroblock pairs */
#define JX_MBAFF_TOO 1
#else
#define JX_MBAFF_TOO 0
#endif
#ifndef JX_MBAFF_MOST         /* macroblocks: larger MBAFF films are refused, the GPU is too slow for them (1920x1080: 62 ms a picture, measured). Test programs set 8191 */
#define JX_MBAFF_MOST 1620    /* 720x576 */
#endif
/* How many pictures the level lets a decoder keep (table A-1, MaxDpbMbs). Unknown level: 16. A film may break its level: never fewer than its references */
static int level_pictures(const SPS *s)
{
    static const int most[][2] = { { 11, 900 }, { 20, 2376 }, { 21, 4752 }, { 30, 8100 }, { 31, 18000 }, { 32, 20480 }, { 41, 32768 }, { 42, 34816 }, { 50, 110400 }, { 52, 184320 } }; int i;
    for (i = 0; i < FF_ARRAY_ELEMS(most); i++) if (s->level_idc >= 9 && s->level_idc <= most[i][0]) return av_clip(most[i][1] / FFMAX(s->mb_width * s->mb_height, 1), 1, 16); return 16;
}
static int is_supported(const SPS *s, const char **why)
{
#ifdef JX_GPU_FIELDS          /* the library with 10 bit and field pictures */
    if (s->bit_depth_luma == s->bit_depth_chroma && ((s->bit_depth_luma == 10 && s->frame_mbs_only_flag) || (s->bit_depth_luma == 8 && !s->frame_mbs_only_flag && s->ref_frame_count + 7 <= JXH_FIELD_SLOTS && (JX_MBAFF_TOO || !s->mb_aff)))) ; else
#else
    if (!s->frame_mbs_only_flag) { *why = "interlaced"; return 0; }
#endif
    if (s->bit_depth_luma != 8 || s->bit_depth_chroma != 8) { *why = s->bit_depth_luma == 10 && s->bit_depth_chroma == 10 ? "10 bit, interlaced" : "this number of bits per sample"; return 0; }
    *why = s->chroma_format_idc != 1 ? "not 4:2:0" : s->mb_aff && !JX_MBAFF_TOO ? "interlaced (MBAFF)" : s->mb_aff && s->mb_width * s->mb_height > JX_MBAFF_MOST ? "interlaced (MBAFF) and larger than 720x576: too slow" : s->transform_bypass ? "lossless" : s->mb_width * s->mb_height > 8191 || s->mb_width > 255 || s->mb_height > 255 ? "picture too big" : NULL; return !*why;
}
static int only_too_big(const SPS *s) { return s->mb_width <= 256 && s->mb_height <= 256 && !s->transform_bypass && s->chroma_format_idc == 1 && s->bit_depth_luma == 8 && s->bit_depth_chroma == 8 && (s->mb_width * s->mb_height > 8191 || s->mb_width > 255 || s->mb_height > 255); }      /* 4096x4096: xenon_av.c, picture() */
int jxh_check(const AVCodecParameters *p, JxhInfo *info)
{
    H264ParamSets ps = { 0 }; int avc = 0, length = 0, i, ret = -1; AVCodecContext *c; memset(info, 0, sizeof *info); info->why = "no sequence header"; if (!p->extradata_size || !(c = avcodec_alloc_context3(NULL))) return -1;      /* the parser of the headers reads flags in the context: NULL is not allowed */
    if (ff_h264_decode_extradata(p->extradata, p->extradata_size, &ps, &avc, &length, 0, c) >= 0) for (i = 0; i < MAX_SPS_COUNT; i++) { const SPS *s = ps.sps_list[i]; if (!s) continue; if (is_supported(s, &info->why) || (info->soft = only_too_big(s))) { info->mb_w = s->mb_width; info->mb_h = s->mb_height; info->depth = s->bit_depth_luma; info->fields = !s->frame_mbs_only_flag; info->refs = FFMAX(s->ref_frame_count, 1); info->reorder = s->bitstream_restriction_flag ? s->num_reorder_frames : FFMIN(4, info->refs); info->keep = info->refs + info->reorder; if (s->bitstream_restriction_flag) info->keep = FFMIN(info->keep, FFMAX3(s->max_dec_frame_buffering, info->refs, info->reorder)); info->keep = FFMIN(info->keep, FFMAX(level_pictures(s), info->refs)); ret = 0; } else ret = -1; break; }
    ff_h264_ps_uninit(&ps); avcodec_free_context(&c); return ret;
}
