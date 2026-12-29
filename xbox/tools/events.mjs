// Offline bake for the horror module. node tools/events.mjs [long rock lights storm crew tracks]   (no names = all, about half a minute)
// Every media/event_*.bin is: u32 texture count, texture blocks as in MODULES.md, u32 mesh count, meshes.
// Mesh: u32 vertices, indices, chunks, f32 scale, f32[4] extra, chunks (u32 first index, count, f32 x0, x1), 24-byte vertices, u16 indices (padded).
// Vertex: short4n position + occlusion, dec3n normal, dec3n tangent, half2 uv, colour ARGB = emission, tint, blend, order.
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url';
const here = path.dirname(fileURLToPath(import.meta.url)), media = path.join(here, '../media'), build = path.join(here, '../build/events'), proto = process.env.JUPITER_EXAMPLES || path.join(here, '../../examples');
for (const d of [media, build]) fs.mkdirSync(d, { recursive: true });
const want = process.argv.slice(2), on = n => !want.length || want.includes(n), t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1) + 's', ...a);

// ================================================================ maths and noise
const rng = s => () => { s |= 0; s = s + 0x6D2B79F5 | 0; let t = Math.imul(s ^ s >>> 15, 1 | s); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
const sat = x => x < 0 ? 0 : x > 1 ? 1 : x, ss = (a, b, x) => { x = sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }, mix = (a, b, t) => a + (b - a) * t, TAU = Math.PI * 2;
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s];
const nrm = a => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; }, cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const h3 = (x, y, z) => { let k = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(z, 1440662683) | 0; k = Math.imul(k ^ k >>> 13, 1274126177); return ((k ^ k >>> 16) >>> 0) / 4294967296; };
// value noise; px, py make x and y wrap (0 = no wrap)
const vn = (x, y, z = 0, px = 0, py = 0) => {
  const i = Math.floor(x), j = Math.floor(y), k = Math.floor(z); let a = x - i, b = y - j, c = z - k; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); c = c * c * (3 - 2 * c);
  const X = px ? q => ((q % px) + px) % px : q => q, Y = py ? q => ((q % py) + py) % py : q => q, f = kk => mix(mix(h3(X(i), Y(j), kk), h3(X(i + 1), Y(j), kk), a), mix(h3(X(i), Y(j + 1), kk), h3(X(i + 1), Y(j + 1), kk), a), b);
  return c ? mix(f(k), f(k + 1), c) : f(k);
};
const fbm = (x, y, z, o, px = 0, py = 0) => { let s = 0, a = .5, n = 0, f = 1; for (let i = 0; i < o; i++) { s += a * vn(x * f, y * f, z * f + i * 7.3, px * f, py * f); n += a; a *= .5; f *= 2; } return s / n; };
const ridge = (x, y, z, o, px = 0, py = 0) => { let s = 0, a = .5, n = 0, f = 1; for (let i = 0; i < o; i++) { const v = 1 - Math.abs(2 * vn(x * f, y * f, z * f + i * 5.1, px * f, py * f) - 1); s += a * v * v; n += a; a *= .5; f *= 2; } return s / n; };
const worley = (x, y, z, px = 0, py = 0) => { const i = Math.floor(x), j = Math.floor(y), k = Math.floor(z); let d1 = 9, d2 = 9, id = 0; for (let c = -1; c <= 1; c++) for (let b = -1; b <= 1; b++) for (let a = -1; a <= 1; a++) { const X = px ? ((i + a) % px + px) % px : i + a, Y = py ? ((j + b) % py + py) % py : j + b, Z = k + c, u = i + a + h3(X, Y, Z) - x, v = j + b + h3(X, Y, Z + 91) - y, w = k + c + h3(X, Y, Z + 177) - z, d = Math.sqrt(u * u + v * v + w * w); if (d < d1) { d2 = d1; d1 = d; id = h3(X, Y, Z + 311); } else if (d < d2) d2 = d; } return [d1, d2, id]; };

