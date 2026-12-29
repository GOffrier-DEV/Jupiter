// Offline bake for the battle's effects. node tools/fx.mjs [mesh] [tex] [force]   (no argument: both; simulations are cached in build/fx)
//   media/fx_mesh.bin  jagged scrap shapes, random paths for scrap and grit, points on the hulls where hits land
//   media/fx_tex.bin   dust thrown from a break and from a hit (ballistic, light from six sides), burning gas (ballistic too), jet streaks
// Nothing in the dust feels drag or gravity: every grain keeps the velocity it was born with, so the cloud only stretches and thins.
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url'; import { Worker, isMainThread, workerData, parentPort } from 'worker_threads';
const here = path.dirname(fileURLToPath(import.meta.url)), media = path.join(here, '../media'), build = path.join(here, '../build/fx');
const rng = s => () => { s |= 0; s = s + 0x6D2B79F5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
const sat = v => v < 0 ? 0 : v > 1 ? 1 : v, ss = (a, b, x) => { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }, mix = (a, b, t) => a + (b - a) * t;
const add = (a, b) => a.map((v, i) => v + b[i]), sub = (a, b) => a.map((v, i) => v - b[i]), mul = (a, s) => a.map(v => v * s), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], nrm = a => mul(a, 1 / (Math.hypot(...a) || 1));
const ball = r => { let d; do d = [r() * 2 - 1, r() * 2 - 1, r() * 2 - 1]; while (Math.hypot(...d) > 1 || Math.hypot(...d) < .01); return nrm(d); }, gauss = r => Math.sqrt(-2 * Math.log(r() + 1e-9)) * Math.cos(6.2831853 * r());
const h3 = (x, y, z) => { let h = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(z, 2147483647 - 61) | 0; h = Math.imul(h ^ h >>> 13, 1274126177); return ((h ^ h >>> 16) >>> 0) / 4294967296; };
const vn = (x, y, z, px = 1e9, py = 1e9) => { const i = Math.floor(x), j = Math.floor(y), k = Math.floor(z), f = v => v * v * (3 - 2 * v), a = f(x - i), b = f(y - j), c = f(z - k), m = (v, p) => ((v % p) + p) % p, H = (q, w, e) => h3(m(i + q, px), m(j + w, py), k + e); return mix(mix(mix(H(0, 0, 0), H(1, 0, 0), a), mix(H(0, 1, 0), H(1, 1, 0), a), b), mix(mix(H(0, 0, 1), H(1, 0, 1), a), mix(H(0, 1, 1), H(1, 1, 1), a), b), c); };

