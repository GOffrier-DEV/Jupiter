/* the parser once more, for progressive 10 bit 4:2:0 frames: it writes the records of records.h */
#define JX_SIMPLE 1
#define JX_DEEP 1
#define JX_REC 1
#define ff_h264_decode_mb_cabac ff_h264_decode_mb_cabac_rec10
#define ff_h264_init_cabac_states jx_unused_init_rec10
struct H264Context; struct H264SliceContext; void jx_unused_init_rec10(const struct H264Context *h, struct H264SliceContext *sl);
#include "h264_cabac.c"
