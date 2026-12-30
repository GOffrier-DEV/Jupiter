/* Example: fills records.h from FFmpeg 9.0.2's decoder state, after a macroblock is parsed and before its samples are made. Correct, not fast:
   it copies the coefficients out of sl->mb. The real front end should decode straight into the cells.
   LEVELS: FFmpeg multiplies while it parses. (level * qmul + 32) >> 6 with qmul = 64 gives the level itself, so it is enough to fill
   pps->dequant4_coeff and dequant8_coeff with 64 (jr_levels, call it at the end of init_dequant_tables). Include after h264dec.h, h264data.h. */
#include "records.h"
#include <string.h>
static void jr_levels(PPS *pps) { int i, q, x; for (i = 0; i < 6; i++) for (q = 0; q <= QP_MAX_NUM; q++) { for (x = 0; x < 16; x++) pps->dequant4_buffer[i][q][x] = 64; for (x = 0; x < 64; x++) pps->dequant8_buffer[i][q][x] = 64; } }
/* the factor FFmpeg's DC functions want, made from the scaling list because the tables hold 64 now */
static int jr_dc_factor(const PPS *pps, int list, int qp) { return (ff_h264_dequant4_coeff_init[qp % 6][0] * pps->scaling_matrix4[list][0]) << (qp / 6 + 2); }

