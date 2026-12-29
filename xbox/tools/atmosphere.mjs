// Offline bake of everything the planet shaders look up. Writes media/atmosphere.bin (big-endian) and build/atmosphere_*.png.
//   per world  scattering table (two DXN: sqrt(R/2) sqrt(G/2) | sqrt(B/2) view transmittance), 256x128, no mips.
//              left half: rays that hit the ground, x = view angle; right half: rays that pass above it, x = height. y = sun height at the point the light mostly comes from
//              sun table (DXT5A 256x4): how much sunlight reaches the ground, terminator included; colour comes from raising it to the world's extinction
//              detail normal DXN + detail tone DXT5A, 512, tileable, mean tone exactly .5
//   ring grain DXT5A 512, and the ring profile of media/ring.bin with the mips it lacks (or the prototype's formula if that file is missing)
// Run: node tools/atmosphere.mjs [-check]   (-check also measures the tables against brute-force integration)
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url';
const here = path.dirname(fileURLToPath(import.meta.url)), media = path.join(here, '../media'), build = path.join(here, '../build'); fs.mkdirSync(build, { recursive: true });
const t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1) + 's', ...a);
const sat = x => x < 0 ? 0 : x > 1 ? 1 : x, ss = (a, b, x) => { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }, mix = (a, b, t) => a + (b - a) * t;

// ---- the worlds. atm comes from scene.h so the two cannot drift apart
const scene = fs.readFileSync(path.join(here, '../src/scene.h'), 'utf8');
const ATM = [...scene.matchAll(/\{ \{[^}]*\}, [\d.]+f, \{[^}]*\}, \{[^}]*\}, \{([^}]*)\} \}/g)].map(m => m[1].split(',').map(parseFloat)); if (ATM.length !== 5) throw new Error('scene.h: atm not found');
const dusty = k => a => a.map(v => (1.35 - v) * k);                              // dust and haze swallow what they do not scatter
const W = [
  { H: .010, A: 14,    ext: dusty(1.0), sky: [.62, 1.20, 1.75], glow: [0, 0, 0] },
  { H: .012, A: 5.83,  ext: dusty(1.5), glow: [.055, .010, .001] },                 // lit from below by the lava
  { H: .011, A: 15.45, ext: a => a.map(v => v * .95), sky: [1.10, .80, .42], glow: [0, 0, 0], air: 1 },    // blue air takes blue out of the beam: red sunsets on the ground. The sky itself stays blue because light bounces in it more than once: sky = that, folded into one bounce
  { H: .004, A: 0,     ext: () => [1, 1, 1], glow: [0, 0, 0] },
  { H: .016, A: 6.25,  ext: dusty(1.2), sky: [.50, 1.60, 1.80], glow: [.050, .001, .0006] }].map((w, i) => ({ ...w, be: ATM[i].map(v => v * w.A), ext: w.ext(ATM[i]), sky: w.sky || w.ext(ATM[i]) }));
const TOP = 7;                                                                    // the air ends seven scale heights up

// ---- optical depth to the sun from height h (units: density x radii), blocked by the ground
const SH = 64, SM = 512, mOf = v => { const q = v * 2 - 1, a = .25; return q * a / (1 + a - Math.abs(q)); }, vOf = m => .5 + .5 * m * 1.25 / (Math.abs(m) + .25);
const sunTable = w => { const T = new Float32Array(SH * SM), Ra = 1 + TOP * w.H; for (let i = 0; i < SH; i++) for (let j = 0; j < SM; j++) { const r = 1 + TOP * w.H * i / (SH - 1), m = mOf(j / (SM - 1)), b = r * m, D = Math.sqrt(Math.max(0, Ra * Ra - r * r + b * b)) - b, N = 64; let od = 0;
    for (let k = 0; k < N; k++) { const s = D * (k + .5) / N, h = Math.sqrt(r * r + s * s + 2 * s * b) - 1; od += Math.exp(-Math.max(h, 0) / w.H) * D / N; }
    const low = m < 0 ? Math.sqrt(Math.max(0, r * r - b * b)) - 1 : 1; T[i * SM + j] = Math.exp(-Math.min(od, 4 * Math.sqrt(w.H)) * w.A) * (m < 0 ? ss(-1.6 * w.H, .8 * w.H, low) : 1); } return T; };   // soft edge: the sun is a disc and the shadow edge is lit by scattered light
