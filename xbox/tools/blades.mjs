// Bakes the "Blades" look from the user's OWN copy of an old system version: media/blades.bin (shapes, gradients, movements, small pictures, sounds) and media/blades_font.bin.
// None of that belongs to Jupiter: both files stay on the machine they were made on (.gitignore, release.ps1). Without them Jupiter runs as before and does not offer the look.
// guide/convert/convert.mjs does all of this in one go, this script included. Usage: node tools/blades.mjs <folder with xui\dash and files\, unpacked from system version 6770> [font file] [--out <folder>]      the font is that version's xenonclatin.xtt, in files\fonts
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url'; import { bake } from './hud.mjs';
const oi = process.argv.indexOf('--out'), outDir = oi > 0 ? path.resolve(process.argv.splice(oi, 2)[1]) : null, here = path.dirname(fileURLToPath(import.meta.url)), MEDIA = outDir || path.join(here, '../media'), root = process.argv[2], ttf = process.argv[3] || path.join(root || '', 'files/fonts/xenonclatin.xtt');
if (!root) { console.log('Usage: node tools/blades.mjs <folder> [font.ttf]'); process.exit(1); }

// ---- the interface files, already turned into XML: a tree of objects with their properties and timelines
function xml(s) {
  const re = /<(\/?)([\w.]+)([^>]*?)(\/?)>|([^<]+)/g, top = { t: '#', k: [], x: '' }, st = [top]; let m;
  while ((m = re.exec(s))) { if (m[5] !== undefined) { st.at(-1).x += m[5]; continue; } if (m[1]) { st.pop(); continue; } const n = { t: m[2], k: [], x: '' }; st.at(-1).k.push(n); if (!m[4]) st.push(n); } return top;
}
const get = (n, t) => n.k.find(c => c.t === t), nums = (s, d) => s === undefined ? d.slice() : s.split(',').map(Number), props = n => { const o = {}, p = n.t === 'Properties' ? n : get(n, 'Properties'); if (p) for (const c of p.k) o[c.t] = c; return o; };
const colour = s => { const c = parseInt(s, 16) >>> 0; return [(c >>> 16 & 255) / 255, (c >>> 8 & 255) / 255, (c & 255) / 255, (c >>> 24) / 255]; };
function object(n) {
  const p = props(n), x = k => p[k] && p[k].x.trim();
  const e = { cls: n.t, id: x('Id') || '', w: +(x('Width') ?? 60), h: +(x('Height') ?? 30), pos: nums(x('Position'), [0, 0, 0]), scale: nums(x('Scale'), [1, 1, 1]), rot: nums(x('Rotation'), [0, 0, 0, 1]), op: +(x('Opacity') ?? 1), piv: nums(x('Pivot'), [0, 0, 0]), show: x('Show') !== 'false', blend: +(x('BlendMode') ?? 0), anchor: +(x('Anchor') ?? 0), visual: x('Visual'), kids: [], tl: [], frames: [] };
  if (/^XuiText/.test(n.t) && n.t !== 'XuiTextFigure') e.text = { s: n.t === 'XuiText' ? p.Text?.x.trim() || null : null, data: +(x('DataAssociation') ?? 0), size: +(x('PointSize') ?? 14), color: colour(x('TextColor') ?? '0xff0f0f0f'), shadow: parseInt(x('DropShadowColor') ?? '0x80000000', 16) | 0, style: +(x('TextStyle') ?? 0), gap: +(x('LineSpacingAdjust') ?? 0) };
  if (/^XuiImage/.test(n.t)) e.image = { data: +(x('DataAssociation') ?? 0), file: x('ImagePath') };
  if (p.Fill) {
    const f = props(p.Fill), y = k => f[k] && f[k].x.trim(); e.fill = { type: +(y('FillType') ?? 1), color: colour(y('FillColor') ?? '0xff0f0f80'), t: nums(y('Translation'), [0, 0, 0]), s: nums(y('Scale'), [1, 1, 1]), r: +(y('Rotation') ?? 0), file: y('TextureFileName') };
    if (f.Gradient) { const q = f.Gradient.k[0].k, c = q.filter(z => z.t === 'StopColor').map(z => colour(z.x)), pos = q.filter(z => z.t === 'StopPos').map(z => +z.x); e.fill.stops = c.map((v, i) => ({ c: v, p: pos[i] ?? 0 })); }
  } else if (n.t === 'XuiFigure') e.fill = { type: 1, color: colour('0xff0f0f80'), t: [0, 0, 0], s: [1, 1, 1], r: 0 };
  if (p.Points) { const a = p.Points.x.split(',').map(Number); e.pts = []; for (let i = 0; i < a[0]; i++) e.pts.push(a.slice(1 + 7 * i, 8 + 7 * i)); }
  for (const c of n.k) {
    if (c.t === 'Timelines') { for (const t of c.k) if (t.t === 'NamedFrames') for (const f of t.k) e.frames.push({ name: get(f, 'Name').x.trim(), at: +get(f, 'Time').x, does: get(f, 'Command')?.x.trim() || '', to: get(f, 'CommandParams')?.x.trim() }); else {
      const seen = {}, T = { id: get(t, 'Id').x.trim(), props: t.k.filter(z => z.t === 'TimelineProp').map(z => z.x.trim()).map(q => /Stop(Color|Pos)$/.test(q) ? q + '#' + (seen[q] = (seen[q] ?? -1) + 1) : q) };
      T.keys = t.k.filter(z => z.t === 'KeyFrame').map(k => ({ f: +get(k, 'Time').x, i: +(get(k, 'Interpolation')?.x ?? 0), ein: +(get(k, 'EaseIn')?.x ?? 0), eout: +(get(k, 'EaseOut')?.x ?? 0), es: +(get(k, 'EaseScale')?.x ?? 50), v: k.k.filter(z => z.t === 'Prop').map(z => z.x) })); e.tl.push(T);
    } } else if (c.t !== 'Properties' && get(c, 'Properties')) e.kids.push(object(c));
  } return e;
}
function scene(f, kind) { let r; (function look(n) { for (const c of n.k) if (!r && (c.t === 'XuiCanvas' || c.t === kind) && get(c, 'Properties')) r = c; else if (!r) look(c); })(xml(fs.readFileSync(path.join(root, 'xui', f), 'utf8'))); return object(r); }
const SKINS = ['dash/dashuisk/skin.xui', 'dash/dashskn1/BladeSkin.xui', 'dash/dashskn2/BladeSkin.xui', 'huduiskin/skin/skin.xui'], HUD = 3, skin = SKINS.map(f => Object.fromEntries(scene(f).kids.map(k => [k.id, k]))), main = scene('dash/dashmain/dashmain.xui').kids[0]; main.show = true;


