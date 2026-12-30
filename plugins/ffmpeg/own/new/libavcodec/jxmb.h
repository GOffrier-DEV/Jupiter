/* start and end of a macroblock's record; included by h264_slice.c after records_ffmpeg.h */
static av_noinline int jx_chunk(const H264Context *h, JxRec *r) { uint32_t n; H264Cell *c = jxr_chunk((JxPic *)&h->jx, &n); if (!c) { ((H264Context *)h)->jx.failed = 1; return -1; } r->cell = r->base = c; r->base_number = n; r->end = c + JX_CHUNK_CELLS; r->clean = (uint8_t *)c; return 0; }
static av_noinline uint32_t jx_fine(JxPic *p) { if (p->solo) return p->fine_count++; return __atomic_fetch_add(&p->fine_count, 1, __ATOMIC_RELAXED); }
static av_always_inline int jx_start(const H264Context *h, H264SliceContext *sl)
{
    JxRec *const r = &sl->jx; uint8_t *stop; if (__builtin_expect(r->end - r->cell < JX_CELLS_PER_MB, 0) && jx_chunk(h, r) < 0) return -1;
    stop = (uint8_t *)(r->cell + JX_CELLS_PER_MB); while (r->clean < stop) { JX_ZERO128(r->clean); r->clean += 128; }
    r->first = r->cell; r->coded = r->dconly = r->flags = 0; r->pred = 0; return 0;
}
static av_always_inline int jx_addr(const H264Context *h, const H264SliceContext *sl) { return sl->mb_x + (h->jx.field ? sl->mb_y >> 1 : sl->mb_y) * h->mb_width; }     /* macroblock address in the frame or field */
static av_always_inline int jx_order(const H264Context *h, const H264SliceContext *sl) { return h->jx.mbaff ? (sl->mb_x + (sl->mb_y >> 1) * h->mb_width) * 2 + (sl->mb_y & 1) : jx_addr(h, sl); }     /* the same in decoding order: macroblock pairs */
static av_noinline void jx_pcm10(const H264Context *h, H264SliceContext *sl) { GetBitContext gb; int i; int16_t *v = sl->jx.cell->v; init_get_bits(&gb, sl->intra_pcm_ptr, 3840); for (i = 0; i < 384; i++) v[i] = get_bits(&gb, 10); sl->jx.cell += 24; }
static av_always_inline void jx_mb(const H264Context *h, H264SliceContext *sl)
{
    static const uint8_t v16[8] = { 2, 1, 0, 3, 2, 2, 2, 2 }; JxRec *const r = &sl->jx; const int xy = jx_addr(h, sl), deep = h->jx.deep, mt = h->cur_pic.mb_type[sl->mb_xy]; H264Mb *const m = h->jx.mbs + xy; int l, q, i;
    unsigned kind = JX_INTER, flags = r->flags | (IS_8x8DCT(mt) ? JX_T8x8 : 0) | (__builtin_expect(h->jx.mbaff, 0) && MB_FIELD(sl) ? JX_FIELD : 0), modes = 0, qp = sl->qscale - (deep ? 12 : 0); uint64_t refs = 0, mv[4] = { 0, 0, 0, 0 }; uint32_t fine = 0;
    if (IS_INTRA(mt)) {
        if (IS_INTRA_PCM(mt)) { kind = JX_PCM; qp = deep ? -12 : 0; if (deep) jx_pcm10(h, sl); else { memcpy(r->cell, sl->intra_pcm_ptr, 384); r->cell += 12; } }
        else { const unsigned cm = sl->chroma_pred_mode; modes = (cm > 3 ? 0 : cm) << 2; if (IS_INTRA16x16(mt)) { kind = JX_I16x16; modes |= v16[sl->intra16x16_pred_mode & 7]; } else { kind = IS_8x8DCT(mt) ? JX_I8x8 : JX_I4x4; refs = r->pred;
#if HAVE_BIGENDIAN
            if (kind == JX_I8x8) refs <<= 32; else refs = (refs >> 4 & 0x0F0F0F0F0F0F0F0Full) | (refs & 0x0F0F0F0F0F0F0F0Full) << 4;
#endif
        } }
    } else if (IS_16X16(mt)) {   /* the most frequent case by far */
        if (IS_SKIP(mt)) flags |= JX_SKIP;
        for (l = 0; l < 2; l++) { uint32_t f = 0xFFFFFFFFu; if (IS_DIR(mt, 0, l)) { const uint64_t v = AV_RN32A(sl->mv_cache[l][scan8[0]]); f = (uint8_t)sl->ref_cache[l][scan8[0]]; f |= f << 8; f |= f << 16; mv[2 * l] = mv[2 * l + 1] = v << 32 | v; }
#if HAVE_BIGENDIAN
            refs = refs << 32 | f; }
#else
            refs |= (uint64_t)f << 32 * l; }
#endif
    } else {
        int split = 0; int8_t *const f = (int8_t *)&refs; if (IS_SKIP(mt)) flags |= JX_SKIP;
        for (l = 0; l < 2; l++) for (q = 0; q < 4; q++) {
            const int sub = sl->sub_mb_type[q], use = IS_16X8(mt) ? IS_DIR(mt, q >> 1, l) : IS_8X16(mt) ? IS_DIR(mt, q & 1, l) : IS_DIR(sub, 0, l), at = scan8[4 * q]; uint32_t v;
            if (!use) { f[4 * l + q] = -1; continue; } f[4 * l + q] = sl->ref_cache[l][at]; v = AV_RN32A(sl->mv_cache[l][at]); mv[2 * l + (q >> 1)] |= (uint64_t)v << (HAVE_BIGENDIAN ^ (q & 1) ? 32 : 0);   /* not through a uint32_t pointer: the compiler may then store the old zeros (it did) */
            if (!(mt & (MB_TYPE_16x8 | MB_TYPE_8x16)) && !IS_SUB_8X8(sub)) split |= (v ^ AV_RN32A(sl->mv_cache[l][at + 1])) | (v ^ AV_RN32A(sl->mv_cache[l][at + 8])) | (v ^ AV_RN32A(sl->mv_cache[l][at + 9]));
        }
        if (split) { H264Fine *o; fine = jx_fine(&((H264Context *)h)->jx); o = h->jx.fines + fine; flags |= JX_FINE;
            for (l = 0; l < 2; l++) for (i = 0; i < 4; i++) { uint32_t *d = (uint32_t *)o->mv[l][4 * i]; const int16_t (*s)[2] = (const int16_t (*)[2])sl->mv_cache[l] + scan8[0] + 8 * i; for (q = 0; q < 4; q++) d[q] = f[4 * l + (i & 2) + (q >> 1)] >= 0 ? AV_RN32A(s[q]) : 0; } }
    }
    /* the line after the next: nobody else writes there. With macroblock pairs two rows are written at a time, so not across the end of the row */
    if (h->jx.solo && !(xy & 1) && xy + 5 < h->jx.total && (!h->jx.mbaff || sl->mb_x + 6 <= h->mb_width)) JX_ZERO128(m + 4);
#if HAVE_BIGENDIAN
    { uint64_t *const d = (uint64_t *)m;
      d[0] = (uint64_t)(kind << 24 | flags << 16 | (qp & 255) << 8 | modes) << 32 | (uint32_t)(sl->slice_num - 1) << 16; d[1] = (uint64_t)(uint32_t)(r->base_number + (r->first - r->base)) << 32 | (r->coded & 0xFFFF) << 16 | (r->coded >> 16) << 8; d[2] = refs; d[3] = (uint64_t)r->dconly << 48 | fine; d[4] = mv[0]; d[5] = mv[1]; d[6] = mv[2]; d[7] = mv[3]; }
#else
    memset(m, 0, 64); m->kind = kind; m->flags = flags; m->qp = qp; m->modes = modes; m->slice = sl->slice_num - 1; m->cell = r->base_number + (r->first - r->base); m->coded = r->coded; m->coded_c = r->coded >> 16; memcpy(&m->u, &refs, 8); m->dconly = r->dconly; m->fine = fine; memcpy(m->mv, mv, 32);
#endif
}
