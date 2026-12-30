// Loop filter in the order of the standard (8.7): one anti-diagonal of macroblocks (x + 2 y) after the other, first the vertical, then the
// horizontal edges of its macroblocks. Works in packed buffers read by vertex fetches, 64 elements per macroblock for luma, 32 for chroma:
//   luma    element 16 * (8x8 block) + 8 * (right four columns) + 4 * (lower four rows) + column; one element = 4 rows of one column
//   chroma  element 8 * (quarter) + 4 * (lower texel row) + column; one element = Cb line 2j, 2j+1, Cr line 2j, 2j+1
// pack: picture -> packed (vertex = 8x8 block, luma, or quarter, chroma). place.hlsl brings the result into the finished picture.
// Lists (vf0): u32 macroblocks sorted by diagonal, made once. Parameters (vf1 luma, vf2 chroma), information (vf3): see params.hlsl, first bytes of
// a macroblock's record = mode of its left and its upper edge, 0 = off, 4 = strong. A neighbour that is not filtered is replaced by a waste place.
#include "common.hlsl"
sampler vfL:register(vf0); sampler vfP:register(vf1); sampler vfQ:register(vf2); sampler vfI:register(vf3); sampler vfY:register(vf4); sampler vfC:register(vf5); sampler vfB:register(vf6);
sampler2D Pic:register(s0); float4 outY:register(c0); float4 outC:register(c1); float4 Size:register(c2); // x: macroblocks per row, y: number of the waste macroblock, z: 0
#define FOURB(a,b,c,d,s,ix) { float iz=ix; float4 h0,h1,h2,h3; asm{ vfetch_full h0,iz,s,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
  vfetch_mini h1,DataFormat=SFMT,NumFormat=integer,Offset=SD1 \
  vfetch_mini h2,DataFormat=SFMT,NumFormat=integer,Offset=SD2 \
  vfetch_mini h3,DataFormat=SFMT,NumFormat=integer,Offset=SD3 }; a=h0;b=h1;c=h2;d=h3; }
#define CL4(a,b,c,d) a=clamp(a,0,MAXV);b=clamp(b,0,MAXV);c=clamp(c,0,MAXV);d=clamp(d,0,MAXV);
void tr4(inout float4 a,inout float4 b,inout float4 c,inout float4 d){ float4x4 m={a,b,c,d}; m=transpose(m); a=m[0];b=m[1];c=m[2];d=m[3]; }
#ifndef LSTEP /* dwords per entry of the list */
#define LSTEP 1
#endif
float macroblock(float n){ float4 h; asm{ vfetch_full h,n,vfL,DataFormat=FMT_32,NumFormat=integer,Stride=LSTEP,PrefetchCount=1 }; return h.x; }
float4 modes(float m){ float4 h; asm{ vfetch_full h,m,vfI,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,PrefetchCount=1 }; return h; }
// bS 1..3, t0 = tc0 + 1 or 0 = off
void normalEdge(float4 A2,inout float4 A1,inout float4 A0,inout float4 B0,inout float4 B1,float4 B2,float al,float be,float t0)
{
  al*=SCL; be*=SCL; float4 on=(abs(A0-B0)<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be)*(t0>0), ap=abs(A2-A0)<be, aq=abs(B2-B0)<be; float tc=(t0-1)*SCL;
  float4 t=(tc+ap+aq)*on, d=min(max(floor((A1-B1)*.125-(A0-B0)*.5+.5),-t),t), av=floor((A0+B0)*.5+.5), tp=tc*on*ap, tq=tc*on*aq;
  A1+=min(max(floor((av+A2)*.5-A1),-tp),tp); B1+=min(max(floor((av+B2)*.5-B1),-tq),tq); A0=clamp(A0+d,0,MAXV); B0=clamp(B0-d,0,MAXV);
}
void outerEdge(float4 A3,inout float4 A2,inout float4 A1,inout float4 A0,inout float4 B0,inout float4 B1,inout float4 B2,float4 B3,float al,float be,float t0,float strong)
{
  float4 a1n=A1,a0n=A0,b0n=B0,b1n=B1; normalEdge(A2,a1n,a0n,b0n,b1n,B2,al,be,t0); al*=SCL; be*=SCL;
  float4 dd=abs(A0-B0), on=(dd<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be), sm=on*(dd<floor(al*.25)+2), fa=sm*(abs(A2-A0)<be), fb=sm*(abs(B2-B0)<be);
  float4 s=A0+B0, u=A2+A1+s, w=B2+B1+s;
  float4 a0s=fa>0?floor((u+A1+s+B1)*.125+.5):(on>0?floor((2*A1+A0+B1)*.25+.5):A0), a1s=fa>0?floor(u*.25+.5):A1, a2s=fa>0?floor((2*(A3+A2)+u)*.125+.5):A2;
  float4 b0s=fb>0?floor((w+B1+s+A1)*.125+.5):(on>0?floor((2*B1+B0+A1)*.25+.5):B0), b1s=fb>0?floor(w*.25+.5):B1, b2s=fb>0?floor((2*(B3+B2)+w)*.125+.5):B2;
  float4 k=strong; A2=k>0?a2s:A2; A1=k>0?a1s:a1n; A0=k>0?a0s:a0n; B0=k>0?b0s:b0n; B1=k>0?b1s:b1n; B2=k>0?b2s:B2;
}
struct Par{float4 tc,ab;};
Par parY(float m,uniform int dir,float seg){ Par o; float4 v0v,v1v; float a=m*8+dir*4+seg; asm{ vfetch_full v0v,a,vfP,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=2,PrefetchCount=2
  vfetch_mini v1v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=1 }; o.tc=v0v; o.ab=v1v; return o; }
