// One sound of a file, decoded by FFmpeg to 48000 Hz stereo.
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <sys/time.h>
#include <string.h>
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libavcodec/bsf.h"
#include "libswresample/swresample.h"
#include "libavutil/channel_layout.h"
#include "libavutil/downmix_info.h"
#include "libavutil/opt.h"
#include "libavutil/bswap.h"
#include "libavutil/avstring.h"
#include "libavutil/random_seed.h"
#include "wrap.h"

enum { RATE = 48000, BUFFER = 65536 };
struct Sound { struct JffIn in; long long at; AVFormatContext* file; AVIOContext* io; AVCodecContext* codec; SwrContext* swr; AVPacket* packet; AVFrame* frame; int stream, channels, rate, format, ended, drained, bad, mixed; AVChannelLayout layout; AVDownmixInfo mix; };

static int get(void* p, uint8_t* to, int n) { struct Sound* s = p; const int k = s->in.read(s->in.user, to, n); if (k > 0) s->at += k; return k > 0 ? k : k == 0 ? AVERROR_EOF : AVERROR(EIO); }
static int64_t move(void* p, int64_t to, int how)
{
    struct Sound* s = p; if (how & AVSEEK_SIZE) return s->in.size; how &= ~AVSEEK_FORCE; if (how == SEEK_CUR) to += s->at; else if (how == SEEK_END) to += s->in.size; if (to < 0) return AVERROR(EINVAL);
    to = s->in.seek(s->in.user, to); if (to < 0) return AVERROR(EIO); return s->at = to;
}
static void tag(char* to, int cap, const struct Sound* s, const char* key, const char* other)       // the file's, or the stream's (Ogg)
{
    const char* k[2] = { key, other }; for (int i = 0; i < 2 && !*to; i++) { if (!k[i]) continue; const AVDictionaryEntry* e = av_dict_get(s->file->metadata, k[i], NULL, 0); if (!e || !e->value[0]) e = av_dict_get(s->file->streams[s->stream]->metadata, k[i], NULL, 0); if (e) av_strlcpy(to, e->value, cap); }
}
static int number(const struct Sound* s, const char* key) { char t[16] = ""; tag(t, sizeof t, s, key, NULL); return atoi(t); }

