/* What stands between FFmpeg's normal interface and our decoders: opening, closing, refusing, picture times, and the calls of hwcontext_xenon.h. In libavcodec, on the console and on the PC. avcodec.c and decode.c call the ff_xenon_ functions.
 * Without a "xenon" device in hw_device_ctx a decoder runs plainly on the caller's thread with FFmpeg's own buffers: avformat_find_stream_info opens decoders like that. H.264 then refuses */
#include <stdatomic.h>
#include <stdio.h>
#include "libavutil/hwcontext_xenon.h"
#include "libavutil/hwcontext.h"
#include "libavutil/pixdesc.h"
#include "avcodec.h"
#include "codec_par.h"
#include "internal.h"
#include "jxh264.h"
#include "jx_wmv_pipe.h"
#include "jx_h264_vmx.h"
extern int jx_wmv_jobs_now; extern int JX_front_only;      /* h264_slice.c. 0: FFmpeg's own H.264 with samples in memory, for pictures that the GPU library cannot hold. Set for the whole film before its threads start */
#include "handle.h"
#include "xenon_av.h"
#include "../xenon/xenon.h"
struct H264Gpu; void h264gpu_draw(struct H264Gpu *, int number, float sx, float sy, float sw, float sh, float x, float y, float w, float h, int matrix, int full);
int jx_m2_threads = 5, jx_m2_parts = 31, jx_h264_pictures = 16, jx_h264_leave = 48, jx_vc1_gpu = 1;
void jx_os_best(void) { jx_m2_vmx = jx_m2_new = 1; jx_m2_mem = 7679; jx_m2_threads = 5; jx_m2_parts = 31; jx_wmv_sw = 62463; jx_wmv_threads = 5; jx_wmv_parsers = 3; jx_wmv_jobs = 5; jx_h264_pictures = 16; }
/* one film at a time. who: its context. library: 0 closed, 1 open or being opened, 2 the film is over, the pump closes it when out == 0 */
static _Atomic(AVCodecContext *) who; static atomic_int library, out, aborting; static char trouble[128]; static atomic_int bad, code, pooled;      /* pooled: pictures of the CPU decoders may lie in the pool */
void jxh_size(int jobs); void jxh_flush(int on); void jxh_given(JxHandle *h); int jxh_stuck(void); int jxh_kind(void);
unsigned jx_vc1_room(void); extern int jx_vc1_shaders /* 0 not made, 1 made, -1 not possible */; extern int jx_vc1_dead /* the GPU has hung in a VC-1 film */;
static int refuse(AVCodecContext *c, int e, const char *what, const char *why) { if (!atomic_load(&bad)) { snprintf(trouble, sizeof trouble, "%s: %s", what, why); atomic_store(&code, e); atomic_store(&bad, 1); } if (c) av_log(c, AV_LOG_ERROR, "%s: %s\n", what, why); return e; }
int ff_xenon_mine(const AVCodecContext *c) { return c == atomic_load(&who); }
static int xenon(const AVCodecContext *c) { return c->hw_device_ctx && ((AVHWDeviceContext *)c->hw_device_ctx->data)->type == AV_HWDEVICE_TYPE_XENON; }
static const char *name(int kind) { return kind == JX_MPEG2 ? "MPEG" : kind == JX_WMV12 ? "WMV" : kind == JX_VC1 ? "VC-1" : "H.264"; }
int jx_kind_of(enum AVCodecID id)
{
    switch (id) { case AV_CODEC_ID_MPEG1VIDEO: case AV_CODEC_ID_MPEG2VIDEO: return JX_MPEG2; case AV_CODEC_ID_WMV1: case AV_CODEC_ID_WMV2: return JX_WMV12; case AV_CODEC_ID_WMV3: case AV_CODEC_ID_VC1: return JX_VC1; case AV_CODEC_ID_H264: return JX_H264; default: return JX_OTHER; }
}
/* ---- pictures of the CPU decoders: one piece of physical memory: luma in rows of a multiple of 128 bytes, below it Cb and Cr side by side in rows of the same length. The GPU reads two rows as one texture row */
#define JX_MOST_SIDE 4096      /* of the CPU decoders' pictures. Two rows are one texture row, and a texture has at most 8192 samples; the loop filter of wmv/vmx.cpp takes 260 macroblocks. Below that only memory decides */
static void gone(void *o, uint8_t *p) { (void)o; jx_os_give(p); }
static int picture(AVCodecContext *c, AVFrame *f, int flags)
{
    const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(f->format); const int h = FFALIGN(f->height, 32); int ys = FFALIGN(f->width, 128), ch, all; if (jx_h264_vmx & 64 && c->codec_id == AV_CODEC_ID_H264 && !(ys & 128)) ys += 128; unsigned char *p; (void)flags;
    if (!d || d->log2_chroma_w != 1 || d->comp[0].depth != 8 || d->nb_components != 3) return refuse(c, AVERROR_PATCHWELCOME, name(jx_kind_of(c->codec_id)), "only 8 bit, 4:2:0 and 4:2:2"); if (c->width > JX_MOST_SIDE || c->height > JX_MOST_SIDE) return refuse(c, AVERROR_PATCHWELCOME, name(jx_kind_of(c->codec_id)), "larger than 4096x4096");
    atomic_store(&pooled, 1); ch = h >> d->log2_chroma_h; all = FFALIGN(ys * (h + ch), 65536); if (!(p = jx_os_take(all))) { av_log(c, AV_LOG_ERROR, "%s: no memory for a picture of the CPU: %d KB of physical memory, %u MB free, or all 40 pieces taken\n", name(jx_kind_of(c->codec_id)), all >> 10, jx_vc1_room()); return AVERROR(ENOMEM); } if (!(f->buf[0] = av_buffer_create(p, all, gone, NULL, 0))) { jx_os_give(p); return AVERROR(ENOMEM); }
    f->data[0] = p; f->data[1] = p + ys * h; f->data[2] = f->data[1] + ys / 2; f->linesize[0] = f->linesize[1] = f->linesize[2] = ys; f->extended_data = f->data; return 0;
}
struct Job { AVCodecContext *c; int (*f)(AVCodecContext *, void *); char *a; int *ret; int size; };
static void job(void *p, int i) { struct Job *j = p; const int e = j->f(j->c, j->a + i * j->size); if (j->ret) j->ret[i] = e; }
static int slices(AVCodecContext *c, int (*f)(AVCodecContext *, void *), void *a, int *ret, int n, int size) { struct Job j = { c, f, a, ret, size }; jx_os_spread(job, &j, n, jx_m2_threads); return 0; }
/* ---- picture times for VC-1 and WMV3. Containers often give only decoding times, and the pipeline has several pictures in work, so FFmpeg's best effort (the newest packet's time) is wrong.
 * Pictures come out in display order: one without a time of its own, or with one that does not go forward, gets the next decoding time after the picture before */
