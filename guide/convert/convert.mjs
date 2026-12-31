// Makes the files of the Blades look and of the old Guide from YOUR OWN copy of Xbox 360 system version 6770. Nothing of that system is in this repository.
// Usage: node convert.mjs <folder of 6770> --xextool <xextool.exe> [--work <folder>] [--out <folder>]
//   <folder of 6770>  holds the base files (*.xex, xenonclatin.xtt, xenonjklatin.xtt), itself or in "fsdata", and the update su20076000_00000000 of that version
//   --work            everything in between, "work" beside this script unless given; delete it when you are done
//   --out             where the results go, xbox/media unless given
// Needs Node.js, git, the .NET SDK 8 or later, and XexTool by xorloser. The page converter is XUIHelper (GPL-3.0, https://github.com/SGCSam/XUIHelper): fetched here and built with xuihelper.patch.
import fs from 'fs'; import path from 'path'; import os from 'os'; import { execFile, execFileSync } from 'child_process'; import { promisify } from 'util'; import { fileURLToPath } from 'url';
const run = promisify(execFile), here = path.dirname(fileURLToPath(import.meta.url)), args = process.argv.slice(2), opt = (n, d) => { const i = args.indexOf('--' + n); return i < 0 ? d : args.splice(i, 2)[1]; };
const xextool = opt('xextool'), work = path.resolve(opt('work', path.join(here, 'work'))), out = path.resolve(opt('out', path.join(here, '../../xbox/media'))), from = args[0];
const stop = t => { console.error(t); process.exit(1); }; if (!from || !xextool) stop('Usage: node convert.mjs <folder of 6770> --xextool <xextool.exe> [--work <folder>] [--out <folder>]');
const base = fs.existsSync(path.join(from, 'fsdata')) ? path.join(from, 'fsdata') : from, update = [from, base].map(d => path.join(d, 'su20076000_00000000')).find(f => fs.existsSync(f)); if (!update) stop('su20076000_00000000 is missing in ' + from);
for (const f of ['xam.xex', 'hud.xex', 'huduiskin.xex', 'xenonclatin.xtt', 'xenonjklatin.xtt']) if (!fs.existsSync(path.join(base, f))) stop(f + ' is missing in ' + base);
const at = (...p) => path.join(work, ...p), put = (f, d) => { fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, d); }, step = t => console.log('-- ' + t);
const inside = (dir, name) => { const p = path.resolve(dir, name); if (p !== path.resolve(dir) && !p.startsWith(path.resolve(dir) + path.sep)) throw Error('a name leads out of its folder: ' + name); return p; };
fs.mkdirSync(work, { recursive: true });

