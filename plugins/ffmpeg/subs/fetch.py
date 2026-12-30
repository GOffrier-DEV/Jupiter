# Sources of the subtitle libraries and the fonts, from their projects' own releases: fetch.py libs <folder> | fonts <folder>. Each file is checked against its hash and unpacked into a new folder of its own.
# From the fonts' archives (up to 105 MB) only the files that are needed are loaded
import hashlib, io, os, sys, tarfile, urllib.request as u, zipfile
LIBS = {                                                                    # name: address, SHA-256, what is needed of it
    'libass-0.17.5': ('https://github.com/libass/libass/releases/download/0.17.5/libass-0.17.5.tar.xz', '2dca25c0e0c837ddf00b52011b3f82cac1e4ddd3ad018227806b0c2288864acc', ('libass/', 'COPYING')),
    'freetype-2.15.0': ('https://download.sourceforge.net/project/freetype/freetype2/2.15.0/freetype-2.15.0.tar.xz', '93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5', ('src/', 'include/', 'LICENSE', 'docs/FTL.TXT')),
    'fribidi-1.0.18': ('https://github.com/fribidi/fribidi/releases/download/v1.0.18/fribidi-1.0.18.tar.xz', '1de5e8073d035388b71d0b2d452b1da1f8caeea8a7702997b401fe1b6250727f', ('lib/', 'COPYING')),
    'harfbuzz-15.2.0': ('https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz', 'e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb', ('src/', 'COPYING')),
    'libunibreak-8.0.1': ('https://github.com/adah1972/libunibreak/releases/download/libunibreak_8_0_1/libunibreak-8.0.1.tar.gz', 'ac0dcc96c395bc86ff7f86f6b91d8b45bc8c39db775f3f1e73f947a11520737b', ('src/', 'LICENCE')),
}
N = 'https://github.com/notofonts/'
FONTS = {}                                                                  # our name: address, name in the archive, SHA-256 of the file
def font(repo, tag, files):
    for name, inside, sum_ in files: FONTS[name] = (f'{N}{repo}/releases/download/{tag}.zip', inside, sum_)
LGC = 'NotoSans/unhinted/ttf/'
font('latin-greek-cyrillic', 'NotoSans-v2.015/NotoSans-v2.015', [('NotoSans-Regular.ttf', LGC + 'NotoSans-Regular.ttf', 'f3961a9cde016d41a4879aecda1474d3a36d6bf54fa0e4643de029cc2248b0e8'), ('NotoSans-Bold.ttf', LGC + 'NotoSans-Bold.ttf', '87cb2d84472a7d66da659ee47b6cdb9552326e8c128245231f191b6ac72529d9'), ('NotoSans-Italic.ttf', LGC + 'NotoSans-Italic.ttf', '678288f868807d4d64a6f3b51466871d117d915780381ce9d0ed4b3bcbd06d37'), ('NotoSans-BoldItalic.ttf', LGC + 'NotoSans-BoldItalic.ttf', '3d367743f371f28671d2764e911a53d7c20ec9b6aa8791d059e7090389fc52a5'), ('NotoSans-OFL.txt', 'OFL.txt', 'cee9892f9f0cc8fe882c9e9537ee6a89621d86ee7ceaf70b02e2b2b1c25c061a')])
for f, r, v, a, b in (('Arabic', 'arabic', '2.013', 'bd86ca02f087d7f3c3788ba458fb6b73744c7639ed276b8d870dba6def6c40d0', 'a7a5a25eb188bf1cd96982030d53e23c33485c69b1044a562254226857ee13af'),
    ('Hebrew', 'hebrew', '3.001', '04272f5600d0ec816d31d0df73b23aa8d3501ea359ebe820da31c11ffcf00853', '9b9fe028b5ba74d231659a1bbaf0ed09b11e759d1ca6a070999e16d151616b47'),
    ('Thai', 'thai', '2.002', 'd4303fe9c63ebb72759ca8b6d2040c8ae81689f7d08d7b91c656154382b49313', '2e98fd23a52d253db8612cd5942c8f2ff4111b21d2367050fdca91d8ccc374a0'),
    ('Devanagari', 'devanagari', '2.007', '9c7d935139ea6a1e6ad9dbac4f6d27ece1e04bca8123c8888d00a0f9df4724cd', 'a216f6f8d85c7228093e0ee5e258d9d377e6671f68acb4db1930b29583d0f331')):
    font(r, f'NotoSans{f}-v{v}/NotoSans{f}-v{v}', [(f'NotoSans{f}-Regular.ttf', f'NotoSans{f}/unhinted/ttf/NotoSans{f}-Regular.ttf', a), (f'NotoSans{f}-OFL.txt', 'OFL.txt', b)])
font('noto-cjk', 'Sans2.004/03_NotoSansCJK-OTC', [('NotoSansCJK-Regular.ttc', 'NotoSansCJK-Regular.ttc', 'b76b0433203017ca80401b2ee0dd69350349871c4b19d504c34dbdd80541690a'), ('NotoSansCJK-OFL.txt', 'LICENSE', '6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2')])
class Far(io.RawIOBase):                                                    # a file on a server, read in pieces
    def __init__(s, url): r = u.urlopen(u.Request(url, headers={'Range': 'bytes=0-0'})); s.url = r.geturl(); s.n = int(r.headers['Content-Range'].split('/')[1]); s.p = 0
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s, o, w=0): s.p = [0, s.p, s.n][w] + o; return s.p
    def readinto(s, b):
        k = min(len(b), s.n - s.p)
        if k <= 0: return 0
        d = u.urlopen(u.Request(s.url, headers={'Range': f'bytes={s.p}-{s.p + k - 1}'})).read(); b[:len(d)] = d; s.p += len(d); return len(d)
sha = lambda b: hashlib.sha256(b).hexdigest()
def check(name, b, want):
    if sha(b) != want: sys.exit(f'{name}: SHA-256 is {sha(b)}, expected {want}')
kind, to = sys.argv[1:3]; os.makedirs(to, exist_ok=True)
if kind == 'libs':
    for name, (url, want, parts) in LIBS.items():
        dest = f'{to}/{name}'
        if os.path.exists(f'{dest}/.whole'): continue
        pack = f'{to}/{url.rsplit("/", 1)[1]}'
        if not os.path.exists(pack): b = u.urlopen(url).read(); check(name, b, want); open(pack, 'wb').write(b)
        b = open(pack, 'rb').read(); check(name, b, want); os.makedirs(dest, exist_ok=True)
        def pick(m, d):
            m.name = m.name.split('/', 1)[1] if '/' in m.name else ''
            return tarfile.data_filter(m, d) if m.isfile() and m.name.startswith(parts) and '/perf/' not in m.name else None
        tarfile.open(fileobj=io.BytesIO(b)).extractall(dest, filter=pick); open(f'{dest}/.whole', 'w').close(); print(name)
else:
    zips = {}; total = 0
    for name, (url, inside, want) in FONTS.items():
        p = f'{to}/{name}'
        if not os.path.exists(p) or sha(open(p, 'rb').read()) != want:
            z = zips.get(url) or zips.setdefault(url, zipfile.ZipFile(io.BufferedReader(Far(url), 1 << 20))); b = z.read(inside); print(name, len(b), sha(b))
            if want != '?': check(name, b, want)
            open(p, 'wb').write(b)
        total += os.path.getsize(p)
    print('%.1f MB of fonts' % (total / 1e6))
