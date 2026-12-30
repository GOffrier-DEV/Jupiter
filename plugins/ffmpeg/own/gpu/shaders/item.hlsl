// What a vertex works on. Item (vf0): u16 2 * block + list, two per dword (block = 4 * macroblock + quarter); FINE: u32 2 * (4 * block + 4x4 block) + list.
// The vector comes straight from the CPU's records (vf4: H264Mb, FINE: vf5: H264Fine). vf6: u16 weight entry per block, only with WGT.
// Place of every 8x8 block (vf3), 2 dwords, made once: element in the picture | s16 x, texel row
#ifndef FINE
#define FINE 0
#endif
#ifndef WGT
#define WGT 0
#endif
sampler vfI:register(vf0); sampler vfB:register(vf3); sampler vfM:register(vf4); sampler vfF:register(vf5); sampler vfX:register(vf6);
struct Item{float block,sub,flag; float2 mv; float element; float2 xy; float weight;};
Item item(float it)
{
  Item o; float4 h,v; float l,m,q; o.sub=0; o.flag=0; o.weight=0;
#if FINE
  asm{ vfetch_full h,it,vfI,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 }; float a=floor(h.x*.5); l=h.x-2*a; o.block=floor(a*.25); o.sub=a-4*o.block; m=floor(o.block*.25); q=o.block-4*m;
  float ix=m*16+7; asm{ vfetch_full h,ix,vfM,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 }; float qy=floor(q*.5),sy=floor(o.sub*.5);
  float iv=h.x*32+l*16+(qy*2+sy)*4+(q-2*qy)*2+o.sub-2*sy; asm{ vfetch_full v.yx__,iv,vfF,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=1,PrefetchCount=1 };
#else
  float id=floor(it*.5); asm{ vfetch_full h,id,vfI,DataFormat=FMT_16_16,NumFormat=integer,Stride=1,PrefetchCount=1 }; float a=it-2*id>.5?h.x:h.y; o.block=floor(a*.5); l=a-2*o.block; m=floor(o.block*.25); q=o.block-4*m;
  float iv=m*16+8+l*4+q; asm{ vfetch_full v.yx__,iv,vfM,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=1,PrefetchCount=1 };
#endif
  o.mv=v.xy; float bn=o.block; float4 e,p; asm{ vfetch_full e,bn,vfB,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini p,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=1 }; o.element=e.x; o.xy=p.xy;
#ifdef FLAG // chroma residual: 1 when this item is the block's last prediction and the block has some
  { float im=m; float4 f0,f3,f5; asm{ vfetch_full f0.wzyx,im,vfM,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=16,PrefetchCount=6
      vfetch_mini f3.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=3
      vfetch_mini f5.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Offset=5 };
    float4 at=float4(0,1,2,3)==q; float ac=dot(frac(f3.z*float4(.5,.25,.125,.0625))>=.5,at)+dot(frac(f3.z*float4(.03125,.015625,.0078125,.00390625))>=.5,at)+(frac(f0.y*.03125)>=.5); o.flag=(ac>0)*(1-(l<1)*(dot(f5,at)>=0)); }
#endif
#if WGT
  float iw=floor(bn*.5); asm{ vfetch_full h,iw,vfX,DataFormat=FMT_16_16,NumFormat=integer,Stride=1,PrefetchCount=1 }; o.weight=bn-2*iw>.5?h.x:h.y;
#endif
  return o;
}