// ================================================================ simulations (worker side)
const DN = 256, DF = 4, FN = 128, FF = 8;                                  // dust cell size, cells per side; fire the same
function dust(kind, part) {                                                 // part 0 or 1: which half of the 16 frames
  const r = rng(kind ? 77 : 41), hit = kind === 1, nz = 96, G = new Float32Array(DN * DN * nz), H = new Float32Array(DN * DN * nz), MAX = 1400000, P = new Float32Array(MAX * 3), V = new Float32Array(MAX * 3), W = new Float32Array(MAX); let n = 0;
  const grain = (x, y, z, w, p) => { if (n >= MAX) return; V[n * 3] = x; V[n * 3 + 1] = y; V[n * 3 + 2] = z; P[n * 3] = p[0] + x * .05; P[n * 3 + 1] = p[1] + y * .05; P[n * 3 + 2] = p[2] + z * .05; W[n++] = w; };
  // Ejecta leaves in fingers: a direction, sheets strung out along it by speed, shreds of those, then grains. Each finger starts at its own spot on the wound
  const F = hit ? 60 : 84;
  for (let f = 0; f < F; f++) {
    let d = ball(r); if (hit) { d[1] = Math.abs(d[1]) * 1.4 + .16; d = nrm(d); } else { d[0] *= .60; d = nrm(d); }
    const top = f < 9 ? .75 + .25 * r() : .22 + .55 * Math.pow(r(), 1.2), wide = .012 + .05 * r() * r(), heavy = .3 + 2.2 * r() * r(), clumps = 10 + r() * 14 | 0, p = hit ? [gauss(r) * .05, 0, gauss(r) * .05] : [gauss(r) * .10, d[1] * .07 + gauss(r) * .02, d[2] * .07 + gauss(r) * .02];
    const u = nrm(cross(d, ball(r)));
    for (let c = 0; c < clumps; c++) {
      const s = top * Math.pow((c + r()) / clumps, 1.15), cv = add(mul(d, s), mul(u, wide * gauss(r) * (.5 + s * 1.5))), cs = (.008 + .045 * r() * r()) * (.4 + s), m = 1 + r() * 5 | 0;
      for (let q = 0; q < m; q++) {
        const e = ball(r), sv = add(cv, mul(e, cs * 2.2 * r())), w = heavy * (.10 + 1.1 * r() * r()), t = nrm(cross(d, ball(r))), k = 200 + 900 * r() * r() | 0, thin = cs * (.12 + .5 * r()), broad = cs * (.5 + .9 * r()), long = cs * (1.2 + 5 * r() * r());
        for (let i = 0; i < k; i++) { const a = gauss(r) * thin, b = gauss(r) * broad, l = gauss(r) * long; grain(sv[0] + e[0] * a + t[0] * b + d[0] * l, sv[1] + e[1] * a + t[1] * b + d[1] * l, sv[2] + e[2] * a + t[2] * b + d[2] * l, w, p); }
      }
    }
  }
  const fingers = n; for (let i = 0; i < 260000; i++) { const d = ball(r); if (hit) d[1] = Math.abs(d[1]); else d[0] *= .6; const k = ss(.35, .7, vn(d[0] * 3.5 + 9, d[1] * 3.5 + 9, d[2] * 3.5 + 9)) * (.4 + .6 * vn(d[0] * 9 + 9, d[1] * 9 + 9, d[2] * 9 + 9)), s = (.12 + .5 * k) * Math.pow(r(), .5); grain(d[0] * s, d[1] * s, d[2] * s, .25 + .55 * k, hit ? [0, 0, 0] : [gauss(r) * .09, d[1] * .06, d[2] * .06]); }   // the finest dust in between
  const out = [];
  for (let fr = part * 8; fr < part * 8 + 8; fr++) {
    const tau = .03 + .97 * Math.pow(fr / 15, 1.35), E = .13 + tau * .95; G.fill(0); const dil = .40 * Math.pow(.17 / E, 1.05);   // softer than the true inverse square; the shader does the rest
    for (let i = 0; i < n; i++) {
      const x = (P[i * 3] + V[i * 3] * tau) / E, y0 = (P[i * 3 + 1] + V[i * 3 + 1] * tau) / E, y = hit ? y0 * 1.25 - .86 : y0, z = (P[i * 3 + 2] + V[i * 3 + 2] * tau) / E;
      const X = (x * .5 + .5) * DN - .5, Y = (.5 - y * .5) * DN - .5, Z = (z * .5 + .5) * nz - .5, a = Math.floor(X), b = Math.floor(Y), c = Math.floor(Z); if (a < 3 || b < 3 || c < 1 || a > DN - 5 || b > DN - 5 || c > nz - 3) continue;
      const u = X - a, w = Y - b, q = Z - c, m = W[i] * dil * (hit && y0 < 0 ? .2 : 1); for (let k = 0; k < 8; k++) G[((c + (k >> 2)) * DN + b + (k >> 1 & 1)) * DN + a + (k & 1)] += m * ((k & 1) ? u : 1 - u) * ((k >> 1 & 1) ? w : 1 - w) * ((k >> 2) ? q : 1 - q);
    }
    { const N2 = DN * DN, soft = (A, B, s) => { for (let o = s; o < A.length - s; o++) B[o] = A[o] * .5 + (A[o - s] + A[o + s]) * .25; }; const raw = G.slice(); soft(G, H, 1); soft(H, G, DN); soft(G, H, N2); for (let o = 0; o < G.length; o++) G[o] = H[o] * .8 + raw[o] * .2; }
    const K = 1.0, N2 = DN * DN, img = new Float32Array(N2 * 7), L = new Float32Array(N2 * nz), U = new Float32Array(N2 * nz), tx = new Float32Array(nz * DN), ty = new Float32Array(nz * DN), AX = K * .55, AZ = K * .55 * DN / nz;
    // optical depth towards each side. x and y sweeps are stored; z runs along with the camera ray
    for (let z = 0; z < nz; z++) { for (let y = 0; y < DN; y++) { let s = 0; const o = (z * DN + y) * DN; for (let x = 0; x < DN; x++) { L[o + x] = s; s += G[o + x]; } tx[z * DN + y] = s; } for (let x = 0; x < DN; x++) { let s = 0; for (let y = 0; y < DN; y++) { const o = (z * DN + y) * DN + x; U[o] = s; s += G[o]; } ty[z * DN + x] = s; } }
    for (let y = 0; y < DN; y++) for (let x = 0; x < DN; x++) {
      let tot = 0; for (let z = 0; z < nz; z++) tot += G[(z * DN + y) * DN + x]; if (tot < 1e-5) continue; let s = 0, A = 0; const l = [0, 0, 0, 0, 0, 0];
      for (let z = nz - 1; z >= 0; z--) { const o = (z * DN + y) * DN + x, g = G[o]; if (g > 0) { const a = Math.exp(-K * .5 * s) * (1 - Math.exp(-K * .5 * g)), i = L[o] + g * .5, u = U[o] + g * .5; A += a; l[0] += a * Math.exp(-AX * (tx[z * DN + y] - i)); l[1] += a * Math.exp(-AX * u); l[2] += a * Math.exp(-AZ * (s + g * .5)); l[3] += a * Math.exp(-AX * i); l[4] += a * Math.exp(-AX * (ty[z * DN + x] - u)); l[5] += a * Math.exp(-AZ * (tot - s - g * .5)); s += g; } }
      const k = y * DN + x, ex = Math.min(x, y, DN - 1 - x, DN - 1 - y); img[k * 7 + 6] = A * ss(2, 14, ex); for (let i = 0; i < 6; i++) img[k * 7 + i] = A > 1e-4 ? l[i] / A : .5;
    }
    out.push(img);
  }
  return out;
}
// Gas burning as it escapes into nothing. Torn tongues leave the hole, fly straight, stretch and go out; there is no air to roll them into a ball
function fire(seed) {
  const r = rng(900 + seed), N = FN, nz = 64, C = new Float32Array(N * N * nz), T = new Float32Array(N * N * nz), tongues = [];
  const holes = Array.from({ length: 7 }, (_, i) => ({ x: gauss(r) * .16, z: gauss(r) * .14, d: nrm([gauss(r) * .30 + (i - 3) * .17, 1, gauss(r) * .45]) }));
  for (let i = 0; i < 96; i++) { const h = holes[r() * 7 | 0], k = r(), d = nrm(add(h.d, mul(ball(r), .22))), v = .5 + 2.6 * Math.pow(r(), 1.6); tongues.push({ t: i < 26 ? r() * .02 : .40 * Math.pow(r(), 1.5), p: [h.x + gauss(r) * .03, 0, h.z + gauss(r) * .03], d, v, u: nrm(cross(d, ball(r))), k: .35 + 1.1 * r() * r(), life: .09 + .26 * r() * r() + .05 * k, thin: .010 + .018 * r(), wide: .022 + .045 * r(), s: i, bend: gauss(r) }); }
  const out = [];
  for (let f = 0; f < FF * FF; f++) {
    const now = f / 63 * .82 + .012; C.fill(0); T.fill(0);
    for (const s of tongues) {
      const a = now - s.t; if (a <= 0 || a > s.life * 2.6) continue; const g = rng(s.s * 7 + 1), hot = Math.exp(-Math.pow(a / s.life, 1.6)), d = s.d, e = cross(d, s.u), thin = s.thin + a * .05, wide = s.wide + a * .22, long = .03 + a * .42 * s.v, n = 5200, w = s.k * .34 / (1 + a * a * 40) * (1 - ss(s.life * 1.5, s.life * 2.6, a));
      for (let i = 0; i < n; i++) {
        const D = g() * 2 - 1, A = gauss(g) * (.35 + .65 * (1 - D * D)), m = vn(A * 1.7 + s.s * 3, D * 3.1 + 9, s.s) * .6 + vn(A * 4.5 + s.s * 3, D * 8 + 9, s.s + .5) * .4, m2 = ss(.36, .62, m); if (m2 <= 0) { g(); g(); continue; }
        const B = gauss(g) * .7 + 1.6 * s.bend * Math.sin(A * 1.3 + D * 2.2 + s.s) + 2.2 * (m - .5), al = s.v * a + D * long, X = s.p[0] + d[0] * al + s.u[0] * B * thin + e[0] * A * wide, Y = s.p[1] + d[1] * al + s.u[1] * B * thin + e[1] * A * wide, Z = s.p[2] + d[2] * al + s.u[2] * B * thin + e[2] * A * wide; if (Y < -.02) { g(); continue; }
        const x = (X * .80 * .5 + .5) * N - .5, y = (1 - (Y * .80 + .10) * .5) * N - .5, z = (Z * .80 * .5 + .5) * nz - .5, a0 = Math.floor(x), b0 = Math.floor(y), c0 = Math.floor(z); if (a0 < 2 || b0 < 2 || c0 < 1 || a0 > N - 4 || b0 > N - 3 || c0 > nz - 3) { g(); continue; } const u = x - a0, v = y - b0, q = z - c0, h = hot * (.45 + .75 * m2) * (.8 + .4 * g());
        for (let k = 0; k < 8; k++) { const o = ((c0 + (k >> 2)) * N + b0 + (k >> 1 & 1)) * N + a0 + (k & 1), M = w * m2 * .055 * ((k & 1) ? u : 1 - u) * ((k >> 1 & 1) ? v : 1 - v) * ((k >> 2) ? q : 1 - q); C[o] += M; T[o] += M * h; }
      }
    }
    for (const A of [C, T]) { const B = new Float32Array(A.length); for (const s of [1, N]) { for (let o = s; o < A.length - s; o++) B[o] = A[o] * .6 + (A[o - s] + A[o + s]) * .2; A.set(B); } }
    const img = new Float32Array(N * N * 4);
    for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { let s = 0, h = 0, a = 0, l0 = 0, l1 = 0; for (let z = nz - 1; z >= 0; z--) { const o = (z * N + y) * N + x, c = C[o]; if (c < 1e-4) continue; const da = Math.exp(-s) * (1 - Math.exp(-c)), g = T[o] / c; let sh = 0; for (let q = 1; q < 10 && x + q * 2 < N; q++) sh += C[o + q * 2]; a += da; h += da * g * g; l0 += da * Math.exp(-sh * 1.2); l1 += da * Math.exp(-s * .8); s += c; } const k = (y * N + x) * 4, ed = ss(1, 9, Math.min(x, y, N - 1 - x, N - 1 - y + 6)); img[k] = a * ed; img[k + 1] = a > 1e-4 ? l0 / a : .5; img[k + 2] = a > 1e-4 ? l1 / a : .5; img[k + 3] = Math.sqrt(sat(h * 1.15 * ed)); }
    out.push(img);
  }
  return out;
}
if (!isMainThread) { const [fn, a, b] = workerData, o = fn === 'dust' ? dust(a, b) : fire(a); parentPort.postMessage(o); }
else await main();

