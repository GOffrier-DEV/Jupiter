// Loop filter in the order of the standard for frames with macroblock pairs (MBAFF). Packed macroblocks and helpers of waves.hlsl; the plain cases use
// its lumaV and chromaV. Here: horizontal edges with a given macroblock above, and the edges between frame and field pairs (kinds: lists_mbaff.h).
// List (vf0), 2 dwords: macroblock | macroblock above. vf7: strengths of the edges with two neighbours (mbaff_extra.hlsl).
#define LSTEP 2
#include "waves.hlsl"
sampler vfZ:register(vf7);
#define ENTRY(m,u,n) float m,u; { float in_=n; float4 h; asm{ vfetch_full h,in_,vfL,DataFormat=FMT_32_32,NumFormat=integer,Stride=2,PrefetchCount=2 }; m=h.x; u=h.y; }
// one direction's edge with different values per line: t = tc0 + 1, 0 = off, 255 = strong
void edge4(float4 A3,inout float4 A2,inout float4 A1,inout float4 A0,inout float4 B0,inout float4 B1,inout float4 B2,float4 B3,float4 al,float4 be,float4 t)
{
  al*=SCL; be*=SCL; float4 dd=abs(A0-B0), on=(dd<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be)*(t>0), ap=abs(A2-A0)<be, aq=abs(B2-B0)<be, k=t>254;
  float4 tc=(t-1)*SCL, tt=(tc+ap+aq)*on, d=min(max(floor((A1-B1)*.125-(A0-B0)*.5+.5),-tt),tt), av=floor((A0+B0)*.5+.5), tp=tc*on*ap, tq=tc*on*aq;
  float4 a1n=A1+min(max(floor((av+A2)*.5-A1),-tp),tp), b1n=B1+min(max(floor((av+B2)*.5-B1),-tq),tq), a0n=clamp(A0+d,0,MAXV), b0n=clamp(B0-d,0,MAXV);
  float4 sm=on*(dd<floor(al*.25)+2), fa=sm*ap, fb=sm*aq, s=A0+B0, u=A2+A1+s, w=B2+B1+s;
  float4 a0s=fa>0?floor((u+A1+s+B1)*.125+.5):(on>0?floor((2*A1+A0+B1)*.25+.5):A0), a1s=fa>0?floor(u*.25+.5):A1, a2s=fa>0?floor((2*(A3+A2)+u)*.125+.5):A2;
  float4 b0s=fb>0?floor((w+B1+s+A1)*.125+.5):(on>0?floor((2*B1+B0+A1)*.25+.5):B0), b1s=fb>0?floor(w*.25+.5):B1, b2s=fb>0?floor((2*(B3+B2)+w)*.125+.5):B2;
  A2=k>0?a2s:A2; A1=k>0?a1s:a1n; A0=k>0?a0s:a0n; B0=k>0?b0s:b0n; B1=k>0?b1s:b1n; B2=k>0?b2s:B2;
}
void chroma4(float4 A1,inout float4 A0,inout float4 B0,float4 B1,float4 al,float4 be,float4 t)
{
  al*=SCL; be*=SCL; float4 k=t>254, on=(abs(A0-B0)<al)*(abs(A1-A0)<be)*(abs(B1-B0)<be), tt=(t>0?(t-1)*SCL+1:0)*on, d=min(max(floor((A1-B1)*.125-(A0-B0)*.5+.5),-tt),tt);
  float4 a=clamp(A0+d,0,MAXV), b=clamp(B0-d,0,MAXV), sa=on>0?floor((2*A1+A0+B1)*.25+.5):A0, sb=on>0?floor((2*B1+B0+A1)*.25+.5):B0; A0=k>0?sa:a; B0=k>0?sb:b;
}
#define BYTES4(v,m,o) float4 v; { float in_=(m)*32+(o); float4 h; asm{ vfetch_full h,in_,vfZ,DataFormat=FMT_8_8_8_8,NumFormat=integer,Stride=1,PrefetchCount=1 }; v=h; }
#define TURN4(v) tr4(v##0,v##1,v##2,v##3);
#define rowY(m,r) ((m)*64+floor((r)*.5)*32+((r)-2*floor((r)*.5))*4) /* first element of row r of 4 lines, columns 0..3 */
#define rowC(m,r) ((m)*32+floor((r)*.5)*16+((r)-2*floor((r)*.5))*4) /* row r of 2 lines */
#define LOAD4(v,s,ix) FOURB(v##0,v##1,v##2,v##3,s,ix)
#define STORE4(v,ix,out) EX4(ix,out,v##0,v##1,v##2,v##3)
// ---- left edge, one side a frame pair (8 lines in a row, f and g), the other a field pair (4 lines of each field macroblock, t and b)
#define PAIRV(x,y,k) float4(x.k,y.k)
#define SPLIT(v,c) float4 v##c##u=float4(t##c.x,b##c.x,t##c.y,b##c.y), v##c##l=float4(t##c.z,b##c.z,t##c.w,b##c.w);
#define JOIN(v,c) t##c=float4(v##c##u.x,v##c##u.z,v##c##l.x,v##c##l.z); b##c=float4(v##c##u.y,v##c##u.w,v##c##l.y,v##c##l.w);
void leftA(float i:INDEX) // a frame macroblock beside a field pair, 2 vertices: lines 0..7, 8..15
{
  float n=floor(i*.5), h=i-2*n; ENTRY(m,none,n) float y=floor(m/Size.x+.0001), odd=y-2*floor(y*.5), F=m-odd*Size.x-1, ea=rowY(m,2*h), eb=ea+4, et=rowY(F,2*odd+h)+24, eu=et+Size.x*64;
  float4 f0,f1,f2,f3,g0,g1,g2,g3,t0,t1_,t2_,t3,b0,b1,b2,b3; FOURB(f0,f1,f2,f3,vfY,ea) FOURB(g0,g1,g2,g3,vfY,eb) FOURB(t0,t1_,t2_,t3,vfY,et) FOURB(b0,b1,b2,b3,vfY,eu)
  BYTES4(s0v,m,h) BYTES4(ab,m,6) float4 al=ab.xzxz, be=ab.ywyw;
  float4 a0u={t0.x,b0.x,t0.y,b0.y},a0l={t0.z,b0.z,t0.w,b0.w},a1u={t1_.x,b1.x,t1_.y,b1.y},a1l={t1_.z,b1.z,t1_.w,b1.w},a2u={t2_.x,b2.x,t2_.y,b2.y},a2l={t2_.z,b2.z,t2_.w,b2.w},a3u={t3.x,b3.x,t3.y,b3.y},a3l={t3.z,b3.z,t3.w,b3.w};
  edge4(a0u,a1u,a2u,a3u,f0,f1,f2,f3,al,be,s0v.xyxy); edge4(a0l,a1l,a2l,a3l,g0,g1,g2,g3,al,be,s0v.zwzw);
#define TOP4(u,l) float4(u.x,u.z,l.x,l.z)
#define BOT4(u,l) float4(u.y,u.w,l.y,l.w)
  EX4(ea,outY,f0,f1,f2,f3) EX4(eb,outY,g0,g1,g2,g3) EX4(et,outY,TOP4(a0u,a0l),TOP4(a1u,a1l),TOP4(a2u,a2l),TOP4(a3u,a3l)) EX4(eu,outY,BOT4(a0u,a0l),BOT4(a1u,a1l),BOT4(a2u,a2l),BOT4(a3u,a3l))
}
void leftB(float i:INDEX) // a field pair beside a frame pair, 4 vertices: 8 lines of the frame pair each
{
  float n=floor(i*.25), g4=i-4*n, t=floor(g4*.5), h=g4-2*t; ENTRY(m,none,n) float F=m-1+t*Size.x, ea=rowY(F,2*h)+24, eb=ea+4, et=rowY(m,2*t+h), eu=et+Size.x*64;
  float4 f0,f1,f2,f3,g0,g1,g2,g3,t0,t1_,t2_,t3,b0,b1,b2,b3; FOURB(f0,f1,f2,f3,vfY,ea) FOURB(g0,g1,g2,g3,vfY,eb) FOURB(t0,t1_,t2_,t3,vfY,et) FOURB(b0,b1,b2,b3,vfY,eu)
  float mb_=m+Size.x; BYTES4(dt,m,t) BYTES4(db,mb_,t) BYTES4(ct,m,6) BYTES4(cb,mb_,6) float4 pt=h>0?dt.zwzw:dt.xyxy, pb=h>0?db.zwzw:db.xyxy; float2 ht=t>0?ct.zw:ct.xy, hb=t>0?cb.zw:cb.xy;
  float4 al={ht.x,hb.x,ht.x,hb.x}, be={ht.y,hb.y,ht.y,hb.y}, su={pt.x,pb.x,pt.x,pb.x}, sl_={pt.y,pb.y,pt.y,pb.y};
  float4 q0u={t0.x,b0.x,t0.y,b0.y},q0l={t0.z,b0.z,t0.w,b0.w},q1u={t1_.x,b1.x,t1_.y,b1.y},q1l={t1_.z,b1.z,t1_.w,b1.w},q2u={t2_.x,b2.x,t2_.y,b2.y},q2l={t2_.z,b2.z,t2_.w,b2.w},q3u={t3.x,b3.x,t3.y,b3.y},q3l={t3.z,b3.z,t3.w,b3.w};
  edge4(f0,f1,f2,f3,q0u,q1u,q2u,q3u,al,be,su); edge4(g0,g1,g2,g3,q0l,q1l,q2l,q3l,al,be,sl_);
  EX4(ea,outY,f0,f1,f2,f3) EX4(eb,outY,g0,g1,g2,g3) EX4(et,outY,TOP4(q0u,q0l),TOP4(q1u,q1l),TOP4(q2u,q2l),TOP4(q3u,q3l)) EX4(eu,outY,BOT4(q0u,q0l),BOT4(q1u,q1l),BOT4(q2u,q2l),BOT4(q3u,q3l))
}
// chroma: 4 lines of the frame side = 2 elements, 2 lines of each field macroblock. Filtered field by field: lines 0, 2 and 1, 3
#define EVEN(a,b) float4(a.x,b.x,a.z,b.z)
#define ODD(a,b) float4(a.y,b.y,a.w,b.w)
void chromaA(float i:INDEX) // frame macroblock beside a field pair, 2 vertices
{
  float n=floor(i*.5), h=i-2*n; ENTRY(m,none,n) float y=floor(m/Size.x+.0001), odd=y-2*floor(y*.5), F=m-odd*Size.x-1, ea=rowC(m,2*h), eb=ea+4, et=rowC(F,2*odd+h)+8, eu=et+Size.x*32;
  float4 f0,f1,f2,f3,g0,g1,g2,g3,t0,t1_,t2_,t3,b0,b1,b2,b3; FOURB(f0,f1,f2,f3,vfC,ea) FOURB(g0,g1,g2,g3,vfC,eb) FOURB(t0,t1_,t2_,t3,vfC,et) FOURB(b0,b1,b2,b3,vfC,eu)
  BYTES4(du,m,2+h) BYTES4(dv,m,4+h) BYTES4(cu,m,7) BYTES4(cv,m,8) float4 e0v=EVEN(f0,g0),e1v=EVEN(f1,g1),o0v=ODD(f0,g0),o1v=ODD(f1,g1);
  chroma4(t2_,t3,e0v,e1v,float4(cu.xx,cv.xx),float4(cu.yy,cv.yy),float4(du.xz,dv.xz)); chroma4(b2,b3,o0v,o1v,float4(cu.zz,cv.zz),float4(cu.ww,cv.ww),float4(du.yw,dv.yw));
  f0=float4(e0v.x,o0v.x,e0v.z,o0v.z); g0=float4(e0v.y,o0v.y,e0v.w,o0v.w); EX4(ea,outC,f0,f1,f2,f3) EX4(eb,outC,g0,g1,g2,g3) EX4(et,outC,t0,t1_,t2_,t3) EX4(eu,outC,b0,b1,b2,b3)
}
void chromaB(float i:INDEX) // field pair beside a frame pair, 4 vertices
{
  float n=floor(i*.25), g4=i-4*n, t=floor(g4*.5), h=g4-2*t; ENTRY(m,none,n) float F=m-1+t*Size.x, ea=rowC(F,2*h)+8, eb=ea+4, et=rowC(m,2*t+h), eu=et+Size.x*32, mb_=m+Size.x;
  float4 f0,f1,f2,f3,g0,g1,g2,g3,t0,t1_,t2_,t3,b0,b1,b2,b3; FOURB(f0,f1,f2,f3,vfC,ea) FOURB(g0,g1,g2,g3,vfC,eb) FOURB(t0,t1_,t2_,t3,vfC,et) FOURB(b0,b1,b2,b3,vfC,eu)
  BYTES4(du,m,2+t) BYTES4(dv,m,4+t) BYTES4(cu,m,7) BYTES4(cv,m,8) BYTES4(eu_,mb_,2+t) BYTES4(ev_,mb_,4+t) BYTES4(gu,mb_,7) BYTES4(gv,mb_,8) if(h>0){ du.xy=du.zw; dv.xy=dv.zw; eu_.xy=eu_.zw; ev_.xy=ev_.zw; } if(t>0){ cu.xy=cu.zw; cv.xy=cv.zw; gu.xy=gu.zw; gv.xy=gv.zw; }
  float4 p1e=EVEN(f2,g2),p0e=EVEN(f3,g3),p1o=ODD(f2,g2),p0o=ODD(f3,g3);
  chroma4(p1e,p0e,t0,t1_,float4(cu.xx,cv.xx),float4(cu.yy,cv.yy),float4(du.xy,dv.xy)); chroma4(p1o,p0o,b0,b1,float4(gu.xx,gv.xx),float4(gu.yy,gv.yy),float4(eu_.xy,ev_.xy));
  f3=float4(p0e.x,p0o.x,p0e.z,p0o.z); g3=float4(p0e.y,p0o.y,p0e.w,p0o.w); EX4(ea,outC,f0,f1,f2,f3) EX4(eb,outC,g0,g1,g2,g3) EX4(et,outC,t0,t1_,t2_,t3) EX4(eu,outC,b0,b1,b2,b3)
}
// ---- horizontal edges of four columns. After the upper edge, x = lines 0..3 is loaded, turned and filtered
#define INNER(p,g0ready) \
  normalEdge(x1,x2,x3,y0,y1,y2,p.ab.x,p.ab.y,p.tc.y); tr4(x0,x1,x2,x3); EX4(own,outY,x0,x1,x2,x3) AFTER(k2,x) \
  float4 z0,z1,z2,z3; FOURB(z0,z1,z2,z3,vfY,k2) tr4(z0,z1,z2,z3); normalEdge(y1,y2,y3,z0,z1,z2,p.ab.x,p.ab.y,p.tc.z); tr4(y0,y1,y2,y3); EX4(k1,outY,y0,y1,y2,y3) AFTER(k3,y) \
  float4 w0,w1,w2,w3; FOURB(w0,w1,w2,w3,vfY,k3) tr4(w0,w1,w2,w3); normalEdge(z1,z2,z3,w0,w1,w2,p.ab.x,p.ab.y,p.tc.w); tr4(z0,z1,z2,z3); tr4(w0,w1,w2,w3); EX4(k2,outY,z0,z1,z2,z3) EX4(k3,outY,w0,w1,w2,w3)