// ---- the update: a read-only package of the kind PIRS
function unpackUpdate(file, to) {
  const b = fs.readFileSync(file), header = (b.readUInt32BE(0x340) + 0xfff) & ~0xfff, u24 = o => b[o] | b[o + 1] << 8 | b[o + 2] << 16, per = b[0x37b] & 1 ? 1 : 2;
  const block = n => { let r = n + (Math.floor(n / 170) + 1) * per; if (n >= 170) r += (Math.floor(n / 28900) + 1) * per; if (n >= 28900) r += per; return header + r * 0x1000; }, next = n => b.readUIntBE(block(Math.floor(n / 170) * 170) - 0x1000 * per + n % 170 * 0x18 + 0x15, 3);
  for (let t = u24(0x37e), i = b.readUInt16LE(0x37c); i > 0; i--, t = next(t)) for (let j = 0; j < 64; j++) {
    const e = block(t) + j * 64, l = b[e + 0x28] & 0x3f; if (!l || b[e + 0x28] & 0x80) continue; const parts = []; for (let n = u24(e + 0x2f), left = b.readUInt32BE(e + 0x34); left > 0; left -= 0x1000, n = next(n)) parts.push(b.subarray(block(n), block(n) + Math.min(left, 0x1000)));
    put(inside(to, b.toString('latin1', e, e + l)), Buffer.concat(parts));
  }
}
// ---- packages of pages. Version 1 has names of two bytes a letter, version 3, which the newer system reads, has UTF-8
function read(file) {
  const b = fs.readFileSync(file); if (b.toString('latin1', 0, 4) !== 'XUIZ') return null; const n = b.readUInt16BE(20), data = 22 + b.readUInt32BE(16), list = []; let p = 22;
  for (let i = 0; i < n; i++) { const size = b.readUInt32BE(p), a = b.readUInt32BE(p + 4), l = b[p + 8] * 2, name = Buffer.from(b.subarray(p + 9, p + 9 + l)).swap16().toString('utf16le').replace(/\\/g, '/'); p += 9 + l; list.push({ name, d: b.subarray(data + a, data + a + size) }); } if (p !== data) throw Error('package ' + file); return list;
}
function texts(b, name) {                                                                // a table of words, version 1 -> 2
  if (b.toString('latin1', 0, 4) !== 'XUIS' || b[4] !== 1) throw Error('words ' + name); const kind = b[5], n = b.readUInt16BE(10), o = []; let p = 12;
  const word = () => { const l = b.readUInt16BE(p) * 2; p += 2; const s = Buffer.from(b.subarray(p, p + l)).swap16().toString('utf16le'); p += l; return Buffer.from(s + '\0', 'utf8'); };
  for (let i = 0; i < n; i++) { o.push(word()); if (kind & 2) continue; if (kind & 1) { o.push(b.subarray(p, p + 4)); p += 4; } else o.push(word()); } if (p !== b.length) throw Error('words ' + name);
  const body = Buffer.concat(o), h = Buffer.alloc(12); h.write('XUIS'); h[4] = 2; h[5] = kind; h.writeUInt32BE(12 + body.length, 6); h.writeUInt16BE(n, 10); return Buffer.concat([h, body]);
}
// The summary at the top of a page says how much memory it needs. The converter counts a property too few in some (seen on the system's own pages), so every page gets room for some more
function roomy(b) {
  let p = 20; const v = []; for (let i = 0; i < 12; i++) { const a = b[p++]; if (a === 255) { v.push(b.readUInt32BE(p)); p += 4; } else if (a >= 240) v.push((a & 15) << 8 | b[p++]); else v.push(a); } v[1] += 64 + (v[1] >> 5); v[3] += 16;
  const h = Buffer.concat(v.map(x => Buffer.from(x > 0xeff ? [255, x >>> 24, x >> 16 & 255, x >> 8 & 255, x & 255] : x >= 240 ? [240 | x >> 8, x & 255] : [x]))), o = Buffer.concat([b.subarray(0, 20), h, b.subarray(p)]), d = h.length - (p - 20); o.writeUInt32BE(o.length, 14);
  for (let i = 0; i < o.readUInt16BE(18); i++) { const q = 20 + h.length + i * 12 + 4; o.writeUInt32BE(o.readUInt32BE(q) + d, q); } return o;
}
function pack(list, page) {
  const names = [], data = []; let a = 0; for (const { name, d } of list) { const x = /\.xur$/i.test(name) ? roomy(fs.readFileSync(page(name))) : /\.xus$/i.test(name) ? texts(d, name) : d, s = Buffer.from(name, 'utf8'), h = Buffer.alloc(9), pad = -x.length & 3; h.writeUInt32BE(x.length, 0); h.writeUInt32BE(a, 4); h[8] = s.length; names.push(h, s); data.push(x, Buffer.alloc(pad)); a += x.length + pad; }
  const t = Buffer.concat(names), d = Buffer.concat(data), h = Buffer.alloc(22); h.write('XUIZ'); h.writeUInt32BE(3, 4); h.writeUInt32BE(22 + t.length + d.length, 8); h.writeUInt32BE(t.length, 16); h.writeUInt16BE(list.length, 20); return Buffer.concat([h, t, d]);
}
// ---- changes to a page on its way
// The reader wants all three easing values in every keyframe; and 6770 has a control's text and picture where later versions, which XUIHelper knows, have the tab navigation and the text
function newer(s) {
  s = s.replace(/<KeyFrame>([\s\S]*?)<\/KeyFrame>/g, (m, b) => { const g = (t, d) => (b.match(new RegExp('<' + t + '>([^<]*)</' + t + '>')) || [, d])[1], kind = +g('Interpolation', 0), i = b.match(/<Interpolation>[^<]*<\/Interpolation>\s*/); if (!i) return m; const c = b.replace(/<Ease(In|Out|Scale)>[^<]*<\/Ease\1>\s*/g, ''); return '<KeyFrame>' + c.replace(i[0], () => i[0].trimEnd() + '\n<EaseIn>' + g('EaseIn', 0) + '</EaseIn>\n<EaseOut>' + g('EaseOut', 0) + '</EaseOut>\n<EaseScale>' + (kind === 2 ? g('EaseScale', 50) : 0) + '</EaseScale>\n') + '</KeyFrame>'; });
  return s.replace(/<(Xui\w+)>(\s*<Properties>)([\s\S]*?)(<\/Properties>)/g, (m, t, a, b, c) => /^XuiText/.test(t) ? m : `<${t}>${a}${b.replace(/(<\/?)Text>/g, '$1ImagePath>').replace(/(<\/?)NavTabForward>/g, '$1Text>')}${c}`);
}
const hidden = (cls, id, size = '') => `<${cls}>\n<Properties>\n<Id>${id}</Id>\n${size}<Show>false</Show>\n</Properties>\n</${cls}>\n`, box = (w, h) => `<Width>${w}.000000</Width>\n<Height>${h}.000000</Height>\n`;
function frame(s) {                                                                      // the frame of the Guide: the size the newer system draws in, and the few parts it looks for, never shown
  s = s.replaceAll('<Id>GamerTag</Id>', '<Id>Gamertag</Id>'); const root = /(<Id>HUDRootScene<\/Id>\s*<Width>[^<]*<\/Width>\s*<Height>[^<]*<\/Height>\s*)(<Position>[^<]*<\/Position>\s*)?/; if (!root.test(s)) throw Error('the frame has another form'); s = s.replace(root, (m, a, b) => a + (b || '') + '<Scale>0.623377,0.623377,1.000000</Scale>\n').replaceAll('<Text>SniperMonkey</Text>', '<Text> </Text>');   // the designers' sample name would show for a moment
  s = s.replace(/<Prop>(HUD_(?:open|close)\.xma)<\/Prop>/g, '<Prop>xam://$1</Prop>').replace(/(<Id>GuideSound<\/Id>[\s\S]*?)<Show>false<\/Show>\s*/, '$1').replace(/<Timeline>\s*<Id>GuideSound<\/Id>[\s\S]*?<\/Timeline>/g, t => t.replace(/<TimelineProp>Show<\/TimelineProp>\s*/, '').replace(/<Prop>(true|false)<\/Prop>\s*/g, ''));   // the sounds of opening and closing: the newer system starts no sound of an element that is hidden
  const end = s.lastIndexOf('<Timelines>'); return s.slice(0, end) + hidden('XuiButton', 'GamerPic', box(32, 32) + '<Opacity>0.000000</Opacity>\n') + hidden('XuiGroup', 'Legend', box(560, 24)) + hidden('XuiControl', 'Spinner', box(40, 40)) + s.slice(end);
}
function card(s) { const i = s.indexOf('<Id>extendedScene</Id>'), e = s.indexOf('</Properties>', i) + 13; if (i < 0) throw Error('the gamer card has another form'); return s.slice(0, e) + '\n' + (hidden('XuiText', 'richPresenceText') + hidden('XuiImage', 'gameImage')).trimEnd() + s.slice(e); }

