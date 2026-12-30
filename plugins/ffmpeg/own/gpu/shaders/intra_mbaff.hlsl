// Intra prediction in frames with macroblock pairs (MBAFF), by dependency levels, directly in packed macroblocks (layout: waves.hlsl). The
// neighbouring samples come from there too, wherever the CPU says (lists_mbaff.h): a frame macroblock beside a field pair takes its left column
// alternately from both field macroblocks, a field macroblock beside a frame pair every second line. The prediction itself is that of intra.hlsl.
// Record (vf0), 8 dwords. Sample = 8 * element + line in the element, NONE = not available
//   i4, i8  0 row above | 1 row above right | 2 corner | 3 left: 8 * element + kind | 4 left, second | 5 modes | 6 residual block | 7 own block
//   i16     0 row above | 1 corner | 2, 3 left, upper half | 4, 5 left, lower half | 6 u16 first residual block, mask | 7 u16 first own block, mode     (4 vertices)
//   ic      0 row above | 1 corner | 2, 3 left, lines 0..3 | 4, 5 left, lines 4..7 | 6 u16 macroblock, mode | 7 mask of the coded quarters            (4 vertices)
//   pcm     0 first cell | 7 first own block (luma) or macroblock (chroma)                                                                       (4 vertices)
// Kinds of left: 0 the column as it is; 1 field pair beside a frame macroblock: lines of the element and of the second one in turn; 2 frame pair beside a
// field macroblock: every second line, second = parity.
#include "intra.hlsl"
sampler vfO:register(vf5); // packed chroma; vfE = packed luma
#define NONE 16777215
#define REC(h0,h1,ix) asm{ vfetch_full h0,ix,vfU,DataFormat=FMT_32_32_32_32,NumFormat=integer,Stride=8,PrefetchCount=8 \
  vfetch_mini h1,DataFormat=FMT_32_32_32_32,NumFormat=integer,Offset=4 };
#define ONEEL(a,s,ix) { float iz=ix; float4 h0; asm{ vfetch_full h0,iz,s,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD1 }; a=h0; }
#define FOUREL(a,b,c,d,s,ix) { float iz=ix; float4 h0,h1,h2,h3; asm{ vfetch_full h0,iz,s,DataFormat=SFMT,NumFormat=integer,Stride=SD1,PrefetchCount=SD4 \
  US(h1,SD1) \
  US(h2,SD2) \
  US(h3,SD3) }; a=h0;b=h1;c=h2;d=h3; }
struct Place{float el,line_,there;};
Place where(float v){ Place p; p.there=v<NONE; v*=p.there; p.el=floor(v*.125); p.line_=v-8*p.el; return p; }
float4 pick4(float4 a,float4 b,float4 c,float4 d,float l){ return l<1?float4(a.x,b.x,c.x,d.x):l<2?float4(a.y,b.y,c.y,d.y):l<3?float4(a.z,b.z,c.z,d.z):float4(a.w,b.w,c.w,d.w); }
float pick1(float4 a,float l){ return dot(a,float4(0,1,2,3)==l); }
// eight samples of a line, from the beginning of an 8x8 block
#define ROW8(r0,r1,v,ok) { Place q_=where(v); float4 a_,b_,c_,d_; float e_=q_.el, g_=e_+8; FOUREL(a_,b_,c_,d_,vfE,e_) r0=pick4(a_,b_,c_,d_,q_.line_); FOUREL(a_,b_,c_,d_,vfE,g_) r1=pick4(a_,b_,c_,d_,q_.line_); ok=q_.there; }
#define SAMPLE1(r,s,v,ok) { Place q_=where(v); float4 a_; ONEEL(a_,s,q_.el) r=pick1(a_,q_.line_); ok=q_.there; }
// eight lines of a left column
#define LEFT8(l0v,l1v,val,sec,ok) { Place q_=where(val); float4 a_,b_,c_,d_; float e_=q_.el, f_=q_.line_>.5&&q_.line_<1.5?sec:e_+4; ONEEL(a_,vfE,e_) ONEEL(b_,vfE,f_) l0v=a_; l1v=b_; \
  if(q_.line_==1){ l0v=float4(a_.x,b_.x,a_.y,b_.y); l1v=float4(a_.z,b_.z,a_.w,b_.w); } \
  if(q_.line_==2){ float g_=e_+32,h_=e_+36; ONEEL(c_,vfE,g_) ONEEL(d_,vfE,h_) l0v=sec>0?float4(a_.yw,b_.yw):float4(a_.xz,b_.xz); l1v=sec>0?float4(c_.yw,d_.yw):float4(c_.xz,d_.xz); } ok=q_.there; }
