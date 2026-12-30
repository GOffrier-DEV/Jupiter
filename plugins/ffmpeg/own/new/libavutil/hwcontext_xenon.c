/* The device type "xenon": only what av_hwdevice_ctx_alloc / _init need. The work is in libavcodec/xenon_av.c */
#include "hwcontext.h"
#include "hwcontext_internal.h"
#include "hwcontext_xenon.h"
void jx_vc1_stop(void); void jx_os_start(void); void jx_os_stop(void); void jx_os_best(void);
static int device_init(AVHWDeviceContext *c) { static int once; (void)c; jx_os_start(); if (!once) { once = 1; jx_os_best(); } return 0; }
static void device_uninit(AVHWDeviceContext *c) { (void)c; jx_vc1_stop(); jx_os_stop(); }      /* the display thread: gives the shaders back, ends every thread of ours and waits for it */
static int device_create(AVHWDeviceContext *c, const char *device, AVDictionary *opts, int flags) { (void)c; (void)device; (void)opts; (void)flags; return 0; }      /* the program sets d3d afterwards */
const HWContextType ff_hwcontext_type_xenon = {
    .type = AV_HWDEVICE_TYPE_XENON, .name = "xenon", .device_hwctx_size = sizeof(AVXenonDeviceContext), .device_create = device_create, .device_init = device_init, .device_uninit = device_uninit,
    .pix_fmts = (const enum AVPixelFormat[]){ AV_PIX_FMT_XENON, AV_PIX_FMT_NONE },
};
