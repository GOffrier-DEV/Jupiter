// node tools/shot.mjs in.bin out.png [scale]: turns a picture saved by a TEST_SHOTS build (1280x720, little-endian 10:10:10:2) into a PNG.
import fs from 'node:fs'; import zlib from 'node:zlib';
const [, , a, b] = process.argv, d = fs.readFileSync(a), W = d.length > 4e6 ? 1920 : 1280, H = W * 9 / 16, raw = Buffer.alloc(H * (W * 3 + 1));
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const v = d.readUInt32LE((y * W + x) * 4), o = y * (W * 3 + 1) + 1 + x * 3; raw[o] = v >>> 22 & 255; raw[o + 1] = v >>> 12 & 255; raw[o + 2] = v >>> 2 & 255; }
const T = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ n >>> 1 : n >>> 1; return n >>> 0; }), crc = q => { let c = ~0; for (const x of q) c = T[(c ^ x) & 255] ^ c >>> 8; return ~c >>> 0; };
const chunk = (t, q) => { const n = Buffer.alloc(4), e = Buffer.alloc(4), m = Buffer.concat([Buffer.from(t), q]); n.writeUInt32BE(q.length); e.writeUInt32BE(crc(m)); return Buffer.concat([n, m, e]); }, h = Buffer.alloc(13);
h.writeUInt32BE(W, 0); h.writeUInt32BE(H, 4); h[8] = 8; h[9] = 2;
fs.writeFileSync(b, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', h), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