// ================================================================ encoders (same block layout and PWL curve as tools/bake.mjs)
const pwl = f => f > .5 ? .75 + (f - .5) / 2 : f > .125 ? .375 + (f - .125) : f > .0625 ? .25 + (f - .0625) * 2 : f * 4, unpwl = f => f > .75 ? .5 + (f - .75) * 2 : f > .375 ? .125 + (f - .375) : f > .25 ? .0625 + (f - .25) / 2 : f / 4;
const u8 = v => Math.round(sat(v) * 255), u32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeUInt32BE(x >>> 0, i * 4)); return b; }, f32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeFloatBE(x, i * 4)); return b; };
const bc4 = (v, o, b) => { let hi = 0, lo = 255; for (const q of v) { if (q > hi) hi = q; if (q < lo) lo = q; } b[o] = hi; b[o + 1] = lo; if (hi === lo) return; for (let g = 0; g < 2; g++) { let bits = 0; for (let i = 0; i < 8; i++) { const t = Math.round((v[g * 8 + i] - lo) / (hi - lo) * 7), k = t === 7 ? 0 : t === 0 ? 1 : 8 - t; bits += k * 2 ** (3 * i); } b[o + 2 + g * 3] = bits & 255; b[o + 3 + g * 3] = bits >>> 8 & 255; b[o + 4 + g * 3] = bits >>> 16 & 255; } };
const to565 = c => (Math.round(sat(c[0]) * 31) << 11) | (Math.round(sat(c[1]) * 63) << 5) | Math.round(sat(c[2]) * 31), from565 = v => [(v >> 11) / 31, (v >> 5 & 63) / 63, (v & 31) / 31];
const bc1 = (px, o, b) => { const m = [0, 0, 0]; for (const p of px) for (let c = 0; c < 3; c++) m[c] += p[c] / 16; let ax = [1, 1, 1]; for (let k = 0; k < 5; k++) { const q = [0, 0, 0]; for (const p of px) { const d = sub(p, m), w = dot(d, ax); for (let c = 0; c < 3; c++) q[c] += d[c] * w; } if (Math.hypot(...q) < 1e-9) break; ax = nrm(q); } let lo = 9, hi = -9; for (const p of px) { const w = dot(sub(p, m), ax); lo = Math.min(lo, w); hi = Math.max(hi, w); } const e = (hi - lo) / 32; let A = to565(add(m, mul(ax, hi - e))), B = to565(add(m, mul(ax, lo + e))); if (A < B) [A, B] = [B, A]; let bits = 0; if (A !== B) { const a = from565(A), z = from565(B), pal = [a, z, a.map((v, c) => (2 * v + z[c]) / 3), a.map((v, c) => (v + 2 * z[c]) / 3)]; px.forEach((p, i) => { let k = 0, bd = 9; for (let j = 0; j < 4; j++) { const d = sub(p, pal[j]), s = dot(d, d); if (s < bd) { bd = s; k = j; } } bits |= k << (2 * i); }); } b.writeUInt16LE(A, o); b.writeUInt16LE(B, o + 2); b.writeInt32LE(bits, o + 4); };
const blocks = (w, h, size, fn) => { const bw = Math.max(1, w + 3 >> 2), bh = Math.max(1, h + 3 >> 2), b = Buffer.alloc(bw * bh * size), id = new Array(16); for (let y = 0; y < bh; y++) for (let x = 0; x < bw; x++) { for (let j = 0; j < 4; j++) for (let i = 0; i < 4; i++) id[j * 4 + i] = Math.min(h - 1, y * 4 + j) * w + Math.min(w - 1, x * 4 + i); fn(id, (y * bw + x) * size, b); } return b; };
const half = (s, w, h) => { const W = Math.max(1, w >> 1), H = Math.max(1, h >> 1), o = new Float32Array(W * H); for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const x0 = Math.min(w - 1, 2 * x), x1 = Math.min(w - 1, 2 * x + 1), y0 = Math.min(h - 1, 2 * y) * w, y1 = Math.min(h - 1, 2 * y + 1) * w; o[y * W + x] = (s[y0 + x0] + s[y0 + x1] + s[y1 + x0] + s[y1 + x1]) / 4; } return o; };
// kind 0 [r,g,b] linear, 1 [x,y] stored 0..1, 2 [a]. keep: how much of a mip's lost brightness to give back (points of light)
const texture = (kind, w, h, ch, { levels = Math.log2(Math.max(w, h)) + 1, normal = false } = {}) => {
  const lv = [], size = kind === 1 ? 16 : 8; let c = ch, W = w, H = h;
  for (let l = 0; l < levels; l++) {
    lv.push(Buffer.from(kind === 0 ? blocks(W, H, 8, (id, o, b) => bc1(id.map(i => [pwl(c[0][i]), pwl(c[1][i]), pwl(c[2][i])]), o, b)) : blocks(W, H, size, (id, o, b) => c.forEach((q, k) => bc4(id.map(i => u8(normal ? q[i] * .5 + .5 : q[i])), o + 8 * k, b)))).swap16());
    c = c.map(q => half(q, W, H)); W = Math.max(1, W >> 1); H = Math.max(1, H >> 1);
  }
  return Buffer.concat([u32(kind, h << 16 | w, levels, lv.reduce((a, b) => a + b.length, 0)), ...lv]);
};
const png = (w, h, f, file) => { const raw = Buffer.alloc((w * 3 + 1) * h); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const c = f(x, y); for (let k = 0; k < 3; k++) raw[y * (w * 3 + 1) + 1 + x * 3 + k] = u8(c[k]); } const T = [...Array(256)].map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; }), crc = b => { let c = ~0; for (const x of b) c = T[(c ^ x) & 255] ^ (c >>> 8); return ~c >>> 0; }, chunk = (t, d) => { const y = Buffer.concat([Buffer.from(t), d]); return Buffer.concat([u32(d.length), y, u32(crc(y))]); }; fs.writeFileSync(path.join(build, file), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', Buffer.concat([u32(w, h), Buffer.from([8, 2, 0, 0, 0])])), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))])); };
// Reads level 0 back out of the encoded blocks, so previews show what the console gets.
const decode = tex => {
  const kind = tex.readUInt32BE(0), w = tex.readUInt32BE(4) & 0xffff, h = tex.readUInt32BE(4) >>> 16, size = kind === 1 ? 16 : 8, bw = w >> 2, b = Buffer.from(tex.subarray(16, 16 + bw * (h >> 2) * size)).swap16();
  const d4 = (o, i) => { const A = b[o], B = b[o + 1], g = i >> 3, bits = b[o + 2 + g * 3] | b[o + 3 + g * 3] << 8 | b[o + 4 + g * 3] << 16, v = bits >> (3 * (i & 7)) & 7; return (v === 0 ? A : v === 1 ? B : A > B ? ((8 - v) * A + (v - 1) * B) / 7 : v === 6 ? 0 : v === 7 ? 255 : ((6 - v) * A + (v - 1) * B) / 5) / 255; };
  return { w, h, at: (x, y) => { const o = ((y >> 2) * bw + (x >> 2)) * size, i = (y & 3) * 4 + (x & 3); if (kind === 1) return [d4(o, i), d4(o + 8, i)]; if (kind === 2) return [d4(o, i)]; const A = b.readUInt16LE(o), B = b.readUInt16LE(o + 2), s = b.readUInt32LE(o + 4) >>> (2 * i) & 3, p = from565(A), q = from565(B); return (s === 0 ? p : s === 1 ? q : p.map((v, j) => s === 2 ? (2 * v + q[j]) / 3 : (v + 2 * q[j]) / 3)).map(unpwl); } };
};
const litPreview = (alb, nor, file) => { const a = decode(alb), n = decode(nor); png(a.w, a.h, (x, y) => { const c = a.at(x, y), m = n.at(x, y).map(v => v * 2 - 1), z = Math.sqrt(Math.max(0, 1 - m[0] * m[0] - m[1] * m[1])), l = Math.max(0, m[0] * -.65 + m[1] * -.35 + z * .67) * 2.2; return c.map(v => Math.pow(sat(v * l), 1 / 2.2)); }, file); };
// height field (in texels of depth) to a stored tangent normal
const normals = (H, w, h, k, wrapX, wrapY) => { const X = new Float32Array(w * h), Y = new Float32Array(w * h), g = (x, y) => H[(wrapY ? (y + h) % h : Math.min(h - 1, Math.max(0, y))) * w + (wrapX ? (x + w) % w : Math.min(w - 1, Math.max(0, x)))]; for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const dx = (g(x + 1, y) - g(x - 1, y)) * .5 * k, dy = (g(x, y + 1) - g(x, y - 1)) * .5 * k, l = 1 / Math.hypot(dx, dy, 1); X[y * w + x] = -dx * l; Y[y * w + x] = -dy * l; } return [X, Y]; };