// ---- outlines: curves become short pieces, then triangles by cutting ears
const natural = e => { let x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; const n = e.pts.length; for (let i = 0; i < n; i++) { const a = e.pts[i], b = e.pts[(i + 1) % n]; for (let k = 0; k < 14; k++) { const q = bezier(a, b, k / 14); x0 = Math.min(x0, q[0]); x1 = Math.max(x1, q[0]); y0 = Math.min(y0, q[1]); y1 = Math.max(y1, q[1]); } } return [x1 - x0, y1 - y0]; };
function bezier(a, b, t) { const u = 1 - t; return [0, 1].map(k => u * u * u * a[k] + 3 * u * u * t * a[2 + k] + 3 * u * t * t * a[4 + k] + t * t * t * b[k]); }
function outline(e) {
  const o = [], n = e.pts.length;
  for (let i = 0; i < n; i++) { const a = e.pts[i], b = e.pts[(i + 1) % n], L = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, off = k => Math.abs((a[k] - a[0]) * (b[1] - a[1]) - (a[k + 1] - a[1]) * (b[0] - a[0])) / L, bend = Math.max(off(2), off(4)), steps = bend < .02 ? 1 : Math.max(2, Math.min(32, Math.ceil(Math.sqrt(bend / .12)))); for (let k = 0; k < steps; k++) o.push(bezier(a, b, k / steps)); }
  const p = o.filter((q, i) => { const r = o[(i + o.length - 1) % o.length]; return Math.hypot(q[0] - r[0], q[1] - r[1]) > .01; }); return p;
}
const area = p => p.reduce((s, a, i) => { const b = p[(i + 1) % p.length]; return s + a[0] * b[1] - a[1] * b[0]; }, 0) / 2;
function ears(p) {
  const left = p.map((_, i) => i), t = [], cross = (a, b, c) => (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
  while (left.length > 3) {
    let best = -1, score = -1e9; for (let i = 0; i < left.length; i++) {
      const n = left.length, ia = left[(i + n - 1) % n], ib = left[i], ic = left[(i + 1) % n], a = p[ia], b = p[ib], c = p[ic], s = cross(a, b, c); if (s < -1e-9) continue;
      let free = true; for (const k of left) if (k !== ia && k !== ib && k !== ic) { const q = p[k]; if (cross(a, b, q) > 1e-9 && cross(b, c, q) > 1e-9 && cross(c, a, q) > 1e-9) { free = false; break; } } if (!free) continue;
      const long = Math.max(Math.hypot(a[0] - b[0], a[1] - b[1]), Math.hypot(b[0] - c[0], b[1] - c[1]), Math.hypot(c[0] - a[0], c[1] - a[1])), fat = s / (long * long || 1); if (fat > score) { score = fat; best = i; }
    }
    if (best < 0) return null; const n = left.length; t.push(left[(best + n - 1) % n], left[best], left[(best + 1) % n]); left.splice(best, 1);
  } t.push(...left); return t;
}
const verts = [], index = [], shapes = [], known = new Map; let warned = 0;
function shape(e) {
  const key = (e.hard ? 'hard ' : '') + e.pts.map(q => q.slice(0, 6).join()).join(';'); if (known.has(key)) return known.get(key);
  let p = outline(e); if (p.length < 3 || Math.abs(area(p)) < 1e-3) { known.set(key, -1); return -1; } if (area(p) < 0) p.reverse();
  const t = ears(p); if (!t) { console.log('no triangles for', e.id, p.length); warned++; known.set(key, -1); return -1; }
  const sum = t.reduce((s, _, i) => i % 3 ? s : s + Math.abs(area([p[t[i]], p[t[i + 1]], p[t[i + 2]]])), 0); if (Math.abs(sum / area(p) - 1) > .002) { console.log('triangles do not cover', e.id, sum, area(p)); warned++; }
  const n = p.length, s = { v: verts.length, n: 2 * n, i: index.length, c: 0 }; const near = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]) < .6, slit = p.map((a, i) => { const b = p[(i + 1) % n]; return e.hard && Math.abs(a[0] - b[0]) < .01 || Math.hypot(a[0] - b[0], a[1] - b[1]) > 1.2 && p.some((c, j) => j !== i && near(a, p[(j + 1) % n]) && near(b, c)); });   // a ring is one outline with a cut through it: both sides of the cut lie on each other and get no soft edge
  for (const side of [-.5, .5]) p.forEach((q, i) => { const a = p[(i + n - 1) % n], b = p[(i + 1) % n], sa = slit[(i + n - 1) % n], sb = slit[i]; verts.push([...q, ...(sa ? sb ? q : [2 * q[0] - b[0], 2 * q[1] - b[1]] : a), ...(sb ? sa ? q : [2 * q[0] - a[0], 2 * q[1] - a[1]] : b), side]); });   // inner ring, outer ring
  index.push(...t); for (let i = 0; i < n; i++) { if (slit[i]) continue; const j = (i + 1) % n; index.push(i, j, n + j, i, n + j, n + i); } s.c = index.length - s.i; shapes.push(s); known.set(key, shapes.length - 1); return shapes.length - 1;
}

