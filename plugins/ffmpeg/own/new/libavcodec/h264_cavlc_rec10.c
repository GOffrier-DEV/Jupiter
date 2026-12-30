/* the parser once more, for progressive 10 bit 4:2:0 frames: it writes the records of records.h */
#define JX_SIMPLE 1
#define JX_DEEP 1
#define JX_REC 1
#define ff_h264_decode_mb_cavlc ff_h264_decode_mb_cavlc_rec10
#define ff_h264_decode_init_vlc jx_init_vlc_rec10
#include "h264_cavlc.c"
