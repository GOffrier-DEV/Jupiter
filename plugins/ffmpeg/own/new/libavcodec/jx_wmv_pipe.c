/* VC-1 / WMV3 on several threads, see jx_wmv_pipe.h. Same pixels as FFmpeg's own serial code.
 * A picture ("job") goes: header (caller) -> macroblock data (one worker; several pictures at once) -> rows (any worker): prediction, transform, intra blocks -> chain: overlap across rows, loop filter, strictly row after row.
 * Two orders are changed against FFmpeg and give the same result: overlap first all left edges, then all upper ones; filter first all horizontal edges (8 grid before middle lines), then the vertical ones, whose rows are independent of each other (note 13, proven there). In
 * interlaced frames the same holds: an upper edge reads up to 4 lines of the row above, but changes only its own row and two lines above its border, and FFmpeg filters no side edge before the upper edges of the next row.
 * A row waits until the lines it reads in other pictures are final. A picture whose data were damaged gives its lines away only after concealment. */
#include <limits.h>
#include "libavutil/mem.h"
#include "libavutil/mem_internal.h"
#include "libavutil/refstruct.h"
#include "avcodec.h"
#include "mpegvideo.h"
#include "mpegvideodec.h"
#include "mpeg_er.h"
#include "error_resilience.h"
#include "jx_wmv_pipe.h"
#include "jx_wmv_fast.h"
#include "jx_wmv_lists.h"
#include "jx_wmv_time.h"
int jx_wmv_gpu, jx_wmv_gpu_more = 3, jx_wmv_gpu_changes, jx_wmv_gpu_change_kind; double jx_wmv_gpu_change_ms; int jx_wmv_jobs_now /* what the program wants for this film, 0 = jx_wmv_jobs */; int jx_wmv_threads, jx_wmv_parsers = 1, jx_wmv_jobs = 4; unsigned long long jx_wmv_busy[6], jx_wmv_list_time[2][3]; int jx_wmv_list_pictures[3], jx_wmv_list_bytes[3];
enum { MOST = 8, NARR = 11, NPL = 7, FIFO = 16, NOBODY = 255 /* JxWmvRow.seg: a row no slice has brought (damaged data): nothing is drawn or filtered there, concealment may follow */ };
typedef struct JxWmvPipe {
    int dead, told, by_gpu, thrown;                                                 /* for the film's line in the log */
    VC1Context *v; JxWmvJob job[MOST]; int n, seq, parsers, stop, threads, w, h; void *thread[8]; uint8_t *scratch[9]; JxWmvJob *cur;
    JxWmvHolder *hold; int gpu, changing, pumping, quit; double pumped /* the last ff_jx_pump */; AVFrame *fake; int (*get)(AVCodecContext *, AVFrame *, int);
    MPVPicture *fifo[FIFO]; int nfifo, flushed, begun; uint8_t *home[NARR + NPL + 2]; int size[NARR], plane; uint8_t *mvf[MOST + 2]; int mvfsize;
} JxWmvPipe;
typedef struct Arr { void **base, **use; int size; } Arr;
static int arrays(VC1Context *v, Arr *a)                                    /* everything the macroblock layer writes per picture */
{
    MpegEncContext *const s = &v->s; const int h = FFALIGN(s->mb_height, 2), y = s->b8_stride * (2 * h + 1), c = s->mb_stride * (h + 1), yc = y + 2 * c, st = s->mb_stride; int n = 0;
#define A(b, u, z) a[n++] = (Arr){ (void **)&(b), (void **)(u), (z) }
    A(v->cbp_base, &v->cbp, sizeof(v->cbp_base[0]) * 3 * st); A(v->ttblk_base, &v->ttblk, sizeof(v->ttblk_base[0]) * 3 * st); A(v->is_intra_base, &v->is_intra, sizeof(v->is_intra_base[0]) * 3 * st); A(v->luma_mv_base, &v->luma_mv, sizeof(v->luma_mv_base[0]) * 3 * st);
    A(v->mb_type_base, &v->mb_type, yc); A(v->blk_mv_type_base, &v->blk_mv_type, y); A(s->dc_val_base, &s->dc_val, yc * (int)sizeof(int16_t)); A(s->ac_val_base, &s->ac_val, yc * (int)sizeof(*s->ac_val_base)); A(s->coded_block_base, &s->coded_block, y); A(s->mbintra_table, NULL, h * st + 2); A(s->er.error_status_table, NULL, h * st);
#undef A
    return n;
}
static void planes(VC1Context *v, uint8_t **p[NPL]) { p[0] = &v->mv_type_mb_plane; p[1] = &v->direct_mb_plane; p[2] = &v->forward_mb_plane; p[3] = &v->fieldtx_plane; p[4] = &v->acpred_plane; p[5] = &v->over_flags_plane; p[6] = &v->s.mbskip_table; }
static void install(VC1Context *v, uint8_t *const *to)                      /* to: NARR addresses */
{
    Arr a[NARR]; const int n = arrays(v, a); MpegEncContext *const s = &v->s; for (int i = 0; i < n; i++) { uint8_t *was = *a[i].base; if (a[i].use) *a[i].use = to[i] + ((uint8_t *)*a[i].use - was); *a[i].base = to[i]; }
    s->er.mbintra_table = s->mbintra_table; s->er.dc_val[0] = s->dc_val; s->er.dc_val[1] = s->er.dc_val[0] + s->b8_stride * 2 * s->buffer_pools.alloc_mb_height + s->mb_stride; s->er.dc_val[2] = s->er.dc_val[1] + s->mb_stride * (s->buffer_pools.alloc_mb_height + 1);
}
static void set_planes(VC1Context *v, uint8_t *m, int each) { uint8_t **p[NPL]; planes(v, p); for (int i = 0; i < NPL; i++) *p[i] = m + i * each; v->s.er.mbskip_table = v->s.mbskip_table; }
static void set_mvf(VC1Context *v, uint8_t *m, uint8_t **base, uint8_t **use) { const MpegEncContext *s = &v->s; const int h = FFALIGN(s->mb_height, 2); *base = m; use[0] = m + s->b8_stride + 1; use[1] = use[0] + s->b8_stride * (h * 2 + 1) + s->mb_stride * (h + 1) * 2; }
/* ---- recording */
void ff_jx_mb(VC1Context *v) { JxWmvJob *const j = v->jx; j->cur = &j->mb[(v->s.mb_y + j->cur_row) * v->s.mb_width + v->s.mb_x]; j->cur->pred = j->npred; j->cur->blk = j->nblk; }
int16_t *ff_jx_block(VC1Context *v, int n, int intra)
{
    JxWmvJob *const j = v->jx; int16_t *b = j->blk[j->nblk++]; if (intra) j->cur->intra |= ff_jx_pow[n];
#if JX_WMV_VMX
    jxv_wmv_clear1(b);
#else
    memset(b, 0, 128);
#endif
    if (v->fcm == ILACE_FRAME) j->cur->fieldtx = v->fieldtx_plane[v->s.mb_x + v->s.mb_y * v->s.mb_stride]; return b;
}
void ff_jx_coded(VC1Context *v, int n, int type, int part, int dc) { JxWmvMb *const m = v->jx->cur; m->coded |= ff_jx_pow[n]; n *= 4; m->type |= type * ff_jx_pow[n]; m->part |= part * ff_jx_pow[n]; m->dc |= dc * ff_jx_pow[n]; }
void ff_jx_pred(VC1Context *v, int sx, int sy, int at, int frac, int flags)
{
    JxWmvJob *const j = v->jx; JxWmvPred *const p = &j->pred[j->npred++]; const int size = flags & JX_WMV_4 ? 4 : flags & JX_WMV_8 ? 8 : 16; JxWmvRow *const r = &j->row[v->s.mb_y + j->cur_row]; int end = sy + size + 2 + (flags & JX_WMV_LINES ? size + 2 : 0);
    p->sx = sx; p->sy = sy; p->at = at; p->frac = frac; p->flags = flags; j->cur->npred++; end += end & -(flags & JX_WMV_CHROMA); if (v->field_mode) end += end + 2;     /* JX_WMV_CHROMA is 1 */
    if (!(flags & JX_WMV_SELF)) { int *const n = &r->need[!!(flags & JX_WMV_NEXT)]; if (end > *n) *n = end; if (*n < 1) *n = 1; }
}
/* Interlaced frames: what vc1_p_h_intfr_loop_filter, vc1_p_v_intfr_loop_filter and the interlaced branch of vc1_i_h / v_loop_filter decide. It depends on nothing but this macroblock, so it is written down at once */
void ff_jx_frame_filter(VC1Context *v, int intra)
{
    const MpegEncContext *const s = &v->s; JxWmvMb *const m = v->jx->cur; const int top = s->mb_y == s->start_mb_y, bottom = s->mb_y == s->end_mb_y - 1, right = s->mb_x == s->mb_width - 1, field = v->fieldtx_plane[s->mb_x + s->mb_y * s->mb_stride]; unsigned up = 0, side = 0; int t = v->ttblk[s->mb_x];
    if (intra) { up = (field ? 0 : 0xF0) | (bottom ? 0 : 0xF000); side = 0xF0 | (right ? 0 : 0xF000); m->frame.up = up; m->frame.side = side; m->frame.chroma[0] = m->frame.chroma[1] = (bottom ? 0 : 12) | (right ? 0 : 192); return; }
    for (int i = 0; i < 6; i++, t >>= 4) {
        const int tt = t & 15, h = tt == TT_4X4 || tt == TT_8X4, w = tt == TT_4X4 || tt == TT_4X8;
        if (i > 3) { m->frame.chroma[i - 4] = (bottom ? 0 : (!top && h ? 15 : 12)) | (w ? 48 : 0) | (right ? 0 : 192); continue; }
        if (field) { const unsigned u = i < 2 ? 1 << i : 4 << (i - 2), g = i < 2 ? 5 : 10; if (h) up |= u << 4; if (!bottom) up |= u << 12; if (w) side |= i & 1 ? g << 8 : g; if (!(i & 1)) side |= g << 4; else if (!right) side |= g << 12; }
        else { const unsigned u = i & 1 ? 10 : 5, g = i < 2 ? 3 : 12; if (i < 2) { if (h && !top) up |= u; up |= u << 4; } else if (!bottom) { if (h) up |= u << 8; up |= u << 12; } if (w) side |= i & 1 ? g << 8 : g; if (!(i & 1)) side |= g << 4; else if (!right) side |= g << 12; }
    }
    m->frame.up = up; m->frame.side = side;
}
/* Progressive P pictures and all fields with vectors: what vc1_p_h / _v_loop_filter and vc1_b_h / _v_intfi_loop_filter decide two rows later, here at once: the edges towards the left and the upper neighbour and those inside */
void ff_jx_marks(VC1Context *v)
{
    const MpegEncContext *const s = &v->s; JxWmvMb *const m = v->jx->cur; const int x = s->mb_x, st = s->mb_stride, all = s->pict_type == AV_PICTURE_TYPE_B, field = v->fcm == ILACE_FIELD, have_left = x > 0, have_top = !s->first_slice_line; const uint32_t *const cp = &v->cbp[x];
    const uint32_t c0 = cp[0], cl = have_left ? cp[-1] : 0, ct = have_top ? cp[-st] : 0; const unsigned in = all ? 0 : v->is_intra[x], il = have_left && !all ? v->is_intra[x - 1] : 0, it = have_top && !all ? v->is_intra[x - st] : 0; uint32_t t = v->ttblk[x];
    /* the neighbours of the six blocks, moved to the block's own place: 4 bits of coded parts, 1 bit of intra */
    const uint32_t nl = (c0 & 0x0F0F) << 4 | ((cl >> 4) & 0x0F0F) | (cl & 0xFF0000), nt = (c0 & 0xFF) << 8 | ((ct >> 8) & 0xFF) | (ct & 0xFF0000); const unsigned xl = (in & 5) << 1 | ((il >> 1) & 5) | (il & 48), xt = (in & 3) << 2 | ((it >> 2) & 3) | (it & 48);
    uint32_t l = nl | (c0 >> 1 & 0x555555), u = nt | (c0 >> 2 & 0x333333), c = c0; unsigned bl = in | xl, bt = in | xt;
    for (int b = 0; b < 6; b++, l >>= 4, u >>= 4, c >>= 4, t >>= 4, bl >>= 1, bt >>= 1) {
        unsigned f = 0; const int tt = t & 15; int i = s->block_index[b], left = have_left, top = have_top; uint32_t o = 0, a = 0, w = 0; if (b < 4) { left |= b & 1; top |= b >> 1; }
        if (all) { if (left) f = 3; if (top) f |= 12; if (tt == TT_4X4 || tt == TT_4X8) { const unsigned q = c | (c & 15) >> 1; f |= (q & 1) << 4 | (q & 4) << 3; } if (tt == TT_4X4 || tt == TT_8X4) { const unsigned q = c | (c & 15) >> 2; f |= (q & 3) << 6; } m->filter[b] = f; continue; }
        if (b < 4) { const int16_t (*const q)[2] = (const int16_t (*)[2])&s->cur_pic.motion_val[0][i += v->blocks_off]; memcpy(&o, q[0], 4); if (left) memcpy(&w, q[-1], 4); if (top) memcpy(&a, q[-s->b8_stride], 4); } else { memcpy(&o, v->luma_mv[x], 4); if (left) memcpy(&w, v->luma_mv[x - 1], 4); if (top) memcpy(&a, v->luma_mv[x - st], 4); i += v->mb_off; }
        if (left) { if ((bl & 1) || w != o || (field && v->mv_f[0][i] != v->mv_f[0][i - 1])) f = 3; else f = (l & 1) | (l & 4) >> 1; }
        if (top) { if ((bt & 1) || a != o || (field && v->mv_f[0][i] != v->mv_f[0][i - (b < 4 ? s->b8_stride : st)])) f |= 12; else f |= (u & 3) << 2; }
        if (tt == TT_4X4 || tt == TT_4X8) f |= (c & 3 ? 16 : 0) | (c & 12 ? 32 : 0); if (tt == TT_4X4 || tt == TT_8X4) f |= (c & 5 ? 64 : 0) | (c & 10 ? 128 : 0);
        m->filter[b] = f;
    }
}
static unsigned long long tick(void)
{
#if HAVE_BIGENDIAN
    return __builtin_ppc_get_timebase();
#else
    return 0;
#endif
}
void ff_jx_row(VC1Context *v)
{
    JxWmvJob *const j = v->jx; const int g = v->s.mb_y + j->cur_row;
    jx_os_lock(); if (g + 1 > j->rows_ready) j->rows_ready = g + 1; if (j->pic[2]->reference) __atomic_store_n(&j->pic[2]->jx_wmv_rows, v->field_mode ? 0 : g + 1, __ATOMIC_RELEASE); jx_os_wake(); jx_os_unlock();
}
void ff_jx_wait_next(VC1Context *v)                                         /* direct mode: vectors of the same row of the next reference */
{
    MPVPicture *const p = v->jx->pic[1]; unsigned long long t; if (!p || __atomic_load_n(&p->jx_wmv_rows, __ATOMIC_ACQUIRE) > v->s.mb_y + 1) return; t = tick();
    jx_os_lock(); while (p->jx_wmv_rows <= v->s.mb_y + 1 && p->jx_wmv_rows != INT_MAX) jx_os_sleep(); jx_wmv_busy[3] += tick() - t; jx_os_unlock();
}
/* ---- pixels of one row */
typedef struct Geo { uint8_t *d[3]; ptrdiff_t ls[3]; int fl[2], step[2], w[2], h[2]; } Geo;     /* luma, chroma: line, line of the frame or field, borders. Ready here, because a shift by a variable costs 16 cycles and stops both threads of the core */
static void geometry(const JxWmvJob *j, const JxWmvSeg *g, Geo *o) { const AVFrame *f = j->pic[2]->f; for (int p = 0; p < 3; p++) { o->d[p] = f->data[p] + (g->bottom ? f->linesize[p] : 0); o->ls[p] = (ptrdiff_t)f->linesize[p] << g->field; } }
static void borders(const JxWmvJob *j, const JxWmvSeg *g, const VC1Context *v, Geo *o) { for (int c = 0; c < 2; c++) { o->fl[c] = j->pic[2]->f->linesize[c]; o->step[c] = o->ls[c]; o->w[c] = v->s.h_edge_pos >> c; o->h[c] = v->s.v_edge_pos >> c >> g->field; } }
static const uint8_t *border(const VC1Context *v, const JxWmvSeg *g, int which, const uint8_t *ref, ptrdiff_t ls, int plane, const JxWmvPred *p, int x0, int y0, int w, int h, uint8_t *to, ptrdiff_t ts)     /* a copy with repeated borders, range reduction and compensation */
{
    const int hw = v->s.h_edge_pos >> !!plane, vh = v->s.v_edge_pos >> !!plane, step = p->flags & JX_WMV_LINES ? 2 : 1, bot = !!(p->flags & JX_WMV_BOTTOM), il = g->ref_interlaced[which]; uint8_t *d = to;
    for (int i = 0, y = y0; i < h; i++, y += step, d += ts) {
        int l, lut; if (g->field) { l = il ? 2 * av_clip(y, 0, (vh >> 1) - 1) + bot : av_clip(2 * y + bot, 0, vh - 1); lut = bot; } else { l = il ? av_clip(y >> 1, 0, (vh >> 1) - 1) * 2 + (y & 1) : av_clip(y, 0, vh - 1); lut = y & 1; }
        { const uint8_t *q = ref + l * ls; const uint8_t *t = g->comp[which] ? (plane ? g->lutuv[which] : g->luty[which])[lut] : NULL; int x = x0, k = 0, n; for (; k < w && x < 0; k++, x++) d[k] = q[0]; n = FFMIN(w - k, hw - x); if (n > 0) { memcpy(d + k, q + x, n); k += n; } for (; k < w; k++) d[k] = q[hw - 1];
          if (g->halved) for (k = 0; k < w; k++) d[k] = ((d[k] - 128) >> 1) + 128; if (t) for (k = 0; k < w; k++) d[k] = t[d[k]]; }
    }
    return to;
}
static void predict(const JxWmvJob *j, const JxWmvSeg *g, VC1Context *v, const Geo *o, const JxWmvPred *p, int mx, int my, uint8_t *scratch)
{
    const int which = p->flags & JX_WMV_SELF ? 2 : p->flags & JX_WMV_NEXT ? 1 : 0, chroma = p->flags & JX_WMV_CHROMA, avg = p->flags & JX_WMV_AVG, lines = !!(p->flags & JX_WMV_LINES), fx = p->frac & 3, fy = p->frac >> 2; const MPVPicture *r = j->pic[which]; const AVFrame *f; if (!r) return; f = r->f;
    if (!chroma) {
        const int size = p->flags & JX_WMV_8 ? 8 : 16, m = !g->bilinear; const ptrdiff_t fl = f->linesize[0], st = o->ls[0] << lines; uint8_t *d = o->d[0] + (my * 16 + (p->at >> 4)) * o->ls[0] + mx * 16 + (p->at & 15); const uint8_t *s;
        const int before = m, k = size + 1 + 2 * m, x0 = p->sx - before, y0 = p->sy - (before << lines), vh = v->s.v_edge_pos >> g->field;
        if (g->comp[which] || g->halved || x0 < 0 || y0 < 0 || x0 + k > v->s.h_edge_pos || y0 + ((k - 1) << lines) >= vh - (g->ref_interlaced[which] ? 1 : 0)) s = border(v, g, which, f->data[0], fl, 0, p, x0, y0, k, k, scratch, st) + before * (1 + st);
        else s = f->data[0] + (p->flags & JX_WMV_BOTTOM ? fl : 0) + p->sy * (fl << g->field) + p->sx;
        if (m) { const int q = fy << 2 | fx; (avg ? v->vc1dsp.avg_vc1_mspel_pixels_tab : v->vc1dsp.put_vc1_mspel_pixels_tab)[size == 8][q](d, s, st, g->rnd); }
        else { const int q = (fy & 2) | fx >> 1; if (avg) { if (g->rnd) v->s.hdsp.avg_no_rnd_pixels_tab[q](d, s, st, size); else v->s.hdsp.avg_pixels_tab[size == 8][q](d, s, st, size); } else (g->rnd ? v->s.hdsp.put_no_rnd_pixels_tab : v->s.hdsp.put_pixels_tab)[size == 8][q](d, s, st, size); }
        return;
    }
    for (int c = 1; c < 3; c++) {
        const int size = p->flags & JX_WMV_4 ? 4 : 8, k = size + 1, vh = v->s.v_edge_pos >> 1 >> g->field; const ptrdiff_t fl = f->linesize[c], st = o->ls[c] << lines; uint8_t *d = o->d[c] + (my * 8 + (p->at >> 4)) * o->ls[c] + mx * 8 + (p->at & 15); const uint8_t *s;
        if (g->comp[which] || g->halved || p->sx < 0 || p->sy < 0 || p->sx + k > v->s.h_edge_pos >> 1 || p->sy + ((k - 1) << lines) >= vh - (g->ref_interlaced[which] ? 1 : 0)) s = border(v, g, which, f->data[c], fl, c, p, p->sx, p->sy, k, k, scratch, st);
        else s = f->data[c] + (p->flags & JX_WMV_BOTTOM ? fl : 0) + p->sy * (fl << g->field) + p->sx;
        if (g->rnd) (avg ? v->vc1dsp.avg_no_rnd_vc1_chroma_pixels_tab : v->vc1dsp.put_no_rnd_vc1_chroma_pixels_tab)[size == 4](d, s, st, size, fx << 1, fy << 1); else (avg ? v->h264chroma.avg_h264_chroma_pixels_tab : v->h264chroma.put_h264_chroma_pixels_tab)[size == 4](d, s, st, size, fx << 1, fy << 1);
    }
}
#if JX_WMV_VMX
/* one macroblock for vc1_mb.h. Everything is read together there, so every copy with repeated borders gets a room of its own: 1536 bytes, steps of 32 */
enum { TILES = 8192, ROOM = 1536, OLD = TILES + 16 * ROOM };               /* the scratch memory of a thread: tiles, rooms, then what predict() uses */
_Static_assert(sizeof(void *) != 4 || (sizeof(JxWmvSrc) == 16 && sizeof(JxWmvTile) == 80), "vc1_mb.h");
static int whole(const JxWmvJob *j, const JxWmvSeg *g, const VC1Context *v, const Geo *o, const JxWmvMb *m, int x, int my, int last, uint8_t *scratch)
{
    JxWmvSrc src[16]; JxWmvTile a; const int n = m->npred; if (n > 16 || (!n && !m->intra)) return 0;
    for (int i = 0; i < n; i++) {
        const JxWmvPred *const p = &j->pred[m->pred + i]; JxWmvSrc *const s = &src[i]; const int which = p->flags & JX_WMV_SELF ? 2 : p->flags & JX_WMV_NEXT ? 1 : 0, c = p->flags & JX_WMV_CHROMA ? 1 : 0, lines = p->flags & JX_WMV_LINES, il = g->ref_interlaced[which], fl = o->fl[c], step = lines ? 2 * o->step[c] : o->step[c]; const AVFrame *const f = j->pic[which]->f;
        const int size = p->flags & JX_WMV_4 ? 4 : p->flags & JX_WMV_8 ? 8 : 16, b = !c && !g->bilinear, k = size + 1 + 2 * b, x0 = p->sx - b, y0 = lines ? p->sy - 2 * b : p->sy - b, tall = lines ? 2 * (k - 1) : k - 1;
        if (f->linesize[c] != fl || f->linesize[2] != f->linesize[1]) return 0;
        if (g->bilinear && g->rnd && !c && size == 8 && p->flags & JX_WMV_AVG) return 0;                /* FFmpeg draws 16 columns here */
        s->at = p->at; s->frac = p->frac; s->flags = p->flags & (JX_WMV_CHROMA | JX_WMV_8 | JX_WMV_4 | JX_WMV_AVG | JX_WMV_LINES); s->spare = 0;
        if (g->comp[which] || g->halved || x0 < 0 || y0 < 0 || x0 + k > o->w[c] || y0 + tall >= o->h[c] - il) {
            uint8_t *const q = scratch + TILES + i * ROOM; s->st = 32; s->s = border(v, g, which, f->data[c], fl, c, p, x0, y0, k, k, q, 32) + b * 33; s->s2 = c ? border(v, g, which, f->data[2], f->linesize[2], 2, p, x0, y0, k, k, q + ROOM / 2, 32) : NULL;
        } else { const ptrdiff_t to = (p->flags & JX_WMV_BOTTOM ? fl : 0) + p->sy * o->step[c] + p->sx; s->st = step; s->s = f->data[c] + to; s->s2 = c ? f->data[2] + to : NULL; }
    }
    a.src = src; a.nsrc = n; a.coded = m->coded; a.intra = m->intra; a.type = m->type; a.part = m->part; a.dc = m->dc; a.blk = &j->blk[m->blk]; a.bilinear = g->bilinear; a.rnd = g->rnd; a.put = !g->smooth && !g->halved; a.offset = g->offset; a.fieldtx = m->fieldtx;
    a.y = o->d[0] + my * 16 * o->ls[0] + x * 16; a.cb = o->d[1] + my * 8 * o->ls[1] + x * 8; a.cr = o->d[2] + my * 8 * o->ls[2] + x * 8; a.ys = o->ls[0]; a.cs = o->ls[1]; a.x = x; a.last = last; jxv_wmv_mb(scratch, &a); return 1;
}
#endif
static uint8_t *place(const Geo *o, const JxWmvMb *m, int mx, int my, int i, ptrdiff_t *st)
{
    if (i > 3) { *st = o->ls[i - 3]; return o->d[i - 3] + my * 8 * o->ls[i - 3] + mx * 8; } *st = o->ls[0] << m->fieldtx; return o->d[0] + (my * 16 + (m->fieldtx ? i >> 1 : (i & 2) * 4)) * o->ls[0] + mx * 16 + (i & 1) * 8;
}
static void put(const JxWmvJob *j, const JxWmvSeg *g, const VC1Context *v, const Geo *o, const JxWmvMb *m, int mx, int my)
{
    if (m->intra) for (int i = 0; i < 6; i++) if (m->intra >> i & 1) { ptrdiff_t st; uint8_t *d = place(o, m, mx, my, i, &st); int16_t *b = j->blk[jx_wmv_blk(m, i)];
        if (g->halved) { if (g->offset) for (int k = 0; k < 64; k++) b[k] *= 2; else for (int k = 0; k < 64; k++) b[k] = (b[k] - 64) * 2; } if (g->offset) v->s.idsp.put_signed_pixels_clamped(b, d, st); else v->s.idsp.put_pixels_clamped(b, d, st); }
}
static void left_edges(const JxWmvJob *j, const VC1Context *v, const JxWmvMb *m, int intfr)
{
    const unsigned f = m->smooth & 63; const int R = intfr && m->fieldtx, L = intfr && (f & 21) && m[-1].fieldtx, ls = L ^ R ? 16 - 8 * L : 8, rs = L ^ R ? 16 - 8 * R : 8;     /* no edge to the left: there may be no macroblock */
#define BL(q, n) j->blk[jx_wmv_blk(q, n)]
    if (L ^ R && f & 5) {                                                   /* one side in fields, the other in lines: the latter goes through two blocks, one above the other */
        LOCAL_ALIGNED_16(int16_t, a, [128]); LOCAL_ALIGNED_16(int16_t, b, [128]); memcpy(a, BL(m - 1, 1), 128); memcpy(a + 64, BL(m - 1, 3), 128); memcpy(b, BL(m, 0), 128); memcpy(b + 64, BL(m, 2), 128);
        if (f & 1) v->vc1dsp.vc1_h_s_overlap(a, b, ls, rs, 0); if (f & 4) v->vc1dsp.vc1_h_s_overlap(R ? a + 8 : a + 64, L ? b + 8 : b + 64, ls, rs, 2);
        memcpy(BL(m - 1, 1), a, 128); memcpy(BL(m - 1, 3), a + 64, 128); memcpy(BL(m, 0), b, 128); memcpy(BL(m, 2), b + 64, 128);
    } else {
        if (f & 1) v->vc1dsp.vc1_h_s_overlap(BL(m - 1, 1), BL(m, 0), 8, 8, L ? 0 : 1); if (f & 4) v->vc1dsp.vc1_h_s_overlap(BL(m - 1, 3), BL(m, 2), 8, 8, L ? 2 : 1);
    }
    if (f & 2) v->vc1dsp.vc1_h_s_overlap(BL(m, 0), BL(m, 1), 8, 8, R ? 0 : 1); if (f & 8) v->vc1dsp.vc1_h_s_overlap(BL(m, 2), BL(m, 3), 8, 8, R ? 2 : 1);
    if (f & 16) v->vc1dsp.vc1_h_s_overlap(BL(m - 1, 4), BL(m, 4), 8, 8, 1); if (f & 32) v->vc1dsp.vc1_h_s_overlap(BL(m - 1, 5), BL(m, 5), 8, 8, 1);
}
/* A row of a reference is read from left to right: every macroblock asks for two of the 16 lines, 128 bytes further on, so that all are there when the next cache line begins (as in MPEG-2) */
static void ahead(const JxWmvJob *j, const JxWmvSeg *g, const Geo *o, const JxWmvPred *p, int x)
{
#if HAVE_BIGENDIAN
    const AVFrame *f = j->pic[p->flags & JX_WMV_SELF ? 2 : p->flags & JX_WMV_NEXT ? 1 : 0]->f; const int c = p->flags & JX_WMV_CHROMA ? 1 : 0, bot = p->flags & JX_WMV_BOTTOM ? 1 : 0; const ptrdiff_t fl = (ptrdiff_t)f->linesize[c] << g->field; int y = p->sy + (c ? x & 7 : (x & 7) * 2); if (y < 0) y = 0;
    { const uint8_t *q = f->data[c] + bot * f->linesize[c] + y * fl + p->sx + (c ? 64 : 128); __asm__ volatile("dcbt 0,%0" : : "r"(q)); if (!c) __asm__ volatile("dcbt 0,%0" : : "r"(q + fl)); else __asm__ volatile("dcbt 0,%0" : : "r"(q + (f->data[2] - f->data[1]))); }
#endif
}
static void row(const JxWmvJob *j, int gr, uint8_t *scratch)
{
    if (j->row[gr].seg == NOBODY) return;
    {
    const JxWmvRow *const r = &j->row[gr]; const JxWmvSeg *const g = &j->seg[r->seg]; VC1Context *const v = j->ctx[r->seg]; const int w = v->s.mb_width, my = gr - g->base; const JxWmvMb *m = &j->mb[gr * w]; Geo o; geometry(j, g, &o); borders(j, g, v, &o);
    if (g->copy) { if (j->pic[0]) for (int p = 0; p < 3; p++) { const AVFrame *f = j->pic[0]->f; const int n = p ? 8 : 16; memcpy(o.d[p] + my * n * o.ls[p], f->data[p] + my * n * o.ls[p], (p ? 8 : 16) * w + 0); for (int y = 1; y < n; y++) memcpy(o.d[p] + (my * n + y) * o.ls[p], f->data[p] + (my * n + y) * o.ls[p], n * w); } return; }
#if JX_WMV_VMX
    const int tiles = JX_WMV_ON(32768) && g->wide && v->vc1dsp.vc1_inv_trans_8x8 == jxv_wmv_t88 && o.ls[1] == o.ls[2]; uint8_t *const all = scratch; scratch += OLD;
#endif
    const int now = !g->smooth && !g->halved;                               /* intra blocks go into the picture at once; else after the end of the row */
    for (int x = 0; x < w; x++, m++) {
#if JX_WMV_VMX
        if (tiles && whole(j, g, v, &o, m, x, my, x == w - 1, all)) continue;
#endif
        if (JX_WMV_ON(8192)) { for (int i = 0; i < m->npred; i++) { const JxWmvPred *p = &j->pred[m->pred + i]; if (!(p->flags & (JX_WMV_4 | JX_WMV_8)) || p->flags & JX_WMV_CHROMA ? !(p->flags & JX_WMV_4) : !(p->at & 8)) ahead(j, g, &o, p, x); }
#if HAVE_BIGENDIAN
            if (m->coded | m->intra) { const int16_t *b = j->blk[m->blk + 6]; for (int i = 0; i < jx_wmv_bits6(m->coded | m->intra); i++, b += 64) __asm__ volatile("dcbt 0,%0" : : "r"(b)); }
#endif
        }
        for (int i = 0; i < m->npred; i++) predict(j, g, v, &o, &j->pred[m->pred + i], x, my, scratch);
        if (m->coded | m->intra) { int16_t (*b)[64] = &j->blk[m->blk];
            for (int i = 0; i < 6; i++) {
                if (m->intra >> i & 1) { v->vc1dsp.vc1_inv_trans_8x8(*b++); continue; } if (!(m->coded >> i & 1)) continue;
                { ptrdiff_t st; uint8_t *d = place(&o, m, x, my, i, &st); const int part = m->part >> 4 * i & 15, dc = m->dc >> 4 * i & 15; int16_t *q = *b++;
                    switch (m->type >> 4 * i & 15) {
                    case 0: if (dc) v->vc1dsp.vc1_inv_trans_8x8_dc(d, st, q); else {
#if JX_WMV_VMX
                        if (v->vc1dsp.vc1_inv_trans_8x8 == jxv_wmv_t88) { jxv_wmv_add[0](d, st, q); break; }
#endif
                        v->vc1dsp.vc1_inv_trans_8x8(q); v->s.idsp.add_pixels_clamped(q, d, st); } break;
                    case 1: if (part & 8) (dc & 8 ? v->vc1dsp.vc1_inv_trans_8x4_dc : v->vc1dsp.vc1_inv_trans_8x4)(d, st, q); if (part & 1) (dc & 1 ? v->vc1dsp.vc1_inv_trans_8x4_dc : v->vc1dsp.vc1_inv_trans_8x4)(d + 4 * st, st, q + 32); break;
                    case 2: if (part & 8) (dc & 8 ? v->vc1dsp.vc1_inv_trans_4x8_dc : v->vc1dsp.vc1_inv_trans_4x8)(d, st, q); if (part & 1) (dc & 1 ? v->vc1dsp.vc1_inv_trans_4x8_dc : v->vc1dsp.vc1_inv_trans_4x8)(d + 4, st, q + 4); break;
                    default: for (int k = 0; k < 4; k++) if (part & 8 >> k) (dc & 8 >> k ? v->vc1dsp.vc1_inv_trans_4x4_dc : v->vc1dsp.vc1_inv_trans_4x4)(d + (k & 1) * 4 + (k & 2) * 2 * st, st, q + (k & 1) * 4 + (k & 2) * 16); } } } }
        if (now) put(j, g, v, &o, m, x, my);
    }
#if JX_WMV_VMX
    if (tiles) jxv_wmv_flush(all);
#endif
    if (!now && !g->smooth) { m = &j->mb[gr * w]; for (int x = 0; x < w; x++) put(j, g, v, &o, m + x, x, my); }
    if (g->smooth) { m = &j->mb[gr * w]; for (int x = 0; x < w; x++) if (m[x].smooth & 63) left_edges(j, v, m + x, g->interlaced); if (g->interlaced) for (int x = 0; x < w; x++) put(j, g, v, &o, m + x, x, my); }
    }
}
/* ---- what has to go row after row */
static void upper_edges(const JxWmvJob *j, const VC1Context *v, const JxWmvMb *m, int w)
{
    const unsigned f = m->smooth >> 6; const JxWmvMb *t = m - w; if (f & 1) v->vc1dsp.vc1_v_s_overlap(BL(t, 2), BL(m, 0)); if (f & 2) v->vc1dsp.vc1_v_s_overlap(BL(t, 3), BL(m, 1)); if (f & 4) v->vc1dsp.vc1_v_s_overlap(BL(m, 0), BL(m, 2)); if (f & 8) v->vc1dsp.vc1_v_s_overlap(BL(m, 1), BL(m, 3));
    if (f & 16) v->vc1dsp.vc1_v_s_overlap(BL(t, 4), BL(m, 4)); if (f & 32) v->vc1dsp.vc1_v_s_overlap(BL(t, 5), BL(m, 5));
}
#define UP(f, d, st, sh) { const unsigned q = (f) >> (sh); if ((q & 3) == 3) V8(d, st, pq); else { if (q & 2) V4(d, st, pq); if (q & 1) V4((d) + 4, st, pq); } }
#define SIDE(f, d, st, sh) { const unsigned q = (f) >> (sh); if ((q & 3) == 3) H8(d, st, pq); else { if (q & 2) H4(d, st, pq); if (q & 1) H4((d) + 4 * (st), st, pq); } }
#define V4 v->vc1dsp.vc1_v_loop_filter4
#define V8 v->vc1dsp.vc1_v_loop_filter8
#define H4 v->vc1dsp.vc1_h_loop_filter4
#define H8 v->vc1dsp.vc1_h_loop_filter8
static void side_edges(const JxWmvJob *j, const JxWmvSeg *g, const VC1Context *v, const Geo *o, int my)
{
    const int w = v->s.mb_width, pq = g->pq; const ptrdiff_t ls = o->ls[0]; uint8_t *y = o->d[0] + my * 16 * ls, *c[2] = { o->d[1] + my * 8 * o->ls[1], o->d[2] + my * 8 * o->ls[2] }; const JxWmvMb *m = &j->mb[(my + g->base) * w];
#if JX_WMV_VMX
    if (JX_WMV_ON(4096) && g->wide) { jxv_wmv_side(y, c[0], c[1], ls, o->ls[1], m, w, pq, g->filter); return; }
#endif
    if (g->filter == 3) { for (int x = 0; x < w; x++) for (int e = 0; e < 4; e++) { for (int q = 0; q < 4; q++) if (m[x].frame.side >> (4 * e + q) & 1) H4(y + 16 * x + 4 * e + 4 + ((q & 1) + (q >> 1) * 8) * ls, 2 * ls, pq); if (e < 2) for (int k = 0; k < 2; k++) for (int q = 0; q < 2; q++) if (m[x].frame.chroma[k] >> (4 + 2 * e + q) & 1) H4(c[k] + 8 * x + 4 * e + 4 + q * o->ls[k + 1], 2 * o->ls[k + 1], pq); } return; }
    if (g->filter == 1) { for (int x = 0; x < w; x++) { if (x) v->vc1dsp.vc1_h_loop_filter16(y + 16 * x, ls, pq); v->vc1dsp.vc1_h_loop_filter16(y + 16 * x + 8, ls, pq); if (x) { H8(c[0] + 8 * x, o->ls[1], pq); H8(c[1] + 8 * x, o->ls[2], pq); } } return; }
    for (int x = 0; x < w; x++) for (int i = 0; i < 4; i++) if (m[x].filter[i] & 3) SIDE(m[x].filter[i], y + 16 * x + (i & 1) * 8 + (i & 2) * 4 * ls, ls, 0)
    for (int x = 0; x < w; x++) for (int i = 0; i < 4; i++) if (m[x].filter[i] & 48) SIDE(m[x].filter[i], y + 16 * x + (i & 1) * 8 + (i & 2) * 4 * ls + 4, ls, 4)
    for (int k = 0; k < 2; k++) { const ptrdiff_t cs = o->ls[k + 1]; for (int x = 0; x < w; x++) if (m[x].filter[4 + k] & 3) SIDE(m[x].filter[4 + k], c[k] + 8 * x, cs, 0) for (int x = 0; x < w; x++) if (m[x].filter[4 + k] & 48) SIDE(m[x].filter[4 + k], c[k] + 8 * x + 4, cs, 4) }
}
/* the console's own filter for whole rows, progressive and field: does the side edges of the row above too */
static int joined(const JxWmvSeg *g) { return JX_WMV_ON(16384) && g->wide && (g->filter == 1 || g->filter == 2); }
static void filter_row(const JxWmvJob *j, const JxWmvSeg *g, const VC1Context *v, const Geo *o, int my)     /* horizontal edges of this row and the last middle line of the row above (interlaced: of this row down to the border of the next) */
{
    const int w = v->s.mb_width, pq = g->pq, first = my == g->start, last = my == g->end - 1; const ptrdiff_t ls = o->ls[0]; uint8_t *y = o->d[0] + my * 16 * ls, *c[2] = { o->d[1] + my * 8 * o->ls[1], o->d[2] + my * 8 * o->ls[2] }; const JxWmvMb *m = &j->mb[(my + g->base) * w], *t = m - w;
#if JX_WMV_VMX
    if (joined(g)) { jxv_wmv_lf_row(y, c[0], c[1], ls, o->ls[1], w, m, pq, g->filter, first, last); return; }
    if (JX_WMV_ON(4096) && g->wide) { jxv_wmv_up(y, c[0], c[1], ls, o->ls[1], m, w, pq, g->filter, first, last); return; }
#endif
    if (g->filter == 3) { for (int x = 0; x < w; x++) for (int e = 0; e < 4; e++) { for (int q = 0; q < 4; q++) if (m[x].frame.up >> (4 * e + q) & 1) V8(y + 16 * x + (q & 1) * 8 + (4 * e + 4 + (q >> 1)) * ls, 2 * ls, pq); if (e < 2) for (int k = 0; k < 2; k++) for (int q = 0; q < 2; q++) if (m[x].frame.chroma[k] >> (2 * e + q) & 1) V8(c[k] + 8 * x + (4 * e + 4 + q) * o->ls[k + 1], 2 * o->ls[k + 1], pq); } return; }
    if (g->filter == 1) { for (int x = 0; x < w; x++) { if (!first) { v->vc1dsp.vc1_v_loop_filter16(y + 16 * x, ls, pq); V8(c[0] + 8 * x, o->ls[1], pq); V8(c[1] + 8 * x, o->ls[2], pq); } v->vc1dsp.vc1_v_loop_filter16(y + 16 * x + 8 * ls, ls, pq); } }
    else {
        for (int x = 0; x < w; x++) { if (m[x].filter[0] & 12) UP(m[x].filter[0], y + 16 * x, ls, 2) if (m[x].filter[1] & 12) UP(m[x].filter[1], y + 16 * x + 8, ls, 2) if (m[x].filter[2] & 12) UP(m[x].filter[2], y + 16 * x + 8 * ls, ls, 2) if (m[x].filter[3] & 12) UP(m[x].filter[3], y + 16 * x + 8 + 8 * ls, ls, 2) }
        if (!first) for (int x = 0; x < w; x++) for (int i = 2; i < 4; i++) if (t[x].filter[i] & 192) UP(t[x].filter[i], y + 16 * x + (i & 1) * 8 - 4 * ls, ls, 6)
        for (int x = 0; x < w; x++) for (int i = 0; i < (last ? 4 : 2); i++) if (m[x].filter[i] & 192) UP(m[x].filter[i], y + 16 * x + (i & 1) * 8 + ((i & 2) * 4 + 4) * ls, ls, 6)
        for (int k = 0; k < 2; k++) { const ptrdiff_t cs = o->ls[k + 1]; for (int x = 0; x < w; x++) if (m[x].filter[4 + k] & 12) UP(m[x].filter[4 + k], c[k] + 8 * x, cs, 2)
            if (!first) for (int x = 0; x < w; x++) if (t[x].filter[4 + k] & 192) UP(t[x].filter[4 + k], c[k] + 8 * x - 4 * cs, cs, 6) if (last) for (int x = 0; x < w; x++) if (m[x].filter[4 + k] & 192) UP(m[x].filter[4 + k], c[k] + 8 * x + 4 * cs, cs, 6) }
    }
}
static int chain_row(JxWmvJob *j, int gr)                                      /* returns up to which row the side edges may be filtered now */
{
    if (j->row[gr].seg == NOBODY) return gr + 1;
    {
    const JxWmvRow *const r = &j->row[gr]; const JxWmvSeg *const g = &j->seg[r->seg]; VC1Context *const v = j->ctx[r->seg]; const int w = v->s.mb_width, my = gr - g->base, first = my == g->start, last = my == g->end - 1, late = g->smooth && !g->interlaced; int end; Geo o; geometry(j, g, &o);
    if (late) { const JxWmvMb *m = &j->mb[gr * w]; for (int x = 0; x < w; x++) if (m[x].smooth >> 6) upper_edges(j, v, m + x, w); if (!first) for (int x = 0; x < w; x++) put(j, g, v, &o, m + x - w, x, my - 1); if (last) for (int x = 0; x < w; x++) put(j, g, v, &o, m + x, x, my); }
    if (first) j->up = my; end = last ? g->end : my + 1 - late - (g->filter == 3); if (!g->filter) return g->base + end; for (; j->up < end; j->up++) filter_row(j, g, v, &o, j->up); return g->base + (last ? g->end : FFMAX(j->up - 1, g->start));
    }
}
static void side_row(const JxWmvJob *j, int gr) { if (j->row[gr].seg == NOBODY) return; const JxWmvRow *const r = &j->row[gr]; const JxWmvSeg *const g = &j->seg[r->seg]; Geo o; geometry(j, g, &o); side_edges(j, g, j->ctx[r->seg], &o, gr - g->base); }
static int no_sides(const JxWmvJob *j, int gr) { const int s = j->row[gr].seg; return s == NOBODY || !j->seg[s].filter || joined(&j->seg[s]); }
static void advance(JxWmvJob *j)                                               /* under the lock: rows without filter are finished at once; tell others how far the picture is */
{
    while (j->side_next < j->side_ready && no_sides(j, j->side_next)) j->row[j->side_next++].side = 1; while (j->finished < j->rows && j->row[j->finished].side) j->finished++;
    if (!j->seg[0].field && 16 * j->finished > j->pic[2]->jx_wmv_lines) j->pic[2]->jx_wmv_lines = 16 * j->finished;
}
/* ---- the GPU's side. A picture for the GPU has no samples in FFmpeg's frame: all of them share one buffer that nobody reads (p->fake) */
void jx_os_yield(void); extern int jx_vc1_gpu; static JxWmvPipe *the; enum { PARTS = 8 };

