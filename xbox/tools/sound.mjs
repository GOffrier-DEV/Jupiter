// Synthesises every sound into media/sound.bin (16-bit big-endian PCM, 24 kHz) and checks the result: peak, DC, clicks at the ends and at the loop point.
// All of it is dull on purpose, as if heard through a hull. Levels here are for resolution only; how faint it plays is decided in src/sound.h.
// Usage: node tools/sound.mjs [folder for .wav previews]
import fs from 'fs'; import path from 'path'; import { fileURLToPath } from 'url';
const here = path.dirname(fileURLToPath(import.meta.url)), R = 24000, TAU = 2 * Math.PI;
let seed = 1; const rnd = () => { seed = Math.imul(seed ^ seed >>> 15, 1 | seed); seed = seed + Math.imul(seed ^ seed >>> 7, 61 | seed) ^ seed; return ((seed ^ seed >>> 14) >>> 0) / 4294967296; }, seeded = n => { seed = n; for (let i = 0; i < 8; i++) seed = (Math.imul(seed, 1664525) + 1013904223) | 0; };
const make = (s, f) => Float64Array.from({ length: Math.round(s * R) }, (_, i) => f(i / R, i)), noise = s => make(s, () => rnd() * 2 - 1);
// Biquads (Audio EQ Cookbook). f may be a function of time. loop = run the ring once to settle, so the output joins its own start exactly.
function filt(x, type, f, q = .707, loop = false) {
  const y = new Float64Array(x.length); let x1 = 0, x2 = 0, y1 = 0, y2 = 0, c, moving = typeof f === 'function';
  const coef = hz => { const w = TAU * Math.min(hz, R * .45) / R, s = Math.sin(w) / (2 * q), k = Math.cos(w), a = 1 + s, b = type === 'lp' ? [(1 - k) / 2, 1 - k, (1 - k) / 2] : type === 'hp' ? [(1 + k) / 2, -1 - k, (1 + k) / 2] : [s, 0, -s]; return [b[0] / a, b[1] / a, b[2] / a, -2 * k / a, (1 - s) / a]; };
  c = coef(moving ? f(0) : f);
  for (let pass = loop ? 0 : 1; pass < 2; pass++) for (let i = 0; i < x.length; i++) { if (moving && !(i & 15)) c = coef(f(i / R)); const v = c[0] * x[i] + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2; x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v; }
  return y;
}
const mix = (...l) => { const o = new Float64Array(Math.max(...l.map(([, a]) => a.length))); for (const [g, a] of l) for (let i = 0; i < a.length; i++) o[i] += a[i] * g; return o; }, gain = (x, f) => x.map((v, i) => v * f(i / R));
const rms = x => Math.sqrt(x.reduce((s, v) => s + v * v, 0) / x.length), unit = x => { const r = rms(x); return x.map(v => v / r); };
const bump = (t, a, b, c) => t <= a || t >= c ? 0 : t < b ? .5 - .5 * Math.cos(Math.PI * (t - a) / (b - a)) : .5 + .5 * Math.cos(Math.PI * (t - b) / (c - b));
const seal = (x, a = .002, b = .02) => { const L = x.length / R; return gain(x, t => Math.min(1, t / a, (L - 1 / R - t) / b)); };      // both ends exactly zero

