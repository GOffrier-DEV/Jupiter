#undef avcodec_send_packet
#include "subs/subs.h"
static AVBufferRef* device;                                                  /* our decoders: libavutil/hwcontext_xenon.h. Everything that is only theirs is in this file and begins with av_xenon_ */
static VideoState* film; static struct { void* file; int64_t at, size; } in;
static SDL_mutex* door;                                                      /* pause and step are switched by the display thread and by the reader after a jump */
static double refresh_ = 1 / 60.0, late, goal = -1, last, soundFrom = -1e9, scanFrom, scanTo, scanAt, jumpAt;      /* late: the program keeps one finished screen more in hand than ffplay expects. goal: where a jump goes to, until its first picture is shown */
static volatile int joining; /* another sound track begins while the picture goes on: it starts where the picture is by then */ static float scan; static int wantPause, scanEnd, speakers, subsMode, queue_, hung; static volatile int gone, state_, wantSound = -2, wantText = -2; static char why[160];
static AVFrame* held[4]; static struct { double pts; int serial; } when[4]; static int turn, shown, field, mbw, mbh; void* h264gpu_texture(struct H264Gpu*, int, int);                             /* the GPU may still read what the screen showed last */

static void fail(int state, const char* step, int e) { if (state_) return; if (step) { char t[64] = ""; av_strerror(e, t, sizeof t); snprintf(why, sizeof why, "%s: %s", step, t); } state_ = state; }
static int faulted; void jx_th_fault(void); int jx_th_alive(void); void jxh_quit(void); void jx_film_fault(void) { faulted = 1; fail(FILM_REFUSED, "a thread stopped", AVERROR_BUG); jx_th_fault(); }      /* from now on every thread of ours leaves, see threads.cpp */ int jx_film_begun(void) { return film_started; }
void jx_film_quiet(void) { VideoState* is = film; if (is && is->audio_st) { const double from = frame_queue_nb_remaining(&is->pictq) && frame_queue_peek(&is->pictq)->serial == is->videoq.serial ? frame_queue_peek(&is->pictq)->pts : NAN; while (frame_queue_nb_remaining(&is->sampq)) { const Frame* a = frame_queue_peek(&is->sampq); if (a->serial == is->audioq.serial && !(a->pts + a->duration < from)) break; frame_queue_next(&is->sampq); } } }      /* sound thread, while it waits: what is left from before a jump, and what lies before the first picture */
/* ---- the decoder threads, without ffplay's filters */
/* WMV1 and 2 at 1080p60 are more than the console can do, and they have no pictures that may be left out: when the picture is far behind, it goes on at a key picture, the next one that is not late yet, else the last one there is */
/* Large H.264 on the CPU: the same, but a picture sent now comes out only after those in work (lead). When it takes much longer than the film gives and key pictures are near each other, only they are decoded for the rest of the film:
 * a picture now and then at its right time, instead of a few and then a standstill */
