// Reads what games say about themselves: package headers (CON, LIVE, PIRS), XEX headers and the title resource (XDBF) inside a XEX.
// Offsets: _XCONTENT_METADATA in xam.xex (it starts at 0x344 of the file), the stock dashboard's reader of default.xex, and files on the console.
#pragma once
#include "games_lzx.h"
namespace games
{
struct File                                                                              // small reads come out of one larger piece: each trip to the disk costs milliseconds, whatever its size
{
    enum { PIECE = 0x20000 }; HANDLE h; BYTE* buf; DWORD at, have; File(const char* device) { char w[280]; buf = NULL; at = have = 0; h = CreateFileA(disk(device, w, sizeof w), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); } ~File() { if (ok()) CloseHandle(h); if (buf) _aligned_free(buf); } bool ok() const { return h != INVALID_HANDLE_VALUE; }
    bool straight(DWORD from, void* to, DWORD n, DWORD& got) { got = 0; return SetFilePointer(h, from, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(h, to, n, &got, NULL); }
    bool read(DWORD from, void* to, DWORD n)
    {
        DWORD got; if (n > PIECE / 2) return straight(from, to, n, got) && got == n;
        if (from < at || from - at > have || n > have - (from - at)) { if (!buf) buf = (BYTE*)_aligned_malloc(PIECE, 128); if (!buf) return straight(from, to, n, got) && got == n; at = from & ~0xfffu; const DWORD want = from - at + n; const DWORD size = from == 0 && !have ? max(0x4000ul, (want + 0xfff) & ~0xffful) : (DWORD)PIECE; have = 0; if (!straight(at, buf, size, got)) return false; have = got; if (from - at > have || n > have - (from - at)) return false; }
        memcpy(to, buf + (from - at), n); return true;
    }
};
struct Png { BYTE* bytes; DWORD size; void set(const BYTE* b, DWORD n) { if (bytes || n < 33 || n > 0x4000 || *(const DWORD*)b != 0x89504E47 || *(const DWORD*)(b + 12) != 'IHDR') return; bytes = new BYTE[n]; memcpy(bytes, b, n); size = n; } void drop() { delete[] bytes; bytes = NULL; size = 0; } };
struct Facts { DWORD type, title, media, version; BYTE disc, discs, kinect;          // kinect: 1 made for it, 2 better with it
    char name[64], titleName[64]; };

static bool put(char* to, int cap, int& n, int c)                                        // one character of a name; trade marks go, typographic signs become plain ones
{
    if (c == 0x2122 || c == 0xAE || c == 0xA9) return true; if (c == 0xA0 || c == 9 || c == 10 || c == 13) c = ' '; if (c == 0x2018 || c == 0x2019) c = '\''; if (c == 0x2013 || c == 0x2014) c = '-'; if (c == 0x201C || c == 0x201D) c = '"';
    if (c == ' ' && (!n || to[n - 1] == ' ')) return true; return c < 32 || letters::add(to, n, cap, c);
}
static void close(char* to, int n) { while (n && to[n - 1] == ' ') n--; to[n] = 0; }
static void tidy(char* to, int cap, const WCHAR* from, int most) { int n = 0; for (int i = 0; i < most && from[i]; i++) { int c = from[i]; if (c >= 0xD800 && c < 0xDC00 && i + 1 < most && from[i + 1] >= 0xDC00 && from[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (from[++i] - 0xDC00); if (!put(to, cap, n, c)) break; } close(to, n); }
static void tidy8(char* to, int cap, const BYTE* s, int size)                            // UTF-8
{
    int n = 0; for (int i = 0; i < size && s[i];) { int c = s[i++], more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (more) c &= 0x3F >> more; while (more-- && i < size) c = c << 6 | (s[i++] & 63); if (!put(to, cap, n, c)) break; } close(to, n);
}

static bool readPackage(const char* path, Facts& f, Png* icon)
{
    enum { HEAD = 0x971A }; static BYTE b[HEAD]; File h(path); ZeroMemory(&f, sizeof f); if (!h.ok() || !h.read(0, b, HEAD)) return false; const DWORD sig = *(DWORD*)b; if (sig != 'CON ' && sig != 'LIVE' && sig != 'PIRS') return false;
    f.type = *(DWORD*)(b + 0x344); f.media = *(DWORD*)(b + 0x354); f.version = *(DWORD*)(b + 0x358); f.title = *(DWORD*)(b + 0x360); f.disc = b[0x366]; f.discs = b[0x367];
    const DWORD l = XGetLanguage() - 1; if (l < 9) tidy(f.name, sizeof f.name, (WCHAR*)(b + 0x411 + l * 256), 128); if (!f.name[0]) tidy(f.name, sizeof f.name, (WCHAR*)(b + 0x411), 128); tidy(f.titleName, sizeof f.titleName, (WCHAR*)(b + 0x1691), 64);
    if (icon) { icon->set(b + 0x571A, min(*(DWORD*)(b + 0x1716), 0x4000ul)); icon->set(b + 0x171A, min(*(DWORD*)(b + 0x1712), 0x4000ul)); } return true;   // the title's own picture, else the package's
}

// The title resource inside a XEX packed (LZX, blocks) or not, encrypted or not (games_crypt.h).
struct Resource { DWORD start, image, at, size, blocks, count, window, first; WORD packing, encrypted; BYTE key[16]; };   // at = where in the image; size 0 = none that can be read
static bool readProgram(const char* path, Facts& f, Resource* r, File** keep = NULL)     // keep: the opened file, for Unpacker::begin right after
{
    File* const opened = new File(path); struct Closer { File* f; File** keep; ~Closer() { if (keep) *keep = f; else delete f; } } closer = { opened, keep }; File& h = *opened; DWORD a[6]; ZeroMemory(&f, sizeof f); if (r) ZeroMemory(r, sizeof *r); if (!h.ok() || !h.read(0, a, 24) || a[0] != 'XEX2') return false; const DWORD n = min(a[5], 128ul); DWORD k[256]; if (!h.read(24, k, n * 8)) return false; DWORD res = 0, pack = 0;
    for (DWORD i = 0; i < n; i++) if (k[i * 2] == 0x40006) { BYTE e[24]; if (h.read(k[i * 2 + 1], e, 24)) { f.media = *(DWORD*)e; f.version = *(DWORD*)(e + 4); f.title = *(DWORD*)(e + 12); f.disc = e[18]; f.discs = e[19]; } } else if (k[i * 2] == 0x2FF) res = k[i * 2 + 1]; else if (k[i * 2] == 0x3FF) pack = k[i * 2 + 1]; else if (k[i * 2] == 0x30100) f.kinect = (BYTE)(k[i * 2 + 1] >> 6 & 3);   // privileges 38 and 39
    DWORD p[4], base, s[1 + 16 * 4]; if (!r || !res || !pack || !f.title || !h.read(pack, p, 16) || p[1] >> 16 > 1 || (p[1] & 0xffff) > 2 || !h.read(a[4] + 0x110, &base, 4) || !h.read(a[4] + 4, &r->image, 4) || !h.read(res, s, 4) || s[0] < 20 || p[0] < 8) return true;
    if (p[1] >> 16 && !h.read(a[4] + 0x150, r->key, 16)) return true; r->encrypted = (WORD)(p[1] >> 16); r->packing = (WORD)p[1]; r->start = a[2]; r->blocks = pack + 8; r->count = min((p[0] - 8) / 8, 4096ul); r->window = p[2]; r->first = p[3];
    const DWORD c = min((s[0] - 4) / 16, 16ul); char id[9]; sprintf_s(id, "%08X", f.title); if (h.read(res + 4, s + 1, c * 16)) for (DWORD i = 0; i < c; i++) if (!memcmp(s + 1 + i * 4, id, 8)) { r->at = s[3 + i * 4] - base; r->size = min(s[4 + i * 4], 4ul << 20); if (r->at >= r->image || r->size > r->image - r->at) r->size = 0; } return true;
}
}
#include "games_crypt.h"
namespace games
{
struct Unpacker                                                                           // fetches a resource into memory; a packed image has to be unpacked from its beginning, so that goes in steps
{
    File* f; Resource r; BYTE *out, *window, *piece; lzx::LzxCtx* c; DWORD next, end, following, image, *table; bool development; Decrypter crypt;
    bool read(DWORD at, void* to, DWORD n) { return r.encrypted ? crypt.read(at, to, n) : f->read(at, to, n); }
    bool begin(const char* path, const Resource& from, File* open = NULL)                // takes over the file from readProgram
    {
        ZeroMemory(this, sizeof *this); r = from; f = open; if (!r.size) { delete f; f = NULL; return false; } if (!f) f = new File(path); if (!f->ok()) { finish(); return false; } out = new BYTE[r.size]; if (r.packing == 2) { if (r.window < 0x8000 || r.window > 0x200000 || r.first < 24) { finish(); return false; } c = new lzx::LzxCtx; window = new BYTE[r.window]; piece = new BYTE[0x10000]; }
        if (rewind() || again()) return true; finish(); return false;
    }
    bool rewind() { image = 0; if (r.encrypted) crypt.begin(f, r.start, r.key, development); return r.packing != 2 || (lzx::LzxInit(c, window, r.window) && block(r.start, r.first)); }
    bool again() { if (!r.encrypted || development) return false; development = true; return rewind(); }   // made for a development kit?
    bool block(DWORD at, DWORD size) { next = at + 24; end = at + size; return end > at && read(at, &following, 4); }   // a block: size of the next one, its hash, pieces of { size, data }
    int step() { const int k = go(); return k == 0 || (k > 0 && r.size >= 4 && *(DWORD*)out == 'XDBF') ? k : again() ? 0 : -1; }   // 1 done, 0 call again, -1 cannot be read
    // Bytes of the resource, wherever the image keeps them: straight, or in runs of { data, zeroes } that take no room in the file.
    bool fetch(DWORD from, DWORD n)
    {
        if (from > r.size || n > r.size - from) return false; BYTE* o = out + from; DWORD at = r.at + from; if (r.packing == 0) return read(r.start + at, o, n);
        if (!table) { table = new DWORD[r.count * 2]; if (!f->read(r.blocks, table, r.count * 8)) return false; } DWORD file = r.start, img = 0;
        for (DWORD i = 0; i < r.count && n; i++)
        {
            const DWORD d = table[i * 2], z = table[i * 2 + 1]; if (at < img + d) { const DWORD k = min(n, img + d - at); if (!read(file + at - img, o, k)) return false; o += k; at += k; n -= k; }
            if (n && at < img + d + z) { const DWORD k = min(n, img + d + z - at); ZeroMemory(o, k); o += k; at += k; n -= k; } file += d; img += d + z;
        }
        return !n;
    }
    // Only the pieces readResource looks at: the directory, the title in two languages and the title's picture. Everything else in there stays unread.
    int parts()
    {
        const DWORD head = min(r.size, 2048ul); ZeroMemory(out, r.size); if (!fetch(0, head)) return -1; const DWORD* h = (const DWORD*)out; if (r.size < 24 || h[0] != 'XDBF' || h[2] > 65536 || h[4] > 65536 || h[3] > h[2]) return 1;
        const DWORD data = 24 + h[2] * 18 + h[4] * 8, dir = 24 + h[3] * 18, l = XGetLanguage(); if (data > r.size) return 1; if (dir > head && !fetch(head, dir - head)) return -1;
        for (DWORD i = 0; i < h[3]; i++) { const BYTE* e = out + 24 + i * 18; const DWORD kind = *(WORD*)e, id = *(DWORD*)(e + 6), at = *(DWORD*)(e + 10), n = *(DWORD*)(e + 14); if (at > r.size - data || n > r.size - data - at || n > 0x40000) continue; if (((kind == 3 && (id == 1 || id == l)) || (kind == 2 && id == 0x8000)) && !fetch(data + at, n)) return -1; }
        return 1;
    }
    int go()
    {
        if (r.packing < 2) return parts();
        for (const DWORD t = GetTickCount(); GetTickCount() - t < 40;)
        {
            WORD size = 0; if (next + 2 <= end && !read(next, &size, 2)) return -1; if (!size) { const DWORD s = following; if (s < 24 || !block(end, s)) return -1; continue; }
            if (image >= r.image || !read(next + 2, piece, size)) return -1; const DWORD n = min(r.image - image, 0x8000ul); const BYTE* d = lzx::LzxChunk(c, piece, size, n); if (!d) return -1; if (c->e8Size) { memcpy(piece, d, n); lzx::LzxE8(piece, n, image, c->e8Size); d = piece; }
            const DWORD a = max(image, r.at), b = min(image + n, r.at + r.size); if (a < b) memcpy(out + a - r.at, d + a - image, b - a); image += n; next += 2 + size; if (image >= r.at + r.size) return 1;
        }
        return 0;
    }
    void finish() { crypt.finish(); delete f; delete[] table; table = NULL; delete[] out; delete[] window; delete[] piece; delete c; f = NULL; out = window = piece = NULL; c = NULL; }
};
static void readResource(const BYTE* b, DWORD size, Facts& f, Png* icon)                 // XDBF: strings (3) by language, pictures (2); 0x8000 is the title in both
{
    const DWORD* h = (const DWORD*)b; if (size < 24 || h[0] != 'XDBF' || h[2] > 65536 || h[4] > 65536 || h[3] > h[2]) return; const DWORD data = 24 + h[2] * 18 + h[4] * 8, l = XGetLanguage(); if (data > size) return;
    for (int pass = 0; pass < 3; pass++) for (DWORD i = 0; i < h[3]; i++)               // the console's language, English, the picture
    {
        const BYTE* e = b + 24 + i * 18; const DWORD kind = *(WORD*)e, id = *(DWORD*)(e + 6), at = *(DWORD*)(e + 10), n = *(DWORD*)(e + 14); if (at > size - data || n > size - data - at) continue; const BYTE* s = b + data + at;
        if (pass == 2) { if (icon && kind == 2 && id == 0x8000) icon->set(s, n); continue; } if (f.name[0] || kind != 3 || id != (pass ? 1 : l) || n < 14 || *(DWORD*)s != 'XSTR') continue;
        DWORD p = 14; for (DWORD k = *(WORD*)(s + 12); k && p + 4 <= n; k--) { const DWORD len = *(WORD*)(s + p + 2); if (p + 4 + len > n) break; if (*(WORD*)(s + p) == 0x8000) { tidy8(f.name, sizeof f.name, s + p + 4, len); break; } p += 4 + len; }
    }
}
}