// ---- the bed: two unrelated channels of far-off rumble and a trace of air, with slow swells. Every rate is a whole number of cycles per loop.
const LOOP = 36, bed = n => { seeded(n); const w = noise(LOOP), cyc = (k, p) => t => Math.sin(TAU * (k * t / LOOP + p)), a = cyc(2, n * .37), b = cyc(3, n * .61), c = cyc(5, n * .17);
  const low = unit(filt(filt(w, 'lp', 95, .6, true), 'lp', 140, .6, true)), mid = unit(filt(filt(w, 'bp', 210, .7, true), 'lp', 420, .5, true)), air = unit(filt(filt(noise(LOOP), 'bp', 900, .5, true), 'lp', 1400, .5, true));
  const hum = make(LOOP, t => [[1967, 1], [1973, .8], [2951, .45], [3943, .3], [5903, .12]].reduce((s, [k, g], i) => s + g * Math.sin(TAU * (k * t / LOOP + i * .23 + n * .11)), 0));   // about 55, 82, 110 and 164 Hz, slightly apart so they beat
  return filt(mix([.8, gain(low, t => 1 + .35 * a(t))], [.62, gain(mid, t => 1 + .45 * b(t))], [.08, gain(air, t => 1 + .5 * c(t))], [.30, gain(hum, t => .7 + .3 * b(t + 5))]), 'hp', 52, .7, true); };
// ---- a lost transmission: speech rhythm, no words, drowned in static
const radio = n => { seeded(n); const L = 2.2 + rnd() * 1.1, syl = []; let t = .22; while (t < L - .45) { const l = .06 + rnd() * .13; syl.push([t, l, 82 + rnd() * 38, 380 + rnd() * 420, 1000 + rnd() * 900, .5 + rnd() * .5]); t += l + .04 + rnd() * (rnd() < .2 ? .34 : .08); }
  const env = t => syl.reduce((s, [a, l, , , , g]) => s + g * bump(t, a - .01, a + l * .35, a + l + .05), 0), at = (k, t) => { let v = syl[0][k]; for (const s of syl) if (t > s[0] - .02) v = s[k]; return v; };
  let ph = 0; const saw = make(L, t => { ph += at(2, t) / R; ph %= 1; return 2 * ph - 1; }), voice = gain(mix([1, filt(saw, 'bp', t => at(3, t), 5)], [.6, filt(saw, 'bp', t => at(4, t), 6)]), env);
  const hiss = filt(noise(L), 'bp', 1300, .7), pops = new Float64Array(hiss.length); for (let i = 0; i < 26; i++) { const p = Math.floor(rnd() * (pops.length - 600)), g = (rnd() * 2 - 1) * (.4 + rnd()); for (let k = 0; k < 400; k++) pops[p + k] += g * Math.exp(-k / 28) * (rnd() * 2 - 1); }
  const drop = make(L, () => 0); let g = 1; for (let i = 0; i < drop.length; i++) { if (rnd() < 7 / R) g = rnd() < .35 ? .12 : 1; drop[i] = g; } const gate = filt(drop, 'lp', 60);
  const x = mix([2.2, voice], [.16, hiss], [.8, pops]).map((v, i) => Math.tanh(v * 1.6) * gate[i]);
  return seal(gain(filt(filt(filt(x, 'hp', 330), 'lp', 2100), 'lp', 2600), t => Math.min(1, t / .10, (L - t) / .30)), .004, .05); };
// ---- a hull giving way a long way off: sticking and slipping metal drives a few deep, unevenly spaced modes
const groan = n => { seeded(n); const L = 5 + rnd() * 1.6, base = 58 + rnd() * 22, slide = rnd() < .5 ? .80 : 1.16, p = [rnd() * 6, rnd() * 6], hz = t => base * (1 + (slide - 1) * (t / L) + .035 * Math.sin(1.9 * t + p[0]) + .018 * Math.sin(5.3 * t + p[1])); let ph = 0;
  const drive = make(L, t => { ph += hz(t) * (1 + .02 * (rnd() - .5)) / R; ph %= 1; return Math.pow(ph, 3) * 2 - .5; }), env = t => bump(t, 0, L * .34, L * .82) + .55 * bump(t, L * .42, L * .60, L * .97);
  const body = mix(...[[2.02, 9, 1], [3.31, 11, .8], [5.17, 14, .5], [7.43, 14, .28]].map(([m, q, g]) => [g, filt(drive, 'bp', t => hz(t) * m * (1 + .02 * Math.sin(t)), q)])), scrape = gain(filt(noise(L), 'bp', t => 260 + 90 * Math.sin(1.3 * t), 3), t => .24 * (.5 + .5 * Math.sin(7 * t + 2 * Math.sin(2.1 * t))));
  const x = filt(filt(gain(mix([1, body], [1, scrape]), env), 'lp', 520), 'hp', 45), wet = new Float64Array(x.length); for (const [d, g] of [[.137, .42], [.211, .34], [.347, .25], [.523, .17]]) { const k = Math.round(d * R); for (let i = k; i < x.length; i++) wet[i] += x[i - k] * g; } return seal(mix([1, x], [1, filt(wet, 'lp', 300)]), .01, .25); };