void* jff_open(const struct JffIn* in, const char* name, struct JffAbout* about, int* error)
{
    struct Sound* s = av_mallocz(sizeof *s); int e = AVERROR(ENOMEM); if (!s) { *error = e; return NULL; } s->in = *in; uint8_t* b = av_malloc(BUFFER); s->io = b ? avio_alloc_context(b, BUFFER, 0, s, get, NULL, move) : NULL; if (!s->io) { av_free(b); goto fail; }
    if (!(s->file = avformat_alloc_context()) || !(s->packet = av_packet_alloc()) || !(s->frame = av_frame_alloc())) goto fail;
    s->file->pb = s->io; s->file->max_streams = 64; if ((e = avformat_open_input(&s->file, name, NULL, NULL)) < 0 || (e = avformat_find_stream_info(s->file, NULL)) < 0) goto fail;
    const AVCodec* c = NULL; if ((e = av_find_best_stream(s->file, AVMEDIA_TYPE_AUDIO, -1, -1, &c, 0)) < 0) goto fail; s->stream = e; for (unsigned i = 0; i < s->file->nb_streams; i++) if ((int)i != s->stream) s->file->streams[i]->discard = AVDISCARD_ALL;
    AVStream* t = s->file->streams[s->stream]; e = AVERROR(ENOMEM); if (!(s->codec = avcodec_alloc_context3(c)) || (e = avcodec_parameters_to_context(s->codec, t->codecpar)) < 0) goto fail; s->codec->pkt_timebase = t->time_base; if ((e = avcodec_open2(s->codec, c, NULL)) < 0) goto fail;
    s->channels = in->speakers >= 6 && s->codec->ch_layout.nb_channels > 2 ? 6 : 2; if (about)
    {
        memset(about, 0, sizeof *about); about->channels = s->channels; const int64_t d = t->duration > 0 ? av_rescale_q(t->duration, t->time_base, (AVRational){ 1, 1000 }) : s->file->duration > 0 ? s->file->duration / 1000 : 0; about->ms = d > 0 && d < 1000000000 ? (int)d : 0;
        tag(about->title, 128, s, "title", NULL); tag(about->artist, 128, s, "album_artist", "artist"); tag(about->album, 128, s, "album", NULL); about->track = number(s, "track"); about->disc = number(s, "disc");
        snprintf(about->format, sizeof about->format, "%s, %d Hz, %d channel%s", c->long_name ? c->long_name : c->name, s->codec->sample_rate, s->codec->ch_layout.nb_channels, s->codec->ch_layout.nb_channels == 1 ? "" : "s");
    }
    return s;
fail: jff_close(s); *error = e; return NULL;
}
static int prepare(struct Sound* s)                                                                 // the converter for what this frame is
{
    AVFrame* f = s->frame; if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) { const int n = f->ch_layout.nb_channels; av_channel_layout_uninit(&f->ch_layout); av_channel_layout_default(&f->ch_layout, n); }
    const AVFrameSideData* d = av_frame_get_side_data(f, AV_FRAME_DATA_DOWNMIX_INFO); const AVDownmixInfo* m = d && s->channels != 6 ? (const AVDownmixInfo*)d->data : NULL;   // how the studio wants more channels mixed to two; used as FFmpeg's own programs do (af_aresample.c)
    if (s->swr && s->mixed == (m != NULL) && (!m || !memcmp(m, &s->mix, sizeof *m)) && s->rate == f->sample_rate && s->format == f->format && !av_channel_layout_compare(&s->layout, &f->ch_layout)) return 0;
    const AVChannelLayout two = AV_CHANNEL_LAYOUT_STEREO, six = AV_CHANNEL_LAYOUT_5POINT1_BACK; swr_free(&s->swr); int e = swr_alloc_set_opts2(&s->swr, s->channels == 6 ? &six : &two, AV_SAMPLE_FMT_S16, RATE, &f->ch_layout, f->format, f->sample_rate, 0, NULL); if (e >= 0 && m)
    {
        const int encoded = m->preferred_downmix_type == AV_DOWNMIX_TYPE_LTRT || m->preferred_downmix_type == AV_DOWNMIX_TYPE_DPLII; av_opt_set_double(s->swr, "clev", encoded ? m->center_mix_level_ltrt : m->center_mix_level, 0); av_opt_set_double(s->swr, "slev", encoded ? m->surround_mix_level_ltrt : m->surround_mix_level, 0);
        av_opt_set_double(s->swr, "lfe_mix_level", m->lfe_mix_level, 0); av_opt_set_int(s->swr, "matrix_encoding", !encoded ? AV_MATRIX_ENCODING_NONE : m->preferred_downmix_type == AV_DOWNMIX_TYPE_DPLII ? AV_MATRIX_ENCODING_DPLII : AV_MATRIX_ENCODING_DOLBY, 0);
    }
    s->mixed = m != NULL; if (m) s->mix = *m; if (e < 0 || (e = swr_init(s->swr)) < 0) { swr_free(&s->swr); return e; }
    s->rate = f->sample_rate; s->format = f->format; av_channel_layout_uninit(&s->layout); return av_channel_layout_copy(&s->layout, &f->ch_layout);
}
int jff_read(void* h, short* to, int frames)
{
    struct Sound* s = h; int have = 0; static const uint8_t* none[AV_NUM_DATA_POINTERS];
    while (have < frames)
    {
        uint8_t* out = (uint8_t*)(to + have * s->channels); int n = 0;
        if (s->swr) { n = swr_convert(s->swr, &out, frames - have, s->drained ? NULL : none, 0); if (n > 0) { have += n; continue; } } if (s->drained) break;   // what the converter still holds; at the end also its tail
        n = avcodec_receive_frame(s->codec, s->frame);
        if (!n)
        {
            s->bad = 0; if (prepare(s) >= 0) { n = swr_convert(s->swr, &out, frames - have, (const uint8_t**)s->frame->extended_data, s->frame->nb_samples); if (n > 0) have += n; } av_frame_unref(s->frame); continue;
        }
        if (n == AVERROR_EOF) { s->drained = 1; continue; } if (n != AVERROR(EAGAIN) && ++s->bad > 200) return have ? have : -1; if (s->ended) { s->drained = 1; continue; }
        n = av_read_frame(s->file, s->packet); if (n == AVERROR(EAGAIN)) { if (++s->bad > 200) return have ? have : -1; continue; } if (n < 0) { s->ended = 1; avcodec_send_packet(s->codec, NULL); continue; }
        if (s->packet->stream_index == s->stream && avcodec_send_packet(s->codec, s->packet) < 0 && ++s->bad > 200) { av_packet_unref(s->packet); return have ? have : -1; } av_packet_unref(s->packet);   // a damaged piece is passed over, 200 in a row are too many
    }
    return have;
}
static enum AVCodecID known(const struct JffPackets* k)                                             // the film player names sounds by their WAVE tag, or by the four letters of the film
{
    const unsigned t = (unsigned)k->tag; if (t >> 24 == 0x4A) return (enum AVCodecID)(t & 0xFFFFFF); switch (t) { case 0x1601: case 0x1610: case 0xFF: case 0x706D: return AV_CODEC_ID_AAC; case 0x1602: return AV_CODEC_ID_AAC_LATM; case 0x2000: return AV_CODEC_ID_AC3; case 0xA7FB87AF: return AV_CODEC_ID_EAC3; case 0x2001: return AV_CODEC_ID_DTS; case 1: return k->bits == 8 ? AV_CODEC_ID_PCM_U8 : k->bits == 24 ? AV_CODEC_ID_PCM_S24LE : k->bits == 32 ? AV_CODEC_ID_PCM_S32LE : AV_CODEC_ID_PCM_S16LE; case 3: return k->bits == 64 ? AV_CODEC_ID_PCM_F64LE : AV_CODEC_ID_PCM_F32LE; }
    const struct AVCodecTag* const riff[] = { avformat_get_riff_audio_tags(), NULL }; const struct AVCodecTag* const mov[] = { avformat_get_mov_audio_tags(), NULL }; enum AVCodecID id = av_codec_get_id(riff, t); if (id == AV_CODEC_ID_NONE) id = av_codec_get_id(mov, t); if (id == AV_CODEC_ID_NONE) id = av_codec_get_id(mov, av_bswap32(t)); return id;
}
void* jff_packets(const struct JffPackets* k, struct JffAbout* about, int* error)
{
    const AVCodec* c = avcodec_find_decoder(known(k)); if (!c) { *error = AVERROR_DECODER_NOT_FOUND; return NULL; } struct Sound* s = av_mallocz(sizeof *s); int e = AVERROR(ENOMEM); if (!s) { *error = e; return NULL; }
    if (!(s->packet = av_packet_alloc()) || !(s->frame = av_frame_alloc()) || !(s->codec = avcodec_alloc_context3(c))) goto fail; const uint8_t* x = k->setup; int n = k->setupBytes; if (k->tag == 0x1610 && n >= 12) { x += 12; n -= 12; }   // Microsoft's header in front of what the decoder needs
    if (n > 0) { if (!(s->codec->extradata = av_mallocz(n + AV_INPUT_BUFFER_PADDING_SIZE))) goto fail; memcpy(s->codec->extradata, x, n); s->codec->extradata_size = n; }
    s->codec->sample_rate = k->rate; s->codec->bits_per_coded_sample = k->bits; s->codec->block_align = k->block; s->codec->bit_rate = k->bytesPerSecond * 8LL; av_channel_layout_default(&s->codec->ch_layout, k->channels > 0 ? k->channels : 2); s->codec->pkt_timebase = (AVRational){ 1, 1000 }; if ((e = avcodec_open2(s->codec, c, NULL)) < 0) goto fail;
    s->channels = k->speakers >= 6 && k->channels > 2 ? 6 : 2; memset(about, 0, sizeof *about); about->channels = s->channels; snprintf(about->format, sizeof about->format, "%s, %d Hz, %d channel%s", c->long_name ? c->long_name : c->name, k->rate, k->channels, k->channels == 1 ? "" : "s"); return s;
fail: jff_close(s); *error = e; return NULL;
}
int jff_decode(void* h, const void* packet, int bytes, short* to, int frames)
{
    struct Sound* s = h; int have = 0; static const uint8_t* none[AV_NUM_DATA_POINTERS];
    if (packet && bytes > 0) { if (av_new_packet(s->packet, bytes) < 0) return -1; memcpy(s->packet->data, packet, bytes); if (s->ended) { avcodec_flush_buffers(s->codec); s->ended = s->drained = 0; } avcodec_send_packet(s->codec, s->packet); av_packet_unref(s->packet); } else if (bytes < 0 && !s->ended) { avcodec_send_packet(s->codec, NULL); s->ended = 1; }
    while (have < frames)
    {
        uint8_t* out = (uint8_t*)(to + have * s->channels); int n = 0; if (s->swr) { n = swr_convert(s->swr, &out, frames - have, s->drained ? NULL : none, 0); if (n > 0) { have += n; continue; } } if (s->drained) break;
        n = avcodec_receive_frame(s->codec, s->frame); if (n == AVERROR_EOF) { s->drained = 1; continue; } if (n < 0) break;                     // no more for now, or a damaged piece: the next one comes
        if (prepare(s) >= 0) { n = swr_convert(s->swr, &out, frames - have, (const uint8_t**)s->frame->extended_data, s->frame->nb_samples); if (n > 0) have += n; } av_frame_unref(s->frame);
    }
    return have;
}
void jff_reset(void* h) { struct Sound* s = h; avcodec_flush_buffers(s->codec); swr_free(&s->swr); s->ended = s->drained = s->bad = 0; }
int jff_seek(void* h, int ms)
{
    struct Sound* s = h; const int64_t from = s->file->start_time != AV_NOPTS_VALUE ? s->file->start_time : 0; if (av_seek_frame(s->file, -1, from + ms * 1000LL, AVSEEK_FLAG_BACKWARD) < 0) return 0; avcodec_flush_buffers(s->codec); swr_free(&s->swr); s->ended = s->drained = s->bad = 0; return 1;
}
void jff_close(void* h)
{
    struct Sound* s = h; if (!s) return; swr_free(&s->swr); av_channel_layout_uninit(&s->layout); avcodec_free_context(&s->codec); av_frame_free(&s->frame); av_packet_free(&s->packet); if (s->file) avformat_close_input(&s->file); if (s->io) { av_freep(&s->io->buffer); avio_context_free(&s->io); } av_free(s);
}
// ---- films: the container is read here, the pictures are the console's business
// The console's H.264 decoder refuses some files for their label alone, without a picture and without an error: marks for Progressive and Constrained High, High 10 and the like on 8 bit 4:2:0, levels above 5.1.
// The label is corrected in every parameter set; what is in the file stays as it is. d: Annex B
static unsigned golomb(const uint8_t* d, int n, int* at) { int z = 0; while (*at < n * 8 && !(d[*at >> 3] >> (7 - (*at & 7)) & 1)) { (*at)++; if (++z > 16) return 99; } unsigned v = 0; for (int i = 0; i <= z && *at < n * 8; i++, (*at)++) v = v * 2 + (d[*at >> 3] >> (7 - (*at & 7)) & 1); return v - 1; }
static int ordinary(const uint8_t* d, int n)                                              // Annex B: 0 when the first SPS says more than 8 bit or another colour format than 4:2:0 or grey
{
    for (int i = 0; i + 8 < n; i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1 && (d[i + 3] & 31) == 7)
    {
        const int k = d[i + 4]; if (k != 100 && k != 110 && k != 122 && k != 244 && k != 44 && k != 83 && k != 86 && k != 118 && k != 128) return 1; int at = 0; const uint8_t* q = d + i + 7; const int m = n - i - 7;
        golomb(q, m, &at); const unsigned colour = golomb(q, m, &at); if (colour == 3) return 0; return colour <= 1 && !golomb(q, m, &at) && !golomb(q, m, &at);
    }
    return 1;
}
static void relabel(uint8_t* d, int n, const AVCodecParameters* p)
{
    for (int i = 0; i + 6 < n; i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1)
    {
        const int k = d[i + 3] & 31; if (k >= 1 && k <= 5) return; if (k != 7) { i += 2; continue; }
        d[i + 5] &= 0xF0; if (d[i + 4] == 110 || d[i + 4] == 122) d[i + 4] = 100; if (d[i + 6] > 51 && (p->width + 15) / 16 * ((p->height + 15) / 16) <= 8192) d[i + 6] = 51; i += 6;
    }
}
struct Film { struct Sound s; int picture, sound, jumped, skipped; AVBSFContext* bsf; AVPacket* out; uint8_t* joined; };
void jff_end(void* h) { struct Film* f = h; if (!f) return; av_bsf_free(&f->bsf); av_packet_free(&f->out); av_freep(&f->joined); jff_close(&f->s); }                                        // jff_close frees f as well: s is its first member
void* jff_film(const struct JffIn* in, const char* name, struct JffTrack* t, int* count, int* ms, int* error)
{
    struct Film* f = av_mallocz(sizeof *f); int e = AVERROR(ENOMEM); if (!f) { *error = e; return NULL; } struct Sound* s = &f->s; s->in = *in; uint8_t* b = av_malloc(BUFFER * 4); s->io = b ? avio_alloc_context(b, BUFFER * 4, 0, s, get, NULL, move) : NULL; if (!s->io) { av_free(b); goto fail; }
    if (!(s->file = avformat_alloc_context()) || !(s->packet = av_packet_alloc()) || !(f->out = av_packet_alloc())) goto fail; s->file->pb = s->io; if ((e = avformat_open_input(&s->file, name, NULL, NULL)) < 0 || (e = avformat_find_stream_info(s->file, NULL)) < 0) goto fail;
    if ((e = f->picture = av_find_best_stream(s->file, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0)) < 0) goto fail; const AVCodec* c = NULL; f->sound = av_find_best_stream(s->file, AVMEDIA_TYPE_AUDIO, -1, f->picture, &c, 0); for (unsigned i = 0; i < s->file->nb_streams; i++) if ((int)i != f->picture && (int)i != f->sound) s->file->streams[i]->discard = AVDISCARD_ALL;
    AVStream* v = s->file->streams[f->picture]; const AVCodecParameters* p = v->codecpar; memset(t, 0, 2 * sizeof *t); e = AVERROR_PATCHWELCOME; if (p->codec_id == AV_CODEC_ID_H264) { if (p->format != AV_PIX_FMT_NONE && p->format != AV_PIX_FMT_YUV420P && p->format != AV_PIX_FMT_YUVJ420P && p->format != AV_PIX_FMT_GRAY8) goto fail; t->tag = 0x34363248; } else if (p->codec_id == AV_CODEC_ID_MPEG4) t->tag = 0x44495658; else goto fail;   // what the console has a decoder for
    if (p->codec_id == AV_CODEC_ID_H264 && ((e = av_bsf_alloc(av_bsf_get_by_name("h264_mp4toannexb"), &f->bsf)) < 0 || (e = avcodec_parameters_copy(f->bsf->par_in, p)) < 0 || (f->bsf->time_base_in = v->time_base, e = av_bsf_init(f->bsf)) < 0)) goto fail; if (f->bsf && f->bsf->par_out->extradata && !ordinary(f->bsf->par_out->extradata, f->bsf->par_out->extradata_size)) { e = AVERROR_PATCHWELCOME; goto fail; } if (f->bsf && f->bsf->par_out->extradata) relabel(f->bsf->par_out->extradata, f->bsf->par_out->extradata_size, p);
    AVRational r = v->avg_frame_rate.num > 0 ? v->avg_frame_rate : v->r_frame_rate; if (r.num <= 0 || r.den <= 0) r = (AVRational){ 24000, 1001 }; const AVRational a = av_guess_sample_aspect_ratio(s->file, v, NULL); t->width = p->width; t->height = p->height; t->rateNum = r.num; t->rateDen = r.den; t->aspectNum = a.num > 0 ? a.num : 1; t->aspectDen = a.num > 0 && a.den > 0 ? a.den : 1; *count = 1;
    if (f->sound >= 0) { p = s->file->streams[f->sound]->codecpar; t[1].sound = 1; t[1].tag = 0x4A000000 | p->codec_id; t[1].rate = p->sample_rate; t[1].channels = p->ch_layout.nb_channels; t[1].bits = p->bits_per_coded_sample ? p->bits_per_coded_sample : 16; t[1].block = p->block_align; t[1].bytesPerSecond = (int)(p->bit_rate / 8); t[1].setup = p->extradata; t[1].setupBytes = p->extradata_size; *count = 2; }
    *ms = s->file->duration > 0 ? (int)(s->file->duration / 1000) : 0; return f;
fail: jff_end(f); *error = e; return NULL;
}
static long long hundred(const struct Film* f, const AVStream* t, int64_t v) { const int64_t from = f->s.file->start_time != AV_NOPTS_VALUE ? f->s.file->start_time * 10 : 0; return v == AV_NOPTS_VALUE ? -1 : FFMAX(0, av_rescale_q(v, t->time_base, (AVRational){ 1, 10000000 }) - from); }
static int hasSps(const uint8_t* d, int n)                                                // Annex B: are there parameter sets in front of the picture?
{
    for (int i = 0; i + 3 < n; i++) if (!d[i] && !d[i + 1] && d[i + 2] == 1) { const int k = d[i + 3] & 31; if (k == 7) return 1; if (k >= 1 && k <= 5) return 0; i += 2; } return 0;
}
static void inFront(struct Film* f, const uint8_t* e, int n, const AVPacket* o, struct JffPiece* p) { if ((f->joined = av_malloc(n + o->size))) { memcpy(f->joined, e, n); memcpy(f->joined + n, o->data, o->size); p->data = f->joined; p->bytes = n + o->size; } }
int jff_next(void* h, struct JffPiece* p)
{
    struct Film* f = h; struct Sound* s = &f->s; av_packet_unref(f->out); av_freep(&f->joined);
    for (;;)
    {
        // after a jump nothing can be decoded before the first key picture: TS files land anywhere. Not for ever: some files never mark one
        if (f->jumped && f->out->size && f->out->stream_index == f->picture) { if (f->out->flags & AV_PKT_FLAG_KEY || ++f->skipped > 300) break; av_packet_unref(f->out); }
        if (f->bsf && av_bsf_receive_packet(f->bsf, f->out) >= 0) { if (f->jumped) continue; break; } const int e = av_read_frame(s->file, s->packet); if (e == AVERROR(EAGAIN)) continue; if (e < 0) return e == AVERROR_EOF ? 0 : -1; const int n = s->packet->stream_index;
        if (n == f->picture && f->bsf) { if (av_bsf_send_packet(f->bsf, s->packet) < 0) av_packet_unref(s->packet); continue; } if (n == f->picture || n == f->sound) { av_packet_move_ref(f->out, s->packet); if (f->jumped && n == f->picture) continue; break; } av_packet_unref(s->packet);
    }
    AVPacket* o = f->out; if (f->bsf && o->stream_index == f->picture && av_packet_make_writable(o) >= 0) relabel(o->data, o->size, f->s.file->streams[f->picture]->codecpar); const AVStream* t = s->file->streams[o->stream_index]; const int picture = o->stream_index == f->picture; p->track = picture ? 0 : 1; p->key = !picture || o->flags & AV_PKT_FLAG_KEY; p->data = o->data; p->bytes = o->size; p->time = hundred(f, t, o->pts != AV_NOPTS_VALUE ? o->pts : o->dts); p->span = o->duration > 0 ? av_rescale_q(o->duration, t->time_base, (AVRational){ 1, 10000000 }) : picture ? av_rescale(10000000, t->avg_frame_rate.den > 0 ? t->avg_frame_rate.den : 1, t->avg_frame_rate.num > 0 ? t->avg_frame_rate.num : 24) : 0;
    if (picture && !f->bsf && o->flags & AV_PKT_FLAG_KEY && t->codecpar->extradata_size > 0 && !(o->size > 4 && !o->data[0] && !o->data[1] && o->data[2] == 1 && (o->data[3] == 0xB0 || o->data[3] < 0x30)))   // MPEG-4: what the decoder has to know first stands in the head of the file. Every key picture gets it, as in an AVI: a decoder that was emptied has forgotten it
    inFront(f, t->codecpar->extradata, t->codecpar->extradata_size, o, p);
    if (picture && f->jumped) { f->jumped = f->skipped = 0; const AVCodecParameters* q = f->bsf ? f->bsf->par_out : NULL; if (q && q->extradata_size > 0 && !hasSps(o->data, o->size)) inFront(f, q->extradata, q->extradata_size, o, p); }   // films with open GOPs: the filter only does this for IDR pictures, and there may be a single one, at the start
    return 1;
}
int jff_jump(void* h, int ms)
{
    struct Film* f = h; struct Sound* s = &f->s; const AVStream* t = s->file->streams[f->picture]; const int64_t from = s->file->start_time != AV_NOPTS_VALUE ? s->file->start_time : 0; if (f->bsf) av_bsf_flush(f->bsf); av_packet_unref(f->out); f->jumped = 1; f->skipped = 0; return av_seek_frame(s->file, f->picture, av_rescale_q(from + ms * 1000LL, AV_TIME_BASE_Q, t->time_base), AVSEEK_FLAG_BACKWARD) >= 0;
}
int jff_decoders(void) { int n = 0; void* i = NULL; while (av_codec_iterate(&i)) n++; return n; }