static int64_t due[64]; static unsigned head, tail; static int64_t last, step; static int begun;
static void times_reset(void) { head = tail = 0; begun = 0; step = 0; }
void ff_xenon_packet(AVCodecContext *c, const AVPacket *p) { int64_t t; if (!p || !p->size || !ff_xenon_mine(c) || jx_kind_of(c->codec_id) != JX_VC1) return; t = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts; if (t == AV_NOPTS_VALUE) return; if (p->duration > 0) step = p->duration; if (tail - head == 64) head++; due[tail++ & 63] = t; }
static void times(AVFrame *f)
{
    int64_t x = f->pts; if (x == AV_NOPTS_VALUE || (begun && x <= last)) {
        if (!begun) { if (head == tail) return; x = tail - head > 1 ? due[(head + 1) & 63] : due[head & 63]; }      /* only a picture that waits for B pictures has none: it is shown one picture after its decoding */
        else { while (head != tail && due[head & 63] <= last) head++; x = head != tail ? due[head & 63] : last + (step > 0 ? step : 1); }
    }
    if (begun && x - last > 0 && step <= 0) step = x - last; begun = 1; last = x; f->pts = f->best_effort_timestamp = f->pkt_dts = x;
}
void ff_xenon_waiting(AVCodecContext *c, int on) { if (ff_xenon_mine(c) && atomic_load(&library)) jxh_flush(on); }      /* FFmpeg waits for all its picture threads, and nobody takes their pictures */
void ff_xenon_frame(AVCodecContext *c, AVFrame *f) { struct Vc1Gpu *g; int s; if (f->format == AV_PIX_FMT_XENON) jxh_given((JxHandle *)f->buf[0]->data);      /* the program has it now */
    if (jx_kind_of(c->codec_id) == JX_VC1 && ff_jx_on_gpu(f, &g, &s)) f->format = AV_PIX_FMT_XENON;      /* data[] holds nothing */
    if (ff_xenon_mine(c) && jx_kind_of(c->codec_id) == JX_VC1) times(f); }
