// H.264 on the GPU: 8 and 10 bit, fields, MBAFF, exact cell numbers, open from any thread, up to 24 slots with fields
// H.264 pictures on the Xbox 360's GPU: Direct3D half of the library. Interface: h264gpu.h, lists: lists.h, shaders: shaders/.
// Order of one picture (unfiltered picture R, scratch S, finished picture F):
//   residual + vectors for the filter | prediction, list 0 | prediction, second list, averaged into R + filter strengths | intra levels, copied
//   into R | loop filter R -> F: diagonal after diagonal (waves.hlsl), or, if the folder fast/ is there, for the whole picture at once | repeated border of F
#include <xtl.h>
#include <xgraphics.h>
#include <ppcintrinsics.h>
#include "h264gpu.h"
#ifdef JX_PROFILE
static unsigned jx_tickAt; static double jx_ticks[8]; static __forceinline void jx_tick(int n) { const unsigned t = (unsigned)__mftb(); if (n) jx_ticks[n] += t - jx_tickAt; jx_tickAt = t; } // only the low half: the pair can be read wrongly
#define JX_TICK(n) jx_tick(n);
extern "C" void jx_profile(double* ms) { for (int i = 0; i < 8; i++) { ms[i] = jx_ticks[i] / 49875.0; jx_ticks[i] = 0; } }
#endif
#include "build/h264_shaders.h"
#ifndef JX_HAS_FAST
#define JX_NO_FAST
#endif
#include "lists.h"
#include "build/h264_nothing.h" // a pixel shader that writes nothing, made by build.ps1
#include "build/h264_show_v.h"
#include "build/h264_show_p.h"
#ifdef JX_TEST
#include "build/h264_show_where.h"
#include "build/h264_show_raw.h"
#endif
struct JxMem { BYTE* p; DWORD size; D3DVertexBuffer vb; };
struct JxSurf { JxMem y, c; D3DTexture ty, tc /* whole numbers */, sy, sc /* 0..1, for the screen */; };
struct JxPic { JxSurf f[3]; /* frame, and in interlaced streams its top and its bottom field as pictures of half the height, each with its border */ DWORD fence; bool used; };
// memory of the lists of one picture: needed from the first h264gpu_rows until the GPU is done, so there are fewer of them than jobs
struct JxBlock { bool used; int field; /* the pieces are made for: 1 = half the height, 2 = macroblock pairs */ BYTE* mem; DWORD memSize; void* cpu; JxLists list; float* scale; bool scaleMade; BYTE scaleKey[1 + 96 + 128]; D3DVertexBuffer vT4a, vT4b, vT8, vC4, vEdge, vUnit, vCunit, vPlaceY, vPlaceC, vItem, vFineItem, vWeightOf, vOrder, vWeight, vScale, vScale8, vMUnit, vMBlock, vMWave; };
struct H264Job { H264Gpu* g; int state; /* 0 free, 1 being filled, 2 on the GPU */ DWORD seq; /* order of begin */ DWORD fence; JxBlock* b; volatile LONG rowsDone; bool ready; int error; double msRows, msMerge;
    BYTE* mem; DWORD memSize; H264Head* head; H264Slice* slices; H264Mb* mbs; H264Fine* fines; H264FieldWeights* fields; D3DVertexBuffer vMb, vFine, vSlice; short chunks[256]; int nChunks; };
