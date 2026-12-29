// Bakes media/grade.bin: two 32^3 colour tables (0 = the film grade that ships, 1 = the prototype's grade, kept as the reference) and the grain tile.
// Checks the reference table against the prototype formula, checks black and gradients, writes previews to build/. Run: node tools/grade.mjs
//   header 4 big-endian dwords: 'GRD1', N, tables, grain size. Table: N^3 x RGBA 16-bit unsigned (red fastest). rgb = display value, a = grain strength * 8, both for before the TV curve.
//   Grain: size^2 x RGBA8, rgb = film grain (.5 = none, unit = 4), a = dither.
//   Table coordinate = log2(1 + K c) / log2(1 + K MAX), c = scene * exposure * vignette + bloom. K and MAX are repeated in shaders/post.hlsl.
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath, pathToFileURL } from 'url';
export const N = 32, K = 1000, MAX = 32, GRAIN = 256;
const here = path.dirname(fileURLToPath(import.meta.url)), S = Math.log2(1 + K * MAX);
const sat = x => x < 0 ? 0 : x > 1 ? 1 : x, mix = (a, b, t) => a + (b - a) * t, ss = (a, b, x) => { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); };
const luma = c => .2126 * c[0] + .7152 * c[1] + .0722 * c[2];
export const toU = c => Math.log2(1 + K * c) / S, fromU = u => (2 ** (u * S) - 1) / K;

// ACES fit (Hill) with the prototype's exposure of 1.45 folded into the first matrix; returns linear display light
const aces = c => {
  const v = [.86593 * c[0] + .51414 * c[1] + .06993 * c[2], .11020 * c[0] + 1.31709 * c[1] + .02271 * c[2], .04118 * c[0] + .19405 * c[1] + 1.21477 * c[2]].map(v => (v * (v + .0245786) - .000090537) / (v * (.983729 * v + .4329510) + .238081));
  return [1.60475 * v[0] - .53108 * v[1] - .07367 * v[2], -.10208 * v[0] + 1.10813 * v[1] - .00605 * v[2], -.00327 * v[0] - .07276 * v[1] + 1.07602 * v[2]].map(sat);
};
const split = (c, lo, hi, t) => { const s = ss(0, .55, luma(c)); return c.map((v, i) => mix(v, v * mix(lo[i], hi[i], s), t)); };
const contrast = (c, k) => c.map(v => mix(v, v * v * (3 - 2 * v), k));

// The prototype (POST in examples/shared/shaders.js with warfront's numbers), without exposure, vignette and grain.
export const prototype = c => {
  const l = luma(c); c = c.map((v, i) => Math.max(mix(l, v, .95), 0) + [.02, .03, .04][i] * .012);
  return contrast(aces(split(c, [.42, .98, 1.22], [1.17, .96, .80], .15)).map(v => v ** (1 / 2.2)), .25);
};
// What ships: the same curve with a harder shoulder into the shadows, less colour, warm paper white, and a toe that reaches zero without a step.
// The fit above cuts everything below .0022 to nothing; toe() keeps that detail as the faintest print density.
const toe = (d, c) => { const t = .15 * Math.sqrt(c) / (1 + 14 * c); return Math.cbrt(d * d * d + t * t * t); };
export const film = c => {
  const l = luma(c), s = mix(.89, .77, ss(.35, 3, l)), k = c.map(v => mix(l, v, s));
  let d = contrast(aces(split(k, [.93, 1.0, 1.0], [1.05, .99, .93], 1)).map(v => v ** (1 / 2.2)), .40);
  d = d.map((v, i) => toe(v, k[i])); const w = ss(.55, 1, luma(d));
  return d.map((v, i) => sat(v * mix(1, [1, .983, .94][i], w)));
};
// prototype: .022 * (.35 + 2.6 m (1 - m)); here it fades out in pure black so that black stays black
const grainAmount = d => { const m = (d[0] + d[1] + d[2]) / 3; return .022 * (.35 + 2.6 * m * (1 - m)) * ss(0, .035, m); };

