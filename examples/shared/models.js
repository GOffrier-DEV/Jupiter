// Procedural meshes. Each returns {p:Float32Array, n:Float32Array} as triangle soup.
window.JModels = (() => {
const rng = s => () => { s |= 0; s = s + 0x6D2B79F5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
const sub=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]],add=(a,b)=>[a[0]+b[0],a[1]+b[1],a[2]+b[2]],mul=(a,s)=>[a[0]*s,a[1]*s,a[2]*s],
 cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]],dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2],
 norm=a=>{const l=Math.hypot(...a)||1;return [a[0]/l,a[1]/l,a[2]/l];};
const hash=(x,y,z)=>{const s=Math.sin(x*127.1+y*311.7+z*74.7)*43758.5453;return s-Math.floor(s);};
const vn=p=>{const i=p.map(Math.floor),f=p.map((v,k)=>{const t=v-i[k];return t*t*(3-2*t);});let r=0;
 for(let a=0;a<8;a++){const x=a&1,y=a>>1&1,z=a>>2&1;r+=hash(i[0]+x,i[1]+y,i[2]+z)*(x?f[0]:1-f[0])*(y?f[1]:1-f[1])*(z?f[2]:1-f[2]);}return r;};
class B{constructor(){this.p=[];this.n=[];}
 tri(a,b,c,na,nb,nc){const f=na?0:norm(cross(sub(b,a),sub(c,a)));this.p.push(...a,...b,...c);this.n.push(...(na||f),...(nb||f),...(nc||f));}
 quad(a,b,c,d){this.tri(a,b,c);this.tri(a,c,d);}
 // box with centre c, half sizes h, axes x,y,z, optional taper of the +z end
 box(c,h,ax=[[1,0,0],[0,1,0],[0,0,1]],tp=1){const v=(x,y,z)=>{const k=z>0?tp:1;return add(c,add(mul(ax[0],x*h[0]*k),add(mul(ax[1],y*h[1]*k),mul(ax[2],z*h[2]))));};
  const q=(a,b,c,d)=>this.quad(v(...a),v(...b),v(...c),v(...d));
  q([-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]);q([1,-1,-1],[-1,-1,-1],[-1,1,-1],[1,1,-1]);q([1,-1,1],[1,-1,-1],[1,1,-1],[1,1,1]);
  q([-1,-1,-1],[-1,-1,1],[-1,1,1],[-1,1,-1]);q([-1,1,1],[1,1,1],[1,1,-1],[-1,1,-1]);q([-1,-1,-1],[1,-1,-1],[1,-1,1],[-1,-1,1]);}
 beam(a,b,w,h,up=[0,1,0]){const z=norm(sub(b,a)),x=norm(cross(up,z)),y=cross(z,x);this.box(mul(add(a,b),.5),[w,h,Math.hypot(...sub(b,a))/2],[x,y,z]);}
 tube(path,rad,sides=9){const rings=[];let up=[.31,.87,.39];
  path.forEach((c,i)=>{const t=norm(sub(path[Math.min(i+1,path.length-1)],path[Math.max(i-1,0)]));const x=norm(cross(up,t)),y=cross(t,x);up=y;
   const r=typeof rad==='function'?rad(i/(path.length-1)):rad;const g=[];for(let k=0;k<=sides;k++){const a=k/sides*6.28318,n=add(mul(x,Math.cos(a)),mul(y,Math.sin(a)));g.push([add(c,mul(n,r)),n]);}rings.push(g);});
  for(let i=0;i<rings.length-1;i++)for(let k=0;k<sides;k++){const a=rings[i][k],b=rings[i][k+1],c=rings[i+1][k+1],d=rings[i+1][k];this.tri(a[0],b[0],c[0],a[1],b[1],c[1]);this.tri(a[0],c[0],d[0],a[1],c[1],d[1]);}
  [[rings[0],path[0],-1],[rings[rings.length-1],path[path.length-1],1]].forEach(([g,c,s])=>{for(let k=0;k<sides;k++)s>0?this.tri(c,g[k][0],g[k+1][0]):this.tri(c,g[k+1][0],g[k][0]);});}
 // displaced sphere, f(dir) -> point
 blob(f,sub_=20){const P=[];for(let i=0;i<=sub_;i++){P.push([]);for(let j=0;j<=sub_*2;j++){const a=i/sub_*Math.PI,b=(j%(sub_*2))/sub_*Math.PI;P[i].push(f([Math.sin(a)*Math.cos(b),Math.cos(a),Math.sin(a)*Math.sin(b)]));}}
  const N=(i,j)=>{const m=sub_*2,w=k=>(k+m)%m;if(i===0||i===sub_)return norm(sub(P[i][0],P[sub_-i][0]));return norm(cross(sub(P[i][w(j+1)],P[i][w(j-1)]),sub(P[i+1][w(j)],P[i-1][w(j)])));};
  for(let i=0;i<sub_;i++)for(let j=0;j<sub_*2;j++){const a=P[i][j],b=P[i][j+1],c=P[i+1][j+1],d=P[i+1][j];const s=[N(i,j),N(i,j+1),N(i+1,j+1),N(i+1,j)];this.tri(a,b,c,s[0],s[1],s[2]);this.tri(a,c,d,s[0],s[2],s[3]);}}
 done(){return {p:new Float32Array(this.p),n:new Float32Array(this.n)};}}