// ---- interface: small hollow knocks
const knock = (n, f, end, d, body, click, hz) => { seeded(n); let ph = 0; const tone = make(d, t => { ph += (end + (f - end) * Math.exp(-t * 38)) / R; return Math.sin(TAU * ph) * Math.exp(-t * 6.2 / d); }), tick = gain(filt(noise(d), 'bp', hz, 1.4), t => Math.exp(-t * 170)); return seal(filt(mix([body, tone], [click, tick]), 'lp', 1500), .0015, .02); };
const tab = () => { seeded(71); const d = .24, slide = gain(filt(noise(d), 'bp', t => 420 + 1500 * t, 1.6), t => bump(t, 0, .07, .16)); return seal(mix([.8, slide], [.8, new Float64Array([...new Float64Array(Math.round(.085 * R)), ...knock(72, 260, 150, .14, 1, .8, 800)])]), .003, .02); };
const select = () => { seeded(81); const d = .75; let ph = 0; const low = make(d, t => { ph += (52 + 62 * Math.exp(-t * 9)) / R; return Math.sin(TAU * ph) * Math.exp(-t * 5.5); }), ring = make(d, t => (Math.sin(TAU * 311 * t) + .6 * Math.sin(TAU * 467 * t + 1)) * Math.exp(-t * 11)); return seal(filt(mix([1, low], [.2, ring], [.7, gain(filt(noise(d), 'bp', 620, 1.2), t => Math.exp(-t * 60))]), 'lp', 1100), .003, .1); };
const back = () => { let ph = 0; const d = .20; seeded(91); return seal(filt(mix([1, make(d, t => { ph += (105 + 95 * Math.exp(-t * 20)) / R; return Math.sin(TAU * ph) * Math.exp(-t * 24); })], [.35, gain(filt(noise(d), 'bp', 480, 1.2), t => Math.exp(-t * 90))]), 'lp', 900), .003, .03); };
// ---- the jump: a muffled rush that peaks as the ship arrives (PEAK seconds in), then a separate dull arrival
const PEAK = .60, whoosh = () => { seeded(101); const L = 1.35, n = noise(L), env = t => t < PEAK ? Math.pow(t / PEAK, 1.8) : Math.exp(-(t - PEAK) * 6.5), hz = t => t < PEAK ? 85 + 330 * Math.pow(t / PEAK, 1.6) : 415 * Math.exp(-(t - PEAK) * 2.6) + 40; let ph = 0; const sub = make(L, t => { ph += (36 + 30 * Math.min(1, t / PEAK)) / R; return Math.sin(TAU * ph); }); return seal(filt(filt(gain(mix([1, unit(filt(n, 'bp', hz, 1.1))], [.55, unit(filt(n, 'lp', 110))], [.6, sub]), env), 'lp', 650), 'hp', 34), .02, .25); };
const land = () => { seeded(111); const L = 1.5; let ph = 0; const low = make(L, t => { ph += (34 + 44 * Math.exp(-t * 7)) / R; return Math.sin(TAU * ph) * Math.exp(-t * 3.6); }); return seal(filt(filt(mix([1, low], [.30, gain(unit(filt(noise(L), 'lp', 170)), t => Math.exp(-t * 5))], [.12, gain(unit(filt(noise(L), 'bp', 420, 1)), t => Math.exp(-t * 26))]), 'lp', 520), 'hp', 30), .006, .3); };