// ---- gradients: 256 texels each. Two stops at one place mean that the second also rules everything before them, as on the console
const ramps = [], rampOf = new Map; const N = 256;
function ramp(S) {
  const o = Buffer.alloc(N * 4), put = (i, c) => { o[i * 4] = Math.round(c[3] * 255); for (let k = 0; k < 3; k++) o[i * 4 + 1 + k] = Math.round(c[k] * 255); }; let a = 0, b = 1;
  for (let i = 0; i < N; i++) { if (S.length < 2) { put(i, S[0].c); continue; } const u = i / N; let t = 1; if (u > S[b].p) { a = b; if (b + 1 < S.length) b++; } if (a !== b && S[b].p - S[a].p >= 1e-4) t = u >= S[a].p ? (u - S[a].p) / (S[b].p - S[a].p) : 0; put(i, S[a].c.map((v, k) => v + (S[b].c[k] - v) * t)); }
  const key = o.toString('latin1'); if (!rampOf.has(key)) { rampOf.set(key, ramps.length); ramps.push(o); } return rampOf.get(key);
}
ramp([{ c: [1, 1, 1, 1], p: 0 }]);                                                       // row 0: plain white, for shapes of one colour

function png(f) {
  const b = fs.readFileSync(f), w = b.readUInt32BE(16), h = b.readUInt32BE(20), bits = b[24], type = b[25]; let p = 8, pal, tr = Buffer.alloc(0); const z = []; while (p < b.length) { const n = b.readUInt32BE(p), t = b.toString('latin1', p + 4, p + 8), d = b.subarray(p + 8, p + 8 + n); if (t === 'PLTE') pal = d; if (t === 'tRNS') tr = d; if (t === 'IDAT') z.push(d); p += 12 + n; }
  const ch = { 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 }[type], bpp = Math.max(1, ch * bits >> 3), row = Math.ceil(w * ch * bits / 8), r = zlib.inflateSync(Buffer.concat(z)), o = Buffer.alloc(w * h * 4); let q = 0, last = Buffer.alloc(row);
  for (let y = 0; y < h; y++) {
    const f = r[q++], c = Buffer.from(r.subarray(q, q += row)); for (let x = 0; x < row; x++) { const a = x >= bpp ? c[x - bpp] : 0, u = last[x], d = x >= bpp ? last[x - bpp] : 0, m = a + u - d, pa = Math.abs(m - a), pb = Math.abs(m - u), pc = Math.abs(m - d); c[x] = c[x] + (f === 1 ? a : f === 2 ? u : f === 3 ? a + u >> 1 : f === 4 ? pa <= pb && pa <= pc ? a : pb <= pc ? u : d : 0) & 255; } last = c;
    for (let x = 0; x < w; x++) { const i = (y * w + x) * 4; if (type === 3) { const v = c[x * bits >> 3] >> (8 - bits - x * bits % 8) & (1 << bits) - 1; pal.copy(o, i, v * 3, v * 3 + 3); o[i + 3] = tr[v] ?? 255; } else if (type === 6) c.copy(o, i, x * 4, x * 4 + 4); else if (type === 2) { c.copy(o, i, x * 3, x * 3 + 3); o[i + 3] = 255; } else { o[i] = o[i + 1] = o[i + 2] = c[x * ch]; o[i + 3] = ch === 2 ? c[x * 2 + 1] : 255; } }
  } return { w, h, o };
}
const found = {}; (function walk(d) { for (const f of fs.readdirSync(d, { withFileTypes: true })) f.isDirectory() ? walk(path.join(d, f.name)) : found[f.name.toLowerCase()] ??= path.join(d, f.name); })(path.join(root, 'files'));