void out8(float block,float4 P[16]){ float at=block*16; EX4(at,outR,P[0],P[2],P[4],P[6]) EX4(at+4,outR,P[1],P[3],P[5],P[7]) EX4(at+8,outR,P[8],P[10],P[12],P[14]) EX4(at+12,outR,P[9],P[11],P[13],P[15]) }
Near nearM(float4 g0v,float4 g1v,out float4 V)
{
  Near n; float4 a0x,a1x,b0x,b1x,c0x,c1x; float t,r,c,l,m; ROW8(a0x,a1x,g0v.x,t) ROW8(b0x,b1x,g0v.y,r) LEFT8(c0x,c1x,g0v.w,g1v.x,l) SAMPLE1(m,vfE,g0v.z,c)
  n.T0=a0x;n.T1=a1x;n.L0=c0x;n.L1=c1x;n.M=m;n.T2=r>0?b0x:a1x.wwww;n.T3=r>0?b1x:a1x.wwww; V=float4(l,t,r,c); return n;
}
Unit bytesOf(float i,float4 g1v){ Unit u; float4 h1; asm{ vfetch_full h1,i,vfU,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,Offset=5,PrefetchCount=1 }; u.at=0; u.md=h1; u.av=0; u.ex=g1v.z*16; return u; }
void i4m(float i:INDEX)
{
  float4 g0v,g1v,V; REC(g0v,g1v,i) Unit u=bytesOf(i,g1v); Near n=nearM(g0v,g1v,V); float4 A[4],B[4],C[4],D[4],a,b,c,d; float r=u.ex.x*.25;
  block4(u.md.x,V.x,V.y,n.L0,n.M,n.T0,n.T1,A); RES4(a,b,c,d,r) A[0]=CLP(A[0]+a);A[1]=CLP(A[1]+b);A[2]=CLP(A[2]+c);A[3]=CLP(A[3]+d);
  float r2=r+2; block4(u.md.y,1,V.y,A[3],n.T0.w,n.T1,n.T2,B); RES4(a,b,c,d,r2) B[0]=CLP(B[0]+a);B[1]=CLP(B[1]+b);B[2]=CLP(B[2]+c);B[3]=CLP(B[3]+d);
  float4 la={A[0].w,A[1].w,A[2].w,A[3].w}, lb={B[0].w,B[1].w,B[2].w,B[3].w}; float r1=r+1,r3=r+3;
  block4(u.md.z,V.x,1,n.L1,n.L0.w,la,lb,C); RES4(a,b,c,d,r1) C[0]=CLP(C[0]+a);C[1]=CLP(C[1]+b);C[2]=CLP(C[2]+c);C[3]=CLP(C[3]+d);
  block4(u.md.w,1,1,C[3],la.w,lb,lb.wwww,D); RES4(a,b,c,d,r3) D[0]=CLP(D[0]+a);D[1]=CLP(D[1]+b);D[2]=CLP(D[2]+c);D[3]=CLP(D[3]+d);
  float4 P[16]={A[0],C[0],A[1],C[1],A[2],C[2],A[3],C[3],B[0],D[0],B[1],D[1],B[2],D[2],B[3],D[3]}; out8(g1v.w,P);
}
void i8m(float i:INDEX)
{
  float4 g0v,g1v,V; REC(g0v,g1v,i) Unit u=bytesOf(i,g1v); Near n=nearM(g0v,g1v,V); float4 P[16]; float m=u.md.x;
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
  addResidual(u,P); out8(g1v.w,P);
}
void i16m(float i:INDEX)
{
  float n4=floor(i*.25), q=i-4*n4, qy=floor(q*.5), qx=q-2*qy; float4 g0v,g1v,s0v,s1v; REC(g0v,g1v,n4) asm{ vfetch_full s0v,n4,vfU,DataFormat=FMT_16_16,NumFormat=integer,Stride=8,Offset=6,PrefetchCount=1 }; asm{ vfetch_full s1v,n4,vfU,DataFormat=FMT_16_16,NumFormat=integer,Stride=8,Offset=7,PrefetchCount=1 };
  Unit u; u.at=0; u.md=0; float m=s1v.y; { float4 bits=frac(s0v.y*float4(.5,.25,.125,.0625))>=.5; u.ex=dot(bits,float4(0,1,2,3)==q)>0?(s0v.x+q)*16:Base.y; }
  float4 P[16]; float4 LF0,LF1,LF2,LF3,TP0,TP1,TP2,TP3,K=0; float okT,okL,ok_,kk; ROW8(TP0,TP1,g0v.x,okT) float tr=g0v.x+128; if(okT<=0)tr=NONE; ROW8(TP2,TP3,tr,ok_) LEFT8(LF0,LF1,g0v.z,g0v.w,okL) LEFT8(LF2,LF3,g1v.x,g1v.y,ok_) SAMPLE1(kk,vfE,g0v.y,ok_) K.w=kk; u.av=float4(okL,okT,0,0);
  // plane, DC, vertical and horizontal are all a + b x + c y per four rows: only the start values and steps differ
  float HH=dot(TP2,float4(1,2,3,4))+dot(TP3,float4(5,6,7,8))-dot(TP1,float4(3,2,1,0))-dot(TP0,float4(7,6,5,4))-8*K.w;
  float VV=dot(LF2,float4(1,2,3,4))+dot(LF3,float4(5,6,7,8))-dot(LF1,float4(3,2,1,0))-dot(LF0,float4(7,6,5,4))-8*K.w;
  float b=floor((5*HH+32)*(1.0/64)), c=floor((5*VV+32)*(1.0/64)), a=16*(LF3.w+TP3.w)+16;
  float d=dcOf(u.av.x*dot(LF0+LF1+LF2+LF3,1)+u.av.y*dot(TP0+TP1+TP2+TP3,1),u.av.x+u.av.y,16);
  float4 r0v=a+c*(float4(0,1,2,3)+qy*8-7)+b*(qx*8-7), r1v=r0v+c*4; if(m==2){ r0v=d*32; r1v=d*32; b=0; } if(m==1){ r0v=(qy>0?LF2:LF0)*32; r1v=(qy>0?LF3:LF1)*32; b=0; }
   P[0]=CLP(floor((r0v+b*0)*(1.0/32))); P[1]=CLP(floor((r1v+b*0)*(1.0/32)));  P[2]=CLP(floor((r0v+b*1)*(1.0/32))); P[3]=CLP(floor((r1v+b*1)*(1.0/32)));  P[4]=CLP(floor((r0v+b*2)*(1.0/32))); P[5]=CLP(floor((r1v+b*2)*(1.0/32)));  P[6]=CLP(floor((r0v+b*3)*(1.0/32))); P[7]=CLP(floor((r1v+b*3)*(1.0/32)));  P[8]=CLP(floor((r0v+b*4)*(1.0/32))); P[9]=CLP(floor((r1v+b*4)*(1.0/32)));  P[10]=CLP(floor((r0v+b*5)*(1.0/32))); P[11]=CLP(floor((r1v+b*5)*(1.0/32)));  P[12]=CLP(floor((r0v+b*6)*(1.0/32))); P[13]=CLP(floor((r1v+b*6)*(1.0/32)));  P[14]=CLP(floor((r0v+b*7)*(1.0/32))); P[15]=CLP(floor((r1v+b*7)*(1.0/32))); 
  float4 e=qx>0?TP2:TP0,f=qx>0?TP3:TP1; if(m==0){ P[0]=P[1]=e.x;P[2]=P[3]=e.y;P[4]=P[5]=e.z;P[6]=P[7]=e.w;P[8]=P[9]=f.x;P[10]=P[11]=f.y;P[12]=P[13]=f.z;P[14]=P[15]=f.w; }
  addResidual(u,P); out8(s1v.x+q,P);
}
// four lines of both planes of a left column
#define LEFT4(cb,cr,val,sec,ok) { Place q_=where(val); float4 a_,b_,c_,d_; float e_=q_.el, f_=q_.line_>.5&&q_.line_<1.5?sec:e_+4; ONEEL(a_,vfO,e_) ONEEL(b_,vfO,f_) cb=float4(a_.xy,b_.xy); cr=float4(a_.zw,b_.zw); \
  if(q_.line_==1){ cb=float4(a_.x,b_.x,a_.y,b_.y); cr=float4(a_.z,b_.z,a_.w,b_.w); } \
  if(q_.line_==2){ float g_=e_+16,h_=e_+20; ONEEL(c_,vfO,g_) ONEEL(d_,vfO,h_) cb=sec>0?float4(a_.y,b_.y,c_.y,d_.y):float4(a_.x,b_.x,c_.x,d_.x); cr=sec>0?float4(a_.w,b_.w,c_.w,d_.w):float4(a_.z,b_.z,c_.z,d_.z); } ok=q_.there; }
