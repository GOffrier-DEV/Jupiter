// Offline bake of the sky. Writes media/sky.bin (big-endian, ready for the console) and build/sky_*.png previews.
//   header   u32 faceSize, levels, stars, cells; f32 radiance scale, 0, 0, 0
//   cells    96 x { f32 centre xyz, f32 angular radius; u32 first, count }       6 cube faces x 4 x 4, for culling
//   stars    16 bytes: SHORT4N direction + radius (pixels / 8), FLOAT16_4 peak radiance rgb + 0
//   cube     DXT5, level by level, 6 faces each: rgb = colour / max channel, a = sqrt(max channel / scale)
// Usage: node tools/sky.mjs [--quick] (256 px faces, previews only)   [--preview] (previews from the existing file)
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url'; import { Worker, isMainThread, workerData, parentPort } from 'worker_threads';
const here = path.dirname(fileURLToPath(import.meta.url)), media = path.join(here, '../media'), build = path.join(here, '../build');
const QUICK = process.argv.includes('--quick') || workerData?.quick, N = QUICK ? 256 : 1024, LEVELS = QUICK ? 4 : 6, SCALE = .20, STARS = 24000, GRID = 4;
const sat = x => x < 0 ? 0 : x > 1 ? 1 : x, ss = (a, b, x) => { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }, mix = (a, b, t) => a + (b - a) * t;
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s], nrm = a => mul(a, 1 / (Math.hypot(...a) || 1)), cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const rng = s => () => { s |= 0; s = s + 0x6D2B79F5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
const faceDir = (f, s, t) => nrm([[1, -t, -s], [-1, -t, s], [s, 1, t], [s, -1, -t], [s, -t, 1], [-s, -t, -1]][f]);

// ---- noise
const h3 = (x, y, z) => { let k = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(z, 1440662683) | 0; k = Math.imul(k ^ k >>> 13, 1274126177); return ((k ^ k >>> 16) >>> 0) / 4294967296; };
const vn = (x, y, z) => {
  const i = Math.floor(x), j = Math.floor(y), k = Math.floor(z); let a = x - i, b = y - j, c = z - k; a = a * a * a * (a * (a * 6 - 15) + 10); b = b * b * b * (b * (b * 6 - 15) + 10); c = c * c * c * (c * (c * 6 - 15) + 10);
  const p = h3(i, j, k), q = h3(i, j + 1, k), r = h3(i, j, k + 1), s = h3(i, j + 1, k + 1), u = p + (h3(i + 1, j, k) - p) * a, v = q + (h3(i + 1, j + 1, k) - q) * a, w = r + (h3(i + 1, j, k + 1) - r) * a, t = s + (h3(i + 1, j + 1, k + 1) - s) * a, m = u + (v - u) * b;
  return m + (w + (t - w) * b - m) * c;
};
const fbm = (x, y, z, n) => { let a = .5, s = 0, w = 0; for (let i = 0; i < n; i++) { s += a * vn(x, y, z); w += a; const X = (.8 * y + .6 * z) * 2.03 + 7.1, Y = (-.8 * x + .36 * y - .48 * z) * 2.03 + 7.1; z = (-.6 * x - .48 * y + .64 * z) * 2.03 + 7.1; x = X; y = Y; a *= .54; } return s / w; };
const ridge = (x, y, z, n) => { let a = .5, s = 0, w = 0; for (let i = 0; i < n; i++) { const v = 1 - Math.abs(vn(x, y, z) * 2 - 1); s += a * v * v; w += a; const X = (.8 * y + .6 * z) * 2.07 + 3.7, Y = (-.8 * x + .36 * y - .48 * z) * 2.07 + 3.7; z = (-.6 * x - .48 * y + .64 * z) * 2.07 + 3.7; x = X; y = Y; a *= .52; } return s / w; };

// ---- the galaxy: a thin disc of stars and dust seen from inside, 8 kpc from its core, integrated along each ray.
// The core sits low in the open left half of the shots and the band climbs across it towards the sun.
const CORE = nrm([.34, -.30, .89]), ALONG = nrm([.74, .24, .62]), POLE = nrm(cross(CORE, ALONG)), EAST = cross(POLE, CORE);
const STEPS = 15, R0 = .16, R1 = 21, RATIO = Math.pow(R1 / R0, 1 / STEPS);
const EXT = [.74, 1, 1.38];                                                             // dust reddens
const NEB_A = [.16, .09, .06], NEB_B = [.05, .08, .12];                                 // the prototype's nebula tints
const DISTANT = [                                                                       // other galaxies: direction, radius (rad), axis ratio, angle, colour, peak, spiral winding
  { d: nrm([.10, .20, .97]), r: .040, q: .34, a: .6, c: [1, .86, .70], k: .075, w: 3.2 }, { d: nrm([.74, .47, .48]), r: .020, q: .78, a: 2.1, c: [.82, .90, 1], k: .032, w: 4.5 }, { d: nrm([-.12, -.10, .99]), r: .014, q: .22, a: -.5, c: [1, .80, .62], k: .05, w: 0 },
].map(g => { const x = nrm(cross([0, 1, 0], g.d)), y = cross(g.d, x), c = Math.cos(g.a), s = Math.sin(g.a); return { ...g, x: add(mul(x, c), mul(y, s)), y: sub(mul(y, c), mul(x, s)), cos: Math.cos(g.r * 1.6) }; });

function band(d, fine)                                                                  // rgb of the unresolved stars behind the dust, without grain
{
  const gx = dot(d, CORE), gy = dot(d, EAST), gz = dot(d, POLE); let T0 = 1, T1 = 1, T2 = 1, r = R0, o0 = 0, o1 = 0, o2 = 0;
  for (let i = 0; i < STEPS; i++, r *= RATIO) {
    const rm = r * Math.sqrt(RATIO), ds = r * (RATIO - 1), x = gx * rm, y = gy * rm, z = gz * rm, az = Math.abs(z);
    if (az > 2.6) break;
    const R = Math.hypot(8 - x, y), disc = Math.exp((8 - R) / 2.9) * (.86 * Math.exp(-az / .26) + .14 * Math.exp(-az / .85)), bulge = 46 * Math.exp(-Math.hypot(8 - x, y * .8, z * 1.5) / .62);
    const f = 1.15 * Math.pow(Math.max(1, 7 / rm), .62), wx = fbm(x * f * .5 + 31, y * f * .5, z * f * .9, 2) - .5, wy = fbm(x * f * .5, y * f * .5 + 17, z * f * .9, 2) - .5;
    const px = x * f + wx * 1.7 + i * 5.3, py = y * f + wy * 1.7, pz = z * f * 1.9 + (wx + wy) * .9;
    // star clouds: whole patches of the disc brighter than the rest
    const cloud = ss(.34, .74, fbm(px * .8 + 9, py * .8, pz * .8 + 40, 3)), j = disc * (.30 + 1.7 * cloud) + bulge * (.75 + .5 * cloud);
    // dust: a thinner layer torn into filaments, denser towards the core, missing right at it
    let tau = 0; const layer = Math.exp(-az / (.15 + .16 * wx)) * Math.exp((8 - R) / 5.5) * ss(.3, 2.2, R);
    if (layer > .004) { const lump = fbm(px, py, pz, fine ? 6 : 3), fil = ridge(px * 1.35 + 4, py * 1.35, pz * 1.35, fine ? 6 : 3); tau = 5.2 * layer * Math.pow(ss(.40, .74, lump * .55 + fil * .42), 1.6) * Math.min(ds, 1.6); }
    // warm old stars in the core, whiter and bluer ones along the arms
    const b = bulge / (bulge + disc + 1e-6), k = j * ds; const c0 = mix(.90, 1, b), c1 = mix(.93, .80, b), c2 = mix(1, .56, b), e = Math.exp(-tau * .5);
    o0 += T0 * k * c0 * e; o1 += T1 * k * c1 * e; o2 += T2 * k * c2 * e; T0 *= Math.exp(-tau * EXT[0]); T1 *= Math.exp(-tau * EXT[1]); T2 *= Math.exp(-tau * EXT[2]);
  }
  return [o0, o1, o2];
}
const compress = v => .058 * Math.pow(v / (v + 5.2), 1.12) * 1.35;                         // keeps the core inside the prototype's exposure
function radiance(d, seed)
{
  const g = band(d, true), m = Math.max(g[0], g[1], g[2], 1e-6), v = compress(m), grain = -Math.log(1 - h3(seed, 77, 5) * .9999), spark = Math.pow(grain, 1.7) / 1.55;
  const k = v * mix(1, spark, .22 * ss(.001, .012, v)); let o = [g[0] / m * k, g[1] / m * k, g[2] / m * k];
  // thin high clouds in the prototype's two tints, never enough to read as a coloured nebula
  const a = fbm(d[0] * 1.7 + 3, d[1] * 1.7, d[2] * 1.7, 5), q = fbm(d[0] * 2.1 + 40, d[1] * 2.1 + 2, d[2] * 2.1, 3) - .5, b = ridge(d[0] * 2.3 + 11 + q, d[1] * 2.3 - q, d[2] * 2.3 + q, 6), hA = Math.pow(ss(.42, .80, a), 1.6) * .075, hB = Math.pow(ss(.40, .85, b * .7 + (1 - a) * .3), 1.8) * .085;
  for (let c = 0; c < 3; c++) o[c] += NEB_A[c] * hA + NEB_B[c] * hB + .00055 * [1.05, 1, .98][c];
  for (const s of DISTANT) if (dot(d, s.d) > s.cos) {
    const x = dot(d, s.x) / s.r, y = dot(d, s.y) / s.r / s.q, r = Math.hypot(x, y), th = Math.atan2(y, x), arm = s.w ? .62 + .38 * Math.cos(2 * th - s.w * 2.4 * Math.log(r + .08)) * ss(.08, .3, r) : 1, lane = s.w ? 1 : 1 - .6 * Math.exp(-(((y - .10) / .16) ** 2)) * ss(1.0, .2, Math.abs(x));
    const e = s.k * (Math.exp(-r * 5) * .42 * arm + 1.5 * Math.exp(-r * r * 110)) * lane * ss(1.55, .9, r), warm = Math.exp(-r * 5); for (let c = 0; c < 3; c++) o[c] += e * mix(s.c[c], [1, .84, .62][c], warm);
  }
  return o;
}

// ---- block encoders (as in bake.mjs)
const bc4 = (v, o, b) => { let hi = 0, lo = 255; for (const q of v) { if (q > hi) hi = q; if (q < lo) lo = q; } b[o] = hi; b[o + 1] = lo; if (hi === lo) { b.fill(0, o + 2, o + 8); return; } let a = 0, c = 0; for (let i = 0; i < 16; i++) { const t = Math.round((v[i] - lo) / (hi - lo) * 7), k = t === 7 ? 0 : t === 0 ? 1 : 8 - t; if (i < 8) a |= k << 3 * i; else c |= k << 3 * (i - 8); } b.writeUIntLE(a, o + 2, 3); b.writeUIntLE(c, o + 5, 3); };
const to565 = c => (Math.round(sat(c[0]) * 31) << 11) | (Math.round(sat(c[1]) * 63) << 5) | Math.round(sat(c[2]) * 31), from565 = v => [(v >> 11) / 31, (v >> 5 & 63) / 63, (v & 31) / 31];
const bc1 = (px, o, b) => { const m = [0, 1, 2].map(c => px.reduce((s, p) => s + p[c], 0) / 16); let ax = [1, 1, 1]; for (let k = 0; k < 4; k++) { const q = [0, 0, 0]; for (const p of px) { const d = sub(p, m), w = dot(d, ax); for (let c = 0; c < 3; c++) q[c] += d[c] * w; } if (Math.hypot(...q) < 1e-9) break; ax = nrm(q); } let lo = 9, hi = -9; for (const p of px) { const w = dot(sub(p, m), ax); lo = Math.min(lo, w); hi = Math.max(hi, w); } let A = to565(add(m, mul(ax, hi))), B = to565(add(m, mul(ax, lo))); if (A < B) [A, B] = [B, A]; let bits = 0; if (A !== B) { const a = from565(A), z = from565(B), pal = [a, z, a.map((v, c) => (2 * v + z[c]) / 3), a.map((v, c) => (v + 2 * z[c]) / 3)]; px.forEach((p, i) => { let k = 0, bd = 9; pal.forEach((q, j) => { const d = sub(p, q), e = dot(d, d); if (e < bd) { bd = e; k = j; } }); bits |= k << (2 * i); }); } b.writeUInt16LE(A, o); b.writeUInt16LE(B, o + 2); b.writeInt32LE(bits, o + 4); };

if (!isMainThread) {
  for (const f of workerData.faces) {
    let n = N, a = new Float32Array(n * n * 3); const out = [], r = rng(900 + f);
    for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) { const c = radiance(faceDir(f, (x + .5) / n * 2 - 1, (y + .5) / n * 2 - 1), (f * n + y) * n + x), i = (y * n + x) * 3; a[i] = c[0]; a[i + 1] = c[1]; a[i + 2] = c[2]; }
    for (let l = 0; l < LEVELS; l++) {
      const w = n >> 2, b = Buffer.alloc(w * w * 16), al = new Array(16), cl = new Array(16);
      for (let by = 0; by < w; by++) for (let bx = 0; bx < w; bx++) {
        for (let k = 0; k < 16; k++) { const i = ((by * 4 + (k >> 2)) * n + bx * 4 + (k & 3)) * 3, m = Math.max(a[i], a[i + 1], a[i + 2], 1e-6); al[k] = Math.max(1, Math.min(255, Math.floor(Math.sqrt(m / SCALE) * 255 + r()))); cl[k] = [a[i] / m, a[i + 1] / m, a[i + 2] / m]; }   // dithered to 8 bits
        const o = (by * w + bx) * 16; bc4(al, o, b); bc1(cl, o + 8, b);
      }
      out.push(b); const h = n >> 1, q = new Float32Array(h * h * 3); for (let y = 0; y < h; y++) for (let x = 0; x < h; x++) for (let c = 0; c < 3; c++) { const i = (2 * y * n + 2 * x) * 3 + c; q[(y * h + x) * 3 + c] = (a[i] + a[i + 3] + a[i + n * 3] + a[i + n * 3 + 3]) / 4; } a = q; n = h;
    }
    parentPort.postMessage({ f, out });
  }
} else {
  const t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1) + 's', ...a); for (const d of [media, build]) fs.mkdirSync(d, { recursive: true });
  const u32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeUInt32BE(x >>> 0, i * 4)); return b; }, f32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeFloatBE(x, i * 4)); return b; };
  const half16 = v => { const f = new Float32Array([v]), i = new Uint32Array(f.buffer)[0], s = i >>> 16 & 0x8000, e = (i >>> 23 & 255) - 112, m = i >>> 13 & 1023; return e <= 0 ? s : s | e << 10 | m; };

  // ---- stars. Black bodies: Planck's law through the CIE 1931 fit of Wyman et al., to linear sRGB.
  const g = (x, m, a, b) => Math.exp(-.5 * ((x - m) / (x < m ? a : b)) ** 2), cie = l => [1.056 * g(l, 599.8, 37.9, 31) + .362 * g(l, 442, 16, 26.7) - .065 * g(l, 501.1, 20.4, 26.2), .821 * g(l, 568.8, 46.9, 40.5) + .286 * g(l, 530.9, 16.3, 31.1), 1.217 * g(l, 437, 11.8, 36) + .681 * g(l, 459, 26, 13.8)];
  const black = T => { let X = 0, Y = 0, Z = 0; for (let l = 380; l <= 780; l += 5) { const p = 1 / (l ** 5 * (Math.exp(1.4388e7 / (l * T)) - 1)) * 1e15, c = cie(l); X += p * c[0]; Y += p * c[1]; Z += p * c[2]; } const c = [3.2406 * X - 1.5372 * Y - .4986 * Z, -.9689 * X + 1.8758 * Y + .0415 * Z, .0557 * X - .2040 * Y + 1.0570 * Z].map(v => Math.max(v, 0)), m = Math.max(...c); return c.map(v => v / m); };
  const r = rng(2077), stars = [], weigh = d => { const b = band(d, false); return .10 + Math.min(1, Math.pow(Math.max(...b) / 11, .75)); };
  const ball = () => { for (;;) { const d = [r() * 2 - 1, r() * 2 - 1, r() * 2 - 1], l = Math.hypot(...d); if (l < 1 && l > .05) return mul(d, 1 / l); } };
  const clusters = [...Array(16)].map(() => { let d; do d = ball(); while (Math.abs(dot(d, POLE)) > .22); return { d, r: .010 + .022 * r() * r(), n: 10 + r() * 34 | 0 }; });   // young open clusters hug the plane
  const put = (d, peak, T) => { const c = black(T); stars.push({ d, R: 1.8 + .75 * ss(.3, 6, peak), c: mul(c, peak) }); };
  const slope = 1 / 1.22, flux = () => .0135 * Math.pow(Math.max(r(), 1e-6), -slope);                    // N(>F) ~ F^-1.22: a handful bright, thousands at the edge of sight
  while (stars.length < STARS) { const d = ball(); if (r() > weigh(d)) continue; const F = Math.min(flux(), 7), q = r(); put(d, F, F > .8 ? (q < .42 ? 3400 + 1300 * r() : q < .7 ? 5600 + 2000 * r() : 9000 + 9000 * r()) : (q < .55 ? 3600 + 1600 * r() : q < .88 ? 5200 + 1800 * r() : 7500 + 5000 * r())); }
  for (const c of clusters) { const x = nrm(cross(c.d, [.3, .9, .1])), y = cross(c.d, x); for (let i = 0; i < c.n; i++) { const a = r() * 6.2832, q = c.r * Math.pow(r(), 1.1) * 2; put(nrm(add(c.d, add(mul(x, Math.cos(a) * q), mul(y, Math.sin(a) * q)))), Math.min(.03 * Math.pow(Math.max(r(), 1e-3), -.62), 1.6), 8000 + 7000 * r()); } }
  for (const s of [...stars]) { const p = Math.max(...s.c); if (p > 2.2) stars.push({ d: s.d, R: 5.5 + 2 * ss(2, 9, p), c: mul(s.c, .012) }); }        // faint halo round the brightest
  const cellOf = d => { const a = d.map(Math.abs), m = a[0] >= a[1] && a[0] >= a[2] ? 0 : a[1] >= a[2] ? 1 : 2, f = m * 2 + (d[m] < 0 ? 1 : 0), e = a[m], s = [-d[2], d[2], d[0], d[0], d[0], -d[0]][f] / e, t = [-d[1], -d[1], d[2], -d[2], -d[1], -d[1]][f] / e, k = v => Math.min(GRID - 1, Math.max(0, Math.floor((v + 1) / 2 * GRID))); return (f * GRID + k(t)) * GRID + k(s); };
  const cells = [...Array(6 * GRID * GRID)].map(() => []); for (const s of stars) cells[cellOf(s.d)].push(s); const cb = [], sb = []; let first = 0;
  cells.forEach((l, i) => { const f = i / 16 | 0, c = faceDir(f, ((i & 3) + .5) / 2 - 1, ((i >> 2 & 3) + .5) / 2 - 1); let rad = 0; for (const s of l) rad = Math.max(rad, Math.acos(Math.min(1, dot(c, s.d)))); cb.push(f32(...c, rad + .001), u32(first, l.length)); first += l.length; for (const s of l) { const b = Buffer.alloc(16); [...s.d, s.R / 8].forEach((v, k) => b.writeInt16BE(Math.round(Math.max(-1, Math.min(1, v)) * 32767), k * 2)); s.c.forEach((v, k) => b.writeUInt16BE(half16(v), 8 + k * 2)); sb.push(b); } });
  log(stars.length, 'stars,', stars.filter(s => Math.max(...s.c) > 1).length, 'brighter than 1');

  const file = path.join(QUICK ? build : media, 'sky.bin');
  if (!process.argv.includes('--preview')) {
    const faces = []; await Promise.all([[0, 5], [4, 1], [2, 3]].map(q => new Promise((ok, no) => { const w = new Worker(fileURLToPath(import.meta.url), { workerData: { faces: q, quick: QUICK } }); w.on('message', m => { faces[m.f] = m.out; }); w.on('error', no); w.on('exit', ok); })));
    const cube = []; for (let l = 0; l < LEVELS; l++) for (let f = 0; f < 6; f++) cube.push(Buffer.from(faces[f][l]).swap16());
    fs.writeFileSync(file, Buffer.concat([u32(N, LEVELS, stars.length, cells.length), f32(SCALE, 0, 0, 0), ...cb, ...sb, ...cube])); log(file, (fs.statSync(file).size / 1048576).toFixed(2), 'MB');
  }

  // ---- previews: the file read back, decoded and seen through the five locked cameras and the stand-in post grade
  const png = (w, h, px, name) => { const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) px.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3); const T = [...Array(256)].map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; }), crc = b => { let c = ~0; for (const x of b) c = T[(c ^ x) & 255] ^ (c >>> 8); return ~c >>> 0; }, ch = (t, d) => { const y = Buffer.concat([Buffer.from(t), d]); return Buffer.concat([u32(d.length), y, u32(crc(y))]); }; fs.writeFileSync(path.join(build, name), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), ch('IHDR', Buffer.concat([u32(w, h), Buffer.from([8, 2, 0, 0, 0])])), ch('IDAT', zlib.deflateSync(raw)), ch('IEND', Buffer.alloc(0))])); };
  const bin = fs.readFileSync(file), n = bin.readUInt32BE(0), ns = bin.readUInt32BE(8), nc = bin.readUInt32BE(12), so = 32 + nc * 24, co = so + ns * 16, tex = Buffer.from(bin.subarray(co, co + n * n * 6)).swap16();
  const texel = (f, x, y) => { x = Math.min(n - 1, Math.max(0, x)); y = Math.min(n - 1, Math.max(0, y)); const o = f * n * n + ((y >> 2) * (n >> 2) + (x >> 2)) * 16, i = (y & 3) * 4 + (x & 3), A = tex[o], B = tex[o + 1], k = tex.readUIntLE(o + (i < 8 ? 2 : 5), 3) >> 3 * (i & 7) & 7, a = k === 0 ? A : k === 1 ? B : A > B ? ((8 - k) * A + (k - 1) * B) / 7 : A, c0 = from565(tex.readUInt16LE(o + 8)), c1 = from565(tex.readUInt16LE(o + 10)), s = tex.readUInt32LE(o + 12) >>> 2 * i & 3; return [0, 1, 2].map(c => mix(c0[c], c1[c], [0, 1, 1 / 3, 2 / 3][s])).concat(a / 255); };
  const look = d => { const a = d.map(Math.abs), m = a[0] >= a[1] && a[0] >= a[2] ? 0 : a[1] >= a[2] ? 1 : 2, f = m * 2 + (d[m] < 0 ? 1 : 0), s = [-d[2], d[2], d[0], d[0], d[0], -d[0]][f] / a[m], t = [-d[1], -d[1], d[2], -d[2], -d[1], -d[1]][f] / a[m], x = (s + 1) / 2 * n - .5, y = (t + 1) / 2 * n - .5, i = Math.floor(x), j = Math.floor(y), u = x - i, v = y - j, A = texel(f, i, j), B = texel(f, i + 1, j), C = texel(f, i, j + 1), D = texel(f, i + 1, j + 1), q = A.map((_, k) => mix(mix(A[k], B[k], u), mix(C[k], D[k], u), v)), e = q[3] * q[3] * SCALE; return [q[0] * e, q[1] * e, q[2] * e]; };
  const tone = c => { c = c.map((v, i) => v * 1.05 + [.02, .03, .04][i] * .012); const v = [.86593 * c[0] + .51414 * c[1] + .06993 * c[2], .1102 * c[0] + 1.31709 * c[1] + .02271 * c[2], .04118 * c[0] + .19405 * c[1] + 1.21477 * c[2]].map(v => (v * (v + .0245786) - .000090537) / (v * (.983729 * v + .432951) + .238081)); return [1.60475 * v[0] - .53108 * v[1] - .07367 * v[2], -.10208 * v[0] + 1.10813 * v[1] - .00605 * v[2], -.00327 * v[0] - .07276 * v[1] + 1.07602 * v[2]].map(q => { q = Math.pow(sat(q), 1 / 2.2); return mix(q, q * q * (3 - 2 * q), .25); }); };
  const fromHalf = h => { const e = h >> 10 & 31, m = h & 1023; return e ? Math.pow(2, e - 15) * (1 + m / 1024) : m / 1024 * 2 ** -14; };
  const view = (cam, W, H, name, gain = 1) => { const im = new Float32Array(W * H * 3), ta = cam.th * W / H; for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const c = look(add(add(cam.f, mul(cam.r, ((x + .5) / W * 2 - 1) * ta)), mul(cam.u, (1 - (y + .5) / H * 2) * cam.th))); im.set(c, (y * W + x) * 3); }
    for (let i = 0; i < ns; i++) { const o = so + i * 16, d = [0, 2, 4].map(k => bin.readInt16BE(o + k) / 32767), R = bin.readInt16BE(o + 6) / 32767 * 8, w = dot(d, cam.f); if (w < .05) continue; const X = (dot(d, cam.r) / w / ta + 1) / 2 * W, Y = (1 - dot(d, cam.u) / w / cam.th) / 2 * H; for (let y = Math.floor(Y - R); y <= Y + R; y++) for (let x = Math.floor(X - R); x <= X + R; x++) { if (x < 0 || y < 0 || x >= W || y >= H) continue; const k = Math.max(0, 1 - ((x + .5 - X) ** 2 + (y + .5 - Y) ** 2) / R / R) ** 3; for (let c = 0; c < 3; c++) im[(y * W + x) * 3 + c] += k * fromHalf(bin.readUInt16BE(o + 8 + c * 2)); } }
    const px = Buffer.alloc(W * H * 3); for (let i = 0; i < W * H; i++) tone([im[i * 3] * gain, im[i * 3 + 1] * gain, im[i * 3 + 2] * gain]).forEach((v, c) => { px[i * 3 + c] = Math.round(v * 255); }); png(W, H, px, name); };
  // the locked shots, read from scene.h so they cannot drift
  const src = fs.readFileSync(path.join(here, '../src/scene.h'), 'utf8'), F = s => s.split(',').map(parseFloat), S = [...src.slice(src.indexOf('kShots[')).matchAll(/^\s+\{ (-?[\d.]+f,.*?) \},$/gm)].slice(0, 5).map(m => F(m[1])), sun = nrm([.86, .17, .48]); if (S.length !== 5) throw new Error('could not read kShots from scene.h');
  const shot = s => { const az = Math.atan2(sun[2], sun[0]) + s[0], cl = Math.cos(s[1]); let f = mul([Math.cos(az) * cl, Math.sin(s[1]), Math.sin(az) * cl], -1), r = nrm(cross(f, [0, 1, 0])), u = cross(r, f); const th = s[5], ta = th * 16 / 9; f = nrm(sub(sub(f, mul(r, s[3] * ta)), mul(u, s[4] * th))); r = nrm(cross(f, [0, 1, 0])); u = cross(r, f); const c = Math.cos(s[6]), q = Math.sin(s[6]); return { f, r: add(mul(r, c), mul(u, q)), u: add(mul(u, c), mul(r, -q)), th }; };
  S.forEach((s, i) => view(shot(s), 1280, 720, `sky_${i}.png`)); { const r = nrm(cross(CORE, POLE)); view({ f: CORE, r, u: POLE, th: 1.0 }, 1280, 720, 'sky_core.png', 4); } log('previews in', build);
}
