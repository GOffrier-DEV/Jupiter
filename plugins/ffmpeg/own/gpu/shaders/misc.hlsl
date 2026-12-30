// expand: everything params.hlsl needs, one vertex per macroblock, straight from the CPU's records. vf0: H264Mb, vf1: H264Fine, vf2: H264Slice.
// FINES 1: the picture has vectors below 8x8. LISTS 1 or 2; 0: intra picture, no vectors.
// Output: outA, outB: 16 vectors per list, raster order, 8 elements of 16_16_16_16 (signed, 8 in 32) per macroblock; outR: the record of
// params.hlsl, 8 elements of bytes per macroblock.
// border: repeats the outermost samples of a finished picture. One vertex = 4 columns x 2 texel rows. LUMA 1 / 0. List (vf0), 2 dwords, made
// once: element | s16 x, y of the first texel. Lim: first and last column, first and last texel row that hold samples.
#include "common.hlsl"
#ifndef FINES
#define FINES 0
#endif
#ifndef LISTS
#define LISTS 2
#endif
#ifndef LUMA
#define LUMA 1
#endif
sampler vfM:register(vf0); sampler vfF:register(vf1); sampler2D Pic:register(s0);
sampler vfS:register(vf2); float4 outR:register(c3); float4 Size:register(c4); /* macroblocks per row, 1 / that, 1 = field picture */ float4 Qpc[52]:register(c8); /* x: chroma QP by index */ float4 outA:register(c0); float4 outB:register(c1); float4 Lim:register(c2); float4 outP:register(c6);
#define FULL(v,ix,s,st,o) vfetch_full v.yxwz,ix,s,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=st,Offset=o,PrefetchCount=8
#define MORE(v,o) vfetch_mini v.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=o
float4 bytes(float ix){ float4 v; asm{ vfetch_full v.wzyx,ix,vfM,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; return v; } // first byte in x
float pic(float slice,float l,float r) // library picture number of a reference index, 255 = unused
{ float ix=slice*724+4+l*8+floor(max(r,0)*.25), k=r-4*floor(r*.25); float4 v; asm{ vfetch_full v.wzyx,ix,vfS,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; return r<0?255:dot(v,float4(0,1,2,3)==k); }
#define AV(a,b) floor(((a)+(b))*.5+.5)
void expand(float i:INDEX)
{
  // the macroblock, its left and upper neighbour: kind, flags, QP | slice
  float4 n,ln,tn,h0,h1,h2,h3,h4; float il=max(i-1,0), it=max(i-Size.x,0), i16_=i*16; ln=bytes(il*16); tn=bytes(it*16);
  asm{ vfetch_full h0.wzyx,i,vfM,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=16,PrefetchCount=8
    vfetch_mini h1,DataFormat=FMT_16_16,NumFormat=integer,Offset=1
    vfetch_mini h2,DataFormat=FMT_16_16,NumFormat=integer,Offset=3
    vfetch_mini h3.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Offset=4
    vfetch_mini h4.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Offset=5
    vfetch_mini n,DataFormat=FMT_32,NumFormat=integer,Offset=7 };
  float slice=h1.y,coded=h2.y; float4 ls,ts,s0v,s1v; asm{ vfetch_full ls,il,vfM,DataFormat=FMT_16_16,NumFormat=integer,Stride=16,Offset=1,PrefetchCount=1 }; asm{ vfetch_full ts,it,vfM,DataFormat=FMT_16_16,NumFormat=integer,Stride=16,Offset=1,PrefetchCount=1 };
  float is=slice*724; asm{ vfetch_full s0v.wzyx,is,vfS,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Stride=1,PrefetchCount=2
    vfetch_mini s1v.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Offset=1 }; // type, filter, alpha, beta | chroma QP offsets
  float y=floor(i*Size.y+.00001), x=i-y*Size.x, intra=h0.x>0, on=s0v.y!=1, t8=frac(h0.y*.5)>=.5;
  float left=on*(x>0)*(s0v.y<2||ls.y==slice)*((intra>0||ln.x>0)?4:1), top=on*(y>0)*(s0v.y<2||ts.y==slice)*((intra>0||tn.x>0)?(Size.z>0?3:4):1), inner=on*(intra>0?3:1);
#if BITS==8
  float3 Q={h0.z,ln.z,tn.z}; float3 C[2]; { float3 c=clamp(Q+s1v.x,0,51); C[0]=float3(Qpc[c.x].x,Qpc[c.y].x,Qpc[c.z].x); c=clamp(Q+s1v.y,0,51); C[1]=float3(Qpc[c.x].x,Qpc[c.y].x,Qpc[c.z].x); }
#else // QPs start at -6 * (BITS - 8); below 30 the chroma QP is the index itself
  float3 Q={h0.z,ln.z,tn.z}; Q=Q>127?Q-256:Q; float3 C[2]; { float3 c=clamp(Q+s1v.x,52-QN,51), k=max(c,0); C[0]=float3(Qpc[k.x].x,Qpc[k.y].x,Qpc[k.z].x); C[0]=c<0?c:C[0]; c=clamp(Q+s1v.y,52-QN,51); k=max(c,0); C[1]=float3(Qpc[k.x].x,Qpc[k.y].x,Qpc[k.z].x); C[1]=c<0?c:C[1]; }
#endif
  float3 qy=float3(Q.x,AV(Q.x,Q.yz)), qu=float3(C[0].x,AV(C[0].x,C[0].yz)), qv=float3(C[1].x,AV(C[1].x,C[1].yz));
#define IA(q) clamp(q+s0v.z,0,51)
#define IB(q) clamp(q+s0v.w,0,51)
  float3 Ya=IA(qy),Yb=IB(qy),Ua=IA(qu),Ub=IB(qu),Va=IA(qv),Vb=IB(qv);
  float2 by; by.y=floor(coded*(1.0/256)); by.x=coded-256*by.y; float2 b6=floor(by*(1.0/64)), b4=floor(by*(1.0/16)), b2=floor(by*.25); by=(by-4*b2)+4*(b4-4*b6)+16*(b2-4*b4)+64*b6; // decoding order to raster order
  float4 r1v=255,r2v=255;
#if LISTS>0
  if(intra<=0){ r1v=float4(pic(slice,0,h3.x),pic(slice,0,h3.y),pic(slice,0,h3.z),pic(slice,0,h3.w)); }
#if LISTS==2
  if(intra<=0){ r2v=float4(pic(slice,1,h4.x),pic(slice,1,h4.y),pic(slice,1,h4.z),pic(slice,1,h4.w)); }
#endif
#endif
  float ar=i*8; EX4(ar,outR,float4(left,top,inner,t8),r1v,r2v,float4(Ya,Yb.x)) EX4(ar+4,outR,float4(Yb.yz,Ua.xy),float4(Ua.z,Ub),float4(Va,Vb.x),float4(Vb.yz,by))
#if LISTS>0
  float4 m0,m1,m2,m3; asm{ FULL(m0,i,vfM,16,8)
    MORE(m1,10)
    MORE(m2,12)
    MORE(m3,14) };
  float at=i*8; float4 a[8],b[8]; a[0]=a[2]=m0.xyxy; a[1]=a[3]=m0.zwzw; a[4]=a[6]=m1.xyxy; a[5]=a[7]=m1.zwzw; b[0]=b[2]=m2.xyxy; b[1]=b[3]=m2.zwzw; b[4]=b[6]=m3.xyxy; b[5]=b[7]=m3.zwzw;
#if FINES
  float has=frac(h0.y*.125)>=.5; float fi=has>0?n.x*4:0, fj=fi+1, fk=fi+2, fl=fi+3; float4 w0,w1,w2,w3,w4,w5,w6,w7;
  asm{ FULL(w0,fi,vfF,8,0)
    MORE(w1,2)
    MORE(w2,4)
    MORE(w3,6) };
  asm{ FULL(w4,fj,vfF,8,0)
    MORE(w5,2)
    MORE(w6,4)
    MORE(w7,6) };
  if(has>0){ a[0]=w0;a[1]=w1;a[2]=w2;a[3]=w3;a[4]=w4;a[5]=w5;a[6]=w6;a[7]=w7; }
#if LISTS==2
  asm{ FULL(w0,fk,vfF,8,0)
    MORE(w1,2)
    MORE(w2,4)
    MORE(w3,6) };
  asm{ FULL(w4,fl,vfF,8,0)
    MORE(w5,2)
    MORE(w6,4)
    MORE(w7,6) };
  if(has>0){ b[0]=w0;b[1]=w1;b[2]=w2;b[3]=w3;b[4]=w4;b[5]=w5;b[6]=w6;b[7]=w7; }
#endif
#endif
  EX4(at,outA,a[0],a[1],a[2],a[3]) EX4(at+4,outA,a[4],a[5],a[6],a[7])
#if LISTS==2
  EX4(at,outB,b[0],b[1],b[2],b[3]) EX4(at+4,outB,b[4],b[5],b[6],b[7])
#endif
#endif
}
float4 one(float x,float y)
{
  float2 uv=float2(clamp(x,Lim.x,Lim.y),clamp(y,Lim.z,Lim.w))+.5; float4 v; TF(v,uv,Pic,0,0)
#if LUMA
  if(y<Lim.z)v=v.xxxx; if(y>Lim.w)v=v.wwww;
#else
  if(y<Lim.z)v=v.xxzz; if(y>Lim.w)v=v.yyww;
#endif
  return v;
}
void border(float i:INDEX)
{
  float4 e,p; asm{ vfetch_full e,i,vfM,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini p,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=1 };
  float4 a0v=one(p.x,p.y),a1v=one(p.x+1,p.y),a2v=one(p.x+2,p.y),a3v=one(p.x+3,p.y),b0v=one(p.x,p.y+1),b1v=one(p.x+1,p.y+1),b2v=one(p.x+2,p.y+1),b3v=one(p.x+3,p.y+1);
  EX8(e.x,outP,a0v,a1v,a2v,a3v,b0v,b1v,b2v,b3v)
}
// shift: the unfiltered layout of chroma into the finished one (2 columns, 5 texel rows further, border included). One vertex = 4 columns x 2 texel
// rows of the target. List as for border. Lim: the same limits, in the target's coordinates.
void shift(float i:INDEX)
{
  float4 e,p,v[8]; asm{ vfetch_full e,i,vfM,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini p,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=1 };
#define AT(k,dx,dy) { float x=p.x+dx,y=p.y+dy; float2 uv=float2(clamp(x,Lim.x,Lim.y)-Lim.x,clamp(y,Lim.z,Lim.w)-Lim.z)+.5; float4 t; TF(t,uv,Pic,0,0) if(y<Lim.z)t=t.xxzz; if(y>Lim.w)t=t.yyww; v[k]=t; }
  AT(0,0,0) AT(1,1,0) AT(2,2,0) AT(3,3,0) AT(4,0,1) AT(5,1,1) AT(6,2,1) AT(7,3,1)
  EX8(e.x,outP,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7])
}
