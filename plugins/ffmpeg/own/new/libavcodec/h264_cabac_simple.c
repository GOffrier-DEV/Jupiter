/* the macroblock parser once more for frames without interlacing and without 4:4:4: these tests become constants */
#define JX_SIMPLE 1
#define ff_h264_decode_mb_cabac ff_h264_decode_mb_cabac_simple
#define ff_h264_init_cabac_states jx_unused_init
#include "h264_cabac.c"
