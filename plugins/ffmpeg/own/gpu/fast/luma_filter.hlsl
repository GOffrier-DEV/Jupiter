// H.264 luma loop filter in FIVE whole-picture passes instead of a wavefront of 2*(W+H-1) steps.
// Every float4 is one sample position of FOUR parallel lines, so one instruction does the work of four.
//
// Why no wavefront: with bS 1..3 the filter changes q1 without looking at p2. The chain from edge to edge
// therefore ends after at most two edges inside a macroblock and never crosses one.
// test/lf_model.js checks this on random pictures, test/lf_test.js checks these shaders.
//
//   far     4 vertices/MB : vertical edge 3, columns 8..15 of four rows          R    -> S
//   corner  1 vertex  /MB : horizontal edge 3 at columns 12..15, then the next
//                           MB's left edge, rows 12..15                          P    -> P, S
//   strip   1 vertex  /MB : horizontal edges 0..2 at columns 12..15, then the
//                           next MB's left edge, rows 0..11                      P    -> F, S
//   vert    4 vertices/MB : vertical edges 1 and 2, columns 0..11                R, S -> S
//   horzT, horzB  3+3     : horizontal edges, columns 0..11, rows -4..3 and 4..11   S -> F
// R = unfiltered picture, S = scratch picture, F = finished picture, all in the column-texel layout.
// P = packed columns, one MB after the other, read with vertex fetches: part A (columns 12..15 after far, 64 bytes per MB), part L
// (unfiltered columns 0..3, 64 bytes per MB), part C (results of corner, 32 bytes per MB). One extra MB slot at the end for "outside".
// corner and strip also run for a virtual column x = -1; strip and horzT for a virtual row y = H (all edges off,
// targets outside the picture go to a dummy address).
//
// List (vf0), 12 dwords per MB: s16 x, y | parameter index of the MB, of the MB above | offsets of its four 8x8 blocks
//   | offsets of the two lower 8x8 blocks of the MB above | of the two left 8x8 blocks of the next MB | its parameter index
// Parameters (vf1), 16 dwords per MB: direction (0 vertical edges, 1 horizontal) * 8 + segment * 2:
//   tc0 + 1 of edges 0..3 (bytes, 0 = off) | alpha, beta inner, alpha, beta edge 0  (8 bit scale)
// T8 = 1: all macroblocks touched have the 8x8 transform. STV / STH = 1: the left / top MB edge is strong (bS 4) in the whole
// draw, 0: in none (the CPU sorts the lists).
#include "common.hlsl"
#ifndef T8
#define T8 0
#endif
#ifndef STV
#define STV 0
#endif
#ifndef STH
#define STH 0
#endif
sampler vfL:register(vf0); sampler vfP:register(vf1); sampler vfC:register(vf2);
sampler2D R:register(s0); sampler2D S:register(s1);
float4 outF:register(c0); float4 outS:register(c1);
float4 outP:register(c3); float4 Part:register(c4); // Part.x, .y: element offsets of the parts L and C
float4 Zero:register(c2); // 0: ties later fetches to earlier results, so that the compiler does not load everything first (registers)
#define AFTER(uv,v) uv+=(v##0+v##1+v##2+v##3).xy*Zero.xy;
// Which macroblock: list (vf3) of u16 numbers of vf0's entries, two per dword, sorted by the CPU
sampler vfN:register(vf3);
float which(float n){ float id=floor(n*.5); float4 h; asm{ vfetch_full h,id,vfN,DataFormat=FMT_16_16,NumFormat=integer,Stride=1,PrefetchCount=1 }; return n-2*id>.5?h.x:h.y; }
struct Entry{float4 xy,pi,A8,UN,nx;};
Entry fetchList(float i){Entry e; float4 v0,v1,v2,v3,v4; asm{vfetch_full v0,i,vfL,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=12,PrefetchCount=8
  vfetch_mini v1,DataFormat=FMT_32_32,NumFormat=integer,Offset=1
  vfetch_mini v2,DataFormat=FMT_32_32_32_32,NumFormat=integer,Offset=3
  vfetch_full v3,i,vfL,DataFormat=FMT_32_32_32_32,NumFormat=integer,Stride=12,Offset=7,PrefetchCount=5
  vfetch_mini v4,DataFormat=FMT_32,NumFormat=integer,Offset=11}; e.xy=v0;e.pi=v1;e.A8=v2;e.UN=v3;e.nx=v4; return e;}
