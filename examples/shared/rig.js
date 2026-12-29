// Fifteen-bone rig for the bodies. Joints are damped springs around the posture a limp body takes in free
// fall; spin throws the limbs outward and a nearby blast shoves the body and whips them.
window.Rig = (() => {
const N=15,D=Math.PI/180,G=window.JSuit;let mesh=null;
const load=async()=>{if(mesh)return mesh;mesh=[];for(const s of G.lod){const z=Uint8Array.from(atob(s),c=>c.charCodeAt(0));const b=await new Response(new Blob([z]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer();const n=b.byteLength/16,v=new DataView(b),u=new Uint8Array(b),p=new Float32Array(n*3),q=new Float32Array(n*3),x=new Uint8Array(n*8);
 for(let i=0;i<n;i++){for(let k=0;k<3;k++){p[i*3+k]=v.getInt16(i*16+k*2,true)/G.scale;q[i*3+k]=v.getInt8(i*16+6+k)/127;}x.set(u.subarray(i*16+9,i*16+14),i*8);}mesh.push({p,n:q,x});}return mesh;};
// [stiffness, damping, min x, max x, min z, max z] in degrees
const LIM=[[0,1,0,0,0,0],[26,3.2,-14,22,-10,10],[20,2.8,-28,30,-24,24],[9,1.5,-150,40,-20,105],[11,1.7,-70,50,-12,12],[16,2,-45,45,-25,25],[9,1.5,-150,40,-105,20],[11,1.7,-70,50,-12,12],[16,2,-45,45,-25,25],[10,1.7,-110,28,-8,45],[12,1.9,0,128,-6,6],[18,2.4,-14,42,-12,12],[10,1.7,-110,28,-45,8],[12,1.9,0,128,-6,6],[18,2.4,-14,42,-12,12]];
const make=r=>{const j=(m,s)=>m+(r()-.5)*2*s,rest=[...Array(N)].map(()=>[0,0]);rest[1]=[j(5,6),j(0,5)];rest[2]=[j(14,12),j(0,16)];
 for(const [b,s] of[[3,-1],[6,1]]){rest[b]=[-j(8,30),s*j(34,20)];rest[b+1]=[j(18,18),0];rest[b+2]=[j(10,14),s*j(0,10)];}
 for(const [b,s] of[[9,-1],[12,1]]){rest[b]=[-j(26,24),s*j(7,5)];rest[b+1]=[j(44,26),0];rest[b+2]=[j(20,10),0];}
 return {rest,a:rest.map(v=>[...v]),w:rest.map(()=>[0,0]),ph:r()*50,vel:[0,0,0],off:[0,0,0],spin:0};};
const mul=(a,b)=>{const o=new Float32Array(12);for(let r=0;r<3;r++)for(let c=0;c<4;c++)o[r*4+c]=a[r*4]*b[c]+a[r*4+1]*b[4+c]+a[r*4+2]*b[8+c]+(c===3?a[r*4+3]:0);return o;};
const joint=(j,x,z)=>{const cx=Math.cos(x),sx=Math.sin(x),cz=Math.cos(z),sz=Math.sin(z);const m=[cz,-sz*cx,sz*sx, sz,cz*cx,-cz*sx, 0,sx,cx];const o=new Float32Array(12);for(let r=0;r<3;r++){o[r*4]=m[r*3];o[r*4+1]=m[r*3+1];o[r*4+2]=m[r*3+2];o[r*4+3]=j[r]-(m[r*3]*j[0]+m[r*3+1]*j[1]+m[r*3+2]*j[2]);}return o;};
const step=(g,dt,t,rate)=>{dt=Math.min(dt,.05);for(let b=1;b<N;b++){const L=LIM[b],a=g.a[b],w=g.w[b],r=g.rest[b],s=b>=6&&b<=8||b>=12?1:-1,arm=b>=3&&b<=8;
  const tx=r[0]+4*Math.sin(t*.31+g.ph+b*1.7),tz=r[1]+3*Math.sin(t*.23+g.ph*2+b)+(b===3||b===6?s*Math.min(rate*rate*26,50):b===9||b===12?s*Math.min(rate*rate*9,18):0);
  w[0]+=((tx-a[0])*L[0]*.16-w[0]*L[1]*.55)*dt*4;w[1]+=((tz-a[1])*L[0]*.16-w[1]*L[1]*.55)*dt*4;a[0]+=w[0]*dt;a[1]+=w[1]*dt;
  for(const [k,lo,hi] of[[0,L[2],L[3]],[1,L[4],L[5]]]){if(a[k]<lo){a[k]=lo;w[k]*=-.25;}if(a[k]>hi){a[k]=hi;w[k]*=-.25;}}}
 for(let i=0;i<3;i++){g.vel[i]*=Math.exp(-dt*.25);g.vel[i]-=g.off[i]*dt*.10;g.off[i]+=g.vel[i]*dt;}g.spin*=Math.exp(-dt*.35);};
const hit=(g,dir,f)=>{for(let i=0;i<3;i++)g.vel[i]+=dir[i]*f*.10;g.spin+=f*1.6*(Math.random()<.5?-1:1);for(let b=1;b<N;b++){const k=b>=3?1:.35;g.w[b][0]+=(Math.random()-.5)*f*520*k;g.w[b][1]+=(Math.random()-.5)*f*360*k;}};
const solve=(g,out,row)=>{const M=[];for(let b=0;b<N;b++){const l=joint(G.joints[b],g.a[b][0]*D,g.a[b][1]*D);M[b]=G.parent[b]<0?l:mul(M[G.parent[b]],l);out.set(M[b],(row*N*3)*4+b*12);}};
return {N,load,make,step,hit,solve};
})();
