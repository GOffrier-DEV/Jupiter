// The picture that belongs to a song: from inside the file (MP3, FLAC, Opus and Ogg, WMA, M4A), else a picture beside it (folder.jpg and the like), else what the console's library has for it.
// One at a time, made by the thread for little pictures; hud.h copies it into its texture. tests/media_cover_test.cpp runs the file part on the PC.
#pragma once
#ifndef COVER_TEST
#include <xmp.h>
#endif
namespace media_cover
{
using media_image::Input; using media_image::Picture;
enum { COVER_SIDE = 448, COVER_BYTES = 12 << 20 };                                                    // pixels on a side of what is shown, bytes of a picture file at most
struct Blob { BYTE* p; DWORD n; int type; };                                             // type 3 = the front, as ID3 and FLAC number them; p from media_image::big

static DWORD b32(const BYTE* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static DWORD l32(const BYTE* p) { return p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static bool looks(const BYTE* p, DWORD n) { return n > 64 && (p[0] == 0xff && p[1] == 0xd8 || !memcmp(p, "\x89PNG", 4) || p[0] == 'B' && p[1] == 'M'); }
static void offer(Blob& b, const BYTE* p, DWORD n, int type)                             // keeps the front, else the first one
{
    if (!looks(p, n) || b.p && (b.type == 3 || type != 3)) return; BYTE* t = (BYTE*)media_image::big(n); if (!t) return; memcpy(t, p, n); media_image::toss(b.p); b.p = t; b.n = n; b.type = type;
}
static BYTE* grab(Input& in, DWORD at, DWORD n) { if (!n || n > COVER_BYTES) return NULL; BYTE* b = (BYTE*)media_image::big(n + 4); if (!b) return NULL; in.seek(at); in.read(b, n); if (in.end) { media_image::toss(b); return NULL; } return b; }

static DWORD plainAgain(BYTE* p, DWORD n) { DWORD k = 0; for (DWORD i = 0; i < n; i++) { p[k++] = p[i]; if (p[i] == 0xff && i + 1 < n && !p[i + 1]) i++; } return k; }   // ID3 puts a zero behind every FF when asked to
static void id3(Input& in, Blob& b)                                                      // at the start of the file; leaves "in" anywhere
{
    BYTE h[10]; in.seek(0); in.read(h, 10); if (in.end || memcmp(h, "ID3", 3)) return; const int v = h[3], head = v == 2 ? 6 : 10; const bool zeros = (h[5] & 0x80) != 0; const DWORD end = 10 + (h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9]); DWORD at = 10;
    if (h[5] & 0x40 && v > 2) { in.read(h, 4); at += v == 4 ? (h[0] << 21 | h[1] << 14 | h[2] << 7 | h[3]) : b32(h) + 4; }
    while (at + head < end)
    {
        in.seek(at); in.read(h, head); if (in.end || !h[0]) return; const DWORD n = v == 2 ? h[3] << 16 | h[4] << 8 | h[5] : v == 4 ? h[4] << 21 | h[5] << 14 | h[6] << 7 | h[7] : b32(h + 4); at += head; if (n > end - at) return;
        if (!memcmp(h, v == 2 ? "PIC" : "APIC", v == 2 ? 3 : 4) && n > 16 && !(v == 4 && h[9] & 0x0c || v == 3 && h[9] & 0xc0))   // not packed, not locked
        {
            BYTE* p = grab(in, at, n);
            if (p)
            {
                DWORD k = 0, m = n; if (v == 4 && h[9] & 1) k = 4; if (v == 4 ? (h[9] & 2) || zeros : zeros) m = k + plainAgain(p + k, n - k);   // 2.4: a length in front, then the content
                const int coding = p[k++]; if (v == 2) k += 3; else { while (k < m && p[k]) k++; k++; } const int type = k < m ? p[k++] : 0;
                if (coding == 1 || coding == 2) { while (k + 1 < m && (p[k] || p[k + 1])) k += 2; k += 2; } else { while (k < m && p[k]) k++; k++; }
                if (k < m) offer(b, p + k, m - k, type); media_image::toss(p); if (b.p && b.type == 3) return;
            }
        }
        at += n;
    }
}
static void flacPicture(const BYTE* p, DWORD n, Blob& b)                                 // the block of FLAC; Opus and Vorbis have the same in letters
{
    if (n < 32) return; const int type = (int)b32(p); DWORD k = b32(p + 4); if (k > n - 32) return; k += 8; const DWORD d = b32(p + k); if (d > n - 32 - (k - 8)) return; k += 4 + d + 16; const DWORD size = b32(p + k); k += 4; if (size <= n - k) offer(b, p + k, size, type);
}
static void flac(Input& in, DWORD at, Blob& b)                                           // at = behind "fLaC"
{
    for (int i = 0; i < 128; i++) { BYTE h[4]; in.seek(at); in.read(h, 4); if (in.end) return; const DWORD n = h[1] << 16 | h[2] << 8 | h[3]; if ((h[0] & 127) == 6) { BYTE* p = grab(in, at + 4, n); if (p) { flacPicture(p, n, b); media_image::toss(p); } if (b.p && b.type == 3) return; } if (h[0] >> 7) return; at += 4 + n; }
}
static int letter(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
static DWORD fromLetters(BYTE* p, DWORD n) { DWORD k = 0, v = 0; int have = 0; for (DWORD i = 0; i < n; i++) { const int c = letter(p[i]); if (c < 0) continue; v = v << 6 | c; have += 6; if (have >= 8) { have -= 8; p[k++] = (BYTE)(v >> have); } } return k; }   // base64, in place
static void ogg(Input& in, Blob& b)                                                      // the second packet holds the comments
{
    BYTE* all = NULL; DWORD have = 0, room = 0; int packet = 0; in.seek(0);
    for (int page = 0; page < 1000 && packet < 2; page++)
    {
        BYTE h[27], seg[255]; in.read(h, 27); if (in.end || memcmp(h, "OggS", 4)) break; in.read(seg, h[26]);
        for (int i = 0; i < h[26] && packet < 2; i++)
        {
            const DWORD n = seg[i];
            if (packet == 1) { if (have + n > room) { const DWORD more = room ? room * 2 : 65536; BYTE* t = more > 2 * COVER_BYTES ? NULL : (BYTE*)media_image::big(more); if (!t) { packet = 9; break; } if (have) memcpy(t, all, have); media_image::toss(all); all = t; room = more; } in.read(all + have, n); have += n; } else in.skip(n);
            if (n < 255) packet++;
        }
        if (in.end) break;
    }
    DWORD at = have > 16 && !memcmp(all, "OpusTags", 8) ? 8 : have > 16 && !memcmp(all, "\3vorbis", 7) ? 7 : 0;
    if (at && packet == 2 && l32(all + at) < have - at - 8)
    {
        at += 4 + l32(all + at); DWORD n = l32(all + at); at += 4; static const char key[] = "METADATA_BLOCK_PICTURE=";
        while (n-- && at + 4 <= have) { const DWORD k = l32(all + at); at += 4; if (k > have - at) break; if (k > 64 && !_strnicmp((char*)all + at, key, sizeof key - 1)) { BYTE* p = all + at + sizeof key - 1; flacPicture(p, fromLetters(p, k - (sizeof key - 1)), b); if (b.p && b.type == 3) break; } at += k; }
    }
    media_image::toss(all);
}
static void asfPicture(const BYTE* p, DWORD n, Blob& b) { if (n < 16) return; const int type = p[0]; DWORD k = 5; for (int i = 0; i < 2; i++) { while (k + 1 < n && (p[k] || p[k + 1])) k += 2; k += 2; } if (k < n) offer(b, p + k, min(n - k, l32(p + 1)), type); }   // kind, size, its MIME type, a description, the picture
static bool wide(const BYTE* p, DWORD n, const char* s) { DWORD i = 0; for (; s[i]; i++) if (i * 2 + 1 >= n || p[i * 2] != s[i] || p[i * 2 + 1]) return false; return true; }
static void asfHeader(const BYTE* p, DWORD n, Blob& b, int deep)                         // a row of objects: 16 bytes of name, 8 of size
{
    static const BYTE kMore[4] = { 0x40, 0xa4, 0xd0, 0xd2 }, kExtension[4] = { 0xb5, 0x03, 0xbf, 0x5f }, kLibrary[4] = { 0x94, 0x1c, 0x23, 0x44 }, kMeta[4] = { 0xea, 0xcb, 0xf8, 0xc5 };
    for (DWORD at = 0; at + 24 <= n && !(b.p && b.type == 3);)
    {
        const DWORD size = l32(p + at + 16); if (size < 24 || size > n - at || l32(p + at + 20)) return; const BYTE* o = p + at + 24; const DWORD m = size - 24; at += size;
        if (!memcmp(o - 24, kExtension, 4) && m > 22 && !deep) asfHeader(o + 22, m - 22, b, 1);
        if (!memcmp(o - 24, kMore, 4) && m > 2) { DWORD k = 2; for (int c = o[0] | o[1] << 8; c > 0 && k + 6 < m; c--) { const DWORD nl = o[k] | o[k + 1] << 8; const BYTE* name = o + k + 2; k += 2 + nl; if (k + 4 > m) return; const DWORD vl = o[k + 2] | o[k + 3] << 8; k += 4; if (vl > m - k) return; if (wide(name, nl, "WM/Picture")) asfPicture(o + k, vl, b); k += vl; } }
        if ((!memcmp(o - 24, kLibrary, 4) || !memcmp(o - 24, kMeta, 4)) && m > 2) { DWORD k = 2; for (int c = o[0] | o[1] << 8; c > 0 && k + 12 < m; c--) { const DWORD nl = o[k + 4] | o[k + 5] << 8, vl = l32(o + k + 8); k += 12; if (nl > m - k || vl > m - k - nl) return; if (wide(o + k, nl, "WM/Picture")) asfPicture(o + k + nl, vl, b); k += nl + vl; } }
    }
}
static void asf(Input& in, Blob& b) { BYTE h[30]; in.seek(0); in.read(h, 30); const DWORD n = l32(h + 16); if (in.end || n < 30 || l32(h + 20)) return; BYTE* p = grab(in, 30, n - 30); if (p) { asfHeader(p, n - 30, b, 0); media_image::toss(p); } }
static void mp4(Input& in, DWORD at, DWORD end, int deep, Blob& b)                       // moov, udta, meta, ilst, covr, data
{
    static const char* const kWay[] = { "moov", "udta", "meta", "ilst", "covr", "data" };
    for (int i = 0; i < 4000 && at + 8 <= end && !b.p; i++)
    {
        BYTE h[16]; in.seek(at); in.read(h, 8); if (in.end) return; DWORD n = b32(h), head = 8; if (n == 1) { in.read(h + 8, 8); if (b32(h + 8)) return; n = b32(h + 12); head = 16; } if (!n) n = end - at; if (n < head || n > end - at) return;
        if (!memcmp(h + 4, kWay[deep], 4)) { if (deep == 5) { if (n > head + 8) { BYTE* p = grab(in, at + head + 8, n - head - 8); if (p) { offer(b, p, n - head - 8, 3); media_image::toss(p); } } } else mp4(in, at + head + (deep == 2 ? 4 : 0), at + n, deep + 1, b); }
        at += n;
    }
}
static Blob inside(const char* path)                                                     // by what the file is, not by what it is called
{
    Blob b = { NULL, 0, 0 }; Input in; if (!in.open(path)) { in.close(); return b; } BYTE h[12]; in.read(h, 12); if (in.end) { in.close(); return b; }
    if (!memcmp(h, "ID3", 3)) { const DWORD at = 10 + (h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9]) + (h[5] & 16 ? 10 : 0); id3(in, b); if (!b.p) { in.seek(at); in.read(h, 4); if (!in.end && !memcmp(h, "fLaC", 4)) flac(in, at + 4, b); } }
    else if (!memcmp(h, "fLaC", 4)) flac(in, 4, b); else if (!memcmp(h, "OggS", 4)) ogg(in, b); else if (h[0] == 0x30 && h[1] == 0x26 && h[2] == 0xb2 && h[3] == 0x75) asf(in, b); else if (!memcmp(h + 4, "ftyp", 4)) mp4(in, 0, GetFileSize(in.file, NULL), 0, b);
    in.close(); return b;
}
static bool beside(const char* song, char* to)                                           // 260 bytes
{
    static const char* const kName[] = { "folder", "cover", "front", "album", "albumart" }, *const kEnd[] = { "jpg", "jpeg", "png" }; const char* s = strrchr(song, '\\'); if (!s) return false; const int n = (int)(s - song) + 1; if (n > 240) return false; memcpy(to, song, n);
    for (int i = 0; i < 5; i++) for (int k = 0; k < 3; k++) { _snprintf_s(to + n, 260 - n, _TRUNCATE, "%s.%s", kName[i], kEnd[k]); if (GetFileAttributesA(to) != 0xffffffff) return true; } return false;
}
static bool square(Picture& p)                                                           // the middle of it
{
    const int n = min(p.w, p.h), x0 = (p.w - n) / 2, y0 = (p.h - n) / 2; if (n < 16) { media_image::release(p); return false; } for (int y = 0; y < n; y++) memmove(p.px + y * n, p.px + (y + y0) * p.w + x0, n * 4); p.w = p.h = n; return true;
}
static bool draw(const char* path, const Blob* b, Picture& p, const volatile LONG* stop) // from a file, or from memory
{
    int w = COVER_SIDE, h = COVER_SIDE; for (int pass = 0; pass < 2; pass++)
    {
        bool ok; if (b) { Input in; in.file = INVALID_HANDLE_VALUE; in.buf = b->p; in.at = 0; in.have = b->n; in.end = false; in.whole = true; in.base = 0; ok = media_image::loadFrom(in, w, h, p, stop); } else ok = media_image::load(path, w, h, p, stop); if (!ok) return false;
        if (pass || abs(p.w - p.h) * 20 < max(p.w, p.h) || min(p.fullW, p.fullH) <= min(p.w, p.h) || max(p.w, p.h) > 4 * min(p.w, p.h)) break; if (p.w > p.h) w = COVER_SIDE * p.w / p.h + 1; else h = COVER_SIDE * p.h / p.w + 1; media_image::release(p);   // not square: again, so that its short side fills the place
    }
    if (!square(p)) return false; if (p.w > COVER_SIDE) { const int n = p.w; for (int y = 0; y < COVER_SIDE; y++) memmove(p.px + y * COVER_SIDE, p.px + y * n, COVER_SIDE * 4); p.w = p.h = COVER_SIDE; } return true;
}

#ifndef COVER_TEST
// ---- one order, one result. key names the song; 0 = none
static CRITICAL_SECTION desk; static struct { ULONGLONG key; char path[260]; XMP_SONGID id; bool byId, open; } order; static volatile ULONGLONG made; static Picture result; static volatile LONG state; static bool begun; enum { TINY = 96 }; __declspec(align(128)) static DWORD tiny[TINY * TINY];   // state 0: result and tiny (the same picture for small places) belong to the maker, 1: to the interface, 2: given back. made: the song it is for, also when there is no picture (px NULL)
static void load() { InitializeCriticalSection(&desk); begun = true; }
static void want(ULONGLONG key, const char* path, const BYTE* id)                        // worker
{
    if (!begun) return; EnterCriticalSection(&desk); if (key != order.key) { order.key = key; strcpy_s(order.path, path ? path : ""); order.byId = id != NULL; if (id) memcpy(order.id, id, sizeof order.id); order.open = key != 0; } LeaveCriticalSection(&desk);
}
static void work(const volatile LONG* stop)                                              // the thread for little pictures
{
    if (!begun || state == 1) return; if (state == 2) { media_image::release(result); state = 0; } static char path[260]; static XMP_SONGID id; EnterCriticalSection(&desk); const bool go = order.open, byId = order.byId; const ULONGLONG key = order.key; if (go) { strcpy_s(path, order.path); memcpy(id, order.id, sizeof id); order.open = false; } LeaveCriticalSection(&desk); if (!go) return;
    const DWORD t = GetTickCount(); Picture p; memset(&p, 0, sizeof p); bool ok = false; Blob b = { NULL, 0, 0 };
    if (plugins::remote(path)) { b.p = (BYTE*)plugins::remoteCover(path, COVER_SIDE, b.n); ok = b.p && draw(NULL, &b, p, stop); media_image::toss(b.p); }
    else if (path[0]) { b = inside(path); ok = b.p && draw(NULL, &b, p, stop); media_image::toss(b.p); char q[260]; if (!ok && beside(path, q)) ok = draw(q, NULL, p, stop); }
    if (!ok && byId)
    {
        XMP_SONGART a; ZeroMemory(&a, sizeof a); memcpy(a.Id, id, sizeof id); XMPGetSongArtById(&id, &a, NULL); const DWORD n = a.cbSongArtBufferSize;
        if (n > 64 && n <= COVER_BYTES) { b.p = (BYTE*)media_image::big(n); a.bSongArtBuffer = b.p; b.n = n; if (b.p && XMPGetSongArtById(&id, &a, NULL) == ERROR_SUCCESS && looks(b.p, n)) ok = draw(NULL, &b, p, stop); media_image::toss(b.p); }
    }
    if (!ok) memset(&p, 0, sizeof p);
    if (ok) for (int y = 0; y < TINY; y++) for (int x = 0; x < TINY; x++)
    {
        const int x0 = x * p.w / TINY, x1 = max(x0 + 1, (x + 1) * p.w / TINY), y0 = y * p.h / TINY, y1 = max(y0 + 1, (y + 1) * p.h / TINY); UINT r = 0, g = 0, l = 0, n = 0; for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { const DWORD c = p.px[j * p.w + i]; r += c >> 16 & 255; g += c >> 8 & 255; l += c & 255; n++; } tiny[y * TINY + x] = 0xff000000u | r / n << 16 | g / n << 8 | l / n;
    }
    result = p; made = key; __lwsync(); state = 1; sys::logf("media: cover %s, %d pixels, %u ms\n", ok ? "found" : "none", p.w, GetTickCount() - t);
}
#endif
}
