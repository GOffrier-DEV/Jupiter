// H.264 intra prediction with residual, by dependency levels. One vertex = one 8x8 luma block (i4: its four 4x4 blocks one after the
// other; i8; i16: a quarter of the macroblock) or one 4x4 block of both chroma planes (ic: a quarter of the macroblock).
//
// EVERYTHING IS NUMBERED IN LEVEL ORDER: vertex i is unit i, it writes its samples to block i of a packed buffer and its edge record to
// place i. Blocks of one level lie on a diagonal of the picture; addressed by their position they cost three times as much (measured).
// place.hlsl copies the finished blocks into the picture. Neighbours come from edge records, never from the picture:
//   luma, 4 dwords per 8x8 block:   lowest row 0..3 | 4..7 | right column 0..3 | 4..7
//   chroma, 8 dwords per MB:        lowest row Cb 0..3, Cr 0..3, Cb 4..7, Cr 4..7 | right column Cb 0..3, Cr 0..3, Cb 4..7, Cr 4..7
// Inter blocks beside intra blocks have records behind the units (edgesY, edgesC make them once, before the first level).
// Unit records (vf0), 4 dwords, u16 pairs (first = low half). A neighbour's number is 65535 where it is not available.
//   i4, i8: record above, left | above right, corner | u8 modes (i4: four; i8: the first) | residual block, 0
//   i16:    above left half, right half | left upper, lower half | corner, first residual block | mode, mask of the coded quarters.
//           One record for four vertices: the four units of a macroblock have numbers 4 n .. 4 n + 3, the record is at 4 n.
//   ic:     MB records left, above | corner, macroblock | mode, mask | 0     One record per macroblock, four vertices.
//   pcmY:   first cell of the samples (at 4 n, as i16)     pcmC: the same (at n)
// Residual: luma 16 elements at 16 * block, chroma 8 elements at Base.x + 8 * (4 * macroblock + quarter), zeros at Base.y
// GROUP of i8: 0 = modes 0, 1, 2 (V, H, DC); 1 = 3, 7; 2 = 4, 5, 6, 8; 3 = all. Fewer modes, shorter shader, shorter levels.
#include "common.hlsl"
#include "intra_modes.hlsl"
#ifndef GROUP
#define GROUP 3
#endif
#define MID ((float)(1<<(BITS-1)))
sampler vfU:register(vf0); sampler vfE:register(vf1); sampler vfD:register(vf2); sampler2D Cur:register(s0);
float4 outR:register(c0); float4 outE:register(c1); float4 outQ:register(c3); // luma blocks, edge records, chroma blocks
float4 Size:register(c2); // y: a waste place (element) in the chroma edge records, for quarters that end no edge; z: first chroma edge record (element);
  // w: number of the first luma record of the inter macroblocks beside intra ones; Base.z: the same for chroma
float4 Base:register(c5); sampler vfB:register(vf3); sampler vfK:register(vf4); // vf3: places of the 8x8 blocks, see luma_mc.hlsl; vf4: cells
#define U4(v,o) vfetch_mini v,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=o
struct Unit{float4 at,md,av,ex;};
#define NUMBERS(h0,h1,ix) asm{ vfetch_full h0,ix,vfU,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=4,PrefetchCount=4 \
  vfetch_mini h1,DataFormat=FMT_16_16_16_16,NumFormat=integer,Offset=2 };
Unit unit(float i){ Unit u; float4 h0,h1,h2; asm{ vfetch_full h0,i,vfU,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=4,PrefetchCount=4
  U4(h1,2)
  vfetch_mini h2,DataFormat=FMT_16_16,NumFormat=integer,Offset=3 }; float4 there=h0<65535; u.at=h0*there; u.md=h1; u.av=there.yxzw; u.ex=h2.x*16; return u; }
