/* The GPU half of our H.264 decoder: interface, version 1 (stable from 2026-12-29; more calls may come). C and C++. The CPU half fills the
   records of records.h.

   THREADS                                                                                     who may call
     h264gpu_close, _submit, _draw                   the thread that owns the Direct3D device
     h264gpu_open                                    any thread; it only creates shaders and memory. Use the H264Gpu after it has returned
     h264gpu_begin, _chunk, _rows, _prepare, _cancel any thread; different jobs at the same time are fine
     h264gpu_finished, _wait, _read, _pixels         any thread
   ONE PICTURE
     job = begin(&w)                                 waits for a free job. Call begin in DECODING ORDER too: when memory for lists or cells is
                                                     short, rows, prepare and chunk of later pictures WAIT until earlier ones are submitted. So the
                                                     thread that submits must not wait for a later picture, and every begun job must end in
                                                     submit or cancel
     fill w.head, w.slices, w.mbs, w.fines and cells (chunk), macroblock order; any threads
     rows(job, part) for part = 0 .. parts - 1       optional: list building for some macroblock rows, best by the thread that has just parsed
                                                     them (still in its cache). Before the call head, all slices that touch the rows and these
                                                     rows' macroblocks AND the row above must be complete; the row above must not change any
                                                     more. No locks, any order, at the same time for different parts.
     prepare(job)                                    optional: the rest of the CPU's work, after all rows; one thread per job
     submit(job)                                     in DECODING ORDER. Does whatever of rows and prepare was not called, then only records
   PICTURES (slots)
     The library has `pictures` slots (at most 32), numbers 0 .. pictures - 1. The CALLER manages them: a slot is free again when no later
     picture refers to it (it left the DPB), it has been shown, and no draw from it is still on its way. There is nothing to give back:
     simply use the number as target again. A submitted picture that still READS the slot does not matter, the GPU works in order.
     FIELDS (frame_mbs_only 0): head->structure 1 = top, 2 = bottom, 3 = frame. Both fields of a frame have the SAME slot as target, one job each, in
     decoding order. In field pictures H264Slice.ref holds 2 * slot + (1 for a bottom field), in frames the slot. mbs has half the rows, use
     h264gpu_job_rows. finished, wait, draw, pixels: after both fields.
     Needed: references of the stream + pictures waiting for the screen + 1 target; 1080p: 4 + 3 + 1. */
#ifndef H264GPU_H
#define H264GPU_H
#include "records.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct H264Gpu H264Gpu;     /* one decoder */
typedef struct H264Job H264Job;     /* one picture on its way */
enum { H264GPU_OK = 0, H264GPU_REFUSED = 1 /* not supported */, H264GPU_MEMORY = 2, H264GPU_BUSY = 3 /* the limit for one call is over, nothing is lost: call again */, H264GPU_HANG = 4 /* the GPU does not finish any more */, H264GPU_STOPPED = 6 /* after h264gpu_stop */, H264GPU_RECORDS = 5 /* the records contradict themselves */ };

typedef struct H264Open {
    int mb_w, mb_h;                 /* size in macroblocks: PicWidthInMbs, FrameHeightInMbs; mb_w * mb_h <= 8191 */
    int pictures, jobs;             /* slots; pictures that may be filled or decoded at the same time, up to 32 (2.4 MB each at 1080p + cells) */
int bit_depth_luma, bit_depth_chroma, chroma_format_idc, frame_mbs_only; /* from the SPS. 8 or 10 bits (both the same), 1 (4:2:0). frame_mbs_only 0: field pictures
                                       are possible, at most 24 slots, mb_h even, about twice the memory per slot. MBAFF: head->mbaff. Everything else is REFUSED */
    int lists;                      /* pictures that may have lists at the same time, from the first rows() until the GPU is done (9 MB each at 1080p); 0 = up to 4 */
    const volatile long* stop;      /* open gives up with H264GPU_STOPPED as soon as this is not 0; NULL = never. Only read during open */
} H264Open;
/* device: IDirect3DDevice9*. NULL and *error on failure; nothing is left behind. Takes about 0.4 s (1100 shaders) */
H264Gpu* h264gpu_open(void* device, const H264Open* o, int* error);
/* waits for the GPU while it goes on finishing pictures. H264GPU_HANG: it does not; then NOTHING is freed, because the GPU may still read and write
   there: leave the memory alone and never use this H264Gpu again */
int      h264gpu_close(H264Gpu*);