// ---- the tree. PROP numbers and the structs are the ones in src/blades.h
const PROP = { Show: 0, Opacity: 1, Position: 2, Scale: 3, Rotation: 4, Pivot: 5, Width: 6, Height: 7, Visual: 8, 'Fill.Scale': 9, 'Fill.Rotation': 10, 'Fill.Translation': 11, TextColor: 12, 'Fill.FillColor': 12, ImagePath: 13, 'Fill.TextureFileName': 13 }, STOPC = 16, STOPP = 32;
for (const q of skin[HUD].scr_Notification.kids) { if (q.id === 'round') q.hard = true; if (q.id === 'bgCurve1') for (const c of q.kids) if (c.h > 50) c.hard = true; }   // the bar and its round ends meet: without a hard edge a line shows between them
const TAG = { Indicator1: 31, Indicator2: 32, Indicator3: 33, Indicator4: 34, blade_0_txt: 1, blade_1_txt: 2, blade_2_txt: 3, blade_3_txt: 4, blade_4_txt: 5, Tab1: 11, Tab2: 12, Tab3: 13, Tab4: 14, Tab5: 15, content_panel_blink: 20, Picture_blade1: 41, Picture_blade2: 42, Picture_blade3: 43, Picture_blade4: 44, Picture_blade5: 45 }, DROP = /^(imgLogo|Tab6|blade_5_txt|LiveVisionEffectOverlay|OOBE_background|WingBoot\w+)$|Sounds$/;
const nodes = [], tracks = [], keys = [], stops = [], visualAt = SKINS.map(() => new Map), roots = [];
function visual(name, k) {                                                               // index of a look's own tree, made when first asked for
  const at = visualAt[k]; if (at.has(name)) return at.get(name); const V = skin[k][name] || k !== HUD && skin[0][name]; at.set(name, -1); if (!V) return -1; if (!skin[k][name]) { const i = visual0(name); at.set(name, i); return i; }
  const i = nodes.length; nodes.push(null); at.set(name, i); fill(i, V, k, null, true); return i;
}
const visual0 = name => { const at = visualAt[0]; if (at.has(name)) return at.get(name); const i = nodes.length; nodes.push(null); at.set(name, i); fill(i, skin[0][name], 0, null, true); return i; };
const useful = (e, k) => !!TAG[e.id] || !DROP.test(e.id) && (!!e.pts || !!e.visual || !!e.image || !!e.text && (e.text.s || e.cls === 'XuiTextPresenter') || e.kids.some(c => useful(c, k)));
const box4 = e => e.pts && e.pts.length === 4 && e.pts.every(q => new Set([q[0], q[2], q[4]]).size === 1 && new Set([q[1], q[3], q[5]]).size === 1);
function plain(e) {                                                                     // a picture inside an outline that is no rectangle: its mean colour instead, pictures are only drawn as rectangles
  if (e.fill?.type !== 4 || !e.pts || box4(e)) return; const f = found[e.fill.file.replace(/^.*[\/\\]/, '').toLowerCase()]; if (!f) return; const g = png(f), s = [0, 0, 0, 0]; for (let i = 0; i < g.o.length; i++) s[i & 3] += g.o[i]; const n = g.o.length / 4; if (s[3] / n < 254) return; e.fill = { ...e.fill, type: 1, color: s.map(v => v / n / 255) }; console.log('mean colour for', e.id || '-', e.fill.file, e.fill.color.map(v => v.toFixed(2)).join());
}
function fill(at, e, k, over, isVisual) {
  plain(e);
  const n = { w: e.w, h: e.h, op: e.op, pos: e.pos, scale: e.scale, rot: e.rot, piv: e.piv, blend: e.blend, anchor: e.anchor, show: e.show ? 1 : 0, visual: -1, shape: -1, fill: 0, color: [1, 1, 1, 1], ft: [0, 0], fs: [1, 1], fr: 0, nat: [1, 1], ramp: 0, stop: 0, stops: 0, tag: TAG[e.id] || 0, track: tracks.length, tracks: 0, kid: 0, kids: 0, end: 0, own: isVisual ? 1 : 0, kind: 0, data: 0, text: -1, icon: -1, style: 0, shadow: 0, size: 0, gap: 0 }; nodes[at] = n;
  if (e.text) { const q = e.text; n.kind = 1; n.data = q.data; n.text = q.s ? string(q.s) : -1; n.color = q.color; n.shadow = q.shadow; n.style = q.style; n.size = q.size; n.gap = q.gap; }
  if (e.image) { n.kind = 2; n.data = e.image.data; if (e.image.file) n.icon = icon(e.image.file); } if (e.fill?.type === 4) { n.kind = 2; n.icon = icon(e.fill.file); n.data = 99; }
  if (isVisual && /Label/.test(e.id)) n.pos = [0, 0, 0];
  if (e.pts && e.fill.type && e.fill.type !== 4) { n.shape = shape(e); n.fill = e.fill.type; n.ft = e.fill.t; n.fs = e.fill.s; n.fr = e.fill.r; n.nat = natural(e).map(v => v || 1); if (e.fill.type === 1) n.color = e.fill.color; else n.ramp = ramp(e.fill.stops); }
  if (over) {                                                                            // what the parent's timelines do with this object; the last one wins
    const last = new Map; for (const T of over) T.props.forEach((p, i) => last.set(p, [T, i]));
    for (const [p, [T, i]] of last) {
      const s = p.match(/Stop(Color|Pos)#(\d+)$/), id = s ? (s[1] === 'Color' ? STOPC : STOPP) + +s[2] : PROP[p]; if (id === undefined) continue; if (s && +s[2] > 15) throw Error('stops');
      if (s && !n.stops && e.fill?.stops) { n.stop = stops.length; n.stops = e.fill.stops.length; stops.push(...e.fill.stops); }
      let list = T.keys.map(q => ({ f: q.f, i: q.i === 1 || id === 0 || id === 8 || id === 13 ? 1 : q.i, ein: q.ein, eout: q.eout, es: q.es, v: id === 0 ? [q.v[i].trim() === 'true' ? 1 : 0] : id === 8 ? [visual(q.v[i].trim(), k)] : id === 13 ? [icon(q.v[i].trim())] : id === 12 || id >= STOPC && id < STOPP ? colour(q.v[i]) : q.v[i].split(',').map(Number) }));
      list = list.filter((q, j) => !j || j === list.length - 1 || q.v.join() !== list[j - 1].v.join() || q.v.join() !== list[j + 1].v.join()); if (list.every(q => q.v.join() === list[0].v.join())) list = list.slice(0, 1);
      n.pending = n.pending || []; n.pending.push({ id, list });
    }
    n.track = tracks.length; for (const q of n.pending || []) { tracks.push({ id: q.id, key: keys.length, n: q.list.length }); keys.push(...q.list); } n.tracks = (n.pending || []).length; delete n.pending;
  }
  if (e.visual && !(TAG[e.id] < 20)) n.visual = visual(e.visual, k);
  const kids = TAG[e.id] < 20 ? [] : e.kids.filter(c => useful(c, k)); for (const T of e.tl) n.end = Math.max(n.end, T.keys.at(-1).f);
  n.kid = nodes.length; n.kids = kids.length; for (const c of kids) nodes.push(null); kids.forEach((c, i) => fill(n.kid + i, c, k, e.tl.filter(T => T.id === c.id), false));
}
const text = [], texts = new Map, string = t => { if (!texts.has(t)) { texts.set(t, text.length); text.push(...Buffer.from(t, 'latin1'), 0); } return texts.get(t); };
const ICONS = [], icon = f => { const n = f.replace(/^.*[\/\\]/, '').replace(/\.png$/i, '').toLowerCase(); let i = ICONS.indexOf(n); if (i < 0) { i = ICONS.length; ICONS.push(n); } return i; };
for (let k = 0; k < 3; k++) { roots.push(nodes.length); nodes.push(null); fill(roots[k], main, k, null, false); }

// ---- the controls the pages are made of, each with the named stretches of its timeline: where one starts, where it stops, or where it goes back to for ever
const CONTROLS = ['XuiButton', 'btn_1line_icon', 'btn_1line_2txt', 'btn_oneline_icon', 'btn_twoline-icon_RightText', 'btn_twoline_btmAlign', 'btn_tray', 'btn_Gamercard', 'XuiCheckbox', 'btn_2ndList', 'btn_MusicNav_Small', 'btn_single', 'legend_A', 'legend_B', 'legend_X', 'legend_Y', 'Label_Head', 'Label_MetaHead_1line', 'Label_MetaHead_1line_white', 'Label_Body_1line', 'Label_BodyRight', 'Label_GCard', 'Label_Sub', 'Label_SubRight', 'Label_Sub_white_music', 'XuiLabel', 'XuiLabelCenterJustify', 'Metapane', 'metaScene_1line', 'metaScene_1line_GamesMid', 'metaScene_2lineFocus_Mid', 'metaScene_Achievements', 'btn_Achievements', 'btn_Grid_64xImage', 'XuiLabelRightJustify', 'Label_Body_V', 'scr_ScrollEndUp', 'scr_ScrollEndDown', 'Loading_Large', 'prgbr_Nowplaying', 'XuiProgressBar', 'btn_PlaylistEdit', 'btn_Playlist_Icon', 'equalizer_small', 'hud/XuiButton', 'hud/legend_A', 'hud/legend_B', 'hud/legend_X', 'hud/legend_Y', 'hud/scr_Notification', 'hud/edit_Error', 'hud/Loading_Large', 'hud/XuiProgressBar'], states = [], controls = [];
function control(name, node, e) {
  const c = { name, node, at: states.length }, F = [...e.frames].sort((a, b) => a.at - b.at); for (const f of F) { if (/^End/.test(f.name)) continue; const stop = F.find(g => g.at >= f.at && g.does), to = stop && stop.does !== 'stop' && F.find(g => g.name === stop.to); states.push({ name: f.name, from: f.at, to: stop ? stop.at : Math.max(f.at, ...e.tl.map(t => t.keys.at(-1).f)), next: to ? to.at : -1, loop: to && stop.does === 'gotoandplay' ? 1 : 0 }); } c.n = states.length - c.at; controls.push(c);
}
for (const name of CONTROLS) { const k = name.startsWith('hud/') ? HUD : 0, id = name.replace('hud/', ''), e = skin[k][id]; if (!e) { console.log('no control', name); warned++; continue; } control(name, visual(id, k), e); }
{ const e = scene('xam/xam/hudbkgnd.xui', 'XuiScene'), all = []; (function look(q) { all.push(q); q.kids.forEach(look); })(e); const q = all.find(z => z.id === 'ErrorHUD'); q.show = true; q.pos = [0, 0, 0]; const i = nodes.length; nodes.push(null); fill(i, q, HUD, null, false); control('hud/ErrorHUD', i, q); }
control('panel/2', visual('content_panel_2', 0), { frames: [], tl: [] });                    // the panel over the picture of a theme

// parts of whole scenes: the gamer card's own drawing and its stars, and the panel beside the list of games
const part = (e, id) => { let r; (function look(q) { if (q.id === id) r ??= q; q.kids.forEach(look); })(e); if (!r) throw Error('no part ' + id); return r; }, only = (e, ids) => ({ ...e, pos: [0, 0, 0], show: true, tl: [], frames: [], kids: e.kids.filter(q => ids.includes(q.id)) }), extra = (name, e, own) => { const i = nodes.length; nodes.push(null); fill(i, e, 0, null, own); control(name, i, { frames: [], tl: [] }); };
const short = e => { if (/^(Silver|graphic_memsilver|DivideLine)/.test(e.id)) { e.w = /Swipe|swipe/.test(e.id) ? e.w : Math.min(e.w, 418) - 81; e.anchor = 0; } e.kids.forEach(short); };   // the scene cut them off at its edge
{ const g = scene('xam/gamercrd/GamerCard.xui', 'XuiScene'), on = only(part(g, 'onlineBaseScene'), ['membershipTierScene', 'DivideLine', 'TileBorder']); on.w = 426; on.kids = on.kids.map(q => q.id === 'membershipTierScene' ? { ...only(q, ['graphic_silver']), pos: q.pos } : q); short(on); extra('card/face', on, true);
  const off = only(part(g, 'offlineBaseScene'), ['graphic_memsilver', 'DivideLine', 'TileBorder']); off.w = 426; short(off); extra('card/off', off, true); for (const [n, id] of [['card/full', 'Starfull1'], ['card/75', 'Star.75'], ['card/50', 'Star.5'], ['card/25', 'Star.25']]) { const q = part(g, id); extra(n, { ...q, show: true, pos: [0, q.pos[1] - 6.4, 0], tl: [], frames: [] }, false); }
  const t = part(scene('dash/arcade/2502_TwistSelectorScene.xui', 'XuiScene'), 'Tab1'), side = part(t, 'scnSimpleTitle'); extra('games/face', { ...only(t, ['graphic']), id: '', kids: [part(t, 'graphic'), { ...side, show: true, tl: [], frames: [], kids: side.kids.filter(q => q.id === 'graphic2' || q.cls === 'XuiGroup') }] }, false); }

{ const n = scene('dash/music/1028_NowPlaying.xui', 'XuiScene'), of = (...ids) => ({ ...only(n, []), id: '', visual: null, kids: ids.map(q => ({ ...part(n, q), show: true, tl: [], frames: [] })) }); extra('music/back', of('BlackBG'), false); extra('music/front', of('fig2', 'middle', 'leftCorner', 'leftCorner1'), false); }   // the field of the visualizer: what lies under it and over it
{ const s = skin[0].Slider_Volume, body = part(s, 'SliderBody'), glow = part(body, 'Bar_Highlight'); for (const T of glow.tl) T.keys = T.keys.filter(q => q.f >= 13 && q.f <= 109).map(q => ({ ...q, f: q.f - 13 }));   // the volume: its frame, and the bar, whose timeline is the per cent, 0 to 100, and from 101 on the same with the focus. The glow keeps only the part that goes round
  extra('slider/frame', { ...only(s, ['Border']), id: '', visual: null }, false); const i = nodes.length; nodes.push(null); fill(i, { ...body, op: 1 }, 0, null, false); control('slider/body', i, body); }
{ const e = scene('dash/botd/defaultbanner1.xui', 'XuiBOTDOfflineScene'); extra('banner', { ...e, id: '', visual: null, pos: [0, 0, 0] }, false); }   // the moving picture under the entries
// the first pages: names, pictures and descriptions of the original's own entries, as one text: a line for each, its parts apart by a 2, the lines by a 1
{ const say = (f, start) => { const b = fs.readFileSync(path.join(root, 'files/dash', f)), q = Buffer.from(start, 'utf16le').swap16(); let i = b.indexOf(q), s = ''; if (i < 0) { console.log('no text', start); warned++; return ''; } for (; i + 1 < b.length; i += 2) { const k = b.readUInt16BE(i); if (k === 92 && b.readUInt16BE(i + 2) === 48 || k === 13 && b.readUInt16BE(i + 2) !== 10) break; if (k < 32 && k !== 13 && k !== 10 || k >= 0x2100 || s.length > 330) break; if (k !== 13) s += k === 0x2022 ? '\x95' : String.fromCharCode(k); } return s; };
  const M = [[2, 'Games Library', 'ico_32x_arcade', say('gamesbla/gamesMetaArcade.xur', 'Play games on your')], [2, 'Achievements', 'ico_32x_achievements_white', say('gamesbla/gamesMetaAchievements.xur', 'Track your')], [2, 'Played Games', 'ico_32x_myGames', say('gamesbla/gamesMetaGames.xur', 'Review your')], [2, 'Create Gamer Profile', 'ico_32x_Profiles', say('gamesbla/gamesMetaNewProfile.xur', 'Every gamer')],
    [3, 'Music', 'ico_32x_MusicDisk', say('mediabla/mediaMetaMusic.xur', 'Turn your')], [3, 'Pictures', 'ico_32x_DigitalCamera', say('mediabla/mediaMetaPictures.xur', 'Show pictures')], [3, 'Videos', 'ico_64x_TrailersFolder_white', say('mediabla/mediaMetaVideo.xur', 'Watch videos')],
    [4, 'Console Settings', 'ico_32x_console', say('dashmain/dashmain.xur', 'Edit your')], [4, 'Family Settings', 'ico_32x_parentalControl', say('dashmain/dashmain.xur', 'Protect younger')], [4, 'Memory', 'ico_32x_MU', say('dashmain/dashmain.xur', 'Move or delete')], [4, 'Network Settings', 'ico_32x_network', say('dashmain/dashmain.xur', 'Connect your console')],
    [4, 'Xbox LIVE Vision', 'ico_32x_camera', ''], [1, 'Friends', 'ico_32x_Friend', ''], [1, 'Chat and IM', 'ico_32x_messenger', ''], [-3, 'Marketplace', '', say('blademp/marketplaceSignedIn.xur', 'Xbox LIVE Marketplace is')], [-2, 'Tray', '', say('dashcomm/dashStrings.xus', 'Insert a game')], [-1, 'Xbox LIVE', '', say('botd/defaultbanner_games.xur', 'Games. Tournaments')]];
  for (const m of M) if (m[2]) icon(m[2]); controls.push({ name: 'menu', node: string(M.map(m => m.join('\x02')).join('\x01')), at: 0, n: 0 }); }

// ---- small pictures, each at its own size, found by name
found['livelogo.png'] = path.join(root, 'files/xam/shrdres/livelogo.png'); found['friend_online.png'] = path.join(root, 'files/xam/gamercrd/friend_online.png');          // there are several of this name
for (const n of ['A-Button', 'B-Button', 'X-Button', 'Y-Button', 'disabled-Button', 'ico_32x_OpticalMedia', 'ico_32x_myGames', 'ico_32x_arcade', 'ico_32x_demos', 'ico_32x_Folder', 'ico_32x_SystemItems', 'ico_32x_network', 'ico_32x_ActiveDownloads', 'ico_32x_MediaGroup', 'ico_32x_SongFile', 'ico_32x_camera', 'ico_32x_USB', 'ico_32x_PC', 'ico_32x_Profiles', 'ico_32x_achievements_white', 'ico_32x_Friend', 'ico_32x_Mail', 'ico_32x_Buddies', 'ico_32x_Players', 'ico_32x_console', 'ico_32x_systemSet', 'ico_32x_HD', 'ico_32x_messenger', 'ico_32x_Controller', 'ico_32x_marketplace', 'ico_32x_Playlist', 'ico_32x_DigitalCamera', 'ico_32x_MusicDisk', 'ico_32x_Artist', 'ico_32x_Genre', 'ico_32x_MU', 'ico_32x_speaker', 'ico_32x_parentalControl', 'ico_32x_error', 'ico_32x_check', 'ico_32x_Shuffle', 'ico_32x_IPTV', 'ico_32x_Eject', 'ico_32x_MCX', 'xboxLogo', 'ico_64x_DefaultPicture', 'GScore', 'unearnedAchievement', 'secretAchievement', 'ico_32x_warning', 'livelogo', 'Star', 'friend_online', 'friend_offline', 'mark', 'btn_32x_Play', 'btn_32x_Pause', 'btn_32x_Stop', 'btn_32x_Next', 'btn_32x_Last', 'ico_64x_TrailersFolder_white', 'ico_96x_HD', 'ico_96x_USB', 'ico_96x_PC', 'ico_96x_Folder', 'ico_96x_MusicDisk', 'ico_96x_Music', 'ico_32x_NotPlayable', 'ico_64x_InsideXbox', 'ico_64x_Downloads', 'ico_64x_Controller', 'ico_32x_LB', 'ico_32x_RB', 'btn_32x_Volume', 'bt_normal', 'bt_shuffle', 'bt_dn', 'bt_up', 'bt_dlt']) icon(n);
const SIDE = 512, TALL = 640, sheet = Buffer.alloc(SIDE * TALL * 4), places = []; { const pics = ICONS.map((n, i) => { const f = found[n + '.png']; if (!f) { console.log('no picture', n); warned++; } return { i, g: f ? png(f) : { w: 1, h: 1, o: Buffer.alloc(4) } }; }).sort((a, b) => b.g.h - a.g.h || b.g.w - a.g.w); const edge = new Int32Array(SIDE + 2).fill(1);   // how far down each column is taken; every picture goes to the highest free place
 
  for (const { i, g } of pics) { let y = TALL, x = 0; for (let u = 1; u + g.w + 1 <= SIDE; u++) { let t = 0; for (let v = 0; v < g.w; v++) if (edge[u + v] > t) t = edge[u + v]; if (t < y) { y = t; x = u; } } if (y + g.h + 1 > TALL) throw Error('sheet is full'); for (let v = -1; v < g.w + 1; v++) edge[x + v] = Math.max(edge[x + v], y + g.h + 2); places[i] = [x, y, g.w, g.h]; for (let v = 0; v < g.h; v++) for (let u = 0; u < g.w; u++) { const k = (v * g.w + u) * 4, j = ((y + v) * SIDE + x + u) * 4; sheet[j] = g.o[k + 3]; g.o.copy(sheet, j + 1, k, k + 3); } } }
for (let y = 0; y < TALL; y++) for (let x = 0; x < SIDE; x++) { const j = (y * SIDE + x) * 4; if (sheet[j]) continue; let s = [0, 0, 0], n = 0; for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { const X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= SIDE || Y >= TALL) continue; const i = (Y * SIDE + X) * 4; if (sheet[i]) { n++; for (let c = 0; c < 3; c++) s[c] += sheet[i + 1 + c]; } } if (n) for (let c = 0; c < 3; c++) sheet[j + 1 + c] = s[c] / n; }   // colour beside every edge, or smoothing pulls in black

