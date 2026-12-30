/* finished blocks -> cells; included by the recording copies of the two parsers */
static av_always_inline void jx_done4(H264SliceContext *sl, int n, int only_first) { const uint32_t b = jx_bit[n]; sl->jx.coded |= b; if (only_first) sl->jx.dconly |= b; sl->jx.cell++; }
static av_always_inline void jx_done8(H264SliceContext *sl, int n) { const uint32_t b = jx_bit[n]; sl->jx.coded |= (b << 4) - b; sl->jx.cell += 4; }
static av_noinline void jx_luma_dc(const H264Context *h, H264SliceContext *sl)                    /* ff_h264_luma_dc_dequant_idct, result in decoding order */
{
    static const uint8_t to[4] = { 0, 2, 8, 10 }; const int16_t *in = sl->mb_luma_dc[0]; int16_t *o = sl->jx.cell->v; int32_t *w = (int32_t *)o; const int qmul = h->ps.pps->dequant4_coeff[0][sl->qscale][0]; int t[16], i;
    for (i = 0; i < 4; i++) { const int z0 = in[4*i] + in[4*i+1], z1 = in[4*i] - in[4*i+1], z2 = in[4*i+2] - in[4*i+3], z3 = in[4*i+2] + in[4*i+3]; t[4*i] = z0 + z3; t[4*i+1] = z0 - z3; t[4*i+2] = z1 - z2; t[4*i+3] = z1 + z2; }
    for (i = 0; i < 4; i++) { const unsigned z0 = t[i] + t[8+i], z1 = t[i] - t[8+i], z2 = t[4+i] - t[12+i], z3 = t[4+i] + t[12+i]; const int k = to[i], a = (int)((z0 + z3) * qmul + 128) >> 8, b = (int)((z1 + z2) * qmul + 128) >> 8, c = (int)((z1 - z2) * qmul + 128) >> 8, e = (int)((z0 - z3) * qmul + 128) >> 8;
        if (JX_DEEP) { AV_WN32A(w + k, a); AV_WN32A(w + k + 1, b); AV_WN32A(w + k + 4, c); AV_WN32A(w + k + 5, e); } else { o[k] = a; o[k + 1] = b; o[k + 4] = c; o[k + 5] = e; } }
    sl->jx.flags |= JX_LUMA_DC; sl->jx.cell += JX_DEEP ? 2 : 1;
}
static av_noinline void jx_chroma_dc(const H264Context *h, H264SliceContext *sl, int intra)        /* levels of Cb and Cr stand in v[0..7] of the cell */
{
    int16_t *const v = sl->jx.cell->v; int32_t *const w = (int32_t *)v; int r[8], l, i, any = 0;
    for (l = 0; l < 2; l++) { const int16_t *s = v + 4 * l; const int qmul = h->ps.pps->dequant4_coeff[(intra ? 1 : 4) + l][sl->chroma_qp[l]][0]; const unsigned a = s[0] + s[1], e = s[0] - s[1], b = s[2] - s[3], c = s[2] + s[3]; r[4 * l] = (int)((a + c) * qmul) >> 7; r[4 * l + 1] = (int)((e + b) * qmul) >> 7; r[4 * l + 2] = (int)((a - c) * qmul) >> 7; r[4 * l + 3] = (int)((e - b) * qmul) >> 7; }
    for (i = 0; i < 8; i++) any |= r[i];
    if (JX_DEEP) for (i = 0; i < 8; i++) AV_WN32A(w + i, r[i]); else for (i = 0; i < 8; i++) v[i] = r[i];     /* 32 bits: after all levels have been read */
    if (any) { sl->jx.flags |= JX_CHROMA_DC; sl->jx.cell++; }                                      /* all 0: the cell is as clean as before */
}
static const uint8_t jx_dc_scan[4] = { 0, 1, 2, 3 };
#if HAVE_BIGENDIAN      /* collected by constant shifts; jx_mb puts them in place */
#define JX_PRED4(i, mode) (sl->jx.pred = sl->jx.pred << 4 | (mode))
#define JX_PRED8(i, mode) (sl->jx.pred = sl->jx.pred << 8 | (mode))
#else
#define JX_PRED4(i, mode) (sl->jx.pred |= (uint64_t)(mode) << 4 * (i))
#define JX_PRED8(i, mode) (sl->jx.pred |= (uint64_t)(mode) << 2 * (i))
#endif