#if HAVE_BIGENDIAN
static double ms(void) { return tick() / 49875.0; }
#else
#include "libavutil/time.h"
static double ms(void) { return av_gettime_relative() / 1000.0; }
#endif
 static void patience(JxWmvPipe *p, double t0); static JxWmvJob *undecided(JxWmvPipe *p);
static void drop(JxWmvHolder *h) { if (!__atomic_sub_fetch(&h->refs, 1, __ATOMIC_ACQ_REL)) { vc1gpu_close(h->g); av_free(h); } }
static char the_mark;                                                       /* f->buf[3] with this is a slot; f->opaque_ref stays the program's */
static void slot_free(void *o, uint8_t *d) { JxWmvGpuPic *q = (JxWmvGpuPic *)d; (void)o; jx_os_lock(); vc1gpu_give(q->h->g, q->slot); jx_os_wake(); jx_os_unlock(); drop(q->h); av_free(q); }
int ff_jx_on_gpu(const AVFrame *f, Vc1Gpu **g, int *slot) { const JxWmvGpuPic *q; if (!f->buf[3] || av_buffer_get_opaque(f->buf[3]) != &the_mark) return 0; q = (const JxWmvGpuPic *)f->buf[3]->data; if (!q->drawn) return 0; *g = q->h->g; *slot = q->slot; return 1; }
static int get_buffer(AVCodecContext *c, AVFrame *f, int flags)
{
    JxWmvPipe *const p = ((VC1Context *)c->priv_data)->jx_wmv_pipe; int r; if (!p) return AVERROR_BUG; if (!p->gpu) return p->get(c, f, flags);
    if (!p->fake->buf[0]) { p->fake->width = f->width; p->fake->height = f->height; p->fake->format = f->format; if ((r = p->get(c, p->fake, flags)) < 0) return r; }
    for (int i = 0; i < 3; i++) { if (p->fake->buf[i] && !(f->buf[i] = av_buffer_ref(p->fake->buf[i]))) return AVERROR(ENOMEM); f->data[i] = p->fake->data[i]; f->linesize[i] = p->fake->linesize[i]; } f->extended_data = f->data; return 0;
}
static int is_fake(const JxWmvPipe *p, const MPVPicture *q) { return q && p->fake && p->fake->data[0] && q->f->data[0] == p->fake->data[0]; }
static int real_(JxWmvPipe *p, MPVPicture *q)                                   /* memory of its own; samples from the GPU if they are there. Without the lock */
{
    AVFrame *t; int r; if (!is_fake(p, q)) return 0; if (!(t = av_frame_alloc())) return AVERROR(ENOMEM); t->width = p->fake->width; t->height = p->fake->height; t->format = p->fake->format; if ((r = p->get(p->v->s.avctx, t, 0)) < 0) { av_frame_free(&t); return r; }
    if (q->jx_wmv_pic && q->jx_wmv_pic->drawn) r = vc1gpu_read(p->hold->g, q->jx_wmv_pic->slot, t->data[0], t->linesize[0], t->data[1], t->data[2], t->linesize[1]) ? AVERROR_EXTERNAL : 0;
    else if (q->dummy) for (int i = 0; i < 3; i++) for (int y = 0; y < p->h * (i ? 8 : 16); y++) memset(t->data[i] + y * t->linesize[i], 0x80, p->w * (i ? 8 : 16));
    jx_os_lock(); for (int i = 0; i < 3; i++) { AVBufferRef *b = q->f->buf[i]; q->f->buf[i] = t->buf[i]; t->buf[i] = b; q->f->data[i] = t->data[i]; q->f->linesize[i] = t->linesize[i]; }      /* in one go: the decoder's thread may be looking at this picture (ff_mpv_frame_start, ff_jx_pop); buf[] is never empty */
    if (q->jx_wmv_pic && q->jx_wmv_pic->drawn) q->jx_wmv_lines = INT_MAX; jx_os_unlock(); av_frame_free(&t); return r;
}
static int real(JxWmvPipe *p, MPVPicture *q)                                    /* no memory: a picture the GPU has drawn counts as finished all the same, or the CPU's pictures wait for it for ever; it stays the shared buffer, and the next picture that needs it tries again */
{
    const int r = real_(p, q); if (r < 0 && q->jx_wmv_pic && q->jx_wmv_pic->drawn) { jx_os_lock(); q->jx_wmv_lines = INT_MAX; jx_os_wake(); jx_os_unlock(); } return r;
}
static int attach(JxWmvPipe *p, MPVPicture *q)                                 /* a slot for a new picture; the lock is not held */
{
    JxWmvGpuPic *g; int s = -1; double t0; if (!q || q->jx_wmv_pic) return 0; if (!(g = av_mallocz(sizeof *g))) return AVERROR(ENOMEM); jx_os_lock(); t0 = ms(); while ((s = vc1gpu_take(p->hold->g)) < 0 && p->gpu) { if (ms() - t0 > 1000 && !undecided(p)) { p->gpu = 0; jx_os_wake(); break; }      /* the program holds more frames than it said (jx_wmv_gpu_more) */ patience(p, t0); } jx_os_unlock(); if (s < 0) { av_free(g); return 0; }
    g->h = p->hold; g->slot = s; __atomic_add_fetch(&g->h->refs, 1, __ATOMIC_ACQ_REL); if (!(q->f->buf[3] = av_buffer_create((uint8_t *)g, sizeof *g, slot_free, &the_mark, 0))) { slot_free(NULL, (uint8_t *)g); return AVERROR(ENOMEM); } q->jx_wmv_pic = g; return 0;
}
int jx_vc1_dead;      /* the GPU has hung once: no film goes there any more */
static void landed(JxWmvPipe *p)                                               /* jobs the GPU is through with; also those of a GPU that hangs */
{
    int did = 0; for (int i = 0; i < p->n; i++) if (p->job[i].state == 5 && (!vc1gpu_busy(p->hold->g, i) || ms() - p->job[i].sent > 3000)) { if (vc1gpu_busy(p->hold->g, i)) p->dead = jx_vc1_dead = 1;      /* the display thread has to hear of it, though the job is free again */ p->job[i].state = 0, did = 1; } if (did) jx_os_wake();
}
/* The decoder's thread waits, since t0. Nobody may be pumping (a jump, a menu, a program that waits for us): after a second the film goes on on the CPU, which needs nobody */
static void patience(JxWmvPipe *p, double t0)
{
    int out = 0; if (!p->hold) { jx_os_sleep(); return; } landed(p); for (int i = 0; i < p->n; i++) out |= p->job[i].state == 5; if (!p->gpu && !out) { jx_os_sleep(); return; }
    if (p->gpu && !p->pumping && ms() - FFMAX(t0, p->pumped) > 1000) { p->gpu = 0; jx_os_wake(); } jx_os_unlock(); jx_os_yield(); jx_os_lock();
}
/* After a fault, when every thread of ours has ended: the display thread gives back what the GPU way holds. 0 = the GPU still reads it, nothing may be freed */
int ff_jx_wreck(void);
int ff_jx_wreck(void)
{
    const double t = ms(); Vc1Gpu *g = the && the->hold ? the->hold->g : NULL; int n = the ? the->n : 0;
    if (g) for (int i = 0; i < n; i++) while (vc1gpu_busy(g, i)) { if (ms() - t > 3000) return 0; jx_os_yield(); }
    the = NULL; if (g) vc1gpu_close(g); return 1;
}
void ff_jx_abort(void) { jx_os_lock(); if (the && the->gpu) { the->gpu = 0; jx_os_wake(); } jx_os_unlock(); }
static int is_wide(const AVFrame *f) { return !(((uintptr_t)f->data[0] | (uintptr_t)f->data[1] | (uintptr_t)f->data[2] | f->linesize[0] | f->linesize[1] | f->linesize[2]) & 15); }     /* as records.h says; the memory is new */
static void same_data(MPVWorkPicture *w, const MPVPicture *q) { if (q && w->ptr == q) for (int i = 0; i < 3; i++) w->data[i] = q->f->data[i]; }
static void change(JxWmvJob *j)                                                /* this picture is the CPU's: its references come back, all three get memory. Without the lock */
{
    JxWmvPipe *const p = j->pipe; const double t = ms(); int back = 0; if (!p->told && !p->quit) { p->told = 1; av_log(p->v->s.avctx, AV_LOG_ERROR, "VC-1 changes from the GPU to the CPU at picture %d: %s\n", (int)j->seq + 1, j->seg[0].field ? "the first of two fields" : j->seg[0].interlaced ? "the first interlaced frame" : j->failed ? "it is damaged" : j->gpu < 0 ? "the GPU cannot do this one or refused it" : "nobody gave pictures to the GPU for a second, or the program stopped it"); } if (!jx_wmv_gpu_change_kind) jx_wmv_gpu_change_kind = j->ctx[0]->s.pict_type | (j->seg[0].field ? 16 : j->seg[0].interlaced ? 32 : 0); for (int i = 0; i < 3; i++) { back += j->pic[i] && is_fake(p, j->pic[i]) && j->pic[i]->jx_wmv_pic && j->pic[i]->jx_wmv_pic->drawn; if (j->pic[i] && real(p, j->pic[i]) < 0) av_log(NULL, AV_LOG_ERROR, "jx: no memory for the change to the CPU\n"); }
    for (int i = 0; i < j->nseg; i++) { MpegEncContext *s = &j->ctx[i]->s; same_data(&s->last_pic, j->pic[0]); same_data(&s->next_pic, j->pic[1]); same_data(&s->cur_pic, j->pic[2]); if (j->pic[2]) j->seg[i].wide = is_wide(j->pic[2]->f); }
    if (back) { jx_wmv_gpu_changes += back; jx_wmv_gpu_change_ms += ms() - t; }
}
static JxWmvJob *undecided(JxWmvPipe *p) { JxWmvJob *f = NULL; for (int i = 0; i < p->n; i++) { JxWmvJob *j = &p->job[i]; if (j->state >= 2 && j->state < 5 && j->gpu && (!f || j->seq < f->seq)) f = j; } return f; }     /* the oldest picture that is neither drawn nor the CPU's */
/* ---- workers. Everything below "lock" holds the lock */
static int complete(const MPVPicture *p) { return !p || p->jx_wmv_lines == INT_MAX; }
static int lines_there(const MPVPicture *p, int need) { return !need || !p || p->jx_wmv_lines == INT_MAX || (p->jx_wmv_ok && p->jx_wmv_lines >= FFMIN(need, p->jx_wmv_height)); }
static void release(JxWmvJob *j) { for (int i = 0; i < 3; i++) av_refstruct_unref(&j->pic[i]); for (int i = 0; i < j->nown; i++) av_freep(&j->own[i]); j->nown = 0; }
static void parse(JxWmvJob *j)
{
    int bad = 0, gaps = j->dropped; const unsigned long long t = tick(); memset(j->mb, 0, sizeof(*j->mb) * j->pipe->w * j->rows); memset(j->row, 0, sizeof(*j->row) * j->rows); j->npred = j->nblk = 0;
    for (int i = 0; i < j->nseg; i++) {
        VC1Context *const v = j->ctx[i]; const JxWmvSeg *const g = &j->seg[i]; v->jx = j; j->cur_row = g->base; if (i) { const VC1Context *u = j->ctx[i - 1]; atomic_store(&v->s.er.error_count, atomic_load(&((VC1Context *)u)->s.er.error_count)); v->s.er.error_occurred = u->s.er.error_occurred; }
        for (int r = g->start; r < g->end; r++) { JxWmvRow *q = &j->row[r + g->base]; q->seg = i; if (g->copy) q->need[0] = 16 * (r + 1); }
        if (j->gpu && j->rows_ready < g->start + g->base) gaps = 1; for (int r = j->rows_ready; r < g->start + g->base; r++) j->row[r].seg = NOBODY;
        ff_vc1_decode_blocks(v); bad |= v->s.er.error_occurred;
        jx_os_lock(); if (j->rows_ready < g->end + g->base) j->rows_ready = g->end + g->base; jx_os_wake(); jx_os_unlock();
    }
    if (jx_wmv_sw & 1024) {                                                     /* only a measurement: the lists the GPU would need, without and with sorting the blocks */
        static int trace; const int type = j->ctx[0]->s.pict_type == AV_PICTURE_TYPE_B ? 2 : j->ctx[0]->s.pict_type == AV_PICTURE_TYPE_P; unsigned long long a = tick(), b; const int none = ff_jx_lists(j, 0); b = tick();
        if (!none) { ff_jx_lists(j, 1); jx_wmv_list_time[0][type] += b - a; jx_wmv_list_time[1][type] += tick() - b; jx_wmv_list_pictures[type]++; jx_wmv_list_bytes[type] += ff_jx_lists_count.bytes >> 10; }
        if (!none && (jx_wmv_sw & 2048)) { const JxWmvListCount *q = &ff_jx_lists_count; av_log(NULL, AV_LOG_ERROR, "%d %c blocks %d, vertices %d + %d, draws %d, filter %d+%d %d+%d %d+%d %d+%d, %d KB\n", trace++, "IPB"[type], q->blocks, q->luma, q->chroma, q->draws, q->filter[0], q->filter[1], q->filter[2], q->filter[3], q->filter[4], q->filter[5], q->filter[6], q->filter[7], q->bytes >> 10); }
    }
    { const VC1Context *const v = j->ctx[j->nseg - 1]; if (!v->field_mode && atomic_load(&((VC1Context *)v)->s.er.error_count)) gaps = 1; }      /* macroblocks nobody has reported: FFmpeg conceals them too */
    jx_os_lock(); if (j->gpu && j->rows_ready < j->rows) gaps = 1; for (int r = j->rows_ready; r < j->rows; r++) j->row[r].seg = NOBODY; j->rows_ready = j->rows; j->error = bad; j->failed = bad | gaps; j->pic[2]->jx_wmv_ok = !j->failed; __atomic_store_n(&j->pic[2]->jx_wmv_rows, INT_MAX, __ATOMIC_RELEASE); j->state = 4; j->pipe->parsers--; jx_wmv_busy[0] += tick() - t; jx_os_wake(); jx_os_unlock();
}
enum { NONE, PARSE, ROW, CHAIN, SIDE, FINAL, COUNT, MERGE, FILL, CHANGE };
static int done_or_self(const JxWmvJob *j, int i) { return j->pic[i] == j->pic[2] || complete(j->pic[i]); }     /* of an I or P picture the "next" reference is the picture itself */
static int choose(JxWmvPipe *p, int bits_first, JxWmvJob **who, int *which)
{
    JxWmvJob *q[MOST]; int n = 0; for (int i = 0; i < p->n; i++) if (p->job[i].state >= 2) { int k = n++; for (; k && q[k - 1]->seq > p->job[i].seq; k--) q[k] = q[k - 1]; q[k] = &p->job[i]; }
    if (the == p && !p->changing && !p->pumping /* ff_jx_pump is handing this very picture to the GPU, without the lock */ && !p->quit) { JxWmvJob *j = undecided(p); if (j && (!p->gpu || j->gpu < 0 || (j->state == 4 && j->failed)) && j->cdone == j->cnext && j->merged != 1 && j->fdone == j->fnext) { p->gpu = 0; p->changing = 1; *who = j; return CHANGE; } }
    for (int pass = 0; pass < 2; pass++) {
        if (pass != bits_first) for (int i = 0; i < n; i++) { JxWmvJob *j = q[i]; if (j->state < 3 || j->state == 5) continue; *who = j;
            if (j->gpu) { int a, b; if (j->gpu < 0 || p->quit) continue; if (j->cnext < PARTS) { vc1gpu_rows(&j->vp, j->cnext, &a, &b); if (j->state == 4 || b <= j->rows_ready) { *which = j->cnext++; return COUNT; } continue; }
                if (j->state < 4 || j->failed || j->cdone < PARTS) continue; if (!j->merged) { j->merged = 1; return MERGE; } if (j->merged == 2 && j->fnext < PARTS) { *which = j->fnext++; return FILL; } continue; }
            if (j->side_next < j->side_ready) { *which = j->side_next++; advance(j); return SIDE; }
            if (j->chain == j->rows) { if (j->finished == j->rows && !j->final && j->state == 4 && (!j->failed || (done_or_self(j, 0) && done_or_self(j, 1)))) { j->final = 1; return FINAL; } continue; }
            if (!j->chain_busy && j->chain < j->rows_ready && j->row[j->chain].done) { j->chain_busy = 1; *which = j->chain; return CHAIN; }
            if (j->next_row < j->rows_ready) { const JxWmvRow *r = &j->row[j->next_row]; const JxWmvSeg *g = r->seg == NOBODY ? NULL : &j->seg[r->seg]; if ((!g || !g->second || j->finished >= g->base) && lines_there(j->pic[0], r->need[0]) && lines_there(j->pic[1], r->need[1])) { *which = j->next_row++; return ROW; } } }
        else if (p->parsers < (p->hold && !p->gpu ? FFMIN(jx_wmv_parsers, 3) : jx_wmv_parsers)) for (int i = 0; i < n; i++) if (q[i]->state == 2) { q[i]->state = 3; p->parsers++; *who = q[i]; return PARSE; }
    }
    return NONE;
}
static int work(JxWmvPipe *p, int bits_first, uint8_t *scratch)                /* called and returns with the lock. 0: nothing to do now */
{
    JxWmvJob *j; int r = 0, end; unsigned long long t; const int k = choose(p, bits_first, &j, &r); if (!k) return 0; jx_os_unlock(); t = tick();
    switch (k) {
    case PARSE: JX_WMV_S(1, parse(j)); jx_os_lock(); return 1;
    case COUNT: vc1gpu_count(p->hold->g, j - p->job, &j->vp, r); jx_os_lock(); j->cdone++; jx_wmv_busy[1] += tick() - t; break;
    case MERGE: j->vp.npred = j->npred; j->vp.nblk = j->nblk; vc1gpu_merge(p->hold->g, j - p->job, &j->vp); jx_os_lock(); j->merged = 2; jx_wmv_busy[1] += tick() - t; break;
    case FILL: vc1gpu_fill(p->hold->g, j - p->job, &j->vp, r); jx_os_lock(); j->fdone++; jx_wmv_busy[1] += tick() - t; break;
    case CHANGE: change(j); jx_os_lock(); j->gpu = 0; p->changing = 0; break;
    case ROW: JX_WMV_S(14, row(j, r, scratch)); jx_os_lock(); j->row[r].done = 1; jx_wmv_busy[1] += tick() - t; break;
    case CHAIN: JX_WMV_S(15, end = chain_row(j, r)); jx_os_lock(); if (end > j->side_ready) j->side_ready = end; advance(j); j->chain++; j->chain_busy = 0; jx_wmv_busy[2] += tick() - t; break;
    case SIDE: JX_WMV_S(15, side_row(j, r)); jx_os_lock(); j->row[r].side = 1; advance(j); jx_wmv_busy[2] += tick() - t; break;
    default: { VC1Context *const v = j->ctx[j->nseg - 1]; if (j->failed && !v->field_mode) { v->jx = NULL; same_data(&v->s.last_pic, j->pic[0]); same_data(&v->s.next_pic, j->pic[1]); same_data(&v->s.cur_pic, j->pic[2]); v->s.sc = j->sc; ff_er_frame_end(&v->s.er, NULL); } __atomic_thread_fence(__ATOMIC_RELEASE); jx_os_lock(); j->pic[2]->jx_wmv_failed = j->error; j->pic[2]->jx_wmv_lines = INT_MAX; release(j); j->state = 0; } }
    jx_os_wake(); return 1;
}
typedef struct Hand { JxWmvPipe *p; int i; } Hand;
static void worker(void *a) { Hand h = *(Hand *)a; JxWmvPipe *const p = h.p; av_free(a); jx_os_lock(); while (!p->stop) if (!work(p, h.i < jx_wmv_parsers, p->scratch[h.i])) jx_os_sleep(); jx_os_unlock(); }
#define UNTIL(p, condition) do { const double since_ = ms(); while (!(condition)) if ((p)->threads || !work(p, 0, (p)->scratch[8])) { if (!(p)->threads) { av_log(NULL, AV_LOG_ERROR, "jx: stuck\n"); break; } patience(p, since_); } } while (0)
void ff_jx_state(void)                                                      /* where every picture is, for a stopped program */
{
    JxWmvPipe *p = the; if (!p) { av_log(NULL, AV_LOG_ERROR, "no pipe\n"); return; } for (int i = 0; i < p->n; i++) { JxWmvJob *j = &p->job[i]; av_log(NULL, AV_LOG_ERROR, "job %d seq %d state %d gpu %d parts %d %d %d %d %d rows %d next %d chain %d finished %d failed %d lines %d %d %d; film gpu %d changing %d fifo %d parsers %d\n", i, j->seq, j->state, j->gpu, j->cnext, j->cdone, j->merged, j->fnext, j->fdone, j->rows_ready, j->next_row, j->chain, j->finished, j->failed, j->pic[0] ? j->pic[0]->jx_wmv_lines : -1, j->pic[1] ? j->pic[1]->jx_wmv_lines : -1, j->pic[2] ? j->pic[2]->jx_wmv_lines : -1, p->gpu, p->changing, p->nfifo, p->parsers); }
}
int ff_jx_pump(int may)  /* 1: gave a picture to the GPU; may = 0: only looks what is finished */
{
    JxWmvPipe *p; JxWmvJob *j; int did = 0, ok, hang = 0; unsigned long long t; jx_os_lock(); if (!(p = the)) { jx_os_unlock(); return 0; } p->pumped = ms(); if (p->dead) { jx_os_unlock(); return -1; }
    for (int i = 0; i < p->n; i++) if (p->job[i].state == 5) { if (!vc1gpu_busy(p->hold->g, i)) { p->job[i].state = 0; did = 1; } else if (ms() - p->job[i].sent > 3000) hang = 1; } if (did) jx_os_wake(); if (hang) { p->dead = jx_vc1_dead = 1; jx_os_unlock(); return -1; }
    j = undecided(p); if (!j || !may || !p->gpu || p->changing || p->quit || j->gpu < 0 || j->failed || j->fdone < PARTS) { jx_os_unlock(); return 0; } p->pumping = 1; jx_os_unlock(); t = tick();
    for (int i = 0; i < 3; i++) j->vp.slot[i] = j->pic[i] && j->pic[i]->jx_wmv_pic ? j->pic[i]->jx_wmv_pic->slot : -1; ok = vc1gpu_fits(p->hold->g, j - p->job, &j->vp) && !vc1gpu_submit(p->hold->g, j - p->job, &j->vp);
    jx_os_lock(); p->pumping = 0; p->pumped = ms(); jx_wmv_busy[4] += tick() - t; if (ok) { j->pic[2]->jx_wmv_pic->drawn = 1; p->by_gpu++; release(j); j->sent = ms(); j->state = 5; } else j->gpu = -1; jx_os_wake(); jx_os_unlock(); return ok;
}
/* ---- the caller's side */
int ff_jx_open(VC1Context *v)
{
    MpegEncContext *const s = &v->s; JxWmvPipe *p; Arr a[NARR]; uint8_t **pl[NPL]; const int h = FFALIGN(s->mb_height, 2), mbs = s->mb_width * h; int n; const char *why; size_t lack; if (v->jx_wmv_pipe || !(jx_wmv_sw & 512) || !s->avctx->hw_device_ctx || s->avctx->codec_id == AV_CODEC_ID_MSS2 || v->res_sprite || s->mb_width < 2 || s->mb_height < 2) return 0;
    if (!(p = v->jx_wmv_pipe = av_mallocz(sizeof *p))) { av_log(s->avctx, AV_LOG_ERROR, "VC-1: no main memory for the pipeline\n"); return AVERROR(ENOMEM); } p->v = v; p->n = av_clip(jx_wmv_jobs_now ? jx_wmv_jobs_now : jx_wmv_jobs, 1, MOST); p->w = s->mb_width; p->h = s->mb_height; n = arrays(v, a); p->plane = h * s->mb_stride + 2; planes(v, pl);
    for (int i = 0; i < n; i++) { p->home[i] = *a[i].base; p->size[i] = a[i].size; } for (int i = 0; i < NPL; i++) p->home[NARR + i] = *pl[i]; p->home[NARR + NPL] = v->mv_f_base; p->home[NARR + NPL + 1] = v->mv_f_next_base;
    p->mvfsize = 2 * (s->b8_stride * (h * 2 + 1) + s->mb_stride * (h + 1) * 2); for (int i = 0; i < p->n + 2; i++) if (!(p->mvf[i] = av_mallocz(p->mvfsize))) { why = "motion vectors"; lack = p->mvfsize; goto no; } set_mvf(v, p->mvf[0], &v->mv_f_next_base, v->mv_f_next); set_mvf(v, p->mvf[1], &v->mv_f_base, v->mv_f);
    for (int k = 0; k < p->n; k++) { JxWmvJob *j = &p->job[k]; j->pipe = p; for (int i = 0; i < n; i++) if (!(j->arrays[i] = av_mallocz(p->size[i]))) { why = "arrays of a picture in work"; lack = p->size[i]; goto no; } for (int i = 0; i < 2; i++) if (!(j->planes[i] = av_mallocz(NPL * p->plane))) { why = "planes of a picture in work"; lack = NPL * p->plane; goto no; }
        if (!(j->mb = av_mallocz(mbs * sizeof(*j->mb))) || !(j->pred = av_malloc(16 * mbs * sizeof(*j->pred))) || !(j->row = av_mallocz((h + 1) * sizeof(*j->row)))) { why = "records of a picture in work"; lack = mbs * (sizeof(*j->mb) + 16 * sizeof(*j->pred)); goto no; } }
    ff_jx_tables(); /* before two parsers build them at once */
    if (jx_wmv_gpu && jx_wmv_threads && (v->profile == PROFILE_ADVANCED || v->res_fasttx) /* Complex profile: another transform */ && !the && (p->hold = av_mallocz(sizeof *p->hold))) { const Vc1Open o = { s->mb_width, FFALIGN(s->mb_height, 2) /* field pictures round up */, v->profile == PROFILE_ADVANCED ? s->avctx->coded_width : s->mb_width * 16, v->profile == PROFILE_ADVANCED ? s->avctx->coded_height : s->mb_height * 16, FFMIN(p->n + 4 + jx_wmv_gpu_more, 32), p->n };
        if ((p->fake = av_frame_alloc()) && (p->hold->g = vc1gpu_open(&o))) { p->hold->refs = 1; for (int k = 0; k < p->n; k++) { av_freep(&p->job[k].blk); p->job[k].blk = vc1gpu_blocks(p->hold->g, k); } p->get = s->avctx->get_buffer2; s->avctx->get_buffer2 = get_buffer; p->gpu = 1; p->pumped = ms(); jx_wmv_gpu_change_kind = 0; jx_os_lock(); the = p; jx_os_unlock(); } else { av_frame_free(&p->fake); av_freep(&p->hold); av_log(s->avctx, AV_LOG_ERROR, "VC-1: the GPU cannot be opened with %d pictures held and %d in work: %s\n", o.pictures - p->n, p->n, vc1gpu_why()); if (jx_wmv_gpu == 2) goto silent; }  }
    if (!p->hold) for (int k = 0; k < p->n; k++) if (!(p->job[k].blk = av_malloc((6 * mbs + 8) * sizeof(*p->job[k].blk)))) { why = "coefficients of a picture in work"; lack = (6 * mbs + 8) * sizeof(*p->job[k].blk); goto no; }      /* the GPU has its own */
    for (int i = 0; i < 9; i++) if ((i < jx_wmv_threads || i == 8) && !(p->scratch[i] = av_mallocz(32768 + 24 * 2 * 4224 * 2))) { why = "work memory of a thread"; lack = 32768 + 24 * 2 * 4224 * 2; goto no; }
    for (int i = 0; i < jx_wmv_threads && i < 8; i++) { Hand *w = av_malloc(sizeof *w); if (!w) { why = "a thread"; lack = sizeof *w; goto no; } w->p = p; w->i = i; p->threads++; if (!(p->thread[i] = jx_os_thread(worker, w, i))) { p->threads--; av_free(w); { why = "a thread (the system gave none)"; lack = 0; goto no; } } } return 0;
no: av_log(s->avctx, AV_LOG_ERROR, "VC-1: no main memory (malloc) for %s, %d bytes\n", why, (int)lack);
silent: ff_jx_close(v); return AVERROR(ENOMEM);
}
void ff_jx_drain(VC1Context *v) { JxWmvPipe *const p = v->jx_wmv_pipe; if (!p) return; jx_os_lock(); for (int i = 0; i < p->n; i++) UNTIL(p, p->job[i].state < 2 || p->job[i].state == 5); jx_os_unlock(); }
static void let_go(JxWmvPipe *p, int end)                                          /* the film ends or jumps: pictures the GPU has not got yet are thrown away, so that nobody needs ff_jx_pump any more */
{
    if (!p->hold) return; jx_os_lock(); p->quit = 1; jx_os_wake();
    for (;;) { int left = 0; for (int i = 0; i < p->n; i++) { JxWmvJob *j = &p->job[i]; if (j->state == 5) { if (end) j->state = 0; continue; } if (j->state < 2 || !j->gpu) continue; /* the CPU's go on to their end */
            if (j->state == 4 && !p->pumping && !p->changing && j->cdone == j->cnext && j->merged != 1 && j->fdone == j->fnext) { p->thrown++; j->pic[2]->jx_wmv_lines = INT_MAX; release(j); j->state = 0; jx_os_wake(); } else left = 1; }
        if (!left) break; jx_os_sleep(); } p->quit = end; jx_os_unlock();
}
void ff_jx_close(VC1Context *v)
{
    JxWmvPipe *const p = v->jx_wmv_pipe; uint8_t **pl[NPL]; if (!p) return; let_go(p, 1); ff_jx_drain(v); jx_os_lock(); while (p->pumping) jx_os_sleep(); if (the == p) the = NULL; p->stop = 1; jx_os_wake(); jx_os_unlock(); for (int i = 0; i < p->threads; i++) jx_os_join(p->thread[i]);
    if (p->seq) av_log(v->s.avctx, AV_LOG_ERROR, "VC-1: %d pictures by the GPU, %d by the CPU, %d thrown away before a jump or the end\n", p->by_gpu, (int)p->seq - p->by_gpu - p->thrown, p->thrown);
    if (p->home[0]) { install(v, p->home); planes(v, pl); for (int i = 0; i < NPL; i++) *pl[i] = p->home[NARR + i]; v->s.er.mbskip_table = v->s.mbskip_table; set_mvf(v, p->home[NARR + NPL], &v->mv_f_base, v->mv_f); set_mvf(v, p->home[NARR + NPL + 1], &v->mv_f_next_base, v->mv_f_next); }
    for (int k = 0; k < p->n; k++) { JxWmvJob *j = &p->job[k]; release(j); for (int i = 0; i < NARR; i++) av_free(j->arrays[i]); av_free(j->planes[0]); av_free(j->planes[1]); av_free(j->mb); av_free(j->pred); if (!p->hold) av_free(j->blk); av_free(j->row); av_free(j->data); for (int i = 0; i < j->room; i++) av_free(j->ctx[i]); av_free(j->sc.edge_emu_buffer); av_free(j->sc.scratchpad_buf); }
    for (int i = 0; i < p->nfifo; i++) av_refstruct_unref(&p->fifo[i]); for (int i = 0; i < MOST + 2; i++) av_free(p->mvf[i]); for (int i = 0; i < 9; i++) av_free(p->scratch[i]); if (p->hold) { v->s.avctx->get_buffer2 = p->get; av_frame_free(&p->fake); drop(p->hold); } av_freep(&v->jx_wmv_pipe);
}
void ff_jx_flush(AVCodecContext *avctx) { VC1Context *const v = avctx->priv_data; JxWmvPipe *const p = v->jx_wmv_pipe; if (p) { let_go(p, 0); ff_jx_drain(v); for (int i = 0; i < p->nfifo; i++) av_refstruct_unref(&p->fifo[i]); p->nfifo = p->flushed = 0; } ff_mpeg_flush(avctx); }
void ff_jx_planes(VC1Context *v, int second) { JxWmvPipe *const p = v->jx_wmv_pipe; if (p && p->cur) set_planes(v, p->cur->planes[second], p->plane); }
int ff_jx_begin(VC1Context *v)                                              /* before the header: a free job and its arrays */
{
    JxWmvPipe *const p = v->jx_wmv_pipe; JxWmvJob *j = NULL; int k; if (!p) return 0; p->flushed = 0; p->begun = 0; if (p->cur) { p->cur->nseg = p->cur->dropped = 0; ff_jx_planes(v, 0); return 0; }
    jx_os_lock(); UNTIL(p, ({ for (k = 0; k < p->n && p->job[k].state; k++); k < p->n; })); if (k == p->n) { jx_os_unlock(); return AVERROR_BUG; } j = &p->job[k]; j->state = 1; jx_os_unlock();
    install(v, j->arrays); p->cur = j; j->nseg = j->dropped = 0; ff_jx_planes(v, 0);
    for (int i = 0; i < p->n + 2; i++) { int used = p->mvf[i] == v->mv_f_next_base; for (k = 0; k < p->n && !used; k++) if (p->job[k].state >= 2) for (int q = 0; q < p->job[k].nseg; q++) used |= p->job[k].ctx[q]->mv_f_base == p->mvf[i] || p->job[k].ctx[q]->mv_f_next_base == p->mvf[i]; if (!used) { set_mvf(v, p->mvf[i], &v->mv_f_base, v->mv_f); break; } }
    return 0;
}
/* From ff_mpv_frame_start on others may refer to the picture. If the frame is given up before ff_jx_submit, it has to count as finished, or they wait for ever */
void ff_jx_begun(VC1Context *v) { if (v->jx_wmv_pipe) v->jx_wmv_pipe->begun = 1; }
void ff_jx_given_up(VC1Context *v) { JxWmvPipe *const p = v->jx_wmv_pipe; if (!p || !p->begun) return; p->begun = 0; if (!p->gpu && v->s.cur_pic.ptr) real(p, v->s.cur_pic.ptr); jx_os_lock(); ff_jx_finished(v); jx_os_wake(); jx_os_unlock(); }
static void fresh(MPVPicture *q, int h) { q->jx_wmv_pic = NULL; q->jx_wmv_rows = q->jx_wmv_lines = q->jx_wmv_failed = 0; q->jx_wmv_ok = 1; q->jx_wmv_height = h; }
int ff_jx_started(VC1Context *v)                                            /* the picture exists. 1: its macroblocks go through the pipe */
{
    JxWmvPipe *const p = v->jx_wmv_pipe; MpegEncContext *const s = &v->s; if (!p) return 0; if (s->last_pic.ptr && s->last_pic.ptr->dummy) ff_jx_finished_pic(s->last_pic.ptr); if (s->next_pic.ptr && s->next_pic.ptr->dummy) ff_jx_finished_pic(s->next_pic.ptr);
    fresh(s->cur_pic.ptr, s->mb_height * 16); if (p->hold) { MPVPicture *d[2] = { s->last_pic.ptr, s->next_pic.ptr }; for (int i = 0; i < 2; i++) if (d[i] && d[i]->dummy && !d[i]->f->buf[3]) { d[i]->jx_wmv_pic = NULL; if (p->gpu) attach(p, d[i]); } if (p->gpu) attach(p, s->cur_pic.ptr); }
    if (v->x8_type || !p->cur) { ff_jx_drain(v); if (p->hold) { MPVWorkPicture *w[3] = { &s->last_pic, &s->next_pic, &s->cur_pic }; jx_os_lock(); p->gpu = 0; jx_os_unlock(); for (int i = 0; i < 3; i++) if (w[i]->ptr) { real(p, w[i]->ptr); same_data(w[i], w[i]->ptr); } } return 0; } return 1;
}
static uint8_t (*move(VC1Context *to, const VC1Context *from, uint8_t (*q)[256]))[256] { const uint8_t *a = (const uint8_t *)q, *b = (const uint8_t *)from; return a >= b && a < b + sizeof *from ? (void *)((uint8_t *)to + (a - b)) : q; }
int ff_jx_segment(VC1Context *v)                                            /* instead of ff_vc1_decode_blocks */
{
    JxWmvPipe *const p = v->jx_wmv_pipe; JxWmvJob *const j = p->cur; MpegEncContext *const s = &v->s; JxWmvSeg *g; VC1Context *c; const int type = s->pict_type, i = j->nseg, b = type == AV_PICTURE_TYPE_B && !v->bi_type, pp = type == AV_PICTURE_TYPE_P; if (i == 70) return AVERROR_INVALIDDATA;
    if (i && (v->field_mode && v->second_field ? s->mb_height >> 1 : 0) + s->start_mb_y < j->seg[i - 1].base + j->seg[i - 1].end) { j->dropped = 1; return 0; }     /* only damaged data go back: every macroblock has one record and room for its own vectors and blocks */
    if (i == j->room) { if (!(j->ctx[i] = av_malloc(sizeof(VC1Context)))) return AVERROR(ENOMEM); j->room++; } c = j->ctx[i]; memcpy(c, v, sizeof *c); c->curr_luty = move(c, v, v->curr_luty); c->curr_lutuv = move(c, v, v->curr_lutuv); if (v->curr_use_ic) { const uint8_t *a = (const uint8_t *)v->curr_use_ic, *z = (const uint8_t *)v; if (a >= z && a < z + sizeof *v) c->curr_use_ic = (int *)((uint8_t *)c + (a - z)); } c->s.er.opaque = &c->s; c->jx_wmv_pipe = NULL;
    g = &j->seg[i]; memset(g, 0, sizeof *g); { const AVFrame *const f = s->cur_pic.ptr->f; g->wide = !(((uintptr_t)f->data[0] | (uintptr_t)f->data[1] | (uintptr_t)f->data[2] | f->linesize[0] | f->linesize[1] | f->linesize[2]) & 15); } g->start = s->start_mb_y; g->end = s->end_mb_y; g->field = !!v->field_mode; g->second = v->field_mode && v->second_field; g->base = g->second ? s->mb_height >> 1 : 0; g->bottom = v->field_mode && !(v->second_field ^ v->tff); g->interlaced = v->fcm == ILACE_FRAME; g->bilinear = !s->mspel; g->rnd = v->rnd; g->pq = v->pq; g->halved = v->rangeredfrm;
    g->copy = pp && v->p_frame_skipped; g->smooth = v->overlap && !b && (v->pq >= 9 || (!pp && v->profile == PROFILE_ADVANCED && v->condover != CONDOVER_NONE)); g->offset = v->profile == PROFILE_ADVANCED || pp || b || g->smooth;
    g->filter = !v->loop_filter || g->copy || (pp && s->avctx->skip_loop_filter >= AVDISCARD_NONKEY) ? 0 : v->fcm == ILACE_FRAME ? 3 : pp || (b && v->fcm == ILACE_FIELD) ? 2 : 1;
    g->ref_interlaced[0] = !!v->last_interlaced; g->ref_interlaced[1] = !!v->next_interlaced; g->ref_interlaced[2] = 1; g->comp[0] = !!v->last_use_ic; g->comp[1] = !!v->next_use_ic; g->comp[2] = c->curr_use_ic && *c->curr_use_ic; g->luty[0] = c->last_luty; g->luty[1] = c->next_luty; g->luty[2] = c->curr_luty; g->lutuv[0] = c->last_lutuv; g->lutuv[1] = c->next_lutuv; g->lutuv[2] = c->curr_lutuv;
    j->nseg++; return 0;
}
void ff_jx_own(VC1Context *v, uint8_t *buf) { JxWmvJob *const j = v->jx_wmv_pipe->cur; if (j->nown < 70) j->own[j->nown++] = buf; else av_free(buf); }
void ff_jx_submit(VC1Context *v, const uint8_t *data, int size)             /* data: the caller's packet (WMV3), copied; NULL: the buffers are owned */
{
    JxWmvPipe *const p = v->jx_wmv_pipe; JxWmvJob *const j = p->cur; MpegEncContext *const s = &v->s; p->begun = 0; if (!j->nseg) { jx_os_lock(); ff_jx_finished(v); jx_os_wake(); jx_os_unlock(); return; }
    if (data) { if (j->data_size < size + 64) { av_free(j->data); j->data_size = size + 64 + size / 2; j->data = av_malloc(j->data_size); if (!j->data) { j->data_size = 0; jx_os_lock(); ff_jx_finished(v); jx_os_wake(); jx_os_unlock(); return; } } memcpy(j->data, data, size); memset(j->data + size, 0, 64); for (int i = 0; i < j->nseg; i++) j->ctx[i]->gb.buffer = j->data + (j->ctx[i]->gb.buffer - data); }
    j->pic[0] = s->last_pic.ptr ? av_refstruct_ref(s->last_pic.ptr) : NULL; j->pic[1] = s->next_pic.ptr ? av_refstruct_ref(s->next_pic.ptr) : NULL; j->pic[2] = av_refstruct_ref(s->cur_pic.ptr); if (!j->sc.edge_emu_buffer || j->sc.linesize != s->sc.linesize) { av_freep(&j->sc.edge_emu_buffer); av_freep(&j->sc.scratchpad_buf); memset(&j->sc, 0, sizeof j->sc); ff_mpv_framesize_alloc(s->avctx, &j->sc, s->cur_pic.ptr->f->linesize[0]); }
    j->rows = s->mb_height; j->rows_ready = j->next_row = j->chain = j->chain_busy = j->up = j->side_ready = j->side_next = j->finished = j->final = j->failed = 0; j->cnext = j->cdone = j->merged = j->fnext = j->fdone = 0; j->vp = (Vc1Pic){ j->mb, j->pred, 0, 0, j->seg, j->nseg, s->mb_height, { -1, -1, -1 } }; jx_os_lock();
    if (p->gpu) j->gpu = j->pic[2]->jx_wmv_pic && vc1gpu_can(&j->vp) && (jx_vc1_gpu & 2 || !(j->seg[0].field || j->seg[0].interlaced)) ? 1 : -1; else j->gpu = is_fake(p, j->pic[0]) || is_fake(p, j->pic[1]) || is_fake(p, j->pic[2]) ? -1 : 0; j->seq = p->seq++; j->state = 2; p->cur = NULL; jx_os_wake(); jx_os_unlock();
}
void ff_jx_finished_pic(MPVPicture *q) { q->jx_wmv_ok = 1; q->jx_wmv_rows = q->jx_wmv_lines = INT_MAX; }
void ff_jx_finished(VC1Context *v) { if (v->jx_wmv_pipe && v->s.cur_pic.ptr) { if (v->jx_wmv_pipe->gpu && v->s.cur_pic.ptr->jx_wmv_pic && is_fake(v->jx_wmv_pipe, v->s.cur_pic.ptr)) v->s.cur_pic.ptr->jx_wmv_pic->drawn = 1; v->s.cur_pic.ptr->jx_wmv_failed = v->s.er.error_occurred; ff_jx_finished_pic(v->s.cur_pic.ptr); } }
int ff_jx_push(VC1Context *v, MPVPicture *q) { JxWmvPipe *const p = v->jx_wmv_pipe; if (p->nfifo == FIFO) return AVERROR_BUG; p->fifo[p->nfifo++] = av_refstruct_ref(q); return 0; }
int ff_jx_pop(VC1Context *v, AVFrame *to, int *got, int flush)              /* the oldest picture, if it is ready or has to be */
{
    JxWmvPipe *const p = v->jx_wmv_pipe; MpegEncContext *const s = &v->s; MPVPicture *q; int ret, bad; if (flush && !p->flushed) { p->flushed = 1; if (!s->low_delay && s->next_pic.ptr) { ff_jx_push(v, s->next_pic.ptr); ff_mpv_unref_picture(&s->next_pic); } }
    if (!p->nfifo) return 0; q = p->fifo[0]; jx_os_lock(); if (flush || p->nfifo > p->n) UNTIL(p, q->jx_wmv_lines == INT_MAX || (q->jx_wmv_pic && q->jx_wmv_pic->drawn)); ret = q->jx_wmv_lines == INT_MAX || (q->jx_wmv_pic && q->jx_wmv_pic->drawn); if (!ret) { jx_os_unlock(); return 0; }
    memmove(p->fifo, p->fifo + 1, --p->nfifo * sizeof(p->fifo[0])); bad = q->jx_wmv_failed && q->f->pict_type == AV_PICTURE_TYPE_B; ret = bad ? AVERROR_INVALIDDATA : is_fake(p, q) && !(q->jx_wmv_pic && q->jx_wmv_pic->drawn) ? AVERROR(ENOMEM) /* no memory for the change to the CPU: there is no picture */ : av_frame_ref(to, q->f); jx_os_unlock(); if (ret >= 0) *got = 1; av_refstruct_unref(&q); return ret < 0 ? ret : 0;
}
