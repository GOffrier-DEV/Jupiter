/* Lists for frames with macroblock pairs (MBAFF), included by lists.h. Everything after the prediction works on packed macroblocks: luma 64 elements per
   macroblock (one element = 4 lines of one column, in the macroblock's OWN lines), chroma 32. Layouts: shaders/waves.hlsl; units: shaders/intra_mbaff.hlsl.
   One thread, after all jx_rows. */
#define JX_NOSAMPLE 0xFFFFFFu
static __inline jx32 jx_elY(int mb, int x, int y) { return (jx32)mb * 64 + (y >> 3) * 32 + (x >> 3) * 16 + (x >> 2 & 1) * 8 + (y >> 2 & 1) * 4 + (x & 3); }
static __inline jx32 jx_elC(int mb, int x, int y) { return (jx32)mb * 32 + (y >> 2) * 16 + (x >> 2) * 8 + (y >> 1 & 1) * 4 + (x & 3); }
typedef struct JxPairs { const H264Mb* m; int W, cip; } JxPairs;
#define JX_ISFIELD(i) (m0[i].flags >> 5 & 1)
/* 0 = done, 3 = the records make no sense */
static int jx_pairs(JxBuilder* b, const H264Head* p, const H264Mb* m0, JxLists* o)
{
    const int W = b->w, H = b->h, N = b->n, cip = p->constrained_intra; const jx32 zeroBlock = o->zero; int i, x, y, k, q, a, maxLevel = 0;
    jx32 *const levY = o->mUnit + 40 * N, *const levC = levY + 4 * N; jx32 (*cn)[6] = (jx32 (*)[6])(levC + N); /* counts, then places, per level: i4, i8, i16, pcm, chroma, chroma pcm */
    jx32* d; int l;
    if (H & 1) return 3; for (y = 0; y < H; y += 2) for (x = 0; x < W; x++) { i = y * W + x; if ((m0[i].flags ^ m0[i + W].flags) & JX_FIELD || m0[i].slice != m0[i + W].slice) return 3; }
    memset(levY, 0, (size_t)N * 20); memset(cn, 0, (size_t)(JX_MAX_LEVELS + 1) * 24);
    /* two walks over the intra macroblocks in decoding order: 0 levels, 1 the units */
    for (k = 0; k < 2; k++) {
        jx32* base = o->mUnit; if (k) { jx32 at = 0, ac = 0; for (l = 1; l <= maxLevel; l++) { for (q = 0; q < 6; q++) { const jx32 c = cn[l][q], per = q == 0 || q == 1 ? 1 : 4; jx32* z = q < 4 ? &at : &ac; o->mLevel[l - 1][q][0] = *z * per; o->mLevel[l - 1][q][1] = c * per; cn[l][q] = *z; *z += c; } } o->nUnit = at; o->nCunit = ac; }
        if (o->intra) for (y = 0; y < H; y += 2) for (x = 0; x < W; x++) { int b1; for (b1 = 0; b1 < 2; b1++) {
            const int im = (y + b1) * W + x, pt = y * W + x; const H264Mb* const m = m0 + im; const int kind = m->kind, f = JX_ISFIELD(im), slice = m->slice; int lv, needL, needT, needC;
            /* neighbours by their place in the picture. Pairs: A left, B above, C above right, D above left */
#define JX_PAIR(c, at) ((c) && m0[at].slice == slice)
#define JX_USE(at) (!cip || m0[at].kind)
            const int A = JX_PAIR(x, pt - 1), B = JX_PAIR(y, pt - 2 * W), C = JX_PAIR(y && x + 1 < W, pt - 2 * W + 1), D = JX_PAIR(y && x, pt - 2 * W - 1); int up = -1, upY = 0, ur = -1, urY = 0, co = -1, coY = 0, lm = 0 /* 0 same kind, 1 field pair beside a frame macroblock, 2 the other way */, la[2], lb[2], ly[2] /* left: macroblocks and first line, per half of 8 lines */, h;
            if (kind == JX_INTER) continue;
#define JX_ABOVE(pr, X, mb, yy) { const int t_ = pt - 2 * W + (X); const int L_ = f ? 30 + b1 : 31; if (JX_ISFIELD(t_)) { mb = t_ + (L_ & 1) * W; yy = L_ >> 1; } else { mb = t_ + W; yy = L_ - 16; } if (!JX_USE(mb)) mb = -1; }
            if (!f && b1) { up = pt; upY = 15; if (!JX_USE(up)) up = -1; if (A) { const int t = pt - 1; if (JX_ISFIELD(t)) { co = t + W; coY = 7; } else { co = t; coY = 15; } if (!JX_USE(co)) co = -1; } }
            else { if (B) JX_ABOVE(B, 0, up, upY) if (C) JX_ABOVE(C, 1, ur, urY) if (D) JX_ABOVE(D, -1, co, coY) }
            la[0] = la[1] = lb[0] = lb[1] = -1; ly[0] = 0; ly[1] = 8;
            if (A) { const int t = pt - 1, lf = JX_ISFIELD(t); if (lf == f) { la[0] = la[1] = JX_USE(im - 1) ? im - 1 : -1; } else if (!f) { lm = 1; if (JX_USE(t) && JX_USE(t + W)) { la[0] = la[1] = t; lb[0] = lb[1] = t + W; } ly[0] = b1 * 8; ly[1] = b1 * 8 + 4; } else { lm = 2; la[0] = JX_USE(t) ? t : -1; la[1] = JX_USE(t + W) ? t + W : -1; ly[0] = ly[1] = 0; } }
            /* left samples of 8 lines: where they start (luma), level of the blocks they come from */
#define JX_LEFTREC(h, r) { if (la[h] < 0) { (r)[0] = JX_NOSAMPLE; (r)[1] = 0; } else { (r)[0] = jx_elY(la[h], 15, ly[h]) * 8 + lm; (r)[1] = lm == 1 ? jx_elY(lb[h], 15, ly[h]) : (jx32)b1; } }
#define JX_LEFTLEV(h, v) if (la[h] >= 0) { const int z_ = la[h] * 4; if (lm == 2) { JX_TOP(v, levY[z_ + 1]) JX_TOP(v, levY[z_ + 3]) } else { const int w_ = (ly[h] >> 3) * 2 + 1; JX_TOP(v, levY[z_ + w_]) if (lm == 1) JX_TOP(v, levY[lb[h] * 4 + w_]) } }
#define JX_TOP(v, z) { const int t_ = (int)(z); if (t_ > v) v = t_; }
#define JX_AT(mb, yy, xx) levY[(mb) * 4 + ((yy) >> 3) * 2 + (xx)]
            { const int cm = m->modes >> 2 & 3, md = m->modes & 3; int cqm = 0, ccq = 0; 
              { const int fl = m->flags, c = m->coded; for (q = 0; q < 4; q++) if ((c >> 4 * q & 15) || (kind == JX_I16x16 && (fl & JX_LUMA_DC))) cqm |= 1 << q; for (q = 0; q < 4; q++) if ((m->coded_c >> q & 0x11) || (fl & JX_CHROMA_DC)) ccq |= 1 << q; }
              if (kind == JX_PCM) { if (!k) { for (q = 0; q < 4; q++) levY[im * 4 + q] = 1; levC[im] = 1; if (maxLevel < 1) maxLevel = 1; cn[1][3]++; cn[1][5]++; } else { d = base + 8 * cn[1][3]++; d[0] = m->cell; d[7] = im * 4; d = base + 32 * N + 8 * cn[1][5]++; d[0] = m->cell; d[7] = im; } continue; }
              if (kind == JX_I16x16) { if (!k) { lv = 0; if (md != 0) { JX_LEFTLEV(0, lv) JX_LEFTLEV(1, lv) } if (md != 1 && up >= 0) { JX_TOP(lv, JX_AT(up, upY, 0)) JX_TOP(lv, JX_AT(up, upY, 1)) } if (md == 3 && co >= 0) JX_TOP(lv, JX_AT(co, coY, 1)) lv++; for (q = 0; q < 4; q++) levY[im * 4 + q] = lv; if (lv >= JX_MAX_LEVELS) return 3; if (lv > maxLevel) maxLevel = lv; cn[lv][2]++; }
                  else { d = base + 8 * cn[levY[im * 4]][2]++; d[0] = up < 0 ? JX_NOSAMPLE : jx_elY(up, 0, upY) * 8 + (upY & 3); d[1] = co < 0 ? JX_NOSAMPLE : jx_elY(co, 15, coY) * 8 + (coY & 3); JX_LEFTREC(0, d + 2) JX_LEFTREC(1, d + 4) if (la[0] < 0 || la[1] < 0) d[2] = JX_NOSAMPLE; d[6] = (jx32)im * 4 | (jx32)cqm << 16; d[7] = (jx32)im * 4 | (jx32)md << 16; } }
              else for (q = 0; q < 4; q++) { const int qx = q & 1, qy = q >> 1, uk = kind == JX_I8x8;
                  /* the neighbours of this 8x8 block */
                  const int u = qy ? im : up, uy = qy ? 7 : upY, r = q == 0 ? up : q == 1 ? ur : q == 2 ? im : -1, ry = q == 2 ? 7 : q == 0 ? upY : urY, rx = q == 1 ? 0 : 8; int c, cy, cx;
                  if (q == 0) { c = co; cy = coY; cx = 15; } else if (q == 1) { c = up; cy = upY; cx = 7; } else if (q == 3) { c = im; cy = 7; cx = 7; } else { /* line 7 of the left column */ cx = 15; if (!A) c = -1, cy = 0; else if (lm == 0) c = im - 1, cy = 7; else if (lm == 1) c = pt - 1 + W, cy = b1 * 8 + 3; else c = pt - 1, cy = 14 + b1; if (c >= 0 && !JX_USE(c)) c = -1; }
                  if (!k) { int m4[4], j; lv = 0; if (uk) m4[0] = m4[1] = m4[2] = m4[3] = m->u.pred[q]; else for (j = 0; j < 4; j++) m4[j] = m->u.pred[q * 2 + (j >> 1)] >> 4 * (j & 1) & 15; needL = needT = needC = 0; { int needR = 0; for (j = 0; j < 4; j++) { const int M = m4[j]; if (M > 8) return 3; if (M != 0 && M != 3 && M != 7) needL = 1; if (M != 1 && M != 8) needT = 1; if (M >= 4 && M <= 6) needC = 1; if (M == 3 || M == 7) needR = 1; } if (uk) needC = 1, needR |= needT;
                      if (needL || needC) { if (qx) JX_TOP(lv, levY[im * 4 + q - 1]) else JX_LEFTLEV(qy, lv) } if ((needT || needC) && u >= 0) JX_TOP(lv, JX_AT(u, uy, qx)) if (needR && r >= 0) JX_TOP(lv, JX_AT(r, ry, rx >> 3)) if (needC && c >= 0) JX_TOP(lv, JX_AT(c, cy, cx >> 3)) }
                      lv++; if (lv >= JX_MAX_LEVELS) return 3; if (lv > maxLevel) maxLevel = lv; levY[im * 4 + q] = lv; cn[lv][uk]++; }
                  else { d = base + 8 * cn[levY[im * 4 + q]][uk]++; d[0] = u < 0 ? JX_NOSAMPLE : jx_elY(u, qx * 8, uy) * 8 + (uy & 3); d[1] = r < 0 ? JX_NOSAMPLE : jx_elY(r, rx, ry) * 8 + (ry & 3); d[2] = c < 0 ? JX_NOSAMPLE : jx_elY(c, cx, cy) * 8 + (cy & 3); if (qx) { d[3] = jx_elY(im, 7, qy * 8) * 8; d[4] = 0; } else JX_LEFTREC(qy, d + 3)
                      if (uk) d[5] = m->u.pred[q]; else { const jx32 s0 = m->u.pred[q * 2], s1 = m->u.pred[q * 2 + 1]; d[5] = (s0 & 15) | (s0 >> 4) << 8 | (s1 & 15) << 16 | (s1 >> 4) << 24; } d[6] = cqm >> q & 1 ? (jx32)(im * 4 + q) : zeroBlock; d[7] = (jx32)im * 4 + q; } }
              /* chroma: 8 lines, the same macroblocks */
              if (!k) { lv = 0; if (cm != 2) for (h = 0; h < 2; h++) if (la[h] >= 0) { JX_TOP(lv, levC[la[h]]) if (lm == 1) JX_TOP(lv, levC[lb[h]]) } if (cm != 1 && up >= 0) JX_TOP(lv, levC[up]) if (cm == 3 && co >= 0) JX_TOP(lv, levC[co]) lv++; levC[im] = lv; if (lv >= JX_MAX_LEVELS) return 3; if (lv > maxLevel) maxLevel = lv; cn[lv][4]++; }
              else { const int uc = upY == 15 ? 7 : 6, cc = coY == 7 ? 3 : coY == 15 ? 7 : 6; d = base + 32 * N + 8 * cn[levC[im]][4]++; d[0] = up < 0 ? JX_NOSAMPLE : jx_elC(up, 0, uc) * 8 + (uc & 1); d[1] = co < 0 ? JX_NOSAMPLE : jx_elC(co, 7, cc) * 8 + (cc & 1);
                  for (h = 0; h < 2; h++) if (la[h] < 0) { d[2 + 2 * h] = JX_NOSAMPLE; d[3 + 2 * h] = 0; } else { const int yc = lm == 0 ? h * 4 : lm == 1 ? b1 * 4 + h * 2 : 0; d[2 + 2 * h] = jx_elC(la[h], 7, yc) * 8 + lm; d[3 + 2 * h] = lm == 1 ? jx_elC(lb[h], 7, yc) : (jx32)b1; }
                  d[6] = (jx32)im | (jx32)cm << 16; d[7] = (jx32)ccq; } } } } }
    o->levels = maxLevel;
    /* ---- what goes into the packed macroblocks after the prediction, and out of them at the end */
    { jx32* z = o->mBlock; for (a = 0; a < 3; a++) { o->mPack[a][0] = (jx32)(z - o->mBlock); for (y = a == 2 ? 1 : 0; y < H; y += a ? 2 : 1) for (x = 0; x < W; x++) { i = y * W + x; if (m0[i].kind || JX_ISFIELD(i) != (a > 0)) continue; for (q = 0; q < 4; q++) *z++ = (jx32)i * 4 + q; } o->mPack[a][1] = (jx32)(z - o->mBlock) - o->mPack[a][0]; }
      for (a = 0; a < 2; a++) { o->mOut[a][0] = (jx32)(z - o->mBlock); for (i = 0; i < N; i++) if (JX_ISFIELD(i) == a) for (q = 0; q < 4; q++) { const jx32 v = (jx32)i * 4 + q; *z++ = a ? v : v | v << 16; } o->mOut[a][1] = (jx32)(z - o->mBlock) - o->mOut[a][0]; }
      o->mOut[2][0] = (jx32)(z - o->mBlock); for (i = 0; i < N; i++) if (!JX_ISFIELD(i)) *z++ = (jx32)i | (jx32)i << 16; o->mOut[2][1] = (jx32)(z - o->mBlock) - o->mOut[2][0]; }
    /* ---- loop filter: diagonals x + 2 * pair row. Entries: macroblock | macroblock above its upper edge. Kinds: 0, 1 left edge between a frame and a field pair (0: this one is
       a frame pair, per macroblock; 1: field, per pair), 2 vertical edges, 3 horizontal edges of the top macroblock, 4 of a top field macroblock below a frame pair, 5 of a frame
       macroblock below a field pair, 6 horizontal edges of the bottom macroblock, 7 of a bottom field macroblock below a frame pair */
    { const int P = H / 2, waves = W + 2 * (P - 1); jx32* z = o->mWave; int w, kd; if (waves > 512) return 3; o->mWaves = waves;
      for (w = 0; w < waves; w++) for (kd = 0; kd < 8; kd++) { o->mRange[w][kd][0] = (jx32)(z - o->mWave) / 2; for (y = 0; y < P; y++) { const int X = w - 2 * y; int pt, f, af, bt; if (X < 0 || X >= W) continue; pt = 2 * y * W + X; f = JX_ISFIELD(pt); af = y ? JX_ISFIELD(pt - 2 * W) : f;
#define JX_PUTW(mb, ab) { z[0] = (jx32)(mb); z[1] = (jx32)(ab); z += 2; }
              bt = pt + W; switch (kd) { case 0: if (X && !f && JX_ISFIELD(pt - 1)) { JX_PUTW(pt, 0) JX_PUTW(bt, 0) } break; case 1: if (X && f && !JX_ISFIELD(pt - 1)) JX_PUTW(pt, 0) break; case 2: JX_PUTW(pt, 0) JX_PUTW(bt, 0) break;
                  case 3: if (!y) JX_PUTW(pt, N) else if (f == af) JX_PUTW(pt, f ? pt - 2 * W : pt - W) break; case 4: if (y && f && !af) JX_PUTW(pt, pt - W) break; case 5: if (y && !f && af) JX_PUTW(pt, pt - 2 * W) break;
                  case 6: if (!f) JX_PUTW(bt, pt) else if (!y) JX_PUTW(bt, N) else if (af) JX_PUTW(bt, bt - 2 * W) break; default: if (y && f && !af) JX_PUTW(bt, pt - W) } }
          o->mRange[w][kd][1] = (jx32)(z - o->mWave) / 2 - o->mRange[w][kd][0]; } }
    return 0;
}