const sunAt = (T, w, r, m) => { const x = sat((r - 1) / (TOP * w.H)) * (SH - 1), y = vOf(Math.max(-1, Math.min(1, m))) * (SM - 1), i = Math.min(SH - 2, x | 0), j = Math.min(SM - 2, y | 0), a = x - i, b = y - j; return mix(mix(T[i * SM + j], T[i * SM + j + 1], b), mix(T[(i + 1) * SM + j], T[(i + 1) * SM + j + 1], b), a); };
// ---- light scattered towards the eye along p + d s, s in [s0, s1], marching away from the eye. Phase and sun colour are applied in the shader
const scatter = (w, T, p, d, s0, s1, L, N) => { const S = [0, 0, 0], ds = (s1 - s0) / N; let od = 0;
  for (let i = 0; i < N; i++) { const s = s0 + ds * (i + .5), x = p[0] + d[0] * s, y = p[1] + d[1] * s, z = p[2] + d[2] * s, r = Math.hypot(x, y, z), h = r - 1, dn = Math.exp(-Math.max(h, 0) / w.H) * (1 - ss(5.5, 7, h / w.H)), m = (x * L[0] + y * L[1] + z * L[2]) / r, t = sunAt(T, w, r, m), tw = .035 * ss(-.32, .10, m); od += dn * ds;
    for (let c = 0; c < 3; c++) S[c] += dn * ds * w.be[c] * (Math.pow(t, w.sky[c]) + tw) * Math.exp(-w.be[c] * od * .7) + dn * ds * w.A * w.glow[c]; }
  return [S, od]; };
const airglow = (dm, m) => { const k = ss(.10, -.25, m); return [0, 1, 2].map(c => k * ([.30, .42, .10][c] * Math.exp(-(((dm - 1.0145) / .003) ** 2)) * .16 + [.42, .06, .03][c] * Math.exp(-(((dm - 1.034) / .010) ** 2)) * .05)); };
const TW = 256, TH = 128, K = .15, ndvOf = u => u * K / (1 + K - u), uOf = n => n * (1 + K) / (n + K);   // shaders use the same two curves
const reach = (w, ndv) => w.H / (ndv + Math.sqrt(Math.PI * w.H / 2));                                   // distance in front of the ground where most of the haze sits
const exact = (w, T, ndv, dm, m, az, N) => { const Ra = 1 + TOP * w.H;             // one ray. ndv: hits ground there; dm: passes at that radius. m: sun height at ground / tangent point, az: sun azimuth round the normal, 0 = across the view
  const q = Math.sqrt(1 - m * m), L = [q * Math.sin(az), m, q * Math.cos(az)];
  if (ndv !== null) { const d = [Math.sqrt(1 - ndv * ndv), -ndv, 0], far = -ndv + Math.sqrt(ndv * ndv + Ra * Ra - 1); return { ...pack(scatter(w, T, [0, 1, 0], d, -far, 0, L, N)), g: d[0] * L[0] + d[1] * L[1] }; }
  const s = Math.sqrt(Math.max(0, Ra * Ra - dm * dm)), r = pack(scatter(w, T, [0, dm, 0], [1, 0, 0], -s, s, L, N)); if (w.air) airglow(dm, m).forEach((v, c) => r.S[c] += v); return { ...r, g: L[0] }; };