// ================================================================ mesh builder
const h16 = v => { const f = new Float32Array([v]), i = new Uint32Array(f.buffer)[0], s = i >>> 16 & 0x8000, e = (i >>> 23 & 255) - 112, m = i >>> 13 & 1023; return e <= 0 ? s : s | e << 10 | m; }, dec3 = v => { const q = v.map(x => Math.round(Math.max(-1, Math.min(1, x)) * 511) & 1023); return (q[0] | q[1] << 10 | q[2] << 20) >>> 0; };
class Mesh {
  constructor() { this.v = []; this.i = []; }
  add(p, n, t, uv, ao = 1, c = {}) { this.v.push({ p, n, t, uv, ao, e: c.e || 0, tint: c.tint ?? 1, b: c.b || 0, o: c.o || 0 }); return this.v.length - 1; }
  tri(a, b, c) { const A = this.v[a], n = cross(sub(this.v[b].p, A.p), sub(this.v[c].p, A.p)); if (Math.hypot(...n) < 1e-12) return; if (dot(n, add(add(A.n, this.v[b].n), this.v[c].n)) < 0) this.i.push(a, c, b); else this.i.push(a, b, c); }   // counter-clockwise seen from outside
  quad(P, n, uv = [[0, 0], [1, 0], [1, 1], [0, 1]], ao = 1, c = {}) { const t = nrm(sub(P[1], P[0])), at = (q, k) => Array.isArray(q) ? q[k] : q, id = P.map((p, k) => this.add(p, n, t, uv[k], at(ao, k), at(c, k))); this.tri(id[0], id[1], id[2]); this.tri(id[0], id[2], id[3]); return id; }
  // box: centre, three axes (half extents included), no bottom face
  box(o, x, y, z, uv, ao, c, sc = .1) { const X = nrm(x), Y = nrm(y), Z = nrm(z), lx = Math.hypot(...x), ly = Math.hypot(...y), lz = Math.hypot(...z), P = (a, b, d) => add(o, add(add(mul(x, a), mul(y, b)), mul(z, d))), U = (w, h) => [[uv[0], uv[1]], [uv[0] + w * sc, uv[1]], [uv[0] + w * sc, uv[1] + h * sc * .5], [uv[0], uv[1] + h * sc * .5]], g = [ao * .35, ao * .35, ao, ao];
    this.quad([P(-1, 1, -1), P(1, 1, -1), P(1, 1, 1), P(-1, 1, 1)], Y, U(lx, lz), ao, c); this.quad([P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)], Z, U(lx, ly), g, c); this.quad([P(1, -1, -1), P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1)], mul(Z, -1), U(lx, ly), g, c); this.quad([P(1, -1, 1), P(1, -1, -1), P(1, 1, -1), P(1, 1, 1)], X, U(lz, ly), g, c); this.quad([P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1), P(-1, 1, -1)], mul(X, -1), U(lz, ly), g, c); }
  // chunks: sort triangles along x into n pieces so the renderer can skip what is hidden
  pack(n = 1, extra = [0, 0, 0, 0]) {
    if (this.v.length > 65535) throw new Error('mesh too large: ' + this.v.length);
    const S = Math.max(...this.v.map(v => Math.max(...v.p.map(Math.abs)))) * 1.0001, x = this.v.map(v => v.p[0]), lo = x.reduce((a, b) => Math.min(a, b)), hi = x.reduce((a, b) => Math.max(a, b)), bin = Array.from({ length: n }, () => ({ i: [], a: 1e9, b: -1e9 }));
    for (let k = 0; k < this.i.length; k += 3) { const t = this.i.slice(k, k + 3), m = (x[t[0]] + x[t[1]] + x[t[2]]) / 3, B = bin[Math.min(n - 1, Math.floor((m - lo) / (hi - lo + 1e-9) * n))]; B.i.push(...t); for (const q of t) { B.a = Math.min(B.a, x[q]); B.b = Math.max(B.b, x[q]); } }
    const V = Buffer.alloc(this.v.length * 24), I = Buffer.alloc(this.i.length * 2 + 3 & ~3); let k = 0; const head = [];
    this.v.forEach((v, j) => { const o = j * 24; v.p.forEach((c, q) => V.writeInt16BE(Math.round(c / S * 32767), o + q * 2)); V.writeInt16BE(Math.round(sat(v.ao) * 32767), o + 6); V.writeUInt32BE(dec3(v.n), o + 8); V.writeUInt32BE(dec3(v.t), o + 12); V.writeUInt16BE(h16(v.uv[0]), o + 16); V.writeUInt16BE(h16(v.uv[1]), o + 18); V.writeUInt32BE((u8(v.e) << 24 | u8(v.tint) << 16 | u8(v.b) << 8 | u8(v.o)) >>> 0, o + 20); });
    for (const B of bin) { head.push(u32(k, B.i.length), f32(B.a, B.b)); for (const q of B.i) I.writeUInt16BE(q, 2 * k++); }
    this.info = `${this.v.length} vertices, ${this.i.length / 3} triangles`; return Buffer.concat([u32(this.v.length, this.i.length, n), f32(S, ...extra), ...head, V, I]);
  }
}
const save = (name, tex, meshes) => { const f = path.join(media, `event_${name}.bin`); fs.writeFileSync(f, Buffer.concat([u32(tex.length), ...tex, u32(meshes.length), ...meshes])); log(path.basename(f), (fs.statSync(f).size / 1024 | 0) + ' KB'); };