// everything that depends on the height: once for frames, once for fields. H264Gpu inherits it: jx_use() puts the one of the picture in work there
struct JxGeo { int h, n, rowsY, rowsC; DWORD elY, elC; JxMem places, placesC, border, borderC, waveList, same, allC, allY; DWORD nBorder, nBorderC, nAllC; int* waveAt;
#ifdef JX_HAS_FAST
    JxMem filter, cross[4];
#endif
};
struct H264Gpu : JxGeo {
    D3DDevice* dev; JxGeo geo[2]; int inter /* fields possible */, w, depth /* bits per sample - 8 */, sb /* bytes of 4 samples */, set /* of shaders: 0 = 8 bits, 1 = 10 bits */, pics, jobs, pitchC; JxPic* pic; H264Job* job; JxBlock* block; int blocks, reserve; DWORD seq; volatile LONG hung, stopped; int gpuLimit, callLimit; /* ms */ double progress; /* when the GPU last finished a picture or got the first one */ D3DVertexShader* sh[JX_SH_COUNT]; D3DPixelShader* ps;
    JxMem r, rc, residual, info, parY, parC, mv0, mv1, units, unitsC, edges, packY, packC, /* MBAFF: */ parX, rf[2], rfc[2], pairPlaces, pairPlacesC; D3DTexture tr, trc, trf[2], trfc[2]; int waves /* 1 = this way */; DWORD filtered[2]; /* pictures: fast, waves */
#ifdef JX_HAS_FAST
    JxMem s, columns; D3DTexture ts;
#endif
    BYTE* cells; D3DVertexBuffer vCells; int chunks; volatile LONG* chunkUsed; CRITICAL_SECTION lock; JxBuilder build[2]; H264GpuCost cost; D3DVertexShader* showV; D3DPixelShader* showP; D3DVertexDeclaration* showD; JxMem* open_[4]; int nOpen;
};
static void jx_use(H264Gpu* g, int field) { *(JxGeo*)g = g->geo[field]; }
static double jx_now() { static double k; LARGE_INTEGER t; if (!k) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1000.0 / f.QuadPart; } QueryPerformanceCounter(&t); return t.QuadPart * k; }
static void jx_header(D3DVertexBuffer* v, void* p, DWORD size) { XGSetVertexBufferHeader(size, 0, D3DPOOL_DEFAULT, 0, v); XGOffsetResourceAddress(v, p); }
static bool jx_mem(JxMem* m, DWORD size) { m->size = (size + 4095) & ~4095u; m->p = (BYTE*)XPhysicalAlloc(m->size, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!m->p) return false; memset(m->p, 0, m->size); jx_header(&m->vb, m->p, m->size); return true; }
static void jx_free(JxMem* m) { if (m->p) XPhysicalFree(m->p); m->p = NULL; }
static bool jx_tex(D3DTexture* t, const JxMem& m, int w, int h, int whole = 1, int sb = 4) { UINT base = 0; XGSetTextureHeader(w, h, 1, 0, (D3DFORMAT)((sb == 8 ? 26 | 1 << 6 /* 8 in 16 */ : 6) | 1 << 8 | whole << 17 | 0x688 << 18), 0, 0, 0, 0, t, &base, NULL); if (base > m.size) return false; XGOffsetBaseTextureAddress(t, m.p, m.p); return true; }
static DWORD jx_tiled(int x, int y, int pitch, int sb = 4) { return XGAddress2DTiledOffset(x, y, pitch, sb); }
static void jx_target(H264Gpu* g, UINT reg, const JxMem& m, DWORD elements, GPUCOLORFORMAT f, GPUSURFACENUMBER n, GPUENDIAN128 e)
{
    const DWORD u = f == GPUCOLORFORMAT_8_8_8_8 ? 4 : 8; if (elements * u > m.size) elements = m.size / u; /* never past its memory */ GPU_MEMEXPORT_STREAM_CONSTANT c; GPU_SET_MEMEXPORT_STREAM_CONSTANT(&c, m.p, elements, SURFACESWAP_LOW_RED, n, f, e); g->dev->SetVertexShaderConstantF(reg, (float*)&c, 1);
}
#define JX_SAMPLES GPUCOLORFORMAT_8_8_8_8, GPUSURFACENUMBER_UINTEGER, GPUENDIAN128_NONE       /* picture */
#define JX_PAIRS GPUCOLORFORMAT_16_16_16_16, GPUSURFACENUMBER_UINTEGER, GPUENDIAN128_NONE     /* picture, 32 bytes per export */
#define JX_BYTES GPUCOLORFORMAT_8_8_8_8, GPUSURFACENUMBER_UINTEGER, GPUENDIAN128_8IN32        /* read by a vertex fetch */
#define JX_SHORTS GPUCOLORFORMAT_16_16_16_16, GPUSURFACENUMBER_SINTEGER, GPUENDIAN128_8IN32
// a picture: row = one row of texels per export, pair = 4 columns x 2 rows (packed into 16 bit pairs with 8 bit samples)
static void jx_row(H264Gpu* g, UINT reg, const JxMem& m, DWORD el) { if (g->sb == 4) jx_target(g, reg, m, el, JX_SAMPLES); else jx_target(g, reg, m, el, GPUCOLORFORMAT_16_16_16_16, GPUSURFACENUMBER_UINTEGER, GPUENDIAN128_8IN16); }
static void jx_pair(H264Gpu* g, UINT reg, const JxMem& m, DWORD el) { if (g->sb == 4) jx_target(g, reg, m, el / 2, JX_PAIRS); else jx_row(g, reg, m, el); }
static void jx_packed(H264Gpu* g, UINT reg, const JxMem& m, DWORD el) { if (g->sb == 4) jx_target(g, reg, m, el, JX_BYTES); else jx_target(g, reg, m, el, GPUCOLORFORMAT_16_16_16_16, GPUSURFACENUMBER_UINTEGER, GPUENDIAN128_8IN32); } // samples for a vertex fetch
static void jx_const(H264Gpu* g, UINT reg, double a, double b, double c, double d) { const float v[4] = { (float)a, (float)b, (float)c, (float)d }; g->dev->SetVertexShaderConstantF(reg, v, 1); }
static void jx_stream(H264Gpu* g, UINT s, D3DVertexBuffer* v) { g->dev->SetStreamSource(s, v, 0, 4); }
static void jx_sampler(H264Gpu* g, UINT s, D3DTexture* t) { g->dev->SetTexture(D3DVERTEXTEXTURESAMPLER0 + s, t); }
static void jx_draw(H264Gpu* g, int shader, DWORD first, DWORD count) { if (!count) return; g->dev->SetVertexShader(g->sh[shader]); g->dev->DrawVertices(D3DPT_POINTLIST, first, count); g->cost.draws++; }
static void jx_begin(H264Gpu* g, JxMem* a, JxMem* b = NULL, JxMem* c = NULL, JxMem* d = NULL) { JxMem* m[4] = { a, b, c, d }; g->nOpen = 0; for (int i = 0; i < 4; i++) if (m[i]) { g->dev->BeginExport(g->nOpen, &m[i]->vb, D3DBEGINEXPORT_VERTEXSHADER); g->open_[g->nOpen++] = m[i]; } }
static void jx_end(H264Gpu* g, DWORD flag = D3DENDEXPORT_NOT_DONE_EXPORTING) { for (int i = g->nOpen; i--; ) g->dev->EndExport(i, &g->open_[i]->vb, flag); } // the next pass sees the data
// End of a pass that READ the memory it wrote (second prediction, corner, vert). Its own fetches leave old texels in the texture cache, and neither
// EndExport (with or without NOT_DONE) nor InvalidateGpuCache removes them reliably: the next pass then sees samples from before this one
// (measured: jx_test_edges). A second, empty bracket on the same memory does.
static void jx_endOwn(H264Gpu* g) { JxMem* m[4]; const int n = g->nOpen; for (int i = 0; i < 4; i++) m[i] = i < n ? g->open_[i] : NULL; jx_end(g, 0); jx_begin(g, m[0], m[1], m[2], m[3]); jx_end(g, 0); }
// The standard's order: diagonal x + 2 y after diagonal. Everything in packed buffers and vertex fetches, two passes per diagonal
static void jx_waves(H264Gpu* g, JxSurf* f)
{
    const int N = g->n, W = g->w, H = g->h, waves = W + 2 * (H - 1); const DWORD elRc = ((W * 8 + 31) & ~31) * ((H * 4 + 31) & ~31);
    jx_packed(g, 0, g->packY, (N + 1) * 64); jx_packed(g, 1, g->packC, (N + 1) * 32); jx_const(g, 2, W, N, 0, 0);
    jx_begin(g, &g->packY, &g->packC); jx_stream(g, 6, &g->places.vb); jx_sampler(g, 0, &g->tr); jx_draw(g, JX_SH_PACKY, 0, N * 4); jx_stream(g, 6, &g->placesC.vb); jx_sampler(g, 0, &g->trc); jx_draw(g, JX_SH_PACKC, 0, N * 4); jx_end(g);
    jx_stream(g, 0, &g->waveList.vb); jx_stream(g, 1, &g->parY.vb); jx_stream(g, 2, &g->parC.vb); jx_stream(g, 3, &g->info.vb); jx_stream(g, 4, &g->packY.vb); jx_stream(g, 5, &g->packC.vb);
    for (int i = 0; i < waves; i++) { const DWORD a = g->waveAt[i], n = g->waveAt[i + 1] - a; jx_begin(g, &g->packY, &g->packC); jx_draw(g, JX_SH_LUMAV, a * 4, n * 4); jx_draw(g, JX_SH_CHROMAV, a * 4, n * 4); jx_end(g); jx_begin(g, &g->packY, &g->packC); jx_draw(g, JX_SH_LUMAH, a * 4, n * 4); jx_draw(g, JX_SH_CHROMAH, a * 2, n * 2); jx_end(g); }
    jx_begin(g, &f->y, &g->rc); jx_pair(g, 0, f->y, g->elY); jx_stream(g, 0, &g->same.vb); jx_stream(g, 1, &g->packY.vb); jx_stream(g, 3, &g->places.vb); jx_draw(g, JX_SH_PLACE8, 0, N * 4);
    jx_pair(g, 0, g->rc, elRc); jx_stream(g, 1, &g->packC.vb); jx_stream(g, 3, &g->placesC.vb); jx_draw(g, JX_SH_PLACE4, 0, N * 4); jx_endOwn(g); // rc was read as a texture before
    jx_begin(g, &f->c); jx_stream(g, 0, &g->allC.vb); jx_sampler(g, 0, &g->trc); jx_const(g, 2, 2, W * 8 + 1, JX_PAD + 1, JX_PAD + H * 4); jx_pair(g, 6, f->c, g->elC); jx_draw(g, JX_SH_SHIFT, 0, g->nAllC); jx_end(g);
}
#include "mbaff.inl"
static void jx_flush(const void* p, size_t size) { const char* a = (const char*)((size_t)p & ~127), *e = (const char*)p + size; for (; a < e; a += 128) __dcbst(0, a); }

