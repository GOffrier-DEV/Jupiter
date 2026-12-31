// Bakes media/hud.bin: one signed-distance-field atlas holding the interface font in two weights, plus kerning and metrics.
// Source: the Oxanium WOFF2 files embedded in the prototype (examples/shared/fonts.css). SIL Open Font License 1.1, notice in media/hud_font.txt.
// Usage: node tools/hud.mjs [examples folder] [preview.pgm]
import fs from 'fs'; import path from 'path'; import zlib from 'zlib'; import { fileURLToPath } from 'url';
const here = path.dirname(fileURLToPath(import.meta.url)), ex = process.argv[2] || path.join(here, '../../examples');
const EM = 48, SPREAD = 8, W = 1024, N = 224,   // bytes 32..255: Latin-1, with the Windows punctuation (curly quotes, dashes, ellipsis, trade mark) in 128..159
  HIGH = [0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178], CHARS = [...Array(N).keys()].map(i => i + 32).map(c => c >= 128 && c < 160 ? HIGH[c - 128] : c);

// ---- WOFF2: brotli plus a transformed glyf table (W3C WOFF 2.0, section 5.1)
const TAGS = 'cmap head hhea hmtx maxp name OS/2 post cvt# fpgm glyf loca prep CFF# VORG EBDT EBLC gasp hdmx kern LTSH PCLT VDMX vhea vmtx BASE GDEF GPOS GSUB'.split(' ').map(s => s.replace('#', ' '));
function woff2(b) {
  let p = 48; const u128 = () => { let v = 0; for (;;) { const c = b[p++]; v = v * 128 + (c & 127); if (!(c & 128)) return v; } }, dir = [];
  for (let i = b.readUInt16BE(12); i--;) { const f = b[p++], tag = (f & 63) === 63 ? b.toString('latin1', p, p += 4) : TAGS[f & 63], ver = f >> 6; let size = u128(); const outline = tag === 'glyf' || tag === 'loca'; if (outline ? ver === 0 : ver) size = u128(); dir.push([tag, size, ver]); }
  const d = zlib.brotliDecompressSync(b.subarray(p, p + b.readUInt32BE(20))), t = {}; let q = 0; for (const [tag, size, ver] of dir) { t[tag] = d.subarray(q, q + size); q += size; if (tag === 'glyf' && ver) throw Error('expected a transformed glyf table'); if (tag === 'hmtx' && ver) throw Error('transformed hmtx'); }
  return t;
}
function font(b) {
  const t = woff2(b), upm = t.head.readUInt16BE(18), g = t.glyf, n = g.readUInt16BE(4); let o = 36;
  const st = [...Array(7).keys()].map(i => { const l = g.readUInt32BE(8 + i * 4), s = g.subarray(o, o + l); o += l; return s; }), at = st.map(() => 0), [CONT, PTS, FLAG, GLYPH, COMP] = [0, 1, 2, 3, 4];
  const u8 = s => st[s][at[s]++], u16 = s => (at[s] += 2, st[s].readUInt16BE(at[s] - 2)), s16 = s => (at[s] += 2, st[s].readInt16BE(at[s] - 2)), u255 = s => { const c = u8(s); return c === 253 ? u16(s) : c === 255 ? u8(s) + 253 : c === 254 ? u8(s) + 506 : c; };
  const glyphs = [];
  for (let i = 0; i < n; i++) {
    const nc = s16(CONT); if (!nc) { glyphs.push({ c: [] }); continue; }
    if (nc < 0) { const parts = []; let f, instr = false; do { f = u16(COMP); const gid = u16(COMP); if (!(f & 2)) throw Error('point-matched composite'); const dx = f & 1 ? s16(COMP) : u8(COMP) << 24 >> 24, dy = f & 1 ? s16(COMP) : u8(COMP) << 24 >> 24; let m = [1, 0, 0, 1]; const f2 = () => s16(COMP) / 16384; if (f & 8) { m[0] = m[3] = f2(); } else if (f & 0x40) { m[0] = f2(); m[3] = f2(); } else if (f & 0x80) m = [f2(), f2(), f2(), f2()]; instr = instr || !!(f & 0x100); parts.push({ gid, dx, dy, m }); } while (f & 0x20); if (instr) u255(GLYPH); glyphs.push({ parts }); continue; }
    const ends = []; for (let k = 0; k < nc; k++) ends.push(u255(PTS)); let x = 0, y = 0; const c = [], w = (a, s) => a & 1 ? s : -s;
    for (const m of ends) { const pts = []; for (let k = 0; k < m; k++) { const fl = u8(FLAG), f = fl & 127; let dx, dy;
      if (f < 10) { dx = 0; dy = w(f, ((f & 14) << 7) + u8(GLYPH)); } else if (f < 20) { dx = w(f, (((f - 10) & 14) << 7) + u8(GLYPH)); dy = 0; }
      else if (f < 84) { const q = f - 20, a = u8(GLYPH); dx = w(f, 1 + (q & 0x30) + (a >> 4)); dy = w(f >> 1, 1 + ((q & 12) << 2) + (a & 15)); }
      else if (f < 120) { const q = f - 84; dx = w(f, 1 + (Math.floor(q / 12) << 8) + u8(GLYPH)); dy = w(f >> 1, 1 + (((q % 12) >> 2) << 8) + u8(GLYPH)); }
      else if (f < 124) { const a = u8(GLYPH), b2 = u8(GLYPH), c2 = u8(GLYPH); dx = w(f, (a << 4) + (b2 >> 4)); dy = w(f >> 1, ((b2 & 15) << 8) + c2); }
      else { dx = w(f, (u8(GLYPH) << 8) + u8(GLYPH)); dy = w(f >> 1, (u8(GLYPH) << 8) + u8(GLYPH)); }
      x += dx; y += dy; pts.push([x, y, !(fl & 128)]); } c.push(pts); }
    u255(GLYPH); glyphs.push({ c });                                    // instruction bytes live in their own stream
  }
  const outline = i => { const G = glyphs[i]; return G.c || G.parts.flatMap(({ gid, dx, dy, m }) => outline(gid).map(c => c.map(([x, y, on]) => [x * m[0] + y * m[2] + dx, x * m[1] + y * m[3] + dy, on]))); };
  // cmap format 4
  const cm = t.cmap, map = {}; for (let i = 0; i < cm.readUInt16BE(2); i++) { const s = cm.readUInt32BE(8 + i * 8); if (cm.readUInt16BE(s) !== 4) continue; const sc = cm.readUInt16BE(s + 6) / 2; for (let k = 0; k < sc; k++) { const e = cm.readUInt16BE(s + 14 + k * 2), a = cm.readUInt16BE(s + 16 + (sc + k) * 2), dl = cm.readUInt16BE(s + 16 + (2 * sc + k) * 2), rp = s + 16 + (3 * sc + k) * 2, ro = cm.readUInt16BE(rp); for (let c = a; c <= e && c < 65535; c++) { let id = ro ? cm.readUInt16BE(rp + ro + (c - a) * 2) : c; if (ro && !id) continue; map[c] = (id + dl) & 65535; } } }
  const nh = t.hhea.readUInt16BE(34), adv = i => t.hmtx.readUInt16BE(Math.min(i, nh - 1) * 4);
  // GPOS pair adjustment, first glyph's x advance
  const G = t.GPOS, R = o => G.readUInt16BE(o), ll = R(8), pairs = [], pop = v => { let c = 0; for (; v; v &= v - 1) c++; return c; };
  const cov = (o, g) => { if (R(o) === 1) { for (let i = 0; i < R(o + 2); i++) if (R(o + 4 + i * 2) === g) return i; } else for (let i = 0; i < R(o + 2); i++) { const r = o + 4 + i * 6; if (g >= R(r) && g <= R(r + 2)) return R(r + 4) + g - R(r); } return -1; };
  const cls = (o, g) => { if (R(o) === 1) { const s = R(o + 2); return g >= s && g < s + R(o + 4) ? R(o + 6 + (g - s) * 2) : 0; } for (let i = 0; i < R(o + 2); i++) { const r = o + 4 + i * 6; if (g >= R(r) && g <= R(r + 2)) return R(r + 4); } return 0; };
  for (let i = 0; i < R(ll); i++) { const L = ll + R(ll + 2 + i * 2); let ty = R(L); for (let k = 0; k < R(L + 4); k++) { let s = L + R(L + 6 + k * 2), y = ty; if (y === 9) { y = R(s + 2); s += G.readUInt32BE(s + 4); } if (y === 2) pairs.push(s); } }
  const kern = (a, b) => { for (const s of pairs) { const ci = cov(s + R(s + 2), a); if (ci < 0) continue; const v1 = R(s + 4), sz = (pop(v1) + pop(R(s + 6))) * 2, off = pop(v1 & 3) * 2, get = o => v1 & 4 ? G.readInt16BE(o + off) : 0;
      if (R(s) === 1) { const ps = s + R(s + 10 + ci * 2); for (let i = 0; i < R(ps); i++) { const r = ps + 2 + i * (2 + sz); if (R(r) === b) return get(r + 2); } }
      else { const c1 = cls(s + R(s + 8), a), c2 = cls(s + R(s + 10), b); return get(s + 16 + (c1 * R(s + 14) + c2) * sz); } } return 0; };
  return { upm, map, outline, adv, kern };
}