// ================================================================ the long one: a hull that keeps coming, and stops being a hull
if (on('long')) {
  const LEN = 58, r = rng(77), g = x => ss(.26, .82, x / LEN);
  // modules: regular at the front, uneven further back
  const mods = []; for (let x = 4.6; x < LEN; ) { const k = g(x), w = mix(3.1, 1.3 + r() * 2.6, k); mods.push({ a: x, b: x + w, s: mix(.96 + (r() - .5) * .10, .92 + (r() - .5) * .40, k), h: mix(.80, .70 + r() * .4, k), off: (r() - .5) * .35 * k }); x += w; }
  const modAt = x => mods.find(m => x < m.b) || mods[mods.length - 1];
  const rad = (x, a) => {
    const k = g(x), m = modAt(x), c = Math.cos(a), s = Math.sin(a), n = mix(5.5, 2.4, k), e = Math.min(x - m.a, m.b - x);
    let q = Math.pow(Math.pow(Math.abs(s) / .86, n) + Math.pow(Math.abs(c) / m.h, n), -1 / n) * m.s;                       // c: away from the planet, s: across
    if (x > 4.6) q *= mix(.80, 1, ss(.03, mix(.16, .5, k), e));                                                         // necks between modules
    const bow = sat(x / 5.2), tail = sat((LEN - x) / 11); q *= .36 + .64 * Math.pow(bow, .55); q *= .10 + .90 * Math.pow(tail, .7);
    q *= 1 + k * (1.25 * (fbm(x * .42 + 9, c * 1.3 + 4, s * 1.3 + 4, 4) - .5) + .30 * (ridge(x * .9, c * 2 + 7, s * 2 + 7, 3) - .45));
    return q;
  };
  const pos = (x, a) => { const q = rad(x, a), m = modAt(x); return [x, q * Math.cos(a), q * Math.sin(a) + m.off]; };
  const frame = (x, a) => { const p = pos(x, a), dx = sub(pos(x + .02, a), pos(x - .02, a)), da = sub(pos(x, a + .02), pos(x, a - .02)); let n = nrm(cross(da, dx)); if (n[1] * Math.cos(a) + n[2] * Math.sin(a) < 0) n = mul(n, -1); return { p, n, t: nrm(sub(dx, mul(n, dot(dx, n)))) }; };
  // seam faces the planet; uv: u along the length, v = 0..1 around, the shader folds it into the two halves of the sheet
  const M = new Mesh(), NS = 520, NC = 32, U = 1 / 11.6, xs = []; for (let i = 0; i <= NS; i++) xs.push(LEN * (i / NS));
  for (const m of mods) for (const d of [.02, .15]) { let b = 0; xs.forEach((x, i) => { if (Math.abs(x - m.a - d) < Math.abs(xs[b] - m.a - d)) b = i; }); if (b && b < NS) xs[b] = m.a + d; } xs.sort((a, b) => a - b);
  const id = []; for (let i = 0; i <= NS; i++) { id.push([]); for (let j = 0; j <= NC; j++) { const a = Math.PI + j / NC * TAU, x = xs[i], f = frame(x, a), around = [0, .5, -.5].reduce((s, d) => s + rad(Math.min(LEN, x + d), a) + rad(Math.max(0, x - d), a + d * .6), 0) / 6, m = modAt(x), neck = x > 4.6 ? ss(-.02, .22, Math.min(x - m.a, m.b - x)) : 1; id[i].push(M.add(f.p, f.n, f.t, [x * U, j / NC], (.45 + .55 * neck) * sat(.95 + (rad(x, a) - around) * 1.4) * mix(.55, 1, ss(-1.2, .3, Math.cos(a))), { b: g(x), tint: .86 + .14 * h3(m.a * 100 | 0, 3, 1) })); } }
  for (let i = 0; i < NS; i++) for (let j = 0; j < NC; j++) { M.tri(id[i][j], id[i + 1][j], id[i + 1][j + 1]); M.tri(id[i][j], id[i + 1][j + 1], id[i][j + 1]); }
  const base = M.v.length, on2 = (x, a, sx, sy, sz, tilt, c = {}) => { const f = frame(x, a), z0 = cross(f.t, f.n), tl = (r() - .5) * tilt, tw = (r() - .5) * tilt, y = nrm(add(f.n, add(mul(f.t, tl), mul(z0, tw)))), t = nrm(sub(f.t, mul(y, dot(f.t, y)))), z = cross(t, y); M.box(add(f.p, mul(y, sy * .7)), mul(t, sx), mul(y, sy), mul(z, sz), [x * U, r()], c.ao ?? .9, { b: g(x), tint: .7 + r() * .3 }, U); return { p: f.p, y, t, z }; };
  // superstructure: bridge blocks and masts forward, the same parts leaning and swallowed further back
  for (const x of [9.4, 15.8]) { on2(x, 0, 1.0, .26, .30, 0); on2(x + .15, 0, .55, .52, .20, 0); on2(x + .3, 0, .22, .78, .12, 0); on2(x + .3, .0, .025, 1.25, .025, 0); }
  for (let k = 0; k < 420; k++) { const x = 4 + r() * (LEN - 12), q = g(x), a = (r() - .5) * 4.4, l = .05 + r() * r() * .36, s = 1 - .45 * q; on2(x, a, l * s, .04 + r() * .10 * s, (.05 + r() * .16) * s, q * .7); }
  // radiator vanes in evenly spaced pairs; behind the middle they are taller, and all lean the same way
  const vane = (x, a, ht, w, sweep, torn) => {                                                                         // a flat plate, six segments tall, swept back further the higher it goes
    const f = frame(x, a), z = nrm(cross(f.t, f.n)), N6 = 6, rows = []; for (let k = 0; k <= N6; k++) { const h = k / N6, c = add(f.p, add(mul(f.n, ht * h * (1 - .22 * sweep * h) - .12), mul(f.t, sweep * ht * .85 * h * h))), wd = w * (1 - .30 * h) * (1 - torn * .5 * vn(x * 7 + a, h * 5, 3) * h), up = nrm(add(f.n, mul(f.t, 1.7 * sweep * h))), fl = nrm(sub(f.t, mul(up, dot(f.t, up)))), cut = k === N6 ? torn * .35 * w : 0; rows.push({ a: add(c, mul(fl, -wd)), b: add(add(c, mul(fl, wd)), mul(up, -cut)), h, fl, up }); }
    const th = mul(z, .032), ao = h => mix(.35, 1, sat(h * 2.2)), c = { b: g(x) * .55, tint: .62 + .2 * r() };
    for (const s of [1, -1]) { const id = rows.map(q => [q.a, q.b].map((p, k) => M.add(add(p, mul(th, s)), mul(z, s), nrm(f.t), [(x + (k ? w : -w)) * U, .1 + q.h * ht * .16], ao(q.h), c))); for (let k = 0; k < N6; k++) { M.tri(id[k][0], id[k][1], id[k + 1][1]); M.tri(id[k][0], id[k + 1][1], id[k + 1][0]); } }
    for (let k = 0; k < N6; k++) for (const [e, s] of [['a', -1], ['b', 1]]) { const p = rows[k][e], q = rows[k + 1][e]; M.quad([sub(p, th), add(p, th), add(q, th), sub(q, th)], mul(rows[k].fl, s), undefined, .8, c); } const e = rows[N6]; M.quad([sub(e.a, th), add(e.a, th), add(e.b, th), sub(e.b, th)], e.up, undefined, 1, c); };
  for (let x = 17.5, n = 0; x < LEN - 10; x += 2.35, n++) { const q = g(x), end = 1 - .45 * ss(LEN - 22, LEN - 9, x); for (const s of [-1, 1]) if (q < .35 || r() > .10) vane(x, s * mix(1.05, .92, q), mix(.70, 1.18 + .20 * Math.sin(n * .8), q) * end, mix(.52, .60, q), q * (.30 + .12 * r()), q * (.3 + .7 * r())); }
  // windows: one quad each, rows that start straight and wander
  let wins = 0; for (const [a0, st] of [[.62, .15], [-.62, .15], [.98, .19], [-.98, .19], [.30, .24], [-1.35, .22], [1.35, .22]]) for (let x = 3; x < LEN * .74; x += st) { const q = g(x); if (vn(x * .55, a0 * 9) < .40 + q * .42 || r() < .22) continue; const a = a0 + q * .9 * (vn(x * .25, a0 * 5) - .5) * 2, f = frame(x, a), z = cross(f.t, f.n), o = add(f.p, mul(f.n, .012)), w = .042, h = .022; M.quad([[-w, -h], [w, -h], [w, h], [-w, h]].map(([u, v]) => add(o, add(mul(f.t, u), mul(z, v)))), f.n, undefined, 1, { e: .45 + .55 * r(), b: q, tint: .1 }); wins++; }
  const mesh = M.pack(16, [LEN, 0, 0, 0]); log('long mesh', M.info, wins, 'windows');
  // sheet: upper half plated hull, lower half what it turns into. Both wrap in u and in their own half in v.
  const W = 1024, Hh = 256, S = W * Hh * 2, H = new Float32Array(S), A = [0, 1, 2].map(() => new Float32Array(S)), T = new Float32Array(S).fill(1), out = [];
  const split = (x, y, w, h) => { if (w > 150 || h > 60 || (r() < .6 && (w > 46 || h > 34))) { if (w > h * 1.4 && w > 46) { const k = Math.round(w * (.3 + r() * .4)); split(x, y, k, h); split(x + k, y, w - k, h); } else if (h > 26) { const k = Math.round(h * (.3 + r() * .4)); split(x, y, w, k); split(x, y + k, w, h - k); } else out.push([x, y, w, h]); } else out.push([x, y, w, h]); }; split(0, 0, W, Hh);
  for (const [x0, y0, w, h] of out) { const lift = [0, 0, 1.2, 2.2, 3.6][r() * 5 | 0], tn = .72 + r() * .42, v = r() < .22 && w > 30; for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) { const e = Math.min(x - x0, x0 + w - 1 - x, y - y0, y0 + h - 1 - y), i = y * W + x; H[i] = lift + Math.min(e, 2) * .7 - (e < 1 ? 2 : 0); T[i] = tn * (e < 1 ? .45 : 1); if (v && e > 4 && (x - x0) % 7 < 3) { H[i] -= 2.6; T[i] *= .45; } } }
  for (let y = 0; y < Hh; y++) for (let x = 0; x < W; x++) {
    const i = y * W + x, n1 = fbm(x / 64, y / 64, 1, 5, 16, 4), run = fbm(x / 26 + 3, y / 128, 5, 4, 0, 2) * ss(0, 40, Math.min(x, W - x)) + .4 * (1 - ss(0, 40, Math.min(x, W - x)));   // fade streaks out at the wrap
    H[i] += (n1 - .5) * 2; const d = sat(ss(.45, .75, run) * .6 + ss(.5, .8, n1) * .45); [.34, .325, .30].forEach((v, c) => { A[c][i] = mix(v * T[i], [.05, .042, .035][c], d) * (.9 + .2 * n1); });
    // the other half: overlapping scabs lying along the length, with straight plate edges still showing through in places
    const j = (y + Hh) * W + x, wx = (fbm(x / 128, y / 64, 11, 3, 8, 4) - .5) * 1.6, [d1, d2, idc] = worley(x / 128 + wx * .8, y / 10.6667 + wx * 1.5, .5, 8, 24), edge = d2 - d1, folds = ridge(x / 128 + wx * .4, y / 16, 21, 4, 8, 16), old = ss(.56, .66, fbm(x / 128, y / 64, 31, 3, 8, 4));
    H[j] = mix(1.8 * ss(0, .5, edge) + idc * 2.4 + folds * 9 + (n1 - .5) * 7, H[i] * 1.0 + 2, old * .85); const cav = 1 - ss(0, .22, edge); const s = .5 + .5 * folds; [.20, .175, .150].forEach((v, c) => { A[c][j] = mix(mix(v * s * (.80 + .3 * idc), [.030, .022, .018][c], cav * .45 + .4 * ss(.5, .8, n1)), A[c][i] * .75, old * .7); });
  }
  const nm = (() => { const a = normals(H.subarray(0, W * Hh), W, Hh, .55, true, true), b = normals(H.subarray(W * Hh), W, Hh, .55, true, true); return [0, 1].map(k => { const o = new Float32Array(S); o.set(a[k]); o.set(b[k], W * Hh); return o; }); })();
  const ta = texture(0, W, Hh * 2, A, { levels: 8 }), tn = texture(1, W, Hh * 2, nm, { levels: 8, normal: true }); litPreview(ta, tn, 'long_sheet.png'); save('long', [ta, tn], [mesh]);
}

