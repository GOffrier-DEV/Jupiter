// Warship geometry for the console: same silhouettes and seeds as examples/shared/ships.js. Plating lives in the trim sheet.

const rng=s=>()=>{s|=0;s=s+0x6D2B79F5|0;let t=Math.imul(s^s>>>15,1|s);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296;};
const sub=(a,b)=>a.map((v,i)=>v-b[i]),add=(a,b)=>a.map((v,i)=>v+b[i]),mul=(a,s)=>a.map(v=>v*s),cr=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]],nm=a=>{const l=Math.hypot(...a)||1;return a.map(v=>v/l);},mix=(a,b,t)=>a.map((v,i)=>v+(b[i]-v)*t),ss=(a,b,x)=>{x=Math.min(1,Math.max(0,(x-a)/(b-a)));return x*x*(3-2*x);};
// materials: 0 armour, 1 trench machinery, 2 engine glow, 3 torn inner deck, 4 window glass
let QID=0;
class G{constructor(){this.T=[];}
 tri(a,b,c,m,q=++QID){const n=cr(sub(b,a),sub(c,a)),l=Math.hypot(...n);if(l<1e-10)return;const N=n.map(v=>v/l);this.T.push({v:[a,b,c],vn:[N,N,N],m,q});}
 quad(a,b,c,d,m){const q=++QID;this.tri(a,b,c,m,q);this.tri(a,c,d,m,q);}
 // raised plate on a quad (a,b,c,d counter-clockwise from outside)
 plate(q,h,inset,m,bev=.35){const n=nm(cr(sub(q[1],q[0]),sub(q[3],q[0]))),c=mul(q.reduce(add),.25),p=q.map(v=>mix(v,c,inset)),t=p.map(v=>add(mix(v,c,inset*bev+.01),mul(n,h)));this.quad(...t,m);for(let i=0;i<4;i++){const j=(i+1)%4;this.quad(p[i],p[j],t[j],t[i],m);}}
 box(c,h,m,tp=[1,1]){const v=(x,y,z)=>[c[0]+x*h[0]*(y>0?tp[0]:1),c[1]+y*h[1],c[2]+z*h[2]*(y>0?tp[1]:1)],q=(...a)=>this.quad(...a.map(p=>v(...p)),m);q([-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]);q([1,-1,-1],[-1,-1,-1],[-1,1,-1],[1,1,-1]);q([1,-1,1],[1,-1,-1],[1,1,-1],[1,1,1]);q([-1,-1,-1],[-1,-1,1],[-1,1,1],[-1,1,-1]);q([-1,1,1],[1,1,1],[1,1,-1],[-1,1,-1]);q([-1,-1,-1],[1,-1,-1],[1,-1,1],[-1,-1,1]);}
 beam(a,b,w,m){const z=nm(sub(b,a)),x=nm(cr(Math.abs(z[1])>.9?[1,0,0]:[0,1,0],z)),y=cr(z,x),o=[[-1,-1],[1,-1],[1,1],[-1,1]].map(([i,j])=>add(mul(x,i*w),mul(y,j*w)));for(let i=0;i<4;i++){const j=(i+1)%4;this.quad(add(a,o[i]),add(a,o[j]),add(b,o[j]),add(b,o[i]),m);}}
 lathe(c,ax,prof,n,m,mi=m){const z=nm(ax),x=nm(cr(Math.abs(z[1])>.9?[1,0,0]:[0,1,0],z)),y=cr(z,x),P=(r,h,k)=>{const a=k/n*6.28318;return add(c,add(mul(z,h),add(mul(x,Math.cos(a)*r),mul(y,Math.sin(a)*r))));};for(let i=0;i<prof.length-1;i++)for(let k=0;k<n;k++)this.quad(P(...prof[i],k),P(...prof[i],k+1),P(...prof[i+1],k+1),P(...prof[i+1],k),prof[i+1][2]??m);}}