// One group of 4 x 4 samples after the other: what is finished is written before the next is loaded. AFTER makes the next address depend on the last
// results (Size.z = 0), otherwise the compiler loads everything first and runs out of registers.
#define AFTER(k,v) k+=(v##0+v##1+v##2+v##3).x*Size.z;
#define LUMAEDGES(first,near,T) \
  float4 f0v,f1v,f2v,f3v,x0,x1,x2,x3; FOURB(f0v,f1v,f2v,f3v,vfY,near) FOURB(x0,x1,x2,x3,vfY,own) if(T){ tr4(f0v,f1v,f2v,f3v); tr4(x0,x1,x2,x3); } \
  outerEdge(f0v,f1v,f2v,f3v,x0,x1,x2,x3,p.ab.z,p.ab.w,p.tc.x,first); if(T){ tr4(f0v,f1v,f2v,f3v); } EX4(near,outY,f0v,f1v,f2v,f3v) k1+=(f0v+f1v+f2v+f3v).x*Size.z; \
  float4 y0,y1,y2,y3; FOURB(y0,y1,y2,y3,vfY,k1) if(T){ tr4(y0,y1,y2,y3); } normalEdge(x1,x2,x3,y0,y1,y2,p.ab.x,p.ab.y,p.tc.y); if(T){ tr4(x0,x1,x2,x3); } EX4(own,outY,x0,x1,x2,x3) AFTER(k2,x) \
  float4 z0,z1,z2,z3; FOURB(z0,z1,z2,z3,vfY,k2) if(T){ tr4(z0,z1,z2,z3); } normalEdge(y1,y2,y3,z0,z1,z2,p.ab.x,p.ab.y,p.tc.z); if(T){ tr4(y0,y1,y2,y3); } EX4(k1,outY,y0,y1,y2,y3) AFTER(k3,y) \
  float4 w0,w1,w2,w3; FOURB(w0,w1,w2,w3,vfY,k3) if(T){ tr4(w0,w1,w2,w3); } normalEdge(z1,z2,z3,w0,w1,w2,p.ab.x,p.ab.y,p.tc.w); if(T){ tr4(z0,z1,z2,z3); tr4(w0,w1,w2,w3); } EX4(k2,outY,z0,z1,z2,z3) EX4(k3,outY,w0,w1,w2,w3)