#define HHEAD float n=floor(i*.25), g=i-4*n; ENTRY(m,u,n) float hi=floor(g*.5), lo=g-2*hi, cg=hi*16+lo*8, own=m*64+cg, k1=own+4, k2=own+32, k3=own+36; Par p=parY(m,1,g);
void lumaH0(float i:INDEX) // the macroblock above in its own lines
{
  HHEAD float4 md=modes(m); float up=(md.y>0?u:Size.y)*64+cg+36; LUMAEDGES(md.y>3,up,1)
}
void lumaH1(float i:INDEX) // field macroblock below a frame pair: every second line of its lower macroblock
{
  HHEAD float4 md=modes(m); if(md.y<=0)u=Size.y; float y=floor(m/Size.x+.0001), odd=y-2*floor(y*.5), e3=u*64+cg+36, e2=e3-4; float4 a0,a1,a2_,a3,f0,f1,f2,f3,x0,x1,x2,x3,y0,y1,y2,y3;
  FOURB(a0,a1,a2_,a3,vfY,e2) FOURB(f0,f1,f2,f3,vfY,e3) FOURB(x0,x1,x2,x3,vfY,own) tr4(a0,a1,a2_,a3); tr4(f0,f1,f2,f3); tr4(x0,x1,x2,x3);
  if(odd>0) normalEdge(a3,f1,f3,x0,x1,x2,p.ab.z,p.ab.w,p.tc.x); else normalEdge(a2_,f0,f2,x0,x1,x2,p.ab.z,p.ab.w,p.tc.x);
  tr4(f0,f1,f2,f3); EX4(e3,outY,f0,f1,f2,f3) AFTER(k1,f) FOURB(y0,y1,y2,y3,vfY,k1) tr4(y0,y1,y2,y3); INNER(p,0)
}
void lumaH2(float i:INDEX) // frame macroblock below a field pair: its even lines against the top field macroblock, its odd lines against the bottom one
{
  HHEAD float ea=u*64+cg+36, eb=ea+Size.x*64; float4 f0,f1,f2,f3,x0,x1,x2,x3,y0,y1,y2,y3; BYTES4(st,m,16) BYTES4(sb,m,17) BYTES4(ab,m,22) float4 k=float4(0,1,2,3)==g; float ta=dot(st,k), tb=dot(sb,k);
  FOURB(x0,x1,x2,x3,vfY,own) FOURB(y0,y1,y2,y3,vfY,k1) tr4(x0,x1,x2,x3); tr4(y0,y1,y2,y3);
  FOURB(f0,f1,f2,f3,vfY,ea) tr4(f0,f1,f2,f3); normalEdge(f1,f2,f3,x0,x2,y0,ab.x,ab.y,ta); tr4(f0,f1,f2,f3); EX4(ea,outY,f0,f1,f2,f3) AFTER(eb,f)
  FOURB(f0,f1,f2,f3,vfY,eb) tr4(f0,f1,f2,f3); normalEdge(f1,f2,f3,x1,x3,y1,ab.z,ab.w,tb); tr4(f0,f1,f2,f3); EX4(eb,outY,f0,f1,f2,f3) INNER(p,0)
}
// ---- chroma: four columns; A1.. hold two columns of both planes: (a Cb, b Cb, a Cr, b Cr)
#define CHEAD float n=floor(i*.5), g=i-2*n; ENTRY(m,u,n) SETC(m,1) \
  float4 to0=g>0?float4(u0v.zz,v0v.zz):float4(u0v.xx,v0v.xx), to1=g>0?float4(u0v.ww,v0v.ww):float4(u0v.yy,v0v.yy), ti0=g>0?float4(u1v.zz,v1v.zz):float4(u1v.xx,v1v.xx), ti1=g>0?float4(u1v.ww,v1v.ww):float4(u1v.yy,v1v.yy); \
  float own=m*32+g*8, k1=own+4, k2=own+16; float4 x0,x1,x2,x3,y0,y1,y2,y3,z0,z1,z2,z3; FOURB(x0,x1,x2,x3,vfC,own) FOURB(y0,y1,y2,y3,vfC,k1) FOURB(z0,z1,z2,z3,vfC,k2)