// ---- 1. the programs of 6770: the base files with the update's patches
step('programs'); unpackUpdate(update, at('update')); const flash = n => at('update', '$flash_' + n), names = new Set(fs.readdirSync(base).filter(f => /\.xex$/i.test(f) && f !== 'launch.xex').map(f => f.slice(0, -4).toLowerCase())); for (const f of fs.readdirSync(at('update'))) if (/^\$flash_(dash|ximecore|xmsgr)\.xex$/.test(f)) names.add(f.slice(7, -4));
fs.mkdirSync(at('xex'), { recursive: true }); const tool = (...a) => execFileSync(xextool, a, { stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 1 << 26 });
for (const n of names) {
  const to = at('xex', n + '.xex'), whole = flash(n + '.xex'), patch = flash(n + '.xexp'), old = path.join(base, n + '.xex'); if (fs.existsSync(whole)) fs.copyFileSync(whole, to); else if (fs.existsSync(patch)) { fs.rmSync(to, { force: true }); tool('-p', patch, '-o', to, old); } else fs.copyFileSync(old, to); if (!fs.existsSync(to)) stop('XexTool did not make ' + to);
  fs.mkdirSync(at('res', n), { recursive: true }); tool('-d', at('res', n), to);
  for (const sec of fs.readdirSync(at('res', n))) for (const e of read(at('res', n, sec)) || []) put(inside(at('files', n, sec), e.name), e.d);
}
put(at('files/fonts/xenonclatin.xtt'), fs.readFileSync(path.join(base, 'xenonclatin.xtt')));