void lumaV(float i:INDEX) // four rows of a macroblock
{
  float n=floor(i*.25), g=i-4*n, m=macroblock(n), hi=floor(g*.5), lo=g-2*hi; float4 md=modes(m); Par p=parY(m,0,g);
  float own=m*64+hi*32+lo*4, left=(md.x>0?m-1:Size.y)*64+hi*32+lo*4+24, k1=own+8,k2=own+16,k3=own+24;
  LUMAEDGES(md.x>3,left,0)
}
void lumaH(float i:INDEX) // four columns
{
  float n=floor(i*.25), g=i-4*n, m=macroblock(n), hi=floor(g*.5), lo=g-2*hi; float4 md=modes(m); Par p=parY(m,1,g);
  float own=m*64+hi*16+lo*8, up=(md.y>0?m-Size.x:Size.y)*64+hi*16+lo*8+36, k1=own+4,k2=own+32,k3=own+36;
  LUMAEDGES(md.y>3,up,1)
}
// chroma: t = tc0 + 1 per line, 0 = off, 255 = strong; ab: alpha, beta of Cb, Cr
void chromaEdge(float4 A1,inout float4 A0,inout float4 B0,float4 B1,float4 ab,float4 t)
{
  ab*=SCL; float4 s=t-254; t=t>0?(t-1)*SCL+1:0;
  float4 on=(abs(A0-B0)<ab.xxzz)*(abs(A1-A0)<ab.yyww)*(abs(B1-B0)<ab.yyww), tt=t*on, d=min(max(floor((A1-B1)*.125-(A0-B0)*.5+.5),-tt),tt);
  float4 a=clamp(A0+d,0,MAXV), b=clamp(B0-d,0,MAXV), sa=on>0?floor((2*A1+A0+B1)*.25+.5):A0, sb=on>0?floor((2*B1+B0+A1)*.25+.5):B0; A0=s>0?sa:a; B0=s>0?sb:b;
}
#define SETC(m,dir) float ic=(m)*2+dir; float4 u0v,u1v,v0v,v1v,abo,abi; asm{ vfetch_full u0v,ic,vfQ,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,PrefetchCount=6 \
  vfetch_mini u1v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=1 \
  vfetch_mini v0v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=2 \
  vfetch_mini v1v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=3 }; asm{ vfetch_full abo,ic,vfQ,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,Offset=4,PrefetchCount=2 \
  vfetch_mini abi,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=5 };
