// MPEG-1/2, 4:2:0 and 4:2:2: a whole macroblock into a compact tile: prediction, residual, clearing of the coefficients. Frame and field pictures, 16x16, 16x8 and field vectors, dual prime.
// With a residual and one vector per direction luma is stored once, everything else at most twice. Results as with mb_residual3.h and mb_predict.h, which it needs (and mb_kernels.cpp as a file of its own).
//
//   void mb_build(u8* tile, const MbJob* a, u8* work)
//
// tile: 512 bytes on 16 (384 for 4:2:0, see mb_predict.h). work: MB_WORK bytes on 128, one per thread, contents do not matter. a: laid out like JxM2Mb of tiles.h; used are
// src, luma, chroma, dirs, ys, cs, intra, interlaced, block, kind (0..4, see mb_residual3.h), index (negative: block not coded; not looked at for intra), c422 and split:
//   0 one part of 16 rows; 1 two parts of 8 rows, one above the other (16x8 in field pictures); 2 two parts of 8 rows, line by line in turn (field vectors in frame pictures). The second part has src2, luma2, chroma2 and the same dirs.
//   dirs 1, 2: one source, src[0] or src[1]; 3: the average of both. Dual prime is dirs 3 with both sources from the past. With split 2 the sources are read with doubled steps; ys, cs are always those of the picture's lines
//   (already doubled in field pictures).
// Coded blocks are ZERO afterwards. No parameter and no list goes through the stack: writing something and reading it back at once cost more than a transform.
#ifndef MB_BUILD_H
#define MB_BUILD_H
#include "mb_residual3.h"
#include "mb_predict.h"
typedef struct MbJob { const u8* src[2][3]; int luma[2], chroma[2], dirs; u8 *y, *cb, *cr; int ys, cs, x, last, intra, interlaced; s16 (*block)[64]; const u8* kind; const int* index; int c422, split; const u8* src2[2][3]; int luma2[2], chroma2[2]; } MbJob;
#define MB_FLAGS (8 * 128)
#define MB_WORK (MB_FLAGS + 8 * 16 + 32 * 16)                             // residuals of the blocks 0 2 1 3 4 5 6 7, flags, room for registers of the kernels
#ifdef _XBOX
#define MB_FIRST(s) (31 - (int)_CountLeadingZeros((s) & (0u - (s))))      // number of the lowest bit
#else
#define MB_FIRST(s) __builtin_ctz(s)
#endif
static const unsigned mb_bits[8] = { 1, 1 << 8, 1 << 16, 1 << 8, 1 << 24, 0, 0, 0 }, mb_place[8] = { 0, 256, 128, 384, 512, 640, 768, 896 };
MB_NOI void mb_again(const u8* flag, u8* work, s16 (*blocks)[64], unsigned full, unsigned small)   // seldom: blocks whose flag is set
{
    int i; for (i = 0; full | small; i++) { unsigned cr6; unsigned* set = full ? &full : &small; const int k = MB_FIRST(*set); *set &= *set - 1; __vcmpequwR(__lvx(flag, 16 * i), __vspltisw(0), &cr6); if (!(cr6 & 0x80)) { s16* b = blocks[k]; int j; mb_exact(b); for (j = 0; j < 128; j += 16) SV16(LV16(b, j), work + mb_place[k], j); } }
}
MB_INL void mb_zeros(void* p, const V z) { __stvx(z, p, 0); __stvx(z, p, 16); __stvx(z, p, 32); __stvx(z, p, 48); __stvx(z, p, 64); __stvx(z, p, 80); __stvx(z, p, 96); __stvx(z, p, 112); }
MB_INL void mb_build_as(u8* tile, const MbJob* a, u8* work, const int c422)
{
    const V z = __vspltisw(0); s16 (*const blocks)[64] = a->block; const u8* const kind = a->kind; const int* const index = a->index; const unsigned intra = a->intra != 0, all = 0u - intra; unsigned m = 0, s;
#define MB_K(i) m |= (mb_bits[kind[i]] & (all | ~(unsigned)(index[i] >> 31))) << i;
    MB_K(0) MB_K(1) MB_K(2) MB_K(3) MB_K(4) MB_K(5) if (c422) { MB_K(6) MB_K(7) }
    { const int field = a->interlaced != 0; const unsigned coded = (m | m >> 8 | m >> 16 | m >> 24) & 255; const s16 *const c0 = (const s16*)(work + 512), *const c1 = (const s16*)(work + 640), *const c2 = (const s16*)(work + 768), *const c3 = (const s16*)(work + 896);
      const int split = a->split, step = field ? 32 : 16, low = field ? 16 : 128;
      if (coded) {
        const unsigned full = m & 255, small = m >> 8 & 255; u8 *const flags = work + MB_FLAGS, *f = flags;
        for (s = full; s; ) { const int i = MB_FIRST(s); s &= s - 1; if (s) { const int j = MB_FIRST(s); s &= s - 1; mbk_full2(&mb_K, blocks[i], blocks[j], (s16*)(work + mb_place[i]), (s16*)(work + mb_place[j]), f); f += 32; } else { mbk_full1(&mb_K, blocks[i], 0, (s16*)(work + mb_place[i]), 0, f); f += 16; } }
        for (s = small; s; ) { const int i = MB_FIRST(s); s &= s - 1; if (s) { const int j = MB_FIRST(s); s &= s - 1; mbk_small2(&mb_K, blocks[i], blocks[j], (s16*)(work + mb_place[i]), (s16*)(work + mb_place[j]), f); f += 32; } else { mbk_small1(&mb_K, blocks[i], 0, (s16*)(work + mb_place[i]), 0, f); f += 16; } }
        for (s = m >> 16 & 255; s; s &= s - 1) { const int i = MB_FIRST(s); const s16* b = blocks[i]; s16* o = (s16*)(work + mb_place[i]); M_DC(b, o) }
        for (s = m >> 24 & 255; s; s &= s - 1) { const int i = MB_FIRST(s); const s16* b = blocks[i]; s16* o = (s16*)(work + mb_place[i]); M_DC63(b, o) }
        // blocks without coefficients beside some that have: zero
        s = 0; if (coded & 15) s |= ~coded & 15; if (coded & 48) s |= ~coded & 48; if (c422 && (coded & 192)) s |= ~coded & 192; for (; s; s &= s - 1) mb_zeros(work + mb_place[MB_FIRST(s)], z);
        if (f != flags) { unsigned cr6; V any = __lvx(flags, 0); const u8* g; for (g = flags + 16; g < f; g += 16) any = __vor(any, __lvx(g, 0)); __vcmpequwR(any, z, &cr6); if (!(cr6 & 0x80)) mb_again(flags, work, blocks, full, small); }
      }
      if (intra) {
        const s16 *l = (const s16*)work, *r = (const s16*)(work + 256);
        if (!field) { mb_pair(tile, 16, l, r, 1, z); mb_pair(tile + 128, 16, l + 64, r + 64, 1, z); } else { mb_pair(tile, 32, l, r, 1, z); mb_pair(tile + 16, 32, l + 64, r + 64, 1, z); }
        if (c422) { mb_pair(tile + 256, step, c0, c1, 1, z); mb_pair(tile + 256 + low, step, c2, c3, 1, z); } else mb_pair(tile + 256, 16, c0, c1, 1, z);
      } else {
        if (!split) mb_predict_res(tile, a->src, a->luma, a->chroma, a->dirs, a->ys, a->cs, coded & 15 ? (const s16*)work : 0, field, c422 ? 4 : 2);
        else {
            const int two = split == 2, ys = a->ys << two, cs = a->cs << two, dt = two ? 32 : 16; const s16 *l = (const s16*)work, *r = (const s16*)(work + 256);
            mb_predict_half(tile, a->src, a->luma, a->chroma, a->dirs, ys, cs, 0, 0, dt, c422 ? 4 : 2); mb_predict_half(tile, a->src2, a->luma2, a->chroma2, a->dirs, ys, cs, two ? 16 : 128, two ? 16 : c422 ? 128 : 64, dt, c422 ? 4 : 2);
            if (coded & 15) { mb_pair(tile, step, l, r, 0, z); mb_pair(tile + low, step, l + 64, r + 64, 0, z); }
        }
        if (c422) { if (coded & 48) mb_pair(tile + 256, step, c0, c1, 0, z); if (coded & 192) mb_pair(tile + 256 + low, step, c2, c3, 0, z); }
        else if (coded & 48) mb_pair(tile + 256, 16, c0, c1, 0, z);
      }
      for (s = coded; s; s &= s - 1) mb_zeros(blocks[MB_FIRST(s)], z);
    }
}
MB_NOI void mb_build_420(u8* tile, const MbJob* a, u8* work) { mb_build_as(tile, a, work, 0); }
MB_NOI void mb_build_422(u8* tile, const MbJob* a, u8* work) { mb_build_as(tile, a, work, 1); }
MB_INL void mb_build(u8* tile, const MbJob* a, u8* work) { if (a->c422) mb_build_422(tile, a, work); else mb_build_420(tile, a, work); }
#endif
