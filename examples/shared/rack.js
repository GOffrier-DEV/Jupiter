// The dashboard proper. Slim blade edges hold five worlds in a fixed order; the open one holds a list that
// scales from five entries to a few hundred, with the focused row pinned once the list is long.
UI.rack = () => {
const {DATA,$,snd}=UI,V=Jupiter,NS='http://www.w3.org/2000/svg',calm=V.calm;
const HUE=['#8DC669','#E8974E','#8BA9C9','#D3A860','#A992CB'],PALE=['#DCEBD2','#F6DFCB','#DAE4EE','#F0E3CB','#E5DDF0'],GREY='#CDD3CA';
const E=(t,a={},p,txt)=>{const e=document.createElementNS(NS,t);for(const k in a)e.setAttribute(k,a[k]);if(txt!=null)e.textContent=txt;p&&p.append(e);return e;};
// ---- a sample library, so the list is tested at a real size
const LIB=(()=>{const A='Ashen Black Broken Burning Cinder Cold Crimson Dead Drowned Final Hollow Iron Last Ninth Pale Red Salt Silent Third Vesper'.split(' '),B='Armada,Communion,Descent,Engine,Harbour,Legion,Meridian,Orbit,Protocol,Vigil'.split(','),r=V.rng(17),out=[];for(const a of A)for(const b of B)out.push({t:a+' '+b,s:(2+r()*5.9).toFixed(1)+' GB',p:'Never played',w:0});
 [['Ashfall Protocol','6.8 GB','Played yesterday'],['Hollow Orbit','7.1 GB','Played 3 days ago'],['Last Light Brigade','5.4 GB','Played last week'],['The Ninth Silence','6.2 GB','Played in November'],['Iron Communion','7.6 GB','Played in October']].forEach((g,i)=>{const e=out.find(o=>o.t===g[0]);const n={t:g[0],s:g[1],p:g[2],w:9-i};e?Object.assign(e,n):out.push(n);});
 const key=t=>t.replace(/^The /,'');return out.sort((a,b)=>key(a.t)<key(b.t)?-1:1).map(o=>({...o,l:key(o.t)[0]}));})();
const RECENT=LIB.filter(g=>g.w).sort((a,b)=>b.w-a.w);
let api,horror,mode='home',stack=[],focus=[0,0,0,0,0],libF=0,sortRecent=false,game=null,holdT=0,opening=false,tab=-1,pool=[],rims=[],el={},lastIn=-9,sub=null;
const toggle=(t,get,set,opts)=>({t,get s(){return get();},go:()=>set(opts?opts[(opts.indexOf(get())+1)%opts.length]:null)});
const list=()=>{
 if(mode==='lib')return sortRecent?[...RECENT,...LIB.filter(g=>!g.w)]:LIB;
 if(mode==='detail')return [{t:'Play',s:game.p,go:()=>open(game)},{t:'Achievements',s:game.w?'12 of 50':'0 of 50'},{t:'Saved games',s:game.w?'3 saves':'None'},{t:'Title update',s:'Up to date'},{t:'Size',s:game.s}];
 if(mode==='set')return [toggle('Sound',()=>snd.on?'On':'Off',()=>snd.toggle()),toggle('Horror',()=>horror.level,v=>horror.set(v),['Full','Dread','Off']),toggle('Camera shake',()=>['Off','Low','High'][[0,1,4].indexOf(api.shakeAmt)]||'Low',v=>{api.shakeAmt={Off:0,Low:1,High:4}[v];try{localStorage.jupiterShake=api.shakeAmt;}catch{}if(v!=='Off')api.kick=1;},['Off','Low','High']),toggle('Reduce motion',()=>calm?'On':'Off',()=>{try{localStorage.jupiterMotion=calm?'full':'reduce';}catch{}location.reload();}),{t:'Visual effects',s:'For testing',go:()=>push('fx')}];
 if(mode==='fx')return Object.entries(UI.FX).map(([k,n])=>toggle(n,()=>api.fx_[k]?'On':'Off',()=>{api.fx_[k]=+!api.fx_[k];}));
 const T=api.tab;if(T===0)return [...RECENT.map(g=>({...g,s:g.p,game:g})),{t:'All games',s:LIB.length+' installed',go:()=>push('lib')}];
 return DATA[T].items.map(([t,s])=>t==='Dashboard settings'?{t,s:'Sound, horror, shake',go:()=>push('set')}:t==='Turn off'?{t,s:'Hold A',hold:true}:{t,s});};
const title=()=>mode==='lib'?'All games':mode==='detail'?game.t:mode==='set'?'Settings':mode==='fx'?'Visual effects':DATA[api.tab].tab;
const cur=()=>mode==='home'?focus[api.tab]:mode==='lib'?libF:sub;const setCur=v=>{mode==='home'?focus[api.tab]=v:mode==='lib'?libF=v:sub=v;};
const push=(m,g)=>{stack.push({mode,sub,game});mode=m;sub=0;if(g)game=g;draw(true);snd.move();};const back=()=>{if(!stack.length)return false;const s=stack.pop();mode=s.mode;sub=s.sub;game=s.game;draw(true);snd.move();return true;};
const fit=(e,s,w)=>{e.textContent=s;if(e.getComputedTextLength&&e.getComputedTextLength()>w){let n=s.length;while(n>4&&e.getComputedTextLength()>w)e.textContent=s.slice(0,--n).trimEnd()+'…';}};
// ---- drawing
const Y0=176,ROW=46,BIG=70,PIN=322;
const draw=fresh=>{const L=list(),n=L.length,f=Math.min(cur(),n-1),T=api.tab,pin=n>7,g=el.rows;setCur(f);const top=i=>pin?PIN+(i<f?(i-f)*ROW:i===f?0:BIG+(i-f-1)*ROW):Y0+i*ROW+(i>f?BIG-ROW:0);
 if(fresh){g.classList.remove('in');void g.getBoundingClientRect();g.classList.add('in');fit(el.title,title(),350);}
 const a=pin?f-4:0,b=pin?f+6:n-1,used=new Set();
 for(let i=a;i<=b;i++){const s=pool[((i%12)+12)%12],on=i>=0&&i<n,it=L[i];used.add(s);if(!on){s.g.style.opacity=0;s.i=-1;s.g.removeAttribute('data-row');continue;}const jump=fresh||s.i!==i;if(jump)s.g.style.transition='none';s.i=i;const far=pin?Math.abs(i-f):0,y=top(i);s.g.style.transform=`translate(212px,${y}px)`;s.g.style.opacity=pin&&(y<150||y>520)?0:far>4?.35:1;s.g.setAttribute('data-row',i);s.g.setAttribute('aria-label',it.t+', '+it.s);fit(s.t,it.t,i===f?330:300);s.t.classList.toggle('f',i===f);if(jump){void s.g.getBoundingClientRect();s.g.style.transition='';}}
 for(const s of pool)if(!used.has(s)){s.g.style.opacity=0;s.i=-1;s.g.removeAttribute('data-row');}
 const it=L[f],y=top(f);el.focus.style.transition=fresh?'none':'';el.focus.style.transform=`translate(212px,${y}px)`;el.bar.setAttribute('fill',`url(#rkF${T})`);el.wire.setAttribute('stroke',HUE[T]);fit(el.ft,it.t,336);el.fs.textContent=it.s;el.fill.style.transform='scaleX(0)';
 el.letter.textContent=mode==='lib'&&!sortRecent?it.l:'';
 el.hints.forEach(([g,t],k)=>{const s=[opening?'':it.hold?'Hold to turn off':it.game||mode==='lib'?'Play':'Open',mode==='home'?'':'Back',it.game||mode==='lib'?'Details':'',mode==='lib'?(sortRecent?'Sort A to Z':'Sort by recent'):''][k];g.style.display=s?'':'none';t.textContent=s;});
 let x=228;el.hints.forEach(([g,t])=>{if(g.style.display==='none')return;g.setAttribute('transform',`translate(${x} 612)`);x+=26+t.getComputedTextLength()+22;});};
const rack=()=>{const T=api.tab;if(T===tab)return;tab=T;rims.forEach((r,k)=>{const on=k===T,x=on?180:k<T?180-28*(T-k):1224-28*(4-k),fl=k>T?-1:1;r.sl.style.transform=`translate(${x}px,96px) scaleX(${fl})`;r.lb.style.transform=`translate(${x+(on||fl>0?0:-8)}px,96px)`;r.sl.classList.toggle('open',on);r.lb.classList.toggle('open',on);on?r.sl.setAttribute('aria-current','page'):r.sl.removeAttribute('aria-current');});};
const go=i=>{if(opening)return;if(api.go(i)){snd.tab();mode='home';stack=[];rack();draw(true);}};
// ---- launching: Jupiter's storm becomes an eye, finds you, and lets you in
const open=g=>{if(opening)return;opening=true;snd.pick();const t0=performance.now();document.body.classList.add('dive');let dead=false;api.closeEye=()=>{dead=true;};const far=api.tab!==0;
 const f=now=>{const e=(now-t0)/1000;if(dead&&e<.4)return shut(.2);api.opening=true;api.slow=calm?1:Math.max(.08,1-e*8);const iris=V.sat((e-.10)/.30),dil=V.sat((e-.62)/.42),k=dil*dil*(3-2*dil);if(!far){api.openEye=[V.ease(iris),k];}
  api.dive=calm?0:.55*k;const c=api.eyeAt?api.eyeAt():[640,360],rad=far||calm?0:Math.pow(V.sat((k-.55)/.45),1.7)*1000;el.hole.setAttribute('cx',c[0]);el.hole.setAttribute('cy',c[1]);el.hole.setAttribute('r',rad);api.fade=far||calm?1-V.sat((e-.25)/.45):1-V.sat((e-1.0)/.12);
  if(e<1.15)requestAnimationFrame(f);else{el.black.style.opacity=1;el.msg.textContent=`${g.t} would start here`;el.msg2.textContent='Press any button to come back';el.over.classList.add('on');opening='in';}};requestAnimationFrame(f);};
const shut=(d=.6)=>{const t0=performance.now(),k0=api.openEye?[...api.openEye]:[0,0],r0=+el.hole.getAttribute('r')||0;el.over.classList.remove('on');el.black.style.opacity=0;opening=true;const f=now=>{const e=(now-t0)/1000,q=V.ease(V.sat(e/d)),z=V.sat((e-d-.25)/.7);api.fade=1;api.dive=.55*(1-q);el.hole.setAttribute('r',r0*(1-q));if(api.openEye)api.openEye=[k0[0]*(1-z),k0[1]*(1-q)];if(e<d+.95)requestAnimationFrame(f);else{api.openEye=null;api.opening=false;api.slow=1;api.dive=0;opening=false;document.body.classList.remove('dive');draw(false);}};requestAnimationFrame(f);};
const activate=()=>{const L=list(),it=L[cur()];if(it.hold){holdT=performance.now();const f=now=>{if(!UI.held.a){el.fill.style.transform='scaleX(0)';return;}const k=Math.min((now-holdT)/800,1);el.fill.style.transform=`scaleX(${k})`;k<1?requestAnimationFrame(f):open({t:'Power off'});};requestAnimationFrame(f);return;}
 if(it.go){it.go();if(it.go&&!['lib','fx','set'].includes(mode)||mode==='set'||mode==='fx')draw(false);return;}open(it.game||it);};
const move=d=>{const n=list().length,f=cur();setCur((f+d+n)%n);snd.move();draw(false);};
const letter=d=>{if(mode!=='lib')return;if(sortRecent){return move(d*8);}const L=list();let i=libF;const c=L[i].l;if(d>0){while(i<L.length&&L[i].l===c)i++;if(i>=L.length)i=0;}else{while(i>0&&L[i-1].l===c)i--;if(i===libF||L[i].l===c&&i===0)i=i===0?L.length-1:i-1;else i=i;if(L[i].l!==c)while(i>0&&L[i-1].l===L[i].l)i--;}libF=i;snd.move();draw(true);};
return {axis:'y',rack:true,idle:20000,toast(){},
 act(a){if(opening==='in'){shut();return;}if(opening){if(a==='b'&&api.closeEye)api.closeEye();return;}lastIn=performance.now();
  if(a==='prev')go(api.tab-1);else if(a==='next')go(api.tab+1);else if(a==='up')move(-1);else if(a==='down')move(1);
  else if(a==='pgup')mode==='lib'?letter(-1):go(api.tab-1);else if(a==='pgdn')mode==='lib'?letter(1):go(api.tab+1);
  else if(a==='right'){const it=list()[cur()];if(mode==='home'&&api.tab===0)push('lib');else if(it.go&&!it.game&&mode==='home')activate();}else if(a==='left'||a==='b')back();
  else if(a==='a')activate();else if(a==='x'){const it=list()[cur()],g=mode==='lib'?it:it.game;if(g)push('detail',g);}
  else if(a==='y'){if(mode==='lib'){const g=list()[libF];sortRecent=!sortRecent;libF=list().indexOf(g);draw(true);snd.move();}}
  else if(a==='mute'){snd.toggle();draw(false);}else if(a==='h')UI.scare&&UI.scare(api);},
 click(t){const r=t.closest('[data-row]'),b=t.closest('[data-tab]');if(opening==='in')return this.act('a');if(b)return go(+b.dataset.tab);if(r){const i=+r.dataset.row;if(i===cur())activate();else{setCur(i);snd.move();draw(false);}}},
 init(a){api=a;horror=UI.horror||{level:'Full',set(){}};const s=E('svg',{viewBox:'0 0 1280 720',id:'rack'});$('#ui').append(s);const d=E('defs',{},s);
  const grad=(id,c,o,k)=>{const g=E('linearGradient',{id,x1:0,x2:1,y1:0,y2:0},d);E('stop',{offset:0,'stop-color':c,'stop-opacity':o},g);E('stop',{offset:k,'stop-color':c,'stop-opacity':o},g);E('stop',{offset:1,'stop-color':c,'stop-opacity':0},g);};grad('rkI','#050806',.70,.55);PALE.forEach((c,i)=>grad('rkF'+i,c,.96,.88));
  const LINE='M0,0 Q5,42 7,84 L15,92 Q19,231 15,362 L7,370 Q5,449 0,528';
  el.edges=E('g',{},s);DATA.forEach((t,k)=>{const sl=E('g',{class:'rk-s','data-tab':k,role:'button','aria-label':t.tab},el.edges),park=E('g',{class:'rk-p'},sl),op=E('g',{class:'rk-o'},sl);
   E('path',{d:'M-14,60 H34 V400 H-14Z',fill:'transparent'},park);E('path',{d:'M-9,92 L15,92 Q19,231 15,362 L-9,362 Z',fill:'#050806','fill-opacity':.62},park);E('path',{d:LINE,fill:'none',stroke:GREY,'stroke-width':1.5,opacity:.45},park);
   E('path',{d:'M0,0 Q5,42 7,84 L15,92 V150 M15,470 V500 L7,508 Q5,516 0,528',fill:'none',stroke:HUE[k],'stroke-width':2},op);E('path',{d:'M7,84 L15,92 V110 M15,486 V500 L7,508',fill:'none',stroke:HUE[k],'stroke-width':3.4},op);
   const lb=E('g',{class:'rk-t'},el.edges);E('text',{transform:'translate(4 227) rotate(-90)','text-anchor':'middle',dy:6,class:'rk-v'},lb,t.tab);rims.push({sl,lb});});
  el.raft=E('g',{class:'rk-raft'},s);E('rect',{x:204,y:112,width:400,height:44,fill:'url(#rkI)'},el.raft);el.title=E('text',{x:228,y:143,class:'rk-h'},el.raft,'');el.letter=E('text',{x:612,y:PIN+48,class:'rk-L'},el.raft,'');
  el.rows=E('g',{class:'rk-in'},el.raft);for(let i=0;i<12;i++){const g=E('g',{class:'rk-row',role:'button'},el.rows);E('path',{d:'M0,0 H380 V42 H12 L0,30 Z',fill:'url(#rkI)'},g);pool.push({g,i:-1,t:E('text',{x:18,y:29,class:'rk-n'},g,'')});}
  el.focus=E('g',{class:'rk-focus'},el.raft);el.bar=E('path',{d:'M0,0 H380 V66 H12 L0,54 Z'},el.focus);const cp=E('clipPath',{id:'rkC'},d);E('path',{d:'M0,0 H380 V66 H12 L0,54 Z'},cp);const fg=E('g',{'clip-path':'url(#rkC)'},el.focus);el.fill=E('rect',{width:380,height:66,fill:'#B3131B',class:'rk-fill'},fg);el.wire=E('path',{d:'M-17,6 V26 L-9,34 H0',fill:'none','stroke-width':2},el.focus);el.ft=E('text',{x:18,y:31,class:'rk-f'},el.focus,'');el.fs=E('text',{x:18,y:54,class:'rk-fs'},el.focus,'');
  const lg=E('g',{},el.raft);E('rect',{x:204,y:594,width:470,height:36,fill:'url(#rkI)'},lg);el.hints=[['A','#9fd36a'],['B','#ef6a5a'],['X','#7fb0f0'],['Y','#eec04e']].map(([k,c])=>{const g=E('g',{},lg);E('circle',{r:13,fill:'none',stroke:c,'stroke-width':1.8},g);E('text',{'text-anchor':'middle',y:6.4,class:'rk-g',fill:c},g,k);return [g,E('text',{x:21,y:6.4,class:'rk-m'},g,'')];});
  for(const [x,t] of[[180,'LB'],[1224,'RB']]){E('rect',{x:x-20,y:52,width:40,height:26,rx:4,fill:'#050806','fill-opacity':.7},el.raft);E('text',{x,y:71,'text-anchor':'middle',class:'rk-m'},el.raft,t);}
  el.quiet=E('g',{class:'rk-q'},s);E('rect',{x:204,y:560,width:400,height:52,fill:'url(#rkI)'},el.quiet);el.q=E('text',{x:228,y:594,class:'rk-f',style:'fill:#ECEFE8'},el.quiet,'');
  el.over=document.createElement('div');el.over.id='gate';el.over.innerHTML='<svg viewBox="0 0 1280 720"><circle r="0" fill="#000"/><rect width="1280" height="720" fill="#000" style="opacity:0"/><text x="640" y="352" text-anchor="middle"></text><text x="640" y="388" text-anchor="middle"></text></svg>';$('#stage').append(el.over);[el.hole]=el.over.querySelectorAll('circle');[el.black]=el.over.querySelectorAll('rect');[el.msg,el.msg2]=el.over.querySelectorAll('text');
  // the whole menu floats as one object, and holds still while you use it
  let amp=0,frs=0;const fr=()=>{const t=performance.now()/1000,still=calm||performance.now()-lastIn<3000;amp+=((still?0:1)-amp)*.03;el.x=2*amp*Math.sin(t*.5);el.y=2*amp*Math.sin(t*.71);const m=`translate(${el.x} ${el.y})`;el.raft.setAttribute('transform',m);el.edges.setAttribute('transform',m);if(!V.Q.has('manual')||++frs<30)requestAnimationFrame(fr);};fr();},
 quiet(){el.q.textContent=list()[cur()].t;},render(){rack();draw(true);}};
};
