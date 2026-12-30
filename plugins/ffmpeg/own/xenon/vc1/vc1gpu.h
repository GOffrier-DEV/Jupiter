/* The GPU half of our VC-1 / WMV9 decoder: everything after the bitstream for progressive and field pictures. C and C++.
   Input: records.h, as jx_pipe.c writes it. Same pattern as h264/h264gpu.h (threads, slots, draw, read), so that one player can use both.

   THREADS  vc1gpu_init, _exit, _submit, _draw, _texture     the thread that owns the Direct3D device
            everything else                                  any thread; different jobs, and different parts of one job, at the same time
   ONE PICTURE (job number: the caller's, 0 .. jobs - 1)
     blocks(job)                    where the parser puts the coefficient blocks (128 bytes each)
     count(job, part)               as soon as the part's macroblock rows are parsed; any order, any thread
     merge(job)                     once, after all counts
     fill(job, part)                after merge, when the WHOLE picture is parsed; any order, any thread
     submit(job)                    in DECODING ORDER, after all fills. Records only, the GPU works later
     busy(job)                      while true the GPU still reads the job's memory
   SLOTS    take() finds a free one, give() frees it: when no later picture refers to it, it has been shown, and no draw from it is on its way.
            Later pictures may use the slot at once, the GPU works in order. */
#ifndef VC1GPU_H
#define VC1GPU_H
#include "records.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Vc1Gpu Vc1Gpu;
typedef struct Vc1Open { int mb_w, mb_h, edge_w, edge_h, pictures, jobs; } Vc1Open;     /* edge: from where samples repeat: coded size (Advanced), whole macroblocks (WMV3) */
typedef struct Vc1Pic { const JxMb *mb; const JxPred *pred; unsigned npred, nblk; const JxSeg *seg; int nseg, mb_h, slot[3] /* last, next, this one; -1 none */; } Vc1Pic;
typedef struct Vc1Cost { double submit; int draws, stops, pictures /* submitted since the start */; } Vc1Cost;
int      vc1gpu_init(void *device);                                         /* 0 = good: all shaders are there */
void     vc1gpu_exit(void);
Vc1Gpu  *vc1gpu_open(const Vc1Open *);                                      /* NULL: size not possible or no memory: vc1gpu_why() has the reason */
const char *vc1gpu_why(void);                                              /* of the last vc1gpu_open that failed: which piece, how many bytes, what kind of memory, how much is free */
void     vc1gpu_close(Vc1Gpu *);                                            /* waits for the GPU, also for the last vc1gpu_draw. After 3 s it gives up (the GPU hangs) and leaves the memory taken */
void    *vc1gpu_blocks(Vc1Gpu *, int job);
int      vc1gpu_parts(const Vc1Pic *); void vc1gpu_rows(const Vc1Pic *, int part, int *from, int *to);     /* rows of mb[], a part never crosses a field */
int      vc1gpu_can(const Vc1Pic *);                                        /* from the headers alone: 0 = this kind of picture is the CPU's */
void     vc1gpu_count(Vc1Gpu *, int job, const Vc1Pic *, int part);
void     vc1gpu_merge(Vc1Gpu *, int job, const Vc1Pic *);
void     vc1gpu_fill(Vc1Gpu *, int job, const Vc1Pic *, int part);
int      vc1gpu_fits(Vc1Gpu *, int job, const Vc1Pic *);                    /* in decoding order, before submit: 0 = a reference has the other form (fields / frame) */
int      vc1gpu_submit(Vc1Gpu *, int job, const Vc1Pic *);
int      vc1gpu_busy(Vc1Gpu *, int job);
int      vc1gpu_take(Vc1Gpu *); void vc1gpu_give(Vc1Gpu *, int slot);       /* take: -1 = none free */
int      vc1gpu_finished(Vc1Gpu *, int slot);                               /* 1 = submitted and all samples are there */
int      vc1gpu_wait(Vc1Gpu *, int slot, int milliseconds);                 /* 0 = good */
int      vc1gpu_read(Vc1Gpu *, int slot, unsigned char *y, int step_y, unsigned char *cb, unsigned char *cr, int step_c);     /* waits, then whole macroblocks */
/* Source rectangle in luma samples, target rectangle in pixels of the viewport; matrix 1 = BT.709, 0 = BT.601; full = full range. No waiting needed */
void     vc1gpu_draw(Vc1Gpu *, int slot, float sx, float sy, float sw, float sh, float x, float y, float w, float h, int matrix, int full);
/* For shaders of your own (shaders/show.hlsl is the pattern): IDirect3DTexture9 *, values 0..1. plane 0 luma, 1 chroma: of the whole picture, or of the upper field if vc1gpu_fields() == 1; 2 luma, 3 chroma: lower field (whole picture: the same as 0, 1) */
void    *vc1gpu_texture(Vc1Gpu *, int slot, int plane); int vc1gpu_fields(Vc1Gpu *, int slot);
void     vc1gpu_used(Vc1Gpu *);                                             /* after the last draw of your own that reads such textures: vc1gpu_close waits for it before the memory goes */
void     vc1gpu_cost(Vc1Cost *);                                            /* of the last submit */
double   vc1gpu_time(void);                                                 /* GPU ms of the pictures finished since the last call, when vc1gpu_clock is set (then every submit waits: only for measuring) */
extern int vc1gpu_refuse;                                                   /* test: n = the n-th submit from now on is refused */
extern int vc1gpu_clock; unsigned vc1gpu_memory(const Vc1Gpu *);
#ifdef __cplusplus
}
#endif
#endif