// short form for the passes that need only their own MB
Entry fetchOwn(float i){Entry e; float4 v0,v1,v2; asm{vfetch_full v0,i,vfL,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=12,PrefetchCount=8
  vfetch_mini v1,DataFormat=FMT_32_32,NumFormat=integer,Offset=1
  vfetch_mini v2,DataFormat=FMT_32_32_32_32,NumFormat=integer,Offset=3}; e.xy=v0;e.pi=v1;e.A8=v2;e.UN=0;e.nx=0; return e;}
struct Par{float4 tc,ab;};
Par fetchPar(float mb,uniform int dir,float seg){Par o; float4 v0,v1; float a=mb*8+dir*4+seg; asm{vfetch_full v0,a,vfP,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=2,PrefetchCount=2
  vfetch_mini v1,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=1}; o.tc=v0-1; o.ab=v1*SCL; return o;}

// bS 1..3; tc < 0 switches the edge off through alpha
void normalEdge(float4 A2,inout float4 A1,inout float4 A0,inout float4 B0,inout float4 B1,float4 B2,float al,float be,float tc)
{
  al=tc<0?0:al; tc*=SCL;
  float4 d0=A0-B0;
  float4 on=(abs(d0)<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be);
  float4 ap=abs(A2-A0)<be, aq=abs(B2-B0)<be;
  float4 t=(tc+ap+aq)*on;
  float4 d=min(max(floor((A1-B1)*.125-d0*.5+.5),-t),t);
  float4 av=floor((A0+B0)*.5+.5);
  float4 tp=tc*on, tq=tp*aq; tp*=ap;
  A1+=min(max(floor((av+A2)*.5-A1),-tp),tp);
  B1+=min(max(floor((av+B2)*.5-B1),-tq),tq);
  A0+=d; B0-=d;
#if BITS>8
  A0=clamp(A0,0,MAXV); B0=clamp(B0,0,MAXV);
#endif
}
// only the new q1; needs no p2
float4 normalQ1(float4 A1,float4 A0,float4 B0,float4 B1,float4 B2,float al,float be,float tc)
{
  al=tc<0?0:al; tc*=SCL;
  float4 tq=tc*(abs(A0-B0)<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be)*(abs(B2-B0)<be);
  return B1+min(max(floor((floor((A0+B0)*.5+.5)+B2)*.5-B1),-tq),tq);
}
// bS 4, one side: near samples a0..a3, far samples b0, b1
void strongSide(inout float4 A0,inout float4 A1,inout float4 A2,float4 A3,float4 B0,float4 B1,float4 on,float4 sm,float be)
{
  float4 s=A0+B0, f=sm*(abs(A2-A0)<be);
  float4 t=A2+A1+s;
  float4 n0=floor((t+A1+s+B1)*.125+.5), n1=floor(t*.25+.5), n2=floor((2*(A3+A2)+t)*.125+.5), w0=floor((2*A1+A0+B1)*.25+.5);
  A0=f>0?n0:(on>0?w0:A0); A1=f>0?n1:A1; A2=f>0?n2:A2;
}
#define STRONGMASK float4 d0=abs(A0-B0), on=(d0<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be), sm=on*(d0<floor(al*.25)+2);
void strongEdge(float4 A3,inout float4 A2,inout float4 A1,inout float4 A0,inout float4 B0,inout float4 B1,inout float4 B2,float4 B3,float al,float be)
{
  STRONGMASK float4 a0x=A0,a1x=A1;
  strongSide(A0,A1,A2,A3,B0,B1,on,sm,be); strongSide(B0,B1,B2,B3,a0x,a1x,on,sm,be);
}
void strongQ(float4 A1,float4 A0,inout float4 B0,inout float4 B1,inout float4 B2,float4 B3,float al,float be)
{ STRONGMASK strongSide(B0,B1,B2,B3,A0,A1,on,sm,be); }
#define EDGE0(ST,a3,a2,a1,a0,b0,b1,b2,b3,ab,tc) { if(ST) strongEdge(a3,a2,a1,a0,b0,b1,b2,b3,ab.z,ab.w); else normalEdge(a2,a1,a0,b0,b1,b2,ab.z,ab.w,tc); }
#define CLIP8(v) v=clamp(v,0,MAXV)  /* where a value is read again */
void tr4(inout float4 a,inout float4 b,inout float4 c,inout float4 d){ float4x4 m={a,b,c,d}; m=transpose(m); a=m[0];b=m[1];c=m[2];d=m[3]; }
void get4(float2 uv,uniform sampler2D s,uniform float ox,uniform float oy,out float4 ka,out float4 kb,out float4 kc,out float4 kd)
{ float xa=ox+0.5,xb=ox+1.5,xc=ox+2.5,xd=ox+3.5,ya=oy+0.5; TF(ka,uv,s,xa,ya) TF(kb,uv,s,xb,ya) TF(kc,uv,s,xc,ya) TF(kd,uv,s,xd,ya) }
#define GET4(v,uv,s,x,y) get4(uv,s,x,y,v##0,v##1,v##2,v##3);

