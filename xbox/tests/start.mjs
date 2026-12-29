// How long does a start take? node tests/start.mjs [times]. Starts the installed Jupiter only when the last one is really running, and times the console's part (until the program is loaded) and Jupiter's own.
import { spawn } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path';
const here = path.dirname(new URL(import.meta.url).pathname.slice(1)), ip = process.env.JUPITER_CONSOLE || fs.readFileSync(path.join(here, '../console.txt'), 'utf8').trim(), title = 'E:\\Homebrew\\Jupiter\\jupiter.xex', watch = (args, until, most) => new Promise(done => { const p = spawn(path.join(here, '../build/watch.exe'), [ip, ...args]); let t = ''; const end = () => { clearTimeout(k); spawn(path.join(here, '../build/watch.exe'), ['stop']); p.on('exit', () => done(t)); }, k = setTimeout(end, most); p.stdout.on('data', d => { t += d; if (until.test(t)) setTimeout(end, 300); }); });
const at = (t, r) => { const m = t.match(new RegExp('^ *(\\d+) ' + r, 'm')); return m ? +m[1] : null; };
for (let i = 0; i < +(process.argv[2] || 2); i++)
{
    const up = await watch(['-', '100'], /frame \d+ /, 100000); if (!/frame \d+ /.test(up)) { console.log('Jupiter is not running'); break; } await new Promise(r => setTimeout(r, 1500));
    const t = await watch([title, '120'], /frame 300 /, 120000), m = at(t, 'module jupiter'), d = at(t, 'debug: EDRAM'), s = at(t, 'debug: sound: '), g = at(t, 'debug: GAMES'); console.log(`console ${m} ms, then Jupiter: first message ${d - m}, everything loaded ${s - m}, games listed ${g - m}`);
}
process.exit();
