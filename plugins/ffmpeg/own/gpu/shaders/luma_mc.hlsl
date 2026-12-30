// H.264 luma motion compensation, one small shader per kind of position, chosen by the CPU when it builds the lists.
//   KIND 0 whole sample   1 horizontal (a b c)   2 vertical (d h n)   3 diagonal (e g p r)
//        4 centre (j)     5 centre + horizontal half (f q)   6 centre + vertical half (i k)
//   PH   0..3 : (first row of the block) & 3, i.e. where the block starts inside a column texel
//   QX,QY 0/1/2 : KIND 1,2: 0 = half position, 1 = average with the nearer, 2 = with the farther whole sample
//                 KIND 3: QX=1/2 vertical half left/right, QY=1/2 horizontal half above/below; KIND 5: QY; KIND 6: QX
//   N    4 or 8 : block of 4x4 or 8x8 samples per vertex; 48 : 4 columns x 8 rows, written as one block of 32 bytes
//   RES  1 = add the residual   BI 1 = average with the prediction already in the target   WGT 1 = weighted
//   FINE 1 = one item per 4x4 block with its own vector (N 4), else one item per 8x8 block and list
// Input: item.hlsl. PH = (vector y >> 2) & 3, KIND and QX, QY from the fractions: the CPU sorts by them. The texel row is limited so that PH stays.
// Above and below, reference pictures carry 4 texel rows (16 lines) of repeated border.
#include "common.hlsl"
#include "item.hlsl"
#ifndef KIND
#define KIND 1
#endif
#ifndef PH
#define PH 1
#endif
#ifndef QX
#define QX 0
#endif
#ifndef QY
#define QY 0
#endif
#ifndef N
#define N 4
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
#if N==48
#undef PACK
#define PACK 1
#endif
#ifndef PACK
#define PACK 0
#endif
#ifndef LAZY
#define LAZY 0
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
 sampler2D Cur:register(s1); float4 outR:register(c0); float4 outP:register(c6); /* the same memory for blocks of 32 bytes */ float4 Lim:register(c5); // z: width + 20, w: last texel row a block may start at
float4 Zero:register(c1); // 0. Adding result*Zero to a coordinate keeps the compiler from moving all fetches to the front (fewer registers).

// four samples of one column, rows PH+r0 .. PH+r0+3 of the window
float4 col(float3 u,uniform float ox,uniform int r0)
{
  float4 v; float ya=(float)(r0/4)+0.5, yb=(float)(r0/4)+1.5;
  if(r0%4==0) TA(v,u,Ref,ox,ya)
  else if(r0%4==1){ TA(v.yzw_,u,Ref,ox,ya) TA(v.___x,u,Ref,ox,yb) }
  else if(r0%4==2){ TA(v.zw__,u,Ref,ox,ya) TA(v.__xy,u,Ref,ox,yb) }
  else { TA(v.w___,u,Ref,ox,ya) TA(v._xyz,u,Ref,ox,yb) }
  return v;
}
float4 tx(float3 u,uniform float ox,uniform float oy){ float4 v; TA(v,u,Ref,ox,oy) return v; }
float4 six(float4 a,float4 b,float4 c,float4 d,float4 e,float4 f){ return (c+d)*20+(b+e)*-5+(a+f); }
#if LAZY // nothing follows the filter: the export itself rounds half up and clamps (measured on the console)
#define HALF(v) ((v)*(1.0/32))
#define CENT(v) ((v)*(1.0/1024))
#else
#define HALF(v) clamp(floor((v)*(1.0/32)+0.5),0,MAXV)
#define CENT(v) clamp(floor((v)*(1.0/1024)+0.5),0,MAXV)
#endif
#define AVG(a,b) floor(((a)+(b))*0.5+0.5)
// six-tap filter down a column: four results from nine samples that start at component PP of t0
#define PP ((PH+2)&3)
static const float4 F0={1,0,0,0},F1={-5,1,0,0},F2={20,-5,1,0},F3={20,20,-5,1},F4={-5,20,20,-5},F5={1,-5,20,20},F6={0,1,-5,20},F7={0,0,1,-5},F8={0,0,0,1};
float4 down(float4 t0,float4 t1,float4 t2)
{
  float4 v; // written as microcode because the compiler turns the same sum into scalar pieces
#if PP==0
  asm{ mul v, t0.y, F1
    mad v, t0.z, F2, v
    mad v, t0.w, F3, v
    mad v, t1.x, F4, v
    mad v, t1.y, F5, v
    mad v, t1.z, F6, v
    mad v, t1.w, F7, v };
  v.x+=t0.x; v.w+=t2.x;
#elif PP==1
  asm{ mul v, t0.z, F1
    mad v, t0.w, F2, v
    mad v, t1.x, F3, v
    mad v, t1.y, F4, v
    mad v, t1.z, F5, v
    mad v, t1.w, F6, v
    mad v, t2.x, F7, v };
  v.x+=t0.y; v.w+=t2.y;
#elif PP==2
  asm{ mul v, t0.w, F1
    mad v, t1.x, F2, v
    mad v, t1.y, F3, v
    mad v, t1.z, F4, v
    mad v, t1.w, F5, v
    mad v, t2.x, F6, v
    mad v, t2.y, F7, v };
  v.x+=t0.z; v.w+=t2.z;
#elif PP==3
  asm{ mul v, t1.x, F1
    mad v, t1.y, F2, v
    mad v, t1.z, F3, v
    mad v, t1.w, F4, v
    mad v, t2.x, F5, v
    mad v, t2.y, F6, v
    mad v, t2.z, F7, v };
  v.x+=t0.w; v.w+=t2.w;
#endif
  return v;
}
float4 rowsOf(float4 t0,float4 t1,float4 t2,uniform int k) // rows k..k+3 of the block out of the window texels
{ float s[12]={t0.x,t0.y,t0.z,t0.w,t1.x,t1.y,t1.z,t1.w,t2.x,t2.y,t2.z,t2.w}; return float4(s[PP+2+k],s[PP+3+k],s[PP+4+k],s[PP+5+k]); }