const pack = ([S, od]) => ({ S, od });
const table = (w, T) => { const F = new Float32Array(TW * TH * 4); if (!w.A) { for (let i = 0; i < TW * TH; i++) F[i * 4 + 3] = 1; return F; }
  for (let y = 0; y < TH; y++) for (let x = 0; x < TW; x++) { const me = mOf(y / (TH - 1)), half = TW / 2, hit = x < half; let r;
    if (hit) { const ndv = Math.max(1e-4, ndvOf(x / (half - 1))), m = Math.max(-1, Math.min(1, me / (1 + reach(w, ndv) * ndv))); r = exact(w, T, ndv, 0, m, 0, 40); }
    else { const h = (x - half) / (half - 1); r = exact(w, T, null, 1 + h * TOP * w.H, me, 0, 48); }
    for (let c = 0; c < 3; c++) F[(y * TW + x) * 4 + c] = Math.sqrt(sat(r.S[c] / 2)); F[(y * TW + x) * 4 + 3] = Math.exp(-r.od * w.A * .45); } return F; };

// ---- block encoders and file blocks (same layout as tools/bake.mjs)
const bc4 = (v, o, b) => { let hi = 0, lo = 255; for (const q of v) { if (q > hi) hi = q; if (q < lo) lo = q; } b[o] = hi; b[o + 1] = lo; b.fill(0, o + 2, o + 8); if (hi === lo) return; let acc = 0, n = 0, p = o + 2; for (let i = 0; i < 16; i++) { const t = Math.round((v[i] - lo) / (hi - lo) * 7), k = t === 7 ? 0 : t === 0 ? 1 : 8 - t; acc |= k << n; n += 3; while (n >= 8) { b[p++] = acc & 255; acc >>>= 8; n -= 8; } } };
const u8 = v => Math.round(sat(v) * 255), u32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeUInt32BE(x >>> 0, i * 4)); return b; }, f32 = v => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeFloatBE(x, i * 4)); return b; };
const enc4 = (w, h, planes) => { const bw = Math.max(1, w + 3 >> 2), bh = Math.max(1, h + 3 >> 2), o = Buffer.alloc(bw * bh * 8 * planes.length), q = new Array(16); for (let y = 0; y < bh; y++) for (let x = 0; x < bw; x++) planes.forEach((f, p) => { for (let i = 0; i < 16; i++) q[i] = u8(f[Math.min(h - 1, y * 4 + (i >> 2)) * w + Math.min(w - 1, x * 4 + (i & 3))]); bc4(q, (y * bw + x) * 8 * planes.length + p * 8, o); }); return o; };
const block = (kind, w, h, levels) => { const d = levels.map(b => Buffer.from(b).swap16()); return Buffer.concat([u32(kind, h << 16 | w, levels.length, d.reduce((a, b) => a + b.length, 0)), ...d]); };
const half = (s, w, h) => { const a = Math.max(1, w >> 1), b = Math.max(1, h >> 1), o = new Float32Array(a * b), dx = w > 1 ? 1 : 0, dy = h > 1 ? w : 0; for (let y = 0; y < b; y++) for (let x = 0; x < a; x++) { const i = (h > 1 ? y * 2 : 0) * w + (w > 1 ? x * 2 : 0); o[y * a + x] = (s[i] + s[i + dx] + s[i + dy] + s[i + dx + dy]) / 4; } return o; };
const chain = (planes, n) => { const out = []; for (let s = n; ; s >>= 1) { out.push(enc4(s, s, planes)); if (s === 1) break; planes = planes.map(p => half(p, s, s)); } return out; };
const png = (w, h, px, file) => { const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) px.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3); const ch = (t, d) => { const y = Buffer.concat([Buffer.from(t), d]); return Buffer.concat([u32(d.length), y, u32(zlib.crc32 ? zlib.crc32(y) : crc(y))]); }; fs.writeFileSync(path.join(build, file), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), ch('IHDR', Buffer.concat([u32(w, h), Buffer.from([8, 2, 0, 0, 0])])), ch('IDAT', zlib.deflateSync(raw)), ch('IEND', Buffer.alloc(0))])); };
const crc = b => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; } return ~c >>> 0; };
const un4 = (b, w, h, stride, off) => { const o = new Float32Array(w * h), bw = Math.max(1, w + 3 >> 2); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const p = ((y >> 2) * bw + (x >> 2)) * stride + off, i = (y & 3) * 4 + (x & 3), hi = b[p], lo = b[p + 1], bit = i * 3, k = (b[p + 2 + (bit >> 3)] | (p + 3 + (bit >> 3) < b.length ? b[p + 3 + (bit >> 3)] << 8 : 0)) >> (bit & 7) & 7; o[y * w + x] = (k === 0 ? hi : k === 1 ? lo : hi > lo ? ((8 - k) * hi + (k - 1) * lo) / 7 : hi) / 255; } return o; };