#define RES4(a,b,c,d,ix) { float iz=ix; float4 h0,h1,h2,h3; asm{ vfetch_full h0,iz,vfD,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Stride=8,PrefetchCount=8 \
  vfetch_mini h1,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=2 \
  vfetch_mini h2,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=4 \
  vfetch_mini h3,DataFormat=FMT_16_16_16_16,NumFormat=integer,Signed=true,Offset=6 }; a=h0;b=h1;c=h2;d=h3; }
#define US(v,o) vfetch_mini v,DataFormat=SFMT,NumFormat=integer,Offset=o
#define TWO(a,b,ix) { float iz=ix; float4 h0,h1; asm{ vfetch_full h0,iz,vfE,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD2 \
  US(h1,SD1) }; a=h0; b=h1; }
#define FOUR(a,b,c,d,ix) { float iz=ix; float4 h0,h1,h2,h3; asm{ vfetch_full h0,iz,vfE,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
  US(h1,SD1) \
  US(h2,SD2) \
  US(h3,SD3) }; a=h0;b=h1;c=h2;d=h3; }
// neighbours of an 8x8 block: T row above (16), L left column (8), M corner
struct Near{float4 T0,T1,T2,T3,L0,L1;float M;};
Near nearY(Unit u)
{
  Near n; float4 k0x,k1x,a0x,a1x,b0x,b1x,c0x,c1x; float ia=u.at.x*4,il=u.at.y*4+2,ib=u.at.z*4,ic_=u.at.w*4;
  TWO(a0x,a1x,ia) TWO(c0x,c1x,il) TWO(b0x,b1x,ib) TWO(k0x,k1x,ic_)
  n.T0=a0x;n.T1=a1x;n.L0=c0x;n.L1=c1x;n.M=k1x.w;n.T2=u.av.z>0?b0x:a1x.wwww;n.T3=u.av.z>0?b1x:a1x.wwww; return n;
}
#define CLP(v) clamp(v,0,MAXV)
// writes block i and its edge record; P: eight columns, two texels each. Order in the block: columns 0..3 rows 0..3, 4..7, then columns 4..7
void put(float i,float4 P[16])
{
  float at=i*16,ae=i*4; EX4(at,outR,P[0],P[2],P[4],P[6]) EX4(at+4,outR,P[1],P[3],P[5],P[7]) EX4(at+8,outR,P[8],P[10],P[12],P[14]) EX4(at+12,outR,P[9],P[11],P[13],P[15])
  float4 a={P[1].w,P[3].w,P[5].w,P[7].w}, b={P[9].w,P[11].w,P[13].w,P[15].w}; EX4(ae,outE,a,b,P[14],P[15])
}
void addResidual(Unit u,inout float4 P[16])
{
  float r=u.ex.x*.25; float4 a,b,c,d; RES4(a,b,c,d,r) P[0]=CLP(P[0]+a);P[2]=CLP(P[2]+b);P[4]=CLP(P[4]+c);P[6]=CLP(P[6]+d);
  r+=1; RES4(a,b,c,d,r) P[1]=CLP(P[1]+a);P[3]=CLP(P[3]+b);P[5]=CLP(P[5]+c);P[7]=CLP(P[7]+d);
  r+=1; RES4(a,b,c,d,r) P[8]=CLP(P[8]+a);P[10]=CLP(P[10]+b);P[12]=CLP(P[12]+c);P[14]=CLP(P[14]+d);
  r+=1; RES4(a,b,c,d,r) P[9]=CLP(P[9]+a);P[11]=CLP(P[11]+b);P[13]=CLP(P[13]+c);P[15]=CLP(P[15]+d);
}
float dcOf(float s,float n,uniform float count){ return n>0?floor(s/(count*n)+.5):MID; } // s: sum over n available sides of count samples
#define F3(p,c,n) floor(((p)+(n))*.25+(c)*.5+.5)
#define F2(c,n) floor(((c)+(n))*.5+.5)
// ---- Intra4x4: four blocks of one 8x8 block ----
void block4(float mode,float haveL,float haveT,float4 L,float M,float4 T,float4 R,out float4 P[4])
{
  float4 q0=L.wzyx,q1=float4(M,T.xyz),q2=float4(T.w,R.xyz); float ln=q0.x; float4 g3[4],g2[3];
  float4 e0v=float4(q0.yzw,q1.x),e1v=float4(q1.yzw,q2.x),e2v=float4(q2.yzw,R.w);
  g3[0]=F3(float4(q0.x,q0.xyz),q0,e0v); g3[1]=F3(float4(q0.w,q1.xyz),q1,e1v); g3[2]=F3(float4(q1.w,q2.xyz),q2,e2v); g3[3]=F3(q2.w,R.w,R.w);
  g2[0]=F2(q0,e0v); g2[1]=F2(q1,e1v); g2[2]=F2(q2,e2v);
  float d=dcOf(haveL*dot(L,1)+haveT*dot(T,1),haveL+haveT,4);
  P[0]=d;P[1]=d;P[2]=d;P[3]=d;
  if(mode==0){ P[0]=T.x;P[1]=T.y;P[2]=T.z;P[3]=T.w; }
  if(mode==1){ P[0]=L;P[1]=L;P[2]=L;P[3]=L; }
  if(mode==3){ DIAG4_3(P) }
  if(mode==4){ DIAG4_4(P) }
  if(mode==5){ DIAG4_5(P) }
  if(mode==6){ DIAG4_6(P) }
  if(mode==7){ DIAG4_7(P) }
  if(mode==8){ DIAG4_8(P) }
}
void i4(float i:INDEX)
{
  Unit u=unit(i); Near n=nearY(u); float4 V=u.av,A[4],B[4],C[4],D[4],a,b,c,d; float r=u.ex.x*.25;
  block4(u.md.x,V.x,V.y,n.L0,n.M,n.T0,n.T1,A); RES4(a,b,c,d,r) A[0]=CLP(A[0]+a);A[1]=CLP(A[1]+b);A[2]=CLP(A[2]+c);A[3]=CLP(A[3]+d);
  float r2=r+2; block4(u.md.y,1,V.y,A[3],n.T0.w,n.T1,n.T2,B); RES4(a,b,c,d,r2) B[0]=CLP(B[0]+a);B[1]=CLP(B[1]+b);B[2]=CLP(B[2]+c);B[3]=CLP(B[3]+d);
  float4 la={A[0].w,A[1].w,A[2].w,A[3].w}, lb={B[0].w,B[1].w,B[2].w,B[3].w}; float r1=r+1,r3=r+3;
  block4(u.md.z,V.x,1,n.L1,n.L0.w,la,lb,C); RES4(a,b,c,d,r1) C[0]=CLP(C[0]+a);C[1]=CLP(C[1]+b);C[2]=CLP(C[2]+c);C[3]=CLP(C[3]+d);
  block4(u.md.w,1,1,C[3],la.w,lb,lb.wwww,D); RES4(a,b,c,d,r3) D[0]=CLP(D[0]+a);D[1]=CLP(D[1]+b);D[2]=CLP(D[2]+c);D[3]=CLP(D[3]+d);
  float4 P[16]={A[0],C[0],A[1],C[1],A[2],C[2],A[3],C[3],B[0],D[0],B[1],D[1],B[2],D[2],B[3],D[3]}; put(i,P);
}
// ---- Intra8x8 ----
void i8(float i:INDEX)
{
  Unit u=unit(i); Near n=nearY(u); float4 P[16]; float4 V=u.av; float m=u.md.x;
  float pt=V.w>0?n.M:n.T0.x, pl=V.w>0?n.M:n.L0.x;
  float4 a0v=F3(float4(pt,n.T0.xyz),n.T0,float4(n.T0.yzw,n.T1.x)), a1v=F3(float4(n.T0.w,n.T1.xyz),n.T1,float4(n.T1.yzw,n.T2.x));
  float4 a2v=F3(float4(n.T1.w,n.T2.xyz),n.T2,float4(n.T2.yzw,n.T3.x)), a3v=F3(float4(n.T2.w,n.T3.xyz),n.T3,float4(n.T3.yzw,n.T3.w));
  float4 l0v=F3(float4(pl,n.L0.xyz),n.L0,float4(n.L0.yzw,n.L1.x)), l1v=F3(float4(n.L0.w,n.L1.xyz),n.L1,float4(n.L1.yzw,n.L1.w));
  float mc=F3(n.T0.x,n.M,n.L0.x);
  float4 q0=l1v.wzyx,q1=l0v.wzyx,q2=float4(mc,a0v.xyz),q3=float4(a0v.w,a1v.xyz),q4=float4(a1v.w,a2v.xyz),q5=float4(a2v.w,a3v.xyz); float ln=q0.x;
  float4 e0v=float4(q0.yzw,q1.x),e1v=float4(q1.yzw,m==8?q1.w:q2.x),e2v=a0v,e3v=a1v,e4v=a2v,e5v=a3v; float4 g3[7],g2[6];
  g3[0]=F3(float4(q0.x,q0.xyz),q0,e0v); g3[1]=F3(float4(q0.w,q1.xyz),q1,e1v); g3[2]=F3(float4(q1.w,q2.xyz),q2,e2v); g3[3]=F3(float4(q2.w,q3.xyz),q3,e3v); g3[4]=F3(float4(q3.w,q4.xyz),q4,e4v); g3[5]=F3(float4(q4.w,q5.xyz),q5,e5v); g3[6]=F3(a3v.z,a3v.w,a3v.w);
  g2[0]=F2(q0,e0v); g2[1]=F2(q1,e1v); g2[2]=F2(q2,e2v); g2[3]=F2(q3,e3v); g2[4]=F2(q4,e4v); g2[5]=0;
  float d=dcOf(V.x*(dot(l0v,1)+dot(l1v,1))+V.y*(dot(a0v,1)+dot(a1v,1)),V.x+V.y,8);
#if GROUP==0 || GROUP==3
  P[0]=P[1]=P[2]=P[3]=P[4]=P[5]=P[6]=P[7]=P[8]=P[9]=P[10]=P[11]=P[12]=P[13]=P[14]=P[15]=d;
#else
  P[0]=P[1]=P[2]=P[3]=P[4]=P[5]=P[6]=P[7]=P[8]=P[9]=P[10]=P[11]=P[12]=P[13]=P[14]=P[15]=0;
#endif
#if GROUP==3 || GROUP==0
  if(m==0){ P[0]=P[1]=a0v.x;P[2]=P[3]=a0v.y;P[4]=P[5]=a0v.z;P[6]=P[7]=a0v.w;P[8]=P[9]=a1v.x;P[10]=P[11]=a1v.y;P[12]=P[13]=a1v.z;P[14]=P[15]=a1v.w; }
#endif
#if GROUP==3 || GROUP==0
  if(m==1){ P[0]=P[2]=P[4]=P[6]=P[8]=P[10]=P[12]=P[14]=l0v;P[1]=P[3]=P[5]=P[7]=P[9]=P[11]=P[13]=P[15]=l1v; }
#endif
#if GROUP==3 || GROUP==1
  if(m==3){ DIAG8_3(P) }
#endif
#if GROUP==3 || GROUP==2
  if(m==4){ DIAG8_4(P) }
#endif
#if GROUP==3 || GROUP==2
  if(m==5){ DIAG8_5(P) }
#endif
#if GROUP==3 || GROUP==2
  if(m==6){ DIAG8_6(P) }
#endif
#if GROUP==3 || GROUP==1
  if(m==7){ DIAG8_7(P) }
#endif
#if GROUP==3 || GROUP==2
  if(m==8){ DIAG8_8(P) }
#endif
  addResidual(u,P); put(i,P);
}
// ---- Intra16x16, one quarter ----
void i16(float i:INDEX)
{
  float n4=floor(i*.25)*4, q=i-n4, qy=floor(q*.5), qx=q-2*qy; float4 g0v,g1v; NUMBERS(g0v,g1v,n4)
  Unit u; float4 there=g0v<65535; g0v*=there; u.at=g0v; u.md=0; u.av=float4(there.z,there.x,0,0); float m=g1v.z; float k0v=g1v.x<65535?g1v.x:0;
  { float4 bits=frac(g1v.w*float4(.5,.25,.125,.0625))>=.5; u.ex=dot(bits,float4(0,1,2,3)==q)>0?(g1v.y+q)*16:Base.y; }
  float4 P[16]; float4 LF0,LF1,LF2,LF3,TP0,TP1,TP2,TP3,K0,K; float ia=u.at.x*4,ib=u.at.y*4,il=u.at.z*4+2,im=u.at.w*4+2,ik=k0v*4;
  TWO(LF0,LF1,il) TWO(LF2,LF3,im) TWO(TP0,TP1,ia) TWO(TP2,TP3,ib) TWO(K0,K,ik)
  // plane, DC, vertical and horizontal are all a + b x + c y per four rows: only the start values and steps differ
  float HH=dot(TP2,float4(1,2,3,4))+dot(TP3,float4(5,6,7,8))-dot(TP1,float4(3,2,1,0))-dot(TP0,float4(7,6,5,4))-8*K.w;
  float VV=dot(LF2,float4(1,2,3,4))+dot(LF3,float4(5,6,7,8))-dot(LF1,float4(3,2,1,0))-dot(LF0,float4(7,6,5,4))-8*K.w;
  float b=floor((5*HH+32)*(1.0/64)), c=floor((5*VV+32)*(1.0/64)), a=16*(LF3.w+TP3.w)+16;
  float d=dcOf(u.av.x*dot(LF0+LF1+LF2+LF3,1)+u.av.y*dot(TP0+TP1+TP2+TP3,1),u.av.x+u.av.y,16);
  float4 r0v=a+c*(float4(0,1,2,3)+qy*8-7)+b*(qx*8-7), r1v=r0v+c*4; if(m==2){ r0v=d*32; r1v=d*32; b=0; } if(m==1){ r0v=(qy>0?LF2:LF0)*32; r1v=(qy>0?LF3:LF1)*32; b=0; }
   P[0]=CLP(floor((r0v+b*0)*(1.0/32))); P[1]=CLP(floor((r1v+b*0)*(1.0/32)));  P[2]=CLP(floor((r0v+b*1)*(1.0/32))); P[3]=CLP(floor((r1v+b*1)*(1.0/32)));  P[4]=CLP(floor((r0v+b*2)*(1.0/32))); P[5]=CLP(floor((r1v+b*2)*(1.0/32)));  P[6]=CLP(floor((r0v+b*3)*(1.0/32))); P[7]=CLP(floor((r1v+b*3)*(1.0/32)));  P[8]=CLP(floor((r0v+b*4)*(1.0/32))); P[9]=CLP(floor((r1v+b*4)*(1.0/32)));  P[10]=CLP(floor((r0v+b*5)*(1.0/32))); P[11]=CLP(floor((r1v+b*5)*(1.0/32)));  P[12]=CLP(floor((r0v+b*6)*(1.0/32))); P[13]=CLP(floor((r1v+b*6)*(1.0/32)));  P[14]=CLP(floor((r0v+b*7)*(1.0/32))); P[15]=CLP(floor((r1v+b*7)*(1.0/32))); 
  float4 e=qx>0?TP2:TP0,f=qx>0?TP3:TP1; if(m==0){ P[0]=P[1]=e.x;P[2]=P[3]=e.y;P[4]=P[5]=e.z;P[6]=P[7]=e.w;P[8]=P[9]=f.x;P[10]=P[11]=f.y;P[12]=P[13]=f.z;P[14]=P[15]=f.w; }
  addResidual(u,P); put(i,P);
}
#define EX2(adr,a,b) { float4 e_a=a; float4 e_b=b; float e_i=adr; asm{ alloc export=2 \
 mad eA, e_i, K01, outE \
 mov eM0, e_a \
 mov eM1, e_b }; }