int h264gpu_close(H264Gpu* g)
{
    if (!g) return H264GPU_OK; g->stopped = 1; if (g->dev && g->job) for (int i = 0; i < g->jobs; i++) if (g->job[i].state == 2) { double since = jx_now(); int left = -1; while (g->dev->IsFencePending(g->job[i].fence)) { int n = 0; for (int k = 0; k < g->jobs; k++) n += g->job[k].state == 2 && g->dev->IsFencePending(g->job[k].fence); if (n != left) { left = n; since = jx_now(); } if (g->hung || jx_now() - since > g->gpuLimit) { g->hung = 1; return H264GPU_HANG; /* nothing is freed: the GPU may still use it */ } Sleep(1); } }
    if (g->dev) { for (int i = 0; i < 8; i++) jx_stream(g, i, NULL); jx_sampler(g, 0, NULL); jx_sampler(g, 1, NULL); g->dev->SetVertexShader(NULL); g->dev->SetPixelShader(NULL); }
    for (int i = 0; i < JX_SH_COUNT; i++) if (g->sh[i]) g->sh[i]->Release(); if (g->ps) g->ps->Release(); if (g->showV) g->showV->Release(); if (g->showP) g->showP->Release(); if (g->showD) g->showD->Release();
    if (g->pic) for (int i = 0; i < g->pics; i++) for (int k = 0; k < 3; k++) { jx_free(&g->pic[i].f[k].y); jx_free(&g->pic[i].f[k].c); } if (g->job) for (int i = 0; i < g->jobs; i++) { if (g->job[i].mem) XPhysicalFree(g->job[i].mem); free(g->job[i].fields); } if (g->block) for (int i = 0; i < g->blocks; i++) { if (g->block[i].mem) XPhysicalFree(g->block[i].mem); free(g->block[i].cpu); }
    JxMem* all[] = { &g->r, &g->rc, &g->residual, &g->info, &g->parY, &g->parC, &g->mv0, &g->mv1, &g->units, &g->unitsC, &g->edges, &g->packY, &g->packC, &g->parX, g->rf, g->rf + 1, g->rfc, g->rfc + 1, &g->pairPlaces, &g->pairPlacesC,
#ifdef JX_HAS_FAST
        &g->s, &g->columns,
#endif
    }; for (int k = 0; k < 2; k++) { JxGeo* q = g->geo + k; JxMem* m[] = { &q->places, &q->placesC, &q->border, &q->borderC, &q->waveList, &q->same, &q->allC, &q->allY,
#ifdef JX_HAS_FAST
        &q->filter, q->cross, q->cross + 1, q->cross + 2, q->cross + 3,
#endif
        }; for (int i = 0; i < ARRAYSIZE(m); i++) jx_free(m[i]); free(q->waveAt); }
    for (int i = 0; i < ARRAYSIZE(all); i++) jx_free(all[i]);
    if (g->cells) XPhysicalFree(g->cells); free((void*)g->chunkUsed); free(g->pic); free(g->job); free(g->block); DeleteCriticalSection(&g->lock); free(g); return H264GPU_OK;
}
#ifdef JX_HAS_FAST
#include "fast/fast.inl"
#endif
static bool jx_places(H264Gpu* g)
{
    const int W = g->w, H = g->h, PW = (W * 16 + 31) & ~31, CW = (W * 8 + 31) & ~31, N = g->n; int x, y, q; bool ok = jx_mem(&g->places, N * 32) && jx_mem(&g->placesC, N * 32) ; if (!ok) return false;
    DWORD *a = (DWORD*)g->places.p, *c = (DWORD*)g->placesC.p;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) for (q = 0; q < 4; q++) { const int bx = x * 2 + (q & 1), by = y * 2 + (q >> 1); *a++ = jx_tiled(bx * 8, by * 2 + JX_PAD, PW, g->sb); *a++ = bx * 8 | (by * 2 + JX_PAD) << 16; *c++ = jx_tiled(bx * 4, by * 2, CW, g->sb); *c++ = bx * 4 | by * 2 << 16; }
    { const int cols = W * 16, rows = H * 4 + 2 * JX_PAD; g->nBorder = (DWORD)(cols / 4 * 4); if (!jx_mem(&g->border, g->nBorder * 8)) return false; DWORD* t = (DWORD*)g->border.p; for (y = 0; y < rows; y += 2) if (y < JX_PAD || y >= rows - JX_PAD) for (x = 0; x < cols; x += 4) { *t++ = jx_tiled(x, y, PW, g->sb); *t++ = x | y << 16; } }
    { const int cols = W * 8 + 4, rows = g->rowsC, in0 = JX_PAD + 1, in1 = in0 + H * 4 - 1; if (!jx_mem(&g->borderC, (cols / 4 * 12 + rows) * 8)) return false; DWORD *t = (DWORD*)g->borderC.p, k = 0; for (y = 0; y < rows; y += 2) for (x = 0; x < cols; x += 4) if (y < in0 || y + 1 > in1 || !x || x + 4 >= cols) { *t++ = jx_tiled(x, y, g->pitchC, g->sb); *t++ = x | y << 16; k++; } g->nBorderC = k; }
    // the loop filter in the standard's order
    { const int waves = W + 2 * (H - 1); g->waveAt = (int*)malloc((waves + 1) * sizeof(int)); if (!g->waveAt || !jx_mem(&g->waveList, N * 4) || !jx_mem(&g->same, N * 16)) return false; DWORD *t = (DWORD*)g->waveList.p, k = 0; for (q = 0; q < waves; q++) { g->waveAt[q] = k; for (y = max(0, (q - W + 2) / 2); y < H && 2 * y <= q; y++) if (q - 2 * y < W) t[k++] = y * W + q - 2 * y; } g->waveAt[waves] = k; if (k != (DWORD)N) return false; t = (DWORD*)g->same.p; for (x = 0; x < N * 4; x++) t[x] = x | x << 16; }
    { const int cols = W * 8 + 4, rows = g->rowsC; g->nAllC = (cols + 3) / 4 * (rows / 2); if (!jx_mem(&g->allC, g->nAllC * 8)) return false; DWORD* t = (DWORD*)g->allC.p; for (y = 0; y < rows; y += 2) for (x = 0; x < cols; x += 4) { *t++ = jx_tiled(x, y, g->pitchC, g->sb); *t++ = x | y << 16; } }
    if (g->inter) { if (!jx_mem(&g->allY, W * 4 * (g->rowsY / 2) * 8)) return false; DWORD* t = (DWORD*)g->allY.p; for (y = 0; y < g->rowsY; y += 2) for (x = 0; x < W * 16; x += 4) { *t++ = jx_tiled(x, y, PW, g->sb); *t++ = x | y << 16; } }
#ifdef JX_HAS_FAST
    if (!jx_fastPlaces(g)) return false;
