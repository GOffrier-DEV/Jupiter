// Strengths of the edges with two neighbours in frames with macroblock pairs: see the head of mbaff.hlsl. One vertex per macroblock.
#include "common.hlsl"
sampler vfM:register(vf3); sampler vfS:register(vf4); float4 outX:register(c5); float4 Size:register(c4); float4 tabA[52]:register(c8); float4 tabB[52]:register(c60); float4 Qpc[52]:register(c112);
#define MBS vfM
#define MBW Size.x
#include "mbaff_top.hlsl"
struct Mb{float kind,qp,slice;float2 nz;}; // nz: coefficient bits in raster order, rows 0, 1 | 2, 3
Mb mb(float m)
{
  Mb o; float a=m*16; float4 h0,h1,h2; asm{ vfetch_full h0.wzyx,a,vfM,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=4
    vfetch_mini h1,DataFormat=FMT_16_16,NumFormat=integer,Offset=1
    vfetch_mini h2,DataFormat=FMT_16_16,NumFormat=integer,Offset=3 }; o.kind=h0.x; o.qp=h0.z>127?h0.z-256:h0.z; o.slice=h1.y;
  float2 by; by.y=floor(h2.y*(1.0/256)); by.x=h2.y-256*by.y; float2 b6=floor(by*(1.0/64)), b4=floor(by*(1.0/16)), b2=floor(by*.25); o.nz=(by-4*b2)+4*(b4-4*b6)+16*(b2-4*b4)+64*b6; return o;
}
#define BIT(v,k) (frac((v)*(k))>=.5) /* k = 1 / 2^(bit + 1) */
float4 leftColumn(Mb a){ return BIT(a.nz.xxyy,float4(.5,.03125,.5,.03125)); }        // column 0 of rows 0..3
float4 rightColumn(Mb a){ return BIT(a.nz.xxyy,float4(.0625,.00390625,.0625,.00390625)); }
float4 upperRow(Mb a){ return BIT(a.nz.x,float4(.5,.25,.125,.0625)); }
float4 lowerRow(Mb a){ return BIT(a.nz.y,float4(.03125,.015625,.0078125,.00390625)); }
float qc(float q,float d){ float c=clamp(q+d,52-QN,51); return c<0?c:Qpc[max(c,0)].x; }
#define AV(a,b) floor(((a)+(b))*.5+.5)
float code(float s,float4 t){ return s>3?255:s>2?t.w:s>1?t.z:s>0?t.y:0; }
float4 codes(float4 s,float4 t0v,float4 t1v,float4 pick){ return float4(code(s.x,pick.x>0?t1v:t0v),code(s.y,pick.y>0?t1v:t0v),code(s.z,pick.z>0?t1v:t0v),code(s.w,pick.w>0?t1v:t0v)); }
void write6(float at,Mb c,Mb a,Mb b,float4 s0v,float4 s1v,float4 p0v,float4 p1v,float4 par,float2 off)
{
  float2 qy=AV(c.qp,float2(a.qp,b.qp)), qu=AV(qc(c.qp,off.x),float2(qc(a.qp,off.x),qc(b.qp,off.x))), qv=AV(qc(c.qp,off.y),float2(qc(a.qp,off.y),qc(b.qp,off.y)));
#define IA(q) tabA[clamp(q+par.z,0,51)]
#define IB(q) tabB[clamp(q+par.w,0,51)].x
  float4 ya=IA(qy.x),yb=IA(qy.y),ua=IA(qu.x),ub=IA(qu.y),va=IA(qv.x),vb=IA(qv.y);
  EX4(at,outX,codes(s0v,ya,yb,p0v),codes(s1v,ya,yb,p1v),codes(s0v,ua,ub,p0v),codes(s1v,ua,ub,p1v))
  EX4(at+4,outX,codes(s0v,va,vb,p0v),codes(s1v,va,vb,p1v),float4(ya.x,IB(qy.x),yb.x,IB(qy.y)),float4(ua.x,IB(qu.x),ub.x,IB(qu.y)))
  EX4(at+8,outX,float4(va.x,IB(qv.x),vb.x,IB(qv.y)),0,0,0)
}
void extra(float i:INDEX)
{
  Pair p=pairOf(i); Mb c=mb(i); float y=floor(i/MBW+.0001), x=i-y*MBW, odd=y-2*floor(y*.5), is=c.slice*724; float4 par,off;
  asm{ vfetch_full par.wzyx,is,vfS,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Stride=1,PrefetchCount=2
    vfetch_mini off.wzyx,DataFormat=FMT_8_8_8_8,NumFormat=integer,Signed=true,Offset=1 }; // type, filter, alpha, beta | chroma QP offsets
  float L=max(i-odd*MBW-1,0), lf=fieldOf(L); Mb a=mb(L), b=mb(L+MBW); float on=(par.y!=1)*(x>0)*(lf!=p.field)*(par.y<2||a.slice==c.slice);
  float4 cl=leftColumn(c), ar=rightColumn(a), br=rightColumn(b), s0v,s1v,p0v,p1v; float ai=c.kind>0||a.kind>0, bi=c.kind>0||b.kind>0;
  if(p.field>0){ s0v=ai>0?4:1+max(cl.xxyy,ar); s1v=bi>0?4:1+max(cl.zzww,br); p0v=0; p1v=1; } // segments 0..3 against the upper frame macroblock, rows 0..3
  else { float2 ra=odd>0?ar.zw:ar.xy, rb=odd>0?br.zw:br.xy; s0v=float4(ai>0?4:1+max(cl.x,ra.x),bi>0?4:1+max(cl.x,rb.x),ai>0?4:1+max(cl.y,ra.x),bi>0?4:1+max(cl.y,rb.x)); s1v=float4(ai>0?4:1+max(cl.z,ra.y),bi>0?4:1+max(cl.z,rb.y),ai>0?4:1+max(cl.w,ra.y),bi>0?4:1+max(cl.w,rb.y)); p0v=float4(0,1,0,1); p1v=p0v; }
  float at=i*32; write6(at,c,a,b,s0v*on,s1v*on,p0v,p1v,par,off.xy);
  float U=max(i-2*MBW,0); a=mb(U); b=mb(U+MBW); on=(par.y!=1)*(p.kind==2)*(p.up>=0)*(par.y<2||a.slice==c.slice); ai=c.kind>0||a.kind>0; bi=c.kind>0||b.kind>0; cl=upperRow(c);
  s0v=ai>0?3:1+max(cl,lowerRow(a)); s1v=bi>0?3:1+max(cl,lowerRow(b)); write6(at+16,c,a,b,s0v*on,s1v*on,0,1,par,off.xy);
}