const M={};
M.rock=(seed,lod=0)=>{const b=new B(),o=[seed*7.3,seed*3.1,seed*9.7],r=rng(seed),st=[.6+r()*.6,.5+r()*.5,.7+r()*.6],cuts=[...Array(9)].map(()=>[norm([r()-.5,r()-.5,r()-.5]),.55+r()*.35]);
 b.blob(d=>{let k=1;for(const [n,h] of cuts){const c=dot(d,n);if(c>0)k=Math.min(k,h/c);}
  k*=.86+.30*vn(add(mul(d,2.3),o))+.13*vn(add(mul(d,6),o))+.05*vn(add(mul(d,14),o));return [d[0]*k*st[0],d[1]*k*st[1],d[2]*k*st[2]];},[24,11,5][lod]);return b.done();};
// warship along z, length ~2. broken: 0 whole, 1 fore half, 2 aft half
M.ship=(seed,broken=0,lod=0)=>{const b=new B(),r=rng(seed),W=.13+r()*.05,Hh=.075+r()*.03;
 const prof=z=>{const k=(z+1)/2;return k<.16?.72+.3*k/.16:k<.62?1:1-.82*Math.pow((k-.62)/.38,1.35);};
 const z0=broken===1?-.05:-1,z1=broken===2?.12:1,n=22;
 for(let i=0;i<n;i++){const a=-1+2*i/n,c=a+2/n,m=(a+c)/2;if(m<z0||m>z1)continue;const e=prof(m),j=.90+r()*.16;
  b.box([0,0,m],[W*e*j,Hh*e*(.86+r()*.2),1/n*.97]);b.box([0,Hh*e*.8,m],[W*e*.62*j,Hh*e*.55,1/n*(.6+r()*.4)]);b.box([0,-Hh*e*.8,m],[W*e*.5*j,Hh*e*.5,1/n*(.6+r()*.4)]);
  if(lod<2)for(let s=-1;s<=1;s+=2){b.box([s*W*e*.98,(r()-.5)*Hh*.5,m],[W*.10,Hh*e*(.15+r()*.3),1/n*(.3+r()*.65)]);}
  for(let g=0;g<[34,12,2][lod];g++){const s=r()<.5?-1:1,top=r()<.62;const w=.004+r()*.017,h=.003+r()*.017,l=.006+r()*.03;
   if(top)b.box([(r()-.5)*W*e*1.15,(r()<.7?1:-1)*Hh*e*1.33,m+(r()-.5)/n*1.7],[w,h,l]);else b.box([s*W*e*(1.0+r()*.05),(r()-.5)*Hh*e*1.5,m+(r()-.5)/n*1.7],[h,w,l]);}}
 if(broken!==1){b.box([0,Hh*2.0,-.52],[W*.32,Hh*.95,.10],undefined,.8);b.box([0,Hh*3.0,-.50],[W*.55,Hh*.22,.05]);b.beam([0,Hh*3,-.55],[0,Hh*5.4,-.60],.004,.004,[1,0,0]);b.beam([W*.2,Hh*3,-.55],[W*.24,Hh*4.4,-.57],.003,.003,[1,0,0]);
  for(let i=0;i<5;i++){const x=(i-2)*W*.42,y=(i%2?-.35:.35)*Hh;b.tube([[x,y,-.96],[x,y,-1.05],[x,y,-1.12]],t=>.026+.012*t,14);}}
 for(let i=0;i<7;i++){const z=-.35+i*.15;if(z<z0||z>z1)continue;const s=i%2?-1:1,x=s*W*.45*prof(z),y=Hh*1.5*prof(z);b.box([x,y,z],[.022,.014,.030]);b.beam([x+.008,y+.006,z],[x+.008,y+.012,z+.085],.003,.003);b.beam([x-.008,y+.006,z],[x-.008,y+.012,z+.085],.003,.003);}
 if(broken){const z=broken===1?z0:z1,s=broken===1?-1:1;for(let i=0;i<34;i++){const a=r()*6.28,x=Math.cos(a)*W*(.5+r()*.5),y=Math.sin(a)*Hh*(.5+r()*.9),l=.05+r()*.19;b.beam([x,y,z-s*.04],[x+(r()-.5)*.09,y+(r()-.5)*.09,z+s*l],.002+r()*.006,.002+r()*.009);}
  for(let i=0;i<4;i++){const zz=z+s*(.03+i*.04),pts=[];for(let k=0;k<=9+r()*6;k++){const a=k/16*6.28+i;pts.push([Math.cos(a)*W*.95,Math.sin(a)*Hh*1.3,zz+(r()-.5)*.01]);}b.tube(pts,.005,5);}}
 return b.done();};