// ---- distance field: contours become short pieces, pieces buried inside an overlap are dropped, then exact distance per texel
const flatten = (contours, k) => contours.map(c => {
  const p = []; c.forEach((a, i) => { const b = c[(i + 1) % c.length]; p.push(a); if (!a[2] && !b[2]) p.push([(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, true]); });
  const s = p.findIndex(a => a[2]), q = p.slice(s).concat(p.slice(0, s)), out = []; q.push(q[0]);
  for (let i = 0; i + 1 < q.length;) { const a = q[i], m = q[i + 1], b = m[2] ? m : q[i + 2], L = Math.hypot(b[0] - a[0], b[1] - a[1]) * k + (m[2] ? 0 : 4), n = Math.max(1, Math.ceil(L / 1.5)); for (let j = 0; j < n; j++) { const t = j / n, u = 1 - t; out.push(m[2] ? [(a[0] * u + b[0] * t) * k, (a[1] * u + b[1] * t) * k] : [(a[0] * u * u + 2 * m[0] * u * t + b[0] * t * t) * k, (a[1] * u * u + 2 * m[1] * u * t + b[1] * t * t) * k]); } i += m[2] ? 1 : 2; }
  return out; });
function field(poly) {
  let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; const all = []; for (const c of poly) c.forEach((a, i) => { const b = c[(i + 1) % c.length]; all.push([a[0], a[1], b[0], b[1]]); x0 = Math.min(x0, a[0]); x1 = Math.max(x1, a[0]); y0 = Math.min(y0, a[1]); y1 = Math.max(y1, a[1]); });
  const inside = (x, y) => { let w = 0; for (const [ax, ay, bx, by] of all) { if (ay <= y !== by <= y) { const s = (bx - ax) * (y - ay) - (x - ax) * (by - ay); if (ay <= y ? s > 0 : s < 0) w += ay <= y ? 1 : -1; } } return w !== 0; };
  const edge = all.filter(([ax, ay, bx, by]) => { const l = Math.hypot(bx - ax, by - ay); if (l < 1e-6) return false; const mx = (ax + bx) / 2, my = (ay + by) / 2, nx = (by - ay) / l * .02, ny = (ax - bx) / l * .02; return inside(mx + nx, my + ny) !== inside(mx - nx, my - ny); });
  const ox = Math.floor(x0) - SPREAD, top = Math.ceil(y1) + SPREAD, w = Math.ceil(x1) + SPREAD - ox, h = top - Math.floor(y0) + SPREAD, px = new Uint8Array(w * h);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) { const x = ox + i + .5, y = top - j - .5; let d = 1e9; for (const [ax, ay, bx, by] of edge) { const dx = bx - ax, dy = by - ay, t = Math.min(1, Math.max(0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy))), ex = x - ax - dx * t, ey = y - ay - dy * t; d = Math.min(d, ex * ex + ey * ey); } d = Math.sqrt(d) * (inside(x, y) ? 1 : -1); px[j * w + i] = Math.max(0, Math.min(255, Math.round((.5 + d / (2 * SPREAD)) * 255))); }
  return { px, w, h, ox, oy: -top };
}
const circle = (r, dir) => [...Array(96).keys()].map(i => { const a = dir * i * Math.PI / 48; return [r * Math.cos(a), r * Math.sin(a)]; });

