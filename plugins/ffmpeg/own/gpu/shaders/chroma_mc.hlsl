// H.264 chroma motion compensation, 4:2:0, Cb and Cr together: one vertex = the 4x4 samples of both planes that belong
// to one 8x8 luma block (one vector). Texel = (Cb row 2j, Cb row 2j+1, Cr row 2j, Cr row 2j+1). PH = first row & 1.
// Input: item.hlsl, the same items as for luma. FINE: 2x2 samples of both planes per item.
#include "common.hlsl"
#define FLAG
#include "item.hlsl"
#ifndef PH
#define PH 0
#endif
#ifndef RES
#define RES 0
#endif
#ifndef BI
#define BI 0
#endif
#ifndef WGT
#define WGT 0
#endif
 sampler vfD:register(vf1); sampler vfW:register(vf2);
#ifndef PACK
#define PACK 0
#endif
#ifndef REF2D
#define REF2D 0
#endif
#if REF2D
#undef TA
#define TA TF
sampler2D Ref:register(s0);
#else
sampler3D Ref:register(s0);
#endif

sampler2D Cur:register(s1); float4 outR:register(c0); float4 Lim:register(c5); // x: element where the chroma residual starts; y: FIELD: added to the vector's y, z: width of luma + 20, w: last texel row a block may start at
// one column: two texel rows of the vertically interpolated block (unrounded, weight 8)
#ifdef FIELD // field pictures: the phase is not known before (the vector is changed between fields of different parity), so four weights instead of three
#define MOREW ,float4 wd
#else
#define MOREW
#endif
void vcol(float3 u,uniform float ox,float4 wa,float4 wb,float4 wc MOREW,out float4 r0x,out float4 r1x)
{
  float4 t0,t1,t2; TA(t0,u,Ref,ox,0.5) TA(t1,u,Ref,ox,1.5) TA(t2,u,Ref,ox,2.5)
#ifdef FIELD
  r0x=t0*wa+t0.yyww*wb+t1.xxzz*wc+t1.yyww*wd; r1x=t1*wa+t1.yyww*wb+t2.xxzz*wc+t2.yyww*wd;
#elif PH==0
  r0x=t0*wa+t0.yyww*wb+t1.xxzz*wc; r1x=t1*wa+t1.yyww*wb+t2.xxzz*wc;
#else
  r0x=t0.yyww*wb+t1.xxzz*wa+t1.yyww*wc; r1x=t1.yyww*wb+t2.xxzz*wa+t2.yyww*wc;
#endif
}
#define EX2(adr,strm,a,b) { float4 e_a=a; float4 e_b=b; float e_i=adr; asm{ alloc export=2 \
 mad eA, e_i, K01, strm \
 mov eM0, e_a \
 mov eM1, e_b }; }