// ================================================================ the stone: a rock from outside, sawn flat on the side it keeps turned away
if (on('rock')) {
  const r = rng(4141), planes = Array.from({ length: 22 }, () => ({ n: nrm([r() - .5, r() - .5, r() - .5]), d: .80 + r() * .34 })), CUT = .30;
  const shape = d => { let q = 1.18; for (const p of planes) { const c = dot(d, p.n); if (c > .05) q = Math.min(q, p.d / c); } q = mix(q, .98, .22); q *= 1 + .34 * (fbm(d[0] * 1.6 + 5, d[1] * 1.6 + 5, d[2] * 1.6 + 5, 4) - .5) + .07 * (ridge(d[0] * 4 + 9, d[1] * 4 + 9, d[2] * 4 + 9, 3) - .5); return q * (1 + .16 * d[0]); };
  const dir = (pol, az) => [Math.sin(pol) * Math.cos(az), Math.sin(pol) * Math.sin(az), -Math.cos(pol)], surf = (pol, az) => { const d = dir(pol, az); return mul(d, shape(d)); };
  const rim = az => { let a = 1.2, b = 2.8; for (let k = 0; k < 26; k++) { const m = (a + b) / 2; surf(m, az)[2] < CUT ? a = m : b = m; } return a; };
  const NA = 112, NP = 46, M = new Mesh(), rimPol = [...Array(NA + 1)].map((_, i) => rim((i % NA) / NA * TAU)), rimP = rimPol.map((p, i) => surf(p, (i % NA) / NA * TAU)), id = [];
  // disc map of the rough side: left half of the sheet, centred on the pole that faces the camera at rest
  const uvOut = (k, az) => [.25 + .2425 * k * Math.cos(az), .5 + .485 * k * Math.sin(az)];
  for (let j = 0; j <= NP; j++) { id.push([]); const k = j / NP; for (let i = 0; i <= NA; i++) { const az = i / NA * TAU, at = (kk, a) => { const f = ((a / TAU % 1) + 1) % 1 * NA, q = Math.floor(f), pm = mix(rimPol[q], rimPol[q + 1], f - q); return surf(Math.max(0, kk) * pm, a); }, p = at(k, az), e = .012;
      const c = nrm(p); let u = [c[1], -c[0], 0], n; if (j === 0) { n = nrm(cross(sub(surf(.05, Math.PI / 2), p), sub(surf(.05, 0), p))); if (dot(n, p) < 0) n = mul(n, -1); } else { n = nrm(cross(sub(at(k, az + .03), at(k, az - .03)), sub(at(Math.min(1, k + e), az), at(k - e, az)))); if (dot(n, p) < 0) n = mul(n, -1); }
      // tangent = direction in which u grows: outward at az 0, sideways elsewhere
      const dk = j ? nrm(sub(at(Math.min(1, k + e), az), at(k - e, az))) : [Math.cos(az), Math.sin(az), 0], da = [-Math.sin(az), Math.cos(az), 0]; let t = sub(mul(dk, Math.cos(az)), mul(da, Math.sin(az))); t = nrm(sub(t, mul(n, dot(t, n))));
      let around = 0; for (let q = 0; q < 8; q++) around += Math.hypot(...at(Math.min(1, Math.max(0, k + .09 * Math.sin(q * .785))), az + .3 * Math.cos(q * .785))); around /= 8;
      id[j].push(M.add(p, n, t, uvOut(k, az), sat(.92 + (Math.hypot(...p) - around) * 3.2))); } }
  for (let j = 0; j < NP; j++) for (let i = 0; i < NA; i++) { M.tri(id[j][i], id[j + 1][i], id[j + 1][i + 1]); M.tri(id[j][i], id[j + 1][i + 1], id[j][i + 1]); }
  // the sawn side: right half of the sheet, planar
  const UV = p => [.75 + p[0] * .19, .5 + p[1] * .38], T = [1, 0, 0], Zf = [0, 0, 1], inset = (p, k, z) => [p[0] * k, p[1] * k, z], FLOOR = CUT - .30, ringAt = (k, z, n, ao) => [...Array(NA + 1)].map((_, i) => { const p = inset(rimP[i], k, z), nn = n === 0 ? Zf : nrm([-rimP[i][0], -rimP[i][1], 0]); return M.add(p, nn, n === 0 ? T : [nn[1], -nn[0], 0], n === 0 ? UV(p) : [.52 + (i / NA) * .46, .5 + z], ao); });
  const join = (a, b) => { for (let i = 0; i < NA; i++) { M.tri(a[i], b[i], b[i + 1]); M.tri(a[i], b[i + 1], a[i + 1]); } };
  join(ringAt(1, CUT, 0, .9), ringAt(.91, CUT, 0, .9)); join(ringAt(.91, CUT, 1, .55), ringAt(.90, FLOOR, 1, .16)); { const a = ringAt(.90, FLOOR, 0, .16), c = M.add([0, 0, FLOOR], Zf, T, UV([0, 0]), .3); for (let i = 0; i < NA; i++) M.tri(a[i], a[i + 1], c); }
  // the wall of doorways, stepping back row by row like seats. Everything is on one grid; nothing natural is
  const inside = (x, y, k) => { const a = (Math.atan2(y, x) / TAU + 1) % 1 * NA, i = Math.floor(a), R = mix(Math.hypot(rimP[i][0], rimP[i][1]), Math.hypot(rimP[i + 1][0], rimP[i + 1][1]), a - i); return Math.hypot(x, y) < R * k; }, CX = .076, CY = .098, NX = 32, NY = 24, cell = {}, key = (i, j) => i + ',' + j;
  for (let j = 0; j < NY; j++) for (let i = 0; i < NX; i++) { const x0 = (i - NX / 2) * CX, y0 = (j - NY / 2) * CY; if ([[0, 0], [1, 0], [1, 1], [0, 1]].every(([a, b]) => inside(x0 + a * CX, y0 + b * CY, .875)) && !(vn(i * .33 + 3, j * .42 + 8) > .80)) cell[key(i, j)] = { x0, y0, z: CUT - .035 - .042 * Math.floor(j / 3), i, j }; }
  const L = Object.values(cell); let lamps = 0; const lampsAt = L.filter(() => r() < .34), maxOrder = lampsAt.length, order = new Map([...lampsAt].sort((a, b) => b.j - a.j || a.i - b.i).map((c, k) => [c, k / maxOrder * .93 + .02])), lonely = lampsAt.filter(c => Math.abs(c.i - NX / 2 + 3) < 2 && Math.abs(c.j - 9) < 2)[0];
  for (const c of L) {
    const { x0, y0, z, i, j } = c, x1 = x0 + CX, y1 = y0 + CY, a0 = x0 + CX * .24, a1 = x1 - CX * .24, b0 = y0 + CY * .13, b1 = y1 - CY * .20, zb = z - .085, lit = order.has(c), od = c === lonely ? 1 : order.get(c) || 0, V = (x, y, zz) => [x, y, zz], fr = (P) => M.quad(P, Zf, P.map(UV), .85);
    fr([V(x0, y0, z), V(x1, y0, z), V(a1, b0, z), V(a0, b0, z)]); fr([V(a0, b1, z), V(a1, b1, z), V(x1, y1, z), V(x0, y1, z)]); fr([V(x0, y0, z), V(a0, b0, z), V(a0, b1, z), V(x0, y1, z)]); fr([V(a1, b0, z), V(x1, y0, z), V(x1, y1, z), V(a1, b1, z)]);
    const s = e => ({ e: lit ? e : 0, o: od, tint: .8 }), low = .20, top = .015, out = .02;                              // lamplight spilled on the inner faces, strongest at the foot
    M.quad([V(a0, b0, zb), V(a1, b0, zb), V(a1, b1, zb), V(a0, b1, zb)], Zf, [[a0, b0], [a1, b0], [a1, b1], [a0, b1]].map(UV), [.05, .05, .02, .02], [s(low), s(low), s(top), s(top)]);
    M.quad([V(a0, b0, z), V(a1, b0, z), V(a1, b0, zb), V(a0, b0, zb)], [0, 1, 0], [[a0, b0], [a1, b0], [a1, b0 + .08], [a0, b0 + .08]].map(UV), [.30, .30, .04, .04], [s(out), s(out), s(low), s(low)]); M.quad([V(a0, b1, z), V(a1, b1, z), V(a1, b1, zb), V(a0, b1, zb)], [0, -1, 0], [[a0, b1], [a1, b1], [a1, b1 - .08], [a0, b1 - .08]].map(UV), [.25, .25, .02, .02], s(top));
    M.quad([V(a0, b0, z), V(a0, b1, z), V(a0, b1, zb), V(a0, b0, zb)], [1, 0, 0], [[a0, b0], [a0, b1], [a0 + .08, b1], [a0 + .08, b0]].map(UV), [.22, .20, .02, .04], [s(out), s(0), s(top), s(low)]); M.quad([V(a1, b0, z), V(a1, b1, z), V(a1, b1, zb), V(a1, b0, zb)], [-1, 0, 0], [[a1, b0], [a1, b1], [a1 - .08, b1], [a1 - .08, b0]].map(UV), [.22, .20, .02, .04], [s(out), s(0), s(top), s(low)]);
    if (lit) { const m = mix(a0, a1, .38 + r() * .24), h = .0055, y = b0 + .006, zz = zb + .03; M.quad([V(m - h, y, zz), V(m + h, y, zz), V(m + h, y + h * 2.6, zz), V(m - h, y + h * 2.6, zz)], Zf, undefined, 1, { e: 1, o: od, tint: .1 }); lamps++; }
    for (const [di, dj, P, n] of [[-1, 0, [V(x0, y0, z), V(x0, y1, z)], [-1, 0, 0]], [1, 0, [V(x1, y0, z), V(x1, y1, z)], [1, 0, 0]], [0, -1, [V(x0, y0, z), V(x1, y0, z)], [0, -1, 0]], [0, 1, [V(x0, y1, z), V(x1, y1, z)], [0, 1, 0]]]) { const o = cell[key(i + di, j + dj)], zl = o ? o.z : FLOOR; if (zl < z - 1e-4) M.quad([P[0], P[1], [P[1][0], P[1][1], zl], [P[0][0], P[0][1], zl]], n, [P[0], P[1], add(P[1], [.05, .05, 0]), add(P[0], [.05, .05, 0])].map(UV), [.7, .7, .25, .25]); }
  }
  const mesh = M.pack(1); log('rock mesh', M.info, L.length, 'doorways', lamps, 'lamps');
  const W = 1024, Hh = 512, S = W * Hh, H = new Float32Array(S), A = [0, 1, 2].map(() => new Float32Array(S)), craters = Array.from({ length: 70 }, () => ({ c: nrm([r() - .5, r() - .5, -r() * .9 + .2]), s: .025 + .10 * r() ** 3 }));
  for (let y = 0; y < Hh; y++) for (let x = 0; x < W; x++) {
    const i = y * W + x; let h, c, cav;
    if (x < 512) { const a = (x + .5) / 512 * 2 - 1, b = (y + .5) / 512 * 2 - 1, k = Math.min(1.03, Math.hypot(a, b) / .97), az = Math.atan2(b, a), d = dir(k * 1.95, az), n1 = fbm(d[0] * 7 + 3, d[1] * 7 + 3, d[2] * 7 + 3, 6), n2 = ridge(d[0] * 5 + 1, d[1] * 5 + 1, d[2] * 5 + 1, 5), n3 = fbm(d[0] * 30, d[1] * 30 + 40, d[2] * 30 + 40, 3); h = n1 * 9 + n2 * 7 + n3 * 2.4; for (const q of craters) { const dd = Math.acos(Math.min(1, dot(d, q.c))) / q.s; if (dd < 1.5) h += q.s * 95 * (dd < 1 ? dd * dd - 1 + .22 : .22 * (1 - ss(1, 1.5, dd))); } cav = ss(.62, .2, n2) * .5; const t = .55 + .7 * n1 + .25 * (n3 - .5); c = [.165, .150, .135].map((v, q) => v * t * (1 - cav) + (q === 0 ? .010 * ss(.55, .75, n1) : 0)); }
    else { const u = x - 512, n1 = fbm(u / 60, y / 60, 3, 5), saw = vn(y * .55 + n1 * 2, 7) * .9 + vn(y * .13, 9) * 1.2, n3 = fbm(u / 9, y / 9, 8, 3), chip = ss(.66, .74, n1); h = saw + n3 * 1.6 + n1 * 2 - chip * 4; cav = ss(.5, .8, fbm(u / 14, y / 70, 5, 4)) * .55; const t = .82 + .35 * n1 + .1 * (saw - 1); c = [.205, .188, .165].map(v => v * t * (1 - cav)); }
    H[i] = h; for (let q = 0; q < 3; q++) A[q][i] = c[q];
  }
  const nm = normals(H, W, Hh, .62, false, false), ta = texture(0, W, Hh, A, { levels: 7 }), tn = texture(1, W, Hh, nm, { levels: 7, normal: true }); litPreview(ta, tn, 'rock_sheet.png'); save('rock', [ta, tn], [mesh]);
}

