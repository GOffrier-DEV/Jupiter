static int av_sync_type = AV_SYNC_AUDIO_MASTER, decoder_reorder_pts = -1, framedrop = -1;
static volatile int film_started; static double film_waits;                  /* sound and picture begin together, when some of both is ready */
static int film_inRow, film_skipping, film_skips_ok;                         /* late: pictures nobody refers to are not decoded, for the decoders on the CPU that can leave them out */
static int64_t audio_callback_time; static volatile double film_changed, film_gap; /* s: another sound track was chosen, and how long there was silence */ static int film_silent;                  /* times the sound had nothing to play */
static void mix(int16_t *to, const int16_t *from, int n, int volume) { while (n--) *to++ = (*from++ * volume) >> 7; }
#define FILM_LOG 64
static float film_ms[FILM_LOG], film_worst; static int film_bytes[FILM_LOG], film_decoded;      /* the last pictures: how long, how many bytes */
static int64_t film_last; static int film_way = -1;
/* H.264 too large for the graphics chip is far too slow on the CPU: film_soft, how many pictures are in work there. film_keys: from now on only key pictures, in step with the sound. film_keyAt: the last one that was sent, s */
static int film_soft, film_keys; static double film_keyAt;
static double soft_ms(void) { double t = 0; for (int i = 1; i <= 8; i++) t += film_ms[(film_decoded - i) & (FILM_LOG - 1)] / 8; return film_decoded < 14 ? 0 : t; }      /* per picture, at the speed they come out: sending waits for a free thread */
static double until = -1e9, fps;                                             /* until: where a jump goes to; what comes before it is decoded unseen */
static int timed_send(AVCodecContext *c, AVPacket *p)
{
    if (c->codec_type != AVMEDIA_TYPE_VIDEO || !p || !p->size) return avcodec_send_packet(c, p);
    if (film_soft) { if (p->flags & AV_PKT_FLAG_KEY) { if (p->pts != AV_NOPTS_VALUE) film_keyAt = p->pts * av_q2d(c->pkt_timebase); } else if (film_keys) return 0; }
    { const int n = p->size; int skip = film_skipping; if (until > -1e9) skip = p->pts != AV_NOPTS_VALUE && c->pkt_timebase.num > 0 && p->pts * av_q2d(c->pkt_timebase) < until - 3.5 / (fps > 0 ? fps : 25);      /* by the time of each packet: the decoder is up to 16 pictures ahead of what comes out */
      c->skip_frame = skip ? AVDISCARD_NONREF : AVDISCARD_DEFAULT; const double a = jff_now(); const int e = avcodec_send_packet(c, p); if (e != AVERROR(EAGAIN)) { const int i = film_decoded & (FILM_LOG - 1); film_ms[i] = (float)(jff_now() - a); film_bytes[i] = n; if (film_ms[i] > film_worst) film_worst = film_ms[i]; film_decoded++; } return e; }
}
#define avcodec_send_packet timed_send
/* more channels mixed to two the way the studio wrote it into the stream, where it did; the same as in wrap.c */
static void studio(struct SwrContext *s, const AVFrame *f, int channels)
{
    const AVFrameSideData *d = channels == 2 ? av_frame_get_side_data(f, AV_FRAME_DATA_DOWNMIX_INFO) : NULL; const AVDownmixInfo *m = d ? (const AVDownmixInfo *)d->data : NULL; if (!m || !s) return;
    { const int encoded = m->preferred_downmix_type == AV_DOWNMIX_TYPE_LTRT || m->preferred_downmix_type == AV_DOWNMIX_TYPE_DPLII; av_opt_set_double(s, "clev", encoded ? m->center_mix_level_ltrt : m->center_mix_level, 0); av_opt_set_double(s, "slev", encoded ? m->surround_mix_level_ltrt : m->surround_mix_level, 0); av_opt_set_double(s, "lfe_mix_level", m->lfe_mix_level, 0);
      av_opt_set_int(s, "matrix_encoding", !encoded ? AV_MATRIX_ENCODING_NONE : m->preferred_downmix_type == AV_DOWNMIX_TYPE_DPLII ? AV_MATRIX_ENCODING_DPLII : AV_MATRIX_ENCODING_DOLBY, 0); }
}
/* The time of a picture. For most films it is FFmpeg's. VC-1 and WMV3 in Matroska, ASF and AVI have one time per packet, and only the file knows which: that of its decoding, then the decoder's own count (xenon_av.c, times) is right, or that of its picture.
 * The second kind goes backwards at B pictures. Then, and where packets have picture times (.ts), we take the time of the picture's own packet, which travels with it (FrameData); one that would not come after the picture before follows it at once.
 * A picture without a type is the grey one the decoder makes up when a jump lands between key pictures: it has the time of a later picture and must not count */
static int64_t film_sent; static int film_sentWay = -1, film_kind;         /* film_kind: 0 times of decoding, 1 the same field holds times of pictures, 2 real picture times */
static void film_packet(const Decoder *d, FrameData *p)                    /* every packet once, before it is decoded */
{
    const AVPacket *k = d->pkt; p->pts = k->pts; p->dts = k->dts; if (d->avctx->codec_id != AV_CODEC_ID_VC1 && d->avctx->codec_id != AV_CODEC_ID_WMV3) return;
    if (film_kind) return;
    if (k->pts != AV_NOPTS_VALUE && k->pts != k->dts) film_kind = 2;          /* the demuxer copies dts to pts for some packets: that says nothing */
    else if (k->dts != AV_NOPTS_VALUE) { if (film_sentWay == d->pkt_serial && k->dts < film_sent) film_kind = 1; film_sentWay = d->pkt_serial; film_sent = k->dts; }
}
static int64_t film_time(const Decoder *d, const AVFrame *f)
{
    const FrameData *p = f->opaque_ref ? (const FrameData *)f->opaque_ref->data : NULL; const double tb = av_q2d(d->avctx->pkt_timebase); int64_t t = f->best_effort_timestamp, own;
    if (!p || tb <= 0 || (d->avctx->codec_id != AV_CODEC_ID_VC1 && d->avctx->codec_id != AV_CODEC_ID_WMV3)) return t;
    if (f->pict_type == AV_PICTURE_TYPE_NONE) return until > -1e9 ? llrint((until - 1) / tb) : t;      /* after a jump: unseen */
    if (film_kind) { const int64_t one = FFMAX(llrint(1 / ((fps > 0 ? fps : 25) * tb)), 1); own = film_kind == 1 ? p->dts : p->pts; if (own != AV_NOPTS_VALUE) t = own; if (film_way == d->pkt_serial && (own == AV_NOPTS_VALUE || (own <= film_last && film_last - own < 10 * one))) t = film_last + one; }
    film_way = t == AV_NOPTS_VALUE ? -1 : d->pkt_serial; film_last = t; return t;
}