// The console turns the front buffer from sRGB into Rec.709 TV levels on its way out (SDK manual, gamma_correction, appendix A), which darkens shadows by up to
// 2.9 times. The prototype was approved without that, so the tables store the value that comes out right afterwards. Only the picture: the HUD is not covered.
export const tv = v => { const l = v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4; return l < .018 ? 4.5 * l : 1.099 * l ** .45 - .099; };
export const beforeTv = v => { const l = v < .081 ? v / 4.5 : ((v + .099) / 1.099) ** (1 / .45); return sat(l <= .0031308 ? l * 12.92 : 1.055 * l ** (1 / 2.4) - .055); };
export const bakeTable = f => {
  const t = new Uint16Array(N ** 3 * 4); let i = 0;
  for (let b = 0; b < N; b++) for (let g = 0; g < N; g++) for (let r = 0; r < N; r++) { const d = f([r, g, b].map(x => fromU(x / (N - 1)))); const m = Math.min((d[0] + d[1] + d[2]) / 3, .99), slope = (beforeTv(m + .005) - beforeTv(m)) / .005; for (const v of [...d.map(beforeTv), grainAmount(d) * slope * 8]) t[i++] = Math.round(sat(v) * 65535); }
  return t;
};
// What the GPU does: trilinear with 8-bit weights
export const sample = (t, c) => {
  const u = c.map(v => sat(toU(Math.max(v, 0))) * (N - 1)), i = u.map(x => Math.min(N - 2, Math.floor(x))), w = u.map((x, j) => Math.round((x - i[j]) * 256) / 256), o = [0, 0, 0, 0];
  for (let q = 0; q < 8; q++) { let a = 1, p = 0; for (let j = 0; j < 3; j++) { const h = q >> j & 1; a *= h ? w[j] : 1 - w[j]; p += (i[j] + h) * N ** j; } for (let j = 0; j < 4; j++) o[j] += a * t[p * 4 + j] / 65535; }
  return o;
};
let seed = 4711; const rnd = () => { seed = Math.imul(seed ^ seed >>> 15, 1 | seed) + 0x6D2B79F5 | 0; let t = Math.imul(seed ^ seed >>> 14, 61 | seed); return ((t ^ t >>> 15) >>> 0) / 4294967296; };
export const bakeGrain = () => {   // slightly soft, tileable, mostly shared by the three layers of the stock
  const n = GRAIN, W = (x, y) => (y & n - 1) * n + (x & n - 1), layer = () => {
    const a = new Float32Array(n * n), o = new Float32Array(n * n); for (let i = 0; i < a.length; i++) a[i] = Math.sqrt(-2 * Math.log(rnd() + 1e-9)) * Math.cos(2 * Math.PI * rnd());
    let v = 0; for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) { let s = 0; for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) s += a[W(x + i, y + j)] * [1, .52, .27][Math.abs(i) + Math.abs(j)]; o[W(x, y)] = s; v += s * s; }
    v = Math.sqrt(v / o.length); return o.map(x => x / v);
  };
  const m = layer(), c = [layer(), layer(), layer()], out = Buffer.alloc(n * n * 4);
  for (let i = 0; i < n * n; i++) { for (let j = 0; j < 3; j++) out[i * 4 + j] = Math.round(255 * sat(.5 + .27 / 4 * (.96 * m[i] + .28 * c[j][i]))); out[i * 4 + 3] = Math.floor(rnd() * 256); }
  return out;
};
export const png = (file, w, h, rgb) => {
  const crcT = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ n >>> 1 : n >>> 1; return n >>> 0; }), crc = b => { let c = ~0; for (const x of b) c = crcT[(c ^ x) & 255] ^ c >>> 8; return ~c >>> 0; };
  const chunk = (t, d) => { const b = Buffer.concat([Buffer.from(t), d]), o = Buffer.alloc(b.length + 8); o.writeUInt32BE(d.length); b.copy(o, 4); o.writeUInt32BE(crc(b), b.length + 4); return o; };
  const raw = Buffer.alloc((w * 3 + 1) * h), hd = Buffer.alloc(13); for (let y = 0; y < h; y++) Buffer.from(rgb.buffer, rgb.byteOffset + y * w * 3, w * 3).copy(raw, y * (w * 3 + 1) + 1);
  hd.writeUInt32BE(w); hd.writeUInt32BE(h, 4); hd[8] = 8; hd[9] = 2;
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', hd), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
};