void chromaV(float i:INDEX) // one texel row = two lines of both planes; one segment of the strength
{
  float n=floor(i*.25), g=i-4*n, m=macroblock(n), hi=floor(g*.5), lo=g-2*hi; float4 md=modes(m); SETC(m,0) float4 k=float4(0,1,2,3)==g;
  float4 to=float4(dot(u0v,k).xx,dot(v0v,k).xx), ti=float4(dot(u1v,k).xx,dot(v1v,k).xx); float own=m*32+hi*16+lo*4, left=(md.x>0?m-1:Size.y)*32+hi*16+lo*4+8, k1=own+8;
  float4 l0v,l1v,l2v,l3v,x0,x1,x2,x3,y0,y1,y2,y3; FOURB(l0v,l1v,l2v,l3v,vfC,left) FOURB(x0,x1,x2,x3,vfC,own) FOURB(y0,y1,y2,y3,vfC,k1)
  chromaEdge(l2v,l3v,x0,x1,abo,to); chromaEdge(x2,x3,y0,y1,abi,ti);
  EX4(left,outC,l0v,l1v,l2v,l3v) EX4(own,outC,x0,x1,x2,x3) EX4(k1,outC,y0,y1,y2,y3)
}
void chromaH(float i:INDEX) // four columns
{
  float n=floor(i*.5), g=i-2*n, m=macroblock(n); float4 md=modes(m); SETC(m,1)
  float4 to0=g>0?float4(u0v.zz,v0v.zz):float4(u0v.xx,v0v.xx), to1=g>0?float4(u0v.ww,v0v.ww):float4(u0v.yy,v0v.yy), ti0=g>0?float4(u1v.zz,v1v.zz):float4(u1v.xx,v1v.xx), ti1=g>0?float4(u1v.ww,v1v.ww):float4(u1v.yy,v1v.yy);
  float own=m*32+g*8, up=(md.y>0?m-Size.x:Size.y)*32+g*8+20, k1=own+4, k2=own+16; float4 l0v,l1v,l2v,l3v,x0,x1,x2,x3,y0,y1,y2,y3,z0,z1,z2,z3; FOURB(l0v,l1v,l2v,l3v,vfC,up) FOURB(x0,x1,x2,x3,vfC,own) FOURB(y0,y1,y2,y3,vfC,k1) FOURB(z0,z1,z2,z3,vfC,k2)
  // two columns of both planes per register: lines l6, l7 | 0, 1 and 2, 3 | 4, 5
#define TWOCOL(a,b,c,d,e0t,e1t) { float4 A1=float4(a.xz,b.xz).xzyw, A0=float4(a.yw,b.yw).xzyw, B0=float4(c.xz,d.xz).xzyw, B1=float4(c.yw,d.yw).xzyw; chromaEdge(A1,A0,B0,B1,AB,T); a.yw=A0.xz; b.yw=A0.yw; c.xz=B0.xz; d.xz=B0.yw; }
#define AB abo
#define T to0
  TWOCOL(l0v,l1v,x0,x1,0,0)
#undef T
#define T to1
  TWOCOL(l2v,l3v,x2,x3,0,0)
#undef T
#undef AB
#define AB abi
#define T ti0
  TWOCOL(y0,y1,z0,z1,0,0)
#undef T
#define T ti1
  TWOCOL(y2,y3,z2,z3,0,0)
  EX4(up,outC,l0v,l1v,l2v,l3v) EX4(own,outC,x0,x1,x2,x3) EX4(k1,outC,y0,y1,y2,y3) EX4(k2,outC,z0,z1,z2,z3)
}
float2 place(float b){ float4 h; asm{ vfetch_full h,b,vfB,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=2,Offset=1,PrefetchCount=1 }; return h.xy; }
void packY(float i:INDEX)
{
  float2 uv=place(i); float4 a0v,a1v,a2v,a3v,b0v,b1v,b2v,b3v,c0v,c1v,c2v,c3v,d0v,d1v,d2v,d3v; float at=i*16;
  TF(a0v,uv,Pic,0.5,0.5) TF(a1v,uv,Pic,1.5,0.5) TF(a2v,uv,Pic,2.5,0.5) TF(a3v,uv,Pic,3.5,0.5) TF(b0v,uv,Pic,0.5,1.5) TF(b1v,uv,Pic,1.5,1.5) TF(b2v,uv,Pic,2.5,1.5) TF(b3v,uv,Pic,3.5,1.5)
  TF(c0v,uv,Pic,4.5,0.5) TF(c1v,uv,Pic,5.5,0.5) TF(c2v,uv,Pic,6.5,0.5) TF(c3v,uv,Pic,7.5,0.5) TF(d0v,uv,Pic,4.5,1.5) TF(d1v,uv,Pic,5.5,1.5) TF(d2v,uv,Pic,6.5,1.5) TF(d3v,uv,Pic,7.5,1.5)
  EX4(at,outY,a0v,a1v,a2v,a3v) EX4(at+4,outY,b0v,b1v,b2v,b3v) EX4(at+8,outY,c0v,c1v,c2v,c3v) EX4(at+12,outY,d0v,d1v,d2v,d3v)
}
void packC(float i:INDEX)
{
  float2 uv=place(i); float4 a0v,a1v,a2v,a3v,b0v,b1v,b2v,b3v; float at=i*8;
  TF(a0v,uv,Pic,0.5,0.5) TF(a1v,uv,Pic,1.5,0.5) TF(a2v,uv,Pic,2.5,0.5) TF(a3v,uv,Pic,3.5,0.5) TF(b0v,uv,Pic,0.5,1.5) TF(b1v,uv,Pic,1.5,1.5) TF(b2v,uv,Pic,2.5,1.5) TF(b3v,uv,Pic,3.5,1.5)
  EX4(at,outC,a0v,a1v,a2v,a3v) EX4(at+4,outC,b0v,b1v,b2v,b3v)
}