// ---- sounds, in the order of the enum in src/blades.h
const SOUNDS = ['btn_Focus', 'btn_Select', 'btn_Back', 'dash_BladeSwitch_1', 'dash_BladeSwitch_2', 'dash_BladeSwitch_3', 'dash_BladeSwitch_4', 'dash_3rdLevelClose', 'dash_2ndLevelOpen', 'dash_2ndLevelClose', 'btn_InactiveSelect'];
const pcm = SOUNDS.map(n => fs.readFileSync(found[n.toLowerCase() + '.xma']));   // the files as they are, byte for byte: src/sound.h lets the console's own decoder play them

// ---- the file: a head of numbers, then every list in the same order
const parts = [], ints = a => { const b = Buffer.alloc(a.length * 4); a.forEach((v, i) => b.writeInt32BE(v, i * 4)); return b; }, floats = a => { const b = Buffer.alloc(a.length * 4); a.forEach((v, i) => b.writeFloatBE(v, i * 4)); return b; }, three = a => [a[0], a[1], a[2] || 0];
parts.push(Buffer.concat(nodes.map(n => Buffer.concat([ints([n.kid, n.kids, n.visual, n.shape, n.fill, n.blend, n.anchor, n.show, n.tag, n.own, n.ramp, n.stop, n.stops, n.track, n.tracks, n.kind, n.data, n.text, n.icon, n.style, n.shadow]), floats([n.size, n.gap, n.end, n.w, n.h, n.op, ...three(n.pos), n.scale[0], n.scale[1], n.scale[2] || 1, ...n.rot, ...three(n.piv), ...n.color, n.ft[0], n.ft[1], n.fs[0], n.fs[1], n.fr, ...n.nat])]))));
parts.push(Buffer.concat(tracks.map(t => ints([t.id, t.key, t.n])))); parts.push(Buffer.concat(keys.map(q => Buffer.concat([floats([q.f]), ints([q.i]), floats([q.ein, q.eout, q.es, ...[0, 1, 2, 3].map(i => q.v[i] || 0)])]))));
parts.push(Buffer.concat(stops.map(s => floats([...s.c, s.p])))); parts.push(Buffer.concat(shapes.map(s => ints([s.v, s.n, s.i, s.c])))); parts.push(floats(verts.flat())); { if (Math.max(...shapes.map(s => s.n)) > 65535) throw Error('shape too large'); const b = Buffer.alloc((index.length + 1 & ~1) * 2); index.forEach((v, i) => b.writeUInt16BE(v, i * 2)); parts.push(b); }
const word = (t, n) => { const b = Buffer.alloc(n); if (t.length >= n) throw Error('name too long: ' + t); b.write(t, 'latin1'); return b; }; while (text.length & 3) text.push(0);
parts.push(Buffer.concat(controls.map(c => Buffer.concat([word(c.name, 32), ints([c.node, c.at, c.n])]))), Buffer.concat(states.map(q => Buffer.concat([word(q.name, 24), floats([q.from, q.to, q.next]), ints([q.loop])]))), Buffer.concat(ICONS.map((n, i) => Buffer.concat([word(n, 32), floats(places[i])]))), Buffer.from(text));
parts.push(...ramps, sheet); parts.push(ints(pcm.map(b => b.length))); pcm.forEach(b => parts.push(b));
const head = ints([0x424C4435, ...roots, nodes.length, tracks.length, keys.length, stops.length, shapes.length, verts.length, index.length + 1 & ~1, ramps.length, SIDE, ICONS.length, SOUNDS.length, 0, controls.length, states.length, text.length]), out = Buffer.concat([head, ...parts]); fs.writeFileSync(path.join(MEDIA, 'blades.bin'), out);
console.log(`${nodes.length} objects, ${controls.length} controls with ${states.length} states, ${ICONS.length} pictures, ${tracks.length} movements, ${keys.length} keys, ${shapes.length} shapes, ${verts.length} corners, ${index.length / 3} triangles, ${ramps.length} gradients (${stops.length} stops that change), sounds ${pcm.map(b => b.length).join(' ')} bytes, ${(out.length / 1024).toFixed(0)} KB${warned ? ', ' + warned + ' WARNINGS' : ''}`);

