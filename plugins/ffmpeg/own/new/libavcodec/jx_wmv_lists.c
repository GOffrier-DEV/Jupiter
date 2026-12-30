/* records.h -> lists for shaders, progressive pictures without overlap. Only to measure what this step costs: two passes, count and write; no bitstream, no pixel.
 * Order: macroblocks in raster order inside every draw (4 % more GPU time than texel order). Output: cached memory, written back line by line at the end */
#include "libavutil/mem.h"
#include "jx_wmv_pipe.h"
#include "jx_wmv_lists.h"
#include "jx_wmv_fast.h"
typedef struct Room { uint32_t *co, *luma, *chroma, *lf[8]; uint32_t *ey, *ec; uint16_t *at; int w, h, mbs; } Room;
static Room R; JxWmvListCount ff_jx_lists_count;
static uint32_t tiled(uint32_t x, uint32_t y, uint32_t w) { const uint32_t a = (w + 31) & ~31u, m = ((x >> 5) + (y >> 5) * (a >> 5)) << 7, i = (x & 7) + ((y & 6) << 2), o = (m << 2) + ((i << 2 & ~15u) << 1) + (i << 2 & 15) + ((y & 8) << 5) + ((y & 1) << 4); return (((o & ~511u) << 3) + ((o & 448) << 2) + (o & 63) + ((y & 16) << 7) + ((((((y & 8) >> 2) + (x >> 3)) & 3) << 6))) >> 2; }
static int room(int w, int h)
{
    const int n = w * h; if (R.w == w && R.h == h) return 0; R.w = w; R.h = h; R.mbs = n; R.co = av_malloc(n * 6 * 128 + 128); R.luma = av_malloc(n * 16 * 24); R.chroma = av_malloc(n * 8 * 32); for (int i = 0; i < 8; i++) R.lf[i] = av_malloc(n * (i & 1 ? 2 : 8) * 12); R.at = av_malloc(n * 6 * 2); R.ey = av_malloc(n * 16); R.ec = av_malloc(n * 8);
    if (!R.co || !R.luma || !R.chroma || !R.at || !R.ey || !R.ec) return -1; for (int y = 0; y < h * 2; y++) for (int x = 0; x < w * 2; x++) R.ey[y * w * 2 + x] = tiled(x * 8, y * 2 + 4, w * 16); for (int y = 0; y < h * 2; y++) for (int x = 0; x < w; x++) R.ec[y * w + x] = tiled(x * 8, y * 2 + 4, w * 8); return 0;
}
#define PACK(a, b) ((uint32_t)(b) << 16 | ((a) & 0xffff))
static av_always_inline uint32_t *luma2(uint32_t *q, int sx, int row, uint32_t e, uint32_t res, int x, int r) { q[0] = PACK(sx + 4, row); q[1] = 0; q[2] = e; q[3] = res; q[4] = PACK(x, r); q[5] = 0; q[6] = PACK(sx + 8, row); q[7] = 0; q[8] = e + 8; q[9] = res + 8; q[10] = PACK(x + 4, r); q[11] = 0; return q + 12; }
static void coefficients(const JxWmvJob *j, int n, uint32_t *next)            /* to their type's range and in the shader's order */
{
#if HAVE_BIGENDIAN
    jxv_wmv_gpu_blocks(j->blk, R.at, (int16_t *)R.co, n, next[1]);
#else
    (void)next; for (int k = 0; k < n; k++) memcpy(R.co + R.at[k] * 32, j->blk[k], 128);
#endif
}
int ff_jx_lists(const JxWmvJob *j, int copy)
{
    const JxWmvSeg *const g = &j->seg[0]; const VC1Context *const v = j->ctx[0]; const int w = v->s.mb_width, h = v->s.mb_height, n = w * h; uint32_t count[5] = { 0 }, first[5], nl[1024] = { 0 }, nc[16] = { 0 }; int draws = 0, zero; uint32_t *lp[1024], *cp[16];
    if (g->interlaced || g->field || g->smooth || g->copy || j->nseg != 1 || room(w, h) < 0) return -1; memset(&ff_jx_lists_count, 0, sizeof ff_jx_lists_count);
    /* pass 1: blocks per type, vertices per draw. Luma key: list 512, reference 256, fraction 16 values, phase 4, residual 2; intra: the last one */
    for (int i = 0; i < n; i++) {
        const JxWmvMb *const m = &j->mb[i]; const unsigned c = m->coded; if (m->intra) count[0] += jx_wmv_bits6(m->intra); if (c) { if (!m->type) count[1] += jx_wmv_bits6(c); else for (unsigned t = m->type, b = c; b; b >>= 1, t >>= 4) if (b & 1) count[1 + (t & 15)]++; }
        if (m->intra) { nl[1023] += jx_wmv_bits6(m->intra & 15); if (m->intra & 16) nc[15] += 4; }
        { const int avg = m->npred && (j->pred[m->pred + m->npred - 1].flags & JX_WMV_AVG);
        for (int k = 0; k < m->npred; k++) { const JxWmvPred *const p = &j->pred[m->pred + k]; const int f = p->flags, second = !!(f & JX_WMV_AVG), end = !avg || second, ref = !!(f & JX_WMV_NEXT);
            if (f & JX_WMV_CHROMA) nc[second * 8 + ref * 4 + (p->sy & 1) * 2 + (end && (c & 48))] += 4;
            else { const unsigned key = second * 512 + ref * 256 + (p->frac & 15) * 8 + (p->sy & 3) * 2; if (f & JX_WMV_8) nl[key + (end && (c >> ((p->at & 8) >> 3 | (p->at >> 6 & 2)) & 1))] += 2; else { const int r = end ? jx_wmv_bits6(c & 15) : 0; nl[key + 1] += 2 * r; nl[key] += 8 - 2 * r; } } } }
    }
    { uint32_t a = 0; for (int i = 0; i < 5; i++) { first[i] = a; a += count[i]; } zero = a; } { uint32_t *q = R.luma; for (int k = 0; k < 2; k++) { for (int i = k * 512; i < (k + 1) * 512; i++) if (i != 1023) { lp[i] = q; q += nl[i] * 6; draws += nl[i] != 0; } } lp[1023] = q; q += nl[1023] * 6; draws += nl[1023] != 0; ff_jx_lists_count.luma = (q - R.luma) / 6; q = R.chroma; for (int i = 0; i < 16; i++) { cp[i] = q; q += nc[i] * 8; draws += nc[i] != 0; } ff_jx_lists_count.chroma = (q - R.chroma) / 8; }
    /* pass 2 */
    for (int i = 0, y = 0; y < h; y++) for (int x = 0; x < w; x++, i++) {
        const JxWmvMb *const m = &j->mb[i]; const unsigned c = m->coded, have = c | m->intra; uint32_t at[6]; const uint32_t *const ey = &R.ey[y * 4 * w + x * 2], *const ec = &R.ec[y * 2 * w + x]; uint32_t b = m->blk;
        for (int k = 0; k < 6; k++) { if (!(have >> k & 1)) { at[k] = zero * 16; continue; } { const int t = m->intra >> k & 1 ? 0 : 1 + (m->type >> 4 * k & 15); const uint32_t a = first[t]++; R.at[b++] = a; at[k] = a * 16; } }
        if (m->intra) { uint32_t *q = lp[1023]; for (int k = 0; k < 4; k++) if (m->intra >> k & 1) { q[0] = q[1] = q[4] = q[5] = 0; q[2] = ey[(k & 1) + (k >> 1) * w * 2]; q[3] = at[k]; q += 6; } lp[1023] = q; if (m->intra & 16) { q = cp[15]; for (int k = 0; k < 4; k++) { const uint32_t e = (k & 1) * 8, o = e + (k >> 1) * 4; q[0] = q[1] = q[4] = q[6] = q[7] = 0; q[2] = ec[(k >> 1) * w] + e; q[3] = at[4] + o; q[5] = at[5] + o; q += 8; } cp[15] = q; } }
        { const int avg = m->npred && (j->pred[m->pred + m->npred - 1].flags & JX_WMV_AVG);
        for (int k = 0; k < m->npred; k++) { const JxWmvPred *const p = &j->pred[m->pred + k]; const int f = p->flags, second = !!(f & JX_WMV_AVG), end = !avg || second, ref = !!(f & JX_WMV_NEXT), sx = p->sx, sy = p->sy;
            if (f & JX_WMV_CHROMA) { uint32_t **const u = &cp[second * 8 + ref * 4 + (sy & 1) * 2 + (end && (c & 48))], *q = *u; const uint32_t fr = PACK((p->frac & 3) * 2, (p->frac >> 2) * 2); const int r = (sy >> 1) + 4;
                for (int s = 0; s < 4; s++) { const int dx = (s & 1) * 4, dy = s >> 1; const uint32_t o = dx * 2 + dy * 4; q[0] = PACK(sx + dx, r + dy * 2); q[1] = 0; q[2] = ec[dy * w] + dx * 2; q[3] = at[4] + o; q[4] = PACK(x * 8 + dx, y * 4 + dy * 2 + 4); q[5] = at[5] + o; q[6] = fr; q[7] = 0; q += 8; } *u = q; }
            else { uint32_t **const u = &lp[second * 512 + ref * 256 + (p->frac & 15) * 8 + (sy & 3) * 2]; const int r = (sy >> 2) + 4;
                if (f & JX_WMV_8) { const int s = (p->at & 8) >> 3 | (p->at >> 6 & 2); uint32_t **const z = u + (end && (c >> s & 1)); *z = luma2(*z, sx, r, ey[(s & 1) + (s >> 1) * w * 2], at[s], x * 16 + (s & 1) * 8, y * 4 + (s & 2) + 4); }
                else for (int s = 0; s < 4; s++) { uint32_t **const z = u + (end && (c >> s & 1)); *z = luma2(*z, sx + (s & 1) * 8, r + (s & 2), ey[(s & 1) + (s >> 1) * w * 2], at[s], x * 16 + (s & 1) * 8, y * 4 + (s & 2) + 4); } } } }
    }
    if (copy) coefficients(j, zero, first); memset(R.co + zero * 32, 0, 128);
    if (g->filter == 2) {                                                   /* I and B pictures: every edge, the same lists always */
        uint32_t *q[8]; for (int k = 0; k < 8; k++) q[k] = R.lf[k];
        for (int i = 0, y = 0; y < h; y++) for (int x = 0; x < w; x++, i++) { const uint8_t *const f = j->mb[i].filter; uint32_t any; memcpy(&any, f, 4); const uint32_t *const ey = &R.ey[y * 4 * w + x * 2], *const ec = &R.ec[y * 2 * w + x];
            /* element before the edge: upper row or left column lies in another 8x8 block, or 4 further inside this one */
#define E3(k, X, R_, A, B) { uint32_t *z = q[k]; z[0] = PACK(X, (R_) + 4); z[1] = A; z[2] = B; q[k] = z + 3; }
            if (any) for (int s = 0; s < 4; s++) { const unsigned b = f[s]; const int X = x * 16 + (s & 1) * 8, Y = y * 4 + (s & 2); const uint32_t *const e = ey + (s & 1) + (s >> 1) * w * 2; if (!b) continue;
                if (b & 12) { const uint32_t up = e[-2 * w] + 4; if (b & 8) E3(0, X, Y, up, *e) if (b & 4) E3(0, X + 4, Y, up + 8, *e + 8) } if (b & 192) { if (b & 128) E3(2, X, Y + 1, *e, *e + 4) if (b & 64) E3(2, X + 4, Y + 1, *e + 8, *e + 12) }
                if (b & 3) { const uint32_t le = e[-1] + 11; if (b & 2) E3(4, X, Y, le, *e) if (b & 1) E3(4, X, Y + 1, le + 4, *e + 4) } if (b & 48) { if (b & 32) E3(6, X + 4, Y, *e + 3, *e + 8) if (b & 16) E3(6, X + 4, Y + 1, *e + 7, *e + 12) } }
            { const unsigned a = f[4], b = f[5], o = a | b; const int X = x * 8, Y = y * 4;
#define ON(m) ((a & (m) ? 0 : 16384) | (b & (m) ? 0 : 8192))
                if (o & 12) { const uint32_t up = ec[-w] + 4; if (o & 8) E3(1, X | ON(8), Y, up, ec[0]) if (o & 4) E3(1, (X + 4) | ON(4), Y, up + 8, ec[0] + 8) } if (o & 192) { if (o & 128) E3(3, X | ON(128), Y + 2, ec[0] + 4, ec[w]) if (o & 64) E3(3, (X + 4) | ON(64), Y + 2, ec[0] + 12, ec[w] + 8) }
                if (o & 3) { if (o & 2) E3(5, X | ON(2), Y, ec[-1] + 11, ec[0]) if (o & 1) E3(5, X | ON(1), Y + 2, ec[w - 1] + 11, ec[w]) } if (o & 48) { if (o & 32) E3(7, (X + 4) | ON(32), Y, ec[0] + 3, ec[0] + 8) if (o & 16) E3(7, (X + 4) | ON(16), Y + 2, ec[w] + 3, ec[w] + 8) } } }
        for (int k = 0; k < 8; k++) ff_jx_lists_count.filter[k] = (q[k] - R.lf[k]) / 3;
    }
    { JxWmvListCount *c = &ff_jx_lists_count; c->blocks = zero; c->draws = draws; c->bytes = zero * 128 + c->luma * 24 + c->chroma * 32; for (int k = 0; k < 8; k++) c->bytes += c->filter[k] * 12;
#if HAVE_BIGENDIAN
    if (copy) jxv_wmv_write_back(R.co, zero * 128 + 128); jxv_wmv_write_back(R.luma, c->luma * 24); jxv_wmv_write_back(R.chroma, c->chroma * 32); for (int k = 0; k < 8; k++) jxv_wmv_write_back(R.lf[k], c->filter[k] * 12);
#endif
    }
    return 0;
}