// ---- chroma 4:2:0, a 4x4 quarter of both planes ----
void ic(float i:INDEX)
{
  float own=floor(i*.25), q=i-4*own, qy=floor(q*.5), qx=q-2*qy; float4 g0v,g1v; NUMBERS(g0v,g1v,own)
  float4 there=g0v<65535, V=there; g0v*=there; float m=g1v.x, rs; { float4 bits=frac(g1v.y*float4(.5,.25,.125,.0625))>=.5; rs=dot(bits,float4(0,1,2,3)==q)>0?Base.x+(g0v.w*4+q)*8:Base.y; }
  float4 LU0,LV0,LU1,LV1,TU0,TV0,TU1,TV1,K0,K1; float il=Size.z+g0v.x*8+4,it=Size.z+g0v.y*8,ik=Size.z+g0v.z*8+2;
  FOUR(LU0,LV0,LU1,LV1,il) FOUR(TU0,TV0,TU1,TV1,it) TWO(K0,K1,ik)
  float4 P[8]; float4 tu=qx>0?TU1:TU0,tv=qx>0?TV1:TV0,lu=qy>0?LU1:LU0,lv=qy>0?LV1:LV0; float hl=V.x,ht=V.y,only=abs(qx-qy);
  float dl=(only>0&&qx>0&&ht>0)?0:hl, dt=(only>0&&qy>0&&hl>0)?0:ht;
  float du=dcOf(dl*dot(lu,1)+dt*dot(tu,1),dl+dt,4), dv=dcOf(dl*dot(lv,1)+dt*dot(tv,1),dl+dt,4);
  float2 H={dot(TU1,float4(1,2,3,4))-dot(TU0.xyz,float3(3,2,1))-4*K0.w,dot(TV1,float4(1,2,3,4))-dot(TV0.xyz,float3(3,2,1))-4*K1.w};
  float2 G={dot(LU1,float4(1,2,3,4))-dot(LU0.xyz,float3(3,2,1))-4*K0.w,dot(LV1,float4(1,2,3,4))-dot(LV0.xyz,float3(3,2,1))-4*K1.w};
  float2 b=floor((34*H+32)*(1.0/64)), c=floor((34*G+32)*(1.0/64)), a=16*(float2(LU1.w,LV1.w)+float2(TU1.w,TV1.w))+16;
  float4 r0v=a.xxyy+c.xxyy*(float4(0,1,0,1)+qy*4-3)+b.xxyy*(qx*4-3), r1v=r0v+c.xxyy*2;
  if(m==0){ r0v=float4(du,du,dv,dv)*32; r1v=r0v; b=0; } if(m==1){ r0v=float4(lu.xy,lv.xy)*32; r1v=float4(lu.zw,lv.zw)*32; b=0; }
   P[0]=CLP(floor((r0v+b.xxyy*0)*(1.0/32))); P[4]=CLP(floor((r1v+b.xxyy*0)*(1.0/32)));  P[1]=CLP(floor((r0v+b.xxyy*1)*(1.0/32))); P[5]=CLP(floor((r1v+b.xxyy*1)*(1.0/32)));  P[2]=CLP(floor((r0v+b.xxyy*2)*(1.0/32))); P[6]=CLP(floor((r1v+b.xxyy*2)*(1.0/32)));  P[3]=CLP(floor((r0v+b.xxyy*3)*(1.0/32))); P[7]=CLP(floor((r1v+b.xxyy*3)*(1.0/32))); 
  if(m==2){ P[0]=P[4]=float4(tu.xx,tv.xx);P[1]=P[5]=float4(tu.yy,tv.yy);P[2]=P[6]=float4(tu.zz,tv.zz);P[3]=P[7]=float4(tu.ww,tv.ww); }
  float r=rs*.25,s=r+1; float4 e,f,g,h; RES4(e,f,g,h,r) P[0]=CLP(P[0]+e);P[1]=CLP(P[1]+f);P[2]=CLP(P[2]+g);P[3]=CLP(P[3]+h);
  RES4(e,f,g,h,s) P[4]=CLP(P[4]+e);P[5]=CLP(P[5]+f);P[6]=CLP(P[6]+g);P[7]=CLP(P[7]+h);
  float at=i*8; EX4(at,outQ,P[0],P[1],P[2],P[3]) EX4(at+4,outQ,P[4],P[5],P[6],P[7])
  float4 k0v={P[4].y,P[5].y,P[6].y,P[7].y},k1v={P[4].w,P[5].w,P[6].w,P[7].w},k2v={P[3].xy,P[7].xy},k3v={P[3].zw,P[7].zw};
  float ax=qy>0?Size.z+own*8+qx*2:Size.y, ay=qx>0?Size.z+own*8+4+qy*2:Size.y+4; EX2(ax,k0v,k1v) EX2(ay,k2v,k3v)
}
// ---- I_PCM: 384 samples in twelve cells ----
#if BITS==8
#define CELL8 4
#define BYTES8(a,b,ix) { float iz=ix; float4 h0,h1; asm{ vfetch_full h0.wzyx,iz,vfK,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=2,PrefetchCount=2 \
  vfetch_mini h1.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=1 }; a=h0; b=h1; }