// Prediction of four neighbouring columns; X = first column (0 or 4), T = texel row inside the block (0 or 1)
#define PT0 (PH<2?-1:0) // texel row that holds window row -2
struct Q4{float4 a,b,c,d;};
#define OX(c) (X+(c)-3.5)
#if KIND==0
Q4 pred(float3 u,uniform int X,uniform int T){ Q4 q; q.a=col(u,OX(0),PH+4*T); q.b=col(u,OX(1),PH+4*T); q.c=col(u,OX(2),PH+4*T); q.d=col(u,OX(3),PH+4*T); return q; }
#else
Q4 horizontal(float3 u,uniform int X,uniform int r,uniform int q)
{
  float4 s0=col(u,OX(-2),r),s1=col(u,OX(-1),r),s2=col(u,OX(0),r),s3=col(u,OX(1),r),s4=col(u,OX(2),r),s5=col(u,OX(3),r),s6=col(u,OX(4),r),s7=col(u,OX(5),r),s8=col(u,OX(6),r);
  Q4 o; o.a=HALF(six(s0,s1,s2,s3,s4,s5)); o.b=HALF(six(s1,s2,s3,s4,s5,s6)); o.c=HALF(six(s2,s3,s4,s5,s6,s7)); o.d=HALF(six(s3,s4,s5,s6,s7,s8));
  if(q==1){o.a=AVG(o.a,s2);o.b=AVG(o.b,s3);o.c=AVG(o.c,s4);o.d=AVG(o.d,s5);}
  if(q==2){o.a=AVG(o.a,s3);o.b=AVG(o.b,s4);o.c=AVG(o.c,s5);o.d=AVG(o.d,s6);}
  return o;
}
float4 vcol(float3 u,uniform float ox,uniform int T,uniform int q)
{
  float4 t0=tx(u,ox,PT0+T+0.5),t1=tx(u,ox,PT0+T+1.5),t2=tx(u,ox,PT0+T+2.5);
  float4 v=HALF(down(t0,t1,t2)); if(q==1)v=AVG(v,rowsOf(t0,t1,t2,0)); if(q==2)v=AVG(v,rowsOf(t0,t1,t2,1)); return v;
}
Q4 vertical(float3 u,uniform int X,uniform int T,uniform int q){ Q4 o; o.a=vcol(u,OX(0),T,q);o.b=vcol(u,OX(1),T,q);o.c=vcol(u,OX(2),T,q);o.d=vcol(u,OX(3),T,q); return o; }
#define MIX(p,q) p.a=AVG(p.a,q.a);p.b=AVG(p.b,q.b);p.c=AVG(p.c,q.c);p.d=AVG(p.d,q.d);
#if KIND==1
Q4 pred(float3 u,uniform int X,uniform int T){ return horizontal(u,X,PH+4*T,QX); }
#elif KIND==2
Q4 pred(float3 u,uniform int X,uniform int T){ return vertical(u,X,T,QY); }
#elif KIND==3
Q4 pred(float3 u,uniform int X,uniform int T){ Q4 h=horizontal(u,X,PH+4*T+(QY==2),0), v=vertical(u,X+(QX==2),T,0); MIX(h,v) return h; }
#else
// Horizontal filter first, on whole column texels (four lines per instruction, no rounding), one texel row after the other.
void lines(float3 u,uniform int X,uniform float oy,out Q4 w,out Q4 g)
{
  float4 s0=tx(u,OX(-2),oy),s1=tx(u,OX(-1),oy),s2=tx(u,OX(0),oy),s3=tx(u,OX(1),oy),s4=tx(u,OX(2),oy),s5=tx(u,OX(3),oy),s6=tx(u,OX(4),oy),s7=tx(u,OX(5),oy),s8=tx(u,OX(6),oy);
  w.a=six(s0,s1,s2,s3,s4,s5); w.b=six(s1,s2,s3,s4,s5,s6); w.c=six(s2,s3,s4,s5,s6,s7); w.d=six(s3,s4,s5,s6,s7,s8);
  if(QX==1){g.a=s2;g.b=s3;g.c=s4;g.d=s5;}else{g.a=s3;g.b=s4;g.c=s5;g.d=s6;}
}
#if KIND==5
Q4 pred(float3 u,uniform int X,uniform int T)
{
  Q4 w0,w1,w2,g0,g1,g2,o; float4 x;
  lines(u,X,PT0+T+0.5,w0,g0); u+=(w0.a+w0.b+w0.c+w0.d).xyz*Zero.xyz; lines(u,X,PT0+T+1.5,w1,g1); u+=(w1.a+w1.b+w1.c+w1.d).xyz*Zero.xyz; lines(u,X,PT0+T+2.5,w2,g2);
#define ONE(m) o.m=CENT(down(w0.m,w1.m,w2.m)); x=rowsOf(w0.m,w1.m,w2.m,QY-1); o.m=AVG(o.m,HALF(x));
  ONE(a) ONE(b) ONE(c) ONE(d)
  return o;
}
#else
// Vertical filter first, column by column: few registers, and the vertical half sample of i and k is a by-product.
float4 dcol(float3 u,uniform float ox,uniform int T){ float4 t0=tx(u,ox,PT0+T+0.5),t1=tx(u,ox,PT0+T+1.5),t2=tx(u,ox,PT0+T+2.5); return down(t0,t1,t2); }
Q4 pred(float3 u,uniform int X,uniform int T)
{
  Q4 o; float4 x;
  float4 v0=dcol(u,OX(-2),T),v1=dcol(u,OX(-1),T),v2=dcol(u,OX(0),T); u+=(v0+v1+v2).xyz*Zero.xyz;
  float4 v3=dcol(u,OX(1),T),v4=dcol(u,OX(2),T),v5=dcol(u,OX(3),T); u+=(v3+v4+v5).xyz*Zero.xyz;
  float4 v6=dcol(u,OX(4),T),v7=dcol(u,OX(5),T),v8=dcol(u,OX(6),T);
  o.a=CENT(six(v0,v1,v2,v3,v4,v5)); o.b=CENT(six(v1,v2,v3,v4,v5,v6)); o.c=CENT(six(v2,v3,v4,v5,v6,v7)); o.d=CENT(six(v3,v4,v5,v6,v7,v8));
#if KIND==6 && QX==1
  o.a=AVG(o.a,HALF(v2)); o.b=AVG(o.b,HALF(v3)); o.c=AVG(o.c,HALF(v4)); o.d=AVG(o.d,HALF(v5));
#elif KIND==6
  o.a=AVG(o.a,HALF(v3)); o.b=AVG(o.b,HALF(v4)); o.c=AVG(o.c,HALF(v5)); o.d=AVG(o.d,HALF(v6));
#endif
  return o;
}
#endif
#endif
#endif
Q4 finish(float adr,Q4 q,float res,float2 cur,float4 w,uniform int X,uniform int T)
{
#if BI
  float4 z0,z1,z2,z3; float xa=X+0.5,xb=X+1.5,xc=X+2.5,xd=X+3.5,yy=T+0.5; TF(z0,cur,Cur,xa,yy) TF(z1,cur,Cur,xb,yy) TF(z2,cur,Cur,xc,yy) TF(z3,cur,Cur,xd,yy)
#if WGT /* w: w0, w1, rounding + offset, all already divided by 2^(d+1); the offset is a whole number, so one floor serves both */
  q.a=clamp(floor(z0*w.x+(q.a*w.y+w.z)),0,MAXV);q.b=clamp(floor(z1*w.x+(q.b*w.y+w.z)),0,MAXV);q.c=clamp(floor(z2*w.x+(q.c*w.y+w.z)),0,MAXV);q.d=clamp(floor(z3*w.x+(q.d*w.y+w.z)),0,MAXV);
#else
  q.a=AVG(q.a,z0);q.b=AVG(q.b,z1);q.c=AVG(q.c,z2);q.d=AVG(q.d,z3);
#endif
#elif WGT
  q.a=clamp(floor(q.a*w.x+w.z),0,MAXV);q.b=clamp(floor(q.b*w.x+w.z),0,MAXV);q.c=clamp(floor(q.c*w.x+w.z),0,MAXV);q.d=clamp(floor(q.d*w.x+w.z),0,MAXV);
#endif
#if RES
  float4 e0x,e1x,e2x,e3x; float ri=res*0.25+X*0.5+T;
  asm{ vfetch_full e0x,ri,vfD,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8
       vfetch_mini e1x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2
       vfetch_mini e2x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4
       vfetch_mini e3x,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 };
  q.a=OUTCLIP(q.a+e0x);q.b=OUTCLIP(q.b+e1x);q.c=OUTCLIP(q.c+e2x);q.d=OUTCLIP(q.d+e3x);
#endif
#if !PACK
  adr+=X/4*STEPX+T*STEPY;
  PIECE(adr,outR,q.a,q.b,q.c,q.d)
#endif
  return q;
}
void main(float i:INDEX)
{
#if FINE
  float it=i, cx=0, cy=0;
#elif N==4
  float it=floor(i*.25), g=i-4*it, cx=floor(g*.5), cy=g-2*cx;
#elif N==48
  float it=floor(i*.5), cx=i-2*it, cy=0;
#else
  float it=i, cx=0, cy=0;
#endif
  float4 p=0,w=0; Item t=item(it);
#if FINE
  cy=floor(t.sub*.5); cx=t.sub-2*cy;
#endif
  p.x=clamp(t.xy.x+cx*4+floor(t.mv.x*.25),-30,Lim.z)+4;
#if FINE
  p.y=clamp(t.xy.y+cy+floor(t.mv.y*.0625),0,Lim.w);
#else
  p.y=clamp(t.xy.y+floor(t.mv.y*.0625),0,Lim.w)+cy;
#endif
  float4 d={t.element+cx*STEPX+cy*STEPY,t.block*16+cx*8+cy*4,0,0}, tw={t.xy.x+cx*4,t.xy.y+cy,0,0};
#if WGT
  float wn=t.weight; asm{ vfetch_full w,wn,vfW,DataFormat=FMT_32_32_32_32_FLOAT,Stride=12,PrefetchCount=4 };
#endif
#if N==48
#define CL4(q) q.a=clamp(q.a,0,MAXV);q.b=clamp(q.b,0,MAXV);q.c=clamp(q.c,0,MAXV);q.d=clamp(q.d,0,MAXV);
  Q4 g0=finish(d.x,pred(p.xyz,0,0),d.y,tw.xy,w,0,0),g1=finish(d.x,pred(p.xyz,0,1),d.y,tw.xy,w,0,1);
#if RES
  CL4(g0) CL4(g1)
#endif
  EX8(d.x,outP,g0.a,g0.b,g0.c,g0.d,g1.a,g1.b,g1.c,g1.d)
#elif PACK // N 8
#define CL(q) q.a=clamp(q.a,0,MAXV);q.b=clamp(q.b,0,MAXV);q.c=clamp(q.c,0,MAXV);q.d=clamp(q.d,0,MAXV);
  Q4 g0=finish(d.x,pred(p.xyz,0,0),d.y,tw.xy,w,0,0),g1=finish(d.x,pred(p.xyz,0,1),d.y,tw.xy,w,0,1);
#if RES
  CL(g0) CL(g1)
#endif
  EX8(d.x,outP,g0.a,g0.b,g0.c,g0.d,g1.a,g1.b,g1.c,g1.d)
  g0=finish(d.x,pred(p.xyz,4,0),d.y,tw.xy,w,4,0);g1=finish(d.x,pred(p.xyz,4,1),d.y,tw.xy,w,4,1);
#if RES
  CL(g0) CL(g1)
#endif
  float ad=d.x+STEPX;
  EX8(ad,outP,g0.a,g0.b,g0.c,g0.d,g1.a,g1.b,g1.c,g1.d)
#else
  finish(d.x,pred(p.xyz,0,0),d.y,tw.xy,w,0,0);
#if N==8
  finish(d.x,pred(p.xyz,4,0),d.y,tw.xy,w,4,0);
  finish(d.x,pred(p.xyz,0,1),d.y,tw.xy,w,0,1);
  finish(d.x,pred(p.xyz,4,1),d.y,tw.xy,w,4,1);
#endif
#endif
}