// ---- tileable detail, one recipe per world
const N = 512, NN = N * N, hash = (x, y, s) => { let k = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(s, 2147483647 - 1640531) | 0; k = Math.imul(k ^ k >>> 13, 1274126177); k = Math.imul(k ^ k >>> 15, 1103515245); return ((k ^ k >>> 16) >>> 0) / 4294967296; };
const noise = (x, y, px, py, s) => { const i = Math.floor(x), j = Math.floor(y); let a = x - i, b = y - j; a = a * a * a * (a * (a * 6 - 15) + 10); b = b * b * b * (b * (b * 6 - 15) + 10); const u = q => ((q % px) + px) % px, v = q => ((q % py) + py) % py; return mix(mix(hash(u(i), v(j), s), hash(u(i + 1), v(j), s), a), mix(hash(u(i), v(j + 1), s), hash(u(i + 1), v(j + 1), s), a), b); };
const fbm = (u, v, fx, fy, o, s, rid) => { let r = 0, a = .5, n = 0; for (let k = 0; k < o; k++) { let q = noise(u * fx, v * fy, fx, fy, s + k); if (rid) { q = 1 - Math.abs(q * 2 - 1); q *= q; } r += a * q; n += a; fx *= 2; fy *= 2; a *= .55; } return r / n; };
const cell = (u, v, f, s) => { const x = u * f, y = v * f, i = Math.floor(x), j = Math.floor(y); let a = 9, b = 9; for (let q = -1; q <= 1; q++) for (let p = -1; p <= 1; p++) { const X = ((i + p) % f + f) % f, Y = ((j + q) % f + f) % f, d = Math.hypot(i + p + hash(X, Y, s) - x, j + q + hash(X, Y, s + 9) - y); if (d < a) { b = a; a = d; } else if (d < b) b = d; } return b - a; };
const pits = (H, count, r0, r1, depth, seed) => { for (let k = 0; k < count; k++) { const cx = hash(k, 1, seed) * N, cy = hash(k, 2, seed) * N, R = r0 + (r1 - r0) * hash(k, 3, seed) ** 5, e = Math.ceil(R * 1.8), old = .35 + .65 * hash(k, 4, seed); for (let y = -e; y <= e; y++) for (let x = -e; x <= e; x++) { const X = Math.floor(cx) + x, Y = Math.floor(cy) + y, d = Math.hypot(X + .5 - cx, Y + .5 - cy) / R; if (d > 1.8) continue; H[((Y % N + N) % N) * N + (X % N + N) % N] += depth * R * old * ((d < 1 ? -(1 - d * d) * .55 : 0) + .24 * Math.exp(-(((d - 1) * 4.5) ** 2))); } } };
const height = [
  (u, v) => { const w = fbm(u, v, 4, 4, 3, 5) - .5; return 2.2 * fbm(u + w * .05, v + w * .06, 5, 26, 5, 11) + 1.2 * fbm(u, v + w * .05, 9, 60, 3, 31, 1); },   // drawn-out wisps
  (u, v) => { const w = fbm(u, v, 5, 5, 4, 3) - .5, c = cell(u + w * .10, v + w * .08, 13, 7), d = cell(u - w * .05, v + w * .06, 37, 8); return 9 * ss(0, .16, c) + 4 * ss(0, .20, d) + 9 * fbm(u, v, 12, 12, 6, 21) + 6 * fbm(u, v, 9, 9, 5, 41, 1); },   // cracked crust
  (u, v) => 13 * fbm(u, v, 7, 7, 7, 3, 1) + 6 * fbm(u, v, 24, 24, 5, 13),                                                  // eroded ridges
  (u, v) => 8 * fbm(u, v, 8, 8, 7, 17) + 2.5 * fbm(u, v, 64, 64, 3, 23),                                                 // regolith, craters stamped below
  (u, v) => { const w = fbm(u, v, 6, 6, 4, 2) - .5, c = cell(u + w * .09, v - w * .09, 17, 5), d = cell(u, v, 53, 6); return 11 * Math.sqrt(sat(c * 1.6)) + 3.5 * Math.sqrt(sat(d * 1.6)) + 6 * fbm(u, v, 10, 10, 6, 9, 1); }];   // puckered skin
