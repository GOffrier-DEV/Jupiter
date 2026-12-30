/* the parser once more, for 4:2:0 field pictures, 8 and 10 bit: it writes the records of records.h */
#define JX_DEEP h->pixel_shift
#define JX_REC 1
#define ff_h264_decode_mb_cabac ff_h264_decode_mb_cabac_recf
#define ff_h264_init_cabac_states jx_unused_init_recf
struct H264Context; struct H264SliceContext; void jx_unused_init_recf(const struct H264Context *h, struct H264SliceContext *sl);
#include "h264_cabac.c"
