// Is the sound of the decoder plugins right? node tests/decode.mjs send <folder with sound files> | compare <the same folder>. Between the two run
//   tests\console.ps1 -Name dec -Define TEST_DECODE,TEST_TAB=2,TEST_PAD=W -Seconds 600 -Until 'DECODE done'
// Needs ffmpeg on the PC: its output is what the console's is measured against. Everything on the console stays in testdata.
import fs from 'node:fs'; import net from 'node:net'; import path from 'node:path'; import { spawnSync } from 'node:child_process';
const here = path.dirname(new URL(import.meta.url).pathname.slice(1)), ip = process.env.JUPITER_CONSOLE || fs.readFileSync(path.join(here, '../console.txt'), 'utf8').trim(), [, , what, dir] = process.argv, base = 'E:\\Homebrew\\Jupiter\\testdata', files = fs.readdirSync(dir).filter(f => fs.statSync(path.join(dir, f)).isFile());
class Xbdm
{
    buf = Buffer.alloc(0); wake = () => {};
    async open() { this.s = net.connect(730, ip); this.s.on('data', d => { this.buf = Buffer.concat([this.buf, d]); this.wake(); }); await new Promise((r, x) => { this.s.once('connect', r); this.s.once('error', x); }); await this.line(); return this; }
    async need(f) { for (let v; ;) { if ((v = f()) !== undefined) return v; await new Promise(r => this.wake = r); } }
    line() { return this.need(() => { const i = this.buf.indexOf('\r\n'); if (i < 0) return; const l = this.buf.toString('latin1', 0, i); this.buf = this.buf.subarray(i + 2); return l; }); }
    ask(t) { this.s.write(t + '\r\n'); return this.line(); }
    async list(d) { const a = await this.ask(`dirlist name="${d}"`), o = []; if (!a.startsWith('202')) return o; for (let l; (l = await this.line()) !== '.';) o.push(l.match(/name="([^"]*)"/)[1]); return o; }
    async send(name, data) { let a = await this.ask(`sendfile name="${name}" length=0x${data.length.toString(16)}`); if (!a.startsWith('204')) throw Error(name + ' ' + a); this.s.write(data); a = await this.line(); if (!a.startsWith('200')) throw Error(name + ' ' + a); }
    async get(name) { const a = await this.ask(`getfile name="${name}"`); if (!a.startsWith('203')) return null; const n = (await this.need(() => this.buf.length >= 4 ? this.buf.readUInt32LE(0) : undefined)); const parts = [this.buf.subarray(4)]; let have = this.buf.length - 4; this.buf = Buffer.alloc(0); while (have < n) { await this.need(() => this.buf.length ? 1 : undefined); parts.push(this.buf); have += this.buf.length; this.buf = Buffer.alloc(0); } const all = Buffer.concat(parts); this.buf = all.subarray(n); return all.subarray(0, n); }
}
const x = await new Xbdm().open(), short = f => f.replace(/[^A-Za-z0-9._-]/g, '_').slice(-40);
if (what === 'send')
{
    for (const d of [base, base + '\\sound', base + '\\pcm']) await x.ask(`mkdir name="${d}"`); for (const d of ['sound', 'pcm']) for (const f of await x.list(`${base}\\${d}`)) await x.ask(`delete name="${base}\\${d}\\${f}"`);
    let n = 0; for (const f of files) { const b = fs.readFileSync(path.join(dir, f)); await x.send(`${base}\\sound\\${short(f)}`, b); n += b.length; } console.log(`${files.length} files, ${(n / 1e6).toFixed(0)} MB sent`);
}
else
{
    const log = fs.readFileSync(path.join(here, '../build/dec.log'), 'latin1'), got = {}; for (const m of log.matchAll(/RESULT (\d+)\|([^|]*)\|(\d+) frames\|end (-?\d+)\|(\d+) ms long\|open (\d+)\|decode (\d+)\|([^\r\n]*)/g)) got[m[2]] = { i: m[1], frames: +m[3], open: +m[6], ms: +m[7], format: m[8] };
    const rows = []; for (const f of files)
    {
        const g = got[short(f)], codec = (spawnSync('ffprobe', ['-v', 'error', '-select_streams', 'a:0', '-show_entries', 'stream=codec_name', '-of', 'csv=p=0', path.join(dir, f)]).stdout.toString().split(/\r?\n/)[0]);
        const r = spawnSync('ffmpeg', ['-v', 'error', '-nostdin', '-i', path.join(dir, f), '-vn', '-sn', '-dn', '-af', 'aformat=sample_fmts=s16:sample_rates=48000:channel_layouts=stereo', '-f', 's16be', '-t', '4', '-'], { maxBuffer: 1 << 28 }).stdout; if (!g) { rows.push({ f, codec, snr: null, note: 'not played', want: r.length / 4 }); continue; }
        const c = await x.get(`${base}\\pcm\\${g.i}.pcm`), n = Math.min(c.length, r.length) / 2 & ~1, A = new Int16Array(n), B = new Int16Array(n); for (let i = 0; i < n; i++) { A[i] = r.readInt16BE(i * 2); B[i] = c.readInt16BE(i * 2); }
        const measure = lag => { let s = 0, d = 0; for (let i = Math.max(0, -lag * 2); i < n && i + lag * 2 < n; i++) { const a = A[i + lag * 2], e = a - B[i]; s += a * a; d += e * e; } return d ? s ? 10 * Math.log10(s / d) : -99 : 999; }; let snr = measure(0), lag = 0;
        if (snr < 40) for (let k = -3000; k <= 3000; k++) { let s = 0, d = 0; for (let i = 24000; i < Math.min(n - 8000, 56000); i += 2) { const a = A[i + k * 2] || 0, e = a - B[i]; s += a * a; d += e * e; } const v = d ? 10 * Math.log10((s || 1) / d) : 999; if (v > snr + 6) { const w = measure(k); if (w > snr) { snr = w; lag = k; } } }
        rows.push({ f, codec, snr, lag, same: Math.abs(c.length / 4 - r.length / 4), want: r.length / 4, speed: g.frames / 48 / Math.max(1, g.ms), open: g.open, format: g.format });
    }
    rows.sort((a, b) => (a.snr ?? -200) - (b.snr ?? -200)); fs.writeFileSync(path.join(here, '../build/decode.json'), JSON.stringify(rows)); const good = rows.filter(r => r.snr >= 60), codecs = new Set(rows.map(r => r.codec)), fine = new Set(good.map(r => r.codec));
    console.log(`${good.length} of ${rows.length} files sound the same as on the PC (60 dB or better), ${rows.filter(r => r.snr === 999).length} of them to the last bit; ${fine.size} of ${codecs.size} codecs`);
    for (const r of rows.filter(r => !(r.snr >= 60))) console.log(`  ${r.codec.padEnd(18)} ${r.f.slice(0, 50).padEnd(50)} ${r.snr === null ? 'NOT PLAYED' : r.snr.toFixed(1) + ' dB' + (r.lag ? ` at ${r.lag}` : '')}  wanted ${r.want} frames, ${r.same ?? '-'} off`);
    console.log('slowest:'); for (const r of rows.filter(r => r.speed).sort((a, b) => a.speed - b.speed).slice(0, 10)) console.log(`  ${r.codec.padEnd(18)} ${r.speed.toFixed(1)} times as fast as it plays, opened in ${r.open} ms  ${r.format}`);
}
x.s.destroy();
