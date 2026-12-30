// The loop filter for the whole picture at once: chroma in one pass, luma in five (see the heads of the two shaders). Included by h264gpu.cpp.
// WITHOUT THIS FOLDER the library builds and decodes the same samples, only slower (waves).
// one pass of the luma filter over the classes of macroblocks (JxLists.kind); variant(class) = shader, per = vertices per macroblock
template <class V> static void jx_classes(H264Gpu* g, const JxLists* o, int per, V variant) { DWORD first = 0, count = 0; int last = -1; for (int k = 0; k < JX_CLASSES; k++) { if (!o->kind[k][1]) continue; const int v = variant(k); if (v != last && count) { jx_draw(g, last, first * per, count * per); count = 0; } if (!count) first = o->kind[k][0]; last = v; count += o->kind[k][1]; } if (count) jx_draw(g, last, first * per, count * per); }
struct JxFar { int operator()(int k) { return JX_SH_FAR0 + (k >> 3); } }; struct JxVert { int operator()(int k) { return JX_SH_VERT0 + (k >> 3); } }; struct JxCorner { int operator()(int k) { return JX_SH_CORNER00 + (k >> 3) + (k >> 2 & 1) * 2; } }; struct JxStrip { int operator()(int k) { return JX_SH_STRIP000 + (k >> 3) + (k >> 2 & 1) * 2 + (k >> 1 & 1) * 4; } };
struct JxHorzT { int operator()(int k) { return JX_SH_HORZT00 + (k >> 3 & k & 1) + (k >> 1 & 1) * 2; } }; struct JxHorzB { int operator()(int k) { return JX_SH_HORZB00 + (k >> 3 ? 1 : k & 2); } };
static bool jx_fastPlaces(H264Gpu* g)
{
    const int W = g->w, H = g->h, PW = (W * 16 + 31) & ~31, N = g->geo[0].n /* number of the entry for outside, also for fields */; int x, y, q; if (!jx_mem(&g->filter, (W + 1) * (H + 1) * 48)) return false; DWORD* f = (DWORD*)g->filter.p;
#define JX_IN(x, y) ((x) >= 0 && (y) >= 0 && (x) < W && (y) < H)
#define JX_PI(x, y) (JX_IN(x, y) ? (DWORD)((y) * W + (x)) : (DWORD)N)
#define JX_OFF(x, y, bx, by) (JX_IN(x, y) ? jx_tiled((x) * 16 + (bx) * 8, (y) * 4 + (by) * 2 + JX_PAD, PW, g->sb) : g->elY)
    for (y = 0; y <= H; y++) for (x = -1; x < W; x++, f += 12) { f[0] = (x & 0xFFFF) | (y + 1) << 16; /* one macroblock row of border above */ f[1] = JX_PI(x, y); f[2] = JX_PI(x, y - 1); f[3] = JX_OFF(x, y, 0, 0); f[4] = JX_OFF(x, y, 1, 0); f[5] = JX_OFF(x, y, 0, 1); f[6] = JX_OFF(x, y, 1, 1); f[7] = JX_OFF(x, y - 1, 0, 1); f[8] = JX_OFF(x, y - 1, 1, 1); f[9] = JX_OFF(x + 1, y, 0, 0); f[10] = JX_OFF(x + 1, y, 0, 1); f[11] = JX_PI(x + 1, y); }
    for (q = 0; q < 4; q++) { const int ex = q >> 1, ey = q & 1, w = W + 1 - ex, h = H + 1 - ey; if (!jx_mem(&g->cross[q], w * h * 4)) return false; DWORD* t = (DWORD*)g->cross[q].p; for (y = 0; y < h; y++) for (x = 0; x < w; x++) *t++ = jx_tiled((x * 2 + ex) * 4, (y * 2 + ey) * 2 + JX_PAD, g->pitchC, g->sb); }
    __sync(); return true;
}
static bool jx_fastOpen(H264Gpu* g) { return jx_mem(&g->s, g->elY * g->sb + 512) && jx_mem(&g->columns, (g->n + 1) * 40 * g->sb) && jx_tex(&g->ts, g->s, g->w * 16, g->rowsY, 1, g->sb); }
static void jx_fast(H264Gpu* g, H264Job* j, JxSurf* f)
{
    const int N = g->geo[0].n /* number of the entry for outside, also for fields */, W = g->w, H = g->h; const JxLists* o = &j->b->list; int i;
    // chroma filter
    jx_begin(g, &f->c); jx_stream(g, 0, &g->parC.vb); jx_sampler(g, 0, &g->trc); jx_pair(g, 0, f->c, g->elC); for (i = 0; i < 4; i++) { const int k = i == 0 ? 0 : i == 1 ? 2 : i == 2 ? 1 : 3, w = W + 1 - (k >> 1), h = H + 1 - (k & 1); jx_stream(g, 1, &g->cross[k].vb); jx_const(g, 1, W, H, w, N); jx_draw(g, JX_SH_CF00 + k, 0, w * h); } jx_end(g);
    // luma filter
    jx_stream(g, 0, &g->filter.vb); jx_stream(g, 3, &j->b->vOrder); jx_stream(g, 1, &g->parY.vb); jx_stream(g, 2, &g->columns.vb); jx_sampler(g, 0, &g->tr); jx_sampler(g, 1, &g->ts); jx_const(g, 2, 0, 0, 0, 0); jx_const(g, 4, (N + 1) * 16.0, (N + 1) * 32.0, 0, 0); jx_row(g, 0, f->y, g->elY + (g->sb == 8 ? 64 : 16)); jx_row(g, 1, g->s, g->elY + (g->sb == 8 ? 64 : 16)); jx_packed(g, 3, g->columns, (N + 1) * 40);
#define JX_PASS(X, own) jx_begin(g, &f->y, &g->s, &g->columns); X if (own) jx_endOwn(g); else jx_end(g);
    JX_PASS(jx_classes(g, o, 4, JxFar());, false) JX_PASS(jx_classes(g, o, 1, JxCorner());, true) JX_PASS(jx_classes(g, o, 1, JxStrip());, false) JX_PASS(jx_classes(g, o, 4, JxVert());, true) JX_PASS(jx_classes(g, o, 3, JxHorzT()); jx_classes(g, o, 3, JxHorzB());, false)
}