// ================================================================ lights on two night sides. x = light, y = order
if (on('lights')) {
  const N = 1024, make = () => [new Float32Array(N * N), new Float32Array(N * N)], dotAt = (m, x, y, b, s) => { const X = Math.round(x), Y = Math.round(y), q = Math.ceil(s * 2.6); for (let j = -q; j <= q; j++) for (let i = -q; i <= q; i++) if (X + i >= 0 && X + i < N && Y + j >= 0 && Y + j < N) { const d = ((X + i - x) ** 2 + (Y + j - y) ** 2) / (s * s), k = (Y + j) * N + X + i; m[k] = Math.max(m[k], b * Math.exp(-d)); } };
  const show = (t, f) => { const d = decode(t); png(N, N, (x, y) => { const [a, b] = d.at(x, y); return [a, a * .5 + b * .25, b * .5]; }, f); };
  { // the ocean world: towns, coast roads, and one perfect square of lamps out at sea
    const [m, o] = make(), r = rng(52), cx = 455, cy = 565, land = (x, y) => fbm(x / 190 + 2, y / 190 + 6, 1, 5);
    for (let k = 0; k < 60000; k++) { const x = r() * N, y = r() * N, l = land(x, y), coast = 1 - Math.min(1, Math.abs(l - .55) / .035), town = ss(.52, .85, vn(x / 26, y / 26, 4)) * ss(.35, .7, vn(x / 90, y / 90, 9)) * 3.2; if (l > .50 && Math.hypot(x - cx, y - cy) > 105 && r() < coast * .10 + town * .5 * ss(.49, .54, l)) dotAt(m, x, y, .22 + .78 * r() ** 3, .65 + .5 * r()); }
    const co = Math.cos(.21), si = Math.sin(.21), G = 6, ST = 10.5; for (let j = -G; j <= G; j++) for (let i = -G; i <= G; i++) dotAt(m, cx + (i * co - j * si) * ST, cy + (i * si + j * co) * ST, i || j ? .50 + .16 * h3(i, j, 2) : .75, .85);
    for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const d = Math.hypot(x - cx, y - cy), w = worley(x / 74, y / 74, .5), i = y * N + x, u = ((x - cx) * co + (y - cy) * si) / ST, v = (-(x - cx) * si + (y - cy) * co) / ST, c = Math.max(Math.abs(u), Math.abs(v)); o[i] = c < .5 ? 1 : c < G + .5 ? .96 - Math.round(c) * .025 : Math.floor(sat(1 - (d - 134) / 560 + (w[2] - .5) * .22) * 5.99) * .13 + .03 + w[2] * .05; }
    const t = texture(1, N, N, [m, o]); show(t, 'lights_sea.png');
    // the red world: no towns, only points, thick along lines nobody has explained. Order spreads from one of them
    const [p, q] = make(), sx = 380, sy = 470; for (let k = 0; k < 90000; k++) { const x = r() * N, y = r() * N, v = ridge(x / 230 + 3, y / 230 + 1, 2, 3), w = Math.pow(ss(.50, .93, v), 2.2), d = Math.hypot(x - sx, y - sy); if (d > 26 && r() < w * .42 + .010) dotAt(p, x, y, .30 + .70 * r() ** 2, .70 + .45 * r()); } dotAt(p, sx, sy, 1, 1.7);
    for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const d = Math.hypot(x - sx, y - sy); q[y * N + x] = d < 9 ? 0 : sat(.05 + Math.pow(d / 760, .8) * .85 + (vn(x / 40, y / 40, 3) - .5) * .16); }
    const t2 = texture(1, N, N, [p, q]); show(t2, 'lights_red.png');
    // the message, one unit per 1/35 of the period: three short, three long, three short, then a wait
    const U = 35, code = [1, 0, 1, 0, 1, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 1], mw = 256, mh = 32, mo = new Float32Array(mw * mh); for (let y = 0; y < mh; y++) for (let x = 0; x < mw; x++) mo[y * mw + x] = code[Math.floor((x + .5) / mw * U)] || 0;
    save('lights', [t, t2, texture(2, mw, mh, [mo], { levels: 1 })], []);
  }
}

