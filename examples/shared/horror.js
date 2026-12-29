// Horror director. Nothing happens on a timer: each arrival rolls for quiet, a small wrongness, or this
// world's event, and nothing repeats back to back. The menu is never part of it.
window.Horror = (V => {
const {sat,ease,add,sub,mul,norm,rng}=V,R=Math.random,ramp=(e,a,b)=>sat((e-a)/(b-a)),pulse=(e,a,b,c,d)=>Math.min(ramp(e,a,b),1-ramp(e,c,d)),back=x=>1-Math.pow(1-x,3),dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2],cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const look=(z,up)=>{const x=norm(cross(up,z)),y=cross(z,x);return [0,1,2].map(i=>[x[i],y[i],z[i]]);};
return function(){let ev=null,wait=1e9,who=null,last=-1,arrivals=0,lastName='',cycle=[0,0,0,0,0];const soft=V.calm?.4:1;
 const store=()=>{try{return JSON.parse(localStorage.jupiterHorror||'{}');}catch{return {};}},save=o=>{try{localStorage.jupiterHorror=JSON.stringify(o);}catch{}};let mem=store();mem.seen=mem.seen||{};
 const H={level:mem.level||'Full',set(l){H.level=mem.level=l;save(mem);if(l==='Off')ev=null;}};
 const once=(k,t,f)=>{if(ev.t>=t&&!ev.hit[k]){ev.hit[k]=1;f();}};
 const mine=a=>a.bodies.filter(o=>o.tab===a.tab&&o!==who&&o.s);
 // ---- small wrongnesses: noticed late, or not at all
 const SMALL={
  stops:{len:13,go(a,e){const L=mine(a);if(!ev.o)ev.o=L[R()*Math.min(3,L.length)|0];if(ev.o)ev.o.slow=1-pulse(e,0,6,10,13);},end(){if(ev.o)ev.o.slow=1;}},
  facing:{len:46,go(a,e){const c=a.cam;if(!ev.d)ev.d=norm(add(mul(c.f,.75),add(mul(c.r,-.45+R()*.9),mul(c.u,.55))));mine(a).forEach((o,i)=>{o.to=ev.d;o.toK=ease(sat((e-(i*1.7)%9)/16))*(1-ease(ramp(e,40,46)));});},end(a){a.bodies.forEach(o=>o.toK=0);}},
  shadow:{len:15,go(a,e){if(!ev.n){const v=norm(sub(a.cam.pos,a.PLANETS[a.tab].C)),s=mul(a.SUN,-1),q=norm(sub(s,mul(v,dot(s,v))));ev.n=norm(add(q,mul(cross(q,v),(R()-.5)*.7)));const l=a.SUN;ev.w=Math.min(.55,Math.max(-.2,dot(l,v)*.9));}const u=e<8?e/8:e<10.5?1:1+(e-10.5)/5;a.shade=[...ev.n,-1.04+(ev.w+1.0)*u];}},
  passing:{len:26,go(a,e){const c=a.cam;if(!ev.f){ev.s=R()<.5?-1:1;ev.f=c.f;ev.r=c.r;ev.u=c.u;ev.y=-.1+R()*.5;ev.z=.42+R()*.16;}a.occ=[...norm(add(ev.f,add(mul(ev.r,ev.s*(2-4*e/26)),mul(ev.u,ev.y)))),ev.z];},end(a){a.occ=[0,1,0,0];}},
  power:{len:18,go(a,e){const L=a.war.wrecks(a.tab);if(!ev.o)ev.o=L[R()*L.length|0];if(ev.o)ev.o.k=e<1?0:e<9?.16*Math.floor(e-1)*.5:e<16?.62*(R()<.03?.3:1):0;},end(){if(ev.o)ev.o.k=0;}},
  taken:{len:16,go(a,e,dt){const c=a.cam,L=mine(a);if(!ev.o){ev.o=L[R()*Math.min(3,L.length)|0];ev.dir=norm(add(mul(c.f,.55),add(mul(c.r,(R()<.5?-1:1)*.6),mul(c.u,.8))));}const o=ev.o;if(!o)return;const p=add(o.pos,o.g.off),far=a.PLANETS[a.tab].R*2.2,sag=.35*(1-ease(ramp(e,1.5,3.6))),k=pulse(e,0,1.2,12,14);let q=p;for(let i=1;i<=14;i++){const u=i/14,n=add(add(p,mul(ev.dir,far*u*u)),mul(c.u,-Math.sin(u*3.14)*sag*o.s*9));a.wire(q,n,[.75,.72,.66],.42*k*(1-u*.75),.00075);q=n;}
    once('jerk',3.6,()=>{V.rigHit(o.g,ev.dir,1.15);o.g.vel=mul(ev.dir,.10);});if(e>3.6){o.to=ev.dir;o.toK=ease(ramp(e,3.6,6));for(let i=0;i<3;i++)o.g.vel[i]+=ev.dir[i]*dt*.085*(1+e*.06);}},end(a){if(ev.o){ev.o.toK=0;ev.o.g.off=[0,0,0];ev.o.g.vel=[0,0,0];ev.o.gone=ev.tab;ev.o.s1=ev.o.s;ev.o.s=0;}}}};
 // ---- one event per world
 const BIG=[
  {name:'storm',len:15,go(a,e){a.hush=e>4&&e<13.5;const s=ease(ramp(e,0,6))*(1-ease(ramp(e,12.5,15))),b=t=>pulse(e,t,t+.03,t+.10,t+.42);a.pit=[s,Math.max(b(7),b(9.6)),e<8.5?.62:1.25];a.dark=1-.35*pulse(e,3,6,12,14);once('b',9.6,()=>{a.kick=.35*soft;});}},
  {name:'inward',len:7,go(a,e){a.hush=e<5.2;a.pull=ease(ramp(e,0,3.4))*(1-back(ramp(e,5.2,5.8)));a.hor[1]=ramp(e,1,3.4)*(1-ramp(e,5.2,5.5));a.dark=1-.45*pulse(e,2.4,3.6,5.1,5.2);a.lunge=V.calm?0:.22*back(ramp(e,4.3,4.6))*(1-ease(ramp(e,5.2,6.8)));once('l',4.3,()=>{a.kick=.8*soft;});once('b',5.2,()=>{const p=a.PLANETS[1];a.war.boom(a,add(p.C,mul(norm(sub(a.cam.pos,p.C)),p.R*1.05)),p.R*.30,true);});}},
  {name:'nearer',len:10,go(a,e){a.hush=e<9;const st=e<1?0:e<2.6?.2:e<4.2?.42:e<5.6?.64:e<6.8?.84:e<7.6?1:0,on=[[1.1,2.2],[2.7,3.8],[4.3,5.3],[5.7,6.6],[6.9,7.5]].some(([p,q])=>e>p&&e<q);a.hor[2]=e<8.9?.02+.98*st:0;a.lit=on?1:0;a.dark=1-.25*pulse(e,0,.5,8.5,8.9);once('s',8.9,()=>{const p=a.PLANETS[2];a.war.strike(a,norm(add(norm(sub(a.cam.pos,p.C)),mul(a.cam.r,-.22))),1.0);a.kick=1.2*soft;});}},
  {name:'hollow',len:5.2,go(a,e){a.hush=true;a.twist=Math.PI*(ease(ramp(e,.4,.8))-ease(ramp(e,4.2,4.6)));a.dark=1-.25*pulse(e,0,.3,4.1,4.5);once('a',.7,()=>{a.kick=1.0*soft;});once('b',4.5,()=>{a.kick=.7*soft;});}},
  {name:'under',len:10,go(a,e){a.hush=e<8.6;a.hor[4]=pulse(e,0,.5,8.4,8.6);a.dark=1-.30*pulse(e,0,.6,8.2,8.6);a.eyes=ramp(e,.8,8.5);once('b',8.6,()=>{a.kick=1.2*soft;a.onBeat&&a.onBeat();a.war.kill(a);});}}];
 const names=t=>['stops','facing','shadow','passing','taken'].concat(t===0||t===2||t===3?['power']:[]);
 const start=(a,big,name)=>{if(ev)stop(a);const d=big?BIG[a.tab]:SMALL[name];ev={t:0,tab:a.tab,hit:{},d,name:big?d.name:name};lastName=ev.name;mem.seen[ev.name]=(mem.seen[ev.name]||0)+1;save(mem);};
 const stop=a=>{if(ev&&ev.d.end)ev.d.end(a);ev=null;};
 const roll=a=>{if(H.level==='Off')return;const r=R(),full=H.level==='Full';if(r<(full?.22:.45))return;if(full&&r>.62&&lastName!==BIG[a.tab].name)return start(a,true);const L=names(a.tab).filter(n=>n!==lastName);L.sort((x,y)=>(mem.seen[x]||0)-(mem.seen[y]||0)+(R()-.5)*3);start(a,false,L[0]);};
 return Object.assign(H,{
 build(a){who={...a.place(0,0,0,.3,[0,0,0],.04,{mt:'suit',sc:3}),s:0,e:9};a.addLive('body',[],[who]);a.occ=[0,1,0,0];},
 // review key: this world's event first, then each small one in turn
 fire(a,n){if(a.flight)return;if(typeof n==='string'){start(a,false,n);return n;}const L=[null,...names(a.tab)],k=n??cycle[a.tab]++%L.length;start(a,L[k]===null,L[k]);return ev.name;},get now(){return ev&&ev.name;},
 visit(a){who.e=0;who.side=1;who.tab=a.tab;who.y0=-.35+R()*.4;},
 arrive(a){arrivals++;a.bodies.forEach(o=>{if(o.gone!==undefined&&o.gone!==a.tab&&o.s1){o.s=o.s1;o.gone=undefined;}});const x=R();wait=x<.5?1.5+R()*2.5:x<.85?4+R()*9:14+R()*22;if(H.level!=='Off'&&arrivals%5===3)H.visit(a);},
 tick(a,dt){const T=a.tab;if(last!==T){if(last>=0&&ev)stop(a);last=T;if(wait>1e8)wait=5;}
  a.hor=[0,0,0,0,0];a.dark=1;a.hush=false;a.pull=0;a.twist=0;a.lunge=0;a.eyes=0;a.pit=[0,0,1];a.lit=0;a.shade=[0,1,0,-9];a.wires=[];
  if(a.wrong&&T!==3&&T!==0)a.hor[T]=1;
  if(a.opening){if(ev)stop(a);}else if(!a.flight&&!ev&&(wait-=dt)<0){wait=24+R()*40;roll(a);}
  if(ev){ev.t+=dt;ev.d.go(a,ev.t,dt);if(ev.t>ev.d.len){stop(a);wait=18+R()*34;}}
  if(a.openEye){a.eye=a.openEye[0];a.eyes=a.openEye[1];a.gaze=[0,0];}else a.eye+=(0-a.eye)*Math.min(1,.12*dt*60);
  if(who.e<2.8){who.e+=dt;const u=who.e/2.8,k=ease(sat((u-.12)/.42)),x=.10+who.side*(1.35-2.4*u)*.8,q=a.place(T,x,who.y0+.12*Math.sin(u*3),(.25+.05*Math.abs(u-.5))/a.unit,[.25*(1-k),who.side*2.5*(1-k)-x*.45*k,.5*(1-k)+.22],.042/a.unit);who.tab=T;who.pos=q.pos;who.m=q.m;who.s=q.s;a.nodof=true;}else{who.s=0;a.nodof=!!a.opening;}
 }});};
})(Jupiter);