static void jr_picture(const H264Context *h, H264Head *p)
{
    const PPS *pps = h->ps.pps; int i, flat = 1; memset(p, 0, sizeof *p); p->target = h->cur_pic_ptr - h->DPB; /* the slot, also for a field */ p->structure = h->picture_structure; p->mbaff = FRAME_MBAFF(h); p->constrained_intra = pps->constrained_intra_pred;
    for (i = 0; i < 6; i++) memcpy(p->scale4[i], pps->scaling_matrix4[i], 16); memcpy(p->scale8[0], pps->scaling_matrix8[0], 64); memcpy(p->scale8[1], pps->scaling_matrix8[3], 64);
    for (i = 0; i < 96; i++) flat &= p->scale4[0][i] == 16; for (i = 0; i < 128; i++) flat &= p->scale8[0][i] == 16; p->scaling = !flat;
}
static void jr_slice(const H264Context *h, const H264SliceContext *sl, H264Slice *s)
{
    int l, i, k; memset(s, 0, sizeof *s); s->type = sl->slice_type_nos == AV_PICTURE_TYPE_P ? 0 : sl->slice_type_nos == AV_PICTURE_TYPE_B ? 1 : 2;
    s->filter = sl->deblocking_filter == 0 ? 1 : sl->deblocking_filter == 1 ? 0 : 2; /* FFmpeg swaps 0 and 1 */
    s->alpha = sl->slice_alpha_c0_offset; s->beta = sl->slice_beta_offset; s->chroma_qp_offset[0] = h->ps.pps->chroma_qp_index_offset[0]; s->chroma_qp_offset[1] = h->ps.pps->chroma_qp_index_offset[1];
    s->weights = sl->pwt.use_weight; s->luma_shift = sl->pwt.luma_log2_weight_denom; s->chroma_shift = sl->pwt.chroma_log2_weight_denom; memset(s->ref, JX_NO_REF, sizeof s->ref);
    for (l = 0; l < sl->list_count; l++) { s->refs[l] = sl->ref_count[l]; for (i = 0; i < (int)sl->ref_count[l] && i < JX_MAX_REFS; i++) { s->ref[l][i] = (sl->ref_list[l][i].parent - h->DPB) << FIELD_PICTURE(h) | (FIELD_PICTURE(h) && sl->ref_list[l][i].reference == PICT_BOTTOM_FIELD); /* field pictures: 2 * slot + 1 for a bottom field */
        if (s->weights == 1) for (k = 0; k < 2; k++) { s->luma[l][i][k] = sl->pwt.luma_weight[i][l][k]; s->chroma[l][i][0][k] = sl->pwt.chroma_weight[i][l][0][k]; s->chroma[l][i][1][k] = sl->pwt.chroma_weight[i][l][1][k]; } } }
    if (s->weights == 1 && !sl->pwt.use_weight_chroma) for (l = 0; l < 2; l++) for (i = 0; i < JX_MAX_REFS; i++) for (k = 0; k < 2; k++) { s->chroma[l][i][k][0] = 1 << s->chroma_shift; s->chroma[l][i][k][1] = 0; }
    if (s->weights == 2) for (i = 0; i < s->refs[0]; i++) for (k = 0; k < s->refs[1]; k++) s->implicit[i][k] = sl->pwt.implicit_weight[i][k][0];
}
/* MBAFF, weights 2: FFmpeg keeps the fields of frame i at 16 + 2 * i (top), 17 + 2 * i (bottom); ours: 2 * i + opposite parity */
static void jr_fields(const H264SliceContext *sl, H264FieldWeights *w) { int b, i, k; memset(w, 0, sizeof *w); for (b = 0; b < 2; b++) for (i = 0; i < 2 * (int)sl->ref_count[0] && i < 32; i++) for (k = 0; k < 2 * (int)sl->ref_count[1] && k < 32; k++) w->implicit[b][i][k] = sl->pwt.implicit_weight[16 + (i ^ b)][16 + (k ^ b)][b]; }
/* c: next free cell, number: its number. Returns how many cells were used */
static int jr_mb(const H264Context *h, H264SliceContext *sl, int slice, H264Mb *m, H264Cell *c, uint32_t number, H264Fine *fine, uint32_t fine_number, int *fine_used)
{
    static const uint8_t v16[4] = { 2, 1, 0, 3 }; const int mt = h->cur_pic.mb_type[sl->mb_xy], intra = !!IS_INTRA(mt); H264Cell *const first = c; int b, i, l, q; DECLARE_ALIGNED(16, int16_t, dc)[16 * 16 * 2]; DECLARE_ALIGNED(16, int16_t, in)[64]; const int deep = h->pixel_shift, bd = 6 * (h->ps.sps->bit_depth_luma - 8); /* deep: FFmpeg keeps 32 bit coefficients, its QP starts at 0 */
#define JR_AT(p, i) (deep ? ((const int32_t*)(p))[i] : ((const int16_t*)(p))[i])
    memset(m, 0, sizeof *m); *fine_used = 0; m->slice = slice; m->qp = sl->qscale - bd; m->cell = number;
    if (IS_INTRA_PCM(mt)) { m->kind = JX_PCM; m->flags = FRAME_MBAFF(h) && MB_FIELD(sl) ? JX_FIELD : 0; m->qp = -bd; /* the loop filter takes QP' 0 for I_PCM */ if (!deep) { memcpy(c, sl->intra_pcm_ptr, 384); return 12; } { GetBitContext gb; init_get_bits(&gb, sl->intra_pcm_ptr, 384 * h->ps.sps->bit_depth_luma); for (i = 0; i < 384; i++) c->v[i] = get_bits(&gb, h->ps.sps->bit_depth_luma); return 24; } }
    m->kind = IS_INTRA16x16(mt) ? JX_I16x16 : intra ? (IS_8x8DCT(mt) ? JX_I8x8 : JX_I4x4) : JX_INTER; m->flags = (IS_8x8DCT(mt) ? JX_T8x8 : 0) | (IS_SKIP(mt) ? JX_SKIP : 0) | (FRAME_MBAFF(h) && MB_FIELD(sl) ? JX_FIELD : 0);
    if (intra) {
        const int cm = sl->chroma_pred_mode; m->modes = (cm > 3 ? 0 : cm) << 2; if (m->kind == JX_I16x16) m->modes |= sl->intra16x16_pred_mode > 3 ? 2 : v16[sl->intra16x16_pred_mode];
        else for (b = 0; b < 16; b++) { int mode = sl->intra4x4_pred_mode_cache[scan8[b]]; if (mode > 8) mode = 2; /* FFmpeg's DC with missing neighbours */ if (m->kind == JX_I4x4) m->u.pred[b >> 1] |= mode << 4 * (b & 1); else if (!(b & 3)) m->u.pred[b >> 2] = mode; }
    } else {
        int split = 0; for (l = 0; l < 2; l++) for (q = 0; q < 4; q++) {
            const int use = l < (int)sl->list_count && (IS_16X16(mt) ? IS_DIR(mt, 0, l) : IS_16X8(mt) ? IS_DIR(mt, q >> 1, l) : IS_8X16(mt) ? IS_DIR(mt, q & 1, l) : IS_DIR(sl->sub_mb_type[q], 0, l)), at = scan8[4 * q];
            m->u.ref[l][q] = use ? sl->ref_cache[l][at] : -1; if (!use) continue; m->mv[l][q][0] = sl->mv_cache[l][at][0]; m->mv[l][q][1] = sl->mv_cache[l][at][1]; for (i = 1; i < 4; i++) split |= memcmp(sl->mv_cache[l][scan8[4 * q + i]], sl->mv_cache[l][at], 4) != 0; }
        if (split) { m->flags |= JX_FINE; m->fine = fine_number; *fine_used = 1; memset(fine, 0, sizeof *fine); for (l = 0; l < 2; l++) for (b = 0; b < 16; b++) if (m->u.ref[l][b >> 2] >= 0) { const int r = (scan8[b] - scan8[0]) >> 3, k = (scan8[b] - scan8[0]) & 7; memcpy(fine->mv[l][r * 4 + k], sl->mv_cache[l][scan8[b]], 4); } }
    }
    if (IS_SKIP(mt)) return 0; /* sl->cbp, sl->mb and the coefficient counts are stale here */
    if (m->kind == JX_I16x16 && sl->non_zero_count_cache[scan8[LUMA_DC_BLOCK_INDEX]]) { m->flags |= JX_LUMA_DC; memset(dc, 0, sizeof dc); memcpy(in, sl->mb_luma_dc[0], 32 << deep); h->h264dsp.luma_dc_dequant_idct(dc, in, jr_dc_factor(h->ps.pps, 0, sl->qscale)); if (deep) { for (b = 0; b < 16; b++) ((int32_t*)c)[b] = ((int32_t*)dc)[16 * b]; c += 2; } else { for (b = 0; b < 16; b++) c->v[b] = dc[16 * b]; c++; } }
    if (sl->cbp & 15) for (b = 0; b < 16; b++) { const int t8 = m->flags & JX_T8x8, n = t8 ? 64 : 16; if (t8 && (b & 3)) continue; if (!(sl->cbp >> (b >> 2) & 1)) continue;
        { const int16_t *s = sl->mb + (16 * b << deep); int any = 0, ac = 0; for (i = 0; i < n; i++) { any |= JR_AT(s, i); if (i) ac |= JR_AT(s, i); } if (m->kind == JX_I16x16) any = ac; if (!any) continue; for (i = 0; i < n; i++) c->v[i] = JR_AT(s, i); if (m->kind == JX_I16x16) c->v[0] = 0; m->coded |= (t8 ? 15 : 1) << b; if (!t8 && !ac) m->dconly |= 1 << b; c += t8 ? 4 : 1; } }
    if (sl->cbp & 0x30) { int any = 0; memset(c, 0, 32); /* one of the two components may stay empty */ for (l = 0; l < 2; l++) if (sl->non_zero_count_cache[scan8[CHROMA_DC_BLOCK_INDEX + l]]) { memcpy(dc, sl->mb + (256 * (1 + l) << deep), 128 << deep); h->h264dsp.chroma_dc_dequant_idct(dc, jr_dc_factor(h->ps.pps, (intra ? 1 : 4) + l, sl->chroma_qp[l])); for (b = 0; b < 4; b++) { const int v = JR_AT(dc, 16 * b); any |= v; if (deep) ((int32_t*)c)[4 * l + b] = v; else c->v[4 * l + b] = v; } } if (any) { m->flags |= JX_CHROMA_DC; c++; } }
    if (sl->cbp & 0x20) for (b = 0; b < 8; b++) { const int16_t *s = sl->mb + (256 * (1 + (b >> 2)) + 16 * (b & 3) << deep); int ac = 0; for (i = 1; i < 16; i++) ac |= JR_AT(s, i); if (!ac) continue; for (i = 0; i < 16; i++) c->v[i] = JR_AT(s, i); c->v[0] = 0; m->coded_c |= 1 << b; c++; }
    return c - first;
}