static double film_to;      /* s: what comes before it was sent before the last leap, its lateness says nothing */
static void catch_up(VideoState *is, double now, double pts)
{
    const int id = is->viddec.avctx->codec_id; PacketQueue *const q = &is->videoq; const double tb = av_q2d(is->video_st->time_base); int best = -1; MyAVPacketList m; double lead = .05; if ((!film_soft && id != AV_CODEC_ID_WMV1 && id != AV_CODEC_ID_WMV2) || is->viddec.packet_pending) return;
    if (film_soft) { if (film_keys || pts < film_to) return; lead += FFMIN(soft_ms() * film_soft / 1000, 2); }
    SDL_LockMutex(q->mutex); { const int n = (int)av_fifo_can_read(q->pkt_list); for (int i = 0; i < n && av_fifo_peek(q->pkt_list, &m, 1, i) >= 0; i++) { if (!m.pkt->size || m.serial != q->serial) { if (m.serial == q->serial) break; best = -1; continue; } if (m.pkt->flags & AV_PKT_FLAG_KEY && m.pkt->pts != AV_NOPTS_VALUE) { const double t = m.pkt->pts * tb; if (film_soft && best < 0 && soft_ms() * fps > 1600 && t > film_keyAt && t - film_keyAt < 2.5) { film_keys = 1; film_skipping = 0; best = -1; av_log(NULL, AV_LOG_ERROR, "%d ms for a picture, the film gives %d: from here on only key pictures\n", (int)soft_ms(), (int)(1000 / fps)); break; } if (film_soft && t - now > 2 * (now - pts)) break; /* a standstill longer than that is worse than being late */ best = i; film_to = t; if (t >= now + lead) break; } } }
    while (best-- > 0 && av_fifo_read(q->pkt_list, &m, 1) >= 0) { q->nb_packets--; q->size -= m.pkt->size + sizeof m; q->duration -= m.pkt->duration; is->frame_drops_early++; av_packet_free(&m.pkt); } SDL_UnlockMutex(q->mutex);
}
static int video_thread(void *arg)
{
    VideoState *is = arg; AVFrame *frame = av_frame_alloc(); const AVRational tb = is->video_st->time_base; int ret; if (!frame) return AVERROR(ENOMEM);
    for (;;) {
        FrameData *fd; double pts; if ((ret = get_video_frame(is, frame)) < 0) break; if (!ret) continue;
        if (until > -1e9 && is->viddec.pkt_serial == is->videoq.serial) {      /* after a jump: from the key picture up to the wanted place, unseen. A next jump ends it */
            pts = frame->pts == AV_NOPTS_VALUE ? NAN : frame->pts * av_q2d(tb); if (!isnan(pts) && pts < until - (fps > 0 ? .5 / fps : 0)) { av_frame_unref(frame); continue; } until = -1e9; film_skipping = 0;
        }
        av_xenon_write_back(frame); fd = frame->opaque_ref ? (FrameData*)frame->opaque_ref->data : NULL; pts = frame->pts == AV_NOPTS_VALUE ? NAN : frame->pts * av_q2d(tb);
        if (film_skips_ok) { const double early = pts - get_master_clock(is); if (!isnan(early) && fabs(early) < AV_NOSYNC_THRESHOLD) { const double all = film_soft ? queue_ / (fps > 0 ? fps : 25) : 0; /* the large ones: before the queue is empty, what is in work already comes late anyway */ if (early < (film_soft ? all * .3 : 0.02)) film_skipping = !film_keys; else if (early > (film_soft ? all * .7 : 0.10)) film_skipping = 0; if (early < -0.4 && film_started && !scan && is->viddec.pkt_serial == is->videoq.serial) catch_up(is, pts - early, pts); } }
        ret = queue_picture(is, frame, pts, fps > 0 ? 1 / fps : 0, fd ? fd->pkt_pos : -1, is->viddec.pkt_serial); av_frame_unref(frame); if (ret < 0) break;
    }
    av_frame_free(&frame); return 0;
}
static int audio_thread(void *arg)
{
    VideoState *is = arg; AVFrame *frame = av_frame_alloc(); Frame *af; int got; if (!frame) return AVERROR(ENOMEM);
    double since = 0; while ((got = decoder_decode_frame(&is->auddec, frame, NULL)) >= 0) { breathe(&since);
        FrameData *fd; if (!got) continue;
        if (soundFrom > -1e9 && is->auddec.pkt_serial == is->audioq.serial) { if (joining) { const double v = get_clock(&is->vidclk); if (v > soundFrom) soundFrom = v; } if (frame->pts != AV_NOPTS_VALUE && (frame->pts + frame->nb_samples) / (double)frame->sample_rate < soundFrom) { av_frame_unref(frame); continue; } soundFrom = -1e9; joining = 0; }      /* the same for the sound */
        if (!(af = frame_queue_peek_writable(&is->sampq))) break;
        if (frame->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) { const int n = frame->ch_layout.nb_channels; av_channel_layout_uninit(&frame->ch_layout); av_channel_layout_default(&frame->ch_layout, n); }
        fd = frame->opaque_ref ? (FrameData*)frame->opaque_ref->data : NULL; af->pts = frame->pts == AV_NOPTS_VALUE ? NAN : frame->pts * av_q2d((AVRational){ 1, frame->sample_rate }); af->pos = fd ? fd->pkt_pos : -1; af->serial = is->auddec.pkt_serial; af->duration = av_q2d((AVRational){ frame->nb_samples, frame->sample_rate });
        av_frame_move_ref(af->frame, frame); frame_queue_push(&is->sampq);
    }
    av_frame_free(&frame); return 0;
}
/* text goes to subs/subs.c, which draws it. 0: it cannot (any more), plain lines as for a picture */
static int drawn(VideoState* is, const AVSubtitle* s)
{
    const long long at = s->pts != AV_NOPTS_VALUE ? s->pts / 1000 : 0; for (unsigned i = 0; i < s->num_rects; i++) { int k = 1; if (!s->rects[i]->ass) continue; while (!(k = jx_subs_event(s->rects[i]->ass, at + s->start_display_time, at + s->end_display_time, is->subdec.pkt_serial)) && !is->subtitleq.abort_request && is->subdec.pkt_serial == is->subtitleq.serial) jff_sleep(20000); if (k < 0) return 0; } return 1;
}
static int subtitle_thread(void *arg)                                      /* pictures (DVD, Blu-ray) as in ffplay, and text, which ffplay leaves out */
{
    VideoState *is = arg; Frame *sp; int got; static int serial;
    for (;;) {
        if (!(sp = frame_queue_peek_writable(&is->subpq))) return 0; if ((got = decoder_decode_frame(&is->subdec, NULL, &sp->sub)) < 0) break; if (!got) continue;
        if (sp->sub.format && (!sp->sub.num_rects || drawn(is, &sp->sub))) { avsubtitle_free(&sp->sub); continue; }
        sp->pts = sp->sub.pts != AV_NOPTS_VALUE ? sp->sub.pts / (double)AV_TIME_BASE : 0; sp->serial = is->subdec.pkt_serial; sp->width = is->subdec.avctx->width; sp->height = is->subdec.avctx->height; sp->uploaded = 0; sp->pos = ++serial; frame_queue_push(&is->subpq);
    }
    return 0;
}
/* ---- opening */
int jx_film_vc1 = 1;                                                         /* the setting: progressive VC-1 and WMV3 on the GPU */
static void vc1_way(int gpu) { ((AVXenonDeviceContext*)((AVHWDeviceContext*)device->data)->hwctx)->flags = gpu ? AV_XENON_VC1_NO_CHOICE : AV_XENON_VC1_ON_CPU; }
static int open_codec(AVFormatContext *ic, int k, int hold, int work, AVCodecContext **out)
{
    AVCodecContext *c = avcodec_alloc_context3(NULL); const AVCodec *codec = avcodec_find_decoder(ic->streams[k]->codecpar->codec_id); int e = AVERROR(ENOMEM); *out = NULL; if (!c) return e;
    if (!codec) e = AVERROR_DECODER_NOT_FOUND; else if ((e = avcodec_parameters_to_context(c, ic->streams[k]->codecpar)) >= 0) {
        c->pkt_timebase = ic->streams[k]->time_base; c->codec_id = codec->id; c->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
        if (c->codec_type == AVMEDIA_TYPE_VIDEO) { c->hw_device_ctx = av_buffer_ref(device); c->extra_hw_frames = hold; c->thread_count = work; e = c->hw_device_ctx ? 0 : AVERROR(ENOMEM); } if (e >= 0) e = avcodec_open2(c, codec, NULL);
    }
    if (e < 0) avcodec_free_context(&c); *out = c; return e;
}
static void stream_component_close(VideoState *is, int k);
/* what a film needs, in MB: measured with 1920x1088 on the console and scaled. fixed: the decoder without pictures, sound, small things; one: a picture; job: for each picture in work; ahead_: packets. RESERVE stays free */
/* gpu: 0 a decoder on the CPU, 1 H.264, 2 VC-1 and WMV3 on the GPU */
struct Plan { int gpu, have, work, queue, least, later, lists; }; enum { RESERVE = 20 };
static int plan(struct Plan *m, const AVCodecParameters *p, int gpu)
{
    JxVc1Info v; if (gpu && jx_film_vc1 && jx_vc1_check(p, &v)) {              /* the numbers are the library's. An interlaced film shows itself only later and goes on on the CPU: its pictures (change) must have room beside the others */
        const int q = av_clip((int)ceil(fps * .45) + 1, 8, 16); memset(m, 0, sizeof *m); m->gpu = 2; m->have = jx_free_mb(); ahead_ = m->have < 260 ? 10 : 24; m->least = FFMIN(q, 5);
        for (m->work = 5; ; m->work--) { const int n = m->work + 7 /* 4 of the library, 2 of open_codec, 1 */; const double left = m->have - RESERVE - ahead_ - 15 - v.fixed - v.job * m->work - v.change * (m->work + 3); m->queue = FFMIN3((int)(left / v.picture) - n, v.most - n, q); if (m->queue >= FFMIN(q, 8) || m->work == 3) break; }
        m->later = ahead_ + 6 + RESERVE / 2 + (int)(12 + 1.5 * m->work + v.change * (m->work + 3)); av_log(NULL, AV_LOG_ERROR /* or it is not written */, "memory: %d MB free, VC-1 on the GPU, %d pictures ahead, %d in work, %d MB of packets\n", m->have, m->queue, m->work, ahead_); return m->queue < m->least ? AVERROR(ENOMEM) : 0; }
    const double size = FFMAX(p->width * (double)p->height / 2088960, .1); double one = 3.36 * size, fixed = 36, job = 0; int others = 15, most = 40, q = (int)ceil(fps * .45) + 1; JxhInfo i; memset(m, 0, sizeof *m); m->gpu = p->codec_id == AV_CODEC_ID_H264; m->have = jx_free_mb();
    /* pictures decoded ahead: 0.45 s, for the slowest places of films (0.35 s were measured), as far as the memory reaches. The other pictures: references, those in work, the shown ones */
    if (m->gpu) { if (jxh_check(p, &i)) { m->work = m->queue = m->least = 4; return 0; } /* the decoder says why it refuses */ mbw = i.mb_w; mbh = i.mb_h; if (i.fields) one *= 2; if (i.depth > 8) one *= 2; fixed = 40 + (i.fields || i.depth > 8 ? 60 : 46) * size; job = 2.5 + 4.5 * size; others = i.refs + i.reorder + 4; most = i.fields ? JXH_FIELD_SLOTS : 32; q = FFMIN(av_clip(q, 8, FILM_MOST), FFMAX(most - i.keep - 3, 3)); } else q = av_clip(q, 8, 16);
    if (m->gpu && i.soft) {      /* on the CPU, by whole pictures at the same time: each in work needs one more. A queue does not help a decoder that is always late */
        m->gpu = 0; mbw = mbh = 0; ahead_ = m->have < 260 ? 10 : 24; one = 4.4 * size; q = 6; m->least = 3; for (m->work = 6; ; m->work--) { m->queue = FFMIN3((int)((m->have - RESERVE - ahead_ - 40 - 2 * size * m->work) / one) - i.refs - i.reorder - 4 - m->work, 36 - i.refs - i.reorder - m->work, q); if (m->queue >= 3 || m->work == 2) break; }
        film_soft = m->work; film_skips_ok = 1; av_log(NULL, AV_LOG_ERROR /* or it is not written */, "memory: %d MB free, large H.264 on the CPU, %d pictures ahead, %d in work, %d MB of packets\n", m->have, m->queue, m->work, ahead_); return m->queue < m->least ? AVERROR(ENOMEM) : 0; }
    ahead_ = m->have < (m->gpu ? 260 : 200) ? 10 : 24; m->least = FFMIN(q, m->gpu ? 5 : 4);
    for (m->work = !m->gpu ? 0 : m->have >= 400 ? 16 : m->have >= 330 ? 12 : 8; ; m->work -= 4) { const double pictures = (m->have - RESERVE - ahead_ - fixed - job * m->work) / one; m->queue = pictures >= FFMIN(most, others + q) ? q : (int)FFMAX(pictures, 0) - others; if (m->queue >= FFMIN(q, 8) || m->work <= 4) break; }
    m->lists = 4; if (m->gpu && (fps >= 31 || i.fields)) m->lists += av_clip((int)((m->have - RESERVE - ahead_ - fixed - job * m->work - one * FFMIN(most, others + m->queue)) / (12 * size)), 0, 3);      /* a picture keeps its lists from the first row until the GPU is through, about 70 ms: with four of them not many more than 60 pictures a second can come */
    m->later = (int)(ahead_ + 6 + 3 * size * (1 + m->work) + RESERVE / 2); av_log(NULL, AV_LOG_ERROR /* or it is not written */, "memory: %d MB free, %d pictures ahead, %d in work, %d with lists, %d MB of packets\n", m->have, m->queue, m->work, m->lists, ahead_); return m->queue < m->least ? AVERROR(ENOMEM) : 0;
}
/* the fonts in the film: at most 24 MB of them, 12 when memory is short; the others are given back at once */
static void fonts_of(AVFormatContext* ic)
{
    const int most = jx_free_mb() < 330 ? 12 << 20 : 24 << 20; int all = 0, gone_ = 0; for (unsigned i = 0; i < ic->nb_streams; i++) { AVCodecParameters* p = ic->streams[i]->codecpar; if (p->codec_type != AVMEDIA_TYPE_ATTACHMENT) continue; if (p->extradata_size <= most - all) all += p->extradata_size; else { gone_++; av_freep(&p->extradata); p->extradata_size = 0; } }
    if (all || gone_) av_log(NULL, AV_LOG_ERROR /* or it is not written */, "%d KB of files (fonts) lie in the film%s\n", all >> 10, gone_ ? ", some are too large and left out" : "");
}
static void letters_on(VideoState* is, AVFormatContext* ic, const AVCodecContext* c, const AVStream* s)      /* a text track: the header with its styles is there. When this fails: plain lines */
{
    struct SubsFont* f; struct SubsTrack t = { (const char*)c->subtitle_header, c->subtitle_header_size, c->codec_id != AV_CODEC_ID_ASS && c->codec_id != AV_CODEC_ID_SSA }; const AVDictionaryEntry* l = av_dict_get(s->metadata, "language", NULL, 0); AVRational r; if (!c->subtitle_header || !is->video_st) return;
    r = av_guess_sample_aspect_ratio(ic, is->video_st, NULL); t.language = l ? l->value : NULL; t.w = is->video_st->codecpar->width; t.h = is->video_st->codecpar->height; t.sar_n = r.num; t.sar_d = r.den; if ((f = av_calloc(ic->nb_streams, sizeof *f))) for (unsigned i = 0; i < ic->nb_streams; i++) { const AVCodecParameters* p = ic->streams[i]->codecpar; if (p->codec_type == AVMEDIA_TYPE_ATTACHMENT && p->extradata_size > 0) { f[t.nfonts].name = "a font of the film"; f[t.nfonts].data = p->extradata; f[t.nfonts++].size = p->extradata_size; } }
    t.fonts = f; if (!jx_subs_open(&t)) av_log(NULL, AV_LOG_ERROR, "subtitles as plain lines\n"); av_free(f);
}
static int stream_component_open(VideoState *is, int k)
{
    AVFormatContext *ic = is->ic; AVCodecContext *c; const AVCodecParameters *p; int ret; if (k < 0 || k >= (int)ic->nb_streams) return -1; p = ic->streams[k]->codecpar;
    if (p->codec_type == AVMEDIA_TYPE_VIDEO) {
        /* pictures decoded ahead: 0.45 s, for the slowest places of films (0.35 s were measured), as far as the memory reaches. The other pictures: references, those in work, the shown ones */
        const AVRational r = av_guess_frame_rate(ic, ic->streams[k], NULL); fps = r.num > 0 && r.den > 0 ? av_q2d(r) : 25; film_skips_ok = p->codec_id == AV_CODEC_ID_MPEG1VIDEO || p->codec_id == AV_CODEC_ID_MPEG2VIDEO || p->codec_id == AV_CODEC_ID_WMV1 || p->codec_id == AV_CODEC_ID_WMV2;
        struct Plan m; int gpu = 1; again: ret = plan(&m, p, gpu); vc1_way(m.gpu == 2); for (c = NULL; ret >= 0; ) {
            if (m.gpu == 1) jxh_memories(m.lists); ret = is->abort_request ? AVERROR_EXIT : open_codec(ic, k, m.queue + (m.gpu ? 2 : 5), m.work, &c); if (ret < 0 && ret != AVERROR(ENOMEM)) break; if (ret >= 0) { const int left = jx_free_mb(); if (!m.gpu || left >= m.later) break; av_log(NULL, AV_LOG_ERROR, "only %d MB are left and %d are still needed: once more with less\n", left, m.later); avcodec_free_context(&c); }      /* counted wrongly: the decoder is open and what comes later would not fit */
            ret = AVERROR(ENOMEM); if (m.queue > m.least) m.queue = FFMAX(m.queue - 4, m.least); else if (m.gpu == 2 && m.work > 3) m.work--, m.later -= 4; else if (m.gpu != 2 && m.work > 4) m.work -= 4, m.later -= 2; else break; ret = 0; }
        if (ret < 0 && m.gpu == 2 && !is->abort_request) { av_log(NULL, AV_LOG_ERROR, "VC-1 goes to the CPU: %s\n", av_err2str(ret)); gpu = 0; goto again; }
        if (ret >= 0) av_log(NULL, AV_LOG_ERROR, "the picture's decoder is open: %d MB free, %d before\n", jx_free_mb(), m.have);
        if (ret == AVERROR(ENOMEM)) snprintf(why, sizeof why, "not enough memory for this film: %d MB are free", m.have); if (ret < 0) return ret; queue_ = is->pictq.max_size = m.queue; film_starved = jx_os_short = 0;
    } else ret = open_codec(ic, k, 0, 0, &c);
    if (ret < 0) return ret; is->eof = 0; ic->streams[k]->discard = AVDISCARD_DEFAULT;
    switch (c->codec_type) {
    case AVMEDIA_TYPE_AUDIO: {
        AVChannelLayout to = c->ch_layout.nb_channels > 2 && speakers >= 6 ? (AVChannelLayout)AV_CHANNEL_LAYOUT_5POINT1_BACK : (AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO; const int rate = c->sample_rate > 48000 || c->sample_rate < 8000 ? 48000 : c->sample_rate, n = FFMAX(SDL_AUDIO_MIN_BUFFER_SIZE, 1 << av_log2(rate / SDL_AUDIO_MAX_CALLBACKS_PER_SEC));      /* half of ffplay's, four instead of two: the same reserve, but one late filling is not heard */
        is->audio_tgt.fmt = AV_SAMPLE_FMT_S16; is->audio_tgt.freq = rate; is->audio_tgt.ch_layout = to; is->audio_tgt.frame_size = 2 * to.nb_channels; is->audio_tgt.bytes_per_sec = rate * is->audio_tgt.frame_size;
        if ((ret = jx_audio_open(rate, to.nb_channels, n, sdl_audio_callback, is)) < 0) goto fail;
        is->audio_hw_buf_size = 2 * n * is->audio_tgt.frame_size;      /* the clock counts on two of these */ is->audio_src = is->audio_tgt; is->audio_buf_size = is->audio_buf_index = 0; is->audio_diff_avg_coef = exp(log(0.01) / AUDIO_DIFF_AVG_NB); is->audio_diff_avg_count = 0; is->audio_diff_threshold = (double)is->audio_hw_buf_size / is->audio_tgt.bytes_per_sec;
        is->audio_stream = k; is->audio_st = ic->streams[k]; if ((ret = decoder_init(&is->auddec, c, &is->audioq, is->continue_read_thread)) < 0) { jx_audio_close(); is->audio_stream = -1; is->audio_st = NULL; goto fail; } if (is->ic->iformat->flags & AVFMT_NOTIMESTAMPS) { is->auddec.start_pts = is->audio_st->start_time; is->auddec.start_pts_tb = is->audio_st->time_base; }
        if ((ret = decoder_start(&is->auddec, audio_thread, "audio_decoder", is)) >= 0 && (ret = jx_audio_start()) < 0) stream_component_close(is, k); return ret; }
    case AVMEDIA_TYPE_VIDEO: is->video_stream = k; is->video_st = ic->streams[k]; if ((ret = decoder_init(&is->viddec, c, &is->videoq, is->continue_read_thread)) < 0) { is->video_stream = -1; is->video_st = NULL; goto fail; } return decoder_start(&is->viddec, video_thread, "video_decoder", is);
    case AVMEDIA_TYPE_SUBTITLE: is->subtitle_stream = k; is->subtitle_st = ic->streams[k]; if ((ret = decoder_init(&is->subdec, c, &is->subtitleq, is->continue_read_thread)) < 0) { is->subtitle_stream = -1; is->subtitle_st = NULL; goto fail; } letters_on(is, ic, c, is->subtitle_st); return decoder_start(&is->subdec, subtitle_thread, "subtitle_decoder", is);
    default: ret = -1;
    }
fail: avcodec_free_context(&c); return ret;
}
static double endAt[5]; static void ends(int i) { endAt[i] = jff_now(); }     /* when each part of closing was over: told when it was slow */
static void stream_component_close(VideoState *is, int k)
{
    AVFormatContext *ic = is->ic; if (!ic || k < 0 || k >= (int)ic->nb_streams) return;
    switch (ic->streams[k]->codecpar->codec_type) {
    case AVMEDIA_TYPE_AUDIO: decoder_abort(&is->auddec, &is->sampq); jx_audio_close(); decoder_destroy(&is->auddec); swr_free(&is->swr_ctx); av_freep(&is->audio_buf1); is->audio_buf1_size = 0; is->audio_buf = NULL; is->audio_st = NULL; is->audio_stream = -1; break;
    case AVMEDIA_TYPE_VIDEO: ends(1); decoder_abort(&is->viddec, &is->pictq); ends(2); decoder_destroy(&is->viddec); ends(3); is->video_st = NULL; is->video_stream = -1; break;
    case AVMEDIA_TYPE_SUBTITLE: decoder_abort(&is->subdec, &is->subpq); jx_subs_close(); decoder_destroy(&is->subdec); is->subtitle_st = NULL; is->subtitle_stream = -1; break;
    default: break;
    }
    ic->streams[k]->discard = AVDISCARD_ALL;
}
/* ---- the tracks for the user: every one of the file. The list belongs to the display thread's calls: FFmpeg's own can move when a stream shows itself later (subtitles of a DVD) */
enum { TRACKS = 1000 /* FFmpeg opens no more in one file (max_streams) */ }; static AVStream* track_[TRACKS]; static volatile int tracks_, asked[2] = { -1, -1 }; static volatile char lost[TRACKS];      /* asked: the stream that runs or was chosen, sound and subtitles. lost: it could not be opened */
static int kind_of(const AVStream* t) { return t->codecpar->codec_type == AVMEDIA_TYPE_AUDIO ? 0 : t->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE ? 1 : -1; }
static unsigned letter(const char** s)                                      /* the next one as Latin-1; '?' = it has none there */
{
    unsigned c = (uint8_t)*(*s)++; if (c >= 0xC0) { int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= 0x3F >> more; while (more-- && (**s & 0xC0) == 0x80) c = c << 6 | (*(*s)++ & 0x3F); if (c == 0x2018 || c == 0x2019) c = '\''; else if (c == 0x201C || c == 0x201D) c = '"'; else if (c == 0x2013 || c == 0x2014) c = '-'; else if (c > 255) c = '?'; } return c;
}
static void utf8(char* to, int cap, const char* s)                           /* cut at a whole letter. What is not UTF-8 (old .avi) is taken as Latin-1 */
{
    int n = 0; while (s && *s) { const uint8_t c = *s; int k = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0; for (int i = 1; i < k; i++) if ((s[i] & 0xC0) != 0x80) { k = 0; break; } if (n + (k ? k : 2) >= cap) break; if (!k) { to[n++] = (char)(0xC0 | c >> 6); to[n++] = (char)(0x80 | (c & 0x3F)); s++; } else if (c < 32) s++; else while (k--) to[n++] = *s++; } to[n] = 0;
}
static double stillAt; static int stillWas;                                    /* for standing() */
static void latin(char* to, int cap, const char* s) { int n = 0; while (s && *s && n < cap - 1) { const unsigned c = letter(&s); if (c >= 32) to[n++] = (char)c; } to[n] = 0; }
static void format_of(const AVCodecParameters* p, char* to, int cap)
{
    static const struct { int id; const char* name; } known[] = { { AV_CODEC_ID_AC3, "AC-3" }, { AV_CODEC_ID_EAC3, "E-AC-3" }, { AV_CODEC_ID_TRUEHD, "TrueHD" }, { AV_CODEC_ID_MLP, "MLP" }, { AV_CODEC_ID_AAC, "AAC" }, { AV_CODEC_ID_AAC_LATM, "AAC" }, { AV_CODEC_ID_MP3, "MP3" }, { AV_CODEC_ID_MP2, "MP2" }, { AV_CODEC_ID_OPUS, "Opus" }, { AV_CODEC_ID_VORBIS, "Vorbis" }, { AV_CODEC_ID_WMAV1, "WMA" }, { AV_CODEC_ID_WMAV2, "WMA" }, { AV_CODEC_ID_WMAPRO, "WMA Pro" }, { AV_CODEC_ID_WMALOSSLESS, "WMA Lossless" }, { AV_CODEC_ID_AC4, "AC-4" },
        { AV_CODEC_ID_SUBRIP, "SRT" }, { AV_CODEC_ID_TEXT, "Text" }, { AV_CODEC_ID_MOV_TEXT, "Text" }, { AV_CODEC_ID_ASS, "ASS" }, { AV_CODEC_ID_SSA, "SSA" }, { AV_CODEC_ID_HDMV_PGS_SUBTITLE, "PGS" }, { AV_CODEC_ID_DVD_SUBTITLE, "DVD" }, { AV_CODEC_ID_DVB_SUBTITLE, "DVB" }, { AV_CODEC_ID_DVB_TELETEXT, "Teletext" }, { AV_CODEC_ID_WEBVTT, "WebVTT" } };
    const char *n = NULL, *f = avcodec_profile_name(p->codec_id, p->profile); if (p->codec_id == AV_CODEC_ID_DTS) n = f ? f : "DTS"; else if (p->codec_id == AV_CODEC_ID_AAC && f && strstr(f, "HE-AAC")) n = f; for (int i = 0; !n && i < FF_ARRAY_ELEMS(known); i++) if (known[i].id == (int)p->codec_id) n = known[i].name;
    if (n) { av_strlcpy(to, n, cap); return; } n = avcodec_get_name(p->codec_id); if (!strncmp(n, "pcm_", 4)) n = "PCM"; av_strlcpy(to, n, cap); for (; *to; to++) *to = av_toupper(*to);
}
static int playable(int k) { const AVCodecParameters* p; if (k < 0 || k >= tracks_ || lost[k]) return 0; p = track_[k]->codecpar; return (kind_of(track_[k]) || (p->ch_layout.nb_channels > 0 && p->sample_rate > 0)) && avcodec_find_decoder(p->codec_id) != NULL; }
static void list_tracks(AVFormatContext* ic)                                /* reader thread */
{
    for (int k = tracks_; k < (int)ic->nb_streams && k < TRACKS; k++) {
        AVStream* t = ic->streams[k]; const int kind = kind_of(t); track_[k] = t; tracks_ = k + 1; if (kind < 0) continue; { char f[64], n[64]; const AVDictionaryEntry *l = av_dict_get(t->metadata, "language", NULL, 0), *m = av_dict_get(t->metadata, "title", NULL, 0); format_of(t->codecpar, f, sizeof f); latin(n, sizeof n, m ? m->value : ""); av_log(NULL, AV_LOG_ERROR /* or it is not written */, "%s track: %s, %s%s%s, %d ch, %d Hz%s%s%s\n", kind ? "subtitle" : "sound", f, l ? l->value : "no language", n[0] ? ", " : "", n, t->codecpar->ch_layout.nb_channels, t->codecpar->sample_rate, t->disposition & AV_DISPOSITION_DEFAULT ? ", default" : "", t->disposition & AV_DISPOSITION_FORCED ? ", forced" : "", playable(k) ? "" : ", CANNOT BE PLAYED"); } }
}
/* opens the track the user chose, or the one the film begins with; when that fails, the one from before again */
static void track_on(VideoState* is, int kind, int k, int old)
{
    char f[64]; const int e = stream_component_open(is, k); if (k < 0 || k >= tracks_) return; format_of(track_[k]->codecpar, f, sizeof f); av_log(NULL, AV_LOG_ERROR, "%s track %d (%s) %s%s\n", kind ? "subtitle" : "sound", k, f, e < 0 ? "cannot be played: " : "runs", e < 0 ? av_err2str(e) : ""); if (e >= 0) return;
    lost[k] = 1; if (old < 0 || old == k || stream_component_open(is, old) < 0) old = -1; if (asked[kind] == k) asked[kind] = old;
}
/* The program may know better which track the film begins with (what the user chose last time). k: ours, a stream or -1 */
int (*jx_film_choose)(int kind, int n, int standard); static int track_of(VideoState* is, int kind, int n);
static int begin_with(VideoState* is, int kind, int k)
{
    const int n = track_of(is, kind, -1); int ours = -1, m; if (!jx_film_choose || !n) return k; for (int i = 0; i < n; i++) if (track_of(is, kind, i) == k) ours = i; m = jx_film_choose(kind, n, ours); if (m == ours) return k; if (m == -1 && kind) return -1; m = m >= 0 && m < n ? track_of(is, kind, m) : -1; return playable(m) ? m : k;
}
/* ---- reading */
static int get(void* p, uint8_t* to, int n) { (void)p; { const int k = in.at >= in.size ? 0 : jx_file_read(in.file, in.at, to, n); if (k > 0) in.at += k; return k > 0 ? k : k == 0 ? AVERROR_EOF : AVERROR(EIO); } }
static int64_t move(void* p, int64_t to, int how) { (void)p; if (how & AVSEEK_SIZE) return in.size; how &= ~AVSEEK_FORCE; if (how == SEEK_CUR) to += in.at; else if (how == SEEK_END) to += in.size; return to < 0 ? AVERROR(EINVAL) : (in.at = to); }
static double start_of(const VideoState* is) { return is->ic && is->ic->start_time != AV_NOPTS_VALUE ? is->ic->start_time / (double)AV_TIME_BASE : 0; }
static int subtitles_of(AVFormatContext* ic, int a, int v)
{
    int k = -1; if (subsMode == 2) return av_find_best_stream(ic, AVMEDIA_TYPE_SUBTITLE, -1, a >= 0 ? a : v, NULL, 0); if (subsMode == 1) for (unsigned i = 0; i < ic->nb_streams; i++) if (ic->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && avcodec_find_decoder(ic->streams[i]->codecpar->codec_id)) { if (ic->streams[i]->disposition & AV_DISPOSITION_FORCED) return i; if (k < 0 && ic->streams[i]->disposition & AV_DISPOSITION_DEFAULT) k = i; } return k;
}
/* after going back in the file for another sound track: packets of the other streams that were read before are left out. By place in the file, and by time where the place says nothing */
static int64_t putPos[3], putDts[3]; static int again; static void put_reset(void) { for (int i = 0; i < 3; i++) putPos[i] = -1, putDts[i] = AV_NOPTS_VALUE; again = 0; }
static int had(int i, const AVPacket *p)
{
    if (again & 1 << i) { if (p->pos >= 0 && putPos[i] >= 0 && p->pos != putPos[i]) { if (p->pos < putPos[i]) return 1; } else if (p->dts != AV_NOPTS_VALUE && putDts[i] != AV_NOPTS_VALUE && p->dts <= putDts[i]) return 1; again &= ~(1 << i); } putPos[i] = p->pos; putDts[i] = p->dts; return 0;
}
#include "film_pieces.c"
static int read_thread(void *arg)
{
    VideoState *is = arg; AVFormatContext *ic = NULL; AVPacket *pkt = av_packet_alloc(); SDL_mutex *wait = SDL_CreateMutex(); uint8_t* b = av_malloc(262144); AVIOContext* io = NULL; int ret = AVERROR(ENOMEM), a, v, s, keys = 0, tried = 0; const char* step = "memory";
    if (!pkt || !wait || !b) goto fail;
    step = "container"; if (!(io = avio_alloc_context(b, 262144, 0, NULL, get, NULL, move)) || !(ic = avformat_alloc_context())) goto fail; ic->pb = io; ic->interrupt_callback.callback = decode_interrupt_cb; ic->interrupt_callback.opaque = is;
    if ((ret = avformat_open_input(&ic, is->filename, NULL, NULL)) < 0) goto fail; is->ic = ic; step = "streams"; if ((ret = avformat_find_stream_info(ic, NULL)) < 0) goto fail; if (ic->pb) ic->pb->eof_reached = 0;
    fonts_of(ic); is->max_frame_duration = (ic->iformat->flags & AVFMT_TS_DISCONT) ? 10.0 : 3600.0; for (unsigned i = 0; i < ic->nb_streams; i++) ic->streams[i]->discard = AVDISCARD_ALL;
    v = av_find_best_stream(ic, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0); a = av_find_best_stream(ic, AVMEDIA_TYPE_AUDIO, -1, v, NULL, 0); s = subtitles_of(ic, a, v); is->show_mode = SHOW_MODE_VIDEO;
    step = "picture"; if (v < 0) { ret = v; goto fail; } if (ic->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC || !avcodec_find_decoder(ic->streams[v]->codecpar->codec_id)) { ret = AVERROR_DECODER_NOT_FOUND; goto fail; }      /* the console's own player takes these */
    scan_pieces(ic, v);
    if (goal > 0) { const int64_t to = (int64_t)((goal + start_of(is)) * AV_TIME_BASE); if (go_to(ic, to, to, 0) < 0) goal = -1; else until = soundFrom = to / (double)AV_TIME_BASE; }      /* before anything is decoded: go on where the film was left */
    if ((ret = stream_component_open(is, v)) < 0) { const char* t = av_xenon_trouble(device); if (why[0]) step = NULL; else if (t) { av_strlcpy(why, t, sizeof why); step = NULL; } goto fail; }      /* the picture first: a film that is refused makes no sound */
    list_tracks(ic); asked[0] = a; asked[1] = s; a = asked[0] = begin_with(is, 0, a); s = asked[1] = begin_with(is, 1, s); if (a >= 0) track_on(is, 0, a, -1); if (s >= 0) track_on(is, 1, s, -1);
    put_reset(); for (;;) { breathe(&busySince);
        if (is->abort_request) break; if (is->paused != is->last_paused) { is->last_paused = is->paused; if (is->paused) is->read_pause_return = av_read_pause(ic); else av_read_play(ic); }
        if (wantSound != -2) { const int k = wantSound; wantSound = -2; if (k != is->audio_stream) { const int old = is->audio_stream; putPos[1] = -1; putDts[1] = AV_NOPTS_VALUE; film_changed = is->audio_stream >= 0 && k >= 0 ? av_gettime_relative() / 1e6 : 0; if (is->audio_stream >= 0) stream_component_close(is, is->audio_stream); const double at = goal >= 0 ? goal : last; const int whole = map.on || goal >= 0 || !film_started || (is->video_stream >= 0 && putPos[0] < 0 && putDts[0] == AV_NOPTS_VALUE);
                if (scan || is->seek_req) { track_on(is, 0, k, old); }      /* the jump that comes brings the sound along */
                else { const int64_t to = (int64_t)((at + start_of(is)) * AV_TIME_BASE); if (!whole && go_to(ic, to, to, 0) >= 0) { joining = 1; soundFrom = to / (double)AV_TIME_BASE; again = 1 | 4; track_on(is, 0, k, old); } else { track_on(is, 0, k, old); is->seek_pos = to; is->seek_rel = 0; is->seek_req = 1; } } } }
        if (film_gap) { av_log(NULL, AV_LOG_ERROR /* or it is not written */, "another sound track: %d ms of silence\n", (int)(film_gap * 1000)); film_gap = 0; }
        if (wantText != -2) { const int k = wantText; wantText = -2; if (is->subtitle_stream >= 0) stream_component_close(is, is->subtitle_stream); putPos[2] = -1; putDts[2] = AV_NOPTS_VALUE; again &= ~4;
            if (k >= 0) track_on(is, 1, k, -1); if (k >= 0 && is->subtitle_stream == k && film_started && !map.on && !scan && !is->seek_req && goal < 0 && (putPos[0] >= 0 || putDts[0] != AV_NOPTS_VALUE)) {      /* a little back in the file: the subtitle that belongs on the screen now was passed over. At most 8 s and 8 MB, or the queues run dry */
                const double back = ic->bit_rate > 0 ? FFMIN(8, 8.0 * 8388608 / ic->bit_rate) : 3; const int64_t to = (int64_t)((FFMAX(last - back, 0) + start_of(is)) * AV_TIME_BASE); if (go_to(ic, to, to, 0) >= 0) again |= 1 | (is->audio_stream >= 0 ? 2 : 0); } }
        if (is->seek_req) {
            const int64_t to = is->seek_pos;
            const int64_t one = scan != 0; ret = go_to(ic, to, to, is->seek_flags); if (ret < 0) ret = go_to(ic, to, INT64_MAX, 0);
            if (ret >= 0) { keys = one; put_reset(); joining = 0; if (is->audio_stream >= 0) packet_queue_flush(&is->audioq); if (is->subtitle_stream >= 0) packet_queue_flush(&is->subtitleq); if (is->video_stream >= 0) packet_queue_flush(&is->videoq); until = soundFrom = one ? -1e9 : to / (double)AV_TIME_BASE; film_waits = 0; film_to = -1e9; film_started = 0; /* in this order: nothing from before the jump may meet the new place */ set_clock(&is->extclk, NAN, 0); /* the clock of films without sound: it stands until the first picture sets it, or loading would count as being late */ } else goal = -1;
            SDL_LockMutex(door); is->seek_req = 0; is->eof = 0; if (is->paused) step_to_next_frame(is); SDL_UnlockMutex(door);
        }
        if (keys == 2 || (!(again & 1) && (is->audioq.size + is->videoq.size + is->subtitleq.size > MAX_QUEUE_SIZE || (stream_has_enough_packets(is->audio_st, is->audio_stream, &is->audioq) && stream_has_enough_packets(is->video_st, is->video_stream, &is->videoq) && stream_has_enough_packets(is->subtitle_st, is->subtitle_stream, &is->subtitleq))))) { SDL_LockMutex(wait); SDL_CondWaitTimeout(is->continue_read_thread, wait, 10); SDL_UnlockMutex(wait); continue; }
        if ((ret = av_read_frame(ic, pkt)) < 0) {
            if ((ret == AVERROR_EOF || avio_feof(ic->pb)) && !is->eof) { if (is->video_stream >= 0) packet_queue_put_nullpacket(&is->videoq, pkt, is->video_stream); if (is->audio_stream >= 0) packet_queue_put_nullpacket(&is->audioq, pkt, is->audio_stream); if (is->subtitle_stream >= 0) packet_queue_put_nullpacket(&is->subtitleq, pkt, is->subtitle_stream); is->eof = 1; }
            if (ic->pb && ic->pb->error) { step = "reading"; ret = ic->pb->error; goto fail; } SDL_LockMutex(wait); SDL_CondWaitTimeout(is->continue_read_thread, wait, 10); SDL_UnlockMutex(wait); continue;
        }
        is->eof = 0; if ((int)ic->nb_streams > tracks_ && tracks_ < TRACKS) { const int n = tracks_; list_tracks(ic); for (int i = n; i < tracks_; i++) ic->streams[i]->discard = AVDISCARD_ALL; } one_line(ic, pkt, pkt->stream_index == is->video_stream ? 0 : pkt->stream_index == is->audio_stream ? 1 : 2); if (line.key && pkt->stream_index == is->video_stream) { if (pkt->flags & AV_PKT_FLAG_KEY) line.key = 0; else { line.key--; av_packet_unref(pkt); continue; } }
        if (keys) {                                             /* fast forward and back: one key picture and nothing else, so that it comes out at once */
            if (pkt->stream_index == is->video_stream && (pkt->flags & AV_PKT_FLAG_KEY || ++tried > 100)) { packet_queue_put(&is->videoq, pkt); packet_queue_put_nullpacket(&is->videoq, pkt, is->video_stream); keys = 2; tried = 0; } else av_packet_unref(pkt); continue;
        }
        if (pkt->stream_index == is->audio_stream && !had(1, pkt)) packet_queue_put(&is->audioq, pkt); else if (pkt->stream_index == is->video_stream && !had(0, pkt)) packet_queue_put(&is->videoq, pkt); else if (pkt->stream_index == is->subtitle_stream && !had(2, pkt)) packet_queue_put(&is->subtitleq, pkt); else av_packet_unref(pkt);
    }
    ret = 0;
fail:
    if (ret < 0) fail(FILM_REFUSED, step, ret); while (!is->abort_request) jff_sleep(10000);      /* the file stays open until the streams are closed */
    if (is->audio_stream >= 0) stream_component_close(is, is->audio_stream); if (is->video_stream >= 0) stream_component_close(is, is->video_stream); if (is->subtitle_stream >= 0) stream_component_close(is, is->subtitle_stream);
    ends(4); is->ic = NULL; avformat_close_input(&ic); if (io) { av_freep(&io->buffer); avio_context_free(&io); } else av_free(b); av_packet_free(&pkt); if (wait) SDL_DestroyMutex(wait); gone = 1; return 0;
}
/* ---- called by engine.cpp, all on the display thread */
static void let_go(void)                                                    /* no thread runs any more */
{
    VideoState* is = film; if (is) { if (is->videoq.mutex) packet_queue_destroy(&is->videoq); if (is->audioq.mutex) packet_queue_destroy(&is->audioq); if (is->subtitleq.mutex) packet_queue_destroy(&is->subtitleq); if (is->pictq.mutex) frame_queue_destroy(&is->pictq); if (is->sampq.mutex) frame_queue_destroy(&is->sampq); if (is->subpq.mutex) frame_queue_destroy(&is->subpq); if (is->continue_read_thread) SDL_DestroyCond(is->continue_read_thread); av_free(is->filename); av_freep(&film); }
    for (int i = 0; i < 4; i++) av_frame_free(&held[i]); if (door) SDL_DestroyMutex(door); door = NULL;
}
static uint8_t* area; static int areaSize; static int64_t seen;
int jx_film_open(void* d3d, void* file, long long size, const char* name, double from, int channels, int subtitles, double refresh)
{
    VideoState* is; if (film || hung) return 0; is = film = av_mallocz(sizeof *is); if (!is) return 0; is->last_video_stream = is->video_stream = is->last_audio_stream = is->audio_stream = is->last_subtitle_stream = is->subtitle_stream = -1;
    in.file = file; in.size = size; in.at = 0; goal = from > 0 ? from : -1; last = FFMAX(from, 0); speakers = channels; subsMode = subtitles; refresh_ = late = refresh; scan = 0; scanEnd = wantPause = gone = state_ = 0; wantSound = wantText = -2; why[0] = 0; fps = 0; queue_ = 8; turn = shown = 0; seen = -1; faulted = 0; until = soundFrom = -1e9;
    film_starved = jx_os_short = 0; mbw = mbh = 0; stillAt = jff_now() / 1000; stillWas = 0; tracks_ = 0; memset(lost, 0, sizeof lost); asked[0] = asked[1] = -1; film_silent = film_decoded = film_skipping = film_skips_ok = film_inRow = film_started = film_soft = film_keys = 0; film_to = film_keyAt = -1e9; film_waits = 0; film_worst = 0; film_changed = film_gap = 0; device = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_XENON); if (device) { ((AVXenonDeviceContext*)((AVHWDeviceContext*)device->data)->hwctx)->d3d = d3d; if (av_hwdevice_ctx_init(device) < 0) av_buffer_unref(&device); }
    door = SDL_CreateMutex(); { int ok = device && door; for (int i = 0; i < 4; i++) ok &= (held[i] = av_frame_alloc()) != NULL; is->filename = av_strdup(name);
    film_way = film_sentWay = -1; film_kind = 0; if (!ok || !is->filename || packet_queue_init(&is->videoq) < 0 || packet_queue_init(&is->audioq) < 0 || packet_queue_init(&is->subtitleq) < 0 || frame_queue_init(&is->pictq, &is->videoq, VIDEO_PICTURE_QUEUE_SIZE, 1) < 0 || frame_queue_init(&is->subpq, &is->subtitleq, SUBPICTURE_QUEUE_SIZE, 0) < 0 || frame_queue_init(&is->sampq, &is->audioq, SAMPLE_QUEUE_SIZE, 1) < 0 || !(is->continue_read_thread = SDL_CreateCond())) goto none; }
    init_clock(&is->vidclk, &is->videoq.serial); init_clock(&is->audclk, &is->audioq.serial); init_clock(&is->extclk, &is->extclk.serial); is->audio_clock_serial = -1; is->audio_volume = SDL_MIX_MAXVOLUME; is->av_sync_type = av_sync_type; if ((is->read_tid = SDL_CreateThread(read_thread, "read_thread", is))) return 1;
none: let_go(); av_buffer_unref(&device); return 0;
}
int jx_film_close(void)
{
    if (hung) return 0; if (faulted) { const double t = jff_now(); jx_subs_stop(); jxh_quit(); if (film) film->abort_request = 1; while (jx_th_alive()) { if (jff_now() - t > 4000) { hung = 1; return 0; } jff_sleep(5000); } film = NULL; if (in.file) jx_file_close(in.file); in.file = NULL; return 2; }      /* a fault: nothing of FFmpeg's is touched any more, only the threads must be gone */
    VideoState* is = film; int e; if (!is) return !hung; is->abort_request = 1; SDL_CondSignal(is->continue_read_thread); { const double t = jff_now(); double b; for (int i = 0; i < 5; i++) endAt[i] = t; while (!gone) { av_xenon_abort(device); jff_sleep(3000); if (faulted) return jx_film_close(); if (jff_now() - t > 10000) { hung = 1; return 0; } } b = jff_now(); if (b - t > 200) { av_log(NULL, AV_LOG_ERROR, "slow to close: until the picture's turn %d ms, its thread %d, its decoder %d, other tracks %d, file %d", (int)(endAt[1] - t), (int)(endAt[2] - endAt[1]), (int)(endAt[3] - endAt[2]), (int)(endAt[4] - endAt[3]), (int)(b - endAt[4])); } }      /* the decoder's threads may be waiting for this one, also if they begin to only now */
    SDL_WaitThread(is->read_tid, NULL); let_go(); av_freep(&area); areaSize = 0; e = av_xenon_pump(device, 2);      /* nothing of the film is left: this closes the decoder's memory on the GPU */
    if (e < 0) { hung = 1; return 0; } av_buffer_unref(&device); jx_file_close(in.file); in.file = NULL; return 1;
}
/* The last way out: packets wait, no picture does, and nothing has been decoded or shown for 8 s. The console's player goes on from here */
static void standing(VideoState* is, double now)
{
    const int k = film_decoded + shown; if (k != stillWas || !is->video_st || is->paused || is->eof || !is->videoq.nb_packets || frame_queue_nb_remaining(&is->pictq)) { stillWas = k; stillAt = now; return; }
    if (now - stillAt > 8 && !state_) { snprintf(why, sizeof why, "the picture's decoder stands still"); fail(FILM_REFUSED, NULL, 0); }
}
static void jump(VideoState* is, double to, double by) { goal = to; jumpAt = jff_now() / 1000; stream_seek(is, (int64_t)((to + start_of(is)) * AV_TIME_BASE), (int64_t)(by * AV_TIME_BASE), 0); }
static double length_of(const VideoState* is) { return is->ic && is->video_st && is->ic->duration > 0 ? is->ic->duration / (double)AV_TIME_BASE : 0; }
static double place(VideoState* is)                                         /* where the film is, from 0 */
{
    double t; if (scan) return last = scanTo; if (goal >= 0) return last = goal; if (!is->video_st) return last; t = get_master_clock(is); if (isnan(t)) t = get_clock(&is->vidclk); if (isnan(t)) return last; t -= start_of(is); return last = FFMAX(0, t);
}
static void old_subtitles(VideoState* is)                                   /* those that are over by the picture on the screen; after a jump not before its first picture */
{
    Frame *sp, *sp2; if (is->vidclk.serial != is->videoq.serial) return;
    if (is->subtitle_st) while (frame_queue_nb_remaining(&is->subpq) > 0) { sp = frame_queue_peek(&is->subpq); sp2 = frame_queue_nb_remaining(&is->subpq) > 1 ? frame_queue_peek_next(&is->subpq) : NULL; if (sp->serial != is->subtitleq.serial || is->vidclk.pts > sp->pts + (float)sp->sub.end_display_time / 1000 || (sp2 && is->vidclk.pts > sp2->pts + (float)sp2->sub.start_display_time / 1000)) frame_queue_next(&is->subpq); else break; }
}
static int ready(VideoState* is);
static void video_refresh(VideoState* is, double time)                      /* ffplay's, once per refresh of the screen; time: when this refresh began */
{
    if (!is->video_st) return;
    while (frame_queue_nb_remaining(&is->pictq) && frame_queue_peek(&is->pictq)->serial != is->videoq.serial) frame_queue_next(&is->pictq);
    if (!film_started && !is->paused && !is->step)                           /* at the start and after a jump sound and picture begin together, when there is some of both: else the sound runs away and the first pictures are too late */
    {
        const int most = FFMAX(is->pictq.max_size - 3, 2), enough = shown && fps < 31 ? FFMIN(6, most) : most; const int done = is->viddec.finished == is->videoq.serial; if (until > -1e9 && !done) { film_waits = 0; return; } /* the picture is not there yet: the sound must not begin alone */ if (!film_waits) film_waits = time; if (time - film_waits < 1.5 && !done && (frame_queue_nb_remaining(&is->pictq) < enough || (most > 4 && frame_queue_nb_remaining(&is->pictq) && frame_queue_peek(&is->pictq)->frame->format == AV_PIX_FMT_XENON && (ready(is) < 4 || (fps < 31 && jx_gpu_left()))) || (is->audio_st && frame_queue_nb_remaining(&is->sampq) < 6 && !sound_over(is)))) return;
    }
    if (!film_started && !is->paused) film_started = 1; if (goal >= 0 && !is->seek_req && is->viddec.finished == is->videoq.serial && !frame_queue_nb_remaining(&is->pictq)) goal = -1;      /* behind the last picture: no new one will come */
retry:
    if (frame_queue_nb_remaining(&is->pictq)) {
        double last_duration, duration, delay; Frame *lastvp = frame_queue_peek_last(&is->pictq), *vp = frame_queue_peek(&is->pictq); if (vp->serial != is->videoq.serial) { frame_queue_next(&is->pictq); goto retry; } if (vp->frame->format == AV_PIX_FMT_XENON) { const int n = av_xenon_state(vp->frame); if (n == AV_XENON_DROPPED) { frame_queue_next(&is->pictq); goto retry; } if (n == AV_XENON_WAIT) return; }
        if (lastvp->serial != vp->serial) is->frame_timer = time; if (is->paused) return;
        last_duration = vp_duration(is, lastvp, vp); delay = compute_target_delay(last_duration, is); if (time + refresh_ / 2 < is->frame_timer + delay) return;                /* the nearest refresh, not the next one */
        is->frame_timer += delay; if (delay > 0 && time - is->frame_timer > AV_SYNC_THRESHOLD_MAX) is->frame_timer = time;
        { const double n = delay / refresh_; if (n > .5 && fabs(n - rint(n)) < .02 * rint(n) && fabs(time - is->frame_timer) < refresh_ / 2) is->frame_timer = time; }   /* the film fits the screen: stay with it. What this loses against the sound, compute_target_delay corrects in one step */
        SDL_LockMutex(is->pictq.mutex); if (!isnan(vp->pts)) update_video_pts(is, vp->pts - late, vp->serial); SDL_UnlockMutex(is->pictq.mutex);
        if (frame_queue_nb_remaining(&is->pictq) > 1) { Frame *nextvp = frame_queue_peek_next(&is->pictq); duration = vp_duration(is, vp, nextvp); if (!is->step && framedrop && get_master_sync_type(is) != AV_SYNC_VIDEO_MASTER && time > is->frame_timer + duration + refresh_ / 2) { is->frame_drops_late++; frame_queue_next(&is->pictq); goto retry; } }
        frame_queue_next(&is->pictq); turn = (turn + 1) & 3; av_frame_unref(held[turn]); if (av_frame_ref(held[turn], frame_queue_peek_last(&is->pictq)->frame) >= 0) shown++; { const Frame* n = frame_queue_peek_last(&is->pictq); when[turn].pts = n->pts; when[turn].serial = n->serial; field = 0; } if (held[turn]->format == AV_PIX_FMT_XENON) av_frame_unref(held[(turn + 2) & 3]);      /* the GPU works in order: nothing is drawn over before it was shown */
        SDL_LockMutex(door); if (!is->seek_req) goal = -1; if (is->step && !is->paused) stream_toggle_pause(is); SDL_UnlockMutex(door);
    }
}
/* interlaced films: the pictures before and after the shown one when they belong to it: the same way through the film, the same shape, one picture away */
static int joins(const AVFrame* a, double pa, int sa, const AVFrame* f, double pts, int serial) { return a->buf[0] && sa == serial && a->format == f->format && a->width == f->width && a->height == f->height && a->linesize[0] == f->linesize[0] && a->data[1] - a->data[0] == f->data[1] - f->data[0] && pts - pa > 0 && pts - pa < .1; }
static const AVFrame* earlier(void) { const int k = (turn + 3) & 3; return joins(held[k], when[k].pts, when[k].serial, held[turn], when[turn].pts, when[turn].serial) ? held[k] : NULL; }
static const AVFrame* later(VideoState* is, double* pts) { const Frame* n; if (!frame_queue_nb_remaining(&is->pictq)) return NULL; n = frame_queue_peek(&is->pictq); *pts = n->pts; return joins(held[turn], when[turn].pts, when[turn].serial, n->frame, n->pts, n->serial) && (n->frame->format != AV_PIX_FMT_XENON || av_xenon_state(n->frame) == AV_XENON_READY) ? n->frame : NULL; }
static void fields(VideoState* is, double now)                              /* the second field comes at half of the picture's time. Paused and while going fast there is only one */
{
    double n = 0, d; if (!shown || field || is->paused || scan || !film_started || when[turn].serial != is->videoq.serial) return; d = later(is, &n) ? n - when[turn].pts : earlier() ? when[turn].pts - when[(turn + 3) & 3].pts : 1 / fps; if (now + refresh_ / 2 >= is->frame_timer + d / 2) field = 1;
}
static void jump(VideoState* is, double to, double by);
static void normal(VideoState* is) { const float was = scan; double to = scanTo; SDL_LockMutex(door); scan = 0; is->step = 0; is->muted = wantPause; if (is->paused != wantPause) stream_toggle_pause(is); SDL_UnlockMutex(door); if (was) { if (is->pictq.rindex_shown) { const Frame* f = frame_queue_peek_last(&is->pictq); const double k = f->pts - start_of(is); if (f->serial == is->videoq.serial && !isnan(k) && (was > 0 ? k >= scanFrom : k <= scanFrom)) to = k + .001; }      /* at the key picture that is on the screen: nothing has to be decoded unseen first */
        is->seek_req = 0; jump(is, to, 0); } }
