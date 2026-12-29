// Runs the prototype's own camera code, lifted from examples/, against the console port's output on stdin.
const fs = require('fs'), path = require('path'), ex = path.join(__dirname, '../../examples');
const eng = fs.readFileSync(path.join(ex, 'shared/engine.js'), 'utf8'), html = fs.readFileSync(path.join(ex, 'warfront.html'), 'utf8');
const cut = (s, a, b) => { const i = s.indexOf(a), j = s.indexOf(b, i); if (i < 0 || j < 0) throw new Error('prototype changed: ' + a); return s.slice(i, j); };
const V = `const sub=(a,b)=>a.map((v,i)=>v-b[i]),add=(a,b)=>a.map((v,i)=>v+b[i]),mul=(a,s)=>a.map(v=>v*s),dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2],cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]],norm=a=>{const l=Math.hypot(...a)||1;return a.map(v=>v/l);};`;
const make = new Function(V + cut(eng, 'const mix=(a,b,t)', '// order matches') + cut(eng, 'const PLANETS=[', 'function create') + 'const calm=false,cfg={shake:' + html.match(/shake:([\d.]+)/)[1] + ',' + html.match(/shots:\[[^\]]*\]/)[0] + '},api={kick:0,shakeAmt:1,dive:0,lunge:0,flight:null,time:20,tab:0};' + cut(eng, ' function shotCam', ' const cams=') + cut(eng, ' const J={P:', ' // wreckage buffers') + cut(eng, ' const camNow=', ' const persp=') + 'return {api,camNow};');
const { api, camNow } = make(), KIND = ['std', 'snap', 'sling', 'wrong'];
let n = 0, worst = 0, where = '', fail = 0;
for (const line of fs.readFileSync(0, 'utf8').trim().split(/\r?\n/)) {
  const [tag, ...v] = line.split(' '), id = tag.split(','), got = v.map(Number);
  if (tag === 'winding') { console.log('sphere triangles facing the wrong way:', got[0]); fail += got[0]; continue; }
  Object.assign(api, { kick: 0, flight: null, time: 20 });
  if (id[0] === 'rest') { api.tab = +id[1]; api.time = 20 + id[2] * 7.3; api.kick = id[2] * .4; }
  else { const [, k, i, q, s] = id.map(Number); api.tab = i; const from = camNow(); api.tab = (i + 1 + k % 4) % 5; api.flight = { from, t: (s + .5) / 25, v: KIND[k], quick: !!q, side: i & 1 ? 1 : -1 }; }
  const c = camNow(), want = [...c.pos, ...c.f, ...c.u, c.th];
  want.forEach((w, i) => { const e = Math.abs(w - got[i]); if (e > worst) { worst = e; where = tag; } if (!(e < 2e-4)) fail++; }); n++;
}
console.log(n + ' camera poses compared, largest difference ' + worst.toExponential(2) + ' (' + where + ')'); console.log(fail ? 'FAIL ' + fail : 'PASS'); process.exit(fail ? 1 : 0);
