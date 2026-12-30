// BearSSL from its author's repository, at one commit (its last release, 0.6, cannot leave a certificate's dates out): node fetch.mjs <folder>
import fs from 'node:fs'; import { execFileSync } from 'node:child_process'; import path from 'node:path';
const url = 'https://www.bearssl.org/git/BearSSL', commit = '7bea48e5e850ab4cafbe68d3765cdaba13a86d6f', to = path.join(path.resolve(process.argv[2]), 'bearssl');
const git = (...a) => execFileSync('git', a, { encoding: 'utf8' }).trim();
if (!fs.existsSync(path.join(to, '.git'))) { fs.mkdirSync(path.dirname(to), { recursive: true }); git('clone', '-q', '-c', 'core.autocrlf=false', url, to); }
if (git('-C', to, 'rev-parse', 'HEAD') !== commit) git('-C', to, 'checkout', '-q', commit);
