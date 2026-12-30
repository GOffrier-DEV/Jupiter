// Our VMX128 routines behind FFmpeg's function pointers (compiled by the SDK's compiler)
#include <xtl.h>
#include <VectorIntrinsics.h>
#include "idct_vmx.h"
#include "mc_fast.h"
#include "idct_fast.h"                                                    // the same arithmetic without loops and arrays, which cl keeps in memory
typedef unsigned char U; typedef void (*Op)(U* d, const U* s, int stride, int h);
extern "C" {
int jx_m2_vmx = 0;
void jxv_m2_idct_put(U* d, int s, short* b) { idct_put(d, b, s); } void jxv_m2_idct_add(U* d, int s, short* b) { idct_add(d, b, s); }
#define P(n) static void p_##n(U* d, const U* s, int t, int h) { n(d, s, t, t, h); }
P(put16_0) P(put16_h) P(put16_v) P(put16_hv) P(avg16_0) P(avg16_h) P(avg16_v) P(avg16_hv) P(put8_0) P(put8_h) P(put8_v) P(put8_hv) P(avg8_0) P(avg8_h) P(avg8_v) P(avg8_hv)
extern int jx_m2_mem;
void jxv_m2_hpel(Op (*put)[4], Op (*avg)[4])
{
    static const Op a[2][4] = { { p_put16_0, p_put16_h, p_put16_v, p_put16_hv }, { p_put8_0, p_put8_h, p_put8_v, p_put8_hv } }, b[2][4] = { { p_avg16_0, p_avg16_h, p_avg16_v, p_avg16_hv }, { p_avg8_0, p_avg8_h, p_avg8_v, p_avg8_hv } }; static const Op c[2][4] = { { fp16_0, fp16_h, fp16_v, fp16_hv }, { fp8_0, fp8_h, fp8_v, fp8_hv } }, e[2][4] = { { fa16_0, fa16_h, fa16_v, fa16_hv }, { fa8_0, fa8_h, fa8_v, fa8_hv } };
    for (int i = 0; i < 2; i++) for (int k = 0; k < 4; k++) { put[i][k] = jx_m2_mem & 128 ? c[i][k] : a[i][k]; avg[i][k] = jx_m2_mem & 128 ? e[i][k] : b[i][k]; }
}
}
// ---- memory: see ../common/picmem.h. jx_m2_mem switches: 1 large pages (dec.c), 2 fetch ahead, 4 blank output lines, 8 clear blocks with dcbz, 16 our coefficient reader, 32 short transforms by kind, 64 transforms without loops, 128 prediction four rows at a time, 256 whole macroblocks through tiles, 512 pictures shifted against each other, 1024 residual of a whole macroblock (mb_residual3.h), 2048 prediction and residual in one pass (mb_build.h, needs 256 and 1024), 4096 the same for 4:2:2, field pictures, 16x8 and field vectors, dual prime (needs 2048)
#include "../picmem.h"
extern "C" {
int jx_m2_mem = 0, jx_m2_ahead = 128;
// one macroblock's share of the reference lines: 17 rows of luma spread over 8 macroblocks, 9 of each chroma over 16
void jxv_m2_fetch(const U* y, const U* cb, const U* cr, int ys, int cs, int x)
{
    const int k = x & 7, c = x & 15; y += jx_m2_ahead + 2 * k * ys; __dcbt(0, y); __dcbt(ys, y); if (k == 7) __dcbt(2 * ys, y);
    if (c < 9) { const int o = (jx_m2_ahead >> 1) + c * cs; __dcbt(o, cb); __dcbt(o, cr); }
}
// before the first macroblock of a line is written: the 8 (luma) or 16 (chroma) macroblocks of this line overwrite it whole
void jxv_m2_blank(U* y, U* cb, U* cr, int ys, int cs, int x, int width, int chromaRows)
{
    if (!(x & 7) && !(((unsigned)y | ys) & 127)) picmem::blank(y, ys, 16);
    if (!(x & 15) && !(((unsigned)cb | (unsigned)cr | cs) & 127)) { picmem::blank(cb, cs, chromaRows); picmem::blank(cr, cs, chromaRows); }
}
// the inverse transform by kind: 0 full, 1 four by four, 2 only DC (in registers: no halfword store followed by a vector load)
INL void flat(U* d, const short* b, int s, const int add)
{
    const V z = __vspltisw(0); V x = __vslh(__vsplth(__lvx(b, 0), 0), __vspltish(3)), v; const V half = __vslh(__vspltish(1), __vspltish(5)); x = __vaddshs(x, half); v = __vsrah(__vadduhm(x, __vcmpgtsh(x, z)), __vspltish(6));      // (16383 (8 dc + 32)) >> 20
    for (int i = 0; i < 8; i++, d += s) put8(d, __vpkshus(add ? __vaddshs(__vmrghb(z, __lvlx(d, 0)), v) : v, z));
}
void jxv_m2_put(U* d, int s, short* b, int k) { if (jx_m2_mem & 64) { if (k == 2) flat(d, b, s, 0); else if (k == 1) idct_put44f(d, b, s); else idct_putf(d, b, s); return; } if (k == 2) flat(d, b, s, 0); else if (k == 1) idct_put44(d, b, s); else idct_put(d, b, s); }
void jxv_m2_add(U* d, int s, short* b, int k) { if (jx_m2_mem & 64) { if (k == 2) flat(d, b, s, 1); else if (k == 1) idct_add44f(d, b, s); else idct_addf(d, b, s); return; } if (k == 2) flat(d, b, s, 1); else if (k == 1) idct_add44(d, b, s); else idct_add(d, b, s); }
void jxv_m2_clear(short* b) { if ((unsigned)b & 127) memset(b, 0, 768); else for (int i = 0; i < 768; i += 128) __dcbz128(i, b); }
}
#include "tiles.h"