// Writes one atlas for two faces, each with { upm, map, outline, adv, kern }. tools/blades.mjs uses it as well, with another font.
export function bake(faces, file, preview) {
  const cells = [], lost = new Set(); for (const F of faces) F.id = c => F.map[c] || (lost.add(c), F.map[63]);   // what the font lacks shows as a question mark
  for (const F of faces) for (const c of CHARS) { const id = F.id(c); if (c > 159 && c < 256 && !F.map[c]) throw Error('no glyph for ' + c); const o = flatten(F.outline(id), EM / F.upm); cells.push({ ...(o.length ? field(o) : { w: 0, h: 0, ox: 0, oy: 0 }), adv: F.adv(id) / F.upm }); }
  cells.push({ ...field([circle(26.9, 1), circle(23.1, -1)]), adv: 0 });                    // button ring, two texels per pixel: radius 12.5, stroke 1.9
  cells.push({ px: new Uint8Array(64).fill(255), w: 8, h: 8, ox: 0, oy: 0, adv: 0 });      // solid, for every flat shape
  let x = 0, y = 0, row = 0; for (const c of [...cells].sort((a, b) => b.h - a.h)) { if (x + c.w > W) { x = 0; y += row + 1; row = 0; } c.x = x; c.y = y; x += c.w + 1; row = Math.max(row, c.h); }
  const H = 1 << Math.ceil(Math.log2(y + row)), atlas = Buffer.alloc(W * H); for (const c of cells) for (let j = 0; j < c.h; j++) for (let i = 0; i < c.w; i++) atlas[(c.y + j) * W + c.x + i] = c.px[j * c.w + i];

  // header: magic, width, height, characters per face, em, spread; glyphs: u16 x y w h, float left, top, advance (em = 1); kerning: s8 [2][N][N] in 1/512 em; atlas
  const head = Buffer.alloc(24); [0x48554431, W, H, N, EM, SPREAD].forEach((v, i) => head.writeUInt32BE(v, i * 4));
  const gl = Buffer.alloc(cells.length * 20); cells.forEach((c, i) => { [c.x, c.y, c.w, c.h].forEach((v, k) => gl.writeUInt16BE(v, i * 20 + k * 2)); [c.ox / EM, c.oy / EM, c.adv].forEach((v, k) => gl.writeFloatBE(v, i * 20 + 8 + k * 4)); });
  const kn = Buffer.alloc(2 * N * N); let used = 0; faces.forEach((F, f) => CHARS.forEach((a, i) => CHARS.forEach((b, j) => { const v = Math.max(-128, Math.min(127, Math.round(F.kern(F.id(a), F.id(b)) / F.upm * 512))); if (v) used++; kn.writeInt8(v, (f * N + i) * N + j); })));
  fs.writeFileSync(file, Buffer.concat([head, gl, kn, atlas]));
  console.log(`atlas ${W}x${H}, ${y + row} rows used, ${cells.length} cells, ${used} kerning pairs, AV ${kn.readInt8((33 * N) + 54)}/512 em, not in the font: ${[...lost].filter(c => c).map(c => c.toString(16)).join(" ") || "none"}`);
  if (preview) fs.writeFileSync(preview, Buffer.concat([Buffer.from(`P5 ${W} ${H} 255\n`), atlas]));
}

if (path.resolve(process.argv[1] || '') === fileURLToPath(import.meta.url)) {
  const css = fs.readFileSync(path.join(ex, 'shared/fonts.css'), 'utf8'), faces = [500, 600].map(w => { const m = css.match(new RegExp(`'Oxanium';font-weight:${w};src:url\\(data:font/woff2;base64,([^)]+)`)); if (!m) throw Error('Oxanium ' + w + ' not found'); return font(Buffer.from(m[1], 'base64')); });
  bake(faces, path.join(here, '../media/hud.bin'), process.argv[3]);
}