#endif
    __sync(); return true;
}
H264Gpu* h264gpu_open(void* device, const H264Open* want, int* error)
{
    const int w = want->mb_w, h = want->mb_h, pictures = want->pictures, jobs = want->jobs, blocks = want->lists ? want->lists : min(jobs, 4);
    H264Gpu* g = (H264Gpu*)calloc(1, sizeof *g); int e = H264GPU_MEMORY, i; if (!g) { if (error) *error = e; return NULL; } InitializeCriticalSection(&g->lock); 
    if (!device || w < 2 || h < 2 || w * h > 8191 || w > 255 || h > 255 || pictures < 1 || pictures > JX_REFS || jobs < 1 || jobs > 32 || blocks < 1 || blocks > 32 || want->bit_depth_luma != want->bit_depth_chroma || (want->bit_depth_luma != 8 && want->bit_depth_luma != 10) || want->chroma_format_idc != 1 || (!want->frame_mbs_only && ((h & 1) || pictures > JX_PAIRED))) { if (error) *error = H264GPU_REFUSED; h264gpu_close(g); return NULL; }
    g->dev = (D3DDevice*)device; g->gpuLimit = 3000; g->w = w; const int N = w * h; g->pics = pictures; g->jobs = jobs; g->blocks = blocks; g->inter = !want->frame_mbs_only; g->depth = want->bit_depth_luma - 8; g->sb = g->depth ? 8 : 4; g->set = g->depth ? 1 : 0; const DWORD PW = (w * 16 + 31) & ~31, CW = (w * 8 + 31) & ~31; g->pitchC = (w * 8 + 4 + 31) & ~31;
    do {
        g->pic = (JxPic*)calloc(pictures, sizeof *g->pic); g->job = (H264Job*)calloc(jobs, sizeof *g->job); g->block = (JxBlock*)calloc(blocks, sizeof *g->block); if (!g->pic || !g->job || !g->block) break;
        g->geo[0].n = N; for (i = g->inter; i >= 0; i--) { if (want->stop && *want->stop) { e = H264GPU_STOPPED; break; } JxGeo* q = g->geo + i; q->h = h >> i; q->n = w * q->h; q->rowsY = q->h * 4 + 2 * JX_PAD; q->rowsC = q->h * 4 + 2 * JX_PAD + 2; q->elY = PW * ((q->rowsY + 31) & ~31); q->elC = g->pitchC * ((q->rowsC + 31) & ~31); jx_use(g, i); const bool ok = jx_places(g); *q = *(JxGeo*)g; if (!ok) break; } if (i >= 0) break; if (g->inter && !jx_pairsOpen(g)) break; // ends with the frame in use
        for (i = 0; i < pictures * 3; i++) { if (want->stop && *want->stop) { e = H264GPU_STOPPED; break; } if (i % 3 && !g->inter) continue; const JxGeo* q = g->geo + (i % 3 != 0); JxSurf* p = g->pic[i / 3].f + i % 3; if (!jx_mem(&p->y, q->elY * g->sb + 512) || !jx_mem(&p->c, q->elC * g->sb) || !jx_tex(&p->ty, p->y, w * 16, q->rowsY, 1, g->sb) || !jx_tex(&p->tc, p->c, w * 8 + 4, q->rowsC, 1, g->sb) || !jx_tex(&p->sy, p->y, w * 16, q->rowsY, 0, g->sb) || !jx_tex(&p->sc, p->c, w * 8 + 4, q->rowsC, 0, g->sb)) break; } if (i < pictures * 3) break;
        const DWORD units = 4 * N + 4096; if (!jx_mem(&g->r, g->elY * g->sb + 512) || !jx_mem(&g->rc, CW * ((h * 4 + 31) & ~31) * g->sb) || !jx_mem(&g->residual, (N * 96 + 16) * 8) || !jx_mem(&g->info, N * 32) || !jx_mem(&g->parY, (N + 1) * 64) || !jx_mem(&g->parC, (N + 1) * 64) || !jx_mem(&g->mv0, N * 64) || !jx_mem(&g->mv1, N * 64) || !jx_mem(&g->units, units * 16 * g->sb) || !jx_mem(&g->unitsC, N * 32 * g->sb) || !jx_mem(&g->edges, (units * 4 + N * 8 + 16) * g->sb) || !jx_mem(&g->packY, (N + 1) * 64 * g->sb) || !jx_mem(&g->packC, (N + 1) * 32 * g->sb)) break;
        if (!jx_tex(&g->tr, g->r, w * 16, g->rowsY, 1, g->sb) || !jx_tex(&g->trc, g->rc, w * 8, h * 4, 1, g->sb)) break; // larger than a field: the shaders never read below the last row they were given
#ifdef JX_HAS_FAST
        if (jx_shader_at[g->set][JX_SH_FAR0] == ~0u) g->waves = 1; else if (!jx_fastOpen(g)) break;
#else
        g->waves = 1;
#endif
        // cells: `reserve` = one picture of the worst kind, only for the oldest picture, and average ones for the others; the last cell stays zero
        g->reserve = (N * JX_CELLS_PER_MB) / (JX_CHUNK_CELLS - JX_CELLS_PER_MB) + 5; g->chunks = min(g->reserve + 1 + jobs * (N * 8 / JX_CHUNK_CELLS + 1), 511); /* 511: the shaders compute 8 * cell + place in floats, exact below 2^24; all positions stay below that */ const DWORD bytes = (DWORD)g->chunks * JX_CHUNK_CELLS * 32 + 4096; g->cells = (BYTE*)XPhysicalAlloc(bytes, MAXULONG_PTR, 65536, PAGE_READWRITE); g->chunkUsed = (LONG*)calloc(g->chunks, 4); if (!g->cells || !g->chunkUsed) break;
        memset(g->cells + bytes - 4096, 0, 4096); jx_flush(g->cells + bytes - 4096, 4096); jx_header(&g->vCells, g->cells, bytes); for (i = 0; i <= g->inter; i++) jx_init(g->build + i, w, h >> i, (jx32)g->chunks * JX_CHUNK_CELLS, NULL);
#define JX_PUT(field, type, bytes_, header) { if (pass) { j->field = (type*)(b + at); jx_header(header, b + at, (((bytes_) + 127) & ~127)); } at += ((bytes_) + 127) & ~127; }
        for (i = 0; i < jobs; i++) { if (want->stop && *want->stop) { e = H264GPU_STOPPED; break; } H264Job* j = g->job + i; D3DVertexBuffer vh; j->g = g; for (int pass = 0; pass < 2; pass++) { DWORD at = 0; BYTE* b = j->mem;
                JX_PUT(head, H264Head, sizeof(H264Head), &vh) JX_PUT(slices, H264Slice, JX_MAX_SLICES * sizeof(H264Slice), &j->vSlice) JX_PUT(mbs, H264Mb, N * 64, &j->vMb) JX_PUT(fines, H264Fine, N * 128, &j->vFine)
                if (!pass) { j->memSize = at; j->mem = (BYTE*)XPhysicalAlloc(at, MAXULONG_PTR, 65536, PAGE_READWRITE); if (!j->mem) break; } } if (!j->mem) break; if (g->inter && !(j->fields = (H264FieldWeights*)malloc(JX_MAX_SLICES * sizeof *j->fields))) break; } if (i < jobs) break;
        for (i = 0; i < blocks; i++) { if (want->stop && *want->stop) { e = H264GPU_STOPPED; break; } JxBlock* j = g->block + i; JxLists* o = &j->list; const int ids = g->inter ? JX_ID_KINDS * g->pics : JX_REFS; j->cpu = malloc(jx_attach(o, w, h, 4, ids, NULL) + 128); if (!j->cpu) break; jx_attach(o, w, h, 4, ids, (void*)(((size_t)j->cpu + 127) & ~127)); o->depth = g->depth; for (int pass = 0; pass < 2; pass++) { DWORD at = 0; BYTE* b = j->mem;
                JX_PUT(list.t4a, jx32, N * 128, &j->vT4a) JX_PUT(list.t4b, jx32, N * 192, &j->vT4b) JX_PUT(list.t8, jx32, N * 32, &j->vT8) JX_PUT(list.c4, jx32, N * 64, &j->vC4) JX_PUT(list.edge, jx32, N * 4, &j->vEdge) JX_PUT(list.unit, jx32, (4 * N + 4096) * 16, &j->vUnit) JX_PUT(list.cunit, jx32, N * 16, &j->vCunit)
                JX_PUT(list.placeY, jx32, N * 16, &j->vPlaceY) JX_PUT(list.placeC, jx32, N * 4, &j->vPlaceC) JX_PUT(list.item, jx16, N * 16, &j->vItem) JX_PUT(list.fineItem, jx32, N * 128, &j->vFineItem) JX_PUT(list.weightOf, jx16, N * 8, &j->vWeightOf) JX_PUT(list.order, jx16, (w + 1) * (h + 1) * 2 + 4, &j->vOrder) JX_PUT(list.weight, float, JX_WEIGHTS * 48, &j->vWeight) JX_PUT(scale, float, JX_SCALE_FLOATS * 4, &j->vScale)
                if (g->inter) { JX_PUT(list.mUnit, jx32, (46 * N + 6 * JX_MAX_LEVELS + 256) * 4, &j->vMUnit) JX_PUT(list.mBlock, jx32, N * 36, &j->vMBlock) JX_PUT(list.mWave, jx32, N * 24, &j->vMWave) }
                if (pass) jx_header(&j->vScale8, j->scale + JX_SCALE8, 128 * 32); else { j->memSize = at; j->mem = (BYTE*)XPhysicalAlloc(at, MAXULONG_PTR, 65536, PAGE_READWRITE); if (!j->mem) break; } } if (!j->mem) break; } if (i < blocks) break;
        for (i = 0; i < JX_SH_COUNT; i++) { if (want->stop && *want->stop) { e = H264GPU_STOPPED; break; } const unsigned at = jx_shader_at[g->set][i]; if (at == ~0u) continue; /* this set does not have it */ if (FAILED(g->dev->CreateVertexShader((const DWORD*)jx_shader_code + at, &g->sh[i])) || !g->sh[i]) break; } if (i < JX_SH_COUNT || FAILED(g->dev->CreatePixelShader(jx_nothing, &g->ps)) || !g->ps) break;
        { static const D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() }; if (FAILED(g->dev->CreateVertexShader(jx_show_v, &g->showV)) || FAILED(g->dev->CreatePixelShader(jx_show_p, &g->showP)) || FAILED(g->dev->CreateVertexDeclaration(el, &g->showD))) break; }
        e = H264GPU_OK;
    } while (0);
    if (error) *error = e; if (e) { g->dev = NULL; /* nothing was drawn: close must not touch the device, this may be another thread */ h264gpu_close(g); return NULL; } return g;
}
// all under the lock
static void jx_release(H264Job* j) { for (int i = 0; i < j->nChunks; i++) j->g->chunkUsed[j->chunks[i]] = 0; j->nChunks = 0; j->rowsDone = 0; j->ready = false; j->error = 0; j->msRows = 0; if (j->b) j->b->used = false; j->b = NULL; j->state = 0; }
static void jx_collect(H264Gpu* g)
{
    bool busy = false; for (int i = 0; i < g->jobs; i++) if (g->job[i].state == 2) { if (g->dev->IsFencePending(g->job[i].fence)) busy = true; else { jx_release(g->job + i); g->progress = jx_now(); } }
    if (busy && !g->hung && jx_now() - g->progress > g->gpuLimit) g->hung = 1; // nothing finished for so long: the GPU hangs. It may still read and write our memory
}
// why a wait must end: 0 = go on waiting. since = when this call began
static int jx_giveUp(H264Gpu* g, double since) { return g->hung ? H264GPU_HANG : g->stopped ? H264GPU_STOPPED : g->callLimit && jx_now() - since > g->callLimit ? H264GPU_BUSY : 0; }
static DWORD jx_age(const H264Job* j) { int a = 0; const H264Gpu* g = j->g; for (int i = 0; i < g->jobs; i++) if (g->job[i].state == 1) a = max(a, (int)(j->seq - g->job[i].seq)); return (DWORD)a; } // 0 = the oldest picture that is not submitted; a job that began earlier counts by its distance
H264Job* h264gpu_begin(H264Gpu* g, H264Write* out)
{
    for (const double since = jx_now();;) { H264Job* j = NULL; EnterCriticalSection(&g->lock); jx_collect(g); for (int i = 0; i < g->jobs && !j && !g->hung && !g->stopped; i++) if (!g->job[i].state) { j = g->job + i; j->state = 1; j->seq = g->seq++; } LeaveCriticalSection(&g->lock);
        if (j) { out->head = j->head; out->slices = j->slices; out->mbs = j->mbs; out->fines = j->fines; out->fields = j->fields; return j; } if (jx_giveUp(g, since)) return NULL; Sleep(1); }
}
// The oldest picture may take every chunk, the others leave `reserve` alone: so the oldest can always be finished, and with it the next
H264Cell* h264gpu_chunk(H264Job* j, h264_u32* first)
{
    H264Gpu* g = j->g; for (const double since = jx_now();;) { int at = -1, n = 0, busy = 0; EnterCriticalSection(&g->lock); if (j->nChunks >= ARRAYSIZE(j->chunks)) { LeaveCriticalSection(&g->lock); return NULL; } for (int pass = 0; pass < 2; pass++) { n = 0; at = -1; for (int i = 0; i < g->chunks; i++) if (!g->chunkUsed[i]) { if (at < 0) at = i; n++; } if (n > g->reserve) break; if (!pass) jx_collect(g); }
        const bool oldest = jx_age(j) == 0; if (at >= 0 && (n > g->reserve || oldest)) { g->chunkUsed[at] = 1; j->chunks[j->nChunks++] = (short)at; } else at = -1; for (int i = 0; i < g->jobs; i++) busy |= g->job[i].state == 2; LeaveCriticalSection(&g->lock);
        if (at >= 0) { *first = (h264_u32)at * JX_CHUNK_CELLS; return (H264Cell*)(g->cells + (size_t)at * JX_CHUNK_CELLS * 32); } if ((oldest && !busy) || jx_giveUp(g, since)) return NULL; Sleep(1); }
}
// Memory for the lists: only for the oldest `blocks` pictures, so a later one can never take the last block from an earlier one
static JxBlock* jx_block(H264Job* j)
{
    H264Gpu* g = j->g; for (const double since = jx_now();;) { JxBlock* b; EnterCriticalSection(&g->lock); if (!j->b && jx_age(j) < (DWORD)g->blocks) for (int pass = 0; pass < 2 && !j->b; pass++) { if (pass) jx_collect(g); if (g->hung) break; for (int i = 0; i < g->blocks; i++) if (!g->block[i].used) { j->b = g->block + i; j->b->used = true; break; } } b = j->b; const int kind = j->head->structure != 3 ? 1 : j->head->mbaff ? 2 : 0; if (b && b->field != kind) { b->field = kind; b->list.field = kind; jx_attach(&b->list, g->w, g->geo[kind == 1].h, 4, g->inter ? JX_ID_KINDS * g->pics : JX_REFS, (void*)(((size_t)b->cpu + 127) & ~127)); } LeaveCriticalSection(&g->lock); if (b) return b; if (jx_giveUp(g, since)) return NULL; Sleep(1); }
}
void h264gpu_cancel(H264Job* j) { EnterCriticalSection(&j->g->lock); jx_release(j); LeaveCriticalSection(&j->g->lock); }