const flat = (H, r) => { let a = H; for (let p = 0; p < 2; p++) for (const [dx, dy] of [[1, 0], [0, 1]]) { const o = new Float32Array(NN); for (let k = 0; k < N; k++) { const at = i => { i = (i % N + N) % N; return dx ? k * N + i : i * N + k; }; let s = 0; for (let i = -r; i <= r; i++) s += a[at(i)]; for (let i = 0; i < N; i++) { o[at(i)] = s / (2 * r + 1); s += a[at(i + r + 1)] - a[at(i - r)]; } } a = o; } return a; };
const finish = (T, spread) => { let m = 0, v = 0; for (const x of T) m += x / NN; for (const x of T) v += (x - m) ** 2 / NN; const k = spread / Math.sqrt(v); let e = 0; for (let i = 0; i < NN; i++) { T[i] = .5 + (T[i] - m) * k; T[i] = sat(T[i]); e += T[i] / NN; } for (let i = 0; i < NN; i++) T[i] = sat(T[i] + .5 - e); return T; };
const detail = w => { let H = new Float32Array(NN); for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) H[y * N + x] = height[w]((x + .5) / N, (y + .5) / N); if (w === 3) { pits(H, 900, 2, 26, 1, 5); pits(H, 5000, 1.2, 5, 1, 6); }
  const low = flat(H, 40); for (let i = 0; i < NN; i++) H[i] -= low[i];           // no large shapes, or the tiling would show
  const near = flat(H, 3), X = new Float32Array(NN), Y = new Float32Array(NN), T = new Float32Array(NN); let rms = 0;
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const i = y * N + x, dx = (H[y * N + (x + 1) % N] - H[y * N + (x + N - 1) % N]) / 2, dy = (H[(y + 1) % N * N + x] - H[(y + N - 1) % N * N + x]) / 2; X[i] = -dx; Y[i] = -dy; rms += dx * dx + dy * dy; T[i] = (H[i] - near[i]) * 1.4 + H[i] * .30 + 1.2 * (fbm(x / N, y / N, 16, 16, 4, 77) - .5) * 4; }
  const k = [.16, .42, .42, .42, .42][w] / Math.sqrt(rms / NN); for (let i = 0; i < NN; i++) { const l = 1 / Math.hypot(X[i] * k, Y[i] * k, 1); X[i] = X[i] * k * l * .5 + .5; Y[i] = Y[i] * k * l * .5 + .5; }
  return { X, Y, T: finish(T, .17) }; };

// ---- ring profile with mips
const vn1 = x => { const i = Math.floor(x); let a = x - i; a = a * a * a * (a * (a * 6 - 15) + 10); return mix(hash(i, 1, 1), hash(i + 1, 1, 1), a); };
const ringRows = () => { const file = path.join(media, 'ring.bin'), n = 2048, px = [0, 1, 2, 3].map(() => new Float32Array(n));
  if (fs.existsSync(file)) { const b = fs.readFileSync(file); if (b.readUInt32BE(0) !== 3 || (b.readUInt32BE(4) & 0xffff) !== n) throw new Error('ring.bin: unexpected header'); const d = Buffer.from(b.subarray(16, 16 + b.readUInt32BE(12))).swap16(), A = un4(d, n, 4, 16, 0);
    for (let x = 0; x < n; x++) { const o = (x >> 2) * 16 + 8, c = [d.readUInt16LE(o), d.readUInt16LE(o + 2)], q = c.map(v => [(v >> 11) / 31, (v >> 5 & 63) / 63, (v & 31) / 31]); for (let y = 0; y < 4; y++) { const k = d[o + 4 + y] >> (x & 3) * 2 & 3; for (let i = 0; i < 3; i++) px[i][x] += (k === 0 ? q[0][i] : k === 1 ? q[1][i] : k === 2 ? (2 * q[0][i] + q[1][i]) / 3 : (q[0][i] + 2 * q[1][i]) / 3) / 4; px[3][x] += A[y * n + x] / 4; } } log('ring profile from media/ring.bin'); }
  else { for (let x = 0; x < n; x++) { const r = 1.32 + 1.03 * (x + .5) / n, a = vn1(r * 34) * .6 + vn1(r * 120 + 77) * .4; px[3][x] = ss(1.32, 1.42, r) * ss(2.35, 2.2, r) * ss(.22, .75, a) * (1 - .85 * ss(.02, 0, Math.abs(r - 1.86))); const t = .85 + .3 * vn1(r * 60 + 9); [.60, .47, .36].forEach((v, i) => px[i][x] = v * t); } log('ring profile from the prototype formula: media/ring.bin is missing'); } return px; };
