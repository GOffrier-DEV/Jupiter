// Frames with macroblock pairs (MBAFF): what misc.hlsl, params.hlsl, place.hlsl do for others.
// expand: as in misc.hlsl, with the neighbours of pairs. Upper edge between a frame and a field pair: see lists_mbaff.h, kinds 4, 5.
// extra (mbaff_extra.hlsl): strengths of the edges with TWO neighbours, 32 dwords per macroblock:
//   0..11  left edge between a frame and a field pair: tc0 + 1 (0 = off, 255 = strong) of the eight segments: luma (2 dwords), Cb (2), Cr (2) | alpha, beta for the first
//          and the second left macroblock: luma, Cb, Cr | 3 free.  Segment s: field macroblock: lines 2 s, 2 s + 1, left macroblock s >> 2; frame macroblock: lines of
//          parity s & 1 in rows 4 (s >> 1) .., left macroblock s & 1
//   16..27 upper edge of a frame macroblock below a field pair: segments 0..3 against the top field macroblock, 4..7 against the bottom one; the same order
// packY, packC: blocks from the prediction's picture into packed macroblocks; list (vf0): u32 block. weaveY, weaveC: packed field pairs into the frame; list: the target's blocks.
#include "common.hlsl"
#ifndef FINES
#define FINES 0
#endif
#ifndef LISTS
#define LISTS 2
#endif
sampler vfM:register(vf0); sampler vfF:register(vf1); sampler2D Pic:register(s0); sampler vfB:register(vf3); float4 outP:register(c6);
sampler vfS:register(vf2); float4 outR:register(c3); float4 Size:register(c4); /* macroblocks per row, 1 / that, 1 = field picture */ float4 Qpc[52]:register(c8); /* x: chroma QP by index */ float4 outA:register(c0); float4 outB:register(c1);
#define FULL(v,ix,s,st,o) vfetch_full v.yxwz,ix,s,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=st,Offset=o,PrefetchCount=8
#define MORE(v,o) vfetch_mini v.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=o
float4 bytes(float ix){ float4 v; asm{ vfetch_full v.wzyx,ix,vfM,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; return v; } // first byte in x
float pic(float slice,float l,float r) // library picture number of a reference index, 255 = unused
{ float ix=slice*724+4+l*8+floor(max(r,0)*.25), k=r-4*floor(r*.25); float4 v; asm{ vfetch_full v.wzyx,ix,vfS,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; return r<0?255:dot(v,float4(0,1,2,3)==k); }
float idOf(float slice,float l,float r,float ff){ float h=floor(r*.5), p=pic(slice,l,ff>0&&r>=0?h:r); return ff>0&&r>=0?p*2+r-2*h:p; }
float4 ids(float slice,float l,float4 r,float ff){ return float4(idOf(slice,l,r.x,ff),idOf(slice,l,r.y,ff),idOf(slice,l,r.z,ff),idOf(slice,l,r.w,ff)); }
#define MBS vfM
#define MBW Size.x
#include "mbaff_top.hlsl"
#define AV(a,b) floor(((a)+(b))*.5+.5)
void expand(float i:INDEX)
{
  // the macroblock, its left and upper neighbour: kind, flags, QP | slice
  float4 n,ln,tn,h0,h1,h2,h3,h4; Pair q=pairOf(i); float il=max(i-1,0), it=max(q.up,0); ln=bytes(il*16); tn=bytes(it*16);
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
  float ff=q.field, lf=frac(ln.y*(1.0/64))>=.5; // field pair, left neighbour in a field pair
  float left=on*(x>0)*(ff==lf)*(s0v.y<2||ls.y==slice)*((intra>0||ln.x>0)?4:1), inner=on*(intra>0?3:1); // between a frame and a field pair: extra()
  float top=on*(q.up>=0)*(q.kind<2)*(s0v.y<2||ts.y==slice)*((intra>0||tn.x>0)?(ff>0?3:4):(q.kind>0?2:1)); // 2: at least 1, without looking at vectors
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
  if(intra<=0){ r1v=ids(slice,0,h3,ff); }
#if LISTS==2
  if(intra<=0){ r2v=ids(slice,1,h4,ff); }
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
  if(ff>0){ float4 dy={1,2,1,2}; a[0]*=dy;a[1]*=dy;a[2]*=dy;a[3]*=dy;a[4]*=dy;a[5]*=dy;a[6]*=dy;a[7]*=dy; b[0]*=dy;b[1]*=dy;b[2]*=dy;b[3]*=dy;b[4]*=dy;b[5]*=dy;b[6]*=dy;b[7]*=dy; } // only the filter reads these: a limit of 2 field lines = 4 after doubling
  EX4(at,outA,a[0],a[1],a[2],a[3]) EX4(at+4,outA,a[4],a[5],a[6],a[7])
#if LISTS==2
  EX4(at,outB,b[0],b[1],b[2],b[3]) EX4(at+4,outB,b[4],b[5],b[6],b[7])
#endif
#endif
}
// ---- between the prediction's pictures, the packed macroblocks and the frame
#define LISTED(b) float b; { float4 h; asm{ vfetch_full h,i,vfM,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 }; b=h.x; }
#define PLACE(e,uv,b) float e; float2 uv; { float ib=b; float4 h0,h1; asm{ vfetch_full h0,ib,vfB,DataFormat=FMT_32,NumFormat=integer,Stride=2,PrefetchCount=2 \
  vfetch_mini h1,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Offset=1 }; e=h0.x; uv=h1.xy; }