// ================================================================ the storm: x = cloud cover wound into a spiral, y = fine billows
if (on('storm')) {
  const N = 512, X = new Float32Array(N * N), Y = new Float32Array(N * N);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const a = (x + .5) / N * 2 - 1, b = (y + .5) / N * 2 - 1, r = Math.hypot(a, b) + 1e-4, an = Math.atan2(b, a), w = an + 3.4 * Math.log(r + .06), q = [Math.cos(w), Math.sin(w)], lr = Math.log(r + .10) * 2.4, big = fbm(q[0] * 1.35 + 5, q[1] * 1.35 + 5, lr + 10, 5), arm = .5 + .5 * Math.cos(2 * w + 2.2 * (big - .5) + .6 * lr), fil = ridge(q[0] * 3.2 + 5, q[1] * 3.2 + 5, lr * 2.2 + 20, 4);
    X[y * N + x] = sat(.55 * ss(.30, .72, big) + .34 * arm * (.5 + big) + .30 * (fil - .45)); const wx = fbm(a * 5 + 9, b * 5 + 9, 1, 3), bil = [0, 1, 2, 3, 4].reduce((s, k) => s + Math.abs(2 * vn((a * 4 + wx * 1.6 + 20) * 2 ** k, (b * 4 + wx * 1.6 + 20) * 2 ** k, k * 3.3) - 1) * .5 ** k, 0) / 1.94; Y[y * N + x] = sat(1.75 * bil + .75 * (wx - .5) + .02);
  }
  const t = texture(1, N, N, [X, Y]), d = decode(t); png(N * 2, N, (x, y) => { const v = d.at(x % N, y)[x < N ? 0 : 1]; return [v, v, v]; }, 'storm.png'); save('storm', [t], []);
}

