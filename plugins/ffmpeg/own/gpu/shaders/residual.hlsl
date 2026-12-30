// H.264 residual from LEVELS: dequantisation and inverse transform in one shader, only for blocks that have something.
// The coefficients are the CPU's cells (records.h, vf1): 16 values, 4 * column + row, big-endian 16 bit, therefore the swizzle yxwz.
// Every 8x8 block of the picture has a fixed place in the target: luma 16 elements at 16 * block, chroma 8 elements at Base.x + 8 * block
// (block = 4 * macroblock + quarter). One element = four vertical neighbours, signed 16 bit.
// Scale table (vf2), floats: weight * norm * 2^(QP/6) / 16 (4x4: 16 values per row, column after column) or / 64 (8x8, vf3: 8 values per
// row, flat lists, or 64 with W8). One multiplication does every QP; the rounding of small QPs is floor(x + 0.5).
// Lists (vf0):
//   t4    one 4x4 block                       cell | u16 4 * row + 4x4 block, u16 block                          DC=1: | DC value (16 * cell + place)
//   t4one 4x4 block with only its first level the same
//   t4val 4x4 block with a finished DC        DC value (16 * cell + place) | 4 * block + 4x4 block
//   t8dc  quarter of an Intra16x16 with DCs   cell of the DCs | block
//   t8    one 8x8 block, four cells           cell | u16 row, u16 block
//   c4    both chroma planes of a quarter     cell Cb | cell Cr | cell of the DCs | u16 block, u8 row Cb, u8 row Cr     (a cell of zeros where nothing is)
//   c4dc  the same with nothing but DCs       cell of the DCs | block
#include "common.hlsl"
sampler vfL:register(vf0); sampler vfC:register(vf1); sampler vfS:register(vf2); sampler vfT:register(vf3);
float4 outR:register(c0); float4 Base:register(c5);
#define V4(a,b,c,d,i) asm{ vfetch_full a.yxwz,i,vfC,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8 \
  vfetch_mini b.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2 \
  vfetch_mini c.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4 \
  vfetch_mini d.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 };
#define SCALE4(q0,q1,q2,q3,r) asm{ vfetch_full q0,r,vfS,DataFormat=FMT_32_32_32_32_FLOAT,Stride=16,PrefetchCount=8 \
  vfetch_mini q1,DataFormat=FMT_32_32_32_32_FLOAT,Offset=4 \
  vfetch_full q2,r,vfS,DataFormat=FMT_32_32_32_32_FLOAT,Stride=16,Offset=8,PrefetchCount=8 \
  vfetch_mini q3,DataFormat=FMT_32_32_32_32_FLOAT,Offset=12 };
#define SCALE2(q0,q1,r) asm{ vfetch_full q0,r,vfS,DataFormat=FMT_32_32_32_32_FLOAT,Stride=16,PrefetchCount=8 \
  vfetch_mini q1,DataFormat=FMT_32_32_32_32_FLOAT,Offset=4 };