/* WAITS. begin, chunk, rows, prepare and submit can wait: for the GPU, or for the caller's other threads (a job, cells or list memory that an earlier
   picture still holds). They end
     - when the GPU has finished nothing for 3 s although it has work: the state is H264GPU_HANG for good, every call returns at once;
     - after h264gpu_stop, from any thread: for closing while threads still wait;
     - after `call` ms, if a limit is set. Default 0 = none: a paused film may wait for minutes without any fault.
   begin and chunk then return NULL, the others the error; the job stays the caller's. Ask h264gpu_state for the reason: H264GPU_OK = only the limit of
   the call was over, simply call again */
int      h264gpu_state(H264Gpu*);                                       /* H264GPU_OK, _HANG or _STOPPED */
void     h264gpu_stop(H264Gpu*);
void     h264gpu_limits(H264Gpu*, int gpu, int call);                   /* ms */

typedef struct H264Write { H264Head* head; H264Slice* slices; H264Mb* mbs; H264Fine* fines; H264FieldWeights* fields; /* one per slice, only read with mbaff and implicit weights */ } H264Write;
H264Job* h264gpu_begin(H264Gpu*, H264Write* out);                       /* the pointers are the caller's until prepare / submit / cancel */
/* the next JX_CHUNK_CELLS cells for this job, aligned to 128 bytes, NOT cleared; *first = number of the first one. A macroblock's cells
   may not cross chunks: take a new one when fewer than JX_CELLS_PER_MB are left. Several threads: one chunk each. Waits when the pool is
   nearly empty; the oldest picture always gets its cells. NULL: more cells than a picture can have: cancel */
H264Cell* h264gpu_chunk(H264Job*, h264_u32* first);
void     h264gpu_cancel(H264Job*);                                      /* the picture is dropped, its slot keeps the old samples */

int      h264gpu_parts(const H264Gpu*);                                 /* number of pieces */
void     h264gpu_part_rows(const H264Gpu*, int part, int* y0, int* y1); /* macroblock rows y0 .. y1 - 1 of a frame */
void     h264gpu_job_rows(const H264Job*, int part, int* y0, int* y1);  /* the same for this job, once head->structure is written: a field has half the rows */
int      h264gpu_rows(H264Job*, int part);                              /* an error also comes back from prepare and submit */
int      h264gpu_prepare(H264Job*);
/* After an error (REFUSED: fields, weights without end) the job is cancelled already. Leaves streams, vertex samplers, shaders,
   shader constants and render states of the pipeline changed: set your own again before drawing */
int      h264gpu_submit(H264Job*);

int      h264gpu_finished(H264Gpu*, int number);                        /* 1 = all samples of the last picture submitted into this slot are there */
int      h264gpu_wait(H264Gpu*, int number, int milliseconds);          /* H264GPU_HANG after the time */
int      h264gpu_read(H264Gpu*, int number, unsigned char* y, int step_y, unsigned char* cb, unsigned char* cr, int step_c); /* waits, then writes planes of mb_w * 16 x mb_h * 16 (not cropped). Slow: about a hundred ms, for tests */
void*    h264gpu_pixels(H264Gpu*, int number, int plane, h264_u32* bytes); /* the same memory as the GPU has it, for checksums (write-combined: slow to read). */

/* Draws a slot with two triangles into the current render target: source rectangle in luma samples (cropping!), target rectangle in pixels of
   the viewport, bilinear. matrix 1 = BT.709, 0 = BT.601; full = video_full_range_flag. The GPU does it after the decoding: no waiting needed.
   Not between submit calls of another thread. */
void     h264gpu_draw(H264Gpu*, int number, float sx, float sy, float sw, float sh, float x, float y, float w, float h, int matrix, int full);
void*    h264gpu_texture(H264Gpu*, int number, int plane);              /* for shaders of your own (show.hlsl is the pattern): IDirect3DTexture9*, 0 luma, 1 chroma, values 0..1 */

/* ms of the last submitted picture: rows (sum of all pieces, on whatever threads), the rest of the list building, recording */
typedef struct H264GpuCost { double rows, merge, record; int intra, inter, levels, draws; int waves /* which loop filter it took */, pictures_fast, pictures_waves; /* so far */ } H264GpuCost;
/* Loop filter of the pictures submitted from now on. 0 = whole picture at once, if it was compiled in (folder fast/), 1 = diagonal by diagonal, the
   standard's order. Same samples. Returns what is used */
int      h264gpu_filter(H264Gpu*, int waves);
void     h264gpu_cost(const H264Gpu*, H264GpuCost* out);
#ifdef __cplusplus
}
#endif
#endif