// ================================================================ footprints: one crater, repeated by the shader
if (on('tracks')) {
  const N = 256, H = new Float32Array(N * N); for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) { const a = (x + .5) / N * 2 - 1, b = (y + .5) / N * 2 - 1, an = Math.atan2(b, a), d = Math.hypot(a, b) / (.60 * (1 + .07 * (fbm(Math.cos(an) * 1.8 + 4, Math.sin(an) * 1.8 + 4, 1, 3) - .5))), n = fbm(a * 5 + 9, b * 5 + 9, 2, 5); H[y * N + x] = (d < 1 ? -26 * (1 - d ** 2.6) + 8 : 8 * Math.exp(-(d - 1) * 6.5)) * ss(1, .84, Math.max(Math.abs(a), Math.abs(b))) + (n - .5) * 7 * ss(1.5, .9, d); }
  const nm = normals(H, N, N, .75, false, false), t = texture(1, N, N, nm, { normal: true }), d = decode(t); png(N, N, (x, y) => { const m = d.at(x, y).map(v => v * 2 - 1), l = Math.max(0, m[0] * -.8 + Math.sqrt(Math.max(0, 1 - m[0] * m[0] - m[1] * m[1])) * .6); return [l, l, l]; }, 'crater.png'); save('tracks', [t], []);
}

// ================================================================ the signalman: NASA's public-domain suit from the prototype, posed once
if (on('crew')) {
  globalThis.window = {}; (0, eval)(fs.readFileSync(path.join(proto, 'shared/suit.js'), 'utf8')); const G = window.JSuit, B = zlib.inflateRawSync(Buffer.from(G.lod[1], 'base64')), D = Math.PI / 180;
  const matMul = (a, b) => { const o = []; for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c === 3 ? a[r * 4 + 3] : 0); return o; };
  const joint = (j, x, z) => { const cx = Math.cos(x), sx = Math.sin(x), cz = Math.cos(z), sz = Math.sin(z), m = [cz, -sz * cx, sz * sx, sz, cz * cx, -cz * sx, 0, sx, cx], o = []; for (let r = 0; r < 3; r++) o.push(m[r * 3], m[r * 3 + 1], m[r * 3 + 2], j[r] - (m[r * 3] * j[0] + m[r * 3 + 1] * j[1] + m[r * 3 + 2] * j[2])); return o; };
  // limp, as a body floats: knees drawn up unevenly, arms adrift, chin down
  const pose = [[0, 0], [7, 3], [18, -9], [-34, -26], [26, 0], [8, -6], [-12, 44], [38, 0], [14, 8], [-34, -10], [44, 0], [18, 0], [-10, 7], [20, 0], [14, 0]], X = []; for (let b = 0; b < 15; b++) { const l = joint(G.joints[b], pose[b][0] * D, pose[b][1] * D); X[b] = G.parent[b] < 0 ? l : matMul(X[G.parent[b]], l); }
  const at = (m, p, w) => [0, 1, 2].map(r => m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + (w ? m[r * 4 + 3] : 0)), M = new Mesh(), map = new Map(), n = B.length / 16, ids = [];
  const tint = [.80, .50, .20, .62, .34];
  for (let i = 0; i < n; i++) { const k = B.toString('latin1', i * 16, i * 16 + 14); if (!map.has(k)) { const o = i * 16, p = [0, 1, 2].map(c => B.readInt16LE(o + c * 2) / G.scale), q = [0, 1, 2].map(c => B.readInt8(o + 6 + c) / 127), ao = B[o + 9] / 255, mat = B[o + 10], a = B[o + 11], b = B[o + 12], w = B[o + 13] / 255, P = add(mul(at(X[a], p, 1), 1 - w), mul(at(X[b], p, 1), w)), Q = nrm(add(mul(at(X[a], q, 0), 1 - w), mul(at(X[b], q, 0), w))); const ax = Math.abs(q[0]) > Math.abs(q[2]) ? [p[2], p[1]] : [p[0], p[1]]; let t = nrm(cross([0, 1, 0], Q)); if (Math.abs(Q[1]) > .95) t = nrm(cross([1, 0, 0], Q)); map.set(k, M.add(P, Q, t, [ax[0] * 1.15, ax[1] * 1.15], ao, { tint: tint[mat], b: mat === 1 ? 1 : 0 })); } ids.push(map.get(k)); }
  for (let i = 0; i < n; i += 3) M.i.push(ids[i], ids[i + 1], ids[i + 2]); let out = 0; for (let i = 0; i < n; i += 3) { const [a, b, c] = [0, 1, 2].map(k => M.v[M.i[i + k]]); if (dot(cross(sub(b.p, a.p), sub(c.p, a.p)), add(a.n, b.n)) < 0) out++; } if (out > n / 6) { for (let i = 0; i < n; i += 3) [M.i[i + 1], M.i[i + 2]] = [M.i[i + 2], M.i[i + 1]]; } log('suit winding against normals:', out, 'of', n / 3);
  const lamp = at(X[2], [.115, .735, .10], 1), mesh = M.pack(1, [...lamp, 0]); log('crew mesh', M.info, 'lamp', lamp.map(v => v.toFixed(3)).join(' '));
  const N = 256, H = new Float32Array(N * N); for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) H[y * N + x] = 9 * ridge(x / 64, y / 42.6667, 2, 4, 4, 6) + 4 * fbm(x / 16, y / 16, 5, 3, 16, 16) + (x % 64 < 2 ? -2 : 0); const nm = normals(H, N, N, 1.1, true, true); save('crew', [texture(1, N, N, nm, { normal: true })], [mesh]);
}
