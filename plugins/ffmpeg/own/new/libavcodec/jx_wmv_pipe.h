/* VC-1 on several threads: headers in order on the caller's thread, macroblock data of several pictures at once into records.h, pixels row by row. See jx_wmv_pipe.c */
#ifndef JX_WMV_PIPE_H
#define JX_WMV_PIPE_H
#include "jx_wmv_records.h"
#include "vc1.h"
#include "vc1gpu.h"
typedef struct JxWmvRow { int need[2]; uint8_t seg, done, side; } JxWmvRow;     /* need: first line of last / next that is NOT needed */
struct JxWmvPipe;
typedef struct JxWmvJob {
    struct JxWmvPipe *pipe; int state, seq;                                    /* 0 free, 1 being filled, 2 waits, 3 is parsed, 4 parsed */
    JxWmvMb *mb; JxWmvPred *pred; int16_t (*blk)[64]; JxWmvRow *row; uint32_t npred, nblk;
    JxWmvMb *cur; int cur_row; JxWmvSeg seg[70]; VC1Context *ctx[70]; int nseg, room;
    MPVPicture *pic[3];                                                     /* last, next, this one */
    int rows_ready, next_row, chain, chain_busy, up, side_ready, side_next, finished, rows, final;               /* all under the lock */
    int parsing, failed, error, dropped; /* failed: to be concealed, error: FFmpeg reported one, dropped: a slice went back */ uint8_t *data, *own[70]; int nown, data_size;
    int gpu /* 1: for the GPU, -1: must change to the CPU first, 0: the CPU's */, cnext, cdone, merged, fnext, fdone; double sent; struct Vc1Pic vp;
    uint8_t *arrays[24]; uint8_t *planes[2]; ScratchpadContext sc; int flags;
} JxWmvJob;
/* recording: called by vc1_block.c, vc1_mc.c, vc1_loopfilter.c when v->jx is set */
void ff_jx_mb(VC1Context *v); void ff_jx_row(VC1Context *v); void ff_jx_wait_next(VC1Context *v);
int16_t *ff_jx_block(VC1Context *v, int n, int intra); void ff_jx_coded(VC1Context *v, int n, int type, int part, int dc);
void ff_jx_pred(VC1Context *v, int sx, int sy, int at, int frac, int flags);
void ff_jx_marks(VC1Context *v); void ff_jx_frame_filter(VC1Context *v, int intra);
static av_always_inline void jx_wmv_smooth(VC1Context *v, int left, int bit) { v->jx->cur[-left].smooth |= 1 << bit; }
/* the frame around it: called by vc1dec.c. All return at once when there is no pipe */
int ff_jx_open(VC1Context *v); void ff_jx_close(VC1Context *v); void ff_jx_drain(VC1Context *v); void ff_jx_flush(AVCodecContext *avctx);
int ff_jx_begin(VC1Context *v); void ff_jx_begun(VC1Context *v); void ff_jx_given_up(VC1Context *v); void ff_jx_planes(VC1Context *v, int second); int ff_jx_started(VC1Context *v); int ff_jx_segment(VC1Context *v); void ff_jx_own(VC1Context *v, uint8_t *buf); void ff_jx_submit(VC1Context *v, const uint8_t *data, int size);
void ff_jx_finished(VC1Context *v); void ff_jx_finished_pic(MPVPicture *q); int ff_jx_push(VC1Context *v, MPVPicture *p); int ff_jx_pop(VC1Context *v, AVFrame *to, int *got, int flush);
/* from the program: a lock, sleeping and waking, threads */
void jx_os_lock(void); void jx_os_unlock(void); void jx_os_sleep(void); void jx_os_wake(void); void *jx_os_thread(void (*f)(void *), void *arg, int number); void jx_os_join(void *thread);
extern int jx_wmv_threads, jx_wmv_parsers, jx_wmv_jobs;                                 /* worker threads (0: the caller does all), of these reading bits at the same time, pictures in work */
/* Pictures on the GPU (vc1gpu.h). The program: vc1gpu_init with its device, jx_wmv_gpu = 1 before the decoder opens, and ff_jx_pump again and again on the Direct3D thread.
 * A film starts on the GPU. At the first picture that only the CPU can do (X8, slices, range reduction, damage, frame and field surfaces mixed) it changes to the CPU for good */
typedef struct JxWmvHolder { Vc1Gpu *g; int refs; } JxWmvHolder; typedef struct JxWmvGpuPic { JxWmvHolder *h; int slot, drawn; } JxWmvGpuPic;
void ff_jx_tables(void); void ff_jx_abort(void);                                                     /* any thread: the film goes on on the CPU, nothing waits for a pump any more */
void ff_jx_state(void); int ff_jx_pump(int may);                                                       /* 1: gave a picture to the GPU, 0: nothing to do, or may = 0, -1: the GPU has not finished a picture for 3 s, it hangs */
int ff_jx_on_gpu(const AVFrame *f, Vc1Gpu **g, int *slot);                  /* 1: this frame's samples are in that slot; f->data is then no picture. Keep the frame until no draw from it is on its way */
extern int jx_wmv_gpu, jx_wmv_gpu_more, jx_wmv_gpu_changes, jx_wmv_gpu_change_kind /* of the last film: the first picture for the CPU: 1 I, 2 P, 3 B, + 16 fields, + 32 interlaced frame */; extern double jx_wmv_gpu_change_ms;       /* more: slots for frames that the program holds */
extern unsigned long long jx_wmv_busy[6];                                       /* time spent: parsing, rows, filter chain, waiting inside a parser */
#endif