// One finished DC value. The list holds 16 * cell + place (more than 8 bits: 8 * cell + place), read as two halves (x low, y high): as one float it is
// exact only below 2^24, so cells from 1,048,576 on gave the value next to the right one. ih = 4 * cell + .. (2 * cell + ..) as in CDC: exact for every cell
// h264gpu_open allows (below 511 * 4096).
#if BITS==8
#define ONEVAL(v,w) { float ih=w.y*16384+floor(w.x*.25), k=w.x-4*floor(w.x*.25); float4 h0; asm{ vfetch_full h0.yxwz,ih,vfC,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=2,PrefetchCount=2 }; v=dot(h0,float4(0,1,2,3)==k); }
#else
#define ONEVAL(v,w) { float ih=w.y*16384+floor(w.x*.25), k=w.x-4*floor(w.x*.25); float4 h0; asm{ vfetch_full h0,ih,vfC,DataFormat=FMT_32_32_32_32,NumFormat=integer,Signed=true,Stride=4,PrefetchCount=4 }; v=dot(h0,float4(0,1,2,3)==k); }
#endif
void tr4(inout float4 a,inout float4 b,inout float4 c,inout float4 d){ float4x4 m={a,b,c,d}; m=transpose(m); a=m[0];b=m[1];c=m[2];d=m[3]; }
void it4(inout float4 a,inout float4 b,inout float4 c,inout float4 d)
{ float4 e=a+c,f=a-c,g=floor(b*.5)-d,h=b+floor(d*.5); a=e+h; b=f+g; c=f-g; d=e-h; }
#ifndef DC
#define DC 0
#endif
#ifndef LEN
#define LEN 2
#endif
#ifndef W4
#define W4 0
#endif
#ifndef W8
#define W8 0
#endif
void t4(float i:INDEX)
{
  float4 l0v,l1v,q0,q1,A,B,C,D; asm{vfetch_full l0v,i,vfL,DataFormat=FMT_32,NumFormat=integer,Stride=LEN,PrefetchCount=LEN
    vfetch_mini l1v,DataFormat=FMT_16_16,NumFormat=integer,Offset=1};
  float row=floor(l1v.x*.25), at=l1v.y*16+(l1v.x-4*row)*4; { float k=l1v.x-4*row, ky=floor(k*.5); at=l1v.y*16+(k-2*ky)*8+ky*4; }
  float ce=l0v.x; V4(A,B,C,D,ce)
#if W4
  float4 q2,q3; SCALE4(q0,q1,q2,q3,row) A=floor(A*q0+.5);B=floor(B*q1+.5);C=floor(C*q2+.5);D=floor(D*q3+.5);
#else
  SCALE2(q0,q1,row) A=floor(A*q0+.5);B=floor(B*q1+.5);C=floor(C*q0+.5);D=floor(D*q1+.5);
#endif
#if DC
  { float4 l2v; asm{vfetch_full l2v,i,vfL,DataFormat=FMT_16_16,NumFormat=integer,Stride=LEN,Offset=2,PrefetchCount=1}; float dv; ONEVAL(dv,l2v) A.x=dv; }
#endif
  it4(A,B,C,D); tr4(A,B,C,D); A+=32;
  it4(A,B,C,D);
  A=floor(A*(1.0/64));B=floor(B*(1.0/64));C=floor(C*(1.0/64));D=floor(D*(1.0/64));
  tr4(A,B,C,D);
  EX4(at,outR,A,B,C,D)
}
void t4one(float i:INDEX)
{
  float4 l0v,l1v,q0,h; asm{vfetch_full l0v,i,vfL,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini l1v,DataFormat=FMT_16_16,NumFormat=integer,Offset=1};
  float row=floor(l1v.x*.25), k=l1v.x-4*row, ky=floor(k*.5), at=l1v.y*16+(k-2*ky)*8+ky*4, ce=l0v.x;
  asm{vfetch_full h.yx__,ce,vfC,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=1};
  asm{vfetch_full q0,row,vfS,DataFormat=FMT_32_FLOAT,Stride=16,PrefetchCount=1};
  float4 v=floor(floor(h.x*q0.x+.5)*(1.0/64)+.5); EX4(at,outR,v,v,v,v)
}
void t4val(float i:INDEX)
{
  float4 l,w; asm{vfetch_full l,i,vfL,DataFormat=FMT_32_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini w,DataFormat=FMT_16_16,NumFormat=integer,Offset=0};
  float b=floor(l.y*.25), k=l.y-4*b, ky=floor(k*.5), at=b*16+(k-2*ky)*8+ky*4, x; ONEVAL(x,w)
  float4 v=floor(x*(1.0/64)+.5); EX4(at,outR,v,v,v,v)
}
void t8dc(float i:INDEX)
{
  float4 l,h; asm{vfetch_full l,i,vfL,DataFormat=FMT_32_32,NumFormat=integer,Stride=2,PrefetchCount=2};
  float q=l.y-4*floor(l.y*.25), at=l.y*16;
#if BITS==8
  float ix=l.x*4+q; asm{vfetch_full h.yxwz,ix,vfC,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=2,PrefetchCount=2};
#else
  float ix=l.x*2+q; asm{vfetch_full h,ix,vfC,DataFormat=FMT_32_32_32_32,NumFormat=integer,Signed=true,Stride=4,PrefetchCount=4};
#endif
 
  h=floor(h*(1.0/64)+.5); EX4(at,outR,h.xxxx,h.xxxx,h.xxxx,h.xxxx) EX4(at+4,outR,h.zzzz,h.zzzz,h.zzzz,h.zzzz) EX4(at+8,outR,h.yyyy,h.yyyy,h.yyyy,h.yyyy) EX4(at+12,outR,h.wwww,h.wwww,h.wwww,h.wwww)
}
// the two DC values of quarter q: values q and 4 + q of the cell
#if BITS==8
#define CDC(u,v,cell,q) { float ix=(cell)*4, iy=ix+1; float4 h0,h1; asm{ vfetch_full h0.yxwz,ix,vfC,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=2,PrefetchCount=2 }; \
  asm{ vfetch_full h1.yxwz,iy,vfC,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=2,PrefetchCount=2 }; float4 mk=float4(0,1,2,3)==q; u=dot(h0,mk); v=dot(h1,mk); }
