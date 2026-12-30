# Puts our decoders into FFmpeg's source: apply.py <FFmpeg's archive> <source folder>. Run by configure.sh in WSL. Only files that differ are written, so make has little to do after a change
import os, re, shutil, subprocess, sys, tarfile, tempfile
own = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'own'); archive, dest = sys.argv[1:3]
def member(m, to): m.name = m.name.split('/', 1)[1] if '/' in m.name else '.'; return tarfile.data_filter(m, to)
if not os.path.exists(f'{dest}/configure'): tarfile.open(archive).extractall(dest, filter=member)
patch = open(f'{own}/ffmpeg.patch', 'rb').read(); names = [n.decode() for n in re.findall(rb'(?m)^\+\+\+ b/(\S+)', patch)]; listed = f'{dest}/jx_changed.txt'; before = open(listed).read().split() if os.path.exists(listed) else []
want = {}; tmp = tempfile.mkdtemp(prefix='jx_')
try:
    tar = tarfile.open(archive); inside = {m.name.split('/', 1)[1]: m for m in tar.getmembers() if '/' in m.name}
    for n in set(names + before):
        if n in inside: os.makedirs(os.path.dirname(f'{tmp}/{n}'), exist_ok=True); open(f'{tmp}/{n}', 'wb').write(tar.extractfile(inside[n]).read())
    r = subprocess.run(['git', 'apply', '-p1', '--whitespace=nowarn'], input=patch, cwd=tmp, capture_output=True, env={**os.environ, 'GIT_CEILING_DIRECTORIES': os.path.dirname(tmp)})
    if r.returncode: sys.exit('the patch does not fit this FFmpeg:\n' + r.stderr.decode())
    for n in set(names + before): want[n] = open(f'{tmp}/{n}', 'rb').read() if n in inside else None
finally: shutil.rmtree(tmp)
for root, to in ((f'{own}/new', ''), (f'{own}/xenon', 'xenon/')):
    for d, _, files in os.walk(root):
        for f in files: want[to + os.path.relpath(f'{d}/{f}', root)] = open(f'{d}/{f}', 'rb').read()
count = 0
for n, t in want.items():
    p = f'{dest}/{n}'; had = open(p, 'rb').read() if os.path.exists(p) else None
    if had == t: continue
    count += 1
    if t is None: os.remove(p)
    else: os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(t)
open(listed, 'w').write('\n'.join(sorted(n for n, t in want.items() if t is not None))); print(count, 'files written')
