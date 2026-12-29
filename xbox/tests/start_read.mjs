// What the last start of Jupiter did and how long each step took, read from the console's memory while it runs. Nothing is started or stopped.
// node tests/start_read.mjs <console> [map file of the build that runs]
import net from 'node:net'; import fs from 'node:fs';
const [, , ip, map = 'build/jupiter.map'] = process.argv, rows = fs.readFileSync(map, 'latin1').split('\n').map(l => l.trim().split(/\s+/)), at = n => parseInt(rows.find(p => p[1] === n)[2], 16), wait = t => new Promise(r => setTimeout(r, t));
const s = net.connect(730, ip); let b = ''; s.on('data', d => b += d.toString('latin1')); s.on('error', e => console.log(e.message)); await wait(300);
const mem = async (a, n) => { b = ''; s.write(`getmem addr=0x${a.toString(16)} length=${n}\r\n`); for (let i = 0; i < 200 && !/\r\n\.\r\n$/.test(b); i++) await wait(10); return Buffer.from(b.split('\r\n').slice(1, -2).join('').replace(/\s/g, ''), 'hex'); };
// the running program must be the one the map belongs to
b = ''; s.write('modules\r\n'); for (let i = 0; i < 200 && !/\r\n\.\r\n$/.test(b); i++) await wait(10); const runs = parseInt((/name="jupiter\.xex".*?timestamp=0x(\w+)/i.exec(b) || [])[1], 16), made = parseInt((/Timestamp is (\w+)/.exec(rows.map(r => r.join(' ')).join('\n')) || [])[1], 16);
if (runs !== made) { console.log(`Another build is running (${(runs || 0).toString(16)}, the map is of ${made.toString(16)}): restart Jupiter first`); process.exit(1); }
const n = Math.min(64, (await mem(at('jupiterMoments'), 4)).readUInt32BE(0)), m = await mem(at('jupiterStart'), n * 36); let first, last;
console.log('  after   step      name          open   read  slowest 256 KB      size');
for (let i = 0; i < n; i++) { const o = i * 36, u = k => m.readUInt32BE(o + 12 + k * 4), name = m.toString('latin1', o, o + 12).replace(/\0.*$/, ''), t = u(0); first ??= t; last ??= t; console.log(`${String(t - first).padStart(7)} ${String('+' + (t - last)).padStart(6)}      ${name.padEnd(12)}` + (u(5) ? `${String(u(1)).padStart(6)} ${String(u(2)).padStart(6)} ${String(u(3)).padStart(6)} (no. ${u(4)})`.padEnd(34) + `${u(5)} KB` : '')); last = t; }
console.log(`main began ${(first / 1000).toFixed(1)} s after the console was switched on`); s.end('bye\r\n'); await wait(50); s.destroy();