// dead leviathan: skull, spine and ribs. ~4 units long on z
M.carcass=()=>{const b=new B(),r=rng(5),S=t=>[.16*Math.sin(t*2.6),.42*Math.sin(t*Math.PI*.9)-.1,1.25-t*3.4],n=38;
 for(let i=0;i<n;i++){const t=i/(n-1),c=S(t),k=(1-t*.80)*(t<.08?.6+t*5:1),j=S(Math.min(t+.01,1)),z=norm(sub(j,c)),x=norm(cross([0,1,0],z)),y=cross(z,x);
  b.blob(d=>add(c,add(mul(x,d[0]*.062*k),add(mul(y,d[1]*.055*k),mul(z,d[2]*.040*(k*.6+.4))))),7);
  b.tube([add(c,mul(y,.03*k)),add(c,add(mul(y,.12*k),mul(z,.03))),add(c,add(mul(y,(.17+.05*r())*k),mul(z,.075)))],u=>(.022*(1-u*.85))*k,6);
  if(t>.07&&t<.66)for(let s=-1;s<=1;s+=2){if(r()<.24)continue;const L=.62*Math.sin(Math.min((t-.03)/.60,1)*Math.PI*.80+.38),cut_=r()<.45?.35+r()*.4:1,pts=[];
   for(let q=0;q<=16;q++){const a=q/16*2.55*cut_;pts.push(add(c,add(mul(x,s*Math.sin(a)*L*.70),add(mul(y,(Math.cos(a)-1)*L*.62),mul(z,a*.055+.012*Math.sin(i))))));}
   b.tube(pts,u=>(.021+.007*Math.sin(u*3))*(1-.72*u)*(.6+k*.5),7);}}
 return b.done();};
// skeletal fingers curled over a unit sphere. +z faces the viewer, limb along +y
M.hand=()=>{const b=new B(),r=rng(8);const F=[[-.46,1.45,.050],[-.20,1.80,.056],[.07,1.90,.058],[.34,1.62,.051]];
 const at=(az,th,h)=>{const s=Math.sin(th),c=Math.cos(th);const y=c*Math.cos(az),x=c*Math.sin(az);return mul([x,y,s],1+h);};
 F.forEach(([az,len,rad],fi)=>{const J=[0,.40,.70,.90,1].map(k=>-.62+k*len);const hh=[.34,.30,.21,.11,.010];const kn=J.map((th,i)=>at(az+(i-2)*.012*(fi-1.5),th,hh[i]));
  for(let i=0;i<4;i++){const a=kn[i],c=kn[i+1],pts=[];for(let q=0;q<=10;q++){const u=q/10;const m=add(mul(a,1-u),mul(c,u));pts.push(mul(m,1+.022*Math.sin(u*Math.PI)));}
   const w=rad*(1-i*.17);b.tube(pts,i<3?u=>w*(.62+.55*Math.pow(Math.abs(u*2-1),3)):u=>w*.95*Math.pow(1-u,.72)+.0015,12);
   if(i)b.blob(d=>add(a,mul(d,w*1.22*(1+.10*vn(mul(d,4))))),9);}
  for(let q=0;q<2;q++){const o=(q?1:-1)*rad*.7,pts=[];for(let u=0;u<=10;u++)pts.push(add(at(az+o*.35,-.62+u/10*len*.68,.255-u/10*.12),[o*.4,0,0]));b.tube(pts,.007+.004*r(),5);}});
 const th=[];[[-1.0,-.45,.30],[-1.0,.05,.26],[-.95,.42,.15],[-.88,.74,.012]].forEach(q=>th.push(at(q[0],q[1],q[2])));
 for(let i=0;i<3;i++){b.tube([th[i],mul(add(th[i],th[i+1]),.515),th[i+1]],i<2?u=>.050*(.7+.4*Math.abs(u*2-1)):u=>.046*(1-u)+.0015,10);b.blob(d=>add(th[i],mul(d,.058)),9);}
 return b.done();};
