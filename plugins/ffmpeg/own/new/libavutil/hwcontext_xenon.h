/* FFmpeg on the Xbox 360: the hardware device "xenon". Installed as libavutil/hwcontext_xenon.h. C and C++ */
#ifndef AVUTIL_HWCONTEXT_XENON_H
#define AVUTIL_HWCONTEXT_XENON_H
#include "buffer.h"
#include "frame.h"
#ifdef __cplusplus
extern "C" {
#endif
/* AVHWDeviceContext.hwctx of AV_HWDEVICE_TYPE_XENON */
typedef struct AVXenonDeviceContext {
    void *d3d;                       /* IDirect3DDevice9*, set by the program before av_hwdevice_ctx_init. The display thread owns it */
    unsigned flags;                  /* AV_XENON_... below */
    void *reserved[6];
} AVXenonDeviceContext;
enum { AV_XENON_VC1_ON_CPU = 1,      /* VC-1 and WMV3 never on the GPU. Both are read by avcodec_open2 */
       AV_XENON_VC1_NO_CHOICE = 2 }; /* a film for the GPU that finds no memory there: AVERROR(ENOMEM), instead of the CPU without a word */

/* What became of a frame of format AV_PIX_FMT_XENON */
enum { AV_XENON_DROPPED = -1,        /* will never be there (damaged stream): forget the frame, keep showing the one before */
       AV_XENON_WAIT = 0,            /* not on the GPU yet: keep the one before, ask again at the next refresh */
       AV_XENON_READY = 1 };

/* ---- display thread only, the one that owns the Direct3D device */
/* Once per refresh of the screen, before anything is drawn, ALWAYS: while playing, paused, seeking, opening, closing, and without a film. Opens and closes the GPU library, gives decoded pictures to the GPU.
 * most: pictures per call, 2 is good. Returns their number, or a negative error: the GPU hangs, see av_xenon_trouble. Changes device state: set your shaders, streams, samplers and render states afterwards */
int av_xenon_pump(AVBufferRef *device, int most);
/* Draws the frame into the current render target. Target rectangle in pixels; cropping, colour matrix and range come from the frame. Returns the state of the frame; draws only when it is AV_XENON_READY. Changes device state */
int av_xenon_draw(AVBufferRef *device, const AVFrame *frame, float x, float y, float w, float h);

/* ---- any thread */
int av_xenon_state(const AVFrame *frame);
/* 1: a frame of VC-1 or WMV3 on the GPU; its library and slot are for shaders of your own (vc1gpu_texture, vc1gpu_fields, vc1gpu_used: display thread). 0: anything else.
 * Such films can change from AV_PIX_FMT_XENON to yuv420p at any frame, for good: ask every frame for its format */
struct Vc1Gpu;
int av_xenon_vc1(const AVFrame *frame, struct Vc1Gpu **gpu, int *slot);
/* Decoder thread only: a yuv420p / yuv422p frame from our decoders goes from the cache into memory, so that the GPU can read it. Once per frame, before the display thread gets it. Does nothing for AV_PIX_FMT_XENON */
void av_xenon_write_back(const AVFrame *frame);
/* NULL = all is well. Otherwise a short English text, valid until the next avcodec_open2: why a film was refused, or why it cannot go on. The film must be ended then */
const char *av_xenon_trouble(AVBufferRef *device);
/* The same as a number: 0 = all is well, AVERROR_PATCHWELCOME = this kind of film is not supported, AVERROR(ENOMEM) = memory, everything else = a fault */
int av_xenon_error(AVBufferRef *device);
/* Before the program waits for its decoder thread at the end of a film: nobody waits for the display thread any more. Undone by the next avcodec_open2; a thread that is just
 * beginning to open can miss it, so call it again every few ms until the thread is gone. Without effect when nothing is open */
void av_xenon_abort(AVBufferRef *device);
#ifdef __cplusplus
}
#endif
#endif
