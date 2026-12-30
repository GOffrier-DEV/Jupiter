// H.264 chroma loop filter, 4:2:0, Cb and Cr together, all of the picture at once, OUT of place.
// One vertex = the 4x4 samples of both planes around one crossing of a vertical and a horizontal edge (2 samples to each side); no
// other crossing changes them. Texel = (Cb row 2j, Cb 2j+1, Cr 2j, Cr 2j+1): a vertical edge filters four lines in one register.
// THE TARGET IS SHIFTED by 2 columns and one texel row (2 lines): there each crossing is one whole block of 4 x 2 texels, 32 bytes in a
// row, instead of four pieces of 8 bytes. Prediction adds the shift to its coordinates. The outermost two columns
// and one texel row on each side hold unfiltered samples: the pass that writes the picture's border must overwrite them.
// EX, EY: position of the crossing in the macroblock (0 = on its left / top edge, 1 = in the middle). The order of the four half edges:
//   (0,0): V above, H left, V below, H right     (1,0),(1,1): V above, V below, H left, H right     (0,1): H left, V above, V below, H right
// Vertices: (W+1-EX) * (H+1-EY) crossings, row by row. Parameters (vf0): 16 dwords per MB, see params.hlsl, one MB more with zeros for
// everything outside. Targets (vf1): element offset per vertex, one table per EX, EY and picture size.
#include "common.hlsl"
#ifndef EX
#define EX 1
#endif
#ifndef EY
#define EY 1
#endif
sampler vfP:register(vf0); sampler vfT:register(vf1); sampler2D Cur:register(s0); float4 outR:register(c0);
float4 Size:register(c1); // x: MBs per row, y: MB rows, z: W+1-EX, w: x*y = number of the MB for outside
// One edge; tc: Cb, Cr: tc0+1 in the 8 bit scale, 0 = off, 255 = strong (only possible on macroblock edges: ce1, he1).
// Written as macros that make two functions: with a constant argument instead fxc 21256 mixes the two up (test/loop_test.js finds it).
#define NORMAL float4 d0=A0-B0, al=ab.xxzz*SCL, be=ab.yyww*SCL; float4 on=(abs(d0)<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be); \
  float4 t=(BITS==8?tc.xxyy:max(tc.xxyy*SCL-(SCL-1),0))*on; float4 d=min(max(floor((A1-B1)*.125-d0*.5+.5),-t),t); \
  float4 a=clamp(A0+d,0,MAXV), b=clamp(B0-d,0,MAXV);
void ce0(float4 A1,inout float4 A0,inout float4 B0,float4 B1,float4 ab,float2 tc){ NORMAL A0=a; B0=b; }
void ce1(float4 A1,inout float4 A0,inout float4 B0,float4 B1,float4 ab,float2 tc)
{ NORMAL float4 s=tc.xxyy-254, sa=floor((2*A1+A0+B1)*.25+.5), sb=floor((2*B1+B0+A1)*.25+.5); sa=on>0?sa:A0; sb=on>0?sb:B0; A0=s>0?sa:a; B0=s>0?sb:b; }
// horizontal edge, two columns
#define HE(name,edge) void name(inout float4 Ua,inout float4 Ub,inout float4 La,inout float4 Lb,float4 ab,float2 tc) \
{ float4 A1={Ua.x,Ub.x,Ua.z,Ub.z}, A0={Ua.y,Ub.y,Ua.w,Ub.w}, B0={La.x,Lb.x,La.z,Lb.z}, B1={La.y,Lb.y,La.w,Lb.w}; \
  edge(A1,A0,B0,B1,ab,tc); Ua.yw=A0.xz; Ub.yw=A0.yw; La.xz=B0.xz; Lb.xz=B0.yw; }
HE(he0,ce0)
HE(he1,ce1)
#if EX
#define CEV ce0
#else
#define CEV ce1
#endif
#if EY
#define HEH he0
#else
#define HEH he1
#endif
// parameters of MB (x,y), direction D, edge E (0 edge of the MB, 1 inner)
struct Set{float4 cb,cr,ab;};
Set fetchSet(float x,float y,uniform int D,uniform int E)
{
  float2 k={x,y}; float inside=(x>=0)*(y>=0)*(x<Size.x)*(y<Size.y); float m=(inside>0?y*Size.x+x:Size.w)*2+D; float4 h0,h1,h2; Set s;
#define ONE(o1,o2,o3) asm{ vfetch_full h0,m,vfP,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=8,Offset=o1,PrefetchCount=5 \
  vfetch_mini h1,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=o2 \
  vfetch_mini h2,DataFormat=FMT_8_8_8_8,NumFormat=integer,Offset=o3 };
  if(E){ ONE(1,3,5) } else { ONE(0,2,4) }
  s.cb=h0; s.cr=h1; s.ab=h2; return s;
}
void main(float i:INDEX)
{
  float y=floor(i/Size.z+.0001), x=i-y*Size.z; float at; float4 tg; asm{ vfetch_full tg,i,vfT,DataFormat=FMT_32,NumFormat=integer,Stride=1,PrefetchCount=1 }; at=tg.x;
  float2 u=float2(x*8+EX*4,y*4+EY*2); float4 a0x,a1x,a2x,a3x,b0x,b1x,b2x,b3x;
  TF(a0x,u,Cur,-1.5,-0.5) TF(a1x,u,Cur,-0.5,-0.5) TF(a2x,u,Cur,0.5,-0.5) TF(a3x,u,Cur,1.5,-0.5)
  TF(b0x,u,Cur,-1.5,0.5) TF(b1x,u,Cur,-0.5,0.5) TF(b2x,u,Cur,0.5,0.5) TF(b3x,u,Cur,1.5,0.5)
#if EY
  Set V=fetchSet(x,y,0,EX);
#define VU CEV(a0x,a1x,a2x,a3x,V.ab,float2(V.cb.y,V.cr.y));
#define VL CEV(b0x,b1x,b2x,b3x,V.ab,float2(V.cb.z,V.cr.z));
#else
  Set V=fetchSet(x,y-1,0,EX), G=fetchSet(x,y,0,EX);
#define VU CEV(a0x,a1x,a2x,a3x,V.ab,float2(V.cb.w,V.cr.w));
#define VL CEV(b0x,b1x,b2x,b3x,G.ab,float2(G.cb.x,G.cr.x));
#endif
#if EX
  Set K=fetchSet(x,y,1,EY);
#define HL HEH(a0x,a1x,b0x,b1x,K.ab,float2(K.cb.y,K.cr.y));
#define HR HEH(a2x,a3x,b2x,b3x,K.ab,float2(K.cb.z,K.cr.z));
  VU VL HL HR
#else
  Set K=fetchSet(x-1,y,1,EY), J=fetchSet(x,y,1,EY);
#define HL HEH(a0x,a1x,b0x,b1x,K.ab,float2(K.cb.w,K.cr.w));
#define HR HEH(a2x,a3x,b2x,b3x,J.ab,float2(J.cb.x,J.cr.x));
#if EY
  HL VU VL HR
#else
  VU HL VL HR
#endif
#endif
#if PACK // one export block of 32 bytes (16_16_16_16, unsigned)
  EX8(at,outR,a0x,a1x,a2x,a3x,b0x,b1x,b2x,b3x)
#else
  EX4(at,outR,a0x,a1x,a2x,a3x) EX4(at+4,outR,b0x,b1x,b2x,b3x)
#endif
}