// torn hull: a bent plate, a length of girder, a crumpled lump
M.scrap=k=>{const b=new B(),r=rng(50+k);if(k===0){const n=5,G=[];for(let i=0;i<=n;i++)for(let j=0;j<=n;j++){const x=i/n*2-1,y=j/n*2-1,e=(i===0||i===n||j===0||j===n)?.28:.05;G.push([x+(r()-.5)*e,y+(r()-.5)*e,.34*x*x-.22*y*x+(r()-.5)*.10]);}for(let i=0;i<n;i++)for(let j=0;j<n;j++){const a=G[i*(n+1)+j],c=G[(i+1)*(n+1)+j],d=G[(i+1)*(n+1)+j+1],e=G[i*(n+1)+j+1];if(r()<.10)continue;b.quad(a,c,d,e);}}
 else if(k===1){let p=[-1.9,0,0];for(let i=0;i<5;i++){const q=[p[0]+.76,p[1]+(r()-.5)*.34,p[2]+(r()-.5)*.34];b.beam(p,q,.13,.05);b.beam(add(p,[0,.16,0]),add(q,[0,.16,0]),.05,.05);b.beam(p,add(q,[0,.16,0]),.025,.025);p=q;}}
 else{for(let i=0;i<7;i++)b.box([(r()-.5)*1.2,(r()-.5)*.9,(r()-.5)*1.2],[.12+r()*.5,.05+r()*.28,.1+r()*.45],[norm([1,(r()-.5)*.9,0]),norm([-(r()-.5)*.5,1,(r()-.5)*.6]),norm([0,(r()-.5)*.6,1])]);}return b.done();};
M.fighter=()=>{const b=new B();b.box([0,0,.35],[.16,.10,.65],undefined,.18);b.box([0,0,-.45],[.20,.13,.35]);b.box([0,.12,-.05],[.08,.07,.25],undefined,.4);for(const s of[-1,1]){b.beam([s*.15,0,-.35],[s*1.0,-.16,-.62],.035,.20,[0,0,1]);b.beam([s*.98,-.16,-.75],[s*.98,-.16,.25],.03,.05);b.tube([[s*.26,.02,-.85],[s*.26,.02,-.2]],.10,8);b.beam([s*.12,.1,-.55],[s*.34,.48,-.80],.02,.12,[0,0,1]);}return b.done();};
M.body=()=>{const b=new B(),el=(c,s,n=12)=>b.blob(d=>add(c,[d[0]*s[0],d[1]*s[1],d[2]*s[2]]),n),limb=(pts,a,c)=>{b.tube(pts,u=>a+(c-a)*u,10);pts.forEach((p,i)=>el(p,Array(3).fill((a+(c-a)*i/(pts.length-1))*1.06),7));};
 el([0,0,0],[.20,.28,.14]);el([0,-.24,0],[.17,.13,.13]);el([0,.42,.02],[.145,.16,.155],16);b.box([0,.06,-.18],[.17,.23,.09]);b.box([0,.02,.14],[.08,.06,.03]);b.tube([[0,.26,0],[0,.31,0]],.13,14);
 limb([[-.21,.17,0],[-.43,.08,.09],[-.55,.24,.24]],.078,.056);limb([[.21,.17,0],[.42,.26,.05],[.60,.13,.17]],.078,.056);el([-.58,.30,.28],[.05,.07,.05],8);el([.65,.10,.21],[.07,.05,.05],8);
 limb([[-.10,-.32,0],[-.15,-.62,.13],[-.17,-.90,-.02]],.098,.072);limb([[.10,-.32,0],[.19,-.60,.05],[.14,-.86,-.16]],.098,.072);el([-.17,-.98,.04],[.07,.05,.12],8);el([.14,-.94,-.12],[.07,.05,.12],8);
 const t=[];for(let i=0;i<=40;i++){const u=i/40;t.push([.1+u*1.7+.10*Math.sin(u*9),.05+.35*Math.sin(u*5)+.06*Math.sin(u*17),-.26-.5*u+.16*Math.cos(u*8)]);}b.tube(t,.013,6);return b.done();};
return {M,rng,add,sub,mul,cross,dot,norm};
})();