#else
#define CDC(u,v,cell,q) { float ix=(cell)*2, iy=ix+1; float4 h0,h1; asm{ vfetch_full h0,ix,vfC,DataFormat=FMT_32_32_32_32,NumFormat=integer,Signed=true,Stride=4,PrefetchCount=4 }; \
  asm{ vfetch_full h1,iy,vfC,DataFormat=FMT_32_32_32_32,NumFormat=integer,Signed=true,Stride=4,PrefetchCount=4 }; float4 mk=float4(0,1,2,3)==q; u=dot(h0,mk); v=dot(h1,mk); }
#endif
void c4(float i:INDEX)
{
  float4 l0v,l3v,l4v,q0,q1,s0v,s1v,A,B,C,D,E,F,G,H; asm{vfetch_full l0v,i,vfL,DataFormat=FMT_32_32_32_32,NumFormat=integer,Stride=4,PrefetchCount=4
    vfetch_mini l3v,DataFormat=FMT_16_16,NumFormat=integer,Offset=3
    vfetch_mini l4v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=3};
  float k=l0v.x,k1=l0v.y,ra=l4v.z+2*QN,rb=l4v.w+4*QN,q=l3v.x-4*floor(l3v.x*.25),at=Base.x+l3v.x*8; V4(A,B,C,D,k) V4(E,F,G,H,k1)
#if W4
  float4 q2,q3,s2v,s3v; SCALE4(q0,q1,q2,q3,ra) A=floor(A*q0+.5);B=floor(B*q1+.5);C=floor(C*q2+.5);D=floor(D*q3+.5); SCALE4(s0v,s1v,s2v,s3v,rb) E=floor(E*s0v+.5);F=floor(F*s1v+.5);G=floor(G*s2v+.5);H=floor(H*s3v+.5);
#else
  SCALE2(q0,q1,ra) SCALE2(s0v,s1v,rb) A=floor(A*q0+.5);B=floor(B*q1+.5);C=floor(C*q0+.5);D=floor(D*q1+.5);E=floor(E*s0v+.5);F=floor(F*s1v+.5);G=floor(G*s0v+.5);H=floor(H*s1v+.5);
#endif
  float dc,dd; CDC(dc,dd,l0v.z,q) A.x=dc; E.x=dd;
  it4(A,B,C,D); tr4(A,B,C,D); A+=32; it4(A,B,C,D); it4(E,F,G,H); tr4(E,F,G,H); E+=32; it4(E,F,G,H);
#define S6(v) v=floor(v*(1.0/64));
  S6(A)S6(B)S6(C)S6(D)S6(E)S6(F)S6(G)S6(H) // rows 0..3 of Cb, of Cr
  EX4(at,outR,float4(A.x,B.x,E.x,F.x),float4(A.y,B.y,E.y,F.y),float4(A.z,B.z,E.z,F.z),float4(A.w,B.w,E.w,F.w))
  EX4(at+4,outR,float4(C.x,D.x,G.x,H.x),float4(C.y,D.y,G.y,H.y),float4(C.z,D.z,G.z,H.z),float4(C.w,D.w,G.w,H.w))
}
void c4dc(float i:INDEX)
{
  float4 l; asm{vfetch_full l,i,vfL,DataFormat=FMT_32_32,NumFormat=integer,Stride=2,PrefetchCount=2};
  float dc,dd,at=Base.x+l.y*8,q=l.y-4*floor(l.y*.25); CDC(dc,dd,l.x,q) float2 w=floor(float2(dc,dd)*(1.0/64)+.5); float4 v=w.xxyy; EX4(at,outR,v,v,v,v) EX4(at+4,outR,v,v,v,v)
}
void it8(inout float4 v0,inout float4 v1,inout float4 v2,inout float4 v3,inout float4 v4,inout float4 v5,inout float4 v6,inout float4 v7)
{
  float4 a0=v0+v4,a4=v0-v4,a2=floor(v2*.5)-v6,a6=v2+floor(v6*.5);
  float4 b0=a0+a6,b2=a4+a2,b4=a4-a2,b6=a0-a6;
  float4 a1=v5-v3-v7-floor(v7*.5),a3=v1+v7-v3-floor(v3*.5),a5=v7-v1+v5+floor(v5*.5),a7=v3+v5+v1+floor(v1*.5);
  float4 b1=a1+floor(a7*.25),b7=a7-floor(a1*.25),b3=a3+floor(a5*.25),b5=floor(a3*.25)-a5;
  v0=b0+b7;v7=b0-b7;v1=b2+b5;v6=b2-b5;v2=b4+b3;v5=b4-b3;v3=b6+b1;v4=b6-b1;
}
void t8(float i:INDEX)
{ // target: 4 blocks of 4 elements in tile order: (columns 0-3, rows 0-3), (0-3, 4-7), (4-7, 0-3), (4-7, 4-7)
  float4 l0v,l1v,A,B,C,D,E,F,G,H,I,J,K,L,M,N,O,P; asm{vfetch_full l0v,i,vfL,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2
    vfetch_mini l1v,DataFormat=FMT_16_16,NumFormat=integer,Offset=1};
  float at=l1v.y*16,wr_=l1v.x,k=l0v.x,k1=k+1,k2=k+2,k3=k+3; V4(A,B,C,D,k) V4(E,F,G,H,k1) V4(I,J,K,L,k2) V4(M,N,O,P,k3)
  // columns 0..7 = (A,B)(C,D)(E,F)(G,H)(I,J)(K,L)(M,N)(O,P): 8 coefficients each
#define DQ(v,r) v=floor(v*r+.5);
#if W8
  float4 qa,qb;
#define TWOQ(u,v,o1,o2) asm{ vfetch_full qa,wr_,vfT,DataFormat=FMT_32_32_32_32_FLOAT,Stride=64,Offset=o1,PrefetchCount=8 \
  vfetch_mini qb,DataFormat=FMT_32_32_32_32_FLOAT,Offset=o2 }; DQ(u,qa) DQ(v,qb)
  TWOQ(A,B,0,4) TWOQ(C,D,8,12) TWOQ(E,F,16,20) TWOQ(G,H,24,28) TWOQ(I,J,32,36) TWOQ(K,L,40,44) TWOQ(M,N,48,52) TWOQ(O,P,56,60)
