/* A decoded picture as FFmpeg and the screen see it: no samples, only the number of a slot of the GPU library.
   A slot is given to a picture at FFmpeg's setup, which runs in decoding order. It may be given away again when FFmpeg's DPB no longer has the picture;
   the new picture is then submitted only after the screen has let the old one go. */
#ifndef JX_HANDLE_H
#define JX_HANDLE_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct JxHandle {
    int slot;                   /* library picture number, -1 = none (a picture that FFmpeg invented for a gap) */
    volatile int refs;         /* memory of this structure */
    volatile int show;         /* 1: goes to the screen and the screen has not released it yet */
    volatile int tickets, done, good;   /* jobs of this picture: set up (1, or 2 fields), submitted or dropped, submitted. See jxh_ready */
    int live, seq, turn, poc; void *before;    /* in the DPB | number in decoding order | order of output | previous owner of the slot */
} JxHandle;
enum { JX_LIVE = 64, JX_LOST = 24 };
/* for a picture that FFmpeg has delivered (no further field can come). 0: not all of it is on the GPU yet, 1: the GPU has it, h264gpu_draw may be called, 2: it was dropped, the slot shows older samples */
static __inline int jxh_ready(const JxHandle *h) { return h->done < h->tickets ? 0 : h->good ? 1 : 2; }
/* called by the patched FFmpeg */
JxHandle *jxh_new(void); void jxh_ref(JxHandle *h); void jxh_unref(JxHandle *h);
void *jxh_setup(JxHandle *cur, JxHandle *const *live, int n, JxHandle *out);     /* in decoding order; the ticket for begin, or for drop. NULL: no slot. A second field: the same handle once more, it keeps the slot */
int jxh_fits(int mb_w, int mb_h, int depth, int field);                                                /* 1: the open library is for such pictures */
void jxh_drop(void *ticket);                                                     /* the picture will not come: the pictures after it must not wait */
int jxh_lost(int how);                                                           /* once per packet with a picture: 0 its records were written, 1 none were, 2 it cannot be decoded here (size, depth, fields). Returns 1 when the decoder must answer with an error: at 2, or after JX_LOST pictures without records in a row */
void jxh_shown(JxHandle *h);                                                     /* the screen (or FFmpeg, which does not deliver it) lets it go */
#ifdef __cplusplus
}
#endif
typedef char jx_handle_size[sizeof(void*) == 8 || sizeof(struct JxHandle) == 44 ? 1 : -1];
#endif