#ifdef JX_TEST
static H264Job* jx_last;
#endif
static void jx_record(H264Gpu* g, H264Job* j)
{
    const int field = j->head->structure != 3, bottom = j->head->structure == 2, pairs = j->head->mbaff, waves = g->waves || pairs; jx_use(g, field); D3DDevice* dev = g->dev; const JxLists* o = &j->b->list; const int N = g->n, W = g->w, H = g->h; const DWORD elR = g->elY, elRc = ((W * 8 + 31) & ~31) * ((H * 4 + 31) & ~31), PN = (DWORD)N * 16; const int w4 = j->head->scaling ? JX_SH_T4W - JX_SH_T4 : 0; int i; JxPic* target = g->pic + j->head->target; JxSurf* f = target->f + (field ? 1 + bottom : 0); const DWORD unitsEl = (4 * N + 4096) * 4;
    dev->SetShaderGPRAllocation(0, 112, 16); dev->SetVertexDeclaration(NULL); dev->SetPixelShader(g->ps); for (i = 0; i < 2; i++) { dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
    jx_const(g, 5, N * 64.0, g->geo[0].n * 96.0, 0, 0);
    // residual, vectors
    bool coded = false; for (i = 0; i < 8; i++) for (int a = 0; a < o->parts; a++) coded |= o->part[a].count[i] != 0;
    static float tab[104][4], qpc[52][4]; static bool made; if (!made) { static const BYTE al[36] = { 4, 4, 5, 6, 7, 8, 9, 10, 12, 13, 15, 17, 20, 22, 25, 28, 32, 36, 40, 45, 50, 56, 63, 71, 80, 90, 101, 113, 127, 144, 162, 182, 203, 226, 255, 255 }, be[36] = { 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18 };
        static const BYTE tc[35][3] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 2 }, { 1, 1, 2 }, { 1, 1, 2 }, { 1, 1, 2 }, { 1, 2, 3 }, { 1, 2, 3 }, { 2, 2, 3 }, { 2, 2, 4 }, { 2, 3, 4 }, { 2, 3, 4 }, { 3, 3, 5 }, { 3, 4, 6 }, { 3, 4, 6 }, { 4, 5, 7 }, { 4, 5, 8 }, { 4, 6, 9 }, { 5, 7, 10 }, { 6, 8, 11 }, { 6, 8, 13 }, { 7, 10, 14 }, { 8, 11, 16 }, { 9, 12, 18 }, { 10, 13, 20 }, { 11, 15, 23 }, { 13, 17, 25 } };
        for (i = 0; i < 52; i++) { tab[i][0] = i < 16 ? 0.f : al[i - 16]; for (int k = 0; k < 3; k++) tab[i][1 + k] = 1.f + (i < 17 ? 0 : tc[i - 17][k]); tab[52 + i][0] = i < 16 ? 0.f : be[i - 16]; qpc[i][0] = (float)jx_chroma_qp(i); } made = true; }
    { jx_begin(g, &g->residual, &g->info, &g->mv0, &g->mv1); jx_target(g, 0, g->residual, N * 96, JX_SHORTS);
        if (coded) { jx_stream(g, 1, &g->vCells); jx_stream(g, 2, &j->b->vScale); jx_stream(g, 3, w4 ? &j->b->vScale : &j->b->vScale8); if (w4) dev->SetStreamSource(3, &j->b->vScale, JX_SCALE8W * 4, 4);
            static const int sh[8] = { JX_SH_T4, JX_SH_T4ONE, JX_SH_T4VAL, JX_SH_T4D, JX_SH_T8, JX_SH_T8DC, JX_SH_C4DC, JX_SH_C4 }; D3DVertexBuffer* const vb[8] = { &j->b->vT4a, &j->b->vT4a, &j->b->vT4b, &j->b->vT4b, &j->b->vT8, &j->b->vT8, &j->b->vC4, &j->b->vC4 };
            for (int k = 0; k < 8; k++) { jx_stream(g, 0, vb[k]); for (int a = 0; a < o->parts; a++) jx_draw(g, sh[k] + (k == 0 || k == 3 || k == 4 || k == 7 ? w4 : 0), o->part[a].first[k], o->part[a].count[k]); } }
        jx_stream(g, 0, &j->vMb); jx_stream(g, 1, &j->vFine); jx_stream(g, 2, &j->vSlice); jx_target(g, 0, g->mv0, N * 8, JX_SHORTS); jx_target(g, 1, g->mv1, N * 8, JX_SHORTS); jx_target(g, 3, g->info, N * 8, JX_BYTES); jx_const(g, 4, W, 1. / W, field, 0); dev->SetVertexShaderConstantF(8, qpc[0], 52);
        jx_draw(g, (!o->inter ? JX_SH_EXPAND00 : (j->head->fines ? JX_SH_EXPAND11 : JX_SH_EXPAND01) + o->lists - 1) + (pairs ? JX_SH_EXPANDM00 - JX_SH_EXPAND00 : 0), 0, N);
        jx_end(g);
    }
    if (pairs) { jx_pairsPredict(g, j); jx_pairsRest(g, j, f, tab[0], qpc[0]); g->filtered[1]++; } else {
    // prediction
    if (o->inter) jx_const(g, 5, N * 64.0, g->geo[0].n * 96.0, W * 16 + 20, H * 4 + JX_PAD + 1);
    for (int pass = 0; pass < 2; pass++) { if (!o->lumaDraws[pass]) continue; jx_begin(g, &g->r, &g->rc); jx_const(g, 1, 0, 0, 0, 0); jx_stream(g, 1, &g->residual.vb); jx_stream(g, 2, &j->b->vWeight); jx_stream(g, 4, &j->vMb); jx_stream(g, 5, &j->vFine); jx_stream(g, 6, &j->b->vWeightOf);
        for (int chroma = 0; chroma < 2; chroma++) { int pic = -1, fine = 0; const JxDraw* d = chroma ? o->chroma[pass] : o->luma[pass]; jx_stream(g, 0, &j->b->vItem); jx_stream(g, 3, chroma ? &g->placesC.vb : &g->places.vb); jx_sampler(g, 1, chroma ? &g->trc : &g->tr);
            if (chroma) jx_pair(g, 0, g->rc, elRc); else { jx_row(g, 0, g->r, elR); jx_pair(g, 6, g->r, elR); }
            for (i = chroma ? o->chromaDraws[pass] : o->lumaDraws[pass]; i--; d++) { const int f2 = d->shader >= (chroma ? JX_SH_CHROMA + 8u : 512u); if (f2 != fine) { fine = f2; jx_stream(g, 0, &j->b->vFineItem); if (chroma) jx_row(g, 0, g->rc, elRc); } /* small vectors come last */
                if ((int)d->pic != pic) { pic = d->pic; JxSurf* r = field ? g->pic[pic >> 1].f + 1 + (pic & 1) : g->pic[pic].f; jx_sampler(g, 0, chroma ? &r->tc : &r->ty); if (field && chroma) jx_const(g, 5, N * 64.0, ((pic & 1) - bottom) * -2, W * 16 + 20, H * 4 + JX_PAD + 1); /* chroma of the other parity lies a quarter line off (8.4.1.4) */ } jx_draw(g, field && chroma ? d->shader - JX_SH_CHROMA + JX_SH_FIELDC0000 : d->shader, d->first, d->count); } }
        if (pass) jx_endOwn(g); else jx_end(g); }
    // intra
    if (o->intra) { jx_const(g, 5, N * 64.0, g->geo[0].n * 96.0, o->nCunit, 0);
        jx_packed(g, 0, g->units, unitsEl * 4); jx_packed(g, 1, g->edges, unitsEl + N * 8 + 16); jx_packed(g, 3, g->unitsC, N * 32); jx_const(g, 2, 0, unitsEl + N * 8.0, unitsEl, o->nUnit); jx_stream(g, 1, &g->edges.vb); jx_stream(g, 2, &g->residual.vb); jx_stream(g, 4, &g->vCells);
        if (o->nEdge) { jx_begin(g, &g->edges); jx_stream(g, 0, &j->b->vEdge); jx_stream(g, 3, &g->places.vb); jx_sampler(g, 0, &g->tr); jx_draw(g, JX_SH_EDGESY, 0, o->nEdge * 4); jx_stream(g, 3, &g->placesC.vb); jx_sampler(g, 0, &g->trc); jx_draw(g, JX_SH_EDGESC, 0, o->nEdge); jx_end(g); }
        for (i = 0; i < o->levels; i++) { const JxLevel* v = o->level + i; jx_begin(g, &g->edges); if (v->luma[0][1] | v->luma[1][1] | v->luma[2][1] | v->luma[3][1]) { jx_stream(g, 0, &j->b->vUnit); for (int k = 0; k < 4; k++) jx_draw(g, JX_SH_I4 + k, v->luma[k][0], v->luma[k][1]); } if (v->chroma[0][1] | v->chroma[1][1]) { jx_stream(g, 0, &j->b->vCunit); for (int k = 0; k < 2; k++) jx_draw(g, JX_SH_IC + k, v->chroma[k][0], v->chroma[k][1]); } jx_end(g); }
        jx_begin(g, &g->units, &g->unitsC); jx_end(g); jx_begin(g, &g->r, &g->rc); jx_pair(g, 0, g->r, elR); jx_stream(g, 0, &j->b->vPlaceY); jx_stream(g, 1, &g->units.vb); jx_stream(g, 3, &g->places.vb); jx_draw(g, JX_SH_PLACE8, 0, o->nPlaceY); jx_pair(g, 0, g->rc, elRc); jx_stream(g, 0, &j->b->vPlaceC); jx_stream(g, 1, &g->unitsC.vb); jx_stream(g, 3, &g->placesC.vb); jx_draw(g, JX_SH_PLACE4, 0, o->nCunit * 4); jx_end(g);
    }
    // strengths and parameters
    {
      jx_begin(g, &g->parY, &g->parC); jx_stream(g, 0, &g->info.vb); jx_stream(g, 1, &g->mv0.vb); jx_stream(g, 2, &g->mv1.vb); jx_const(g, 2, 4, field ? 2 : 4, 4, field ? 2 : 4); jx_const(g, 3, W, 0, 0, 0); dev->SetVertexShaderConstantF(8, tab[0], 104); jx_target(g, 0, g->parY, PN, JX_BYTES); jx_target(g, 1, g->parC, PN, JX_BYTES); const int sh = o->lists == 2 ? JX_SH_PARAMS21 : JX_SH_PARAMS11; jx_draw(g, sh, 0, N); jx_draw(g, sh + 1, 0, N); jx_end(g); }
    // loop filter
#ifdef JX_HAS_FAST
    if (!g->waves) { jx_fast(g, j, f); g->filtered[0]++; } else
#endif
    { jx_waves(g, f); g->filtered[1]++; } }
    // border
    jx_begin(g, &f->y, &f->c); jx_stream(g, 0, &g->border.vb); jx_sampler(g, 0, &f->ty); jx_const(g, 2, 0, W * 16 - 1, JX_PAD, JX_PAD + H * 4 - 1); jx_pair(g, 6, f->y, g->elY); jx_draw(g, JX_SH_BORDER1, 0, g->nBorder);
    if (!waves) { jx_stream(g, 0, &g->borderC.vb); jx_sampler(g, 0, &f->tc); jx_const(g, 2, 2, W * 8 + 1, JX_PAD + 1, JX_PAD + H * 4); jx_pair(g, 6, f->c, g->elC); jx_draw(g, JX_SH_BORDER0, 0, g->nBorderC); } if (g->inter) jx_endOwn(g); else jx_end(g, 0);
    if (g->inter) { // the same picture in the other shape: a field goes into the frame (whose other lines may still be old: the second field completes it), a frame into both fields
        jx_use(g, !field); for (int k = 0; k < (field ? 1 : 2); k++) { JxSurf *to = target->f + (field ? 0 : 1 + k), *a = target->f + (field ? 1 : 0), *b = target->f + (field ? 2 : 0); const DWORD nY = (DWORD)(W * 4 * (g->rowsY / 2));
            jx_begin(g, &to->y, &to->c); jx_pair(g, 0, to->y, g->elY); jx_pair(g, 1, to->c, g->elC); jx_const(g, 2, W * 16, W * 8, g->h * 4, k); jx_sampler(g, 0, &a->ty); jx_sampler(g, 1, &b->ty); jx_stream(g, 0, &g->allY.vb); jx_draw(g, field ? JX_SH_WEAVEY : JX_SH_SPLITY, 0, nY);
            jx_sampler(g, 0, &a->tc); jx_sampler(g, 1, &b->tc); jx_stream(g, 0, &g->allC.vb); jx_draw(g, field ? JX_SH_WEAVEC : JX_SH_SPLITC, 0, g->nAllC); jx_end(g, 0); } }
    jx_use(g, 0);
    for (i = 0; i < 8; i++) jx_stream(g, i, NULL); jx_sampler(g, 0, NULL); jx_sampler(g, 1, NULL); dev->SetShaderGPRAllocation(0, 0, 0);
}
int h264gpu_parts(const H264Gpu* g) { return min(4, g->geo[g->inter].h); }
void h264gpu_part_rows(const H264Gpu* g, int part, int* y0, int* y1) { const int h = g->geo[0].h, n = h264gpu_parts(g); *y0 = h * part / n; *y1 = h * (part + 1) / n; }
void h264gpu_job_rows(const H264Job* j, int part, int* y0, int* y1) { const int h = j->g->geo[j->head->structure != 3].h, n = h264gpu_parts(j->g), u = j->head->mbaff ? 2 : 1; *y0 = h / u * part / n * u; *y1 = h / u * (part + 1) / n * u; }
static int jx_error(int r) { return r == 0 ? H264GPU_OK : r == 3 ? H264GPU_RECORDS : H264GPU_REFUSED; }
int h264gpu_rows(H264Job* j, int part)
{
    H264Gpu* g = j->g; JxBlock* const mem = jx_block(j); if (!mem) return g->hung ? H264GPU_HANG : g->stopped ? H264GPU_STOPPED : H264GPU_BUSY; JxLists* o = &mem->list; JxPart* t = o->part + part; if ((j->head->structure != 3 || j->head->mbaff) && !g->inter) return j->error = H264GPU_REFUSED; o->fieldWeights = j->fields; const double t0 = jx_now(); jx_rows(g->build + (j->head->structure != 3), j->head, j->slices, j->mbs, j->fines, o, part); if (t->error) j->error = jx_error(t->error);
    else { static const int size[8] = { 8, 8, 8, 12, 8, 8, 8, 16 }; BYTE* const at[8] = { (BYTE*)o->t4a, (BYTE*)o->t4a, (BYTE*)o->t4b, (BYTE*)o->t4b, (BYTE*)o->t8, (BYTE*)o->t8, (BYTE*)o->c4, (BYTE*)o->c4 }; for (int k = 0; k < 8; k++) jx_flush(at[k] + t->first[k] * size[k], t->count[k] * size[k]); jx_flush(j->mbs + g->w * t->y0, g->w * (t->y1 - t->y0) * 64); }
    const double ms = jx_now() - t0; EnterCriticalSection(&g->lock); j->msRows += ms; j->rowsDone |= 1 << part; LeaveCriticalSection(&g->lock); return j->error;
}
int h264gpu_prepare(H264Job* j)
{
    H264Gpu* g = j->g; const H264Head* p = j->head; const int field = p->structure != 3; if (p->structure < 1 || p->structure > 3 || ((field || p->mbaff) && !g->inter) || (field && p->mbaff)) return j->error = H264GPU_REFUSED; JxBlock* const mem = jx_block(j); if (!mem) return g->hung ? H264GPU_HANG : g->stopped ? H264GPU_STOPPED : H264GPU_BUSY; JxLists* o = &mem->list; const JxGeo* q = g->geo + field; if (j->ready) return j->error; j->ready = true; j->msMerge = 0; if (p->target >= g->pics || !p->slices || p->slices > JX_MAX_SLICES || p->fines > (DWORD)q->n) return j->error = H264GPU_RECORDS;
    for (int i = 0; i < p->slices; i++) for (int l = 0; l < 2; l++) { if (j->slices[i].refs[l] > JX_MAX_REFS) return j->error = H264GPU_RECORDS; for (int k = 0; k < j->slices[i].refs[l]; k++) if (j->slices[i].ref[l][k] >= g->pics << field) return j->error = H264GPU_RECORDS; }
    for (int i = 0; i < o->parts; i++) if (!(j->rowsDone >> i & 1)) h264gpu_rows(j, i); if (j->error) return j->error; const double t0 = jx_now(); const int N = q->n;
    const int r = jx_merge(g->build + field, p, j->mbs, o); if (r) return j->error = jx_error(r); for (int i = 0; i < o->parts; i++) jx_finish(o, i);
    BYTE key[sizeof j->b->scaleKey]; memset(key, 0, sizeof key); if (p->scaling) { key[0] = 1; memcpy(key + 1, p->scale4, 96); memcpy(key + 97, p->scale8, 128); } if (!j->b->scaleMade || memcmp(key, j->b->scaleKey, sizeof key)) { jx_scale(p, j->b->scale, 52 + 6 * g->depth); memcpy(j->b->scaleKey, key, sizeof key); j->b->scaleMade = true; jx_flush(j->b->scale, JX_SCALE_FLOATS * 4); }
    jx_flush(j->fines, p->fines * 128); jx_flush(j->slices, p->slices * sizeof(H264Slice)); if (p->mbaff) { if (o->intra) { jx_flush(o->mUnit, o->nUnit * 32); jx_flush(o->mUnit + 32 * N, o->nCunit * 32); } jx_flush(o->mBlock, N * 36); jx_flush(o->mWave, N * 24); }
    else if (o->intra) { jx_flush(o->edge, o->nEdge * 4); jx_flush(o->unit, o->nUnit * 16); jx_flush(o->cunit, o->nCunit * 16); jx_flush(o->placeY, o->nPlaceY * 4); jx_flush(o->placeC, o->nCunit * 4); }
    jx_flush(o->item, o->nItem * 2); jx_flush(o->fineItem, o->nFine * 4); if (!g->waves && !p->mbaff) jx_flush(o->order, (g->w + 1) * (q->h + 1) * 2); { bool any = false; for (int i = 0; i < o->parts; i++) { const JxPart* t = o->part + i; const jx32 from = t->maxWeight - JX_WEIGHTS / o->parts; if (t->nWeight > from) { any = true; jx_flush(o->weight + from * 12, (t->nWeight - from) * 48); } } if (any) jx_flush(o->weightOf, N * 8); }
    for (int i = 0; i < j->nChunks; i++) jx_flush(g->cells + (size_t)j->chunks[i] * JX_CHUNK_CELLS * 32, JX_CHUNK_CELLS * 32); __sync(); j->msMerge = jx_now() - t0; return H264GPU_OK;
}
int h264gpu_submit(H264Job* j)
{
    H264Gpu* g = j->g; EnterCriticalSection(&g->lock); jx_collect(g); LeaveCriticalSection(&g->lock); if (g->hung) return H264GPU_HANG; /* Direct3D itself would wait for ever once its command memory is full */
    const int e = h264gpu_prepare(j); if (e == H264GPU_BUSY || e == H264GPU_HANG || e == H264GPU_STOPPED) return e; if (e) { h264gpu_cancel(j); return e; } const JxLists* o = &j->b->list; const double t = jx_now(); g->cost.draws = 0; __sync();
    g->dev->InvalidateGpuCache(j->mem, j->memSize, 0); g->dev->InvalidateGpuCache(j->b->mem, j->b->memSize, 0); g->dev->InvalidateGpuCache(g->cells, (DWORD)g->chunks * JX_CHUNK_CELLS * 32, 0); jx_record(g, j); const DWORD fence = g->dev->InsertFence(); JxPic* f = g->pic + j->head->target; f->fence = fence;
#ifdef JX_TEST
    jx_last = j;
#endif
    f->used = true;
    g->cost.waves = g->waves || j->head->mbaff; g->cost.pictures_fast = g->filtered[0]; g->cost.pictures_waves = g->filtered[1]; g->cost.rows = j->msRows; g->cost.merge = j->msMerge; g->cost.intra = o->intra; g->cost.inter = o->inter; g->cost.levels = o->levels; EnterCriticalSection(&g->lock); { bool idle = true; for (int i = 0; i < g->jobs; i++) idle &= g->job[i].state != 2; if (idle) g->progress = jx_now(); } j->fence = fence; j->state = 2; LeaveCriticalSection(&g->lock); g->cost.record = jx_now() - t; return H264GPU_OK;
}
void h264gpu_draw(H264Gpu* g, int n, float sx, float sy, float sw, float sh, float x, float y, float w, float h, int matrix, int full)
{
    if (n < 0 || n >= g->pics) return; D3DDevice* d = g->dev; D3DVIEWPORT9 vp; d->GetViewport(&vp); const float kr = matrix ? .2126f : .299f, kb = matrix ? .0722f : .114f, kg = 1 - kr - kb, a = full ? 1.f : 255 / 219.f, b = full ? 1.f : 255 / 224.f, o = full ? 0.f : 16 / 255.f, m = 128 / 255.f, r = 2 * (1 - kr) * b, bl = 2 * (1 - kb) * b;
    const float c[5][4] = { { 1.f / (g->w * 16), 1.f / g->geo[0].rowsY, 1.f / (g->w * 8 + 4), 1.f / g->geo[0].rowsC }, { sx, sx + sw - 1, sy, sy + sh - 1 }, { a, 0, r, -a * o - r * m }, { a, -bl * kb / kg, -r * kr / kg, -a * o + (bl * kb / kg + r * kr / kg) * m }, { a, bl, 0, -a * o - bl * m } };
    // Cut to the screen first: with a corner outside it (fill mode) the GPU interpolates the place too inexactly, up to 1/100 of a sample and along the diagonal more than 1/32 (measured); with all corners inside at most 1/1000
    const float x0 = max(x, 0.f), y0 = max(y, 0.f), x1 = min(x + w, (float)vp.Width), y1 = min(y + h, (float)vp.Height); if (x1 <= x0 || y1 <= y0) return;
    const float l = (x0 - .5f) / vp.Width * 2 - 1, t = 1 - (y0 - .5f) / vp.Height * 2, rr = (x1 - .5f) / vp.Width * 2 - 1, bo = 1 - (y1 - .5f) / vp.Height * 2, u0 = sx + (x0 - x) * sw / w, u1 = sx + (x1 - x) * sw / w, v0 = sy + (y0 - y) * sh / h, v1 = sy + (y1 - y) * sh / h, v[4][4] = { { l, t, u0, v0 }, { rr, t, u1, v0 }, { l, bo, u0, v1 }, { rr, bo, u1, v1 } };
    d->SetVertexDeclaration(g->showD); d->SetVertexShader(g->showV); d->SetPixelShader(g->showP);
#ifdef JX_TEST
    if (matrix > 1) { D3DPixelShader* q = NULL; d->CreatePixelShader(matrix == 2 ? jx_show_where : jx_show_raw, &q); d->SetPixelShader(q); }
#endif
    d->SetPixelShaderConstantF(0, c[0], 5); d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); d->SetRenderState(D3DRS_ZENABLE, FALSE); d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    for (int i = 0; i < 2; i++) { d->SetTexture(i, i ? &g->pic[n].f->sc : &g->pic[n].f->sy); d->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); d->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); d->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); d->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
    d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, 16); d->SetTexture(0, NULL); d->SetTexture(1, NULL);
}
#ifdef JX_TEST
// edge records of the inter macroblocks against the unfiltered picture: how many differ (luma, chroma). The last submitted picture must be finished
extern "C" void jx_test_edges(H264Gpu* g, int* out)
{
    const JxLists* o = &jx_last->b->list; const DWORD* e = (const DWORD*)g->edges.p; const DWORD base = (4 * g->n + 4096) * 4; out[0] = out[1] = 0; out[2] = -1; for (DWORD k = 0; k < o->nEdge; k++) { const int m = o->edge[k], X = m % g->w * 8, Y = m / g->w * 4; const DWORD* r = e + base + (o->nCunit + k) * 8; int bad = 0; DWORD t[8][4]; for (int c = 0; c < 8; c++) for (int y = 0; y < 4; y++) t[c][y] = *(const DWORD*)(g->rc.p + jx_tiled(X + c, Y + y, (g->w * 8 + 31) & ~31) * 4);
        for (int c = 0; c < 8; c++) { bad += (r[c / 4 * 2] >> 8 * (c & 3) & 255) != (t[c][3] >> 16 & 255); bad += (r[c / 4 * 2 + 1] >> 8 * (c & 3) & 255) != (t[c][3] & 255); } for (int y = 0; y < 8; y++) { bad += (r[4 + y / 4 * 2] >> 8 * (y & 3) & 255) != (t[7][y / 2] >> (y & 1 ? 16 : 24) & 255); bad += (r[5 + y / 4 * 2] >> 8 * (y & 3) & 255) != (t[7][y / 2] >> (y & 1 ? 0 : 8) & 255); }
        if (bad) { out[1]++; out[2] = m; out[3] = bad; } }
}
#endif
int h264gpu_finished(H264Gpu* g, int n) { return n >= 0 && n < g->pics && g->pic[n].used && !g->dev->IsFencePending(g->pic[n].fence); }
int h264gpu_wait(H264Gpu* g, int n, int ms) { if (n < 0 || n >= g->pics || !g->pic[n].used) return H264GPU_REFUSED; const double t = jx_now(); while (g->dev->IsFencePending(g->pic[n].fence)) { if (jx_now() - t > ms) return H264GPU_HANG; for (int i = 0; i < 20; i++) YieldProcessor(); } return H264GPU_OK; }
void* h264gpu_texture(H264Gpu* g, int n, int plane) { return n < 0 || n >= g->pics ? NULL : plane ? &g->pic[n].f->sc : &g->pic[n].f->sy; }
void* h264gpu_pixels(H264Gpu* g, int n, int plane, h264_u32* bytes) { if (n < 0 || n >= g->pics) return NULL; *bytes = (plane ? g->geo[0].elC : g->geo[0].elY) * g->sb; /* not g->elY: while another thread submits a field, that is the size of a field */ return plane ? g->pic[n].f->c.p : g->pic[n].f->y.p; }
int h264gpu_filter(H264Gpu* g, int waves)
{
#ifdef JX_HAS_FAST
    g->waves = waves != 0 || jx_shader_at[g->set][JX_SH_FAR0] == ~0u;
#else
    (void)waves;
#endif
    return g->waves;
}
int h264gpu_state(H264Gpu* g) { EnterCriticalSection(&g->lock); jx_collect(g); LeaveCriticalSection(&g->lock); return g->hung ? H264GPU_HANG : g->stopped ? H264GPU_STOPPED : H264GPU_OK; }
void h264gpu_stop(H264Gpu* g) { g->stopped = 1; }
void h264gpu_limits(H264Gpu* g, int gpu, int call) { if (gpu > 0) g->gpuLimit = gpu; g->callLimit = call; }
void h264gpu_cost(const H264Gpu* g, H264GpuCost* out) { *out = g->cost; }
int h264gpu_read(H264Gpu* g, int n, unsigned char* y, int sy, unsigned char* cb, unsigned char* cr, int sc)
{
    if (g->depth) return H264GPU_REFUSED; if (h264gpu_wait(g, n, 2000)) return H264GPU_HANG; const JxSurf* f = g->pic[n].f; const int PW = (g->w * 16 + 31) & ~31, h4 = g->geo[0].h * 4; const BYTE *a = f->y.p, *c = f->c.p; int r, x;
    for (r = 0; r < h4; r++) for (x = 0; x < g->w * 16; x++) { const DWORD v = *(const DWORD*)(a + jx_tiled(x, r + JX_PAD, PW) * 4); BYTE* d = y + r * 4 * sy + x; d[0] = (BYTE)(v >> 24); d[sy] = (BYTE)(v >> 16); d[2 * sy] = (BYTE)(v >> 8); d[3 * sy] = (BYTE)v; }
    for (r = 0; r < h4; r++) for (x = 0; x < g->w * 8; x++) { const DWORD v = *(const DWORD*)(c + jx_tiled(x + 2, r + JX_PAD + 1, g->pitchC) * 4); BYTE *d = cb + r * 2 * sc + x, *e = cr + r * 2 * sc + x; d[0] = (BYTE)(v >> 24); d[sc] = (BYTE)(v >> 16); e[0] = (BYTE)(v >> 8); e[sc] = (BYTE)v; } return H264GPU_OK;
}
