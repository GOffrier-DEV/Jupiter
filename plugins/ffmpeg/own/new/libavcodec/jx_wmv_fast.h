/* Our routines (vmx.cpp) for the console's build. jx_wmv_sw: 1 pictures in large pages, 2 VC-1 transforms, 4 prediction, 8 overlap, 16 loop filter, 32 blocks into the picture, 64 coefficient reader jx_wmv_ac.h, 128 WMV1 and WMV2 transform, 256 blocks cleared with dcbz, 512 jx_wmv_pipe.c, 1024 measure the GPU lists, 2048 print them, 4096 filter by whole rows, 8192 references and coefficients fetched ahead, 16384 vc1_lf.h for progressive pictures and fields, 32768 vc1_mb.h: macroblocks through tiles */
#ifndef JX_WMV_FAST_H
#define JX_WMV_FAST_H
#include <stddef.h>
#include <stdint.h>
extern int jx_wmv_sw;
#if HAVE_BIGENDIAN || defined JX_WMV_EMU
#define JX_WMV_VMX 1                                                            /* our VMX routines are there: the console, or the PC with imitated instructions (lib.sh emu) */
typedef void (*jx_wmv_add)(uint8_t *, ptrdiff_t, int16_t *);
extern const jx_wmv_add jxv_wmv_add[8];                                             /* 8x8 8x4 4x8 4x4, then the same with only DC */
void jxv_wmv_t88(int16_t *b); void jxv_wmv_ovv(int16_t *t, int16_t *b); void jxv_wmv_ovh(int16_t *l, int16_t *r, ptrdiff_t ls, ptrdiff_t rs, int flags);
extern void (*const jxv_wmv_lf[6])(uint8_t *, ptrdiff_t, int);                  /* v4 v8 v16 h4 h8 h16 */
void jxv_wmv_mspel(void *put, void *avg); void jxv_wmv_chroma(void *put, void *avg, int less); void jxv_wmv_hpel(void *put, void *less, void *avg, void *avg_less); void jxv_wmv_wmv2_mspel(void *tab);
void jxv_wmv_puts(const int16_t *b, uint8_t *d, ptrdiff_t s); void jxv_wmv_putu(const int16_t *b, uint8_t *d, ptrdiff_t s); void jxv_wmv_adds(const int16_t *b, uint8_t *d, ptrdiff_t s);
void jxv_wmv_w2put(uint8_t *d, ptrdiff_t s, int16_t *b); void jxv_wmv_w2add(uint8_t *d, ptrdiff_t s, int16_t *b); void jxv_wmv_simple_put(uint8_t *d, ptrdiff_t s, int16_t *b); void jxv_wmv_simple_add(uint8_t *d, ptrdiff_t s, int16_t *b);
typedef struct JxWmvSrc { const uint8_t *s, *s2; int st; uint8_t at, frac, flags, spare; } JxWmvSrc;             /* = Vc1Src and Vc1Job of vc1_mb.h */
typedef struct JxWmvTile { const JxWmvSrc *src; int nsrc, coded, intra; unsigned type, part, dc; int16_t (*blk)[64]; int bilinear, rnd, put, offset, fieldtx; uint8_t *y, *cb, *cr; int ys, cs, x, last; } JxWmvTile;
void jxv_wmv_mb(void *tiles, const JxWmvTile *a); void jxv_wmv_flush(void *tiles); struct JxWmvMb; void jxv_wmv_lf_row(uint8_t *y, uint8_t *cb, uint8_t *cr, ptrdiff_t ys, ptrdiff_t cs, int w, const struct JxWmvMb *m, int pq, int mode, int first, int last); void jxv_wmv_side(uint8_t *y, uint8_t *cb, uint8_t *cr, ptrdiff_t ys, ptrdiff_t cs, const struct JxWmvMb *m, int w, int pq, int mode); void jxv_wmv_up(uint8_t *y, uint8_t *cb, uint8_t *cr, ptrdiff_t ys, ptrdiff_t cs, const struct JxWmvMb *m, int w, int pq, int mode, int first, int last); void jxv_wmv_scale(int16_t *b, int scale, int add); void jxv_wmv_clear1(int16_t *b); void jxv_wmv_gpu_blocks(const void *from, const uint16_t *at, int16_t *to, int n, int whole); void jxv_wmv_write_back(const void *p, int bytes); void jxv_wmv_clear6(int16_t *b);
#define JX_WMV_ON(n) (jx_wmv_sw & (n))
#else
#define JX_WMV_ON(n) (jx_wmv_sw & (n) & 64)                                         /* the PC: only what is plain C */
#endif
#endif