// half cross-section, top to keel; mirrored
const SEC={cruiser:[[0,1],[.42,1],[.60,.60],[.96,.30],[1,-.04],[.86,-.34],[.46,-.72],[.20,-1],[0,-1]],heavy:[[0,.9],[.30,.9],[.36,1.1],[.62,1.1],[.72,.52],[1,.36],[1,-.40],[.72,-.62],[.40,-.62],[.32,-1],[0,-1]],raider:[[0,1],[.22,1],[.40,.42],[1,.10],[1,-.10],[.44,-.46],[.24,-.9],[0,-.9]]};
export function ship(kind,seed,lod,brk=0){const r=rng(seed),g=new G(),half=SEC[kind],prof=[...half,...half.slice(1,-1).reverse().map(([x,y])=>[-x,y])],np=prof.length;
 const W0=kind==='heavy'?.165:kind==='raider'?.20:.145,H0=kind==='heavy'?.105:kind==='raider'?.075:.095;
 const env=z=>{const u=(z+1)/2;let w,h;if(kind==='cruiser'){w=u<.20?.80+.2*u/.2:u<.55?1:1-.80*Math.pow((u-.55)/.45,1.6);h=u<.28?1.12:u<.6?1-.1*(u-.28):.95-.62*Math.pow((u-.6)/.4,1.4);}else if(kind==='heavy'){w=u<.12?.86:u<.40?1:u<.46?.82:u<.80?.88:.88-.40*ss(.8,1,u);h=u<.12?.92:u<.40?1.1:u<.46?.80:.92-.38*ss(.72,1,u);}else{w=u<.30?1:1-.86*Math.pow((u-.3)/.7,.9);h=u<.35?1.1:1.1-.74*(u-.35)/.65;}return [w*W0,h*H0];};
 const cutZ=.02,jag=(x,y)=>.05*Math.sin(x*61+seed)+.045*Math.sin(y*83+x*37)+.03*Math.sin(x*190+y*140),keep=p=>!brk||(brk===1?p[2]>cutZ+jag(p[0],p[1]):p[2]<cutZ+jag(p[0],p[1]));
 const at=(k,z,s=1)=>{const [w,h]=env(z);const q=prof[(k+np)%np];return [q[0]*w*s,q[1]*h*s,z];};
 // armour in rings with trenches between
 const nseg=kind==='heavy'?13:15;let z=-1;const gaps=[];
 for(let i=0;i<nseg;i++){const len=2/nseg*(.72+r()*.56),e=i===nseg-1?1:Math.min(1,z+len),gp=.010+r()*.012,a=z+gp*.5,b=e-gp*.5;if(b<=a)break;gaps.push(e);const tall=1+(r()-.5)*.09;
  for(let k=0;k<np;k++){const q=[at(k+1,a,tall),at(k,a,tall),at(k,b,tall),at(k+1,b,tall)];// outward winding
   const wd=Math.hypot(...sub(q[0],q[1])),dp=b-a;g.quad(...q,0);
   const mid=mul(q.reduce(add),.25);for(const [f,zz] of[[0,a],[1,b]]){const o=at(k,zz,tall),p=at(k+1,zz,tall),oi=at(k,zz,.84),pi=at(k+1,zz,.84);f?g.quad(o,oi,pi,p,1):g.quad(p,pi,oi,o,1);}
   continue;const nx=Math.max(1,Math.round(wd/(lod?.09:.045))),nz=Math.max(1,Math.round(dp/(lod?.10:.05)));
   for(let u=0;u<nx;u++)for(let v=0;v<nz;v++){if(r()<.16)continue;const P=(s,t)=>mix(mix(q[1],q[0],s),mix(q[2],q[3],s),t),u1=u+1,vv=v+(r()<.18&&v<nz-1?2:1);const c=[P(u1/nx,v/nz),P(u/nx,v/nz),P(u/nx,Math.min(vv/nz,1)),P(u1/nx,Math.min(vv/nz,1))];const hh=[.0012,.0025,.0045,.0075][r()*r()*4|0];g.plate(c,hh,.05+r()*.05,0);
    if(!lod&&r()<.30){const n=nm(cr(sub(c[1],c[0]),sub(c[3],c[0]))),cc=add(mul(c.reduce(add),.25),mul(n,hh));const X=nm(sub(c[1],c[0])),Z=nm(sub(c[3],c[0]));for(let t=0;t<1+r()*3;t++){const o=add(cc,add(mul(X,(r()-.5)*wd/nx*.6),mul(Z,(r()-.5)*dp/nz*.6)));const w=.0015+r()*.006,l=.002+r()*.012,h=.0015+r()*.0055;const A=[[-1,-1],[1,-1],[1,1],[-1,1]].map(([i,j])=>add(o,add(mul(X,i*w),mul(Z,j*l))));g.plate([A[0],A[1],A[2],A[3]],h,0,r()<.4?1:0,.12);}}}}
  // trench machinery
  if(lod<2&&i<nseg-1)for(let k=0;k<np;k++){const m=1;for(let t=0;t<m;t++){const s=r(),p=mix(at(k,e,.90),at(k+1,e,.90),s);g.box(p,[.002+r()*.008,.002+r()*.007,gp*(.4+r()*.5)],1);}}
  z=e;}
 // core tube seen through the trenches, bow and stern caps
 for(let k=0;k<np;k++){const n=lod?6:14;for(let i=0;i<n;i++){const a=-1+2*i/n,b=a+2/n;g.quad(at(k+1,a,.85),at(k,a,.85),at(k,b,.85),at(k+1,b,.85),1);}g.tri([0,0,1.004],at(k+1,1),at(k,1),0);g.tri([0,0,-1],at(k,-1),at(k+1,-1),1);}
 const top=z=>env(z)[1]*(kind==='heavy'?.9:1);
 if(brk!==1){// bridge tower: tiers, sensor mast, dish
  const bz=kind==='raider'?-.42:-.50,y=top(bz),s=kind==='heavy'?1.15:1;g.box([0,y+.018*s,bz],[.052*s,.022*s,.13],0,[.86,.9]);g.box([0,y+.052*s,bz-.02],[.036*s,.018*s,.085],0,[.80,.86]);g.box([0,y+.082*s,bz-.03],[.054*s,.013*s,.040],0,[.9,.78]);g.box([0,y+.0835*s,bz+.0095],[.049*s,.0035,.002],4);g.box([0,y+.102*s,bz-.04],[.018*s,.010*s,.022],0,[.7,.7]);
  g.box([.043*s,y+.112*s,bz-.03],[.0045,.022*s,.010],0,[.6,.6]);g.box([-.043*s,y+.112*s,bz-.03],[.0045,.022*s,.010],0,[.6,.6]);
  if(lod<2){for(const [x,h,w] of[[0,.12,.0016],[.010,.07,.0011],[-.012,.085,.0011]])g.beam([x,y+.108*s,bz-.045],[x,y+.108*s+h,bz-.052],w,1);for(let i=0;i<4;i++)g.beam([-.016,y+.13*s+i*.018,bz-.048],[.016,y+.13*s+i*.018,bz-.048],.0009,1);
   if(!lod)for(let i=0;i<46;i++){const s2=r()<.5?-1:1;g.box([s2*(.030+r()*.022)*s,y+.004+r()*.045*s,bz+(r()-.5)*.24],[.002+r()*.005,.002+r()*.005,.003+r()*.010],r()<.5?1:0);}}
  // engines
  const E=kind==='heavy'?[[-.09,.03,.040],[0,.03,.040],[.09,.03,.040],[-.05,-.045,.028],[.05,-.045,.028]]:kind==='raider'?[[-.075,0,.044],[.075,0,.044],[0,.012,.026]]:[[-.058,.035,.036],[.058,.035,.036],[0,-.035,.040]];const n=lod>1?8:lod?14:26;
  for(const [x,yy,R] of E){g.lathe([x,yy,-.985],[0,0,-1],[[R*.80,-.05],[R*.96,0],[R*.90,.012],[R*1.04,.018],[R*1.0,.045],[R*1.12,.088],[R*1.06,.090],[R*.78,.045,1],[R*.55,.018,2],[0,.016,2]],n,0);if(!lod)for(let i=0;i<10;i++){const a=i/10*6.283;g.beam([x+Math.cos(a)*R*.99,yy+Math.sin(a)*R*.99,-.99],[x+Math.cos(a)*R*1.10,yy+Math.sin(a)*R*1.10,-1.07],.0022,1);}}}
 // turrets
 const tz=kind==='heavy'?[-.18,0,.18,.38,.56]:kind==='raider'?[-.05,.25]:[-.22,-.04,.16,.36];for(const zz of tz){if(brk&&!keep([0,0,zz]))continue;for(const sx of kind==='heavy'?[-1,1]:[0]){const x=sx*env(zz)[0]*.49,y=env(zz)[1]*(kind==='heavy'?1.1:1)+.003;const S=kind==='heavy'?.85:1;g.lathe([x,y,zz],[0,1,0],[[.020*S,0],[.020*S,.006],[.017*S,.007],[0,.007]],lod?8:18,1);g.box([x,y+.013*S,zz],[.015*S,.007*S,.019*S],0,[.74,.72]);const an=(r()-.5)*.5;for(const q of[-.0055,.0055])g.beam([x+q*S,y+.014*S,zz+.012*S],[x+q*S+Math.sin(an)*.05,y+.019*S,zz+.066*S],.0015*S,1);}}
 if(lod<1){for(let i=0;i<9;i++){const zz=-.7+r()*1.4,s=r()<.5?-1:1,[w,h]=env(zz);const x=s*w*.72;g.beam([x,-h*.55,zz],[x*1.05,-h*.55-.03-r()*.05,zz-.01],.0009,1);}
  // recessed hangar mouths
  for(const s of[-1,1]){const zz=.02,[w]=env(zz);g.box([s*(w+.002),-.004,zz-.12],[.004,.016,.075],1);g.box([s*(w+.0062),-.004,zz-.12],[.0004,.011,.066],4);}}
 let T=g.T;
 if(brk){T=T.filter(t=>keep(mul(t.v.reduce(add),1/3)));const h=new G(),s=brk===1?1:-1,[w,hh]=env(cutZ);// decks, bulkheads, conduits left hanging out of the wound
  const L=lod?3:6;for(let d=0;d<L;d++){const y=-hh*.75+hh*1.5*d/(L-1),n=lod?6:18;for(let i=0;i<n;i++){const x0=-w*.80+w*1.6*i/n,x1=x0+w*1.6/n,e0=cutZ+jag(x0,y)-s*(r()*.055-.01),e1=cutZ+jag(x1,y)-s*(r()*.055-.01),B=cutZ+s*.20;for(const o of[0,.003]){const q=[[x0,y+o,B],[x1,y+o,B],[x1,y+o+(r()-.5)*.010,e1],[x0,y+o+(r()-.5)*.010,e0]];(o>0)===(s>0)?h.quad(...q,3):h.quad(...q.reverse(),3);}}}
  const V=lod?3:7;for(let i=0;i<V;i++){const x=-w*.75+w*1.5*i/(V-1);h.box([x,0,cutZ+s*(.07+r()*.05)],[.0018,hh*.78,.06],3);}
  if(lod<2)for(let i=0;i<(lod?14:60);i++){const x=(r()-.5)*w*1.7,y=(r()-.5)*hh*1.6;let p=[x,y,cutZ+s*.03];for(let q=0;q<3;q++){const t=add(p,[(r()-.5)*.03,(r()-.5)*.03,-s*(.012+r()*.030)]);h.beam(p,t,.0008+r()*.0022,r()<.3?1:3);p=t;}}
  h.quad([-w*.82,-hh*.82,cutZ+s*.16],[w*.82,-hh*.82,cutZ+s*.16],[w*.82,hh*.82,cutZ+s*.16],[-w*.82,hh*.82,cutZ+s*.16],3);h.quad([w*.82,-hh*.82,cutZ+s*.16],[-w*.82,-hh*.82,cutZ+s*.16],[-w*.82,hh*.82,cutZ+s*.16],[w*.82,hh*.82,cutZ+s*.16],3);T=T.concat(h.T);}
 return T;}