// ---- the font: a TrueType file, or the console's own packing of one. That holds all tables but the outlines in one zlib stream, and the outlines in pages of 4 KB with a stream each; "xloc" says page and place of every glyph
function unpack(b) {
  if (b.toString('latin1', 0, 4) !== 'xttf') return b; const s = zlib.inflateSync(b.subarray(0x118)), n = s.readUInt16BE(4), at = {}, pages = []; for (let i = 0; i < n; i++) { const o = 12 + i * 16; at[s.toString('latin1', o, o + 4)] = [s.readUInt32BE(o + 8), s.readUInt32BE(o + 12), o]; }
  const [L, size] = at.xloc, [G] = at.xglf, count = size / 4 - 1, page = k => pages[k] ??= zlib.inflateSync(b.subarray(G + k * 4096, G + k * 4096 + 4096)), glyphs = [], loca = Buffer.alloc((count + 1) * 4); let sum = 0;
  for (let i = 0; i < count; i++) { const o = L + i * 4, p = s.readUInt16BE(o), from = s.readUInt16BE(o + 2), q = s.readUInt16BE(o + 4), to = p === q ? s.readUInt16BE(o + 6) : page(p).length, g = page(p).subarray(from, to); loca.writeUInt32BE(sum, i * 4); glyphs.push(g); sum += g.length; } loca.writeUInt32BE(sum, count * 4);
  const out = Buffer.concat([s, loca, ...glyphs]), put = (o, name, from, len) => { out.write(name, o, 'latin1'); out.writeUInt32BE(from, o + 8); out.writeUInt32BE(len, o + 12); }; put(at.xloc[2], 'loca', s.length, loca.length); put(at.xglf[2], 'glyf', s.length + loca.length, sum); out.writeInt16BE(1, at.head[0] + 50); return out;
}
function font(b) {
  const t = {}; for (let i = 0, n = b.readUInt16BE(4); i < n; i++) { const o = 12 + i * 16; t[b.toString('latin1', o, o + 4)] = b.subarray(b.readUInt32BE(o + 8), b.readUInt32BE(o + 8) + b.readUInt32BE(o + 12)); }
  const upm = t.head.readUInt16BE(18), long = t.head.readInt16BE(50), loca = i => long ? t.loca.readUInt32BE(i * 4) : t.loca.readUInt16BE(i * 2) * 2, g = t.glyf;
  const outline = id => {
    let p = loca(id); if (p === loca(id + 1)) return []; const nc = g.readInt16BE(p); p += 10;
    if (nc < 0) { const o = []; let f; do { f = g.readUInt16BE(p); const gid = g.readUInt16BE(p + 2); p += 4; let dx, dy; if (f & 1) { dx = g.readInt16BE(p); dy = g.readInt16BE(p + 2); p += 4; } else { dx = g.readInt8(p); dy = g.readInt8(p + 1); p += 2; } const m = [1, 0, 0, 1], q = () => { p += 2; return g.readInt16BE(p - 2) / 16384; }; if (f & 8) m[0] = m[3] = q(); else if (f & 64) { m[0] = q(); m[3] = q(); } else if (f & 128) { m[0] = q(); m[1] = q(); m[2] = q(); m[3] = q(); } o.push(...outline(gid).map(c => c.map(([x, y, on]) => [x * m[0] + y * m[2] + dx, x * m[1] + y * m[3] + dy, on]))); } while (f & 32); return o; }
    const ends = []; for (let i = 0; i < nc; i++, p += 2) ends.push(g.readUInt16BE(p)); p += 2 + g.readUInt16BE(p); const n = ends.at(-1) + 1, fl = []; while (fl.length < n) { const f = g[p++]; fl.push(f); if (f & 8) for (let r = g[p++]; r--;) fl.push(f); }
    const axis = (s, same) => { let v = 0; return fl.map(f => { if (f & s) v += f & same ? g[p++] : -g[p++]; else if (!(f & same)) { v += g.readInt16BE(p); p += 2; } return v; }); }, X = axis(2, 16), Y = axis(4, 32); let from = 0; return ends.map(e => { const c = []; for (let i = from; i <= e; i++) c.push([X[i], Y[i], !!(fl[i] & 1)]); from = e + 1; return c; });
  };
  const map = {}, cm = t.cmap; for (let i = 0; i < cm.readUInt16BE(2); i++) { const s = cm.readUInt32BE(8 + i * 8); if (cm.readUInt16BE(s) !== 4 || cm.readUInt16BE(4 + i * 8) !== 3) continue; const sc = cm.readUInt16BE(s + 6) / 2; for (let k = 0; k < sc; k++) { const e = cm.readUInt16BE(s + 14 + k * 2), a = cm.readUInt16BE(s + 16 + (sc + k) * 2), dl = cm.readUInt16BE(s + 16 + (2 * sc + k) * 2), rp = s + 16 + (3 * sc + k) * 2, ro = cm.readUInt16BE(rp); for (let c = a; c <= e && c < 65535; c++) { const id = ro ? cm.readUInt16BE(rp + ro + (c - a) * 2) : c; if (ro && !id) continue; map[c] = id + dl & 65535; } } }
  const nh = t.hhea.readUInt16BE(34), pairs = new Map, K = t.kern; if (K && K.readUInt16BE(0) === 0) for (let i = 0, o = 4; i < K.readUInt16BE(2); i++, o += K.readUInt16BE(o + 2)) if (K[o + 4] === 0 && K[o + 5] & 1) for (let j = 0, n = K.readUInt16BE(o + 6); j < n; j++) { const q = o + 14 + j * 6; pairs.set(K.readUInt32BE(q), K.readInt16BE(q + 4)); }
  return { upm, map, outline, adv: i => t.hmtx.readUInt16BE(Math.min(i, nh - 1) * 4), kern: (a, b2) => pairs.get(a * 65536 + b2) || 0 };
}
const F = font(unpack(fs.readFileSync(ttf))); bake([F, { ...F }], path.join(MEDIA, 'blades_font.bin'), process.argv[4]);