const RH = 32;                                                                     // tall enough that the base level stays out of the packed mip tail, which loadTexture cannot place at level 0
const enc5 = (n, h, p) => { const bw = Math.max(1, n + 3 >> 2), o = Buffer.alloc(bw * 16); for (let x = 0; x < bw; x++) { const at = (f, i) => f[Math.min(n - 1, x * 4 + (i & 3))], q = [...Array(16).keys()]; bc4(q.map(i => u8(at(p[3], i))), x * 16, o); const cs = [0, 1, 2, 3].map(i => [at(p[0], i), at(p[1], i), at(p[2], i)]), lum = cs.map(c => c[0] + c[1] + c[2]), hi = cs[lum.indexOf(Math.max(...lum))], lo = cs[lum.indexOf(Math.min(...lum))], to = c => Math.round(sat(c[0]) * 31) << 11 | Math.round(sat(c[1]) * 63) << 5 | Math.round(sat(c[2]) * 31); const A = to(hi), B = to(lo), sp = Math.max(...lum) - Math.min(...lum); o.writeUInt16LE(Math.max(A, B), x * 16 + 8); o.writeUInt16LE(Math.min(A, B), x * 16 + 10); let row = 0; if (A !== B) for (let i = 0; i < 4; i++) { let t = (lum[i] - Math.min(...lum)) / sp; if (A < B) t = 1 - t; row |= [1, 3, 2, 0][Math.round(t * 3)] << i * 2; } for (let y = 0; y < 4; y++) o[x * 16 + 12 + y] = row; } return Buffer.concat(Array(Math.max(1, h >> 2)).fill(o)); };