const check = (name, f, t) => {
  let bad = 0; const say = (ok, s) => { if (!ok) bad++; console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}: ${s}`); };
  const err = (gen, n) => { const e = []; for (let i = 0; i < n; i++) { const c = gen(i / (n - 1)), a = f(c), b = sample(t, c).slice(0, 3).map(tv); e.push(255 * Math.max(...a.map((v, j) => Math.abs(v - b[j])))); } e.sort((a, b) => a - b); return { mean: e.reduce((a, b) => a + b) / n, p99: e[n * .99 | 0], max: e[n - 1] }; };
  const ex = q => .0005 * 40000 ** q, fmt = e => `mean ${e.mean.toFixed(2)}, 99% ${e.p99.toFixed(2)}, max ${e.max.toFixed(2)} (of 255)`;
  const g = err(q => [ex(q), ex(q), ex(q)], 8000), w = err(() => { const v = ex(rnd()); return [v, v * (.3 + .7 * rnd()), v * (.1 + .7 * rnd())]; }, 40000), b = err(() => { const v = ex(rnd()); return [v * (.15 + .7 * rnd()), v * (.4 + .6 * rnd()), v]; }, 40000);
  say(g.max < 2, 'greys ' + fmt(g)); say(w.p99 < 2, 'warm colours ' + fmt(w)); say(b.p99 < 2, 'blue colours ' + fmt(b));
  const z = sample(t, [0, 0, 0]); say(z.every(v => v === 0), `black gives ${z.join(' ')}`);
  let mono = true, jump = 0, last = null; for (let i = 0; i <= 60000; i++) { const c = 4 * (i / 60000) ** 3, o = sample(t, [c, c * .8, c * .65]); if (last) for (let j = 0; j < 3; j++) { if (o[j] < last[j] - 1e-4) mono = false; jump = Math.max(jump, o[j] - last[j]); } last = o; }
  say(mono, `ramp never turns back, largest step ${(jump * 1023).toFixed(2)} of 1023`); return bad;
};
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const media = path.join(here, '../media'), build = path.join(here, '../build'); for (const d of [media, build]) fs.mkdirSync(d, { recursive: true });
  const T = [bakeTable(film), bakeTable(prototype)], g = bakeGrain(), h = Buffer.alloc(16); h.write('GRD1'); h.writeUInt32BE(N, 4); h.writeUInt32BE(T.length, 8); h.writeUInt32BE(GRAIN, 12);
  fs.writeFileSync(path.join(media, 'grade.bin'), Buffer.concat([h, ...T.map(t => Buffer.from(t.buffer).swap16()), g])); T.forEach((t, i) => { /* swap16 worked in place: swap back for the checks */ Buffer.from(t.buffer).swap16(); });
  const bad = check('film', film, T[0]) + check('prototype', prototype, T[1]);
  const w = 1024, rows = 12, rh = 24, im = Buffer.alloc(w * rows * rh * 3), hue = [[1, 1, 1], [1, .75, .55], [1, .35, .12], [.35, .6, 1], [.9, .1, .08], [.3, 1, .4]];   // each hue: film above, prototype below
  for (let y = 0; y < rows * rh; y++) for (let x = 0; x < w; x++) { const r = y / rh | 0, v = .0004 * 40000 ** (x / w), o = sample(T[r & 1], hue[r >> 1].map(a => a * v)); for (let j = 0; j < 3; j++) im[(y * w + x) * 3 + j] = Math.round(tv(o[j]) * 255); }
  png(path.join(build, 'preview_grade.png'), w, rows * rh, im);
  if (bad) { console.log(bad + ' checks failed'); process.exit(1); }
}