// ---- instead of the parts of a C library that want an operating system
void* malloc(size_t n) { return jff_alloc((unsigned)n); }
void* calloc(size_t a, size_t b) { if (b && a > 0xFFFFFFFFu / b) return NULL; void* p = jff_alloc((unsigned)(a * b)); if (p) memset(p, 0, a * b); return p; }
void* realloc(void* p, size_t n) { return p ? jff_again(p, (unsigned)n) : malloc(n); }
void free(void* p) { if (p) jff_free(p); }
void* memalign(size_t a, size_t n) { (void)a; return malloc(n); }
int posix_memalign(void** p, size_t a, size_t n) { (void)a; return (*p = malloc(n)) ? 0 : 12; }
_Noreturn void abort(void) { jff_stop("FFmpeg gave up"); for (;;) __builtin_trap(); }
int* __rxdk_errno(void) { static int e; return &e; }
_Noreturn void __assert_func(const char* file, int line, const char* in, const char* what) { char t[256]; (void)in; snprintf(t, sizeof t, "assert %s:%d: %s", file, line, what); jff_log(t); abort(); }   // the C library's own writes to stderr, which is NULL
char* getenv(const char* n) { (void)n; return NULL; }
int av_random_bytes(uint8_t* p, size_t n) { static unsigned x = 0x2545F491; while (n--) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *p++ = (uint8_t)x; } return 0; }   // nothing secret here: noise of decoders
uint32_t av_get_random_seed(void) { uint32_t v; av_random_bytes((uint8_t*)&v, 4); return v; }
void av_log(void* c, int level, const char* f, ...) { if (level > AV_LOG_ERROR && !(level == AV_LOG_WARNING && !strncmp(f, "H.264: ", 7) /* our own decoder's */)) return; char t[256]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); (void)c; jff_log(t); }
void av_log_once(void* c, int first, int later, int* state, const char* f, ...) { (void)c; (void)first; (void)later; (void)state; (void)f; }
void av_vlog(void* c, int level, const char* f, va_list a) { (void)c; (void)level; (void)f; (void)a; }
int av_log_get_level(void) { return AV_LOG_ERROR; }
void av_log_set_level(int l) { (void)l; }
/* Every function of libavutil's log.c is here. If one is missing the linker takes the whole of log.c, and its own av_vlog writes to stderr, which is NULL. */
static void lacks(const char* f, va_list a) { static const char* last; if (f == last) return; last = f; char t[256]; const int n = snprintf(t, sizeof t, "not supported: "); vsnprintf(t + n, sizeof t - n, f, a); jff_log(t); }
void avpriv_request_sample(void* c, const char* f, ...) { va_list a; va_start(a, f); lacks(f, a); va_end(a); (void)c; }
void avpriv_report_missing_feature(void* c, const char* f, ...) { va_list a; va_start(a, f); lacks(f, a); va_end(a); (void)c; }
const char* av_default_item_name(void* p) { return (*(AVClass**)p)->class_name; }
size_t strftime(char* to, size_t n, const char* f, const struct tm* t) { (void)f; (void)t; if (n < 2) return 0; to[0] = '-'; to[1] = 0; return 1; }   // 0 would be an error, and FFmpeg gives up on a file for it
int __d_vfprintf(FILE* f, const char* format, va_list a);                                // picolibc's formatter, with floating point. The plain names would be taken from the SDK, which returns something else when the text is cut
struct Text { FILE file; char *at, *end; };
static int put(char c, FILE* f) { struct Text* t = (struct Text*)f; if (t->at < t->end) *t->at++ = c; return (unsigned char)c; }
int vsnprintf(char* to, size_t n, const char* f, va_list a) { struct Text t = { FDEV_SETUP_STREAM(put, NULL, NULL, _FDEV_SETUP_WRITE), to, to + (n ? n - 1 : 0) }; const int k = __d_vfprintf(&t.file, f, a); if (n) *t.at = 0; return k; }
int snprintf(char* to, size_t n, const char* f, ...) { va_list a; va_start(a, f); const int k = vsnprintf(to, n, f, a); va_end(a); return k; }
int gettimeofday(struct timeval* t, void* z) { const double m = jff_now(); (void)z; t->tv_sec = (time_t)(m / 1000); t->tv_usec = (long)((m - t->tv_sec * 1000.0) * 1000); return 0; } int clock_gettime(clockid_t c, struct timespec* t) { const double m = jff_now(); (void)c; t->tv_sec = (time_t)(m / 1000); t->tv_nsec = (long)((m - t->tv_sec * 1000.0) * 1e6); return 0; } int nanosleep(const struct timespec* t, struct timespec* r) { (void)r; jff_sleep((int)(t->tv_sec * 1000000 + t->tv_nsec / 1000)); return 0; }   // time since the start of the console, for the film's clocks
struct tm* gmtime_r(const time_t* t, struct tm* m) { (void)t; memset(m, 0, sizeof *m); return m; } struct tm* localtime_r(const time_t* t, struct tm* m) { return gmtime_r(t, m); } time_t mktime(struct tm* m) { (void)m; return -1; }   // dates of files: nobody here shows them
int isatty(int f) { (void)f; return 0; }
void __assert_fail(const char* e, const char* f, int l, const char* n) { (void)f; (void)l; (void)n; jff_stop(e); for (;;) __builtin_trap(); }
FILE* avpriv_fopen_utf8(const char* p, const char* m) { (void)p; (void)m; return NULL; } int avpriv_open(const char* p, int f, ...) { (void)p; (void)f; return -1; }   // files are only read through jff_ and jx_ functions
#undef stderr
FILE* const stderr;