async function main() {
  const t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1) + 's', ...a), arg = process.argv.slice(2), all = !arg.includes('mesh') && !arg.includes('tex'); fs.mkdirSync(build, { recursive: true });
  const u32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeUInt32BE(x >>> 0, i * 4)); return b; }, f32 = v => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeFloatBE(x, i * 4)); return b; };
  const png = (w, h, px, file) => { const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) px.copy(raw, y * (w * 3 + 1) + 1, y * w * 3, (y + 1) * w * 3); const ch = (t, d) => { const y = Buffer.concat([Buffer.from(t), d]); return Buffer.concat([u32(d.length), y, u32(zlib.crc32(y))]); }; fs.writeFileSync(path.join(build, file), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), ch('IHDR', Buffer.concat([u32(w, h), Buffer.from([8, 2, 0, 0, 0])])), ch('IDAT', zlib.deflateSync(raw)), ch('IEND', Buffer.alloc(0))])); };
  if (all || arg.includes('mesh')) mesh(log, u32, f32);
  if (all || arg.includes('tex')) await tex(log, u32, png, arg.includes('force'));
}

// ================================================================ textures
async function tex(log, u32, png, force) {
  const run = (...a) => { const f = path.join(build, a.join('_') + '.raw'); if (!force && fs.existsSync(f)) return Promise.resolve(split(fs.readFileSync(f), a)); return new Promise((ok, no) => { const w = new Worker(fileURLToPath(import.meta.url), { workerData: a }); w.on('message', o => { fs.writeFileSync(f, Buffer.concat(o.map(x => Buffer.from(x.buffer)))); log('simulated', a.join(' ')); ok(o); }); w.on('error', no); }); };
  const split = (b, a) => { const n = a[0] === 'dust' ? DN * DN * 7 : FN * FN * 4, F = new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)), o = []; for (let i = 0; i < F.length; i += n) o.push(F.subarray(i, i + n)); return o; };
  const jobs = [['fire', 0], ['dust', 0, 0], ['dust', 0, 1], ['dust', 1, 0], ['dust', 1, 1]], res = []; let next = 0; await Promise.all([0, 1, 2].map(async () => { while (next < jobs.length) { const i = next++; res[i] = await run(...jobs[i]); } }));
  const u8 = v => Math.round(sat(v) * 255);
  const bc4 = (v, o, b) => { let hi = 0, lo = 255; for (const q of v) { if (q > hi) hi = q; if (q < lo) lo = q; } b[o] = hi; b[o + 1] = lo; if (hi === lo) { b.fill(0, o + 2, o + 8); return; } let bits = 0n; for (let i = 0; i < 16; i++) { const t = Math.round((v[i] - lo) / (hi - lo) * 7), k = t === 7 ? 0 : t === 0 ? 1 : 8 - t; bits |= BigInt(k) << BigInt(3 * i); } for (let i = 0; i < 6; i++) b[o + 2 + i] = Number(bits >> BigInt(8 * i) & 255n); };
  const to565 = c => (Math.round(sat(c[0]) * 31) << 11) | (Math.round(sat(c[1]) * 63) << 5) | Math.round(sat(c[2]) * 31), from565 = v => [(v >> 11) / 31, (v >> 5 & 63) / 63, (v & 31) / 31];
  const bc1 = (px, o, b) => { const m = [0, 1, 2].map(c => px.reduce((s, p) => s + p[c], 0) / 16); let ax = [1, 1, 1]; for (let k = 0; k < 5; k++) { const q = [0, 0, 0]; for (const p of px) { const d = sub(p, m), w = dot(d, ax); for (let c = 0; c < 3; c++) q[c] += d[c] * w; } if (Math.hypot(...q) < 1e-9) break; ax = nrm(q); } let lo = 9, hi = -9; for (const p of px) { const w = dot(sub(p, m), ax); lo = Math.min(lo, w); hi = Math.max(hi, w); } let A = to565(m.map((v, c) => v + ax[c] * hi)), B = to565(m.map((v, c) => v + ax[c] * lo)); if (A < B) [A, B] = [B, A]; let bits = 0; if (A !== B) { const a = from565(A), z = from565(B), pal = [a, z, a.map((v, c) => (2 * v + z[c]) / 3), a.map((v, c) => (v + 2 * z[c]) / 3)]; px.forEach((p, i) => { let k = 0, bd = 9; pal.forEach((q, j) => { const d = sub(p, q), e = dot(d, d); if (e < bd) { bd = e; k = j; } }); bits |= k << (2 * i); }); } b.writeUInt16LE(A, o); b.writeUInt16LE(B, o + 2); b.writeInt32LE(bits, o + 4); };
  const blocks = (n, size, fn) => { const w = n >> 2, b = Buffer.alloc(w * w * size), id = new Array(16); for (let y = 0; y < w; y++) for (let x = 0; x < w; x++) { for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) id[j * 4 + i] = (y * 4 + j) * n + x * 4 + i; fn(id, (y * w + x) * size, b); } return b; };
  const down = (a, n, c) => { const m = n >> 1, o = new Float32Array(m * m * c); for (let y = 0; y < m; y++) for (let x = 0; x < m; x++) for (let k = 0; k < c; k++) { const q = (y * 2 * n + x * 2) * c + k; o[(y * m + x) * c + k] = (a[q] + a[q + c] + a[q + n * c] + a[q + n * c + c]) / 4; } return o; };
  const parts = []; let count = 0; const file = (kind, n, levels, enc) => { const d = enc.map(b => Buffer.from(b).swap16()); parts.push(u32(kind, n, levels, d.reduce((a, b) => a + b.length, 0)), ...d); count++; };
  const chain = (img, n, c, levels) => { const o = [img]; for (let l = 1; l < levels; l++) o.push(down(o[l - 1], n >> l - 1, c)); return o; };
  const atlas = (cells, cn, per, c) => { const n = cn * per, o = new Float32Array(n * n * c); cells.forEach((im, i) => { for (let y = 0; y < cn; y++) o.set(im.subarray(y * cn * c, (y + 1) * cn * c), (((i / per | 0) * cn + y) * n + (i % per) * cn) * c); }); return o; };
  for (const k of [0, 1]) {
    const n = DN * DF, A = atlas([...res[1 + k * 2], ...res[2 + k * 2]], DN, DF, 7), lv = chain(A, n, 7, 5);
    file(3, n, 5, lv.map((a, l) => blocks(n >> l, 16, (id, o, b) => { bc4(id.map(i => u8(a[i * 7 + 6])), o, b); bc1(id.map(i => [a[i * 7], a[i * 7 + 1], a[i * 7 + 2]]), o + 8, b); })));
    file(4, n, 5, lv.map((a, l) => blocks(n >> l, 8, (id, o, b) => bc1(id.map(i => [a[i * 7 + 3], a[i * 7 + 4], a[i * 7 + 5]]), o, b))));
    const px = Buffer.alloc(n * n * 3), Ld = nrm([-.75, .45, .3]); for (let i = 0; i < n * n; i++) { const a = A[i * 7 + 6], l = (Ld[0] > 0 ? A[i * 7] : A[i * 7 + 3]) * Ld[0] ** 2 + A[i * 7 + 1] * Ld[1] ** 2 + A[i * 7 + 2] * Ld[2] ** 2, v = u8(Math.pow(a * l * .9, 1 / 2.2)); px[i * 3] = v; px[i * 3 + 1] = v * .97; px[i * 3 + 2] = v * .93; } png(n, n, px, `dust${k}.png`); log('dust', k);
  }
  { const n = FN * FF, A = atlas(res[0], FN, FF, 4); file(3, n, 5, chain(A, n, 4, 5).map((a, l) => blocks(n >> l, 16, (id, o, b) => { bc4(id.map(i => u8(a[i * 4 + 3])), o, b); bc1(id.map(i => [a[i * 4], a[i * 4 + 1], a[i * 4 + 2]]), o + 8, b); })));
    const px = Buffer.alloc(n * n * 3); for (let i = 0; i < n * n; i++) { const h = A[i * 4 + 3] ** 2, a = A[i * 4], l = A[i * 4 + 1]; [h * 3 + a * l * .10, h * h * 2.4 + a * l * .09, h ** 4 * 2 + a * l * .08].forEach((v, c) => { px[i * 3 + c] = u8(Math.pow(v, 1 / 2.2)); }); } png(n, n, px, 'fire.png'); }
  { const n = 256, A = new Float32Array(n * n); for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) { let s = 0, a = .5; for (let o = 0, fx = 14, fy = 2; o < 4; o++, fx *= 2, fy *= 2, a *= .55) s += a * vn(x / n * fx, y / n * fy, o * 7 + .5, fx, fy); A[y * n + x] = ss(.28, .78, s / 1.02); } file(2, n, 6, chain(A, n, 1, 6).map((a, l) => blocks(n >> l, 8, (id, o, b) => bc4(id.map(i => u8(a[i])), o, b)))); const px = Buffer.alloc(n * n * 3); for (let i = 0; i < n * n * 3; i++) px[i] = u8(A[i / 3 | 0]); png(n, n, px, 'jet.png'); }
  fs.writeFileSync(path.join(media, 'fx_tex.bin'), Buffer.concat([u32(count), ...parts])); log('fx_tex.bin', (fs.statSync(path.join(media, 'fx_tex.bin')).size / 1048576).toFixed(2), 'MB');
}

