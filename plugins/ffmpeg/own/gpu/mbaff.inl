// Frames with macroblock pairs (MBAFF). Included by h264gpu.cpp. Lists: lists_mbaff.h, shaders: mbaff*.hlsl, intra_mbaff.hlsl, waves_mbaff.hlsl.
//   prediction: macroblocks of frame pairs into R, those of field pairs into two field pictures, each with the shaders of its kind | all inter macroblocks into
//   packed macroblocks | intra levels there | strengths | loop filter, diagonals of PAIRS | packed macroblocks into F
static bool jx_pairsOpen(H264Gpu* g)
{
    const int W = g->w, H = g->geo[0].h, N = g->geo[0].n, PW = (W * 16 + 31) & ~31, CW = (W * 8 + 31) & ~31, h2 = H / 2; int x, y, q; if (!jx_mem(&g->pairPlaces, N * 32) || !jx_mem(&g->pairPlacesC, N * 32) || !jx_mem(&g->parX, N * 128)) return false;
    DWORD *a = (DWORD*)g->pairPlaces.p, *c = (DWORD*)g->pairPlacesC.p; // where a macroblock of a field pair lies in the picture of its field; both fields alike
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) for (q = 0; q < 4; q++) { const int bx = x * 2 + (q & 1), by = (y >> 1) * 2 + (q >> 1); *a++ = jx_tiled(bx * 8, by * 2 + JX_PAD, PW, g->sb); *a++ = bx * 8 | (by * 2 + JX_PAD) << 16; *c++ = jx_tiled(bx * 4, by * 2, CW, g->sb); *c++ = bx * 4 | by * 2 << 16; }
    for (q = 0; q < 2; q++) if (!jx_mem(&g->rf[q], g->geo[1].elY * g->sb + 512) || !jx_mem(&g->rfc[q], CW * ((h2 * 4 + 31) & ~31) * g->sb) || !jx_tex(&g->trf[q], g->rf[q], W * 16, g->geo[1].rowsY, 1, g->sb) || !jx_tex(&g->trfc[q], g->rfc[q], W * 8, h2 * 4, 1, g->sb)) return false;
    return true;
}
static void jx_pairsPredict(H264Gpu* g, H264Job* j)
{
    const JxLists* o = &j->b->list; const int N = g->n, W = g->w, H = g->h, CW = (W * 8 + 31) & ~31;
    for (int pass = 0; pass < 2; pass++) for (int t = 0; t < 3; t++) { const DWORD S = g->pics, lo = t ? S + (t - 1) * 2 * S : 0, hi = t ? lo + 2 * S : S; int i; bool any = false; for (i = 0; i < o->lumaDraws[pass]; i++) any |= o->luma[pass][i].pic >= lo && o->luma[pass][i].pic < hi; if (!any) continue;
        JxMem *y = t ? &g->rf[t - 1] : &g->r, *c = t ? &g->rfc[t - 1] : &g->rc; const int h = t ? H / 2 : H; const DWORD elR = g->geo[t != 0].elY, elRc = CW * ((h * 4 + 31) & ~31);
        jx_begin(g, y, c); jx_const(g, 1, 0, 0, 0, 0); jx_const(g, 5, N * 64.0, 0, W * 16 + 20, h * 4 + JX_PAD + 1); jx_stream(g, 1, &g->residual.vb); jx_stream(g, 2, &j->b->vWeight); jx_stream(g, 4, &j->vMb); jx_stream(g, 5, &j->vFine); jx_stream(g, 6, &j->b->vWeightOf);
        for (int chroma = 0; chroma < 2; chroma++) { int pic = -1, fine = 0; const JxDraw* d = chroma ? o->chroma[pass] : o->luma[pass]; jx_stream(g, 0, &j->b->vItem); jx_stream(g, 3, chroma ? (t ? &g->pairPlacesC.vb : &g->placesC.vb) : t ? &g->pairPlaces.vb : &g->places.vb); jx_sampler(g, 1, chroma ? (t ? &g->trfc[t - 1] : &g->trc) : t ? &g->trf[t - 1] : &g->tr);
            if (chroma) jx_pair(g, 0, *c, elRc); else { jx_row(g, 0, *y, elR); jx_pair(g, 6, *y, elR); }
            for (i = chroma ? o->chromaDraws[pass] : o->lumaDraws[pass]; i--; d++) { if (d->pic < lo || d->pic >= hi) continue; const int f2 = d->shader >= (chroma ? JX_SH_CHROMA + 8u : 512u); if (f2 != fine) { fine = f2; jx_stream(g, 0, &j->b->vFineItem); if (chroma) jx_row(g, 0, *c, elRc); }
                if ((int)d->pic != pic) { pic = d->pic; const int k = pic - lo, bottom = k & 1; JxSurf* r = t ? g->pic[k >> 1].f + 1 + bottom : g->pic[pic].f; jx_sampler(g, 0, chroma ? &r->tc : &r->ty); if (t && chroma) jx_const(g, 5, N * 64.0, (bottom - (t - 1)) * -2, W * 16 + 20, h * 4 + JX_PAD + 1); /* as in field pictures */ } jx_draw(g, t && chroma ? d->shader - JX_SH_CHROMA + JX_SH_FIELDC0000 : d->shader, d->first, d->count); } }
        if (pass) jx_endOwn(g); else jx_end(g); }
}
static void jx_pairsRest(H264Gpu* g, H264Job* j, JxSurf* f, const float* tab, const float* qpc)
{
    const JxLists* o = &j->b->list; JxBlock* b = j->b; const int N = g->n, W = g->w, H = g->h; const DWORD elRc = ((W * 8 + 31) & ~31) * ((H * 4 + 31) & ~31); int i, k;
    if (o->inter) { jx_packed(g, 0, g->packY, (N + 1) * 64); jx_packed(g, 1, g->packC, (N + 1) * 32); jx_begin(g, &g->packY, &g->packC); jx_stream(g, 0, &b->vMBlock);
        for (i = 0; i < 3; i++) if (o->mPack[i][1]) { jx_stream(g, 3, i ? &g->pairPlaces.vb : &g->places.vb); jx_sampler(g, 0, i ? &g->trf[i - 1] : &g->tr); jx_draw(g, JX_SH_PACKLY, o->mPack[i][0], o->mPack[i][1]); jx_stream(g, 3, i ? &g->pairPlacesC.vb : &g->placesC.vb); jx_sampler(g, 0, i ? &g->trfc[i - 1] : &g->trc); jx_draw(g, JX_SH_PACKLC, o->mPack[i][0], o->mPack[i][1]); }
        jx_end(g); }
    if (o->intra) { static const int sh[6] = { JX_SH_I4M, JX_SH_I8M, JX_SH_I16M, JX_SH_PCMYM, JX_SH_ICM, JX_SH_PCMCM }; jx_const(g, 5, N * 64.0, N * 96.0, 0, 0); jx_packed(g, 0, g->packY, (N + 1) * 64); jx_packed(g, 3, g->packC, (N + 1) * 32); jx_stream(g, 1, &g->packY.vb); jx_stream(g, 2, &g->residual.vb); jx_stream(g, 4, &g->vCells); jx_stream(g, 5, &g->packC.vb);
        for (i = 0; i < o->levels; i++) { jx_begin(g, &g->packY, &g->packC); jx_stream(g, 0, &b->vMUnit); for (k = 0; k < 6; k++) { if (k == 4) g->dev->SetStreamSource(0, &b->vMUnit, N * 128, 4); jx_draw(g, sh[k], o->mLevel[i][k][0], o->mLevel[i][k][1]); } jx_endOwn(g); } }
    // strengths and parameters
    jx_begin(g, &g->parY, &g->parC, &g->parX); jx_stream(g, 0, &g->info.vb); jx_stream(g, 1, &g->mv0.vb); jx_stream(g, 2, &g->mv1.vb); jx_stream(g, 3, &j->vMb); jx_stream(g, 4, &j->vSlice); jx_const(g, 2, 4, 4, 4, 4); jx_const(g, 3, W, 0, 0, 0); jx_const(g, 4, W, 0, 0, 0); g->dev->SetVertexShaderConstantF(8, tab, 104); g->dev->SetVertexShaderConstantF(112, qpc, 52);
    jx_target(g, 0, g->parY, N * 16, JX_BYTES); jx_target(g, 1, g->parC, N * 16, JX_BYTES); jx_target(g, 5, g->parX, N * 32, JX_BYTES); k = o->lists == 2 ? JX_SH_PARAMSM21 : JX_SH_PARAMSM11; jx_draw(g, k, 0, N); jx_draw(g, k + 1, 0, N); jx_draw(g, JX_SH_EXTRA, 0, N); jx_end(g);
    // loop filter. A macroblock needs, from its pair: all vertical edges first, then the horizontal ones of the top macroblock, then those of the bottom one
    jx_packed(g, 0, g->packY, (N + 1) * 64); jx_packed(g, 1, g->packC, (N + 1) * 32); jx_const(g, 2, W, N, 0, 0); jx_stream(g, 0, &b->vMWave); jx_stream(g, 1, &g->parY.vb); jx_stream(g, 2, &g->parC.vb); jx_stream(g, 3, &g->info.vb); jx_stream(g, 4, &g->packY.vb); jx_stream(g, 5, &g->packC.vb); jx_stream(g, 7, &g->parX.vb);
    { static const struct { short luma, chroma, perY, perC, pass; } kinds[8] = { { JX_SH_M_LEFTA, JX_SH_M_CHROMAA, 2, 2, 0 }, { JX_SH_M_LEFTB, JX_SH_M_CHROMAB, 4, 4, 0 }, { JX_SH_M_LUMAV, JX_SH_M_CHROMAV, 4, 4, 1 }, { JX_SH_M_LUMAH0, JX_SH_M_CHROMAH0, 4, 2, 2 }, { JX_SH_M_LUMAH1, JX_SH_M_CHROMAH1, 4, 2, 2 }, { JX_SH_M_LUMAH2, JX_SH_M_CHROMAH2, 4, 2, 2 }, { JX_SH_M_LUMAH0, JX_SH_M_CHROMAH0, 4, 2, 3 }, { JX_SH_M_LUMAH1, JX_SH_M_CHROMAH1, 4, 2, 3 } };
      for (i = 0; i < o->mWaves; i++) for (int pass = 0; pass < 4; pass++) { bool open = false; for (k = 0; k < 8; k++) { const DWORD a = o->mRange[i][k][0], n = o->mRange[i][k][1]; if (kinds[k].pass != pass || !n) continue; if (!open) jx_begin(g, &g->packY, &g->packC); open = true; jx_draw(g, kinds[k].luma, a * kinds[k].perY, n * kinds[k].perY); jx_draw(g, kinds[k].chroma, a * kinds[k].perC, n * kinds[k].perC); } if (open) jx_endOwn(g); } } // jx_end is not enough: the horizontal edges then see chroma from before the vertical ones (console, 2026-12-30: CVMA1_TOSHIBA_B picture 0, 696 samples; the same values appear in pc/emu.js with STALE=1)
    // the finished picture
    jx_begin(g, &f->y, &g->rc); jx_const(g, 4, W, 0, 0, 0); jx_stream(g, 0, &b->vMBlock); jx_stream(g, 2, &g->packC.vb); jx_stream(g, 3, &g->places.vb); jx_stream(g, 1, &g->packY.vb); jx_pair(g, 0, f->y, g->elY); jx_pair(g, 6, f->y, g->elY); jx_draw(g, JX_SH_PLACE8, o->mOut[0][0], o->mOut[0][1]); jx_draw(g, JX_SH_WEAVEMY, o->mOut[1][0], o->mOut[1][1]);
    jx_stream(g, 1, &g->packC.vb); jx_stream(g, 3, &g->placesC.vb); jx_pair(g, 0, g->rc, elRc); jx_pair(g, 6, g->rc, elRc); jx_draw(g, JX_SH_PLACE4, o->mOut[2][0] * 4, o->mOut[2][1] * 4); jx_draw(g, JX_SH_WEAVEMC, o->mOut[1][0], o->mOut[1][1]); jx_endOwn(g);
    jx_begin(g, &f->c); jx_stream(g, 0, &g->allC.vb); jx_sampler(g, 0, &g->trc); jx_const(g, 2, 2, W * 8 + 1, JX_PAD + 1, JX_PAD + H * 4); jx_pair(g, 6, f->c, g->elC); jx_draw(g, JX_SH_SHIFT, 0, g->nAllC); jx_end(g);
}
