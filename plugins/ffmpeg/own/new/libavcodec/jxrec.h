/* H.264 records written while parsing (h264/records.h). Part of the improved front end: the residual decoders store levels straight into the cells, the macroblock record is put together in registers and stored once.
   Rules kept here: everything from `cell` up to `clean` is zero; a macroblock never starts with fewer than JX_CELLS_PER_MB cells left in its chunk. */
#ifndef JX_REC_H
#define JX_REC_H
#include "records.h"
#include "handle.h"
#define JX_JOIN 1
#ifdef _MSC_VER
typedef unsigned char uint8_t; typedef unsigned int uint32_t; typedef unsigned __int64 uint64_t;
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct JxPic { void *ticket; int part, next; H264Head *head; H264Slice *slices; H264Mb *mbs; H264Fine *fines; H264FieldWeights *field_weights; void *job; int fine_count, active, solo, failed, width, height, poc, deep, field, mbaff, total /* macroblocks */, started, wrote, refused /* in this packet, see h264_decode_frame in join.py */; int ref_poc[16][2][JX_MAX_REFS]; } JxPic;   /* ref_poc: only for the test's checksum */
typedef struct JxRec { H264Cell *cell, *first, *base, *end; uint8_t *clean; uint32_t base_number, coded, dconly, flags; int single; uint64_t pred; } JxRec;
/* the program: memory for a picture, chunks of cells, and what happens to a finished picture. h264gpu_begin, h264gpu_chunk, h264gpu_submit later */
int jxr_begin(JxPic *p); H264Cell *jxr_chunk(JxPic *p, uint32_t *first); void jxr_end(JxPic *p); void jxr_row(JxPic *p, int row);
#ifdef __cplusplus
}
#endif
#ifdef __powerpc__
#define JX_ZERO128(p) __asm__ volatile(".long 0x7C2007EC + (%0 << 11)" :: "r"(p) : "memory")      /* dcbz128 0,p */
#else
#define JX_ZERO128(p) memset(p, 0, 128)
#endif
#ifndef _MSC_VER
/* bit of a block: luma n = 0..15 -> 0..15, Cb 16..19 -> 16..19, Cr 32..35 -> 20..23. A table: shifts by a register are microcoded */
#define B1(n) 1u << (n)
static const uint32_t jx_bit[36] = { B1(0), B1(1), B1(2), B1(3), B1(4), B1(5), B1(6), B1(7), B1(8), B1(9), B1(10), B1(11), B1(12), B1(13), B1(14), B1(15), B1(16), B1(17), B1(18), B1(19), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, B1(20), B1(21), B1(22), B1(23) };
#undef B1
#endif
#endif