// order matches enum in src/sound.h
const clips = [['bed', [bed(1), bed(2)], .5], ['move', [knock(61, 330, 210, .09, 1, .7, 900)], .6], ['tab', [tab()], .6], ['select', [select()], .7], ['back', [back()], .6], ['whoosh', [whoosh()], .7], ['land', [land()], .7],
  ...[201, 202, 203].map((s, i) => ['radio' + i, [radio(s)], .6]), ...[301, 302, 303].map((s, i) => ['groan' + i, [groan(s)], .7])];
const dir = process.argv[2], head = Buffer.alloc(16 + clips.length * 16), data = []; let at = head.length, bad = 0; head.writeUInt32BE(0x534e4431, 0); head.writeUInt32BE(clips.length, 4); head.writeUInt32BE(R, 8);
clips.forEach(([name, ch, peak], i) => {
  const n = ch[0].length, k = peak / Math.max(...ch.map(c => c.reduce((m, v) => Math.max(m, Math.abs(v)), 0))), C = ch.length, pcm = new Int16Array(n * C); ch.forEach((c, j) => { for (let t = 0; t < n; t++) pcm[t * C + j] = Math.round(c[t] * k * 32767 + (rnd() - rnd()) * (name === 'bed' ? .5 : 0)); });
  const b = Buffer.alloc(pcm.length * 2); pcm.forEach((v, t) => b.writeInt16BE(v, t * 2)); [at, b.length, C, n].forEach((v, j) => head.writeUInt32BE(v, 16 + i * 16 + j * 4)); at += b.length; data.push(b);
  // checks on the integers that ship
  const c0 = pcm.filter((_, t) => t % C === 0), top = c0.reduce((m, v) => Math.max(m, Math.abs(v)), 0), step = c0.reduce((m, v, t) => t ? Math.max(m, Math.abs(v - c0[t - 1])) : 0, 0), db = v => (20 * Math.log10(Math.max(v, 1e-9))).toFixed(1), mean = c0.reduce((s, v) => s + v, 0) / n;
  const join = Math.abs(c0[0] - c0[n - 1]), curve = Math.abs(c0[1] - 2 * c0[0] + c0[n - 1]), bend = c0.reduce((m, v, t) => t > 1 ? Math.max(m, Math.abs(v - 2 * c0[t - 1] + c0[t - 2])) : m, 0), loop = name === 'bed';
  const ok = top < 32767 * .98 && Math.abs(mean) < 40 && (loop ? join <= step && curve <= bend : c0[0] === 0 && Math.abs(c0[n - 1]) <= 1); if (!ok) bad++;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name.padEnd(7)} ${(n / R).toFixed(2)} s x${C}  peak ${db(top / 32767)} dB  rms ${db(rms(Float64Array.from(c0)) / 32767)} dB  dc ${mean.toFixed(1)}  ` + (loop ? `loop step ${join} (largest inside ${step}), bend ${curve} (inside ${bend})` : `ends ${c0[0]}, ${c0[n - 1]}`));
  if (dir) { const w = Buffer.alloc(44 + b.length); w.write('RIFF', 0); w.writeUInt32LE(36 + b.length, 4); w.write('WAVEfmt ', 8); w.writeUInt32LE(16, 16); w.writeUInt16LE(1, 20); w.writeUInt16LE(C, 22); w.writeUInt32LE(R, 24); w.writeUInt32LE(R * C * 2, 28); w.writeUInt16LE(C * 2, 32); w.writeUInt16LE(16, 34); w.write('data', 36); w.writeUInt32LE(b.length, 40); Buffer.from(b).swap16().copy(w, 44); fs.writeFileSync(path.join(dir, name + '.wav'), w); }
});
fs.writeFileSync(path.join(here, '../media/sound.bin'), Buffer.concat([head, ...data])); console.log(`${(at / 1048576).toFixed(2)} MB`); if (bad) process.exit(1);