#define EV(a,b) float4(a.x,b.x,a.z,b.z)
#define OD(a,b) float4(a.y,b.y,a.w,b.w)
#define SETEV(a,b,v) a.xz=v.xz; b.xz=v.yw;
#define SETOD(a,b,v) a.yw=v.xz; b.yw=v.yw;
#define INNERC(a,b,c,d,T) { float4 A1=EV(a,b),A0=OD(a,b),B0=EV(c,d),B1=OD(c,d); chromaEdge(A1,A0,B0,B1,abi,T); SETOD(a,b,A0) SETEV(c,d,B0) }
#define CTAIL INNERC(y0,y1,z0,z1,ti0) INNERC(y2,y3,z2,z3,ti1) EX4(own,outC,x0,x1,x2,x3) EX4(k1,outC,y0,y1,y2,y3) EX4(k2,outC,z0,z1,z2,z3)
void chromaH0(float i:INDEX)
{
  CHEAD float4 md=modes(m),f0,f1,f2,f3; float up=(md.y>0?u:Size.y)*32+g*8+20; FOURB(f0,f1,f2,f3,vfC,up)
#define OUTER(a,b,c,d,T) { float4 A1=EV(a,b),A0=OD(a,b),B0=EV(c,d),B1=OD(c,d); chromaEdge(A1,A0,B0,B1,abo,T); SETOD(a,b,A0) SETEV(c,d,B0) }
  OUTER(f0,f1,x0,x1,to0) OUTER(f2,f3,x2,x3,to1) EX4(up,outC,f0,f1,f2,f3) CTAIL
}
void chromaH1(float i:INDEX) // lines 6 + parity and 4 + parity of the frame macroblock above
{
  CHEAD float4 md=modes(m),e0v,e1v,e2v,e3v,f0,f1,f2,f3; if(md.y<=0)u=Size.y; float y=floor(m/Size.x+.0001), odd=y-2*floor(y*.5), e3=u*32+g*8+20, e2=e3-4; FOURB(e0v,e1v,e2v,e3v,vfC,e2) FOURB(f0,f1,f2,f3,vfC,e3)
#define OUTER1(a,b,e,f,c,d,T) { float4 A1=odd>0?OD(a,b):EV(a,b),A0=odd>0?OD(e,f):EV(e,f),B0=EV(c,d),B1=OD(c,d); chromaEdge(A1,A0,B0,B1,abo,T); if(odd>0){ SETOD(e,f,A0) } else { SETEV(e,f,A0) } SETEV(c,d,B0) }
  OUTER1(e0v,e1v,f0,f1,x0,x1,to0) OUTER1(e2v,e3v,f2,f3,x2,x3,to1) EX4(e3,outC,f0,f1,f2,f3) CTAIL
}
void chromaH2(float i:INDEX) // line 0 and 2 against the top field macroblock, 1 and 3 against the bottom one
{
  CHEAD float ea=u*32+g*8+20, eb=ea+Size.x*32; float4 t0,t1_,t2_,t3,b0,b1,b2,b3; FOURB(t0,t1_,t2_,t3,vfC,ea) FOURB(b0,b1,b2,b3,vfC,eb)
  BYTES4(ua,m,18) BYTES4(ub,m,19) BYTES4(va,m,20) BYTES4(vb,m,21) BYTES4(cu,m,23) BYTES4(cv,m,24) if(g>0){ ua.xy=ua.zw; ub.xy=ub.zw; va.xy=va.zw; vb.xy=vb.zw; } float4 abt={cu.xy,cv.xy}, abb={cu.zw,cv.zw};
#define OUTER2(a,b,x_,y_,c,d,ab_,T,GET,SET) { float4 A1=EV(a,b),A0=OD(a,b),B0=GET(x_,y_),B1=GET(c,d); chromaEdge(A1,A0,B0,B1,ab_,T); SETOD(a,b,A0) SET(x_,y_,B0) }
  OUTER2(t0,t1_,x0,x1,y0,y1,abt,float4(ua.xx,va.xx),EV,SETEV) OUTER2(t2_,t3,x2,x3,y2,y3,abt,float4(ua.yy,va.yy),EV,SETEV) OUTER2(b0,b1,x0,x1,y0,y1,abb,float4(ub.xx,vb.xx),OD,SETOD) OUTER2(b2,b3,x2,x3,y2,y3,abb,float4(ub.yy,vb.yy),OD,SETOD)
  EX4(ea,outC,t0,t1_,t2_,t3) EX4(eb,outC,b0,b1,b2,b3) CTAIL
}
