// H.264 boundary strengths and all filter parameters, one vertex per macroblock and direction, packed records only (no texture:
// one vertex per macroblock must not read textures, measured 20 times slower).
// DIRS 1 / 2: only vertical / horizontal edges, two draws: the faster way on the console. 3: both in one vertex. LISTS 1 = P picture.
// Progressive and field pictures. The part that is done per direction is in params_side.hlsl.
// Record (vf0), 8 dwords per MB, bytes x y z w:
//   0: mode of the left MB edge, of the top MB edge, of the inner edges, 8x8 transform (0/1)
//      mode 0 = off, 1 = by coefficients and motion, 3 / 4 = intra strength
//   1: picture ids of list 0 for the four 8x8 blocks (255 = unused)       2: the same for list 1
//   3: Y  A inner, A left, A top, B inner     4: Y B left, B top, Cb A inner, A left     5: Cb A top, B inner, B left, B top
//   6: Cr A inner, A left, A top, B inner     7: Cr B left, B top, coefficient bits of the blocks 0..7, 8..15 (bit = 4 row + column)
//   A, B = the standard's indexA, indexB, 0..51
// Motion (vf1, list 1 at vf2): 16 dwords per MB, block raster order, s16 x, y; unused list: 0.
// Output 1 (c0), 16 elements per MB: direction*8 + segment*2: tc0+1 of edges 0..3 (0 = off) | alpha, beta inner, alpha, beta edge 0
// Output 2 (c1), 16 elements per MB: direction*8: Cb tc0+1 of edge 0 (four segments, 255 = strong) | Cb of edge 2 | Cr edge 0 | Cr edge 2
//   | alpha, beta of edge 0 for Cb, Cr | the same for the inner edge | 0 | 0
#include "common.hlsl"
#ifndef DIRS
#define DIRS 1
#endif
#ifndef LISTS
#define LISTS 2
#endif
sampler vfR:register(vf0); sampler vfM:register(vf1); sampler vfN:register(vf2);
float4 outL:register(c0); float4 outC:register(c1);
float4 Lim:register(c2);        // x: 4, y: vertical limit (4 frame, 2 field), z: x again, w: y again
float4 Size:register(c3);       // x: MBs per row
float4 tabA[52]:register(c8);   // by index A: alpha, tc0+1 for bS 1, 2, 3
float4 tabB[52]:register(c60);  // by index B: beta
#define MINI(v,o) vfetch_mini v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=o
#define MOTION(s,b,r0a,r0b,r1a,r1b,r2a,r2b,r3a,r3b) { float ix=b, iy=ix+1; float4 h0,h1,h2,h3,h4,h5,h6,h7; asm{ \
 vfetch_full h0,ix,s,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8 \
 vfetch_mini h1,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2 \
 vfetch_mini h2,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4 \
 vfetch_mini h3,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 \
 vfetch_full h4,iy,s,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8 \
 vfetch_mini h5,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2 \
 vfetch_mini h6,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4 \
 vfetch_mini h7,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 }; r0a=h0;r0b=h1;r1a=h2;r1b=h3;r2a=h4;r2b=h5;r3a=h6;r3b=h7; }
// 1 where the vectors of two times four blocks differ too much
float4 far4(float4 P0,float4 P1,float4 Q0,float4 Q1){ float4 a=abs(P0-Q0)>=Lim, b=abs(P1-Q1)>=Lim; return max(float4(a.xz,b.xz),float4(a.yw,b.yw)); }
static const float4 BITS4={0.5,0.25,0.125,0.0625};
#define CODE(b,t1,t2,t3) (b>2?t3:(b>1?t2:(b>0?t1:0)))
#ifdef MBAFF
sampler vfJ:register(vf3); // H264Mb
#define MBS vfJ
#define MBW Size.x
#include "mbaff_top.hlsl"
#endif
#define DIR 0
#define SIDE side0
#include "params_side.hlsl"
#undef DIR
#undef SIDE
#define DIR 1
#define SIDE side1
#include "params_side.hlsl"
void main(float i:INDEX)
{
  float4 r0v,r1v,r2v,r3v,r4v,r5v,r6v,r7v;
  asm{ vfetch_full r0v,i,vfR,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,PrefetchCount=4
    MINI(r1v,1)
#if LISTS==2
    MINI(r2v,2)
#endif
    MINI(r3v,3)
    };
  asm{ vfetch_full r4v,i,vfR,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,Offset=4,PrefetchCount=4
    MINI(r5v,5)
    MINI(r6v,6)
    MINI(r7v,7) };
  float4 v[8]; float i2=i*2; MOTION(vfM,i2,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7])
#if LISTS==2
  float4 z[8]; MOTION(vfN,i2,z[0],z[1],z[2],z[3],z[4],z[5],z[6],z[7])
#define ALL i,r0v,r1v,r2v,r3v,r4v,r5v,r6v,r7v,v,z
#else
#define ALL i,r0v,r1v,r2v,r3v,r4v,r5v,r6v,r7v,v
#endif
#if DIRS&1
  side0(ALL);
#endif
#if DIRS&2
  side1(ALL);
#endif
}