void main(float i:INDEX)
{
  Item t=item(i); float4 p=0,f=0,tw,d;
#ifdef FIELD
  t.mv.y+=Lim.y;
#endif
  float kx=0,ky=0;
#if FINE
  ky=floor(t.sub*.5); kx=t.sub-2*ky;
#endif
  p.x=floor(t.mv.x*.125); f.x=t.mv.x-8*p.x; p.x=clamp(t.xy.x+kx*2+p.x,-16,Lim.z*.5)+2; // finished chroma pictures are shifted by 2 columns and 1 texel row, with 4 rows of border
  f.y=t.mv.y-8*floor(t.mv.y*.125); p.y=clamp(t.xy.y+ky+floor(t.mv.y*.0625)+4,0,Lim.w)+1;
  d=float4(t.element+kx*HALFX+ky*STEPY,Lim.x+t.block*8,0,0); tw=float4(t.xy.x+kx*2,t.xy.y+ky,t.weight,0);
  float b=f.y, bi=8-b, a=f.x, ai=8-a;
#ifdef FIELD
  float ph=floor(t.mv.y*.125)-2*floor(t.mv.y*.0625); float4 wa=ph>0?0:bi, wb=ph>0?float4(bi,0,bi,0):float4(b,0,b,0), wc=ph>0?float4(b,bi,b,bi):float4(0,b,0,b), wd=ph>0?float4(0,b,0,b):0;
#define WS wa,wb,wc,wd
#elif PH==0
  float4 wa=bi, wb={b,0,b,0}, wc={0,b,0,b};        // row k*(8-b) + row k+1 * b
#else
  float4 wb={bi,0,bi,0}, wa={b,bi,b,bi}, wc={0,b,0,b};
#endif
#ifndef WS
#define WS wa,wb,wc
#endif
  a*=1.0/64; ai*=1.0/64;
  float4 x0,x1,x2,x3,x4,y0,y1,y2,y3,y4;
#if FINE
  vcol(p.xyz,0.5,WS,x0,y0); vcol(p.xyz,1.5,WS,x1,y1); vcol(p.xyz,2.5,WS,x2,y2); x3=x4=y3=y4=0;
#else
  vcol(p.xyz,0.5,WS,x0,y0); vcol(p.xyz,1.5,WS,x1,y1); vcol(p.xyz,2.5,WS,x2,y2); vcol(p.xyz,3.5,WS,x3,y3); vcol(p.xyz,4.5,WS,x4,y4);
#endif
#define H(r,s) r=floor(r*ai+(s*a+.5));
  H(x0,x1)H(x1,x2)H(x2,x3)H(x3,x4)H(y0,y1)H(y1,y2)H(y2,y3)H(y3,y4)
#if WGT
  float4 wu,wo; asm{ vfetch_full wu,tw.z,vfW,DataFormat=FMT_32_32_32_32_FLOAT,Stride=12,Offset=4,PrefetchCount=8 // w0 U, w1 U, w0 V, w1 V, divided by 2^(d+1)
    vfetch_mini wo,DataFormat=FMT_32_32_FLOAT,Offset=8 };                                              // rounding + offset U, V
#endif
#if BI
  float4 z; float2 cu=tw.xy;
#if WGT
#define B(r,ox,oy) TF(z,cu,Cur,ox,oy) r=clamp(floor(z*wu.xxzz+(r*wu.yyww+wo.xxyy)),0,MAXV);
#else
#define B(r,ox,oy) TF(z,cu,Cur,ox,oy) r=floor((r+z)*.5+.5);
#endif
#if FINE
  B(x0,0.5,0.5)B(x1,1.5,0.5)
#else
  B(x0,0.5,0.5)B(x1,1.5,0.5)B(x2,2.5,0.5)B(x3,3.5,0.5)B(y0,0.5,1.5)B(y1,1.5,1.5)B(y2,2.5,1.5)B(y3,3.5,1.5)
#endif
#elif WGT
#define B(r) r=clamp(floor(r*wu.xxzz+wo.xxyy),0,MAXV);
  B(x0)B(x1)B(x2)B(x3)B(y0)B(y1)B(y2)B(y3)
#endif
#if RES
  float4 e0x,e1x,e2x,e3x; float ri=d.y*.25,rj=ri+1;
#define GR(ix) asm{ vfetch_full e0x,ix,vfD,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8 \
  vfetch_mini e1x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2 \
  vfetch_mini e2x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4 \
  vfetch_mini e3x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 };
#if FINE
  float4 c0k=x0,c1k=x1,s0r,s1r,s2r,s3r; GR(ri) e0x*=t.flag;e1x*=t.flag;e2x*=t.flag;e3x*=t.flag; s0r=e0x;s1r=e1x;s2r=e2x;s3r=e3x; GR(rj) e0x*=t.flag;e1x*=t.flag;e2x*=t.flag;e3x*=t.flag;
#else
#define FL e0x*=t.flag;e1x*=t.flag;e2x*=t.flag;e3x*=t.flag;
  GR(ri) FL x0=OUTCLIP(x0+e0x);x1=OUTCLIP(x1+e1x);x2=OUTCLIP(x2+e2x);x3=OUTCLIP(x3+e3x);
  GR(rj) FL y0=OUTCLIP(y0+e0x);y1=OUTCLIP(y1+e1x);y2=OUTCLIP(y2+e2x);y3=OUTCLIP(y3+e3x);
#endif
#endif
#if FINE // two columns, two lines of both planes
#if RES
  { float4 r0x=ky>0?e0x:s0r, r1x=ky>0?e1x:s1r, r2x=ky>0?e2x:s2r, r3x=ky>0?e3x:s3r; x0=c0k+(kx>0?r2x:r0x); x1=c1k+(kx>0?r3x:r1x); }
#endif
  EX2(d.x,outR,x0,x1)
#elif PACK // one block of 32 bytes
#if RES
#define CL(v) v=clamp(v,0,MAXV);
  CL(x0)CL(x1)CL(x2)CL(x3)CL(y0)CL(y1)CL(y2)CL(y3)
#endif
  EX8(d.x,outR,x0,x1,x2,x3,y0,y1,y2,y3)
#else
  EX4(d.x,outR,x0,x1,x2,x3) EX4(d.x+STEPY,outR,y0,y1,y2,y3)
#endif
}