static int ready(VideoState* is)                                            /* the next pictures that the GPU has done */
{
    FrameQueue* q = &is->pictq; int n, k; if (!is->video_st) return 0; n = frame_queue_nb_remaining(q); for (k = 0; k < n; k++) { const AVFrame* f = q->queue[(q->rindex + q->rindex_shown + k) % q->max_size].frame; if (f->format != AV_PIX_FMT_XENON || av_xenon_state(f) != AV_XENON_READY) break; } return k;
}
/* How many pictures (or fields) the GPU gets in this refresh. A 576 line MBAFF picture alone takes it 20 ms: one in every refresh, and every second screen comes late. So up to 30 pictures a second it gets the next one only
 * when it is through with the last, as long as four are ready; with less one in every refresh, below two two. Above 30 a second it has to do one in nearly every refresh anyway:
 * then one for each refresh of the screen that has gone by, so that a late screen does not cost a picture, and one more when few are ready or the GPU stands idle. What it has not finished yet counts, or the screen would come late once more */
static int portion(VideoState* is, double now)
{
    static double before; const int n = ready(is), left = jx_gpu_left(), by = av_clip((int)lrint((now - before) / refresh_), 1, 3); int k; before = now; if (!film_started) return n < 4 ? 2 : 1;
    if (fps >= 31) k = FFMIN(by + (n < 4 || (n < queue_ - 6 && !left)), 3 - left); else k = FFMIN(n < 2 ? 2 : n < 4 ? by : !left, 2 - left); return FFMAX(k, 0);
}
void jx_film_refresh(double now)
{
    VideoState* is = film; const char* t; int e; if (!is || faulted) return; { const double t0 = jff_now(); int k = portion(is, now), n; e = av_xenon_pump(device, FFMIN(k, 1)); while (e > 0 && --k > 0 && jff_now() - t0 < 4) { n = av_xenon_pump(device, 1); if (n <= 0) { if (n < 0) e = n; break; } e += n; } film_pump = FFMAX(film_pump, jff_now() - t0); }      /* one by one: a second one only while the first took little */
    if (e > 0) jx_gpu_given(e);      /* faulted: a lock may be held for ever, only closing is left */
    t = av_xenon_trouble(device); if (e < 0) { state_ = 0; fail(FILM_FAILED, t ? NULL : "graphics chip", e); if (t) av_strlcpy(why, t, sizeof why); return; }
    if (t && is->video_st && !state_) { av_strlcpy(why, t, sizeof why); fail(FILM_REFUSED, NULL, 0); } if ((film_starved || jx_os_short) && is->video_st && !state_) { snprintf(why, sizeof why, "the memory ran out: %d MB are free", jx_free_mb()); fail(FILM_REFUSED, NULL, 0); } standing(is, now); if (state_) return;      /* no film without pictures: the console's player goes on from here */
    if (scan && !is->seek_req && now - jumpAt > .12 && (goal < 0 || now - jumpAt > 3)) {      /* fast: one key picture after the other, without sound */
        const double was = scanTo, of = length_of(is); double to = scanFrom + scan * (now - scanAt); if (scan > 0 && to >= of - .5) scanEnd = 1; to = av_clipd(to, 0, FFMAX(0, of - .5)); if (fabs(to - was) >= .4) { scanTo = to; jump(is, to, to - was); }
    }
    video_refresh(is, now); fields(is, now); old_subtitles(is);
}
void jx_film_state(struct FilmState* s)
{
    VideoState* is = film; memset(s, 0, sizeof *s); if (!is) { s->state = FILM_REFUSED; return; } s->at = place(is); s->length = length_of(is); if (s->length > 0 && s->at > s->length) s->length = s->at; s->canSeek = s->length > 0; s->picture = shown; s->why = why; if (state_) { s->state = state_; return; }
    { static double since; const double now = jff_now(); const int out = shown && !is->paused && goal < 0 && is->eof && (!is->audio_st || (is->auddec.finished == is->audioq.serial && !frame_queue_nb_remaining(&is->sampq))) && is->video_st && is->viddec.finished == is->videoq.serial && !frame_queue_nb_remaining(&is->pictq); int over; if (!out) since = 0; else if (!since) since = now; over = scanEnd || (out && now - since > 120);      /* the last picture and what the sound still has in its buffers get their time */
      s->state = over ? FILM_ENDED : !shown ? FILM_OPENING : wantPause ? FILM_PAUSED : scan ? FILM_PLAYING : goal >= 0 || (!is->eof && !frame_queue_nb_remaining(&is->pictq)) ? FILM_BUFFERING : FILM_PLAYING; }
    if (!shown && is->video_st && is->eof && is->viddec.finished == is->videoq.serial && !frame_queue_nb_remaining(&is->pictq)) { fail(FILM_REFUSED, "no picture could be decoded", AVERROR_INVALIDDATA); s->state = state_; }
}
void jx_film_pause(int on) { VideoState* is = film; if (!is) return; wantPause = !!on; if (!scan) normal(is); }
int jx_film_seek(double to) { VideoState* is = film; double at; if (!is || length_of(is) <= 0 || state_) return 0; at = place(is); if (scan) normal(is); to = av_clipd(to, 0, length_of(is)); if (is->seek_req) { is->seek_pos = (int64_t)((to + start_of(is)) * AV_TIME_BASE); is->seek_rel = 0; goal = to; } else jump(is, to, to - at); return 1; }
int jx_film_speed(float rate)
{
    VideoState* is = film; double at; if (!is) return 0; if (rate == 1) { if (scan) normal(is); return 1; } if (fabsf(rate) < 2 || fabsf(rate) > 32) return 0; if (length_of(is) <= 0 || state_ || !shown) return 0; at = place(is);
    SDL_LockMutex(door); scan = rate; scanFrom = scanTo = at; scanAt = jumpAt = jff_now() / 1000; is->muted = 1; if (!is->paused) stream_toggle_pause(is); SDL_UnlockMutex(door); return 1;
}
static char words[1024]; static int sx, sy, sw, sh;
static void plain(char* to, int cap, const char* s)                         /* ASS event to plain lines in Latin-1 */
{
    int commas = 0, n = 0; while (*s && commas < 8) commas += *s++ == ',';
    while (*s && n < cap - 1) { unsigned c = letter(&s); if (c == '{') { while (*s && *s++ != '}') {} continue; } if (c == '\\' && (*s == 'N' || *s == 'n')) { s++; to[n++] = '\n'; continue; } if (c == '\\' && *s == 'h') { s++; c = ' '; } if (c != '\r') to[n++] = (char)c; } to[n] = 0;
}
static void subtitle(VideoState* is, struct FilmPicture* q, const Frame* vp)
{
    Frame* sp; if (!is->subtitle_st || !frame_queue_nb_remaining(&is->subpq)) return; sp = frame_queue_peek(&is->subpq); if (vp->pts < sp->pts + (float)sp->sub.start_display_time / 1000 || vp->pts > sp->pts + (float)sp->sub.end_display_time / 1000) return;
    if (seen != sp->pos) {
        seen = sp->pos; words[0] = 0; sw = 0;
        if (sp->sub.format) { for (unsigned i = 0; i < sp->sub.num_rects; i++) { const AVSubtitleRect* r = sp->sub.rects[i]; const int n = strlen(words); if (n && n < (int)sizeof words - 2) av_strlcat(words, "\n", sizeof words); if (r->ass) plain(words + strlen(words), sizeof words - strlen(words), r->ass); else if (r->text) av_strlcat(words, r->text, sizeof words); } }
        else { int x0 = INT_MAX, y0 = INT_MAX, x1 = 0, y1 = 0; for (unsigned i = 0; i < sp->sub.num_rects; i++) { const AVSubtitleRect* r = sp->sub.rects[i]; x0 = FFMIN(x0, r->x); y0 = FFMIN(y0, r->y); x1 = FFMAX(x1, r->x + r->w); y1 = FFMAX(y1, r->y + r->h); }
            if (x1 > x0 && y1 > y0 && x1 <= 1920 && y1 <= 1088 && x0 >= 0 && y0 >= 0) { const int n = (x1 - x0) * (y1 - y0) * 4; if (n > areaSize) { av_free(area); area = av_malloc(n); areaSize = area ? n : 0; } if (area) { memset(area, 0, n); sx = x0; sy = y0; sw = x1 - x0; sh = y1 - y0;
                for (unsigned i = 0; i < sp->sub.num_rects; i++) { const AVSubtitleRect* r = sp->sub.rects[i]; for (int y = 0; y < r->h; y++) { uint32_t* d = (uint32_t*)area + (r->y - y0 + y) * sw + r->x - x0; const uint8_t* s = r->data[0] + y * r->linesize[0]; for (int x = 0; x < r->w; x++) d[x] = ((const uint32_t*)r->data[1])[s[x]]; } } } } }
    }
    if (words[0]) q->text = words; else if (sw) { q->argb = area; q->sx = sx; q->sy = sy; q->sw = sw; q->sh = sh; q->sid = (int)seen; q->vw = sp->width ? sp->width : vp->width; q->vh = sp->height ? sp->height : vp->height; }
}
static void letters(VideoState* is, struct FilmPicture* q)                 /* text subtitles: tell which pictures come next, take what is finished for the one on the screen. After a jump the old ones are gone at once, though the old picture still stands */
{
    static char lines[1024]; static int from; double t[9]; int n = 0; const FrameQueue* p = &is->pictq; const int old = when[turn].serial != is->videoq.serial, left = frame_queue_nb_remaining(&is->pictq), mb = (is->videoq.size + is->audioq.size + is->subtitleq.size) >> 20, more = is->ic && is->ic->bit_rate > 0 ? (int)FFMIN(ahead_, is->ic->bit_rate / 3000000 + 2) : ahead_; const struct SubsImage* s;
    if (!old && !isnan(when[turn].pts)) t[n++] = when[turn].pts; for (int i = 0; i < left && n < 9; i++) { const Frame* f = &p->queue[(p->rindex + p->rindex_shown + i) % p->max_size]; if (f->serial == is->videoq.serial && !isnan(f->pts)) t[n++] = f->pts; }
    jx_subs_post(t, scan ? 0 : n, is->videoq.serial, is->subtitleq.serial, 20 + FFMAX(more - mb, 0)); s = jx_subs_now(scan || old); if (!s) return; if (s->n) { q->subs = s; return; }
    if (s->id != from) { const char* e = s->text; int k = 0; from = s->id; lines[0] = 0; for (; *e; e += strlen(e) + 1) { if (k && k < (int)sizeof lines - 1) lines[k++] = '\n', lines[k] = 0; plain(lines + k, sizeof lines - k, e); k += strlen(lines + k); } } if (lines[0]) q->text = lines;
}
static int planes(const AVFrame* f, struct FilmPicture* q, int i)            /* the GPU's textures of a finished picture */
{
    float l = 0, t = 0; const int n = av_xenon_state(f) == AV_XENON_READY && jxh_gpu() ? jxh_slot(f, &l, &t) : -1; if (n < 0) return 0; for (int c = 0; c < 2; c++) q->tex[i][c] = h264gpu_texture(jxh_gpu(), n, c); if (!i) q->left = (int)(l + f->crop_left), q->top = (int)(t + f->crop_top); return q->tex[i][0] && q->tex[i][1];
}
static void interlaced(VideoState* is, const AVFrame* f, struct FilmPicture* q)      /* the decoded picture says so, not the file */
{
    const AVFrame *a, *b; double n; if (!(f->flags & AV_FRAME_FLAG_INTERLACED) || q->w < 32 || q->h < 16 || q->h & 1 || (!q->gpu && q->ch & 1)) return;
    if (q->gpu) { if (!mbw || !planes(f, q, 0) || q->top & 1) return; q->mbw = mbw; q->mbh = mbh; } a = earlier(); b = later(is, &n); if (q->gpu) { if (a && !planes(a, q, 1)) q->tex[1][0] = NULL; if (b && !planes(b, q, 2)) q->tex[2][0] = NULL; } else { q->before = a ? a->data[0] : NULL; q->after = b ? b->data[0] : NULL; }
    q->field = field; q->miss = (f->flags & AV_FRAME_FLAG_TOP_FIELD_FIRST ? 1 : 0) ^ field; q->lace = 1;
}
int jx_film_picture(struct FilmPicture* q, int lace)                        /* 1 when there is one to show. lace: take interlaced pictures apart */
{
    VideoState* is = film; AVFrame* f; const AVPixFmtDescriptor* d; const Frame* vp; memset(q, 0, sizeof *q); if (!is || !shown || !(f = held[turn])->buf[0]) return 0; q->id = shown; q->w = f->width; q->h = f->height; q->sar_n = f->sample_aspect_ratio.num > 0 && f->sample_aspect_ratio.den > 0 ? f->sample_aspect_ratio.num : 1; q->sar_d = f->sample_aspect_ratio.num > 0 && f->sample_aspect_ratio.den > 0 ? f->sample_aspect_ratio.den : 1;
    if (f->format == AV_PIX_FMT_XENON) q->gpu = 1; else {
        d = av_pix_fmt_desc_get(f->format); if (!d || d->comp[0].depth != 8 || d->nb_components < 3 || f->data[1] <= f->data[0]) return 0; q->y = f->data[0]; q->step = f->linesize[0]; q->chroma = (int)(f->data[1] - f->data[0]) / f->linesize[0]; q->cw = AV_CEIL_RSHIFT(f->width, d->log2_chroma_w); q->ch = AV_CEIL_RSHIFT(f->height, d->log2_chroma_h);
    }
    q->matrix = f->colorspace == AVCOL_SPC_UNSPECIFIED ? (f->height > 576 ? 709 : 601) : f->colorspace == AVCOL_SPC_BT709 ? 709 : 601; q->full = f->color_range == AVCOL_RANGE_JPEG; if (lace) interlaced(is, f, q);
    if (!scan && is->pictq.rindex_shown) { vp = frame_queue_peek_last(&is->pictq); subtitle(is, q, vp); } letters(is, q); return 1;
}
void jx_film_draw(float x, float y, float w, float h) { if (film && shown && held[turn]->format == AV_PIX_FMT_XENON) av_xenon_draw(device, held[turn], x, y, w, h); }
void jx_film_figures(struct FilmFigures* s)
{
    VideoState* is = film; int n; long long bytes = 0; memset(s, 0, sizeof *s); if (!is || !is->video_st) return; { const AVCodecParameters* p = is->video_st->codecpar; const char* prof = avcodec_profile_name(p->codec_id, p->profile); const AVPixFmtDescriptor* d = av_pix_fmt_desc_get(p->format); snprintf(s->picture, sizeof s->picture, "%s%s%s, %d x %d%s", avcodec_get_name(p->codec_id), prof ? " " : "", prof ? prof : "", p->width, p->height, d && d->log2_chroma_h == 0 ? ", 4:2:2" : ""); }
    if (is->audio_st) { const AVCodecParameters* p = is->audio_st->codecpar; const AVCodec* c = is->auddec.avctx ? is->auddec.avctx->codec : NULL; snprintf(s->sound, sizeof s->sound, "%s, %d Hz, %d ch", c && c->long_name ? c->long_name : avcodec_get_name(p->codec_id), p->sample_rate, p->ch_layout.nb_channels); s->channels = is->audio_tgt.ch_layout.nb_channels; s->rate = is->audio_tgt.freq; s->av = get_clock(&is->audclk) - get_clock(&is->vidclk); if (isnan(s->av)) s->av = 0; }
    n = FFMIN(film_decoded, FILM_LOG); for (int i = 0; i < n; i++) { s->ms += film_ms[i] / n; bytes += film_bytes[i]; } s->fps = fps; s->worst = film_worst; s->mbit = n ? (int)(bytes * 8 * fps / n / 1000) : 0; s->decoded = film_decoded; s->early = is->frame_drops_early; s->late = is->frame_drops_late; s->ready = frame_queue_nb_remaining(&is->pictq); s->queue = queue_; s->bytes = is->videoq.size + is->audioq.size + is->subtitleq.size; s->ahead = is->videoq.duration * av_q2d(is->video_st->time_base); s->dry = film_silent + jx_audio_dry();
}
static int track_of(VideoState* is, int kind, int n) { int k = 0; if (is && is->video_st) for (int i = 0; i < tracks_; i++) if (kind_of(track_[i]) == !!kind && k++ == n) return i; return n < 0 ? k : -1; }
int jx_film_about(int kind, int n, struct FilmTrack* t)                     /* how many the file has; t: the one with the number n */
{
    const int k = n < 0 ? -1 : track_of(film, kind, n); if (t) memset(t, 0, sizeof *t); if (t && k >= 0) { const AVStream* s = track_[k]; const AVCodecParameters* p = s->codecpar; const AVCodecDescriptor* d = avcodec_descriptor_get(p->codec_id); const AVDictionaryEntry *l = av_dict_get(s->metadata, "language", NULL, 0), *m = av_dict_get(s->metadata, "title", NULL, 0);
        t->playable = playable(k); t->chosen = asked[!!kind] == k; t->standard = !!(s->disposition & AV_DISPOSITION_DEFAULT); t->forced = !!(s->disposition & AV_DISPOSITION_FORCED); t->picture = kind && d && d->props & AV_CODEC_PROP_BITMAP_SUB; if (!kind) t->channels = p->ch_layout.nb_channels, t->rate = p->sample_rate; latin(t->language, sizeof t->language, l ? l->value : ""); t->comment = !!(s->disposition & AV_DISPOSITION_COMMENT); t->impaired = !!(s->disposition & (AV_DISPOSITION_HEARING_IMPAIRED | AV_DISPOSITION_VISUAL_IMPAIRED)); utf8(t->title, sizeof t->title, m ? m->value : ""); format_of(p, t->format, sizeof t->format); }
    return track_of(film, kind, -1);
}
int jx_film_tracks(int kind, int n, char* name, int cap) { struct FilmTrack t; const int k = jx_film_about(kind, n, &t); if (name && cap > 0) { *name = 0; if (n >= 0 && n < k) snprintf(name, cap, "%s%s%s (%s)", t.language[0] ? t.language : "?", t.title[0] ? ", " : "", t.title, t.format); } return k; }
int jx_film_track(int kind, int n) { VideoState* is = film; const int k = n < 0 ? -1 : track_of(is, kind, n); if (!is || !is->video_st || (n >= 0 && !playable(k)) || (!kind && k < 0)) return 0; asked[!!kind] = k; if (kind) wantText = k; else wantSound = k; SDL_CondSignal(is->continue_read_thread); return 1; }