#define ROW4T(k,ox,oy) { float2 ub=uv+float2(ox,oy); TF(k##0,ub,Pic,0.5,0.5) TF(k##1,ub,Pic,1.5,0.5) TF(k##2,ub,Pic,2.5,0.5) TF(k##3,ub,Pic,3.5,0.5) }
void packLY(float i:INDEX)
{
  LISTED(b) PLACE(e,uv,b) float4 h0,h1,h2,h3,k0,k1,k2,k3; float at=b*16; ROW4T(h,0,0) ROW4T(k,0,1) EX4(at,outA,h0,h1,h2,h3) EX4(at+4,outA,k0,k1,k2,k3) ROW4T(h,4,0) ROW4T(k,4,1) EX4(at+8,outA,h0,h1,h2,h3) EX4(at+12,outA,k0,k1,k2,k3)
}
void packLC(float i:INDEX)
{
  LISTED(b) PLACE(e,uv,b) float4 h0,h1,h2,h3,k0,k1,k2,k3; float at=b*8; ROW4T(h,0,0) ROW4T(k,0,1) EX4(at,outB,h0,h1,h2,h3) EX4(at+4,outB,k0,k1,k2,k3)
}
#define FOURS(a,b,c,d,s,ix) { float iz=ix; float4 h0,h1,h2,h3; asm{ vfetch_full h0,iz,s,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
  vfetch_mini h1,DataFormat=SFMT,NumFormat=integer,Offset=SD1 \
  vfetch_mini h2,DataFormat=SFMT,NumFormat=integer,Offset=SD2 \
  vfetch_mini h3,DataFormat=SFMT,NumFormat=integer,Offset=SD3 }; a=h0;b=h1;c=h2;d=h3; }
// block b of the frame's macroblocks: 8 lines, 4 from each field. First element of the top field macroblock's row of 4 lines
#define FIELDROW(el,PER,HALF) float el; { float m=floor(b*.25), q=b-4*m, y=floor(m/Size.x+.0001), odd=y-2*floor(y*.5), lo=floor(q*.5), h=q-2*lo; el=(m-odd*Size.x)*4*PER+(odd*2+h)*PER+lo*HALF; }
void weaveMY(float i:INDEX)
{
  LISTED(b) PLACE(e,uv,b) FIELDROW(el,16,4) float bl=el+Size.x*64, er=el+8, br=bl+8; float4 t0v,t1v,t2v,t3v,b0v,b1v,b2v,b3v;
#define MIX(t,u) float4(t.x,u.x,t.y,u.y)
#define MIX2(t,u) float4(t.z,u.z,t.w,u.w)
  FOURS(t0v,t1v,t2v,t3v,vfF,el) FOURS(b0v,b1v,b2v,b3v,vfF,bl) EX8(e,outP,MIX(t0v,b0v),MIX(t1v,b1v),MIX(t2v,b2v),MIX(t3v,b3v),MIX2(t0v,b0v),MIX2(t1v,b1v),MIX2(t2v,b2v),MIX2(t3v,b3v))
  FOURS(t0v,t1v,t2v,t3v,vfF,er) FOURS(b0v,b1v,b2v,b3v,vfF,br) EX8(e+STEPX,outP,MIX(t0v,b0v),MIX(t1v,b1v),MIX(t2v,b2v),MIX(t3v,b3v),MIX2(t0v,b0v),MIX2(t1v,b1v),MIX2(t2v,b2v),MIX2(t3v,b3v))
}
void weaveMC(float i:INDEX)
{
  LISTED(b) PLACE(e,uv,b) FIELDROW(el,8,4) float bl=el+Size.x*32; float4 t0v,t1v,t2v,t3v,b0v,b1v,b2v,b3v; FOURS(t0v,t1v,t2v,t3v,vfS,el) FOURS(b0v,b1v,b2v,b3v,vfS,bl)
#define MIXC(t,u) float4(t.x,u.x,t.z,u.z)
#define MIXD(t,u) float4(t.y,u.y,t.w,u.w)
  EX8(e,outP,MIXC(t0v,b0v),MIXC(t1v,b1v),MIXC(t2v,b2v),MIXC(t3v,b3v),MIXD(t0v,b0v),MIXD(t1v,b1v),MIXD(t2v,b2v),MIXD(t3v,b3v))
}
