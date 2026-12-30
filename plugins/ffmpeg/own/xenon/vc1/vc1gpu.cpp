// VC-1 pictures on the Xbox 360's GPU, see vc1gpu.h. Lists: by parts of the picture on any thread. Direct3D: vc1gpu_submit, _draw only.
// Order of one field or progressive picture: compensated references | transform | overlap, vertical edges | first prediction, intra blocks | second prediction |
// loop filter: horizontal 8 grid, horizontal middle, vertical 8 grid, vertical middle | border.
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "vc1gpu.h"
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16;
enum { PAD = 4, PARTS = 8, KEYS = 512, CKEYS = 8, SLOTS = 32, JOBS = 8, ZERO = 48960, IKEYS = 1536, ICKEYS = 48, LEVELS = 480, NSH = 1024, WORK = SLOTS + 3 };
#ifdef VC1_PC
#include "dev_pc.h"
#else
#include "dev_xbox.h"
#endif
struct Mem { u8* p; u32 size; VB vb; };
struct View { u8 *y, *c; VB vy, vc; Tex ry, rc /* references: end at the edge */, oy, oc /* whole macroblocks */, sy, sc /* 0..1, for the screen */; }; // a progressive picture or a field
struct Slot { Mem m; View v[4]; /* progressive | top field | bottom field | both fields as one: the lower follows the upper */ volatile LONG used; int form /* 0 progressive, 1 fields, -1 nothing */; Fence fence; volatile LONG drawn; };
struct Range { u32 first, n; };
struct Part { u16 l[8][KEYS], c[8][CKEYS]; u16 iy, ic; };                    // counts
struct PartI { u16 l[2][IKEYS], c[2][ICKEYS], iy, ic, s[2][2][LEVELS]; }; // interlaced frame: predictions, intra units, side edges by [plane][field][level]
struct PartOut { Range t[4], u[4] /* split into fields */, f[4], g[4], v, y, z[2]; };
struct SegOut { u32 l0[8][KEYS], ln[8][KEYS], c0[8][CKEYS], cn[8][CKEYS]; Range iy, ic; u32 refs; int smooth; };
struct SegI { u32 l0[2][IKEYS], ln[2][IKEYS], c0[2][ICKEYS], cn[2][ICKEYS]; Range iy, ic; u32 refs, s0[2][2][LEVELS], sn[2][2][LEVELS]; int levels; };
struct Job { Mem m, o; u8* coef; u32 *tr, *luma, *chroma, *ff, *fg, *ov, *oy, *oc; VB v[10]; Part* part; PartI* parti; u32 (*li)[2][IKEYS]; u32 (*ci)[2][ICKEYS]; u32 (*si)[2][2][LEVELS]; SegI* segi; Mem q; u32 *iluma, *ichroma; VB vi[2]; u32 (*lp)[8][KEYS]; u32 (*cp)[8][CKEYS]; u32 ip[PARTS], jp[PARTS]; PartOut out[PARTS]; SegOut seg[2]; u8* lut; Tex tl[12]; Fence fence; volatile LONG busy; };
struct Vc1Gpu { int W, H, N, ew, eh, pics, jobs; u32 pitch, pitchC, elY, elC, elYf, elCf, rows, rowsF; Slot slot[SLOTS + 4]; Mem rowT[2]; int HA; Job job[JOBS]; Mem resid, edges, edgesC, all, allC, border[2], whole[2]; Range bTop[2][2], bLow[2][2], nWhole[2][2], unused; u32 *rowN[2][2]; u32 *ty, *tc; Lock lock; u32 bytes; Fence drawn; /* the last vc1gpu_draw */ };
static Vc1Cost cost; int vc1gpu_clock; static double gpuMs; double vc1gpu_kind[3][3];     // with vc1gpu_clock: progressive, fields, interlaced frames: pictures, ms, slowest
unsigned vc1gpu_lack;                                                       // bytes of the last piece of memory that was refused
static bool room(Vc1Gpu* g, Mem* m, u32 n, bool zero = true) { m->size = (n + 65535) & ~65535; m->p = pages(m->size); if (!m->p) { vc1gpu_lack = m->size; return false; } if (zero) memset(m->p, 0, m->size); out(m->p, m->size); vbuf(&m->vb, m->p, m->size); g->bytes += m->size; return true; }
static void unroom(Mem* m) { if (m->p) unpages(m->p); m->p = NULL; }
static __forceinline u32 lo16(int a, int b) { return (u32)b << 16 | (a & 0xffff); }
// ---- memory
static char why[240]; const char* vc1gpu_why() { return why; }
static void explain(const char* piece, int number) { u32 a, m; if (!vc1gpu_lack) { sprintf(why, "%s %d: no main memory (malloc)", piece, number); return; } space(&a, &m); sprintf(why, "%s %d: %u KB of physical memory in 64 KB pages refused; %u KB free, biggest piece %u KB", piece, number, vc1gpu_lack >> 10, a, m); }
int vc1gpu_init(void* device) { return devInit(device); } void vc1gpu_exit() { devExit(); }
static bool slotRoom(Vc1Gpu* g, Slot* s)
{
    const u32 y = max(g->elY, 2 * g->elYf) * 4, c = max(g->elC, 2 * g->elCf) * 4; if (!room(g, &s->m, y + c, false)) return false; s->form = -1;
    for (int k = 0; k < 4; k++) { View* v = s->v + k; const int f = k ? 1 : 0, two = k == 3 ? 2 : 1; v->y = s->m.p + (k == 2 ? g->elYf * 4 : 0); v->c = s->m.p + y + (k == 2 ? g->elCf * 4 : 0); vbuf(&v->vy, v->y, (f ? g->elYf * two : g->elY) * 4); vbuf(&v->vc, v->c, (f ? g->elCf * two : g->elC) * 4); const int r = k == 3 ? 2 * g->HA : f ? g->rowsF : g->rows;
        texture(&v->ry, v->y, g->ew, r, g->pitch, true); texture(&v->rc, v->c, g->ew / 2, r, g->pitchC, true); texture(&v->oy, v->y, g->W * 16, r, g->pitch, true); texture(&v->oc, v->c, g->W * 8, r, g->pitchC, true); texture(&v->sy, v->y, g->W * 16, r, g->pitch, false); texture(&v->sc, v->c, g->W * 8, r, g->pitchC, false); } return true;
}
static bool tables(Vc1Gpu* g)
{
    const int W = g->W, H = g->H, N = g->N; if (!(g->ty = (u32*)malloc(N * 16)) || !(g->tc = (u32*)malloc(N * 4))) return false; u32 *ty = g->ty, *tc = g->tc;
    for (int r = 0; r < H * 2; r++) for (int x = 0; x < W * 2; x++) ty[r * W * 2 + x] = tiled(x * 8, r * 2 + PAD, g->pitch); for (int r = 0; r < H; r++) for (int x = 0; x < W; x++) tc[r * W + x] = tiled(x * 8, r * 4 + PAD, g->pitchC);
    if (!room(g, &g->edges, N * 8 * 4 * 12) || !room(g, &g->edgesC, N * 2 * 4 * 12) || !room(g, &g->all, N * 8 * 2 * 4) || !room(g, &g->allC, N * 2 * 2 * 4)) return false; u32 *e = (u32*)g->edges.p, *c = (u32*)g->edgesC.p;
#define E3(b, i, A, P, Q) { u32* t = b + (i) * 3; t[0] = A; t[1] = P; t[2] = Q; }
    for (int r = 0; r < H * 2; r++) for (int x = 0; x < W * 2; x++) { const u32 i = (r * W * 2 + x) * 2, a = lo16(x * 8, r * 2 + PAD), q = ty[r * W * 2 + x], up = r ? ty[(r - 1) * W * 2 + x] + 4 : 0, l = x ? ty[r * W * 2 + x - 1] + 11 : 0, M = N * 8; E3(e, i, a, up, q) E3(e, i + 1, a + 4, up + 8, q + 8) E3(e, M + i, a + 65536, q, q + 4) E3(e, M + i + 1, a + 65540, q + 8, q + 12) E3(e, 2 * M + i, a, l, q) E3(e, 2 * M + i + 1, a + 65536, l + 4, q + 4) E3(e, 3 * M + i, a + 4, q + 3, q + 8) E3(e, 3 * M + i + 1, a + 65540, q + 7, q + 12) }
    for (int r = 0; r < H; r++) for (int x = 0; x < W; x++) { const u32 i = (r * W + x) * 2, a = lo16(x * 8, r * 4 + PAD), q = tc[r * W + x], up = r ? tc[(r - 1) * W + x] + 68 : 0, l = x ? tc[r * W + x - 1] + 11 : 0, M = N * 2; E3(c, i, a, up, q) E3(c, i + 1, a + 4, up + 8, q + 8) E3(c, M + i, a + 131072, q + 4, q + 64) E3(c, M + i + 1, a + 131076, q + 12, q + 72) E3(c, 2 * M + i, a, l, q) E3(c, 2 * M + i + 1, a + 131072, l + 64, q + 64) E3(c, 3 * M + i, a + 4, q + 3, q + 8) E3(c, 3 * M + i + 1, a + 131076, q + 67, q + 72) }
    // every edge of the 8 grid, macroblock after macroblock; a field needs the first half
    { u32 *l = (u32*)g->all.p, *m = (u32*)g->allC.p; for (int d = 0; d < 2; d++) { u32 *nl = g->rowN[0][d] = (u32*)malloc((H + 1) * 8), *nm = g->rowN[1][d] = nl + H + 1; if (!nl) return false; for (int y = 0; y < H; y++) { nl[y] = (u32)(l - (u32*)g->all.p); nm[y] = (u32)(m - (u32*)g->allC.p);
            for (int x = 0; x < W; x++) { for (int b = 0; b < 4; b++) { const int bx = x * 2 + (b & 1), by = y * 2 + (b >> 1); if (d ? bx : by) { const u32 i = (by * W * 2 + bx) * 2; *l++ = i; *l++ = i + 1; } } if (d ? x : y) { const u32 i = (y * W + x) * 2; *m++ = i; *m++ = i + 1; } } }
            nl[H] = (u32)(l - (u32*)g->all.p); nm[H] = (u32)(m - (u32*)g->allC.p); } }     // rowN: where the edges of a macroblock row begin
    // interlaced frames, horizontal edges: 4 columns of one macroblock row of one field: s16 x, texel row in the picture of both fields | its element | element two rows further
    if (!room(g, &g->rowT[0], N * 8 * 12) || !room(g, &g->rowT[1], N * 4 * 12)) return false; for (int c2 = 0; c2 < 2; c2++) { u32* q = (u32*)g->rowT[c2].p; const u32 pt = c2 ? g->pitchC : g->pitch, half = c2 ? g->elCf : g->elYf; for (int m = 0; m < H; m++) for (int f = 0; f < 2; f++) for (int x = 0; x < W * (c2 ? 8 : 16); x += 4) { const int at = ((m * 2 + f) * W * (c2 ? 2 : 4) + x / 4) * 3, r = m * 2 + PAD; q[at] = lo16(x, r + f * g->HA); q[at + 1] = tiled(x, r, pt) + f * half; q[at + 2] = tiled(x, r + 2, pt) + f * half; } flush(q, N * (c2 ? 4 : 8) * 12); }
    for (int c2 = 0; c2 < 2; c2++) { const int w = c2 ? W * 8 : W * 16; const u32 pt = c2 ? g->pitchC : g->pitch; if (!room(g, &g->border[c2], w / 4 * (g->rows + g->rowsF) * 8) || !room(g, &g->whole[c2], w / 4 * ((g->rows + g->rowsF) / 2 + 2) * 8)) return false; u32 *p = (u32*)g->border[c2].p, *q = (u32*)g->whole[c2].p, n = 0, m = 0;
        for (int f = 0; f < 2; f++) { const int e4 = (f ? g->eh / 2 : g->eh) / 4, r1 = f ? g->rowsF : g->rows; g->bTop[f][c2].first = n; for (int r = 0; r < PAD; r++) for (int x = 0; x < w; x += 4, n++) { *p++ = lo16(x, PAD); *p++ = tiled(x, r, pt); } g->bTop[f][c2].n = n - g->bTop[f][c2].first; g->bLow[f][c2].first = n; for (int r = e4 + PAD; r < r1; r++) for (int x = 0; x < w; x += 4, n++) { *p++ = lo16(x, e4 - 1 + PAD); *p++ = tiled(x, r, pt); } g->bLow[f][c2].n = n - g->bLow[f][c2].first;
            g->nWhole[f][c2].first = m; for (int r = 0; r < r1; r += 2) for (int x = 0; x < w; x += 4, m++) { *q++ = lo16(x, r); *q++ = tiled(x, r, pt); } g->nWhole[f][c2].n = m - g->nWhole[f][c2].first; } }
    Mem* all[] = { &g->edges, &g->edgesC, &g->all, &g->allC, g->border, g->border + 1, g->whole, g->whole + 1 }; for (int i = 0; i < 8; i++) flush(all[i]->p, all[i]->size); return true;
}
Vc1Gpu* vc1gpu_open(const Vc1Open* o)
{
    why[0] = 0; vc1gpu_lack = 0; if (!dev) { strcpy(why, "the shaders are not there: no vc1gpu_init since the last vc1gpu_exit"); return NULL; }
    if (o->mb_w < 2 || o->mb_h < 2 || o->mb_w * o->mb_h > 8160 || o->edge_h % 4 || o->edge_w % 2 || o->edge_w > o->mb_w * 16 || o->edge_h > o->mb_h * 16 || o->pictures > SLOTS || o->jobs > JOBS) { sprintf(why, "not possible: %d x %d macroblocks, edges %d x %d, %d pictures (most %d), %d in work (most %d)", o->mb_w, o->mb_h, o->edge_w, o->edge_h, o->pictures, SLOTS, o->jobs, JOBS); return NULL; } Vc1Gpu* g = (Vc1Gpu*)calloc(1, sizeof *g); if (!g) { explain("the decoder itself", 0); return NULL; } lockMake(&g->lock);
    const int W = g->W = o->mb_w, H = g->H = o->mb_h, N = g->N = W * H; g->ew = o->edge_w; g->eh = o->edge_h; g->pics = o->pictures; g->jobs = o->jobs; g->pitch = (W * 16 + 31) & ~31; g->pitchC = (W * 8 + 31) & ~31; g->rows = H * 4 + 2 * PAD; g->rowsF = (H + 1) / 2 * 4 + 2 * PAD; g->elY = g->pitch * ((g->rows + 31) & ~31); g->elC = g->pitchC * ((g->rows + 31) & ~31); g->HA = (g->rowsF + 31) & ~31; g->elYf = g->pitch * g->HA; g->elCf = g->pitchC * g->HA;
    bool ok = tables(g); if (!ok) explain("tables", 0); else if (!(ok = room(g, &g->resid, (ZERO + 1) * 128))) explain("differences", 0); for (int i = 0; ok && i < g->pics; i++) if (!(ok = slotRoom(g, g->slot + i))) explain("picture", i + 1);
    for (int i = 0; ok && i < g->jobs; i++) { Job* j = g->job + i; const u32 size[6] = { N * 6 * 128, N * 6 * 4 * 4, N * 8 * 16, N * 2 * 24, N * 8 * 4 * 4, N * 2 * 4 * 4 }; u32 all = 4096 + 8192; for (int k = 0; k < 6; k++) all += (size[k] + 127) & ~127; if (!(ok = room(g, &j->m, all, false))) break; u8* p = j->m.p; u8* at[6]; for (int k = 0; k < 6; k++) { at[k] = p; vbuf(&j->v[k], p, size[k], k == 0); p += (size[k] + 127) & ~127; }
        j->coef = at[0]; j->tr = (u32*)at[1]; j->luma = (u32*)at[2]; j->chroma = (u32*)at[3]; j->ff = (u32*)at[4]; j->fg = (u32*)at[5]; j->lut = (u8*)(((size_t)p + 4095) & ~4095); ok = (j->parti = (PartI*)malloc(PARTS * sizeof(PartI))) && (j->li = (u32(*)[2][IKEYS])malloc(PARTS * sizeof *j->li)) && (j->ci = (u32(*)[2][ICKEYS])malloc(PARTS * sizeof *j->ci)) && (j->si = (u32(*)[2][2][LEVELS])malloc(PARTS * sizeof *j->si)) && (j->segi = (SegI*)malloc(sizeof(SegI))) && (j->part = (Part*)malloc(PARTS * sizeof(Part))) && (j->lp = (u32(*)[8][KEYS])malloc(PARTS * sizeof *j->lp)) && (j->cp = (u32(*)[8][CKEYS])malloc(PARTS * sizeof *j->cp)); }
    if (!ok) { if (!why[0]) { int n = 0; while (n < g->jobs && g->job[n].cp) n++; explain("picture in work", n + 1); } vc1gpu_close(g); return NULL; } return g;
}
void vc1gpu_close(Vc1Gpu* g)
{
    if (!g) return; const u32 t0 = ticks(); for (;;) { bool on = pending(g->drawn); for (int i = 0; i < SLOTS + 4; i++) on |= g->slot[i].m.p && pending(g->slot[i].fence); for (int i = 0; i < JOBS; i++) on |= g->job[i].busy && pending(g->job[i].fence); if (!on) break; if (ticks() - t0 > 3000) return; /* the GPU hangs and may still write there: this memory is lost */ nap(); }
    for (int i = 0; i < SLOTS + 4; i++) unroom(&g->slot[i].m); for (int i = 0; i < JOBS; i++) { Job* j = g->job + i; unroom(&j->m); unroom(&j->o); unroom(&j->q); free(j->part); free(j->parti); free(j->li); free(j->ci); free(j->si); free(j->segi); free(j->lp); free(j->cp); } unroom(&g->resid); unroom(&g->edges); unroom(&g->edgesC); unroom(&g->all); unroom(&g->allC); unroom(&g->rowT[0]); unroom(&g->rowT[1]); for (int i = 0; i < 2; i++) { unroom(&g->border[i]); unroom(&g->whole[i]); } free(g->ty); free(g->tc); free(g->rowN[0][0]); free(g->rowN[0][1]); lockDrop(&g->lock); free(g);
}
void* vc1gpu_blocks(Vc1Gpu* g, int job) { return g->job[job].coef; } unsigned vc1gpu_memory(const Vc1Gpu* g) { return g->bytes; }
int vc1gpu_take(Vc1Gpu* g) { for (int i = 0; i < g->pics; i++) if (claim(&g->slot[i].used)) { g->slot[i].drawn = 0; g->slot[i].form = -1; return i; } return -1; } void vc1gpu_give(Vc1Gpu* g, int s) { unclaim(&g->slot[s].used); }
int vc1gpu_finished(Vc1Gpu* g, int s) { return g->slot[s].drawn && !pending(g->slot[s].fence); } int vc1gpu_busy(Vc1Gpu* g, int j) { return g->job[j].busy && pending(g->job[j].fence); }
int vc1gpu_wait(Vc1Gpu* g, int s, int ms) { const u32 t = ticks(); while (!vc1gpu_finished(g, s)) { if (ticks() - t > (u32)ms) return 1; nap(); } return 0; }
// ---- lists
static __forceinline int refOf(int f) { return (f & JX_NEXT ? 1 : 0) | (f & JX_BOTTOM ? 2 : 0) | (f & JX_SELF ? 4 : 0); }
static __forceinline int bits4(u32 x) { return (x & 1) + (x >> 1 & 1) + (x >> 2 & 1) + (x >> 3 & 1); }
static int perSeg(const Vc1Pic* p) { return p->nseg == 2 ? PARTS / 2 : PARTS; }
int vc1gpu_parts(const Vc1Pic* p) { (void)p; return PARTS; } void vc1gpu_rows(const Vc1Pic* p, int part, int* a, int* b) { const int n = perSeg(p), s = part / n, k = part % n; const JxSeg* g = p->seg + s; const int h = g->end - g->start; *a = g->base + g->start + h * k / n; *b = g->base + g->start + h * (k + 1) / n; }
int vc1gpu_can(const Vc1Pic* p)
{
    const JxSeg* s = p->seg; if (p->nseg == 1) { if (s->field || s->start || s->end != p->mb_h) return 0; } else if (p->nseg == 2) { if (!s[0].field || !s[1].field || s[0].second || !s[1].second || p->mb_h & 1 || s[0].start || s[1].start || s[0].end != p->mb_h / 2 || s[1].end != p->mb_h / 2) return 0; } else return 0;
    for (int i = 0; i < p->nseg; i++) if (s[i].halved || (s[i].interlaced ? p->nseg != 1 || p->mb_h & 1 : s[i].filter == 3)) return 0; return 1;
}
static __forceinline int twoLists(const JxMb* m, const JxPred* p) { int two = 0; if (m->npred > 2) for (int k = 0; k < m->npred; k++) two |= p[k].flags & JX_AVG; return two; }
// ---- interlaced frame pictures. Everything is taken apart into fields, whose surfaces the field pictures use as well: a field vector is then an ordinary prediction, a frame
// vector is one for each field; only its vertical filter needs lines of both fields (imc.hlsl, ichroma.hlsl: WAY 1 the block starts in a top line, 2 in a bottom line).
// A macroblock is 16 x 8 lines (two texel rows) of each field, chroma 8 x 4.
static void overlapRoom(Job* j, int N) { j->ov = (u32*)j->o.p; j->oy = j->ov + N * 24; j->oc = j->oy + N * 32; vbuf(&j->v[6], j->ov, N * 96); vbuf(&j->v[7], j->oy, N * 128); vbuf(&j->v[8], j->oc, N * 64); }
struct Unit { int key, c, f, half, hi; u32 r0, r5; };                         // one record: luma 8 columns x 8 lines (half: 4) of field f, chroma 4 columns x 4 lines (half: 2). c: column block, hi: lower half
static __forceinline int within(int a, int end, int above, int step) { return a < -above ? -above + ((a + above) & (step - 1)) : a > end ? end + 1 + ((a - end - 1) & (step - 1)) : a; } // far outside every line is the same: keep only the phase
static __forceinline int lumaUnits(const Vc1Gpu* g, const JxPred* p, Unit* u) // key: way 9 | second list 8 | fraction 4 | phase 2 | residual 1 | half 0
{
    const int f = p->flags, fr = p->frac & 15, edge = g->eh / 2, HA = g->HA, lines = f & JX_LINES, half = f & JX_8 && !lines ? 1 : 0; int n = 0;
    for (int k = lines ? p->at >> 4 & 1 : 0, ke = lines ? k + 1 : 2; k < ke; k++) { const int s = p->sy + (lines ? 0 : k), ps = s & 1, a = within(s >> 1, edge, 13, 4), b = ps ? a : a - 1, key = (fr >> 2 && !lines ? 1 + ps : 0) << 9 | (f & JX_AVG ? 256 : 0) | fr << 4 | (a & 3) << 2 | half;
        for (int c = f & JX_8 ? p->at >> 3 & 1 : 0, c0 = c, ce = f & JX_8 ? c + 1 : 2; c < ce; c++) { Unit* q = u + n++; q->key = key; q->c = c; q->f = k; q->half = half; q->hi = half ? p->at >> 7 : 0; q->r0 = lo16(p->sx + (c - c0) * 8 + 4, (a >> 2) + PAD + (ps ? HA : 0)); q->r5 = lo16((b >> 2) + PAD + (ps ? 0 : HA), 0); } }
    return n;
}
static __forceinline int chromaUnits(const Vc1Gpu* g, const JxPred* p, Unit* u) // key: way 4 | phase 3 | residual 2 | second list 1 | half 0
{
    const int f = p->flags, edge = g->eh / 4, HA = g->HA, lines = f & JX_LINES, half = f & JX_4 && !lines ? 1 : 0; int n = 0;
    for (int k = lines ? p->at >> 4 & 1 : 0, ke = lines ? k + 1 : 2; k < ke; k++) { const int s = p->sy + (lines ? 0 : k), ps = s & 1, a = within(s >> 1, edge, 6, 2), o = ps ? a + 1 : a, key = (p->frac >> 2 & 3 && !lines ? 1 + ps : 0) << 4 | (a & 1) << 3 | (f & JX_AVG ? 2 : 0) | half;
        for (int c = f & JX_4 ? p->at >> 2 & 1 : 0, c0 = c, ce = f & JX_4 ? c + 1 : 2; c < ce; c++) { Unit* q = u + n++; q->key = key; q->c = c; q->f = k; q->half = half; q->hi = half ? p->at >> 6 & 1 : 0; q->r0 = lo16(p->sx + (c - c0) * 4, (a >> 1) + PAD + (ps ? HA : 0)); q->r5 = lo16((o >> 1) + PAD + (ps ? 0 : HA), q->hi); } }
    return n;
}
// luma block that holds lines 4 q .. 4 q + 3 of field f in the 8 columns c, and where in it
static __forceinline int blockOf(int fieldtx, int c, int f, int q) { return fieldtx ? f * 2 + c : q * 2 + c; } static __forceinline u32 partOf(int fieldtx, int f, int q) { return (fieldtx ? q : f) * 4; }
static __forceinline int codedUnit(const JxMb* m, u32 co, const Unit* u) { const int t = m->fieldtx; return u->half ? co >> blockOf(t, u->c, u->f, u->hi) & 1 : (co >> blockOf(t, u->c, u->f, 0) | co >> blockOf(t, u->c, u->f, 1)) & 1; }
// Side edges, from left to right: an edge must wait for the one 4 columns before it if that is on. lv = how many are on directly before it. q: 0 top field lines 0-3, 1 bottom, 2 top 4-7, 3 bottom
#define SIDES(m, LUMA, CHROMA) { const u32 sd = m->frame.side, kb = m->frame.chroma[0] >> 4, kr = m->frame.chroma[1] >> 4; for (int e = 0; e < 4; e++) for (int q = 0; q < 4; q++) if (sd >> (4 * e + q) & 1) { const int lv = ry[q]++; LUMA } else ry[q] = 0; for (int e = 0; e < 2; e++) for (int f = 0; f < 2; f++) { const int b = kb >> (2 * e + f) & 1, r = kr >> (2 * e + f) & 1; if (b | r) { const int lv = rc[f]++; CHROMA } else rc[f] = 0; } }
static void countI(Vc1Gpu* g, Job* j, const Vc1Pic* pic, int part)
{
    int a, b; vc1gpu_rows(pic, part, &a, &b); PartI* c = j->parti + part; memset(c, 0, sizeof *c); const JxSeg* sg = pic->seg; const int W = g->W; const JxMb* m = pic->mb + a * W; Unit u[8];
    for (int y = a; y < b; y++) { int ry[4] = { 0, 0, 0, 0 }, rc[2] = { 0, 0 };
        for (int x = 0; x < W; x++, m++) { const JxPred* p = pic->pred + m->pred; const u32 co = m->coded; if (m->intra) c->iy += 4, c->ic += 4; const int two = twoLists(m, p);
            for (int k = 0; k < m->npred; k++, p++) { const int f = p->flags, last = !two || f & JX_AVG, r = f & JX_NEXT ? 1 : 0; if (f & JX_CHROMA) { const int n = chromaUnits(g, p, u), res = last && co & 48 ? 4 : 0; for (int i = 0; i < n; i++) c->c[r][u[i].key | res]++; } else { const int n = lumaUnits(g, p, u); for (int i = 0; i < n; i++) c->l[r][u[i].key | (last ? codedUnit(m, co, u + i) << 1 : 0)]++; } }
            if (sg->filter) SIDES(m, c->s[0][q & 1][lv]++;, c->s[1][f][lv]++;) } }
}
static void mergeI(Vc1Gpu* g, Job* j, const Vc1Pic* pic)
{
    SegI* o = j->segi; const PartI* c = j->parti; memset(o, 0, sizeof *o); u32 a = 0, b = 0; const int N = g->N;
    for (int bi = 0; bi < 2; bi++) for (int r = 0; r < 2; r++) { u32 any = 0;
        for (int k = 0; k < IKEYS; k++) { if ((k >> 8 & 1) != bi) continue; u32 all = 0; for (int i = 0; i < PARTS; i++) { j->li[i][r][k] = a + all; all += c[i].l[r][k]; } o->l0[r][k] = a; o->ln[r][k] = all; a += all; any |= all; }
        for (int k = 0; k < ICKEYS; k++) { if ((k >> 1 & 1) != bi) continue; u32 all = 0; for (int i = 0; i < PARTS; i++) { j->ci[i][r][k] = b + all; all += c[i].c[r][k]; } o->c0[r][k] = b; o->cn[r][k] = all; b += all; any |= all; } if (any) o->refs |= 1 << r; }
    o->iy.first = a; o->ic.first = b; for (int i = 0; i < PARTS; i++) { j->ip[i] = a; a += c[i].iy; j->jp[i] = b; b += c[i].ic; } o->iy.n = a - o->iy.first; o->ic.n = b - o->ic.first;
    for (int pl = 0; pl < 2; pl++) { u32 at = pl ? N * 28 : N * 12; for (int f = 0; f < 2; f++) for (int lv = 0; lv < LEVELS; lv++) { u32 all = 0; for (int i = 0; i < PARTS; i++) { j->si[i][pl][f][lv] = at + all; all += c[i].s[pl][f][lv]; } o->s0[pl][f][lv] = at; o->sn[pl][f][lv] = all; at += all; if (all && lv >= o->levels) o->levels = lv + 1; } }
    const u32 need = ((a * 24 + 127) & ~127) + b * 32 + 128; if (need > j->q.size) { if (j->q.p) unroom(&j->q); if (!room(g, &j->q, need + need / 4, false)) { j->q.size = 0; } }
    if (j->q.p) { j->iluma = (u32*)j->q.p; j->ichroma = (u32*)(j->q.p + ((a * 24 + 127) & ~127)); vbuf(&j->vi[0], j->iluma, a * 24); vbuf(&j->vi[1], j->ichroma, b * 32); }
    if (pic->seg->smooth && !j->o.p && room(g, &j->o, N * (96 + 128 + 64) + 512)) overlapRoom(j, N);
}
static void fillI(Vc1Gpu* g, Job* j, const Vc1Pic* pic, int part, int a, int b)
{
    const JxSeg* sg = pic->seg; const int W = g->W, N = g->N, smooth = sg->smooth && j->o.p; PartOut* o = j->out + part; const JxMb *m = pic->mb + a * W; u32 (*li)[IKEYS] = j->li[part]; u32 (*ci)[ICKEYS] = j->ci[part]; u32 (*si)[2][LEVELS] = j->si[part]; u32 iy = j->ip[part], ic = j->jp[part]; const u32 zero = ZERO * 16, b0 = m->blk, b1 = b == pic->mb_h ? pic->nblk : pic->mb[b * W].blk;
    memset(o, 0, sizeof *o); if (!j->q.p) return; u32 *t0 = j->tr + b0, *tt[4], *te[4], *tz = j->tr + b1; for (int k = 0; k < 4; k++) { tt[k] = t0 + k * N * 6; te[k] = tz + k * N * 6; } // blocks that stay as they are from the front, those to be taken apart into fields from the back
    u32 *rows = j->ff + a * W * 8, *rowc = j->ff + N * 8 + a * W * 4, *ov[2]; const u32 v0 = a * W * 6; for (int f = 0; f < 2; f++) ov[f] = j->ov + (f * N * 6 + v0) * 2; Unit u[8]; u32 left[6]; int leftTx = 0; memset(left, 0, sizeof left);
    for (int y = a; y < b; y++) { int ry[4] = { 0, 0, 0, 0 }, rc[2] = { 0, 0 }; const u32 *ty = g->ty + y * 2 * W, *tc = g->tc + (y >> 1) * W; const u32 cy = (y & 1) * 64;
        for (int x = 0; x < W; x++, m++) { AHEAD(256, m); const JxPred* p = pic->pred + m->pred; const int two = twoLists(m, p), t = m->fieldtx; const u32 co = m->coded | m->intra, cd = m->coded, x2 = x * 2; u32 no[6], n = m->blk; for (int k = 0; k < 6; k++) { const u32 on = co >> k & 1; no[k] = on ? n * 16 : zero; n += on; }
            if (co) { u32 i = m->blk, k4 = m->type; for (int k = 0; k < 6; k++, k4 >>= 4) if (co >> k & 1) { const int q = k4 & 3; if (k < 4 && t) *tt[q]++ = i; else *--te[q] = i; i++; } }
            for (int k = 0; k < m->npred; k++, p++) { const int f = p->flags, last = !two || f & JX_AVG, r = f & JX_NEXT ? 1 : 0;
                if (f & JX_CHROMA) { const int cnt = chromaUnits(g, p, u), res = last && cd & 48 ? 4 : 0; const u32 fr = lo16((p->frac & 3) * 2, (p->frac >> 2 & 3) * 2); for (int i = 0; i < cnt; i++) { const Unit* q = u + i; u32* v = j->ichroma + ci[r][q->key | res]++ * 8; const int row = y * 2 + PAD + q->hi + q->f * g->HA; v[0] = q->r0; v[1] = tc[x] + cy + q->c * 8 + q->hi * 4 + q->f * g->elCf; v[2] = no[4] + q->c * 8 + q->f * 4; v[3] = no[5] + q->c * 8 + q->f * 4; v[4] = lo16(x * 8 + q->c * 4, row); v[5] = q->r5; v[6] = fr; v[7] = 0; } }
                else { const int cnt = lumaUnits(g, p, u); for (int i = 0; i < cnt; i++) { const Unit* q = u + i; u32* v = j->iluma + li[r][q->key | (last ? codedUnit(m, cd, q) << 1 : 0)]++ * 6; const int row = y * 2 + PAD + q->hi + q->f * g->HA; v[0] = q->r0; v[1] = ty[x2 + q->c] + q->hi * 4 + q->f * g->elYf; v[2] = no[blockOf(t, q->c, q->f, q->hi)] + partOf(t, q->f, q->hi); v[3] = no[blockOf(t, q->c, q->f, 1)] + partOf(t, q->f, 1); v[4] = lo16(x * 16 + q->c * 8, row); v[5] = q->r5; } } }
            if (m->intra) for (int f = 0; f < 2; f++) for (int c = 0; c < 2; c++) { u32* v = j->iluma + iy++ * 6; v[0] = v[4] = v[5] = 0; v[1] = ty[x2 + c] + f * g->elYf; v[2] = no[blockOf(t, c, f, 0)] + partOf(t, f, 0); v[3] = no[blockOf(t, c, f, 1)] + partOf(t, f, 1); v = j->ichroma + ic++ * 8; v[0] = v[4] = v[5] = v[6] = v[7] = 0; v[1] = tc[x] + cy + c * 8 + f * g->elCf; v[2] = no[4] + c * 8 + f * 4; v[3] = no[5] + c * 8 + f * 4; }
            if (smooth && m->smooth & 63) { const int s = m->smooth, R = t, L = leftTx; for (int f = 0; f < 2; f++) { for (int q = 0; q < 2; q++) { if (s >> ((L | R ? f : q) * 2) & 1) { *ov[f]++ = left[blockOf(L, 1, f, q)] + partOf(L, f, q) + 8; *ov[f]++ = no[blockOf(R, 0, f, q)] + partOf(R, f, q); } if (s >> ((R ? f : q) * 2 + 1) & 1) { *ov[f]++ = no[blockOf(R, 0, f, q)] + partOf(R, f, q) + 8; *ov[f]++ = no[blockOf(R, 1, f, q)] + partOf(R, f, q); } }
                    for (int k = 4; k < 6; k++) if (s >> k & 1) { *ov[f]++ = left[k] + f * 4 + 8; *ov[f]++ = no[k] + f * 4; } } } memcpy(left, no, sizeof left); leftTx = t;
            if (sg->filter) { const u32 up = m->frame.up, kb = m->frame.chroma[0], kr = m->frame.chroma[1]; for (int f = 0; f < 2; f++) { for (int c = 0; c < 4; c++) { const int h = 2 * f + (c >> 1); rows[f * W * 4 + x * 4 + c] = ((y * 2 + f) * W * 4 + x * 4 + c) | (up >> h & 1) << 16 | (up >> (4 + h) & 1) << 17 | (up >> (8 + h) & 1) << 18 | (up >> (12 + h) & 1) << 19; } for (int c = 0; c < 2; c++) rowc[f * W * 2 + x * 2 + c] = ((y * 2 + f) * W * 2 + x * 2 + c) | (kb >> f & 1) << 16 | (kr >> f & 1) << 17 | (kb >> (2 + f) & 1) << 18 | (kr >> (2 + f) & 1) << 19; }
                const u32 e0 = (y * W * 2 + x2) * 2, k0 = ((y >> 1) * W + x) * 2 + (y & 1);
                SIDES(m, j->ff[si[0][q & 1][lv]++] = (e0 + ((e + 1) >> 1) * 2 + (q >> 1)) | (e & 1 ? 0 : 65536);, j->ff[si[1][f][lv]++] = (k0 + e * 2) | (e ? 0 : 65536) | (b ? 0 : 0x40000000u) | (r ? 0 : 0x20000000u);) } }
        rows += W * 8; rowc += W * 4; }
    for (int k = 0; k < 4; k++) { o->t[k].first = b0 + k * N * 6; o->t[k].n = (u32)(tt[k] - (t0 + k * N * 6)); flush(t0 + k * N * 6, o->t[k].n * 4); o->u[k].first = (u32)(te[k] - j->tr); o->u[k].n = (u32)(tz + k * N * 6 - te[k]); flush(te[k], o->u[k].n * 4); }
    for (int f = 0; f < 2; f++) { Range* r = f ? &o->z[0] : &o->v; r->first = f * N * 6 + v0; r->n = smooth ? (u32)(ov[f] - (j->ov + r->first * 2)) / 2 : 0; if (r->n) flush(j->ov + r->first * 2, r->n * 8); } flush(j->coef + b0 * 128, (b1 - b0) * 128); order();
}
void vc1gpu_count(Vc1Gpu* g, int job, const Vc1Pic* q, int part)
{
    if (q->seg->interlaced) { countI(g, g->job + job, q, part); return; } int a, b; vc1gpu_rows(q, part, &a, &b); Part* c = g->job[job].part + part; memset(c, 0, sizeof *c); const JxMb *m = q->mb + a * g->W, *e = q->mb + b * g->W; const bool smooth = q->seg[part / perSeg(q)].smooth != 0; u32 iy = 0, ic = 0;
    for (; m < e; m++) { const JxPred* p = q->pred + m->pred; const u32 co = m->coded; if (m->intra) { iy += bits4(m->intra); ic += m->intra >> 4 & 1; } const int np = m->npred, two = twoLists(m, p);
        for (int k = 0; k < np; k++, p++) { const int f = p->flags, last = !two || f & JX_AVG, bi = f & JX_AVG ? 1 : 0, r = refOf(f);
            if (f & JX_CHROMA) c->c[r][bi << 2 | (p->sy & 1) << 1 | (last && co & 48 ? 1 : 0)]++;
            else { u16* w = &c->l[r][bi << 8 | (p->frac & 15) << 3 | (p->sy & 3) << 1]; if (f & JX_8) w[last ? co >> ((p->at >> 3 & 1) | (p->at >> 6 & 2)) & 1 : 0]++; else { const u32 on = last ? bits4(co) : 0; w[1] += (u16)on; w[0] += (u16)(4 - on); } } } }
    c->iy = smooth ? 0 : (u16)iy; c->ic = smooth ? 0 : (u16)ic;
}
void vc1gpu_merge(Vc1Gpu* g, int job, const Vc1Pic* q)
{
    Job* j = g->job + job; if (q->seg->interlaced) { mergeI(g, j, q); return; } const int n = perSeg(q); u32 a = 0, b = 0;
    for (int s = 0; s < q->nseg; s++) { SegOut* o = j->seg + s; const Part* c = j->part + s * n; memset(o, 0, sizeof *o); o->smooth = q->seg[s].smooth;
        for (int bi = 0; bi < 2; bi++) for (int r = 0; r < 8; r++) { u32 any = 0;
            for (int k = bi * 256; k < bi * 256 + 256; k++) { u32 all = 0; for (int i = 0; i < n; i++) { j->lp[s * n + i][r][k] = a + all; all += c[i].l[r][k]; } o->l0[r][k] = a; o->ln[r][k] = all; a += all; any |= all; }
            for (int k = bi * 4; k < bi * 4 + 4; k++) { u32 all = 0; for (int i = 0; i < n; i++) { j->cp[s * n + i][r][k] = b + all; all += c[i].c[r][k]; } o->c0[r][k] = b; o->cn[r][k] = all; b += all; any |= all; } if (any) o->refs |= 1 << r; }
        o->iy.first = a; o->ic.first = b; for (int i = 0; i < n; i++) { j->ip[s * n + i] = a; a += c[i].iy; j->jp[s * n + i] = b; b += c[i].ic; } o->iy.n = a - o->iy.first; o->ic.n = b - o->ic.first; }
    bool smooth = false; for (int s = 0; s < q->nseg; s++) smooth |= q->seg[s].smooth != 0; const int N = g->N;
    if (smooth && !j->o.p && room(g, &j->o, N * (96 + 128 + 64) + 512)) { j->ov = (u32*)j->o.p; j->oy = j->ov + N * 24; j->oc = j->oy + N * 32; overlapRoom(j, N); }
}
static __forceinline u32 el(const JxMb* m, int i) { return jx_blk(m, i) * 16; }
static void overlaps(Vc1Gpu* g, Job* j, const JxSeg* sg, const JxMb* mb, int y0, int y1, PartOut* o) // y0, y1: rows of the field
{
    const int W = g->W, N = g->N, start = sg->base * W; u32 v0 = (start + y0 * W) * 12, w0 = (start + y0 * W) * 8, l0 = (start + y0 * W) * 2, h0 = N * 2 + l0; u32 *w = j->ov + v0 * 2, *p = j->oy + w0 * 4, *lo = j->oc + l0 * 4, *hi = j->oc + h0 * 4; const JxMb* m = mb + y0 * W; const int H = sg->end;
    for (int y = y0; y < y1; y++) for (int x = 0; x < W; x++, m++) { if (!m->intra) continue; const int v = m->smooth, d = y + 1 < H ? m[W].smooth >> 6 : 0;
        for (int b = 0; b < 6; b++) if (v >> b & 1) { const u32 r = el(m, b), l = b > 3 ? el(m - 1, b) : b & 1 ? el(m, b - 1) : el(m - 1, b + 1); w[0] = l + 8; w[1] = r; w[2] = l + 12; w[3] = r + 4; w += 4; }
        for (int b = 0; b < 4; b++) if (m->intra >> b & 1) { const u32 r = el(m, b), t = g->ty[(y * 2 + (b >> 1)) * 2 * W + x * 2 + (b & 1)]; const u32 up = v >> (6 + b) & 1 ? b & 2 ? el(m, b - 2) : el(m - W, b + 2) : ~0u, dn = b & 2 ? d >> (b - 2) & 1 ? el(m + W, b - 2) : ~0u : v >> (8 + b) & 1 ? el(m, b + 2) : ~0u; for (u32 k = 0; k < 16; k += 8, p += 4) { p[0] = t + k; p[1] = r + k; p[2] = up == ~0u ? up : up + k + 4; p[3] = dn == ~0u ? dn : dn + k; } }
        if (m->intra & 16) { const u32 u = el(m, 4), c = el(m, 5), t = g->tc[y * W + x], a = v >> 10 & 1 ? el(m - W, 4) - u + 4 : 0, z = d >> 4 & 1 ? el(m + W, 4) - u - 4 : 0; for (u32 k = 0; k < 16; k += 8) { lo[0] = t + k; lo[1] = u + k; lo[2] = c + k; lo[3] = a; lo += 4; hi[0] = t + 64 + k; hi[1] = u + k + 4; hi[2] = c + k + 4; hi[3] = z; hi += 4; } } }
#undef OUT
#define OUT(r, base, f, end, d) r.first = f; r.n = (u32)(end - (base + f * d)) / d; flush(base + f * d, r.n * d * 4);
    OUT(o->v, j->ov, v0, w, 2) OUT(o->y, j->oy, w0, p, 4) OUT(o->z[0], j->oc, l0, lo, 4) OUT(o->z[1], j->oc, h0, hi, 4)
}
void vc1gpu_fill(Vc1Gpu* g, int job, const Vc1Pic* q, int part)
{
    Job* j = g->job + job; int a, b; vc1gpu_rows(q, part, &a, &b); if (a >= b) { memset(j->out + part, 0, sizeof(PartOut)); return; } if (q->seg->interlaced) { fillI(g, j, q, part, a, b); return; } const JxSeg* sg = q->seg + part / perSeg(q); const int W = g->W, N = g->N, y0 = a - sg->base, y1 = b - sg->base; PartOut* o = j->out + part; const JxMb *m = q->mb + a * W; u32 (*lp)[KEYS] = j->lp[part]; u32 (*cp)[CKEYS] = j->cp[part]; u32 iy = j->ip[part], ic = j->jp[part]; const u32 zero = ZERO * 16; const bool smooth = sg->smooth != 0, dyn = sg->filter == 2;
    const u32 b0 = m->blk, start = (u32)(a * W); u32 *t0 = j->tr + b0, *tt[4]; for (int k = 0; k < 4; k++) tt[k] = t0 + k * N * 6; u32 *w0[4], *z0[4], *w[4], *z[4]; for (int k = 0; k < 4; k++) { w[k] = w0[k] = j->ff + k * N * 8 + start * 8; z[k] = z0[k] = j->fg + k * N * 2 + start * 2; } u32 blocks = 0;
    for (int y = y0; y < y1; y++) { const u32 *ty = g->ty + y * 4 * W, *tc = g->tc + y * W; for (int x = 0; x < W; x++, m++) {
        AHEAD(256, m); const JxPred* p = q->pred + m->pred; const int two = twoLists(m, p); const u32 co = m->coded | m->intra, cd = m->coded, x2 = x * 2; u32 no[6], n = m->blk; for (int k = 0; k < 6; k++) { const u32 on = co >> k & 1; no[k] = on ? n * 16 : zero; n += on; }
        if (co) { u32 ty4 = m->type; blocks = n - b0; if (!ty4) for (u32 i = m->blk; i < n; i++) *tt[0]++ = i; else { u32 i = m->blk; for (int k = 0; k < 6; k++, ty4 >>= 4) if (co >> k & 1) *tt[ty4 & 3]++ = i++; } }
        for (int k = 0; k < m->npred; k++, p++) { const int f = p->flags, last = !two || f & JX_AVG, bi = f & JX_AVG ? 1 : 0, r = refOf(f), sy = p->sy, sx = p->sx;
            if (f & JX_CHROMA) { u32* v = j->chroma + cp[r][bi << 2 | (sy & 1) << 1 | (last && cd & 48 ? 1 : 0)]++ * 6; v[0] = lo16(sx, (sy >> 1) + PAD); v[1] = tc[x]; v[2] = no[4]; v[3] = no[5]; v[4] = lo16(x * 8, y * 4 + PAD); v[5] = (u32)(p->frac >> 2 & 3) << 17 | (p->frac & 3) << 1; }
            else { u32* c = &lp[r][bi << 8 | (p->frac & 15) << 3 | (sy & 3) << 1]; const int row = (sy >> 2) + PAD; if (f & JX_8) { const int i = (p->at >> 3 & 1) | (p->at >> 6 & 2); u32* v = j->luma + c[last ? cd >> i & 1 : 0]++ * 4; v[0] = lo16(sx + 4, row); v[1] = ty[(i >> 1) * 2 * W + x2 + (i & 1)]; v[2] = no[i]; v[3] = lo16(x * 16 + (i & 1) * 8, y * 4 + (i & 2) + PAD); }
                else for (int i = 0; i < 4; i++) { u32* v = j->luma + c[last ? cd >> i & 1 : 0]++ * 4; const int X = (i & 1) * 8, Y = i & 2; v[0] = lo16(sx + 4 + X, row + Y); v[1] = ty[Y * W + x2 + (i & 1)]; v[2] = no[i]; v[3] = lo16(x * 16 + X, y * 4 + Y + PAD); } } }
        if (m->intra && !smooth) { for (int i = 0; i < 4; i++) if (m->intra >> i & 1) { u32* v = j->luma + iy++ * 4; v[0] = v[3] = 0; v[1] = ty[(i & 2) * W + x2 + (i & 1)]; v[2] = no[i]; } if (m->intra & 16) { u32* v = j->chroma + ic++ * 6; v[0] = v[4] = v[5] = 0; v[1] = tc[x]; v[2] = no[4]; v[3] = no[5]; } }
        if (dyn) { u32 i = (y * 4 * W + x2) * 2; for (int k = 0; k < 4; k++) { const int f = m->filter[k]; if (f) { const u32 e = i + (k & 1) * 2 + (k >> 1) * 4 * W; if (f & 8) *w[0]++ = e << 0; if (f & 4) *w[0]++ = e + 1; if (f & 128) *w[1]++ = e; if (f & 64) *w[1]++ = e + 1; if (f & 2) *w[2]++ = e; if (f & 1) *w[2]++ = e + 1; if (f & 32) *w[3]++ = e; if (f & 16) *w[3]++ = e + 1; } }
            const int f = m->filter[4], h = m->filter[5], s = f | h; if (s) { const u32 e = (y * W + x) * 2;
#define CF(b_, k_, h_) if (s & b_) *z[k_]++ = (e + h_) | (f & b_ ? 0 : 0x40000000u) | (h & b_ ? 0 : 0x20000000u);
                CF(8, 0, 0) CF(4, 0, 1) CF(128, 1, 0) CF(64, 1, 1) CF(2, 2, 0) CF(1, 2, 1) CF(32, 3, 0) CF(16, 3, 1) } } } }
    for (int k = 0; k < 4; k++) { o->t[k].first = b0 + k * N * 6; o->t[k].n = (u32)(tt[k] - (t0 + k * N * 6)); flush(t0 + k * N * 6, o->t[k].n * 4); o->f[k].first = (u32)(w0[k] - j->ff); o->f[k].n = (u32)(w[k] - w0[k]); flush(w0[k], o->f[k].n * 4); o->g[k].first = (u32)(z0[k] - j->fg); o->g[k].n = (u32)(z[k] - z0[k]); flush(z0[k], o->g[k].n * 4); }
    flush(j->coef + b0 * 128, blocks * 128); if (smooth && j->o.p) overlaps(g, j, sg, q->mb + sg->base * W, y0, y1, o); else o->v.n = o->y.n = o->z[0].n = o->z[1].n = 0; order();
}
// ---- drawing
static void put(int r, u8* p, u32 el, bool packed) { target(r, p, el, packed ? 1 : 0); }
static void go(int s, u32 first, u32 n) { if (!n) return; draw(s, first, n); cost.draws++; }
static void con(u32 r, float a, float b, float c, float d) { const float v[4] = { a, b, c, d }; cons(r, v, 1); }
static void begin2(View* v) { open(0, &v->vy); open(1, &v->vc); }
// A pass that read what it wrote leaves old texels in the texture cache: full end of export, then an empty bracket on the same memory (found by the H.264 agent, BRIEF.md).
// Without it: one wrong chroma sample in picture 188 of mp_b_bi_ic, and everything after it
static void end2(View* v, bool full) { shut(1, &v->vc, full); shut(0, &v->vy, full); cost.stops++; if (full) { openEmpty(0, &v->vy); openEmpty(1, &v->vc); shut(1, &v->vc, true); shut(0, &v->vy, true); } }
static void beginR(Vc1Gpu* g) { open(0, &g->resid.vb); } static void endR(Vc1Gpu* g, bool full) { shut(0, &g->resid.vb, full); cost.stops++; if (full) { openEmpty(0, &g->resid.vb); shut(0, &g->resid.vb, true); } }
static void fraction(int bil, int f, int rnd)
{
    static const float C[4][4] = { { 0, 1, 0, 0 }, { -4, 53, 18, -3 }, { -1, 9, 9, -1 }, { -3, 18, 53, -4 } }; static const int LG[4] = { 0, 6, 4, 6 }; const int x = f & 3, y = f >> 2; float k[11][4]; memset(k, 0, sizeof k); // 0 Zero, 1-7 F, 8 H, 9 R, 10 L
    if (bil) { k[9][1] = (8 - rnd) / 16.0f; k[10][0] = (4 - y) / 4.0f; k[10][1] = y / 4.0f; k[10][2] = (4 - x) / 4.0f; k[10][3] = x / 4.0f; }
    else { float sv = 1, rv = 0, s2 = 1, rh = 0; if (x && y) { sv = (float)(1 << (LG[x] + LG[y] - 7)); rv = sv / 2 + rnd - 1; s2 = 128; rh = 64.0f - rnd; } else if (y) { sv = (float)(1 << LG[y]); rv = sv / 2 - 1 + rnd; } else if (x) { s2 = (float)(1 << LG[x]); rh = s2 / 2 - rnd; } for (int j = 0; j < 7; j++) for (int q = 0; q < 4; q++) if (j - q >= 0 && j - q < 4) k[1 + j][q] = C[y][j - q] / sv; for (int q = 0; q < 4; q++) k[8][q] = C[x][q] / s2; k[9][0] = rv / sv; k[9][1] = rh / s2; }
    cons(1, k[0], 11);
}
static int clip8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static bool linear(const u8* y, const u8* c, int* S, int* Q) // is the table one compensation? then its scale and shift
{
    int e = 0; while (e < 255 && (y[e] == 0 || y[e] == 255)) e++; for (int s = -64; s <= 95; s++) { const int lo = 64 * y[e] - 32 - s * e; for (int q = lo >> 5; q <= (lo + 63) >> 5; q++) { int i = 0; for (; i < 256; i++) if (y[i] != clip8((s * i + q * 32 + 32) >> 6) || c[i] != clip8((s * (i - 128) + 8224) >> 6)) break; if (i == 256) { *S = s; *Q = q * 32; return true; } } } return false;
}
// whole surface through a table (compensation), or a copy, or one value
static void through(Vc1Gpu* g, Job* j, View* from, View* to, int f, const u8* ly, const u8* lc, int row, int fill)
{
    int s = 64, q = 0; float a[2] = { 1, 1 }, b[2] = { 0, 0 }; bool table = false; if (fill >= 0) { a[0] = a[1] = 0; b[0] = b[1] = (float)fill; } else if (ly) { if (linear(ly, lc, &s, &q)) { a[0] = a[1] = s / 64.0f; b[0] = (q + 32) / 64.0f; b[1] = (8224 - 128 * s) / 64.0f; } else { table = true; memcpy(j->lut + row * 512, ly, 256); memcpy(j->lut + row * 512 + 256, lc, 256); flush(j->lut + row * 512, 512); orderAll(); bytes(&j->tl[row], j->lut, 24); tex(1, &j->tl[row]); } }
    begin2(to); for (int c = 0; c < 2; c++) { src(0, &g->whole[c].vb); tex(0, c ? &from->oc : &from->oy); put(0, c ? to->c : to->y, f ? (c ? g->elCf : g->elYf) : (c ? g->elC : g->elY), true); con(1, a[c], b[c], (float)(row * 2 + c), 0); go(table ? 123 : 118, g->nWhole[f][c].first, g->nWhole[f][c].n); } end2(to, true); /* from and to may be one surface, and it is read next */ tex(1, NULL);
}
// reference i in form f, grey if missing, compensated if wanted. which view: 0 frame, 1 + bottom, 3 both fields
static View* reference(Vc1Gpu* g, Job* j, const Vc1Pic* q, const JxSeg* e, int which, int bottom, Slot* cur)
{
    Slot* k = which == 2 ? cur : g->slot + q->slot[which]; if (which == 2 || q->slot[which] >= 0) { } else return NULL; if (!e->comp[which]) return k->v + 3; Slot* x = g->slot + SLOTS + which; if (!x->m.p && !slotRoom(g, x)) return NULL; (void)bottom; for (int f = 0; f < 2; f++) through(g, j, k->v + 1 + f, x->v + 1 + f, 1, e->luty[which][f], e->lutuv[which][f], which * 2 + f, -1); return x->v + 3;
}
static int submitI(Vc1Gpu* g, Job* j, const Vc1Pic* q, Slot* cur)
{
    const JxSeg* e = q->seg; SegI* o = j->segi; const PartOut* po = j->out; const int W = g->W, H = g->H; u32 refs = o->refs; if (e->copy) refs |= 1;
    for (int i = 0; i < 2; i++) if (refs >> i & 1 && q->slot[i] >= 0 && g->slot[q->slot[i]].form < 0) { Slot* k = g->slot + q->slot[i]; for (int f = 1; f < 3; f++) through(g, j, k->v + f, k->v + f, 1, NULL, NULL, 0, 128); k->form = 1; }
    if (e->copy) { for (int f = 1; f < 3; f++) through(g, j, g->slot[q->slot[0]].v + f, cur->v + f, 1, NULL, NULL, 0, -1); cur->form = 1; return 0; }
    View* rv[2] = { NULL, NULL }; for (int i = 0; i < 2; i++) if (refs >> i & 1 && !(rv[i] = reference(g, j, q, e, i, 0, cur))) return 1;
    Slot* w = g->slot + WORK; if (!w->m.p && !slotRoom(g, w)) return 1; View* t = e->filter ? w->v + 3 : cur->v + 3; const u32 eY = g->elYf * 2, eC = g->elCf * 2;
    u32 any = 0, smooth = 0; for (int i = 0; i < PARTS; i++) { for (int k = 0; k < 4; k++) any |= po[i].t[k].n | po[i].u[k].n; smooth |= po[i].v.n | po[i].z[0].n; }
    if (any) { src(0, &j->v[1]); src(1, &j->v[0]); con(1, 0, 0, 0, 0); target(0, g->resid.p, ZERO * 16, 2); beginR(g); for (int k = 0; k < 4; k++) for (int i = 0; i < PARTS; i++) { go(k, po[i].t[k].first, po[i].t[k].n); go(4 + k, po[i].u[k].first, po[i].u[k].n); } endR(g, false); }
    if (smooth) { src(0, &j->v[6]); src(1, &g->resid.vb); target(0, g->resid.p, ZERO * 16, 2); beginR(g); for (int f = 0; f < 2; f++) { con(1, f ? .375f : .5f, f ? .5f : .375f, 0, 0); for (int i = 0; i < PARTS; i++) { const Range& r = f ? po[i].z[0] : po[i].v; go(124, r.first, r.n); } } endR(g, true); }
    src(1, &g->resid.vb); con(12, .5f - e->rnd / 16.0f, 0, 0, 0); con(13, e->offset ? 128.0f : 0.0f, 0, 0, 0);
    for (int bi = 0; bi < 2; bi++) { u32 some = !bi; if (bi) for (int r = 0; r < 2; r++) for (int k = 0; k < IKEYS; k++) if (k >> 8 & 1) some |= o->ln[r][k]; if (!some) break; begin2(t); src(0, &j->vi[0]); put(0, t->y, eY, true); put(14, t->y, eY, false); tex(1, &t->oy);
        for (int r = 0; r < 2; r++) { if (!rv[r]) continue; tex(0, &rv[r]->ry); for (int x = 0; x < 16; x++) { bool set = false; const int kind = !x ? 0 : e->bilinear ? 4 : x & 3 ? x >> 2 ? 3 : 1 : 2; for (int way = 0; way < 3; way++) for (int k = 0; k < 16; k++) { const int key = way << 9 | bi << 8 | x << 4 | k; const u32 n = o->ln[r][key]; if (!n) continue; if (!set) fraction(e->bilinear && x, x, e->rnd), set = true; go(256 + ((((kind * 3 + way) * 4 + (k >> 2)) * 2 + (k >> 1 & 1)) * 2 + bi) * 2 + (k & 1), o->l0[r][key] * 2, n * 2); } } }
        if (!bi) go(130, o->iy.first * 2, o->iy.n * 2); src(0, &j->vi[1]); put(0, t->c, eC, true); put(14, t->c, eC, false); tex(1, &t->oc); for (int r = 0; r < 2; r++) { if (!rv[r]) continue; tex(0, &rv[r]->rc); for (int k = 0; k < ICKEYS; k++) if ((k >> 1 & 1) == bi) go(140 + k, o->c0[r][k], o->cn[r][k]); } if (!bi) go(131, o->ic.first, o->ic.n); end2(t, bi != 0); }
    if (e->filter) { View* d = cur->v + 3; src(1, &j->v[4]); con(1, (float)e->pq, 0, 0, 0); // horizontal edges, one macroblock row of both fields after the other, from the work surface into the picture. A row reads what the one before it wrote there, and the cache line that brings row r + 1 may have been loaded with row r, before it was written: a full stop after every row (found by "gpu")
        for (int m = 0; m < H; m++) { begin2(d); for (int c = 0; c < 2; c++) { src(0, &g->rowT[c].vb); tex(0, c ? &t->oc : &t->oy); tex(1, c ? &d->oc : &d->oy); put(0, c ? d->c : d->y, c ? eC : eY, true); put(14, c ? d->c : d->y, c ? eC : eY, false); const u32 per = W * (c ? 4 : 8); go((m ? 127 : 126) + c * 2, (c ? g->N * 8 : 0) + m * per, per); } end2(d, true); }
        tex(1, NULL); for (int lv = 0; lv < o->levels; lv++) { begin2(d); for (int c = 0; c < 2; c++) for (int f = 0; f < 2; f++) { const u32 n = o->sn[c][f][lv]; if (!n) continue; View* x = cur->v + 1 + f; src(0, c ? &g->edgesC.vb : &g->edges.vb); con(1, (float)e->pq, (float)(2 * g->N * (c ? 2 : 8)), (float)(g->N * (c ? 2 : 8)), 0); tex(0, c ? &x->oc : &x->oy); put(0, c ? x->c : x->y, c ? g->elCf : g->elYf, false); go(c ? 115 : 113, o->s0[c][f][lv], n); } end2(d, true); } }
    View* d = cur->v + 3; begin2(d); for (int f = 0; f < 2; f++) for (int c = 0; c < 2; c++) { View* x = cur->v + 1 + f; src(0, &g->border[c].vb); tex(0, c ? &x->oc : &x->oy); put(0, c ? x->c : x->y, c ? g->elCf : g->elYf, false); con(1, 0, 0, 0, 0); go(116 + c, g->bTop[1][c].first, g->bTop[1][c].n); con(1, 0, 1, 0, 0); go(116 + c, g->bLow[1][c].first, g->bLow[1][c].n); } end2(d, true); cur->form = 1; return 0;
}
int vc1gpu_fits(Vc1Gpu* g, int job, const Vc1Pic* q)
{
    const Job* j = g->job + job; for (int s = 0; s < q->nseg; s++) { const JxSeg* e = q->seg + s; u32 r = e->interlaced ? j->segi->refs : j->seg[s].refs; const int form = e->field || e->interlaced; if (e->copy) r |= 1; for (int i = 0; i < 4; i++) if (r >> i & 1) { const int k = q->slot[i & 1]; if (k < 0 || (g->slot[k].form >= 0 && g->slot[k].form != form) || (g->slot[k].form >= 0 && !e->ref_interlaced[i & 1] == form)) return 0; } if (e->smooth && !j->o.p) return 0; } return 1;
}
int vc1gpu_refuse;
static int refused(Job* j, Slot* cur) { stateOff(); j->fence = cur->fence = fence(); order(); j->busy = 1; return 1; }      // no memory for a slot of our own: what is drawn already is awaited before anything is freed
int vc1gpu_submit(Vc1Gpu* g, int job, const Vc1Pic* q)
{
    if (vc1gpu_refuse && !--vc1gpu_refuse) return 1;                        // test: this picture is refused
    const double t0 = now(); cost.draws = cost.stops = 0; Job* j = g->job + job; Slot* cur = g->slot + q->slot[2]; const int parts = perSeg(q); if (q->seg->interlaced) { const SegI* l = j->segi; if (!j->q.p) return 1; flush(j->iluma, (l->iy.first + l->iy.n) * 24); flush(j->ichroma, (l->ic.first + l->ic.n) * 32); flush(j->ff, g->N * 128); } else { const SegOut* l = j->seg + q->nseg - 1; flush(j->luma, (l->iy.first + l->iy.n) * 16); flush(j->chroma, (l->ic.first + l->ic.n) * 24); } orderAll(); /* the parts share lines of these two lists */ stale(j->m.p, j->m.size); if (j->o.p) stale(j->o.p, j->o.size); if (j->q.p) stale(j->q.p, j->q.size);
    stateOn(); Fence fa = 0; double ta = 0; if (vc1gpu_clock) { fa = fence(); while (pending(fa)) {} ta = now(); }
    if (q->seg->interlaced) { if (submitI(g, j, q, cur)) return refused(j, cur); } else for (int s = 0; s < q->nseg; s++) {
        const JxSeg* e = q->seg + s; SegOut* o = j->seg + s; const PartOut* po = j->out + s * parts; const int f = e->field ? 1 : 0, w = f ? (e->bottom ? 2 : 1) : 0; View* t = cur->v + w; const u32 eY = f ? g->elYf : g->elY, eC = f ? g->elCf : g->elC; u32 refs = o->refs; if (e->copy) refs |= f ? (e->bottom ? 4 : 1) : 1;
        for (int i = 0; i < 2; i++) if (refs & (5 << i) && q->slot[i] >= 0 && g->slot[q->slot[i]].form < 0) { Slot* k = g->slot + q->slot[i]; if (f) { through(g, j, k->v + 1, k->v + 1, 1, NULL, NULL, 0, 128); through(g, j, k->v + 2, k->v + 2, 1, NULL, NULL, 0, 128); } else through(g, j, k->v, k->v, 0, NULL, NULL, 0, 128); k->form = f; }   // FFmpeg's grey picture where a reference is missing
        View* rv[8]; for (int r = 0; r < 8; r++) { const int which = r & 4 ? 2 : r & 1, bot = r >> 1 & 1; rv[r] = NULL; if (!(refs >> r & 1)) continue; Slot* k = r & 4 ? cur : g->slot + q->slot[which]; rv[r] = k->v + (f ? 1 + bot : 0);
            if (e->comp[which]) { Slot* x = g->slot + SLOTS + which; if (!x->m.p && !slotRoom(g, x)) return refused(j, cur); const u8 *ly = e->luty[which][bot], *lc = e->lutuv[which][bot]; View* n = x->v + (f ? 1 + bot : 0); through(g, j, rv[r], n, f, ly, lc, s * 6 + which * 2 + bot, -1); rv[r] = n; } }
        if (e->copy) { through(g, j, f ? g->slot[q->slot[0]].v + w : g->slot[q->slot[0]].v, t, f, NULL, NULL, 0, -1); cur->form = f; continue; }
        bool any = false; for (int k = 0; k < 4; k++) for (int i = 0; i < parts; i++) any |= po[i].t[k].n != 0;
        if (any) { src(0, &j->v[1]); src(1, &j->v[0]); con(1, 0, 0, 0, 0); target(0, g->resid.p, ZERO * 16, 2); beginR(g);
            for (int k = 0; k < 4; k++) for (int i = 0; i < parts; i++) go(k, po[i].t[k].first, po[i].t[k].n); endR(g, false);
            bool v = false; for (int i = 0; i < parts; i++) v |= po[i].v.n != 0; if (v) { src(0, &j->v[6]); src(1, &g->resid.vb); beginR(g); for (int i = 0; i < parts; i++) go(119, po[i].v.first, po[i].v.n); endR(g, true); } }
        src(1, &g->resid.vb); con(12, .5f - e->rnd / 16.0f, 0, 0, 0); con(13, e->offset ? 128.0f : 0.0f, 0, 0, 0);
        for (int bi = 0; bi < 2; bi++) { bool some = !bi; if (bi) for (int r = 0; r < 8 && !some; r++) if (rv[r]) for (int k = 256; k < 512 && !some; k++) some = o->ln[r][k] != 0; if (!some) break; begin2(t); src(0, &j->v[2]); put(0, t->y, eY, true); tex(1, &t->oy);
            for (int r = 0; r < 8; r++) { if (!rv[r]) continue; bool set = false; for (int x = 0; x < 16; x++) { bool cons = false; for (int k = 0; k < 8; k++) { const int key = bi << 8 | x << 3 | k; const u32 n = o->ln[r][key]; if (!n) continue; if (!set) tex(0, &rv[r]->ry), set = true; if (!cons) fraction(e->bilinear && x, x, e->rnd), cons = true; const int kind = !x ? 0 : e->bilinear ? 4 : x & 3 ? x >> 2 ? 3 : 1 : 2; go(16 + kind * 16 + (k >> 1) * 4 + (k & 1) * 2 + bi, o->l0[r][key] * 2, n * 2); } } }
            if (!bi) { if (o->smooth) { src(0, &j->v[7]); for (int i = 0; i < parts; i++) go(120, po[i].y.first, po[i].y.n); } else go(110, o->iy.first, o->iy.n); }
            src(0, &j->v[3]); put(0, t->c, eC, true); tex(1, &t->oc); for (int r = 0; r < 8; r++) { if (!rv[r]) continue; bool set = false; for (int k = 0; k < 4; k++) { const u32 n = o->cn[r][bi * 4 + k]; if (!n) continue; if (!set) tex(0, &rv[r]->rc), set = true; go(100 + (k >> 1) * 4 + (k & 1) * 2 + bi, o->c0[r][bi * 4 + k] * 4, n * 4); } }
            if (!bi) { if (o->smooth) { src(0, &j->v[8]); for (int h = 0; h < 2; h++) for (int i = 0; i < parts; i++) go(121 + h, po[i].z[h].first, po[i].z[h].n); } else go(111, o->ic.first * 4, o->ic.n * 4); } end2(t, bi != 0); }
        if (e->filter) { const bool all = e->filter == 1; for (int k = 0; k < 4; k++) { if (all && k & 1) continue; const int d = k >> 1; u32 n = all ? 1 : 0; for (int i = 0; i < parts; i++) n += po[i].f[k].n + po[i].g[k].n; if (!n) continue; begin2(t);
            for (int c = 0; c < 2; c++) { src(0, c ? &g->edgesC.vb : &g->edges.vb); src(1, all ? (c ? &g->allC.vb : &g->all.vb) : &j->v[4 + c]); con(1, (float)e->pq, (float)(k * g->N * (c ? 2 : 8)), (float)(g->N * (c ? 2 : 8)), 0); tex(0, c ? &t->oc : &t->oy); put(0, c ? t->c : t->y, c ? eC : eY, false); const int sd = 112 + d + c * 2; if (all) { const u32* r = g->rowN[c][d]; go(sd, r[0], r[e->end] - r[0]); } else for (int i = 0; i < parts; i++) { const Range& r = c ? po[i].g[k] : po[i].f[k]; go(sd, r.first, r.n); } } end2(t, true); } }
        begin2(t); for (int c = 0; c < 2; c++) { src(0, &g->border[c].vb); tex(0, c ? &t->oc : &t->oy); put(0, c ? t->c : t->y, c ? eC : eY, false); con(1, 0, 0, 0, 0); go(116 + c, g->bTop[f][c].first, g->bTop[f][c].n); con(1, 0, 1, 0, 0); go(116 + c, g->bLow[f][c].first, g->bLow[f][c].n); } end2(t, true); cur->form = f; }
    stateOff(); j->fence = cur->fence = fence(); order(); j->busy = 1; cur->drawn = 1; cost.submit = now() - t0; cost.pictures++;
#ifdef VC1_PC
    counted(q->seg->interlaced ? 2 : q->nseg - 1, cost.draws, cost.stops);
#endif
    if (vc1gpu_clock) { while (pending(j->fence)) {} const double d = now() - ta; double* k = vc1gpu_kind[q->seg->interlaced ? 2 : q->seg->field ? 1 : 0]; gpuMs += d; k[0]++; k[1] += d; if (d > k[2]) k[2] = d; } return 0;
}
void vc1gpu_cost(Vc1Cost* c) { *c = cost; } double vc1gpu_time() { const double t = gpuMs; gpuMs = 0; return t; }
// ---- back to the CPU, and to the screen
int vc1gpu_read(Vc1Gpu* g, int s, u8* y, int sy, u8* cb, u8* cr, int sc)
{
    if (vc1gpu_wait(g, s, 3000)) return 1; Slot* k = g->slot + s; const int W = g->W, H = g->H, f = k->form == 1; out(k->m.p, k->m.size); orderAll();
    for (int fd = 0; fd <= f; fd++) { const View* v = k->v + (f ? 1 + fd : 0); const int h = f ? H / 2 : H; u8 *dy = y + fd * sy, *db = cb + fd * sc, *dr = cr + fd * sc; const int ly = sy << f, lc = sc << f; const u32 *py = (u32*)v->y, *pc = (u32*)v->c;
        for (int r = 0; r < h * 2; r++) for (int x = 0; x < W * 2; x++) { const u32* a = py + g->ty[r * W * 2 + x]; AHEAD(256, a); u8* d = dy + r * 8 * ly + x * 8; for (int q = 0; q < 2; q++, a += 4, d += 4 * ly) {
                { const u32 v_[8] = { TEXEL(a), TEXEL(a + 1), TEXEL(a + 2), TEXEL(a + 3), TEXEL(a + 8), TEXEL(a + 9), TEXEL(a + 10), TEXEL(a + 11) }; for (int l = 0; l < 4; l++) { u8* o = d + l * ly; const int sft = 24 - 8 * l; for (int i = 0; i < 8; i++) o[i] = (u8)(v_[i] >> sft); } } } }
        for (int r = 0; r < h; r++) for (int x = 0; x < W; x++) for (int q = 0; q < 4; q++) { const u32* a = pc + g->tc[r * W + x] + (q & 1) * 4 + (q >> 1) * 64; for (int i = 0; i < 8; i++) { const u32 v_ = TEXEL(a + (i & 3) + (i >> 2) * 8); const int o = (r * 8 + q * 2) * lc + x * 8 + i; db[o] = (u8)(v_ >> 24); db[o + lc] = (u8)(v_ >> 16); dr[o] = (u8)(v_ >> 8); dr[o + lc] = (u8)v_; } } }
    out(k->m.p, k->m.size); orderAll(); return 0;
}
int vc1gpu_fields(Vc1Gpu* g, int s) { return g->slot[s].form == 1; }
void* vc1gpu_texture(Vc1Gpu* g, int s, int plane) { Slot* k = g->slot + s; View* v = k->v + (k->form == 1 ? 1 + (plane >> 1) : 0); return plane & 1 ? &v->sc : &v->sy; }
void vc1gpu_used(Vc1Gpu* g) { g->drawn = fence(); }
#ifdef VC1_PC
void vc1gpu_draw(Vc1Gpu*, int, float, float, float, float, float, float, float, float, int, int) {}
#else
int vc1gpu_cell = 0;        // 0: the picture is one rectangle. Otherwise squares of so many screen pixels: for tests only, measured on the console they cure no colour difference and cost 0.02 to 0.26 ms
void vc1gpu_draw(Vc1Gpu* g, int s, float sx, float sy, float sw, float sh_, float x, float y, float w, float h, int matrix, int full)
{
    // Cut to the screen first: with a corner outside it (fill mode) the GPU interpolates the place too inexactly, up to 1/100 of a sample and along the diagonal more than 1/32 (measured); with all corners inside at most 1/1000
    D3DVIEWPORT9 vp; dev->GetViewport(&vp); const float x0 = max(x, (float)vp.X), y0 = max(y, (float)vp.Y), x1 = min(x + w, (float)(vp.X + vp.Width)), y1 = min(y + h, (float)(vp.Y + vp.Height)); if (x1 <= x0 || y1 <= y0) return;
    Slot* k = g->slot + s; const int f = k->form == 1; View *a = k->v + (f ? 1 : 0), *b = k->v + (f ? 2 : 0); const float r = (float)(f ? g->rowsF : g->rows); const float ox = vp.X + .5f, oy = vp.Y + .5f /* pixel centres are whole numbers */, ax = 2.0f / vp.Width, ay = 2.0f / vp.Height;
    const float c0[4] = { 1.0f / (g->W * 16), 1 / r, 1.0f / (g->W * 8), 1 / r }, c1[4] = { sx, sx + sw - 1, sy, sy + sh_ - 1 };
    const float kr = matrix ? .2126f : .299f, kb = matrix ? .0722f : .114f, kg = 1 - kr - kb, ys = full ? 1 : 255.0f / 219, cs = full ? 1 : 255.0f / 224, yo = full ? 0 : 16.0f / 255, co = 128.0f / 255, rv = 2 * (1 - kr) * cs, bu = 2 * (1 - kb) * cs, gv = rv * kr / kg, gu = bu * kb / kg; const float M[3][4] = { { ys, 0, rv, -ys * yo - rv * co }, { ys, -gu, -gv, -ys * yo + (gu + gv) * co }, { ys, bu, 0, -ys * yo - bu * co } };
    D3DTexture* t[4] = { &a->sy, &a->sc, &b->sy, &b->sc }; for (int i = 0; i < 4; i++) { dev->SetTexture(i, t[i]); dev->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetVertexDeclaration(declShow); dev->SetVertexShader(vsShow); dev->SetPixelShader(f ? psShowF : psShow); dev->SetPixelShaderConstantF(0, c0, 1); dev->SetPixelShaderConstantF(1, c1, 1); dev->SetPixelShaderConstantF(2, M[0], 3); { const float W0 = x1 - x0, H0 = y1 - y0, cw = vc1gpu_cell ? (float)vc1gpu_cell : W0, ch = vc1gpu_cell ? (float)vc1gpu_cell : H0; float v[256][4]; int n = 0; for (float b = 0; b < H0; b += ch) for (float a = 0; a < W0; a += cw) { const float a1 = min(a + cw, W0), b1 = min(b + ch, H0), X0 = (x0 + a - ox) * ax - 1, X1 = (x0 + a1 - ox) * ax - 1, Y0 = 1 - (y0 + b - oy) * ay, Y1 = 1 - (y0 + b1 - oy) * ay, U0 = sx + (x0 - x + a) * sw / w, U1 = sx + (x0 - x + a1) * sw / w, V0 = sy + (y0 - y + b) * sh_ / h, V1 = sy + (y0 - y + b1) * sh_ / h; const float q[4][4] = { { X0, Y0, U0, V0 }, { X1, Y0, U1, V0 }, { X1, Y1, U1, V1 }, { X0, Y1, U0, V1 } }; memcpy(v[n], q, sizeof q); if (!vc1gpu_cell) { memcpy(v[2], q[3], 16); memcpy(v[3], q[2], 16); dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, 16); break; } n += 4; if (n == 256) { dev->DrawPrimitiveUP(D3DPT_QUADLIST, 64, v, 16); n = 0; } } if (n) dev->DrawPrimitiveUP(D3DPT_QUADLIST, n / 4, v, 16); } for (int i = 0; i < 4; i++) dev->SetTexture(i, NULL); g->drawn = fence();
}
#endif