// ---- 2. the page converter
const COMMIT = 'c0d083036c6b0e3cdec5a3df0abfca0e58973117', src = at('XUIHelper'), workers = Math.max(1, Math.min(6, os.cpus().length - 1));
if (!fs.existsSync(at('tool0', 'XUIHelper.CLI.dll'))) {
  step('XUIHelper'); fs.rmSync(src, { recursive: true, force: true }); const git = (...a) => execFileSync('git', a, { stdio: 'inherit' }); git('-c', 'core.autocrlf=false', 'clone', '-q', 'https://github.com/SGCSam/XUIHelper', src); git('-C', src, '-c', 'core.autocrlf=false', 'checkout', '-q', COMMIT); git('-C', src, 'apply', '--ignore-whitespace', path.join(here, 'xuihelper.patch'));
  execFileSync('dotnet', ['build', path.join(src, 'XUIHelper.CLI'), '-c', 'Release', '-o', at('built'), '-v', 'q', '--nologo'], { stdio: ['ignore', 'ignore', 'inherit'] }); fs.cpSync(path.join(src, 'XUIHelper.Core/Assets/Extensions'), at('built/Extensions'), { recursive: true });
  for (let i = workers - 1; i >= 0; i--) fs.cpSync(at('built'), at('tool' + i), { recursive: true });                       // one copy for each worker: it writes beside itself
}
async function all(list, work_) { let i = 0; await Promise.all([...Array(workers)].map(async (_, k) => { while (i < list.length) await work_(list[i++], k); })); }
async function convert(k, a, form, b, group) { fs.mkdirSync(path.dirname(b), { recursive: true }); fs.rmSync(b, { force: true }); await run('dotnet', [at('tool' + k, 'XUIHelper.CLI.dll'), 'conv', '-s', a, '-f', form, '-o', b, '-g', group, '-l', at('log' + k + '.txt'), '-v', 'info'], { cwd: at('tool' + k), maxBuffer: 1 << 28 }).catch(() => 0); return fs.existsSync(b) && fs.statSync(b).size > 0; }
const walk = d => fs.readdirSync(d, { withFileTypes: true }).flatMap(e => e.isDirectory() ? walk(path.join(d, e.name)) : [path.join(d, e.name)]), pages = walk(at('files')).filter(f => /\.xur$/i.test(f)).map(f => path.relative(at('files'), f).replace(/\\/g, '/').replace(/\.xur$/i, ''));
step(pages.length + ' pages into XML'); const unread = []; await all(pages, async (p, k) => { const to = at('xui', p + '.xui'); if (!fs.existsSync(to) && !await convert(k, at('files', p + '.xur'), 'xuiv12', to, 'V5')) unread.push(p); }); if (unread.length) console.log('   not readable: ' + unread.join(', '));

