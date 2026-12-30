// Copies finished 8x8 blocks (N 8, luma) or 4x4 blocks of both chroma planes (N 4) from the packed buffer into the picture, in picture order,
// where the picture is written in whole blocks of 32 bytes. 8 bit samples.
// List (vf0), 1 dword: u16 number, u16 block (N 8) or u16 number of the MB record, u16 macroblock, four vertices (N 4). vf3: places, see luma_mc.hlsl
#include "common.hlsl"
#ifndef N
#define N 8
#endif
sampler vfP:register(vf3); sampler vfL:register(vf0); sampler vfB:register(vf1); float4 outR:register(c0); // 16_16_16_16, unsigned, no swap: the blocks were written swapped 8 in 32 for the vertex fetch
#define LOAD(a,b,c,d,ix) asm{ vfetch_full a,ix,vfB,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=8,PrefetchCount=8 \
 vfetch_mini b,DataFormat=FMT_16_16_16_16,NumFormat=integer,Offset=2 \
 vfetch_mini c,DataFormat=FMT_16_16_16_16,NumFormat=integer,Offset=4 \
 vfetch_mini d,DataFormat=FMT_16_16_16_16,NumFormat=integer,Offset=6 };
void main(float i:INDEX)
{
  float4 le,h0,h1,h2,h3,k0,k1,k2,k3; float4 pl;
#if N==8
  asm{ vfetch_full le,i,vfL,DataFormat=FMT_16_16,NumFormat=integer,Stride=1,PrefetchCount=1 };
#else
  float n4=floor(i*.25), q=i-4*n4; asm{ vfetch_full le,n4,vfL,DataFormat=FMT_16_16,NumFormat=integer,Stride=1,PrefetchCount=1 }; le.xy=le.xy*4+q;
#endif
  float bn=le.y; asm{ vfetch_full pl,bn,vfP,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2 }; float t=pl.x*.5;
#if BITS>8
#define LOADS(a,b,c,d,ix) { float iz=ix; float4 e0v,e1v,e2v,e3v; asm{ vfetch_full e0v,iz,vfB,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
 vfetch_mini e1v,DataFormat=SFMT,NumFormat=integer,Offset=SD1 \
 vfetch_mini e2v,DataFormat=SFMT,NumFormat=integer,Offset=SD2 \
 vfetch_mini e3v,DataFormat=SFMT,NumFormat=integer,Offset=SD3 }; a=e0v;b=e1v;c=e2v;d=e3v; }
#if N==8
  float p=le.x*16; LOADS(h0,h1,h2,h3,p) LOADS(k0,k1,k2,k3,p+4) EX8(pl.x,outR,h0,h1,h2,h3,k0,k1,k2,k3) LOADS(h0,h1,h2,h3,p+8) LOADS(k0,k1,k2,k3,p+12) EX8(pl.x+STEPX,outR,h0,h1,h2,h3,k0,k1,k2,k3)
#else
  float p=le.x*8; LOADS(h0,h1,h2,h3,p) LOADS(k0,k1,k2,k3,p+4) EX8(pl.x,outR,h0,h1,h2,h3,k0,k1,k2,k3)
#endif
#elif N==8
  float p=le.x*2,q=p+1; LOAD(h0,h1,h2,h3,p) LOAD(k0,k1,k2,k3,q) EX4(t,outR,h0,h1,h2,h3) EX4(t+4,outR,k0,k1,k2,k3)
#else
  float p=le.x; LOAD(h0,h1,h2,h3,p) EX4(t,outR,h0,h1,h2,h3)
#endif
}
