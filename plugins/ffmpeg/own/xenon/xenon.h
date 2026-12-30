/* What our decoders ask of the machine, and their switches. A program needs only jx_os_stop and otherwise libavutil/hwcontext_xenon.h. xenon.cpp does it on the console, xenon_pc.c on the PC.
 * 1. jx_os_start() once, done by av_hwdevice_ctx_init; jx_os_stop() ends the helper threads, before the program leaves.  2. FFmpeg's decoders use the calls below by themselves.
 * 3. lock, unlock: one lock for the whole VC-1 pipeline, not recursive. sleep: give the lock back, wait for the next wake, take it again. wake: wakes all sleepers; called with the lock.
 * 4. thread, join: a worker, number 0, 1, 2 ... chooses the hardware thread (2 4 1 5 3; 0 belongs to the screen).  5. yield: a short pause; FFmpeg's own locks (thread.h) spin with it.  6. now: ms.
 * 7. spread: f(p, 0 .. n-1) on several hardware threads, the caller helps and waits for all. Only one caller at a time (the thread that decodes). MPEG-2's slices go this way.
 * 8. take, give, drop: picture memory, physical, large pages, at most 40 pieces of any size; a free piece of another size is given back when a new one is needed. drop frees all free pieces. shift: see picmem.h.
 * 9. flush: write the cache back to memory before the GPU reads a picture.
 * 10. The switches below are read when a decoder is opened, so set them before; 0 everywhere = FFmpeg's plain C code. Every decoder looks only at its own */
#ifndef JX_XENON_H
#define JX_XENON_H
#ifdef __cplusplus
extern "C" {
#endif
void jx_os_start(void); void jx_os_stop(void); double jx_os_now(void); void jx_os_yield(void);
void jx_os_lock(void); void jx_os_unlock(void); void jx_os_sleep(void); void jx_os_wake(void);
void *jx_os_thread(void (*f)(void *), void *arg, int number); void jx_os_join(void *thread);
void jx_os_spread(void (*f)(void *, int), void *p, int n, int threads);
void jx_os_places(int pooled); unsigned char *jx_os_take(unsigned n); void jx_os_give(unsigned char *p); int jx_os_drop(void); extern int jx_os_short; /* a picture found no memory */ void jx_os_wreck(void); void jx_os_flush(const unsigned char *p, int n); extern int jx_os_shift;
/* MPEG-1/2. vmx: 1 our transforms and prediction. mem: 1 pictures in large pages, 2 fetch ahead, 4 blank output lines, 8 clear blocks with dcbz, 16 (with new) coefficient reader, 32 short transforms, 64 transforms without loops, 128 prediction four rows at a time,
 * 256 tiles, 512 pictures shifted against each other, 1024 residual of a whole macroblock, 2048 prediction and residual in one pass, 4096 the same for 4:2:2, field pictures and all vector types. parts: pieces a picture is cut into, at most 31, 1 = no threads. Best: vmx 1, mem 7679, new 1, 5 threads, 31 parts.
 * 7679 = 8191 without 512: shifted pictures do not begin on 4096 bytes, which the GPU's textures need. A program that does not show them may take 8191 */
extern int jx_m2_vmx, jx_m2_mem, jx_m2_ahead, jx_m2_new, jx_m2_threads, jx_m2_parts;
/* WMV1/2/3 and VC-1. sw: 1 pictures in large pages, 2 VC-1 transforms, 4 prediction, 8 overlap, 16 loop filter, 32 blocks into the picture, 64 coefficient reader, 128 WMV1/2 transforms, 256 clear blocks with dcbz, 512 the pipeline with threads (WMV3, VC-1), 1024 and 2048 only measure, 4096 filter by whole rows, 8192 fetch ahead,
 * 16384 filter of progressive pictures and fields in one pass, 32768 macroblocks through tiles (not yet run on the console, so off).
 * threads: workers (0: the caller does all), parsers: of these reading bits, jobs: pictures in work. Best: sw 29695, 5, 3, 5 */
extern int jx_wmv_sw, jx_wmv_threads, jx_wmv_parsers, jx_wmv_jobs;
/* VC-1 and WMV3 on the GPU: 0 = never. 1 = 1920x1080 films go there when there is memory for it; the first interlaced picture sends the film to the CPU for good. 3 = interlaced pictures too. All others and every fault stay on the CPU. AV_XENON_VC1_ON_CPU does the same for one device */
extern int jx_vc1_gpu; int jx_vc1_wreck(void);
/* Before avcodec_open2, for the count of memory. jx_vc1_check: 1 = this film goes to the GPU if there is memory; 0 = the CPU decodes it (small, Complex profile, switched off, interlaced). Interlaced comes from p->field_order, which our vc1_parser.c sets from the pictures avformat_find_stream_info has seen; if the first interlaced one comes later, the film changes to the CPU there.
 * MB: fixed + jobs * job + (jobs + 4 + extra_hw_frames + 1) * picture. When the film changes to the CPU, (jobs + 3) * change more, and the GPU's memory stays until the film is closed. All of it is taken by avcodec_open2 but the last 20 MB or so. jobs = AVCodecContext.thread_count, 3 to 8, else 5; at most `most` pictures in all */
typedef struct JxVc1Info { int mb_w, mb_h, keep, most; double fixed, job, picture, change; } JxVc1Info; struct AVCodecParameters; int jx_vc1_check(const struct AVCodecParameters *p, JxVc1Info *info);
/* H.264: pictures in work at the same time, each on a thread of its own */
extern int jx_h264_pictures;
/* H.264: so many MB must be free after opening for the program itself; else fewer pictures in work (16, 12, 8, 4). With 4 it opens whatever is left */
extern int jx_h264_leave;
void jx_os_best(void);                                                      /* sets all of them to the best values */
#ifdef AVCODEC_AVCODEC_H
enum { JX_OTHER, JX_MPEG2, JX_WMV12, JX_VC1, JX_H264 }; int jx_kind_of(enum AVCodecID id);      /* which of our decoders */
#endif
#ifdef __cplusplus
}
#endif
#endif