#else // six norm classes: qa = (n0,n3,n4,-), qb = (n1,n5,n2,-) with n0..n5 of the standard
  float4 qa,qb; asm{vfetch_full qa,wr_,vfT,DataFormat=FMT_32_32_32_32_FLOAT,Stride=8,PrefetchCount=8
    vfetch_mini qb,DataFormat=FMT_32_32_32_32_FLOAT,Offset=4};
  float4 r0v={qa.x,qa.y,qa.z,qa.y}, r1v={qa.y,qb.x,qb.y,qb.x}, r2v={qa.z,qb.y,qb.z,qb.y};
  DQ(A,r0v)DQ(B,r0v)DQ(C,r1v)DQ(D,r1v)DQ(E,r2v)DQ(F,r2v)DQ(G,r1v)DQ(H,r1v)DQ(I,r0v)DQ(J,r0v)DQ(K,r1v)DQ(L,r1v)DQ(M,r2v)DQ(N,r2v)DQ(O,r1v)DQ(P,r1v)
#endif
  it8(A,C,E,G,I,K,M,O); it8(B,D,F,H,J,L,N,P); // along rows, four rows at a time
  tr4(A,C,E,G); tr4(I,K,M,O); tr4(B,D,F,H); tr4(J,L,N,P); A+=32; I+=32;
  it8(A,C,E,G,B,D,F,H); it8(I,K,M,O,J,L,N,P);
  tr4(A,C,E,G); tr4(B,D,F,H); tr4(I,K,M,O); tr4(J,L,N,P);
#define S(v) floor(v*(1.0/64))
  EX4(at,outR,S(A),S(C),S(E),S(G)) EX4(at+4,outR,S(B),S(D),S(F),S(H)) EX4(at+8,outR,S(I),S(K),S(M),S(O)) EX4(at+12,outR,S(J),S(L),S(N),S(P))
}