// ================================================================ scrap shapes, about one unit in half-extent
function mesh(log, u32, f32) {
  const half16 = v => { const f = new Float32Array([v]), i = new Uint32Array(f.buffer)[0], s = i >>> 16 & 0x8000, e = (i >>> 23 & 255) - 112, m = i >>> 13 & 1023; return e <= 0 ? s : s | e << 10 | m; };
  const dec3 = v => { const q = v.map(x => Math.round(Math.max(-1, Math.min(1, x)) * 511) & 1023); return (q[0] | q[1] << 10 | q[2] << 20) >>> 0; };
  const OUTER = [.03, .38], INNER = [.695, .805], BARE = [.885, .99], UV = .11;                                                   // bands of the hull trim sheet
  class Shape {
    constructor(seed) { this.r = rng(seed); this.v = []; this.i = []; }
    // positions, normals, edge heat 0..1, occlusion; uv from the dominant plane of the face
    face(P, N, H, ao, band) { const n0 = nrm(cross(sub(P[1], P[0]), sub(P[2], P[0]))), k = Math.abs(n0[1]) > .6 ? [0, 2] : Math.abs(n0[0]) > .6 ? [2, 1] : [0, 1], b = this.v.length, mid = (band[0] + band[1]) / 2, hs = (band[1] - band[0]) / 2; P.forEach((p, i) => this.v.push({ p, n: N ? N[i] : n0, h: H[i] ?? H, ao: ao[i] ?? ao, uv: [p[k[0]] * UV * .5, mid + Math.max(-hs, Math.min(hs, p[k[1]] * UV * .5))] })); for (let i = 1; i < P.length - 1; i++) this.i.push(b, b + i, b + i + 1); }
    // sheet of metal on a grid: at(i,j) gives the point, cells can be missing, every torn edge gets a wall
    sheet(n, m, at, keep, th, top = OUTER, bot = INNER) {
      const P = [], N = [], id = (i, j) => i * (m + 1) + j; for (let i = 0; i <= n; i++) for (let j = 0; j <= m; j++) { P.push(at(i, j)); N.push([0, 0, 0]); }
      const K = (i, j) => i >= 0 && j >= 0 && i < n && j < m && keep(i, j), q = (i, j) => [id(i, j), id(i, j + 1), id(i + 1, j + 1), id(i + 1, j)];
      for (let i = 0; i < n; i++) for (let j = 0; j < m; j++) if (K(i, j)) { const a = q(i, j), c = cross(sub(P[a[2]], P[a[0]]), sub(P[a[3]], P[a[1]])); a.forEach(k => { N[k] = add(N[k], c); }); }
      const M = N.map(nrm), Q = P.map((p, k) => sub(p, mul(M[k], th))), edge = k => { const i = k / (m + 1) | 0, j = k % (m + 1); return K(i, j) && K(i - 1, j) && K(i, j - 1) && K(i - 1, j - 1) ? 0 : 1; };
      for (let i = 0; i < n; i++) for (let j = 0; j < m; j++) if (K(i, j)) { const a = q(i, j), h = a.map(edge), z = [...a].reverse(); this.face(a.map(k => P[k]), a.map(k => M[k]), h, 1, top); this.face(z.map(k => Q[k]), z.map(k => mul(M[k], -1)), z.map(edge), .55, bot); [[0, 1, i, j - 1, 0], [1, 2, i, j + 1, 1], [2, 3, i, j, 2], [3, 0, i, j, 3]].forEach(([s, e], w) => { const nb = [[i - 1, j], [i, j + 1], [i + 1, j], [i, j - 1]][w]; if (!K(...nb)) this.face([P[a[e]], P[a[s]], Q[a[s]], Q[a[e]]], null, 1, .9, BARE); }); }
    }
    bar(a, b, w, h = w, up = [0, 1, 0], heat = [.0, .0], band = BARE, ao = .85) { const d = nrm(sub(b, a)); let s = cross(up, d); if (Math.hypot(...s) < .1) s = cross([1, 0, 0], d); s = nrm(s); const t = cross(d, s), c = (p, i) => add(p, add(mul(s, (i === 0 || i === 3 ? -1 : 1) * w), mul(t, (i < 2 ? -1 : 1) * h))), A = [0, 1, 2, 3].map(i => add(c(a, i), mul(d, (this.r() - .5) * w * 2))), B = [0, 1, 2, 3].map(i => add(c(b, i), mul(d, (this.r() - .5) * w * 2))); for (let i = 0; i < 4; i++) { const j = (i + 1) % 4; this.face([A[i], A[j], B[j], B[i]], null, [heat[0], heat[0], heat[1], heat[1]], ao, band); } if (heat[0]) this.face([A[3], A[2], A[1], A[0]], null, 1, .9, BARE); if (heat[1]) this.face(B, null, 1, .9, BARE); }
    beam(at, n, w, h, t, ends = 1) { // I section carried along a curve
      const prof = [[-w, -h], [w, -h], [w, -h + t], [t * .5, -h + t], [t * .5, h - t], [w, h - t], [w, h], [-w, h], [-w, h - t], [-t * .5, h - t], [-t * .5, -h + t], [-w, -h + t]], R = []; for (let k = 0; k <= n; k++) { const e = .02, c = at(k / n), d = nrm(sub(at(k / n + e), at(k / n - e))); let s = nrm(cross([0, 1, 0], d)); const u = cross(d, s), j = k === 0 || k === n ? .16 : .012; R.push(prof.map(([x, y]) => add(add(c, add(mul(s, x + (this.r() - .5) * t * .3), mul(u, y))), mul(d, (this.r() - .5) * j)))); }
      for (let k = 0; k < n; k++) for (let i = 0; i < 12; i++) { if (i === 0 || i === 6 || i === 3 || i === 9 || i === 2 || i === 4 || i === 8 || i === 10) { const j = (i + 1) % 12, hh = [k === 0 ? 1 : 0, k === n - 1 ? 1 : 0].map(v => v * ends); this.face([R[k][i], R[k][j], R[k + 1][j], R[k + 1][i]], null, [hh[0], hh[0], hh[1], hh[1]], i === 3 || i === 9 ? .55 : .85, i === 3 || i === 9 ? INNER : BARE); } }
    }
  }
  const shapes = []; const S = (name, tier, fn) => { const s = new Shape(300 + shapes.length * 17); fn(s, s.r); let m = 0; s.v.forEach(v => { m = Math.max(m, Math.hypot(...v.p)); }); s.v.forEach(v => { v.p = mul(v.p, 1 / m); }); shapes.push({ name, tier, ...s }); };
  const torn = (r, n, m, hole = .12) => { const k = Array.from({ length: n }, (_, i) => Array.from({ length: m }, (_, j) => { const e = Math.min(i, j, n - 1 - i, m - 1 - j); return r() > (e === 0 ? .42 : e === 1 ? hole : hole * .3); })); return (i, j) => k[i][j]; }, jit = (r, n, m, a) => { const g = Array.from({ length: (n + 1) * (m + 1) }, () => [(r() - .5) * a, (r() - .5) * a, (r() - .5) * a]); return (i, j) => g[i * (m + 1) + j]; };
  const plate = (n, m, bend, twist, th, asp, ribs) => (s, r) => { const j = jit(r, n, m, 1.1 / n), cur = (x, z) => bend * x * x + twist * x * z + bend * .5 * Math.max(0, z - .35) ** 2 * 2.5, at = (a, b) => { const x = a / n * 2 - 1, z = b / m * 2 - 1, q = j(a, b); return [x + q[0], cur(x, z) + q[1] * .35, z * asp + q[2]]; }; s.sheet(n, m, at, torn(r, n, m), th); for (let k = 0; k < ribs; k++) { const x = -.6 + 1.2 * k / Math.max(1, ribs - 1), z0 = -.95 + r() * .4, z1 = .55 + r() * .7; for (let q = 0; q < 2; q++) { const a = mix(z0, z1, q / 2), b = mix(z0, z1, (q + 1) / 2), y = z => cur(x, z) - th - .055 - (z > .8 ? (z - .8) * .5 : 0); s.bar([x, y(a), a * asp], [x, y(b), b * asp], .022, .06, [0, 1, 0], [q === 0 ? 1 : 0, q === 1 ? 1 : 0]); } } };
  // large: pieces you can recognise as ship
  S('section', 0, (s, r) => { plate(5, 5, -.42, .10, .035, .8, 3)(s, r); const j = jit(r, 4, 3, .22), k = torn(r, 4, 3, .1); s.sheet(4, 3, (a, b) => { const q = j(a, b); return [a / 2 - 1 + q[0], -.42 - b * .07 + q[1] * .4, b / 1.5 - 1 + q[2]]; }, k, .03, INNER, INNER); for (let i = 0; i < 5; i++) { const x = (r() - .5) * 1.4, z = (r() - .5) * 1.2; s.bar([x, -.15, z], [x + (r() - .5) * .3, -.55 - r() * .35, z + (r() - .5) * .3], .025, .025, [0, 0, 1], [0, 1]); } });
  S('frame', 0, (s, r) => { const at = t => { const a = -1.0 + 2.0 * t; return [Math.sin(a) * 1.0, Math.cos(a) * .85 - .55 + (t > .8 ? (t - .8) * .9 : 0), (t < .2 ? (.2 - t) * .8 : 0)]; }; s.beam(at, 6, .075, .11, .035); for (const t of [.25, .42, .6, .78]) { const p = at(t), l = .12 + r() * .45; s.bar(add(p, [0, 0, -l * .7]), add(p, [(r() - .5) * .1, (r() - .5) * .1, l]), .03, .03, [0, 1, 0], [1, 1]); } const j = jit(r, 3, 3, .16), k = torn(r, 3, 3); s.sheet(3, 3, (a, b) => { const p = at(.34 + a / 3 * .3), q = j(a, b); return [p[0] + q[0], p[1] + .11 + q[1] * .3, b * .22 - .3 + q[2]]; }, k, .025); });
  S('plate', 0, plate(5, 4, .34, -.22, .035, .8, 2));
  S('truss', 0, (s, r) => { const n = 4, c = [[-.16, -.14], [.16, -.14], [0, .16]], P = (k, i) => [c[i][0] + .16 * Math.max(0, k - 2.2) ** 2 * .35, c[i][1], (k / n * 2 - 1)]; for (let i = 0; i < 3; i++) for (let k = 0; k < n; k++) if (!(k === n - 1 && i === 1)) s.bar(P(k, i), P(k + 1, i), .022, .022, [0, 1, 0], [k === 0 ? 1 : 0, k === n - 1 ? 1 : 0]); for (let k = 0; k < n; k++) for (let i = 0; i < 3; i++) if (r() > .25) s.bar(P(k, i), P(k + 1, (i + 1) % 3), .013, .013, [0, 1, 0], [0, r() < .3 ? 1 : 0]); });
  S('beam', 0, (s, r) => { s.beam(t => [.26 * Math.sin(t * 2.6), .30 * t * t, t * 2 - 1], 5, .07, .10, .03); });
  S('strip', 0, (s, r) => { const j = jit(r, 9, 2, .10); s.sheet(7, 2, (a, b) => { const t = a / 7, g = 1.9 * t * t, q = j(a, b), y = b / 2 - .5; return [y * .34 * Math.cos(g) + q[0], .55 * Math.sin(t * 2.1) + y * .34 * Math.sin(g) + q[1] * .4, t * 2 - 1 + q[2]]; }, (i, b) => !(i > 4 && b === 1), .022); });
  // small: hundreds of these, a few pixels each
  S('shard', 1, (s, r) => { const P = [[-1, 0, -.3], [-.2, .16, -.7], [.9, -.1, -.2], [.3, .1, .65], [-.6, -.08, .5]], Q = P.map(p => add(p, [0, -.09, 0])); s.face([...P].reverse(), null, 1, 1, OUTER); s.face(Q, null, 1, .6, INNER); P.forEach((p, i) => { const j = (i + 1) % 5; s.face([P[i], P[j], Q[j], Q[i]], null, 1, .9, BARE); }); });
  S('lump', 1, (s, r) => { const c = []; for (let i = 0; i < 8; i++) c.push([(i & 1 ? 1 : -1) * (.45 + .5 * r()), (i & 2 ? 1 : -1) * (.3 + .4 * r()), (i & 4 ? 1 : -1) * (.4 + .5 * r())]); for (const f of [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]) s.face(f.map(i => c[i]), null, .7, .85, r() < .5 ? INNER : BARE); });
  S('rod', 1, (s, r) => { s.bar([-.1, 0, -1], [.2, .05, 1], .06, .08, [0, 1, 0], [1, 1]); });
  shapes.forEach(s => { s.i.length % 3 === 0 || console.log('bad'); });
  // winding: faces must look outward for D3DCULL_CW, checked against the stored normals
  let flip = 0; for (const s of shapes) for (let k = 0; k < s.i.length; k += 3) { const [a, b, c] = [s.v[s.i[k]], s.v[s.i[k + 1]], s.v[s.i[k + 2]]], g = cross(sub(b.p, a.p), sub(c.p, a.p)); if (dot(g, add(add(a.n, b.n), c.n)) < 0) { flip++; const t = s.i[k + 1]; s.i[k + 1] = s.i[k + 2]; s.i[k + 2] = t; } }
  // paths. Local frame: z is the ship's long axis (break) or the surface normal (hit); lengths in units of the break's size
  const r = rng(404), BREAK = { section: 12, frame: 18, plate: 44, truss: 14, beam: 34, strip: 48, shard: 420, lump: 320, rod: 220 }, HIT = { section: 0, frame: 1, plate: 4, truss: 1, beam: 3, strip: 5, shard: 28, lump: 18, rod: 14 };
  const dirOf = hit => { const d = ball(r); if (hit) { d[2] = Math.abs(d[2]) + .30; return nrm(d); } return d; }, ray = d => ss(.35, .72, vn(d[0] * 4 + 11, d[1] * 4 + 11, d[2] * 4 + 11) * .55 + vn(d[0] * 11 + 40, d[1] * 11 + 40, d[2] * 11 + 40) * .45);
  const launch = (hit, fast, pw) => { const d = dirOf(hit), a = r() * 6.2831853, q = Math.sqrt(r()) * (hit ? .11 : .125), side = hit ? [Math.cos(a), Math.sin(a), 0] : nrm([d[0], d[1], 0]), p = hit ? [Math.cos(a) * q, Math.sin(a) * q, .015 * r()] : [side[0] * q, side[1] * q, (r() - .5) * .34 * (.4 + r())], v = nrm(add(d, mul(side, hit ? .15 : .5))), sp = .014 + fast * Math.pow(r(), pw) * (.30 + 1.6 * ray(d)); return { p, v: mul(v, sp) }; };
  const short = v => { v = v.map((x, i) => i === 3 ? Math.min(x, 1) : x); const b = Buffer.alloc(v.length * 2); v.forEach((x, i) => { if (Math.abs(x) > 1.0001) throw new Error('range ' + x); b.writeInt16BE(Math.round(Math.max(-1, Math.min(1, x)) * 32767), i * 2); }); return b; }, PS = .5, VS = 5, ZS = .16;
  const inst = (s, hit) => { const big = s.tier === 0, z = big ? (hit ? .10 : .030) + (hit ? .16 : { section: .095, frame: .085, plate: .062, truss: .08, beam: .058, strip: .045 }[s.name]) * Math.pow(r(), 1.5) * (hit ? .4 : 1) : (hit ? .012 : .0045) + (hit ? .05 : .020) * Math.pow(r(), 2.6), { p, v } = launch(hit, big ? .42 : 1.25, big ? 1.9 : 2.8); return short([...mul(p, 1 / PS), z / ZS, ...mul(v, 1 / VS), r(), ...ball(r), (r() < .5 ? -1 : 1) * (big ? .05 + .35 * r() * r() : .15 + .85 * r())]); };
  const grit = (hit, hot) => { const { p, v } = launch(hit, hot ? 1.3 : 1.45, hot ? 2.4 : 2.9); return short([...mul(p, 1 / PS), r(), ...mul(v, 1 / VS), r()]); };
  const many = (n, f) => Array.from({ length: n }, f), G = [8000, 480, 760, 90];
  const V = shapes.map(s => Buffer.concat(s.v.map(v => { const b = Buffer.alloc(20); v.p.forEach((c, k) => b.writeInt16BE(Math.round(c * 32767), k * 2)); b.writeInt16BE(Math.round(sat(v.ao) * 32767), 6); b.writeUInt32BE(dec3(v.n), 8); b.writeInt16BE(Math.round(sat(v.h) * 32767), 12); b.writeInt16BE(0, 14); b.writeUInt16BE(half16(v.uv[0]), 16); b.writeUInt16BE(half16(v.uv[1]), 18); return b; }))), I = shapes.map(s => { const b = Buffer.alloc(s.i.length * 2); s.i.forEach((v, i) => b.writeUInt16BE(v, i * 2)); return b; });
  // where hits land: points on whole hulls 0 and 3 of ships.bin
  const sb = fs.readFileSync(path.join(media, 'ships.bin')), nm = sb.readUInt32BE(0), pscale = sb.readFloatBE(4), pts = []; let o = 8 + nm * 8; for (let m = 0; m < nm; m++) { const nv = sb.readUInt32BE(8 + m * 8), ni = sb.readUInt32BE(12 + m * 8), vo = o, io = o + nv * 20; o = io + (ni * 2 + 3 & ~3); if (m !== 0 && m !== 3) continue; const P = k => [0, 1, 2].map(c => sb.readInt16BE(vo + k * 20 + c * 2) / 32767 * pscale), T = []; let sum = 0; for (let k = 0; k < ni; k += 3) { const [a, b, c] = [0, 1, 2].map(q => P(sb.readUInt16BE(io + (k + q) * 2))), dn = sb.readUInt32BE(vo + sb.readUInt16BE(io + k * 2) * 20 + 8), e = x => (x << 22 >> 22) / 511, n = nrm([e(dn & 1023), e(dn >> 10 & 1023), e(dn >> 20 & 1023)]), ar = Math.hypot(...cross(sub(b, a), sub(c, a))), rad = Math.hypot(a[0], a[1]); if (Math.abs(a[2]) > .8 || rad < .05 || a[1] > .15 || dot(nrm([a[0], a[1], 0]), n) < .45) continue; sum += ar; T.push([sum, a, b, c, n]); } for (let k = 0; k < 128; k++) { const x = r() * sum, t = T.find(q => q[0] >= x), a = r(), b = r() * (1 - a); pts.push(...add(t[1], add(mul(sub(t[2], t[1]), a), mul(sub(t[3], t[1]), b))), ...t[4]); } }
  const pace = (b, at) => Math.hypot(b.readInt16BE(at), b.readInt16BE(at + 2), b.readInt16BE(at + 4)), slow = l => l.sort((a, b) => pace(a, 8) - pace(b, 8));   // slow ones first: drawn apart, they stay in one half of the screen
  const bi = shapes.flatMap(s => slow(many(BREAK[s.name], () => inst(s, 0)))), hi = shapes.flatMap(s => many(HIT[s.name], () => inst(s, 1)));
  fs.writeFileSync(path.join(media, 'fx_mesh.bin'), Buffer.concat([u32(shapes.length, ...G), ...shapes.map(s => u32(s.v.length, s.i.length, BREAK[s.name], HIT[s.name])), ...V, ...I.flatMap(b => [b, Buffer.alloc((4 - b.length % 4) % 4)]), ...bi, ...hi, ...slow(many(G[0], () => grit(0, 0))), ...many(G[1], () => grit(0, 1)), ...many(G[2], () => grit(1, 0)), ...many(G[3], () => grit(1, 1)), f32(pts)]));
  const tri = q => shapes.reduce((a, s) => a + s.i.length / 3 * q[s.name], 0); log('fx_mesh.bin', (fs.statSync(path.join(media, 'fx_mesh.bin')).size / 1024 | 0), 'KB', shapes.map(s => `${s.name} ${s.v.length}v/${s.i.length / 3}t`).join('  '), '| triangles: break', tri(BREAK), 'hit', tri(HIT), '| vertices:', ...[BREAK, HIT].map(q => shapes.reduce((a, s) => a + s.v.length * q[s.name], 0)), '| turned', flip);
}