void icm(float i:INDEX)
{
  float own=floor(i*.25), q=i-4*own, qy=floor(q*.5), qx=q-2*qy; float4 g0v,g1v,s0v; REC(g0v,g1v,own) asm{ vfetch_full s0v,own,vfU,DataFormat=FMT_16_16,NumFormat=integer,Stride=8,Offset=6,PrefetchCount=1 };
  float m=s0v.y, rs; { float4 bits=frac(g1v.w*float4(.5,.25,.125,.0625))>=.5; rs=dot(bits,float4(0,1,2,3)==q)>0?Base.x+(s0v.x*4+q)*8:Base.y; }
  float4 LU0,LV0,LU1,LV1,TU0,TV0,TU1,TV1,K0=0,K1=0; float t,l0,l1_; Place up=where(g0v.x),co=where(g0v.y); t=up.there;
  { float4 a_,b_,c_,d_; float e_=up.el,f_=e_+8; FOUREL(a_,b_,c_,d_,vfO,e_) TU0=up.line_>0?float4(a_.y,b_.y,c_.y,d_.y):float4(a_.x,b_.x,c_.x,d_.x); TV0=up.line_>0?float4(a_.w,b_.w,c_.w,d_.w):float4(a_.z,b_.z,c_.z,d_.z);
    FOUREL(a_,b_,c_,d_,vfO,f_) TU1=up.line_>0?float4(a_.y,b_.y,c_.y,d_.y):float4(a_.x,b_.x,c_.x,d_.x); TV1=up.line_>0?float4(a_.w,b_.w,c_.w,d_.w):float4(a_.z,b_.z,c_.z,d_.z); ONEEL(a_,vfO,co.el) K0.w=co.line_>0?a_.y:a_.x; K1.w=co.line_>0?a_.w:a_.z; }
  LEFT4(LU0,LV0,g0v.z,g0v.w,l0) LEFT4(LU1,LV1,g1v.x,g1v.y,l1_) float4 V=float4(qy>0?l1_:l0,t,0,0); // each half has its own left column: with constrained intra prediction only one may be there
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
  float at=(s0v.x*4+q)*8; EX4(at,outQ,P[0],P[1],P[2],P[3]) EX4(at+4,outQ,P[4],P[5],P[6],P[7])
}
void pcmYm(float i:INDEX)
{
  float n4=floor(i*.25), q=i-4*n4, qy=floor(q*.5), qx=q-2*qy; float4 l; asm{ vfetch_full l,n4,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=8,PrefetchCount=1 }; float4 o; asm{ vfetch_full o,n4,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=8,Offset=7,PrefetchCount=1 };
  float ib=l.x*CELL8+qy*16+qx; float4 a[8],b[8],P[16];
  BYTES8(a[0],b[0],ib) BYTES8(a[1],b[1],ib+2) BYTES8(a[2],b[2],ib+4) BYTES8(a[3],b[3],ib+6) BYTES8(a[4],b[4],ib+8) BYTES8(a[5],b[5],ib+10) BYTES8(a[6],b[6],ib+12) BYTES8(a[7],b[7],ib+14)
  turn(a[0],a[1],a[2],a[3]); turn(a[4],a[5],a[6],a[7]); turn(b[0],b[1],b[2],b[3]); turn(b[4],b[5],b[6],b[7]);
  P[0]=a[0];P[2]=a[1];P[4]=a[2];P[6]=a[3];P[1]=a[4];P[3]=a[5];P[5]=a[6];P[7]=a[7];P[8]=b[0];P[10]=b[1];P[12]=b[2];P[14]=b[3];P[9]=b[4];P[11]=b[5];P[13]=b[6];P[15]=b[7]; out8(o.x+q,P);
}
void pcmCm(float i:INDEX)
{
  float own=floor(i*.25), q=i-4*own, qy=floor(q*.5), qx=q-2*qy; float4 l; asm{ vfetch_full l,own,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=8,PrefetchCount=1 }; float4 o; asm{ vfetch_full o,own,vfU,DataFormat=FMT_32,NumFormat=integer,Stride=8,Offset=7,PrefetchCount=1 };
  float iu=l.x*2*CELL8+64+qy*8+qx, iv_=iu+16; float4 u[4],v[4]; // dwords; one row of 8 samples = 2 dwords
#if BITS==8
#define ROW4(a,ix) { float iz=ix; float4 h0; asm{ vfetch_full h0.wzyx,iz,vfK,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; a=h0; }
#else
#define ROW4(a,ix) { float iz=ix; float4 h0; asm{ vfetch_full h0.yxwz,iz,vfK,DataFormat=FMT_16_16_16_16,NumFormat=integer,Stride=2,PrefetchCount=2 }; a=h0; }
#endif
  ROW4(u[0],iu) ROW4(u[1],iu+2) ROW4(u[2],iu+4) ROW4(u[3],iu+6) ROW4(v[0],iv_) ROW4(v[1],iv_+2) ROW4(v[2],iv_+4) ROW4(v[3],iv_+6)
  float4 lu=u[3],lv=v[3]; turn(u[0],u[1],u[2],u[3]); turn(v[0],v[1],v[2],v[3]);
  float at=(o.x*4+q)*8; EX4(at,outQ,float4(u[0].xy,v[0].xy),float4(u[1].xy,v[1].xy),float4(u[2].xy,v[2].xy),float4(u[3].xy,v[3].xy)) EX4(at+4,outQ,float4(u[0].zw,v[0].zw),float4(u[1].zw,v[1].zw),float4(u[2].zw,v[2].zw),float4(u[3].zw,v[3].zw))
}
