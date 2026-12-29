// Makes the sample files for TEST_GAMES=4 (parsers in Xenia): node tests/games_samples.mjs <folder with jupiter.exe> <output folder>. Everything in them is made up here.
import fs from 'node:fs'; import zlib from 'node:zlib'; import crypto from 'node:crypto'; import path from 'node:path'; import { execFileSync } from 'node:child_process';
const [, , from, to] = process.argv, sdk = path.join(process.env.XEDK, 'bin/win32'); fs.mkdirSync(to, { recursive: true });
const crc = b => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c >>> 1 ^ (c & 1 ? 0xEDB88320 : 0); } return ~c >>> 0; }, be32 = v => { const b = Buffer.alloc(4); b.writeUInt32BE(v >>> 0); return b; }, be16 = v => { const b = Buffer.alloc(2); b.writeUInt16BE(v); return b; };
const chunk = (n, d) => { const b = Buffer.concat([Buffer.from(n), d]); return Buffer.concat([be32(d.length), b, be32(crc(b))]); }, raw = Buffer.alloc(64 * 193); for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) raw.set([x * 4, y * 4, 128], y * 193 + 1 + x * 3);
const png = Buffer.concat([Buffer.from([0x89, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', Buffer.concat([be32(64), be32(64), Buffer.from([8, 2, 0, 0, 0])])), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
const wide = s => { const b = Buffer.from(s, 'utf16le'); b.swap16(); return b; };
// a package header
const p = Buffer.alloc(0xB000); p.write('LIVE', 0); [[0x344, 0xD0000], [0x354, 0x11223344], [0x358, 0x20000105], [0x360, 0x58410999], [0x1712, png.length], [0x1716, png.length]].forEach(([o, v]) => p.writeUInt32BE(v, o)); p[0x366] = 1; p[0x367] = 2; wide('Sample\u2122  Arcade \u2013 Caf\u00e9').copy(p, 0x411); wide('Sample title').copy(p, 0x1691); png.copy(p, 0x171A); png.copy(p, 0x571A); fs.writeFileSync(path.join(to, 'pack.bin'), p);
// a title resource
const text = Buffer.from('The Sample\u00ae Game: Caf\u00e9', 'utf8'), other = Buffer.from('nothing'), strings = Buffer.concat([Buffer.from('XSTR'), be32(1), be32(0), be16(2), be16(5), be16(other.length), other, be16(0x8000), be16(text.length), text]); strings.writeUInt32BE(strings.length - 12, 8);
const entry = (k, id, at, n) => Buffer.concat([be16(k), be32(0), be32(id), be32(at), be32(n)]), spa = Buffer.concat([Buffer.from('XDBF'), be32(0x10000), be32(4), be32(2), be32(3), be32(1), entry(2, 0x8000, 0, png.length), entry(3, 1, png.length, strings.length), Buffer.alloc(36), Buffer.alloc(24), png, strings]); fs.writeFileSync(path.join(to, 'sample.spa'), spa);
// our own program with that resource, in the three formats; made with the all-zero development key, taken off again here because the reader leaves encrypted files alone
for (const [name, format] of [['raw', '<raw/>'], ['basic', ''], ['lzx', '<compressed/>']])
{
    const cfg = path.join(to, 'c.xml'), out = path.join(to, name + '.bin'); fs.writeFileSync(cfg, `<?xml version="1.0"?><xex>${format ? `<format>${format}</format>` : ''}<titleid id="0x58410999"/><section file="${path.join(to, 'sample.spa')}" name="58410999" memory="RO"/></xex>`);
    execFileSync(path.join(sdk, 'imagexex.exe'), ['/nologo', '/CONFIG:' + cfg, '/OUT:' + out, path.join(from, 'jupiter.exe')], { stdio: 'inherit' });
    fs.copyFileSync(out, path.join(to, 'enc_' + name + '.bin')); const b = fs.readFileSync(out), u = o => b.readUInt32BE(o), start = u(8), sec = u(16); for (let i = 0; i < u(20); i++) { if (u(24 + i * 8) !== 0x3ff) continue; const v = u(28 + i * 8); console.log(name, 'encrypted', b.readUInt16BE(v + 4), 'format', b.readUInt16BE(v + 6), b.length); if (b.readUInt16BE(v + 4) !== 1) continue;
        const zero = Buffer.alloc(16), k = crypto.createDecipheriv('aes-128-ecb', zero, null).setAutoPadding(false).update(b.subarray(sec + 0x150, sec + 0x160)), n = (b.length - start) & ~15; crypto.createDecipheriv('aes-128-cbc', k, zero).setAutoPadding(false).update(b.subarray(start, start + n)).copy(b, start); b.writeUInt16BE(0, v + 4); }
    fs.writeFileSync(out, b); fs.unlinkSync(cfg);
}
// an original Xbox program: header, certificate, one picture section (DXT1, 64 x 64)
const x = Buffer.alloc(0x3000), w = (o, v) => x.writeUInt32LE(v, o), base = 0x10000; x.write('XBEH', 0); w(0x104, base); w(0x108, 0x1000); w(0x118, base + 0x200); w(0x11C, 1); w(0x120, base + 0x400); w(0x208, 0x4D530999); Buffer.from('Old Sample', 'utf16le').copy(x, 0x20C);
w(0x400 + 12, 0x1000); w(0x400 + 16, 0x1000); w(0x400 + 20, base + 0x500); x.write('$$XTIMAGE', 0x500); x.write('XPR0', 0x1000); w(0x1004, 0x1000); w(0x1008, 0x800); w(0x1018, 0x0C << 8 | 6 << 20 | 6 << 24); for (let i = 0; i < 256; i++) { x.writeUInt16LE(0xF800, 0x1800 + i * 8); x.writeUInt16LE(0x001F, 0x1802 + i * 8); w(0x1804 + i * 8, i & 1 ? 0x55555555 : 0); } fs.writeFileSync(path.join(to, 'old.bin'), x);
fs.unlinkSync(path.join(to, 'sample.spa'));
