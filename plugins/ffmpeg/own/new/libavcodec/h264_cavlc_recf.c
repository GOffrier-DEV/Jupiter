/* the parser once more, for 4:2:0 field pictures, 8 and 10 bit: it writes the records of records.h */
#define JX_DEEP h->pixel_shift
#define JX_REC 1
#define ff_h264_decode_mb_cavlc ff_h264_decode_mb_cavlc_recf
#define ff_h264_decode_init_vlc jx_init_vlc_recf
#include "h264_cavlc.c"
