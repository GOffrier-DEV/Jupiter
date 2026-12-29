// Renderer shared by the three concepts. No dependencies; works from file://.
window.Jupiter = (() => {
const {M,rng,add,sub,mul,cross,dot,norm}=JModels, S=JShaders, Q=new URLSearchParams(location.search.slice(1)||location.hash.slice(1));
const saved=(()=>{try{return localStorage.jupiterMotion;}catch{}})(),want=Q.get('motion')||saved;const calm=want==='reduce'||want!=='full'&&matchMedia('(prefers-reduced-motion: reduce)').matches;
const mix=(a,b,t)=>a+(b-a)*t, mixv=(a,b,t)=>a.map((v,i)=>mix(v,b[i],t)), sat=x=>Math.min(1,Math.max(0,x)), ease=t=>t<.5?4*t*t*t:1-Math.pow(-2*t+2,3)/2;
const SUN=norm([.86,.17,.48]), SAZ=Math.atan2(SUN[2],SUN[0]);
// order matches the tabs: Games, Homebrew, Media, Profile, System
const KIND=[0,2,1,3,4]; // tab -> surface recipe
const PLANETS=[
 {C:[0,0,0],R:2.3,atm:[.95,.62,.38],H:.010,aStr:14,emA:[1,.16,.02],emB:[1,.55,.2],relief:.25,cloud:0,ring:1,face:0,spin:0,bounce:[.50,.30,.18],glow:[0,0,0]},
 {C:[34,5,-26],R:1.1,atm:[1,.42,.18],H:.012,aStr:7,emA:[1,.10,.008],emB:[1,.52,.14],relief:1.5,cloud:.45,ring:0,face:0,spin:0,bounce:[.30,.10,.04],glow:[2.2,.5,.08]},
 {C:[-30,-6,-38],R:1.2,atm:[.36,.62,1],H:.011,aStr:17,emA:[1,.20,.03],emB:[1,.66,.30],relief:1.35,cloud:1,ring:0,face:1.2,spin:.0035,bounce:[.20,.24,.30],glow:[0,0,0]},
 {C:[-46,8,16],R:.9,atm:[1,1,1],H:.004,aStr:0,emA:[0,0,0],emB:[0,0,0],relief:1.5,cloud:0,ring:0,face:0,spin:0,bounce:[.30,.28,.24],glow:[0,0,0]},
 {C:[22,-9,40],R:1.15,atm:[1,.30,.20],H:.016,aStr:10,emA:[1,.02,.012],emB:[1,.24,.12],relief:1.6,cloud:.55,ring:0,face:.4,spin:.003,bounce:[.34,.07,.05],glow:[0,0,0]}];

function create(canvas,cfg){
 const gl=canvas.getContext('webgl2',{antialias:false,alpha:false,powerPreference:'high-performance',preserveDrawingBuffer:true});
 if(!gl||!gl.getExtension('EXT_color_buffer_float'))throw new Error('WebGL2 with float render targets is needed. Check that hardware acceleration is on in the browser.');
 const dbg=gl.getExtension('WEBGL_debug_renderer_info'),gpu=gl.getParameter(dbg?dbg.UNMASKED_RENDERER_WEBGL:gl.RENDERER)||'',soft=/swiftshader|llvmpipe|softpipe|basic render|software/i.test(gpu);
 const aniso=gl.getExtension('EXT_texture_filter_anisotropic');
 const QS=Math.min(+Q.get('q')||(soft?1024:4096),gl.getParameter(gl.MAX_TEXTURE_SIZE)),TW=Math.min(QS,cfg.close?2048:QS); // QS: close-up maps, TW: whole-planet maps
 const prog=(v,f)=>{const p=gl.createProgram();[[gl.VERTEX_SHADER,v],[gl.FRAGMENT_SHADER,f]].forEach(([t,s])=>{const o=gl.createShader(t);gl.shaderSource(o,s);gl.compileShader(o);if(!gl.getShaderParameter(o,gl.COMPILE_STATUS))throw new Error(gl.getShaderInfoLog(o)+'\n'+s.slice(0,120));gl.attachShader(p,o);});
  gl.linkProgram(p);if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw new Error(gl.getProgramInfoLog(p));
  const u={},T={};for(let i=0;i<gl.getProgramParameter(p,gl.ACTIVE_UNIFORMS);i++){const a=gl.getActiveUniform(p,i);u[a.name]=gl.getUniformLocation(p,a.name);T[a.name]=a.type;}
  return {use(o){gl.useProgram(p);this.set(o);return this;},set(o){for(const k in o){const l=u[k];if(!l)continue;const v=o[k];switch(T[k]){case gl.FLOAT:gl.uniform1f(l,v);break;case gl.INT:case gl.SAMPLER_2D:case gl.SAMPLER_2D_ARRAY:case gl.SAMPLER_2D_SHADOW:gl.uniform1i(l,v);break;case gl.FLOAT_VEC2:gl.uniform2fv(l,v);break;case gl.FLOAT_VEC3:gl.uniform3fv(l,v);break;case gl.FLOAT_VEC4:gl.uniform4fv(l,v);break;case gl.FLOAT_MAT4:gl.uniformMatrix4fv(l,false,v);}}}};};
 const empty=gl.createVertexArray(),tri=()=>{gl.bindVertexArray(empty);gl.drawArrays(gl.TRIANGLES,0,3);};
 const bind=(t,i=0)=>{gl.activeTexture(gl.TEXTURE0+i);gl.bindTexture(gl.TEXTURE_2D,t);};
 const mkTex=(w,h,ifmt,filt=gl.LINEAR,lv=1,wrap=gl.CLAMP_TO_EDGE)=>{const t=gl.createTexture();bind(t);gl.texStorage2D(gl.TEXTURE_2D,lv,ifmt,w,h);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,lv>1?gl.LINEAR_MIPMAP_LINEAR:filt);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,filt);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,wrap);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);return t;};
 const mkFb=t=>{const f=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,t,0);return f;};
 const P={sky:prog(S.VS_FS,S.SKY),planet:prog(S.VS_FS,S.PLANET),mesh:prog(S.MESH_VS,S.MESH),star:prog(S.STAR_VS,S.STAR),fx:prog(S.FX_VS,S.FX),down:prog(S.VS_FS,S.DOWN),up:prog(S.VS_FS,S.UP),streak:prog(S.VS_FS,S.STREAK),pack:prog(S.VS_FS,S.PACK),frag:prog(S.FRAG_VS,S.FRAG),grit:prog(S.GRIT_VS,S.GRIT),lum:prog(S.VS_FS,S.LUM),post:prog(S.VS_FS,S.POST),lens:prog(S.VS_FS,S.LENS),depth:prog(S.MESH_VS,S.DEPTH)};
 // ---- render targets
 let depT,st;let W=0,H=0,ms,msc,msd,hdr,hdrF,bl=[];
 function size(w,h){w=Math.max(64,w|0);h=Math.max(36,h|0);if(w===W&&h===H)return;if(ms){gl.deleteFramebuffer(ms);gl.deleteRenderbuffer(msc);gl.deleteRenderbuffer(msd);gl.deleteTexture(hdr);gl.deleteTexture(depT);gl.deleteFramebuffer(hdrF);bl.forEach(b=>{gl.deleteTexture(b.t);gl.deleteFramebuffer(b.f);});}
  W=w;H=h;const n=Math.min(soft?0:4,gl.getParameter(gl.MAX_SAMPLES));ms=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,ms);
  msc=gl.createRenderbuffer();gl.bindRenderbuffer(gl.RENDERBUFFER,msc);gl.renderbufferStorageMultisample(gl.RENDERBUFFER,n,gl.RGBA16F,W,H);gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.RENDERBUFFER,msc);
  msd=gl.createRenderbuffer();gl.bindRenderbuffer(gl.RENDERBUFFER,msd);gl.renderbufferStorageMultisample(gl.RENDERBUFFER,n,gl.DEPTH_COMPONENT24,W,H);gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.RENDERBUFFER,msd);
  hdr=mkTex(W,H,gl.RGBA16F);hdrF=mkFb(hdr);depT=mkTex(W,H,gl.DEPTH_COMPONENT24,gl.NEAREST);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.TEXTURE_2D,depT,0);bl=[];if(st)st.forEach(s=>{gl.deleteTexture(s.t);gl.deleteFramebuffer(s.f);});{const w=Math.max(2,W>>2),h=Math.max(2,H>>3);st=[0,1].map(()=>{const t=mkTex(w,h,gl.RGBA16F);return {t,f:mkFb(t),w,h};});}let a=W,b=H;for(let i=0;i<6;i++){a=Math.max(2,a>>1);b=Math.max(2,b>>1);const t=mkTex(a,b,gl.RGBA16F);bl.push({t,f:mkFb(t),w:a,h:b});}}
 const SMN=2048,smT=mkTex(SMN,SMN,gl.DEPTH_COMPONENT24),smF=gl.createFramebuffer();gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_COMPARE_MODE,gl.COMPARE_REF_TO_TEXTURE);gl.bindFramebuffer(gl.FRAMEBUFFER,smF);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.TEXTURE_2D,smT,0);gl.drawBuffers([gl.NONE]);gl.readBuffer(gl.NONE);
 // ---- bake planets and nebula in tiles so the driver never sees one huge draw
 const lumN=[0,1].map(()=>{const t=mkTex(1,1,gl.RGBA16F);return {t,f:mkFb(t)};});let lumI=0;const lumT=mkTex(1,1,gl.RGBA16F),lumF=mkFb(lumT);gl.clearColor(.075,.075,.075,1);gl.clear(gl.COLOR_BUFFER_BIT);
 const maps=[],caps=[];let sky,fbT,fbN=8;
 async function bake(progress){const only=Q.get('only'),jobs=only===null?[0,1,2,3,4,5]:[+only,5],h=TW/2,ts=Math.min(512,TW/2);let done=0;const total=(jobs.length*2-1)*(TW/ts)*(h/ts)+(cfg.close?(jobs.length-1)*2*Math.pow(QS/Math.min(512,QS/2),2):0);
  for(const k of jobs){const p=prog(S.VS_FS,S.BAKE(k===5?5:KIND[k])),out=[],lv=Math.log2(TW)+1|0;
   for(let pass=0;pass<(k===5?1:2);pass++){const t=mkTex(TW,h,gl.RGBA8,gl.LINEAR,lv,gl.REPEAT),f=mkFb(t);if(aniso)gl.texParameterf(gl.TEXTURE_2D,aniso.TEXTURE_MAX_ANISOTROPY_EXT,8);
    let n=0;for(let y=0;y<h;y+=ts)for(let x=0;x<TW;x+=ts){gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.viewport(0,0,TW,h);gl.disable(gl.BLEND);gl.disable(gl.DEPTH_TEST);gl.enable(gl.SCISSOR_TEST);gl.scissor(x,y,ts,ts);p.use({pass,eps:Math.PI*2/TW*1.2});tri();done++;
     if(++n%(soft?1:4)===0){gl.flush();progress(done/total);await new Promise(r=>setTimeout(r));}}
    gl.disable(gl.SCISSOR_TEST);bind(t);gl.generateMipmap(gl.TEXTURE_2D);out.push(t);gl.deleteFramebuffer(f);}
   if(k===5){sky=out[0];continue;}maps[k]=out;if(!cfg.close)continue;
   // the side this world shows us, at several times the density
   const cd=norm(sub(cams[k].pos,PLANETS[k].C)),a=spins[k],ca=Math.cos(a),sa=Math.sin(a),V0=norm([ca*cd[0]+sa*cd[2],cd[1],-sa*cd[0]+ca*cd[2]]),A0=norm(cross(V0,[0,1,0])),B0=cross(A0,V0),Th=Math.min(Math.acos(PLANETS[k].R/Math.hypot(...sub(cams[k].pos,PLANETS[k].C)))+.30,1.5),cp=prog(S.VS_FS,S.BAKE(KIND[k],true)),ct=Math.min(512,QS/2),cl=Math.log2(QS)+1|0,cap={V0,A0,B0,Th,t:[]};
   for(let pass=0;pass<2;pass++){const t=mkTex(QS,QS,gl.RGBA8,gl.LINEAR,cl),f=mkFb(t);if(aniso)gl.texParameterf(gl.TEXTURE_2D,aniso.TEXTURE_MAX_ANISOTROPY_EXT,16);let n=0;for(let y=0;y<QS;y+=ct)for(let x=0;x<QS;x+=ct){const dx=Math.max(0,Math.abs(x+ct/2-QS/2)-ct/2),dy=Math.max(0,Math.abs(y+ct/2-QS/2)-ct/2);done++;if(Math.hypot(dx,dy)>QS/2)continue;gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.viewport(0,0,QS,QS);gl.disable(gl.BLEND);gl.disable(gl.DEPTH_TEST);gl.enable(gl.SCISSOR_TEST);gl.scissor(x,y,ct,ct);cp.use({pass,eps:Th*2/QS*1.2,V0,A0,B0,Th});tri();if(++n%(soft?1:2)===0){gl.flush();progress(done/total);await new Promise(r=>setTimeout(r));}}
    gl.disable(gl.SCISSOR_TEST);bind(t);gl.generateMipmap(gl.TEXTURE_2D);cap.t.push(t);gl.deleteFramebuffer(f);}caps[k]=cap;}
  for(let i=0;i<5;i++)maps[i]=maps[i]||maps[+only];
  // simulated explosions: three clips of 64 frames, one texture layer each
  const clips=[JPyro.fuel,JPyro.burst,JPyro.snap],ims=await Promise.all(clips.map(s=>new Promise((ok,no)=>{const i=new Image();i.onload=()=>ok(i);i.onerror=no;i.src=s;}))),sz=ims[0].width;fbT=gl.createTexture();gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D_ARRAY,fbT);gl.texStorage3D(gl.TEXTURE_2D_ARRAY,6,gl.RGBA8,sz,sz,3);for(const [k,v] of[[gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR],[gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE]])gl.texParameteri(gl.TEXTURE_2D_ARRAY,k,v);
  const pf=gl.createFramebuffer();ims.forEach((im,i)=>{const t=mkTex(im.width,im.height,gl.RGBA8);gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,im.width,im.height,gl.RGBA,gl.UNSIGNED_BYTE,im);gl.bindFramebuffer(gl.FRAMEBUFFER,pf);gl.framebufferTextureLayer(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,fbT,0,i);gl.viewport(0,0,sz,sz);gl.disable(gl.BLEND);gl.disable(gl.DEPTH_TEST);bind(t);P.pack.use({T0:0});tri();gl.deleteTexture(t);});gl.deleteFramebuffer(pf);gl.bindTexture(gl.TEXTURE_2D_ARRAY,fbT);gl.generateMipmap(gl.TEXTURE_2D_ARRAY);
  progress(1);}
 // ---- meshes
 gl.vertexAttrib4f(6,255,0,0,0);gl.vertexAttrib4f(7,0,0,0,0);
 const inst=(data,list)=>{const vao=gl.createVertexArray();gl.bindVertexArray(vao);if(data.x){gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,data.x,gl.STATIC_DRAW);gl.enableVertexAttribArray(6);gl.vertexAttribPointer(6,2,gl.UNSIGNED_BYTE,false,8,0);gl.enableVertexAttribArray(7);gl.vertexAttribPointer(7,3,gl.UNSIGNED_BYTE,false,8,2);}[data.p,data.n].forEach((d,i)=>{gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,d,gl.STATIC_DRAW);gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,3,gl.FLOAT,false,0,0);});
  const ib=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,ib);const arr=new Float32Array(list.length*16);gl.bufferData(gl.ARRAY_BUFFER,arr.byteLength,gl.DYNAMIC_DRAW);
  for(let i=0;i<4;i++){gl.enableVertexAttribArray(2+i);gl.vertexAttribPointer(2+i,4,gl.FLOAT,false,64,i*16);gl.vertexAttribDivisor(2+i,1);}
  return {vao,ib,arr,list,n:data.p.length/3};};
 const rot=(ax,a)=>{const [x,y,z]=ax,c=Math.cos(a),s=Math.sin(a),t=1-c;return [[t*x*x+c,t*x*y-s*z,t*x*z+s*y],[t*x*y+s*z,t*y*y+c,t*y*z-s*x],[t*x*z-s*y,t*y*z+s*x,t*z*z+c]];};
 const mm=(a,b)=>a.map(r=>[0,1,2].map(j=>r[0]*b[0][j]+r[1]*b[1][j]+r[2]*b[2][j]));
 const euler=(x,y,z)=>mm(rot([0,1,0],y),mm(rot([1,0,0],x),rot([0,0,1],z)));
 const ident=[[1,0,0],[0,1,0],[0,0,1]];
 // ---- cameras
 function shotCam(s,i,dt=0){const p=PLANETS[i],az=SAZ+s.az+dt,cl=Math.cos(s.el),d=s.d*p.R;const pos=add(p.C,[Math.cos(az)*cl*d,Math.sin(s.el)*d,Math.sin(az)*cl*d]);
  let f=norm(sub(p.C,pos)),r=norm(cross(f,[0,1,0])),u=cross(r,f);const th=s.fov,ta=th*16/9;
  f=norm(sub(sub(f,mul(r,s.x*ta)),mul(u,s.y*th)));r=norm(cross(f,[0,1,0]));u=cross(r,f);
  const c=Math.cos(s.roll||0),q=Math.sin(s.roll||0);return {pos,f,r:add(mul(r,c),mul(u,q)),u:add(mul(u,c),mul(r,-q)),th};}
 const cams=cfg.shots.map((s,i)=>shotCam(s,i));
 const spins=cfg.shots.map((s,i)=>SAZ+s.az+PLANETS[i].face+(s.face||0));
 // place a thing in the frame of a finished shot: x,y in screen units (-1..1), depth in planet radii
 const place=(tab,x,y,z,e=[0,0,0],sc=.1,o={})=>{const c=cams[tab],R=PLANETS[tab].R*(cfg.unit||1),d=z*R;const pos=add(c.pos,add(mul(c.f,d),add(mul(c.r,x*d*c.th*16/9),mul(c.u,y*d*c.th))));
  const b=[0,1,2].map(i=>[c.r[i],c.u[i],-c.f[i]]);return {tab,pos,m:mm(b,euler(...e)),s:sc*R,mat:0,sc:1,seed:Math.abs(x*7+y*3+z)%1,k:1,...o};};
 const groups=[];
 const addMesh=(datas,list)=>{if(!list.length)return;const rad=Math.max(...datas.map(d=>{let m=0;for(let i=0;i<d.p.length;i+=3)m=Math.max(m,Math.hypot(d.p[i],d.p[i+1],d.p[i+2]));return m;}));const g={list,rad,skin:!!datas[0].rig,lods:datas.map(d=>inst(d,list))};groups.push(g);return g;};
 // ---- warships are baked offline and unpacked once
 const fleet={};const loadShips=async()=>{const S=JShips;for(const n of['cruiser','heavy','raider'])fleet[n]=await Promise.all(S[n].map(b=>Promise.all(b.map(async s=>{const z=Uint8Array.from(atob(s),c=>c.charCodeAt(0)),f=await new Response(new Blob([z]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer(),m=f.byteLength/12,v=new DataView(f),u=new Uint8Array(f),p=new Float32Array(m*3),q=new Float32Array(m*3),x=new Uint8Array(m*8);for(let i=0;i<m;i++){for(let k=0;k<3;k++){p[i*3+k]=v.getInt16(i*12+k*2,true)/S.scale;q[i*3+k]=v.getInt8(i*12+6+k)/127;}x[i*8]=u[i*12+9];x[i*8+1]=u[i*12+10];}return {p,n:q,x};}))));};
 const shipMesh=(seed,brk)=>fleet[{7:'cruiser',12:'heavy',4:'raider'}[seed]||'cruiser'][brk|0];
 // ---- rigged bodies: every visible one gets a row of bone matrices
 const BN=Rig.N,BMAX=64,boneT=mkTex(BN*3,BMAX,gl.RGBA32F,gl.NEAREST),boneA=new Float32Array(BN*3*BMAX*4),bodies=[];let suit=null;
 const addBodies=list=>{const r=rng(bodies.length*13+5);list.forEach(o=>{o.g=Rig.make(r);o.row=o.k=bodies.length%BMAX;o.sc=1;o.seed=r();bodies.push(o);});addMesh(suit,list);};
 const rigStep=dt=>{const seen=[];for(const o of bodies){if(o.tab!==api.tab||!o.s)continue;o.an=(o.an||0)+(o.w||0)*(o.slow??1)*(api.slow??1)*dt;Rig.step(o.g,calm?dt*.3:dt,api.time,(o.w||o.v||0)*(o.slow??1)+Math.abs(o.g.spin));Rig.solve(o.g,boneA,o.row);seen.push(o);}if(seen.length){bind(boneT,5);gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,BN*3,BMAX,gl.RGBA,gl.FLOAT,boneA);}};
 const shove=(p,s)=>{for(const o of bodies){if(o.tab!==api.tab||!o.s)continue;const d=sub(o.pos,p),l=Math.hypot(...d),f=Math.min(s*s*3/(l*l+.02),1.4);if(f>.03)Rig.hit(o.g,mul(d,1/l),f);}};
 function debris(){const r=rng(11),L=[[],[],[],[]];const push=o=>L[r()*4|0].push(o);const any=()=>[r()*6.28,r()*6.28,r()*6.28],spin=()=>({ax:norm([r()-.5,r()-.5,r()-.5]),w:(r()-.5)*.25});
  // broken world: matter pouring out of the wound
  {const p=PLANETS[1],a=spins[1],d0=norm([Math.cos(a)*.94,.34,Math.sin(a)*.94]);const n=cfg.debris||420;for(let i=0;i<n;i++){const t=Math.pow(r(),1.7),j=norm([r()-.5,r()-.5,r()-.5]);const dist=.92+t*1.9;const dir=norm(add(d0,mul(j,.42+.5*t)));const s=.006+.055*Math.pow(r(),5)*(1.2-t*.6);
    push({orb:1,tab:1,pos:add(p.C,mul(dir,dist*p.R)),m:euler(...any()),s:s*p.R*1.5,mat:0,sc:1,seed:r(),k:1,...spin()});}}
  // ring of wreckage, kept clear of the camera
  {const p=PLANETS[0];for(let i=0;i<300;i++){const a=r()*6.283,q=1.42+r()*.85;const pos=add(p.C,[Math.cos(a)*q*p.R,(r()-.5)*.02*p.R,Math.sin(a)*q*p.R]);if(Math.hypot(...sub(pos,cams[0].pos))<.55*p.R)continue;push({tab:0,pos,m:euler(...any()),s:(.003+.012*Math.pow(r(),4))*p.R,mat:0,sc:1,seed:r(),k:1,...spin()});}}
  // near-camera scatter in every shot
  for(let t=0;t<5;t++)for(let i=0;i<(cfg.scatter??26);i++){const z=.35+r()*1.6;push({...place(t,(r()*2-1)*1.3,(r()*2-1)*1.25,z,any(),.0016+.008*Math.pow(r(),4)),...spin()});}
  L.forEach((l,i)=>addMesh([0,1,2].map(q=>M.rock(i+1,q)),l));}
 const api={gl,cfg,place,euler,PLANETS,SUN,soft,gpu,tab:+Q.get('tab')||0,idle:+Q.get('idle')||0,time:+Q.get('t')||20,flight:null,expo:1,fx:[],eye:0,unit:cfg.unit||1,fade:1,dive:0,fps:0,fx_:{bloom:1,ao:1,adapt:1,dof:1,mblur:1,shadow:1,env:1,volume:1,refract:1,flare:1,sss:1,bump:1,lod:1,cull:1}};api.stats=()=>stats;api.shakeAmt=(()=>{try{return +(localStorage.jupiterShake??1);}catch{return 1;}})();api.kick=0;api.flash=null;api.spin=(ax,a,m)=>mm(rot(ax,a),m);api.addLive=(name,args,list)=>{list.forEach(o=>o.mat=mats[o.mt]);if(name==='body')return addBodies(list);addMesh(name==='ship'?shipMesh(args[0],args[1]):[M[name](...args)],list);};let prev=null;
 const mats={rock:0,ship:1,hull:4,bone:2,suit:3};
 api.shove=shove;api.wire=(p,q,c,al,s)=>api.wires&&api.wires.push({tab:api.tab,p,c,a:al,s:s*PLANETS[api.tab].R,ty:3,d:sub(q,p)});api.bodies=bodies;api.add=(name,args,list)=>name==='body'?addBodies(list.map(o=>({...o,mat:3}))):addMesh(name==='ship'?shipMesh(args[0],args[1]):[M[name](...args)],list.map(o=>({...o,mat:mats[o.mt]??o.mat})));
 api.hand=(tab,phi,o={})=>{const c=cams[tab],p=PLANETS[tab];const to=norm(sub(c.pos,p.C));let u=norm(sub(add(mul(c.r,Math.sin(phi)),mul(c.u,Math.cos(phi))),mul(to,dot(add(mul(c.r,Math.sin(phi)),mul(c.u,Math.cos(phi))),to))));const r=cross(u,to);
  return {tab,pos:p.C,m:[0,1,2].map(i=>[r[i],u[i],to[i]]),s:p.R,mt:'bone',sc:3,seed:.3,k:1,grip:1,...o};};
 // ---- stars, dust, fx buffers
 const pts=(n,loc)=>{const v=gl.createVertexArray();gl.bindVertexArray(v);const b=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,b);let o=0;const st=loc.reduce((a,c)=>a+c)*4;loc.forEach((c,i)=>{gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,c,gl.FLOAT,false,st,o);o+=c*4;});gl.bufferData(gl.ARRAY_BUFFER,n*st,gl.DYNAMIC_DRAW);return {v,b,n};};
 const stars=pts(9000,[4,4]);{const r=rng(77),a=new Float32Array(9000*8);for(let i=0;i<9000;i++){let d;do d=[r()*2-1,r()*2-1,r()*2-1];while(Math.hypot(...d)>1);d=norm(d);if(i%3===0){const ax=norm([.3,.8,.45]);d=norm(sub(d,mul(ax,dot(d,ax)*(.75+.2*r()))));}
  const m=Math.pow(r(),14),t=r(),b=(.05+.30*Math.pow(r(),4)+5*m);const c=t<.25?[1,.72,.5]:t<.8?[1,.93,.86]:[.72,.84,1];a.set([...d,.0008+.0019*m+.0004*r(),c[0]*b,c[1]*b,c[2]*b,r()],i*8);}gl.bindBuffer(gl.ARRAY_BUFFER,stars.b);gl.bufferSubData(gl.ARRAY_BUFFER,0,a);}
 const FXN=2400,fxb=pts(FXN,[3,4,4,3]),fxa=new Float32Array(FXN*14);for(let i=0;i<4;i++)gl.vertexAttribDivisor(i,1);const dust=[];{const r=rng(5);for(let i=0;i<(cfg.dust??170);i++)dust.push([r(),r(),r(),r()]);}
 // The jump. P is distance covered, Z the lens, and near how far past the resting shot we slam in.
 const J={P:(t,v)=>v==='snap'?(t<.42?0:1):t<.13?0:t<.20?.45*Math.pow((t-.13)/.07,2):t<.62?.45+.50*(t-.20)/.42:t<.65?.95+.05*(t-.62)/.03:1,
  Z:(t,v)=>v==='snap'?(t<.42?1-.72*Math.pow(t/.42,2):1+.5*Math.exp(-(t-.42)*16)):t<.10?1-.12*ease(t/.10):t<.13?.88:t<.20?.88+.72*Math.pow((t-.13)/.07,.5):t<.62?1.60-.06*(t-.2)/.42:t<.65?1.54-.60*(t-.62)/.03:1-.06*Math.exp(-(t-.65)*14)*Math.cos((t-.65)*26),
  near:(t,v)=>{const a=v==='snap'?.42:.65;if(t<a)return .30;const x=(t-a)/(1-a);return .30*Math.exp(-6.5*x)*Math.cos(8*x);}};
 // wreckage buffers: one shared set of random numbers, three scrap meshes instanced over it
 const GN=24000,rb=gl.createBuffer();{const r=rng(404),a=new Float32Array(GN*8);for(let i=0;i<GN;i++){let d;do d=[r()*2-1,r()*2-1,r()*2-1];while(Math.hypot(...d)>1);d=norm(d);a.set([...d,r(),r(),r(),r(),r()],i*8);}gl.bindBuffer(gl.ARRAY_BUFFER,rb);gl.bufferData(gl.ARRAY_BUFFER,a,gl.STATIC_DRAW);}
 const rnd=(div,off)=>{gl.bindBuffer(gl.ARRAY_BUFFER,rb);for(let i=0;i<2;i++){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,32,off*32+i*16);gl.vertexAttribDivisor(i,div);}};
 const gritV=gl.createVertexArray();gl.bindVertexArray(gritV);rnd(0,0);
 const scrap=[0,1,2].map(k=>{const m=M.scrap(k),vao=gl.createVertexArray();gl.bindVertexArray(vao);rnd(1,k*900);[m.p,m.n].forEach((d,i)=>{gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,d,gl.STATIC_DRAW);gl.enableVertexAttribArray(2+i);gl.vertexAttribPointer(2+i,3,gl.FLOAT,false,0,0);});return {vao,n:m.p.length/3};});gl.bindVertexArray(null);
 const wreckU=b=>({O:b.p,ax:b.ax,J:b.J,V:b.v||[0,0,0],hemi:b.hemi||[0,1,0,0],S:b.s,t:b.t,seed:b.seed,hw:b.hw,fin:sat((b.life-b.t)/2.5)});
 const camNow=()=>{const t=api.time,sw=calm?0:1,F=api.flight;const s={...cfg.shots[api.tab]};if(api.dive)s.d*=1-.42*ease(api.dive);s.d*=1-(api.lunge||0);if(F&&!calm)s.d*=1-J.near(F.t,F.v);const a=shotCam(s,api.tab,sw*.022*Math.sin(t*.07));let c=a;
  if(F){const o=F.from,k=calm?ease(sat(F.t)):J.P(F.t,F.v),mid=Math.sin(k*Math.PI);let pos=mixv(o.pos,a.pos,k);pos=add(pos,[0,mid*mid*3.2,0]);if(F.v==='sling')pos=add(pos,mul(a.r,mid*7));if(!calm&&F.t<.13&&!F.quick)pos=add(pos,mul(o.f,-.10*ease(sat(F.t/.1))));
   const f=norm(add(mixv(o.f,a.f,k),mul(norm(sub(a.pos,o.pos)),mid*.9)));let up=norm(mixv(o.u,a.u,k));const r0=norm(cross(f,up)),bank=calm?0:mid*(F.v==='sling'?1.1:.10)*F.side;up=add(mul(up,Math.cos(bank)),mul(r0,Math.sin(bank)));const r=norm(cross(f,up));c={pos,f,r,u:cross(r,f),th:mix(o.th,a.th,k)*(calm?1:J.Z(F.t,F.v))};}
  const h=sw*.0016*(cfg.shake||1)*Math.min(api.shakeAmt,1);let x=h*(Math.sin(t*.9)+.6*Math.sin(t*2.13)),y=h*(Math.cos(t*.77)+.6*Math.sin(t*1.71));if(sw&&api.kick>.002){const k=Math.min(api.kick*api.kick,1)*.0022*api.shakeAmt;x+=k*(Math.sin(t*23)+.5*Math.sin(t*14.3+1));y+=k*(Math.sin(t*19+2)+.5*Math.sin(t*12.7));}const f=norm(add(c.f,add(mul(c.r,x),mul(c.u,y)))),r=norm(cross(f,c.u));return {...c,f,r,u:cross(r,f)};};
 const persp=(c,asp,n,f)=>{const {r,u,pos:p}=c,b=mul(c.f,-1),X=1/(c.th*asp),Y=1/c.th,A=(f+n)/(n-f),B=2*f*n/(n-f);const v=[[...r,-dot(r,p)],[...u,-dot(u,p)],[...b,-dot(b,p)]];
  const o=new Float32Array(16);for(let j=0;j<4;j++){o[j*4]=v[0][j]*X;o[j*4+1]=v[1][j]*Y;o[j*4+2]=v[2][j]*A+(j===3?B:0);o[j*4+3]=-v[2][j];}return o;};
 const near=c=>{let b=0,d=1e9;PLANETS.forEach((p,i)=>{const q=Math.hypot(...sub(p.C,c.pos))/p.R;if(q<d){d=q;b=i;}});return b;};
 const stats={drawn:0,culled:0,tris:0,lod:[0,0,0]};
 // one instanced draw per LOD; view is {c,tn,np} for culling and LOD choice, null for shadow casters
 function drawGroup(g,sel,view){const t=api.time,lods=g.lods||[g],cnt=lods.map(()=>0);for(const o of g.list){if(!o.s||!sel(o))continue;let m=o.m,s=o.s,p=o.pos;if(o.g){p=add(p,o.g.off);if(!calm)m=mm(rot(o.ax||[0,1,0],o.an||0),m);if(!calm)m=mm(rot([.36,.8,.48],o.g.turn=(o.g.turn||0)+(view?o.g.spin*(api.dt||0):0)),m);}if(o.orb&&api.pull){const v=sub(p,PLANETS[1].C),l=Math.hypot(...v),q=PLANETS[1].R*.93;p=add(PLANETS[1].C,mul(v,mix(1,Math.min(1,q/l*(.9+.2*o.seed)),api.pull)));}
   let L=lods.length>1?1:0;if(view){const v=sub(p,view.c.pos),z=dot(v,view.c.f),R=g.rad*s;let out=false;
    if(api.fx_.cull){if(z<-R)out=true;else if(z>R){const k=R*1.3;if(Math.abs(dot(v,view.c.r))>z*view.tn[0]+k||Math.abs(dot(v,view.c.u))>z*view.tn[1]+k)out=true;}
     if(!out&&!o.grip){const D=Math.hypot(...v),oc=sub(view.c.pos,view.np.C),q=mul(v,1/D),b=dot(oc,q),e=view.np.R-R;if(e>0){const h=b*b-dot(oc,oc)+e*e;if(h>0&&b<0&&-b<D)out=true;}}}
    if(out){stats.culled++;continue;}const px=R/Math.max(z,.01)/view.tn[1]*H;L=!api.fx_.lod?0:Math.min(lods.length-1,px>70?0:px>16?1:2);stats.lod[L]++;stats.drawn++;}
   if(o.w&&!calm&&!o.g)m=mm(rot(o.ax,t*o.w),m);if(o.g&&o.toK>.001){const z=norm(o.to),x=norm(cross([.12,1,.1],z)),y=cross(z,x),q=o.toK,B=m.map((r,i)=>[r[0]+(x[i]-r[0])*q,r[1]+(y[i]-r[1])*q,r[2]+(z[i]-r[2])*q]);const Z=norm(B.map(r=>r[2])),Y0=B.map(r=>r[1]),yd=dot(Y0,Z),Y=norm(Y0.map((v,i)=>v-Z[i]*yd)),X=cross(Y,Z);m=[0,1,2].map(i=>[X[i],Y[i],Z[i]]);}if(o.grip)s*=1-.012*sat(api.idle/25)+.004*Math.sin(t*.42*6.28);
   const G=lods[L];G.arr.set([m[0][0]*s,m[0][1]*s,m[0][2]*s,p[0],m[1][0]*s,m[1][1]*s,m[1][2]*s,p[1],m[2][0]*s,m[2][1]*s,m[2][2]*s,p[2],o.mat,o.sc,o.seed,o.k],cnt[L]*16);cnt[L]++;}
  lods.forEach((G,i)=>{const n=cnt[i];if(!n)return;if(view)stats.tris+=G.n/3*n;gl.bindVertexArray(G.vao);gl.bindBuffer(gl.ARRAY_BUFFER,G.ib);gl.bufferSubData(gl.ARRAY_BUFFER,0,G.arr.subarray(0,n*16));gl.drawArraysInstanced(gl.TRIANGLES,0,G.n,n);});}
 // orthographic sun view fitted to the hero pieces of one world
 const suns=[];const sunView=t=>{if(suns[t])return suns[t];const hero=[];groups.forEach(g=>g.list.forEach(o=>{if(o.tab===t&&o.mat)hero.push([o.pos,(g.rad*o.s)]);}));const P0=PLANETS[t];let c=P0.C,rd=P0.R*1.3;
  if(hero.length){c=mul(hero.reduce((a,h)=>add(a,h[0]),[0,0,0]),1/hero.length);rd=Math.max(...hero.map(h=>Math.hypot(...sub(h[0],c))+h[1]));}
  const r=norm(cross(SUN,[0,1,0])),u=cross(r,SUN),k=1/rd,D=rd*3,m=new Float32Array(16),row=[r.map(v=>v*k),u.map(v=>v*k),SUN.map(v=>-v/D)];for(let j=0;j<3;j++)for(let i=0;i<3;i++)m[j*4+i]=row[i][j];for(let i=0;i<3;i++)m[12+i]=-dot(row[i],c);m[15]=1;return suns[t]={m,texel:2*rd/SMN};};
 const resolve=mask=>{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,ms);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,hdrF);gl.blitFramebuffer(0,0,W,H,0,0,W,H,mask,gl.NEAREST);};
 function render(c=camNow(),tabOnly=-1){const asp=W/H,tn=[c.th*asp,c.th],t=api.time,sunC=cfg.sun||[2.6,2.2,1.9],X=api.fx_;
  const ni=tabOnly>=0?tabOnly:near(c),np=PLANETS[ni],sv=sunView(ni);stats.drawn=stats.culled=stats.tris=0;stats.lod=[0,0,0];
  if(tabOnly<0&&X.shadow){gl.bindFramebuffer(gl.FRAMEBUFFER,smF);gl.viewport(0,0,SMN,SMN);gl.disable(gl.BLEND);gl.enable(gl.DEPTH_TEST);gl.depthMask(true);gl.clear(gl.DEPTH_BUFFER_BIT);bind(boneT,5);P.depth.use({VP:sv.m,BT:5,skin:0});groups.forEach(g=>{P.depth.set({skin:g.skin});drawGroup(g,o=>o.tab===ni,null);});}
  gl.bindFramebuffer(gl.FRAMEBUFFER,ms);gl.viewport(0,0,W,H);gl.clearColor(0,0,0,1);gl.depthMask(true);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.disable(gl.DEPTH_TEST);gl.disable(gl.CULL_FACE);
  const ray={cR:c.r,cU:c.u,cF:c.f,cP:c.pos,tn};gl.disable(gl.BLEND);bind(sky);P.sky.use({...ray,T0:0,L:SUN,occ:api.occ||[0,1,0,0],tintA:cfg.nebA||[.55,.12,.06],tintB:cfg.nebB||[.10,.16,.24]});tri();
  const VP=persp(c,asp,.01,400);gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE);
  P.star.use({occ:api.occ||[0,1,0,0],VP,cP:c.pos,ps:H/c.th*.92,time:t});gl.bindVertexArray(stars.v);gl.drawArrays(gl.POINTS,0,stars.n);
  gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);gl.enable(gl.SCISSOR_TEST);
  const ord=PLANETS.map((p,i)=>[Math.hypot(...sub(p.C,c.pos)),i]).sort((a,b)=>b[0]-a[0]);
  for(const [d,i] of ord){if(api.hide&&i===api.tab)continue;const p=PLANETS[i],ext=p.R*(p.ring?2.4:1.16);let x0=0,y0=0,x1=W,y1=H;
   if(d>ext*1.05){const v=sub(p.C,c.pos),z=dot(v,c.f),s=ext/Math.sqrt(d*d-ext*ext)*d;if(z<-ext)continue;if(z-ext>.05*d){const q=z-ext*.3>0?z:z,x=dot(v,c.r)/q/tn[0],y=dot(v,c.u)/q/tn[1],m=1.25*(d/z)*(d/z);const rx=s/q/tn[0]*m,ry=s/q/tn[1]*m;x0=(x-rx+1)/2*W;x1=(x+rx+1)/2*W;y0=(y-ry+1)/2*H;y1=(y+ry+1)/2*H;}}
   x0=Math.max(0,Math.floor(x0)-2);y0=Math.max(0,Math.floor(y0)-2);x1=Math.min(W,Math.ceil(x1)+2);y1=Math.min(H,Math.ceil(y1)+2);if(x1<=x0||y1<=y0)continue;gl.scissor(x0,y0,x1-x0,y1-y0);
   const osc=calm?0:Math.sin(t*.031)*.035,a=spins[i]+(i===3?api.twist||0:0)+(p.spin&&!cfg.close?p.spin*(calm?0:t):osc*(p.spin?2.2:1));bind(maps[i][0],0);bind(maps[i][1],1);bind(sky,2);const cap=caps[i]||{V0:[1,0,0],A0:[0,0,1],B0:[0,1,0],Th:0};if(cap.t){bind(cap.t[0],6);bind(cap.t[1],7);}else{bind(maps[i][0],6);bind(maps[i][1],7);}
   const e=i===0?api.eye:0;P.planet.use({...ray,T6:6,T7:7,V0:cap.V0,A0:cap.A0,B0:cap.B0,Th:cap.Th,hx:api.hor?api.hor[i]:0,lit:api.lit||0,pit:i===0&&api.pit||[0,0,1],shade:i===api.tab&&api.shade||[0,1,0,-9],eyes:(i===0||i===4)&&i===api.tab?api.eyes||0:0,hit:api.hitS&&api.hitS.tab===i?[...api.hitS.n,api.hitS.t]:[0,1,0,-1],bP:tabOnly<0&&api.flash&&i===ni?api.flash.p:[0,9e3,0],bC:tabOnly<0&&api.flash&&i===ni?api.flash.c:[0,0,0],T0:0,T1:1,T2:2,fSpec:X.env,fSSS:X.sss,C:p.C,R:p.R,H:p.H,aStr:p.aStr/(p.H*100),L:SUN,sunC,atm:p.atm,emA:p.emA,emB:p.emB,relief:p.relief*X.bump,time:t,px:2*c.th/H,spin:[Math.cos(a),Math.sin(a)],kind:KIND[i],ring:p.ring,cloudAmt:p.cloud,eyeOpen:e,gaze:api.gaze||[0,0]});tri();}
  gl.disable(gl.SCISSOR_TEST);
  
  gl.disable(gl.BLEND);gl.enable(gl.DEPTH_TEST);
  const fL=tabOnly<0&&api.flash,bP=fL?fL.p:[0,9e3,0],bC=fL?fL.c:[0,0,0],wa=spins[1],mu={bP,bC,VP,cP:c.pos,L:SUN,C:np.C,R:np.R,bounce:np.bounce,glow:np.glow,glowP:ni===1?add(np.C,[Math.cos(wa)*.6,.25,Math.sin(wa)*.6]):np.C,sunC,time:t,};
  Object.assign(mu,{T0:0,SM:1,LVP:sv.m,texel:sv.texel,fSh:X.shadow,fEnv:X.env,fSSS:X.sss,fBump:X.bump});bind(sky,0);bind(smT,1);bind(boneT,5);P.mesh.use({...mu,BT:5});if(tabOnly<0)groups.forEach(g=>{P.mesh.set({skin:g.skin});drawGroup(g,o=>o.tab===ni,{c,tn,np});});
  if(tabOnly<0&&api.blasts&&api.blasts.length){P.frag.use({VP,cP:c.pos,L:SUN,C:np.C,R:np.R,sunC,bounce:np.bounce,bP,bC});for(const b of api.blasts){P.frag.set(wreckU(b));for(const m of scrap){gl.bindVertexArray(m.vao);gl.drawArraysInstanced(gl.TRIANGLES,0,m.n,b.frags/3|0);}}}
  gl.depthMask(false);gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
  let n=0;const F=(p,col,a,sz,ty,sd,life,d)=>{if(n<FXN){fxa.set([p[0],p[1],p[2],col[0],col[1],col[2],a,sz,ty,sd,life,d?d[0]:0,d?d[1]:0,d?d[2]:0],n*14);n++;}};
  if(tabOnly<0){for(const f of api.wires&&api.wires.length?api.fx.concat(api.wires):api.fx)if(f.tab===ni)F(f.p,f.c,f.a,f.s,f.ty||0,f.sd||0,f.l||0,f.d);
   const wv=api.flight&&prev&&!calm?mul(sub(c.pos,prev.pos),1.6):null;for(const d of dust){const z=.12+d[2]*1.5,x=((d[0]+t*.0016*(d[3]-.4))%1+1)%1*2-1,y=((d[1]+t*.0011*(d[3]-.2))%1+1)%1*2-1;const q=z*np.R;F(add(c.pos,add(mul(c.f,q),add(mul(c.r,x*q*tn[0]),mul(c.u,y*q*tn[1])))),cfg.dustCol||[.8,.62,.48],wv?.8:.05+.12*d[3]*d[3],(wv?.0009:.0022)*np.R*(.4+d[3]),wv?3:0,0,0,wv);}
   gl.bindBuffer(gl.ARRAY_BUFFER,fxb.b);gl.bufferSubData(gl.ARRAY_BUFFER,0,fxa.subarray(0,n*14));resolve(gl.DEPTH_BUFFER_BIT);gl.bindFramebuffer(gl.FRAMEBUFFER,ms);gl.disable(gl.DEPTH_TEST);bind(depT,1);gl.activeTexture(gl.TEXTURE4);gl.bindTexture(gl.TEXTURE_2D_ARRAY,fbT);P.fx.use({FB:4,ZB:1,res:[W,H],sunC,side:dot(SUN,c.r)<0?1:-1,fn:fbN,VP,cP:c.pos,C:np.C,R:np.R,tn,hpx:H});gl.bindVertexArray(fxb.v);if(n)gl.drawArraysInstanced(gl.TRIANGLES,0,6,n);
   if(api.blasts&&api.blasts.length){bind(depT,1);P.grit.use({VP,cP:c.pos,C:np.C,R:np.R,L:SUN,sunC,ps:H/c.th/2,ZB:1,res:[W,H]});gl.bindVertexArray(gritV);for(const b of api.blasts){P.grit.set(wreckU(b));for(const [kind,q] of[[2,b.haze],[0,b.grit],[1,b.hot]]){if(kind===1&&b.t>9)continue;P.grit.set({kind});gl.drawArrays(gl.POINTS,0,q);}}}}
  gl.disable(gl.DEPTH_TEST);
  // resolve the world, run it through the lens, then put the cabin in front of it
  if(tabOnly<0){resolve(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.bindFramebuffer(gl.FRAMEBUFFER,ms);gl.disable(gl.BLEND);let shk=[0,0,0,0];if(api.shock&&X.refract){const v=sub(api.shock.p,c.pos),z=dot(v,c.f);if(z>.05)shk=[dot(v,c.r)/z/tn[0]*.5+.5,dot(v,c.u)/z/tn[1]*.5+.5,api.shock.r/z/tn[1]*.5,api.shock.a*Math.min(1,api.shock.r/z/tn[1])*.45];}const pc=prev||c,fly=!!api.flight&&api.flight.t<.72&&X.mblur&&!calm;api.cam=c;bind(hdr,0);bind(depT,1);
   P.lens.use({...ray,T0:0,T1:1,T2:2,pR:pc.r,pU:pc.u,pF:pc.f,pP:pc.pos,ptn:[pc.th*asp,pc.th],C:np.C,R:np.R,L:SUN,sunC,bounce:np.bounce,res:[W,H],foc:cfg.foc||4.6,focus:Math.hypot(...sub(np.C,c.pos)),fAO:X.ao,fDof:X.dof&&!api.flight?(api.nodof?0:1):0,fMb:fly?Math.min(3,Math.max(1,.04/(api.dt||.016))):0,fVol:X.volume*(cfg.volume??1),shk,time:t});tri();gl.enable(gl.BLEND);prev=c;}
 
  // ---- post
  gl.disable(gl.BLEND);resolve(gl.COLOR_BUFFER_BIT);
  let src=hdr,sw=W,sh=H;bl.forEach((b,i)=>{gl.bindFramebuffer(gl.FRAMEBUFFER,b.f);gl.viewport(0,0,b.w,b.h);bind(src);P.down.use({T0:0,px:[1/sw,1/sh],first:i?0:1});tri();src=b.t;sw=b.w;sh=b.h;});
  gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE);for(let i=bl.length-1;i>0;i--){const b=bl[i-1];gl.bindFramebuffer(gl.FRAMEBUFFER,b.f);gl.viewport(0,0,b.w,b.h);bind(bl[i].t);P.up.use({T0:0,px:[1/bl[i].w,1/bl[i].h],gain:.85});tri();}
  gl.disable(gl.BLEND);{let s=bl[1].t;[[.003,6],[.009,0],[.009,0],[.003,0]].forEach(([dx,cut],i)=>{const b=st[i&1];gl.bindFramebuffer(gl.FRAMEBUFFER,b.f);gl.viewport(0,0,b.w,b.h);bind(s);P.streak.use({T0:0,dx,cut});tri();s=b.t;});bind(s,2);}
  if(bl.length>4){gl.enable(gl.BLEND);gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);gl.bindFramebuffer(gl.FRAMEBUFFER,lumF);gl.viewport(0,0,1,1);bind(hdr);P.lum.use({T0:0,hold:0,rate:1-Math.exp(-(api.dt||.016)*1.6)});tri();gl.disable(gl.BLEND);lumI^=1;gl.bindFramebuffer(gl.FRAMEBUFFER,lumN[lumI].f);bind(lumN[lumI^1].t,1);bind(hdr,0);P.lum.use({T0:0,T1:1,rate:1,hold:Math.exp(-(api.dt||.016)*.9)});tri();}bind(bl[0].t,1);bind(lumN[lumI].t,4);
  bind(lumT,3);gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.viewport(0,0,canvas.width,canvas.height);bind(hdr,0);bind(bl[0].t,1);
  const g=cfg.grade||{};const kp=api.flight&&!calm&&api.flight.t>.10&&api.flight.t<.9?1-Math.exp(-(api.dt||.016)/.11):1;if(kp<1){gl.enable(gl.BLEND);gl.blendFuncSeparate(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA,gl.ZERO,gl.ONE);}P.post.use({keep:kp,T4:4,surge:api.surge??1,T3:3,adapt:X.adapt,T0:0,T1:1,T2:2,vd:api.void||[0,0,0,0],split:g.split??.6,flare:(g.flare??.5)*X.flare,con:g.con??.35,time:t,expo:(g.expo||1)*api.expo*(api.dark??1)*(api.jx??1),bloom:(g.bloom??.11)*X.bloom,ca:g.ca??.010,vig:g.vig??.85,grain:g.grain??.055,sat:g.sat??.92,lift:g.lift||[0,.2,.4],gain:g.gain||[1,1,1],fade:api.fade,asp});tri();gl.disable(gl.BLEND);}
 let scale=+Q.get('res')||(soft?.5:1);const auto=!Q.get('res');
 const fit=()=>{const r=canvas.getBoundingClientRect(),d=Math.min(devicePixelRatio||1,1.5);const w=Math.max(320,Math.min(1920,r.width*d)),h=w*9/16;canvas.width=w;canvas.height=h;};
 // the tab changes on the press; a press mid-jump bends the flight from wherever we are, without a new wind-up
 let lastGo=-9,jumps=0;const pick=q=>{jumps++;if(q)return 'std';if(Q.get('jump'))return Q.get('jump');if(jumps%6===3)return 'wrong';const r=Math.random();return r<.22?'snap':r<.48?'sling':'std';};
 // never more than one full-brightness flash a second, whoever asks
 let lit=-9;api.mayFlash=()=>api.time-lit>1.3?(lit=api.time,true):false;
 api.eyeAt=()=>{const c=api.cam||camNow(),p=PLANETS[0],a=spins[0]+Math.sin(api.time*.031)*.035*(calm?0:1),q=[.940,.342,0],w=add(p.C,mul([Math.cos(a)*q[0],q[1],Math.sin(a)*q[0]],p.R)),v=sub(w,c.pos),z=dot(v,c.f);return [640+640*dot(v,c.r)/z/(c.th*16/9),360-360*dot(v,c.u)/z/c.th];};
 api.go=i=>{i=(i+5)%5;if(i===api.tab)return false;const from=camNow(),mid=!!api.flight,q=mid||api.time-lastGo<2.2;lastGo=api.time;api.tab=i;api.flight={from,t:mid?.13:0,v:pick(q),late:!q&&Math.random()<.07,quick:mid,rate:q?1.9:1,side:Math.random()<.5?-1:1,odd:Math.random()};api.idle=0;return true;};
 const jump=dt=>{const F=api.flight;api.void=null;api.wrong=false;api.jx=1+(api.jx>1.001?(api.jx-1)*Math.exp(-dt*7):0);if(!F)return;const v=F.v,land=v==='snap'?.42:.65,was=F.t;
  // in the wrong door the tunnel stalls and something turns to look
  F.t+=dt/(calm?.35:(v==='snap'?.62:cfg.flight||1.1))*F.rate*(F.late&&F.t>.7?.2:1)*(v==='wrong'&&F.t>.36&&F.t<.42?.055:1);
  api.hide=F.late&&F.t<.985;if(!calm){if(F.t<land){api.jx=v==='snap'?1-.25*sat(F.t/.4):F.t<.13?1-.1*F.t/.13:.9;if(v==='wrong'&&F.t>.34){const a=sat((F.t-.34)/.035),b=1-sat((F.t-.42)/.08);api.void=[.5,.5,.10+.42*ease(a)+1.1*(1-b),Math.min(a*2,1)*b];api.jx=.6;}
    else if(v!=='snap'&&F.odd<.4&&F.t>.30&&F.t<.52){const x=(F.t-.30)/.22;api.void=[.5+F.side*(.52-.22*Math.sin(x*3.1)),.56,.34,Math.sin(x*3.14)];}
    if(F.odd>.55&&F.t>.56)api.wrong=true;}
   if(was<land&&F.t>=land){api.kick=1.4;api.jx=api.mayFlash()?1.22:1.05;api.onLand&&api.onLand();cfg.arrive&&cfg.arrive(api);}}
  else if(was<1&&F.t>=1)cfg.arrive&&cfg.arrive(api);
  if(F.t>=1){api.flight=null;api.hide=false;}};
 api.step=(dt)=>{api.dt=dt;api.time+=dt;api.idle+=dt;api.kick*=Math.exp(-dt*3.6);jump(dt);if(api.hitS){api.hitS.t+=dt;if(api.hitS.t>9)api.hitS=null;}api.cam=api.cam||camNow();if(cfg.tick)cfg.tick(api,dt);rigStep(dt);size(canvas.width*scale,canvas.height*scale);render();};
 api.start=async progress=>{suit=await Rig.load();await loadShips();debris();if(cfg.build)cfg.build(api);await bake(progress);if(cfg.ready)await cfg.ready(api);fit();addEventListener('resize',fit);
  if(Q.has('manual')){api.step(0);window.__ready=1;window.__api=api;return;}
  let last=performance.now(),acc=0,n=0;const loop=now=>{const dt=Math.min((now-last)/1000,.1);last=now;acc+=dt;n++;if(acc>1.2){api.fps=n/acc;if(auto){if(api.fps<27&&scale>.4)scale=Math.max(.4,scale*.82);else if(api.fps>57&&scale<1.4&&!soft)scale=Math.min(1.4,scale*1.08);}acc=0;n=0;}api.step(dt);requestAnimationFrame(loop);};
  window.__ready=1;window.__api=api;requestAnimationFrame(loop);};
 return api;}
return {create,PLANETS,rng,rigHit:Rig.hit,norm,add,mul,sub,sat,ease,mix,calm,Q};
})();