static atomic_int ended;      /* the decoder has said "end of file": all its pictures are with the program */
void ff_xenon_ended(AVCodecContext *c) { if (ff_xenon_mine(c)) atomic_store(&ended, 1); }
void ff_xenon_flush(AVCodecContext *c) { if (!ff_xenon_mine(c)) return; times_reset(); ff_xenon_waiting(c, atomic_exchange(&ended, 0) ? 3 : 2); }      /* 3: after the end the program still shows its last pictures; 2: a jump, nobody wants the old ones */
/* ---- VC-1 and WMV3 on the GPU (vc1gpu.h): decided here for the film, later by the pipeline (jx_wmv_pipe.c) for the pictures. No way back to the GPU within a film */
int av_xenon_vc1(const AVFrame *f, struct Vc1Gpu **g, int *slot) { return f->format == AV_PIX_FMT_XENON && ff_jx_on_gpu(f, g, slot); }
#define CPU(...) do { av_log(c, AV_LOG_ERROR, "VC-1 on the CPU: " __VA_ARGS__); return 0; } while (0)
static int laced(int order) { return order > AV_FIELD_PROGRESSIVE && !(jx_vc1_gpu & 2); }      /* the first picture's kind, from our vc1_parser.c. Not the sequence header's interlace bit: progressive films have it too */
static int on_gpu(AVCodecContext *c)
{
    AVXenonDeviceContext *d = ((AVHWDeviceContext *)c->hw_device_ctx->data)->hwctx; const int more = (c->extra_hw_frames > 0 ? c->extra_hw_frames : 6) + 1, force = d->flags & AV_XENON_VC1_NO_CHOICE;
    if (!jx_vc1_gpu || d->flags & AV_XENON_VC1_ON_CPU) CPU("the program wants it\n"); if (jx_vc1_dead) CPU("the graphics chip did not answer in an earlier film\n");
    if (c->width * c->height <= 1280 * 720) CPU("%dx%d is fast enough there\n", c->width, c->height); if (laced(c->field_order)) CPU("the film is interlaced\n");
    if (c->width > 1920 || c->height > 1088) CPU("larger than 1920x1088\n");
    if (jx_vc1_shaders < 0) CPU("the shaders could not be made\n"); if (!force && jx_vc1_room() < 200 + 3 * FFMAX(more - 3, 0)) CPU("%u MB free, the GPU way needs %d\n", jx_vc1_room(), 200 + 3 * FFMAX(more - 3, 0));      /* the GPU's pictures, and the CPU's on top if the film must change */
    if (!jx_vc1_shaders && (jx_vc1_shaders = vc1gpu_init(d->d3d) ? -1 : 1) < 0) CPU("the shaders could not be made, %u MB free\n", jx_vc1_room());      /* on this thread: making shaders does not touch the device's command buffer. They go with the device (jx_vc1_stop) */
    jx_wmv_gpu_more = more; return force ? 2 : 1;
}
int jx_vc1_check(const AVCodecParameters *p, JxVc1Info *i)
{
    double k; memset(i, 0, sizeof *i); if (jx_kind_of(p->codec_id) != JX_VC1 || !jx_vc1_gpu || jx_vc1_shaders < 0 || laced(p->field_order) || jx_vc1_dead || p->width * p->height <= 1280 * 720 || p->width > 1920 || p->height > 1088) return 0;
    if (p->codec_id == AV_CODEC_ID_WMV3 && (p->extradata_size < 4 || p->extradata[0] >> 6 >= 2 || !(p->extradata[1] & 1))) return 0;      /* Complex profile, or a transform of its own (res_fasttx) */
    i->mb_w = (p->width + 15) >> 4; i->mb_h = ((p->height + 15) >> 4) + 1 & ~1; i->keep = 2; i->most = 32; k = i->mb_w * i->mb_h / 8160.0; i->fixed = 24.5 + 9 * k + (jx_vc1_shaders ? 0 : 6); i->job = .9 + 13.6 * k; i->picture = .1 + 3.55 * k; i->change = .1 + 3.3 * k; return 1;      /* the most that was taken while playing, counted on the PC with 1920x1080 and 1440x1080, 3, 5 and 8 jobs; the 6 for the shaders are calculated */
}
/* ---- opening and closing, called by avcodec_open2 before threads and decoder start, after it, and by ff_codec_close */
int ff_xenon_open(AVCodecContext *c)
{
    const int kind = jx_kind_of(c->codec_id), hint = c->thread_count; AVCodecContext *none = NULL; if (kind == JX_OTHER || !av_codec_is_decoder(c->codec)) return 0;
    if (!xenon(c)) { if (kind == JX_H264) { av_log(c, AV_LOG_VERBOSE, "H.264 needs the xenon device\n"); return AVERROR(ENOSYS); } c->thread_count = 1; return 0; }
    if (!atomic_compare_exchange_strong(&who, &none, c)) return AVERROR(EBUSY);
    atomic_store(&aborting, 0); trouble[0] = 0; atomic_store(&bad, 0); atomic_store(&ended, 0); times_reset();
    while (atomic_load(&library)) { if (atomic_load(&aborting)) return AVERROR_EXIT; jx_os_yield(); }      /* the pump closes the last film's library when its last frame is back */
    if (kind != JX_H264 /* jxh_check knows its limits */ && (c->width > JX_MOST_SIDE || c->height > JX_MOST_SIDE)) return refuse(c, AVERROR_PATCHWELCOME, name(kind), "larger than 4096x4096"); c->thread_count = 1;
    switch (kind) {
    case JX_MPEG2: { const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(c->pix_fmt); if (d && (d->log2_chroma_w != 1 || d->comp[0].depth != 8)) return refuse(c, AVERROR_PATCHWELCOME, "MPEG", "only 8 bit, 4:2:0 and 4:2:2"); } jx_os_shift = jx_m2_mem & 512 ? 43648 : 0; if (jx_m2_mem & 1) c->get_buffer2 = picture; break;
    case JX_WMV12: case JX_VC1: jx_os_shift = 0; jx_wmv_jobs_now = hint > 1 ? av_clip(hint, 3, 8) : 0; jx_wmv_gpu = kind == JX_VC1 ? on_gpu(c) : 0; if (jx_wmv_sw & 1) c->get_buffer2 = picture; c->flags |= AV_CODEC_FLAG_BITEXACT; break;
    case JX_H264: {
        JxhInfo i; AVCodecParameters *p = avcodec_parameters_alloc(); int e; JX_front_only = 1; if (!p || avcodec_parameters_from_context(p, c) < 0) { avcodec_parameters_free(&p); return AVERROR(ENOMEM); } e = jxh_check(p, &i); avcodec_parameters_free(&p); if (e) return refuse(c, AVERROR_PATCHWELCOME, "H.264", i.why ? i.why : "unknown");
        if (i.soft) { JX_front_only = 0; c->get_buffer2 = picture; c->thread_type = FF_THREAD_FRAME; c->thread_count = hint < 0 ? 1 : hint > 1 ? av_clip(hint, 2, 16) : 6; if (jx_h264_vmx & 128) jx_os_places(1); else jx_os_places(0); av_log(c, AV_LOG_ERROR, "H.264: %dx%d is too large for the graphics chip: all on the CPU, slow\n", c->width, c->height); break; }
        { const int most = i.fields ? JXH_FIELD_SLOTS : 32, held = c->extra_hw_frames > 0 ? c->extra_hw_frames : 6; if (i.keep + 1 + held > most) { av_log(c, AV_LOG_ERROR, "H.264: the film keeps %d pictures, the program %d, and one is being decoded: only %d are possible\n", i.keep, held, most); return refuse(c, AVERROR(ENOMEM), "H.264", "too many pictures at one time"); } }      /* else the film could stand still */
        for (int n = hint > 1 ? av_clip(hint, 4, 16) : jx_h264_pictures; ; n = FFMAX(n - 4, 4)) {      /* less memory: fewer pictures in work, slower */
            atomic_store(&library, 1); jxh_size(n); e = jxh_want(&i, (c->extra_hw_frames > 0 ? c->extra_hw_frames : 6) + 1); if (!e && atomic_load(&aborting)) e = -2; if (!e && n > 4 && hint < 2 && (int)jx_vc1_room() < jx_h264_leave) {      /* it fits, but sound, subtitles and the player would have too little: closed by the display thread, once more with fewer */
                av_log(c, AV_LOG_INFO, "H.264: only %u MB free with %d pictures in work\n", jx_vc1_room(), n); atomic_store(&library, 2); while (atomic_load(&library)) { if (atomic_load(&aborting)) return AVERROR_EXIT; jx_os_yield(); } continue; }
            if (!e) { av_log(c, AV_LOG_INFO, "H.264: %d pictures in work, %u MB free\n", n, jx_vc1_room()); jxh_decoder(c, &i, n); break; }
            atomic_store(&library, e == -2 ? 2 : 0); if (e == 1 /* H264GPU_REFUSED */) return refuse(c, AVERROR_PATCHWELCOME, "H.264", "this size or kind of picture"); if (e == -2 || atomic_load(&aborting)) return AVERROR_EXIT; if (n == 4) return refuse(c, AVERROR(ENOMEM), "H.264", "not enough memory for the pictures"); }      /* 2: the display thread may be opening it at this moment */
        if (i.depth > 8 && c->framerate.den > 0 && av_q2d(c->framerate) > 31) av_log(c, AV_LOG_WARNING, "H.264: 10 bit with more than 30 pictures a second may be too slow for this console\n");
        break; }
    }
    return 0;
}
void ff_xenon_opened(AVCodecContext *c) { if (ff_xenon_mine(c) && jx_kind_of(c->codec_id) == JX_MPEG2 && jx_m2_parts > 1) { c->thread_count = jx_m2_parts; c->active_thread_type = FF_THREAD_SLICE; c->execute = slices; } }      /* after the opening: our slices do not go through FFmpeg's threads */
void ff_xenon_closed(AVCodecContext *c) { if (!ff_xenon_mine(c)) return; ff_xenon_waiting(c, 0); if (atomic_load(&library) == 1) atomic_store(&library, 2); atomic_store(&who, NULL); }
void ff_xenon_out(void) { atomic_fetch_add(&out, 1); } void ff_xenon_back(void) { atomic_fetch_sub(&out, 1); }      /* H.264 frames that FFmpeg has given out, until their last reference is gone */
/* ---- hwcontext_xenon.h */
int av_xenon_pump(AVBufferRef *device, int most)
{
    AVXenonDeviceContext *d = ((AVHWDeviceContext *)device->data)->hwctx; int n;
    if (atomic_load(&library) == 2 && !atomic_load(&out)) { jxh_end(); if (!jxh_stuck()) atomic_store(&library, 0); } if (jxh_stuck()) return refuse(NULL, AVERROR_EXTERNAL, "H.264", "the graphics chip does not answer any more");      /* then its memory stays taken for good */
    if (atomic_load(&pooled) && !atomic_load(&who)) { atomic_store(&pooled, 0); if (!jx_os_drop()) atomic_store(&pooled, 1); }
    n = jxh_refresh(d->d3d, most); if (n < 0) return refuse(NULL, AVERROR_EXTERNAL, "H.264", "the graphics chip does not answer any more"); while (jx_vc1_gpu) { const int k = ff_jx_pump(n < most) /* also with 0: finished pictures, a hang */; if (k < 0) return refuse(NULL, AVERROR_EXTERNAL, "VC-1", "the graphics chip does not answer any more"); if (!k) break; n++; } return n;
}
int av_xenon_state(const AVFrame *f) { int n; struct Vc1Gpu *g; if (av_xenon_vc1(f, &g, &n)) return AV_XENON_READY; if (f->format != AV_PIX_FMT_XENON) return f->data[0] ? AV_XENON_READY : AV_XENON_DROPPED; n = jxh_slot(f, NULL, NULL); return n >= 0 ? AV_XENON_READY : n == -1 ? AV_XENON_WAIT : AV_XENON_DROPPED; }
int av_xenon_draw(AVBufferRef *device, const AVFrame *f, float x, float y, float w, float h)
{
    int s = av_xenon_state(f), n, m; float l = 0, t = 0; struct Vc1Gpu *v; (void)device; m = f->colorspace == AVCOL_SPC_UNSPECIFIED ? f->height > 576 : f->colorspace == AVCOL_SPC_BT709; if (av_xenon_vc1(f, &v, &n)) { vc1gpu_draw(v, n, f->crop_left, f->crop_top, f->width, f->height, x, y, w, h, m, f->color_range == AVCOL_RANGE_JPEG); return s; } if (s != AV_XENON_READY || f->format != AV_PIX_FMT_XENON || !jxh_gpu()) return s == AV_XENON_READY ? AVERROR(EINVAL) : s; n = jxh_slot(f, &l, &t);
    h264gpu_draw(jxh_gpu(), n, l + f->crop_left, t + f->crop_top, f->width, f->height, x, y, w, h, m, f->color_range == AVCOL_RANGE_JPEG); return s;
}
const char *av_xenon_trouble(AVBufferRef *device) { const char *t; (void)device; if (atomic_load(&bad)) return trouble; if (atomic_load(&library) == 1 && (t = jxh_trouble())) { refuse(NULL, jxh_kind() == 2 ? AVERROR_PATCHWELCOME : AVERROR_EXTERNAL, "H.264", t); return trouble; } return NULL; }
int av_xenon_error(AVBufferRef *device) { return av_xenon_trouble(device) ? atomic_load(&code) : 0; }
void av_xenon_abort(AVBufferRef *device) { (void)device; atomic_store(&aborting, 1); if (atomic_load(&library)) jxh_abort(); if (jx_vc1_gpu) ff_jx_abort(); }
int ff_jx_wreck(void); void jx_vc1_stop(void); int jx_vc1_wreck(void) { if (!ff_jx_wreck()) return 0; jx_vc1_stop(); return 1; }      /* after a fault, display thread, every thread of ours has ended. 0 = the GPU hangs, nothing may be freed */
struct Flush { const AVFrame *f; int ch; }; enum { BANDS = 17 };
static void flush(void *p, int i) { struct Flush *q = p; const AVFrame *f = q->f; const int h = f->height, y0 = h * i / BANDS, y1 = h * (i + 1) / BANDS, c0 = q->ch * i / BANDS, c1 = q->ch * (i + 1) / BANDS; jx_os_flush(f->data[0] + y0 * f->linesize[0], (y1 - y0) * f->linesize[0]); jx_os_flush(f->data[1] + c0 * f->linesize[1], (c1 - c0) * f->linesize[1]); }
void av_xenon_write_back(const AVFrame *f) { struct Flush q = { f, 0 }; if (f->format == AV_PIX_FMT_XENON || !f->data[1]) return; q.ch = AV_CEIL_RSHIFT(f->height, av_pix_fmt_desc_get(f->format)->log2_chroma_h); jx_os_spread(flush, &q, BANDS, 5); }
