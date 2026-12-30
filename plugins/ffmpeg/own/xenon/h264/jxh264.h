/* H.264 in the film player: FFmpeg's decoder with frames that are pictures of the GPU library.
   Display thread = the one thread that owns the Direct3D device. */
#ifndef JXH264_H
#define JXH264_H
#define JXH_FIELD_SLOTS 24       /* pictures of the library when field pictures may come (JX_PAIRED in lists.h), else 32 */
#ifdef __cplusplus
extern "C" {
#endif
typedef struct JxhInfo { int mb_w, mb_h, refs, reorder, depth, fields /* 1: field pictures may come */, keep /* the most pictures that are references or wait for their turn, by the stream's own word */; const char *why; int soft; /* 1: too large for the GPU library: FFmpeg makes the picture on the CPU, slowly */ } JxhInfo;
/* ---- decoder side, any thread; libavcodec/jxh264_av.c in the patched tree */
#ifdef AVCODEC_AVCODEC_H
int jxh_check(const AVCodecParameters *p, JxhInfo *info);        /* 0 = can be played; else info->why says why not. Reads the SPS in the extradata */
void jxh_decoder(AVCodecContext *c, const JxhInfo *info, int pictures); /* before avcodec_open2: get_buffer2 and picture threads. pictures: 8 to 16; with field pictures at most 8 are used */
int jxh_slot(const AVFrame *f, float *left, float *top);         /* library picture number to draw, -1 = not there yet, -2 = will never come (damaged): skip the frame. left, top: cropping, to be added to the source rectangle */
#endif
int jxh_want(const JxhInfo *info, int held);                     /* before avcodec_open2: has the display thread open the library and waits for it (about 1 s). held: pictures the player keeps (queue + shown). 0 = good */
/* ---- display thread */
int jxh_refresh(void *device, int most);                         /* once per refresh, before drawing, always: opens the library when wanted, gives at most `most` finished pictures to the GPU. Returns how many, -1 = the GPU hangs: end the film with a message. Changes device state, see h264gpu_submit */
const char *jxh_trouble(void);                                   /* once per refresh, after jxh_refresh: NULL = all is well, else end the film and show this text. The decoder answers with an error too, but a player that skips bad packets would go on without pictures */
struct H264Gpu *jxh_gpu(void);                                   /* for h264gpu_draw; NULL = not open */
void jxh_abort(void);                                            /* before waiting for the decoder's threads at the end of a film: nobody waits for the display thread any more */
void jxh_end(void);                                              /* after avcodec_free_context and after the last frame was given back: closes the library */
typedef struct JxhState { int set_up, submitted, dropped, no_slot, error, pictures, jobs; double submit_ms, submit_most_ms; } JxhState; void jxh_state(JxhState *s);
void jxh_given(struct JxHandle *h);                              /* FFmpeg gave this picture to the program: it has it until jxh_shown */
int jxh_tell(int line, char *to, int cap);                       /* for a log, when a film stands still: lines 0 to 9 of the state of tickets and slots; 0 = no such line. At least 700 bytes */
#ifdef __cplusplus
}
#endif
#endif