// ---- 3. the pages of the Guide, in the form of the newer system. Each is read back and counted
const APPS = { signin: 'signin', friends: 'friends', gamerprofile: 'gp', vk: 'vk', createprofile: 'cp', deviceselector: 'media', feedback: 'Feedback', voicemail: 'media', quickchat: 'media', minimediaplayer: 'media' }, has = p => fs.existsSync(at('xui', p + '.xui'));
const wanted = pages.filter(p => has(p) && (/^(huduiskin\/skin|hud\/hud|xam\/gamercrd)\//.test(p) || /^xam\/xam\/(hudbkgnd|notify)$/.test(p) || APPS[p.split('/')[0]])), bad = [];
const count = f => ['Properties', 'Timeline', 'KeyFrame', 'NamedFrame', 'Id', 'Prop'].map(t => fs.readFileSync(f, 'utf8').split('<' + t + '>').length - 1).join();
step(wanted.length + ' pages for the Guide'); await all(wanted, async (p, k) => { let s = fs.readFileSync(at('xui', p + '.xui'), 'utf8'); if (p === 'xam/xam/hudbkgnd') s = frame(s); if (p === 'xam/gamercrd/GamerCard') s = card(s); const a = at('new', p + '.xui'), b = at('new', p + '.xur'), c = at('back', p + '.xui'); put(a, newer(s)); if (!await convert(k, a, 'xurv8', b, 'V8') || !await convert(k, b, 'xuiv12', c, 'V8') || count(a) !== count(c)) { fs.rmSync(b, { force: true }); bad.push(p); } });
if (bad.length) console.log('   not convertible, left out: ' + bad.join(', '));

// ---- 4. the packages
step('packages'); const guide = path.join(out, 'guide'); fs.mkdirSync(guide, { recursive: true }); const made = (n, s, keep) => { const l = read(at('res', n, s)).filter(e => keep(e.name)); return pack(l, x => at('new', n, s, x.replace(/\.xur$/i, '.xur'))); }, save = (n, d) => { fs.writeFileSync(path.join(guide, n), d); console.log('   ' + n, d.length); };
save('skin.xzp', made('huduiskin', 'skin', () => true)); save('hud.xzp', made('hud', 'hud', n => !/xus$/i.test(n) || /strings\.xus$/i.test(n))); save('xam.xzp', made('xam', 'xam', n => /^hudbkgnd\.xur$|^notify\.xur$|png$|xma$/i.test(n))); save('card.xzp', made('xam', 'gamercrd', n => /png$|xur$/i.test(n))); save('shared.xzp', made('xam', 'shrdres', n => /png$|xma$/i.test(n)));
for (const [n, s] of Object.entries(APPS)) { const leaf = x => x.replace(/.*\//, '').toLowerCase().slice(0, -3), own = new Set(read(at('res', n, s)).filter(e => /xur$/i.test(e.name)).map(e => leaf(e.name))); save(n + '.xzp', made(n, s, x => /xur$/i.test(x) ? fs.existsSync(at('new', n, s, x)) : !/xus$/i.test(x) || !own.has(leaf(x)))); }   // a page's own words are in the page already
for (const n of ['hud', ...Object.keys(APPS)]) fs.copyFileSync(at('xex', n + '.xex'), path.join(guide, n + '.xex')); fs.copyFileSync(path.join(base, 'xenonjklatin.xtt'), path.join(guide, 'font.xtt'));

// ---- 5. the look of Jupiter itself
step('look'); execFileSync(process.execPath, [path.join(here, '../../xbox/tools/blades.mjs'), work, path.join(work, 'files/fonts/xenonclatin.xtt'), '--out', out], { stdio: 'inherit' }); console.log('Done: ' + out);
