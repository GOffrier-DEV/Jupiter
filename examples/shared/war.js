// The battle: capital ships, fighters, gunfire and explosions around every world.
window.War = (V => {
const {add,sub,mul,norm,rng}=V,R=rng(31),dist=(a,b)=>Math.hypot(...sub(a,b)),cr=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]],rv=k=>[(R()-.5)*k,(R()-.5)*k,(R()-.5)*k];
return function(opt){const {fleets,heat=1,big=[4,5],fighters=9}=opt;let ships=[],jets=[],shots=[],booms=[],halves=[],fires=[],chunks=[],t4=6,strikes=[],t1=0,t2=.5,t3=opt.first??2.2,last=-1,clock=0;
 const W={get ships(){return ships;},
 wrecks(t){return ships[t].flatMap(s=>s.h.filter(h=>h.s));},
 kill(a,soon){t3=Math.min(t3,soon??0);},
 strike(a,n,k=1){const P=a.PLANETS[a.tab];a.hitS={tab:a.tab,n,t:0};W.boom(a,add(P.C,mul(n,P.R*1.01)),P.R*.075*k,k>1,{n});},
 land(){t3=.25;t4=3.5;},
 build(a){ships=fleets.map((l,t)=>l.map(([x,y,z,e,s])=>({...a.place(t,x,y,z,e,s,{mt:'ship',sc:3,k:1}),home:0,dead:-1})));ships.flat().forEach(s=>{s.home=s.pos;s.s1=s.s;s.m0=s.m;});
  const all=ships.flat();W.raw=[all.filter((_,i)=>i%2===0),all.filter((_,i)=>i%2===1)];W.raw.forEach((l,i)=>a.addLive('ship',[i?12:7,0],l));
  // each hull has a matching pair of torn halves, and a shared pool of hull plates
  for(const s of all)s.h=[0,1].map(()=>({...s,s:0,k:0}));W.raw.forEach((l,i)=>[0,1].forEach(q=>a.addLive('ship',[i?12:7,q+1],l.map(s=>s.h[q]))));
  for(let i=0;i<72;i++)chunks.push({...a.place(0,0,0,1,[0,0,0],.01,{mt:'ship',sc:2,k:0}),s:0,l:9,v:[0,0,0],ax:norm(rv(1)),an:0,sp:0});for(let q=0;q<3;q++)a.addLive('rock',[q+1,1],chunks.filter((_,i)=>i%3===q));
  for(let t=0;t<5;t++)for(let i=0;i<fighters;i++){const w=R()<.5?-1:1;jets.push({u:a.unit,...a.place(t,(opt.jx??.05)+(R()-.5)*.9,.12+R()*.5,.55+R()*.6,[0,0,0],.013+R()*.010,{mt:'ship',sc:1.6,k:0}),c:a.place(t,(opt.jx??.05)+(R()-.5)*1,.05+R()*.6,.75+R()*.6).pos,A:[.35+R()*.5,.12+R()*.2,.35+R()*.45],F:[w*(.34+R()*.25),.5+R()*.5,w*(.31+R()*.25)],ph:[R()*6,R()*6,R()*6],hist:[]});}
  a.addLive('fighter',[],jets);},
 // a hit. s is the size of what is being broken; ax its long axis, n a surface normal if it is ground
 boom(a,p,s,big_,o={}){const r=a.PLANETS[a.tab].R*a.unit;s=Math.max(s,.02*r);
  booms.push({fl:big_?!a.mayFlash||a.mayFlash():0,p,s,t:0,big:big_,seed:R(),ax:o.ax||norm(rv(1)),J:norm(rv(1)),v:o.v,hemi:o.n?[...o.n,1]:null,hw:o.hw??(big_?.13:.10),life:big_?16:5+R()*3,frags:big_?2400:70,grit:big_?22000:o.n?5000:900,hot:big_?1500:120+R()*160|0,haze:big_?3600:140});
  // fire is small and sits inside the damage
  const m=big_?26:1+R()*3|0;for(let i=0;i<m;i++)fires.push({p:add(add(p,a.cam?mul(norm(sub(a.cam.pos,p)),s*(big_?.13:.10)*R()):[0,0,0]),add(mul(o.ax||[0,0,0],(R()-.5)*s*.40),rv(s*(big_?.20:.10)))),v:o.v||[0,0,0],s:s*(big_?.15+R()*R()*.36:.30+R()*.30),t:big_?(i<12?-.05*R():-R()*1.5):-i*.05*R(),l:big_?.8+R()*1.1:.35+R()*.45,c:[1,1.1,1.2][R()*3|0],sd:R()});
  if(a.shove)a.shove(p,s*(big_?1.6:1));if(a.onBoom&&(big_||R()<.3))a.onBoom(big_?1:.2);if(!V.calm&&big_)a.kick=Math.max(a.kick,.8);},
 tick(a,dt){dt*=a.slow??1;clock+=dt;const T=a.tab,P=a.PLANETS[T],r=P.R*a.unit,l=ships[T],live=l.filter(s=>s.dead<0),off=(o,k)=>add(o.pos,rv(k*o.s*1.3));
  if(last!==T){last=T;shots=[];booms=[];fires=[];t1=0;t2=.4;t3=opt.first??2.2;}
  const go=a.hush||a.flight?0:1;t1-=dt*heat*go;t2-=dt*heat*go;t3-=dt*go;t4-=dt*go;
  if(t4<0&&opt.strikes){// a lance from orbit, then the crust opens
   const c=a.cam,n=norm(add(mul(norm(sub(c.pos,P.C)),1),add(mul(c.r,(R()-.5)*1.1),mul(c.u,(R()-.3)*.9))));strikes.push({n,t:0,tab:T,o:add(P.C,mul(norm(add(n,add(mul(c.u,.5),rv(.5)))),P.R*2.4))});t4=5+R()*5;}
  if(t1<0&&live.length){const s=live[R()*live.length|0],down=R()<.45,tgt=live[R()*live.length|0];const e=down||tgt===s?add(P.C,mul(norm(add(norm(sub(s.pos,P.C)),rv(.55))),P.R*1.004)):off(tgt,1);const o=off(s,.6),n=3+R()*6|0,v=r*(1.6+R()*.3);let gap=0;for(let i=0;i<n;i++){const D=sub(e,o),d=add(D,rv(Math.hypot(...D)*.030));shots.push({o,e:add(o,d),t:-gap,d,v,c:[1,.62,.34],b:.5+R(),hit:i===0});gap+=.05+R()*.09;}t1=.16+R()*.8;}
  if(t2<0){if(live.length)W.boom(a,off(live[R()*live.length|0],1),r*(.018+R()*.022));t2=.7+R()*1.7;}
  if(t3<0){const near=live.filter(s=>s.s>.15*r);const v=near[R()*near.length|0]||live[0];if(v){v.dead=0;v.ax=norm(rv(1));v.dv=rv(.05*r);}t3=big[0]+R()*big[1];}
  for(const s of l){if(s.dead<0)continue;const b=s.dead;s.dead+=dt;const d=s.dead,f=[s.m0[0][2],s.m0[1][2],s.m0[2][2]],hit=(t,z,k,B)=>{if(b<t&&d>=t)W.boom(a,add(s.pos,mul(f,z*s.s1)),s.s1*k,B,{ax:f,v:mul(s.dv,B?1:.3)});};
   hit(.02,.30,.16);hit(.52,-.12,.20);hit(1.18,.06,.24);
   if(d>1.15&&d<1.5&&s.s>.12*r)a.dark=Math.min(a.dark??1,.86); // the breath before it goes
   hit(1.5,.02,1.0,true);hit(2.35,-.42,.30);hit(3.9,.46,.24);
   if(d<11){s.k=d<1.45?Math.max(0,1-Math.floor(d*7)/10)*(R()<.8?1:.6):0;const u=d-1.5;if(u>0){s.s=0;s.h.forEach((h,q)=>{const g=q?-.55:1.45,e=1-Math.exp(-u*.5);h.tab=s.tab;h.s=s.s1;h.pos=add(s.home,add(mul(f,g*s.s1*(.045*e+.016*u)),mul(s.dv,u)));if(!V.calm)h.m=a.spin(q?s.ax:norm(add(s.ax,mul(f,.6))),g*(.022*u+.05*e),s.m0);if(u<6&&R()<dt*(u<2?16:6)*(1-u/6))fires.push({p:add(h.pos,add(mul(f,(q?-1:1)*s.s1*.03),rv(s.s1*.13))),v:mul(s.dv,1),s:s.s1*(.06+R()*R()*.17),t:0,l:.4+R()*.7,c:[1,1.1,1.2][R()*3|0],sd:R()});});}}
   else if(d<12.6){const u=(d-11)/1.6;s.h.forEach(h=>{h.s=0;h.k=0;});s.s=s.s1;s.m=s.m0;s.k=1;s.pos=add(s.home,mul(f,-14*r*Math.pow(1-u,4)));}else{s.dead=-1;s.pos=s.home;}}
  a.fx=[];const F=(p,c,al,s,ty=0,sd=0,li=0,d)=>a.fx.push({tab:T,p,c,a:al,s,ty,sd,l:li,d});
  shots=shots.filter(s=>{s.t+=dt;const L=Math.hypot(...s.d),u=s.t*s.v/L;if(u>=1){if(s.hit)W.boom(a,s.e,r*(.014+R()*.022));return false;}if(u>0){const k=Math.min(u,.025*r/L);F(add(s.o,mul(s.d,u-k)),s.c,4*(s.b||1),.0011*r,3,0,0,mul(s.d,k));}return true;});
  for(const c of chunks){if(!(c.l<c.life)){c.s=0;continue;}c.l+=dt;c.pos=add(c.pos,mul(c.v,dt));c.an+=c.sp*dt;c.m=a.spin(c.ax,c.an,[[1,0,0],[0,.45,0],[0,0,1.5]]);c.s=c.s0*Math.min(1,(c.life-c.l)*2);}
  strikes=strikes.filter(q=>{q.t+=dt;if(q.tab!==T)return false;const e=add(P.C,mul(q.n,P.R)),D=sub(e,q.o);if(q.t<.5){const u=q.t/.5;F(add(q.o,mul(D,Math.max(u-.03,0))),[1,.72,.48],3,.0012*r,3,0,0,mul(D,.03));return true;}W.strike(a,q.n);return false;});
  let fl=null,fb=0;
  booms=booms.filter(b=>{b.t+=dt;if(b.t>=b.life)return false;const S=b.s;
   const I=((.75*Math.exp(-b.t*13)+.25*Math.exp(-b.t*4))*(b.fl||b.big?1:.35)+(b.big?.10*Math.exp(-b.t*1.1):.10*Math.exp(-b.t*5)))*(V.calm?.4:1);if(b.t<.22)F(b.p,[1,.86,.68],(b.fl?60:8)*Math.exp(-b.t*17)*(V.calm?.4:1),S*(b.big?.42:.5));
   const w=I*S*S/(r*r);if(w>fb){fb=w;fl={p:b.p,I,S};}return true;});
  a.blasts=booms.map(b=>({...b,tab:T}));
  fires=fires.filter(q=>{q.t+=dt;if(q.t>=q.l)return false;if(q.t>0)F(add(q.p,mul(q.v,q.t)),[1,1,1],1,q.s,q.c,q.sd,q.t/q.l);return true;});
  a.shock=null; // nothing in space to carry a shockwave
  a.flash=fl?{p:fl.p,c:mul([1,.62,.34],fl.I*fl.S*fl.S*11)}:null;
  for(const s of l)if(s.k>.5)for(const x of[-.5,.5])F(add(s.pos,add(mul([s.m[0][2],s.m[1][2],s.m[2][2]],-s.s*1.13),mul([s.m[0][0],s.m[1][0],s.m[2][0]],x*.13*s.s))),[.80,.88,1],1.0,s.s*.12);
  for(const j of jets){if(j.tab!==T)continue;const at=t=>add(j.c,[r*j.A[0]*Math.sin(t*j.F[0]+j.ph[0]),r*j.A[1]*Math.sin(t*j.F[1]+j.ph[1]),r*j.A[2]*Math.cos(t*j.F[2]+j.ph[2])]);
   const t=clock*(V.calm?.25:1),p=at(t),f=norm(sub(at(t+.02),p)),x=norm(cr([0,1,0],f)),y=cr(f,x),bank=Math.sin(t*j.F[0]*2)*.9,c=Math.cos(bank),s=Math.sin(bank),X=add(mul(x,c),mul(y,s)),Y=cr(f,X);
   j.pos=p;j.m=[0,1,2].map(i=>[X[i],Y[i],f[i]]);const e=add(p,mul(f,-j.s*1.0));F(e,[.80,.88,1],1.2,j.s*.35);
   if(R()<dt*.8*heat){const o=add(p,mul(f,j.s));shots.push({o,e:add(o,mul(f,r*.9)),t:0,d:mul(f,r*.9),v:r*2,c:[1,.62,.34],b:.5+R(),hit:R()<.3});}}
 }};return W;};
})(Jupiter);