#else // 24 cells, 16 bits per sample
#define CELL8 2
#define BYTES8(a,b,ix) { float iz=ix; float4 h0,h1; asm{ vfetch_full h0.yxwz,iz,vfK,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=4,PrefetchCount=4 \
  vfetch_mini h1.yxwz,DataFormat=FMT_16_16_16_16,NumFormat=integer,Offset=2 }; a=h0; b=h1; }
#endif
void turn(inout float4 a,inout float4 b,inout float4 c,inout float4 d){ float4x4 m={a,b,c,d}; m=transpose(m); a=m[0];b=m[1];c=m[2];d=m[3]; }
void pcmY(float i:INDEX)
{
  float n4=floor(i*.25)*4, q=i-n4, qy=floor(q*.5), qx=q-2*qy; float4 l; asm{ vfetch_full l,n4,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=4,PrefetchCount=1 };
  float ib=l.x*CELL8+qy*16+qx; float4 a[8],b[8],P[16];
  BYTES8(a[0],b[0],ib) BYTES8(a[1],b[1],ib+2) BYTES8(a[2],b[2],ib+4) BYTES8(a[3],b[3],ib+6) BYTES8(a[4],b[4],ib+8) BYTES8(a[5],b[5],ib+10) BYTES8(a[6],b[6],ib+12) BYTES8(a[7],b[7],ib+14)
  turn(a[0],a[1],a[2],a[3]); turn(a[4],a[5],a[6],a[7]); turn(b[0],b[1],b[2],b[3]); turn(b[4],b[5],b[6],b[7]);
  P[0]=a[0];P[2]=a[1];P[4]=a[2];P[6]=a[3];P[1]=a[4];P[3]=a[5];P[5]=a[6];P[7]=a[7];P[8]=b[0];P[10]=b[1];P[12]=b[2];P[14]=b[3];P[9]=b[4];P[11]=b[5];P[13]=b[6];P[15]=b[7]; put(i,P);
}
void pcmC(float i:INDEX)
{
  float own=floor(i*.25), q=i-4*own, qy=floor(q*.5), qx=q-2*qy; float4 l; asm{ vfetch_full l,own,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=4,PrefetchCount=1 };
  float iu=l.x*2*CELL8+64+qy*8+qx, iv_=iu+16; float4 u[4],v[4]; // dwords; one row of 8 samples = 2 dwords
#if BITS==8
#define ROW4(a,ix) { float iz=ix; float4 h0; asm{ vfetch_full h0.wzyx,iz,vfK,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; a=h0; }
#else
#define ROW4(a,ix) { float iz=ix; float4 h0; asm{ vfetch_full h0.yxwz,iz,vfK,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=2,PrefetchCount=2 }; a=h0; }
#endif
  ROW4(u[0],iu) ROW4(u[1],iu+2) ROW4(u[2],iu+4) ROW4(u[3],iu+6) ROW4(v[0],iv_) ROW4(v[1],iv_+2) ROW4(v[2],iv_+4) ROW4(v[3],iv_+6)
  float4 lu=u[3],lv=v[3]; turn(u[0],u[1],u[2],u[3]); turn(v[0],v[1],v[2],v[3]);
  float at=i*8; EX4(at,outQ,float4(u[0].xy,v[0].xy),float4(u[1].xy,v[1].xy),float4(u[2].xy,v[2].xy),float4(u[3].xy,v[3].xy)) EX4(at+4,outQ,float4(u[0].zw,v[0].zw),float4(u[1].zw,v[1].zw),float4(u[2].zw,v[2].zw),float4(u[3].zw,v[3].zw))
  float ax=qy>0?Size.z+own*8+qx*2:Size.y, ay=qx>0?Size.z+own*8+4+qy*2:Size.y+4; EX2(ax,lu,lv) EX2(ay,u[3],v[3])
}
// ---- edge records of inter blocks beside intra blocks. List (vf0): u32 macroblock; edgesY has four vertices for each ----
void edgesY(float i:INDEX)
{
  float4 l,le,lf; float n=floor(i*.25), q=i-4*n; asm{ vfetch_full l,n,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 };
  float bn=l.x*4+q; asm{ vfetch_full le,bn,vfB,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=2,Offset=1,PrefetchCount=1 }; lf=(Size.w+i)*4;
  float2 uv=le.xy; float4 tA,tB,tm0,tm1,tm2,tm3,tm4,tm5,tm6; 
  TF(tm0,uv,Cur,0.5,1.5) TF(tm1,uv,Cur,1.5,1.5) TF(tm2,uv,Cur,2.5,1.5) TF(tm3,uv,Cur,3.5,1.5) TF(tm4,uv,Cur,4.5,1.5) TF(tm5,uv,Cur,5.5,1.5) TF(tm6,uv,Cur,6.5,1.5) TF(tB,uv,Cur,7.5,1.5) TF(tA,uv,Cur,7.5,0.5)
  float4 a={tm0.w,tm1.w,tm2.w,tm3.w}, b={tm4.w,tm5.w,tm6.w,tB.w}; EX4(lf.x,outE,a,b,tA,tB)
}
void edgesC(float i:INDEX)
{
  float4 l,le,lf; asm{ vfetch_full l,i,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 };
  float bn=l.x*4; asm{ vfetch_full le,bn,vfB,DataFormat=FMT_16_16,NumFormat=integer,Signed=true,Stride=2,Offset=1,PrefetchCount=1 }; lf=Size.z+(Base.z+i)*8;
  float2 uv=le.xy; float4 tm0,tm1,tm2,tm3,tm4,tm5,tm6,tm7,tn0,tn1,tn2;
  TF(tm0,uv,Cur,0.5,3.5) TF(tm1,uv,Cur,1.5,3.5) TF(tm2,uv,Cur,2.5,3.5) TF(tm3,uv,Cur,3.5,3.5) TF(tm4,uv,Cur,4.5,3.5) TF(tm5,uv,Cur,5.5,3.5) TF(tm6,uv,Cur,6.5,3.5) TF(tm7,uv,Cur,7.5,3.5)
  TF(tn0,uv,Cur,7.5,0.5) TF(tn1,uv,Cur,7.5,1.5) TF(tn2,uv,Cur,7.5,2.5)
  float4 a={tm0.y,tm1.y,tm2.y,tm3.y},b={tm0.w,tm1.w,tm2.w,tm3.w},c={tm4.y,tm5.y,tm6.y,tm7.y},d={tm4.w,tm5.w,tm6.w,tm7.w};
  EX4(lf.x,outE,a,b,c,d) float at=lf.x+4; float4 e={tn0.xy,tn1.xy},f={tn0.zw,tn1.zw},g={tn2.xy,tm7.xy},h={tn2.zw,tm7.zw}; EX4(at,outE,e,f,g,h)
}