// ================================================================ bake
const parts = [u32(5), ...W.map(w => f32([w.H, w.A, ...w.ext, TOP]))], stats = [];
W.forEach((w, i) => {
  const T = sunTable(w), F = table(w, T), ch = [0, 1, 2, 3].map(c => F.filter((_, k) => k % 4 === c)); w.T = T; w.F = F;
  const rg = enc4(TW, TH, [ch[0], ch[1]]), ba = enc4(TW, TH, [ch[2], ch[3]]); parts.push(block(1, TW, TH, [rg]), block(1, TW, TH, [ba])); w.dec = [un4(rg, TW, TH, 16, 0), un4(rg, TW, TH, 16, 8), un4(ba, TW, TH, 16, 0), un4(ba, TW, TH, 16, 8)];
  const sun = new Float32Array(256 * 4); for (let x = 0; x < 256; x++) { const m = mOf(x / 255), v = w.A ? Math.pow(sunAt(T, w, 1, Math.max(m, 0)), .8) * ss(-.15, .09, m) : ss(-.012, .022, m); for (let y = 0; y < 4; y++) sun[y * 256 + x] = v; } parts.push(block(2, 256, 4, [enc4(256, 4, [sun])])); w.sun = sun;
  const d = detail(i); parts.push(block(1, N, N, chain([d.X, d.Y], N)), block(2, N, N, chain([d.T], N)));
  { const px = Buffer.alloc(NN * 6); for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const k = y * N + x, l = sat((-(d.X[k] - .5) * 2 * .7 - (d.Y[k] - .5) * 2 * .5 + .55)); for (let c = 0; c < 3; c++) { px[(y * N * 2 + x) * 3 + c] = u8(d.T[k]); px[(y * N * 2 + x + N) * 3 + c] = u8(l); } } png(N * 2, N, px, `atmosphere_detail${i}.png`); }
  log('world', i, 'baked');
});
{ const g = new Float32Array(NN); for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const u = x / N, v = y / N; g[y * N + x] = fbm(u, v, 40, 40, 4, 51) + .55 * noise(u * 22, v * 22, 22, 22, 61) + .35 * hash(x, y, 3); } parts.push(block(2, N, N, chain([finish(g, .20)], N))); }
{ let p = ringRows(), n = 2048, h = RH; const lv = []; for (;; n >>= 1, h = Math.max(1, h >> 1)) { lv.push(enc5(n, h, p)); if (n === 1) break; p = p.map(q => half(q, n, 1)); } parts.push(block(3, 2048, RH, lv)); }
fs.writeFileSync(path.join(media, 'atmosphere.bin'), Buffer.concat(parts)); log('atmosphere.bin', (fs.statSync(path.join(media, 'atmosphere.bin')).size / 1048576).toFixed(2), 'MB');
// preview: the decoded tables, one row per world, left ground, right limb, squared back and shown in gamma
{ const px = Buffer.alloc(TW * 2 * TH * 5 * 3); W.forEach((w, i) => { for (let y = 0; y < TH; y++) for (let x = 0; x < TW; x++) for (let c = 0; c < 3; c++) { const k = y * TW + x, o = ((i * TH + TH - 1 - y) * TW * 2 + x) * 3 + c; px[o] = u8(Math.pow(w.dec[c][k] ** 2 * 1.2, 1 / 2.2)); px[o + TW * 3] = c ? u8(w.sun[y > 110 ? 0 : x] ** w.ext[c]) : u8(w.dec[3][k]); } }); png(TW * 2, TH * 5, px, 'atmosphere_tables.png'); }
if (process.argv.includes('-check')) {                                            // random rays: table with the shader's arithmetic against 400-step integration
  const look = (w, c, x, y) => { x = Math.max(0, Math.min(TW - 1.001, x)); y = Math.max(0, Math.min(TH - 1.001, y)); const i = x | 0, j = y | 0, a = x - i, b = y - j, f = w.dec[c], q = (u, v) => f[v * TW + u]; return mix(mix(q(i, j), q(i + 1, j), a), mix(q(i, j + 1), q(i + 1, j + 1), a), b); };
  W.forEach((w, i) => { if (!w.A) return; for (const limb of [0, 1]) { let e2 = 0, s2 = 0, worst = 0, at; const n = 1500; for (let k = 0; k < n; k++) { const m = -.4 + 1.3 * hash(k, 1, 99), az = (hash(k, 2, 99) - .5) * Math.PI, p = hash(k, 3, 99); let r, me, x;
      if (limb) { const dm = 1 + p * 4 * w.H; r = exact(w, w.T, null, dm, m, az, 400); me = m; x = TW / 2 + (dm - 1) / (TOP * w.H) * (TW / 2 - 1); } else { const ndv = Math.min(1, p * p + .003); r = exact(w, w.T, ndv, 0, m, az, 400); me = m - reach(w, ndv) * r.g; x = uOf(ndv) * (TW / 2 - 1); }
      const y = vOf(Math.max(-1, Math.min(1, me))) * (TH - 1); for (let c = 0; c < 3; c++) { const v = look(w, c, x, y) ** 2 * 2, d = Math.abs(v - r.S[c]); e2 += d * d; s2 += r.S[c] ** 2; if (d > worst) { worst = d; at = [m, az, p, v, r.S[c]].map(q => q.toFixed(2)); } } }
    log(`world ${i} ${limb ? 'limb  ' : 'ground'} rms error ${(100 * Math.sqrt(e2 / s2)).toFixed(1)}% of rms signal, worst ${worst.toFixed(3)} at m az p table exact =`, at.join(' ')); } }); }