// 32 or 16 bytes of the packed columns, i = number of the first element (macros: as functions they crash fxc)
#define PK4(i,v) { float ix=i; float4 h0,h1,h2,h3; asm{ \
 vfetch_full h0,ix,vfC,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
 vfetch_mini h1,DataFormat=SFMT,NumFormat=integer,Offset=SD1 \
 vfetch_mini h2,DataFormat=SFMT,NumFormat=integer,Offset=SD2 \
 vfetch_mini h3,DataFormat=SFMT,NumFormat=integer,Offset=SD3 \
 }; v##0=h0;v##1=h1;v##2=h2;v##3=h3; }
void far(float i:INDEX)
{
  float n=floor(i*.25), g=i-4*n; Entry e=fetchOwn(which(n)); Par p=fetchPar(e.pi.x,0,g);
  float2 uv=float2(e.xy.x*16+8,e.xy.y*4+g), ul=uv-float2(8,0);
  float4 x0,x1,x2,x3,y0,y1,y2,y3,l0,l1,l2,l3; GET4(x,uv,R,0,0) GET4(y,uv,R,4,0) GET4(l,ul,R,0,0)
#if !T8
  float4 v2,v3; TF(v2,uv,R,-1.5,0.5) TF(v3,uv,R,-0.5,0.5)
  float4 q=normalQ1(v2,v3,x0,x1,x2,p.ab.x,p.ab.y,p.tc.z);
  normalEdge(q,x2,x3,y0,y1,y2,p.ab.x,p.ab.y,p.tc.w); CLIP8(y0);
#endif
  float r=floor(g*.5); float a=(r>0?e.A8.w:e.A8.y)+(g-2*r)*STEPY, k=e.pi.x*16+g*4;
  PIECE(a,outS,x0,x1,x2,x3) EX4(k,outP,y0,y1,y2,y3) EX4(k+Part.x,outP,l0,l1,l2,l3)
}
void corner(float i:INDEX)
{
  Entry e=fetchList(which(i)); Par h=fetchPar(e.pi.x,1,3), v=fetchPar(e.nx.x,0,3);
  float4 y0,y1,y2,y3,z0,z1,z2,z3,n0,n1,n2,n3; float ky=e.pi.x*16+8, kz=ky+4, kn=e.nx.x*16+12+Part.x, kc=e.pi.x*8+Part.y;
  PK4(ky,y) PK4(kz,z) PK4(kn,n)
#if !T8
  float4 x0,x1,x2,x3; float kx=ky-4; PK4(kx,x)
  float4 x6={x0.z,x1.z,x2.z,x3.z}, x7={x0.w,x1.w,x2.w,x3.w};
  tr4(y0,y1,y2,y3); tr4(z0,z1,z2,z3);
  y1=normalQ1(x6,x7,y0,y1,y2,h.ab.x,h.ab.y,h.tc.z);
  normalEdge(y1,y2,y3,z0,z1,z2,h.ab.x,h.ab.y,h.tc.w);
  tr4(z0,z1,z2,z3); CLIP8(z0);CLIP8(z1);CLIP8(z2);CLIP8(z3);
#endif
  EDGE0(STV,z0,z1,z2,z3,n0,n1,n2,n3,v.ab,v.tc.x)
#if !T8
  EX4(kc+4,outP,y2,y3,y2,y3) // rows 10 and 11 after edge 3, for strip()
#endif
  EX4(kc,outP,z0,z1,z2,z3) PIECE(e.UN.w+STEPY,outS,n0,n1,n2,n3)
}
// LEFT crosses four finished lines with the next MB's left edge and writes both sides. TIE makes the next loads wait for the last results
// (registers).
#define TIE(ix,v) ix+=(v##0+v##1+v##2+v##3).x*Zero.x;
#define LEFT(w,k,A,N) { float4 n0,n1,n2,n3; TIE(kl,w) float kq=kl+k*4; PK4(kq,n) tr4(w##0,w##1,w##2,w##3); CLIP8(w##0);CLIP8(w##1);CLIP8(w##2);CLIP8(w##3); Par v=fetchPar(e.nx.x,0,k); \
  EDGE0(STV,w##0,w##1,w##2,w##3,n0,n1,n2,n3,v.ab,v.tc.x) PIECE(A,outF,w##0,w##1,w##2,w##3) PIECE(N,outS,n0,n1,n2,n3) }
void strip(float i:INDEX)
{
  Entry e=fetchList(which(i)); Par h=fetchPar(e.pi.x,1,3);
  float ka=e.pi.x*16, kd=e.pi.y*8+Part.y, kl=e.nx.x*16+Part.x, kc=e.pi.x*8+Part.y+4;
  float4 d0,d1,d2,d3,x0,x1,x2,x3,y0,y1,y2,y3,w0,w1,w2,w3; PK4(kd,d) PK4(ka,x)
  tr4(d0,d1,d2,d3); tr4(x0,x1,x2,x3);
  EDGE0(STH,d0,d1,d2,d3,x0,x1,x2,x3,h.ab,h.tc.x)
  tr4(d0,d1,d2,d3); PIECE(e.UN.y+STEPX+STEPY,outF,d0,d1,d2,d3)
  TIE(ka,d) float kb=ka+4; PK4(kb,y) tr4(y0,y1,y2,y3);
#if !T8
  normalEdge(x1,x2,x3,y0,y1,y2,h.ab.x,h.ab.y,h.tc.y);
#endif
  LEFT(x,0,e.A8.y+STEPX,e.UN.z)
  TIE(ka,x) kb=ka+8; PK4(kb,w) tr4(w0,w1,w2,w3);
  normalEdge(y1,y2,y3,w0,w1,w2,h.ab.x,h.ab.y,h.tc.z);
  LEFT(y,1,e.A8.y+STEPX+STEPY,e.UN.z+STEPY)
#if !T8 /* rows 10 and 11 after edge 3 were computed by corner() */
  { TIE(kc,y) float4 m0,m1,m2,m3; PK4(kc,m) w2=m0; w3=m1; }
#endif
  LEFT(w,2,e.A8.w+STEPX,e.UN.w)
}
void vert(float i:INDEX)
{
  float n=floor(i*.25), g=i-4*n; Entry e=fetchOwn(which(n));
  float2 uv=float2(e.xy.x*16,e.xy.y*4+g), uw=uv+float2(8,0);
  float4 x0,x1,x2,x3,y0,y1,y2,y3,z0,z1,z2,z3; GET4(x,uv,S,0,0) GET4(y,uv,R,4,0)
#if T8
  GET4(z,uw,S,0,0)
#else
  TF(z0,uw,R,0.5,0.5) TF(z1,uw,R,1.5,0.5) TF(z2,uw,R,2.5,0.5)
#endif
  Par p=fetchPar(e.pi.x,0,g);
#if !T8
  normalEdge(x1,x2,x3,y0,y1,y2,p.ab.x,p.ab.y,p.tc.y);
#endif
  normalEdge(y1,y2,y3,z0,z1,z2,p.ab.x,p.ab.y,p.tc.z);
#if !T8
  TF(z2,uw,S,2.5,0.5) TF(z3,uw,S,3.5,0.5) // edge 3's side, done by far()
#endif
  float r=floor(g*.5), q=(g-2*r)*STEPY; float2 a=(r>0?e.A8.zw:e.A8.xy)+q;
  PIECE(a.x,outS,x0,x1,x2,x3) PIECE(a.x+STEPX,outS,y0,y1,y2,y3) PIECE(a.y,outS,z0,z1,z2,z3)
}
#define THREE float n=floor(i*(1.0/3)+.1), g=i-3*n; Entry e=fetchList(which(n)); float2 uv=float2(e.xy.x*16+g*4,e.xy.y*4); Par p=fetchPar(e.pi.x,1,g);
void horzT(float i:INDEX) // rows -4..3
{
  THREE
  float4 a0x,a1x,b0,b1,b2,b3,d0,d1,d2,d3,x0,x1,x2,x3,y0,y1,y2,y3; GET4(d,uv,S,0,-1) tr4(d0,d1,d2,d3);
#if !T8
  Par u=fetchPar(e.pi.y,1,g);
  GET4(b,uv,S,0,-3) float4 a6={b0.z,b1.z,b2.z,b3.z}, a7={b0.w,b1.w,b2.w,b3.w}; GET4(b,uv,S,0,-2) tr4(b0,b1,b2,b3);
  b1=normalQ1(a6,a7,b0,b1,b2,u.ab.x,u.ab.y,u.tc.z);
  normalEdge(b1,b2,b3,d0,d1,d2,u.ab.x,u.ab.y,u.tc.w); CLIP8(d0); AFTER(uv,d)
#endif
  GET4(x,uv,S,0,0) tr4(x0,x1,x2,x3);
  EDGE0(STH,d0,d1,d2,d3,x0,x1,x2,x3,p.ab,p.tc.x)
#if !T8
  GET4(y,uv,S,0,1) y3=float4(y0.z,y1.z,y2.z,y3.z); float4 r4={y0.x,y1.x,y2.x,0}, r5={y0.y,y1.y,y2.y,0}; // r4.w, r5.w follow
  { float4 t; TF(t,uv,S,3.5,1.5) r4.w=t.x; r5.w=t.y; }
  normalEdge(x1,x2,x3,r4,r5,y3,p.ab.x,p.ab.y,p.tc.y);
#endif
  tr4(d0,d1,d2,d3); tr4(x0,x1,x2,x3);
  float o=(g==1?STEPX:0);
  PIECE((g>1?e.UN.y:e.UN.x)+STEPY+o,outF,d0,d1,d2,d3) PIECE((g>1?e.A8.y:e.A8.x)+o,outF,x0,x1,x2,x3)
}
void horzB(float i:INDEX) // rows 4..11
{
  THREE
  float4 d0,d1,d2,d3,x0,x1,x2,x3,y0,y1,y2,y3,z0,z1,z2,z3; GET4(y,uv,S,0,1) tr4(y0,y1,y2,y3);
#if !T8
  GET4(d,uv,S,0,-1) float4 a14={d0.z,d1.z,d2.z,d3.z}, a15={d0.w,d1.w,d2.w,d3.w}; GET4(x,uv,S,0,0) tr4(x0,x1,x2,x3);
#if STH
  strongQ(a14,a15,x0,x1,x2,x3,p.ab.z,p.ab.w);
#else
  x1=normalQ1(a14,a15,x0,x1,x2,p.ab.z,p.ab.w,p.tc.x);
#endif
  normalEdge(x1,x2,x3,y0,y1,y2,p.ab.x,p.ab.y,p.tc.y); AFTER(uv,x)
#endif
  GET4(z,uv,S,0,2) tr4(z0,z1,z2,z3);
  normalEdge(y1,y2,y3,z0,z1,z2,p.ab.x,p.ab.y,p.tc.z);
#if !T8
  { float4 w0,w1,w2,w3; GET4(w,uv,S,0,3) float4 r12={w0.x,w1.x,w2.x,w3.x}, r13={w0.y,w1.y,w2.y,w3.y}, r14={w0.z,w1.z,w2.z,w3.z}; normalEdge(z1,z2,z3,r12,r13,r14,p.ab.x,p.ab.y,p.tc.w); }
#endif
  tr4(y0,y1,y2,y3); tr4(z0,z1,z2,z3);
  float o=(g==1?STEPX:0); float2 a=(g>1?e.A8.yw:e.A8.xz)+o;
  PIECE(a.x+STEPY,outF,y0,y1,y2,y3) PIECE(a.y,outF,z0,z1,z2,z3)
}
