/* What the bitstream of a VC-1 / WMV3 picture leaves behind. Written by a parsing thread (jx_wmv_pipe.c), read by the row threads or by the step that builds the GPU's lists.
 * No pointer into a picture, no pixel: only positions, so a picture can be parsed before its references exist.
 *
 * Order: macroblocks in raster order, mb[mb_width * row + x]; the second field of a field picture starts at row mb_height / 2. Vectors and blocks of a macroblock lie together, in decoding order.
 * A row may be read when rows_ready > row, filter bytes included.
 *
 * For the GPU: blocks are 128 bytes on a 128 byte boundary, in cached memory: write them back (dcbst / dcbf) before the GPU reads. Coefficients are dequantised and at the place FFmpeg gives them:
 * 8x8 blocks are TRANSPOSED (index = column * 8 + row, natural order), blocks split in 8x4, 4x8 or 4x4 are not. The lists want 32 * (row >> 2) + 4 * column + (row & 3), ^1: another scan table, only possible when nobody needs the CPU
 * transforms of that picture; and blocks of one type together: sort an index, not the blocks. Its lists follow from mb, pred and blk alone; luma and chroma vectors are final (clamped like FFmpeg) */
#ifndef JX_WMV_RECORDS_H
#define JX_WMV_RECORDS_H
#include <stdint.h>
typedef struct JxWmvPred {                                                     /* 8 bytes: one predicted square */
    int16_t sx, sy;                                                         /* whole samples in the reference plane; may lie outside: the border repeats. Field pictures: sy counts lines of the field */
    uint8_t at;                                                             /* place inside the macroblock: samples x | lines y << 4 (chroma: in chroma samples) */
    uint8_t frac;                                                           /* quarters: x | y << 2. Bilinear luma uses only the half bit */
    uint8_t flags, spare;
} JxWmvPred;
enum { JX_WMV_CHROMA = 1 /* Cb and Cr with one vector */, JX_WMV_8 = 2, JX_WMV_4 = 4 /* neither: 16 */, JX_WMV_AVG = 8 /* average with what is there */, JX_WMV_NEXT = 16 /* reference: next, else last */, JX_WMV_LINES = 32 /* interlaced frame, field vector: every second line, source and target */,
    JX_WMV_BOTTOM = 64 /* field picture: bottom field of the reference */, JX_WMV_SELF = 128 /* second field: the reference is this picture's first field */ };
typedef struct JxWmvMb {                                                       /* 32 bytes */
    uint32_t pred, blk;                                                     /* first JxWmvPred, first coefficient block */
    uint8_t npred, coded, intra, fieldtx;                                   /* bits 0-5: Y0 Y1 Y2 Y3 Cb Cr. A block is stored if it is coded or intra */
    uint32_t type;                                                          /* 4 bits per block: 0 8x8, 1 8x4, 2 4x8, 3 4x4 */
    uint32_t part, dc;                                                      /* 4 bits per block: parts present, and parts with nothing but DC. Bit 3 first (left/upper) ... 0 last; two parts: bits 3 and 0 */
    union { uint8_t filter[6];                                              /* per block, bits: 1 / 2 left edge lower / upper half, 4 / 8 upper edge right / left half, 16 / 32 middle column lower / upper, 64 / 128 middle line right / left */
        struct { uint16_t up, side; uint8_t chroma[2]; } frame; };          /* interlaced frames. 4 bits for each edge in lines / columns 4, 8, 12, 16 of the macroblock (16: the neighbour's border). up: top field left, right half, bottom field left, right.
                                                                             * side: lines 0 2 4 6 | 1 3 5 7 | 8 10 12 14 | 9 11 13 15. chroma, Cb and Cr: 0 / 1 upper edge in line 4, top / bottom field, 2 / 3 line 8; 4 to 7 the same for columns */
    uint16_t smooth;                                                        /* overlap: bits 0-5 left edge of the block, 6-11 its upper edge */
} JxWmvMb;
typedef struct JxWmvSeg {                                                      /* a slice, a field or a picture: what is the same for all its macroblocks */
    int start, end, base;                                                   /* macroblock rows; base: first row of this field in mb[] */
    uint8_t field, second, bottom, interlaced;                              /* field picture; its second field; lines of the bottom field; interlaced frame */
    uint8_t bilinear, rnd, pq, filter;                                      /* filter: 0 off, 1 every edge of the 8 grid (I, BI, B), 2 by the filter bytes, 3 interlaced frame: by 'frame' */
    uint8_t smooth, offset, halved, copy;                                   /* overlap used; intra: 128 is added; range reduction; the picture repeats the last one */
    uint8_t ref_interlaced[3], comp[3];                                     /* last, next, this picture: interlaced; intensity compensated by luty / lutuv (index: parity of the line) */
    const uint8_t (*luty[3])[256], (*lutuv[3])[256];
    int wide;                                                               /* planes and steps of the picture on 16 bytes: the row filters and tiles may be used. FFmpeg promises only 8 for chroma; then the older routines do it (found by "merge") */
} JxWmvSeg;
static inline int jx_wmv_bits6(unsigned x) { x = (x & 21) + (x >> 1 & 21); return (x & 3) + (x >> 2 & 3) + (x >> 4 & 3); }
/* number of block i of macroblock m in the coefficient memory; only for a stored block */
static inline uint32_t jx_wmv_blk(const JxWmvMb *m, int i) { static const uint8_t below[6] = { 0, 1, 3, 7, 15, 31 }; return m->blk + jx_wmv_bits6((m->coded | m->intra) & below[i]); }
#endif
