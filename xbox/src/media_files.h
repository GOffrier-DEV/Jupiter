// Where the media is: drives and sticks, the folders we look in (kept in media.txt), the list of films, songs and picture folders.
// One quiet thread looks through the folders; the pages show what it has found so far. Nothing here ever changes the user's files.
#pragma once
extern "C" { struct MediaString { USHORT Length, MaximumLength; PCHAR Buffer; }; LONG WINAPI ObCreateSymbolicLink(MediaString* link, MediaString* target); VOID WINAPI RtlInitAnsiString(MediaString* to, const char* from); }
namespace media_files
{
enum { FILM = 1, SONG = 2, PICTURE = 4, ALL = 7, MAX_FOLDERS = 48, MAX_MARKS = 64, DRIVES = 4 };
#if defined TEST_MEDIA || defined TEST_PLAYER
#define MEDIA_HOME "game:\\testdata\\"
#else
#define MEDIA_HOME "game:\\"
#endif
struct Drive { const char *link, *device, *name; bool here; ULONGLONG free, total; DWORD serial; };
static Drive drive[DRIVES] = { { "jmhdd:", "\\Device\\Harddisk0\\Partition1", "Hard drive" }, { "jmusb0:", "\\Device\\Mass0", "USB drive" }, { "jmusb1:", "\\Device\\Mass1", "USB drive 2" }, { "jmusb2:", "\\Device\\Mass2", "USB drive 3" } };
struct Film { char path[260]; ULONGLONG size; };
struct Song { char path[260], title[128], artist[128], album[128], owner[128]; DWORD track, ms, size; }; enum { MOST_FILES = 8000, MOST_SONGS = 24000 };   // owner: whose album it is, when that is not the artist
static const char* by(const Song& s) { return s.owner[0] ? s.owner : s.artist; }            // under this name the library lists it
struct Album { char path[260], first[80]; int count; };                                   // a folder with pictures; first = file name for the little picture
struct Folder { char path[260]; int kinds; };                                            // added by the user
struct Mark { DWORD key, seconds; };                                                     // where a film was left
template <class T> struct List { T* at; int n, cap; T* add() { if (n == cap) { const int c = cap ? cap * 2 : 64; T* t = (T*)media_image::big(c * sizeof(T)); if (!t) return NULL; if (n) memcpy(t, at, n * sizeof(T)); media_image::toss(at); at = t; cap = c; } T* t = at + n++; memset(t, 0, sizeof(T)); return t; } void clear() { media_image::toss(at); at = NULL; n = cap = 0; } };
struct Library { List<Film> films; List<Song> songs; List<Album> albums; bool done; };

static Library* now; static Library* volatile fresh; static CRITICAL_SECTION lock; static HANDLE wake; static volatile LONG wanted, stopScan, looking, found;   // now: read by the worker only; fresh: finished by the scanner, taken over in stamp()
static Folder folder[MAX_FOLDERS]; static int folders; static Mark mark[MAX_MARKS]; static int marks; static bool shuffle, repeat = true; static int volume = 100;

// ---- text
static const char* leaf(const char* p) { const char* s = p; for (; *p; p++) if (*p == '\\') s = p + 1; return s; }
static const char* dot(const char* p) { const char *n = leaf(p), *d = NULL; for (; *n; n++) if (*n == '.') d = n; return d ? d + 1 : ""; }
static void stem(char* to, int cap, const char* path) { char s[260]; strncpy_s(s, leaf(path), _TRUNCATE); char* d = strrchr(s, '.'); if (d && d != s) *d = 0; letters::copy(to, cap, s); }
static void parent(char* to, int cap, const char* path) { strncpy_s(to, cap, path, _TRUNCATE); char* s = strrchr(to, '\\'); if (s) *s = 0; }
static bool join(char* to, const char* a, const char* b) { const size_t n = strlen(a); if (n + strlen(b) + 2 > 260) return false; strcpy_s(to, 260, a); if (n && a[n - 1] != '\\') strcat_s(to, 260, "\\"); strcat_s(to, 260, b); return true; }
static int kindOf(const char* name)
{
    static const struct { const char* e; int k; } t[] = { { "wmv", FILM }, { "asf", FILM }, { "mp4", FILM }, { "m4v", FILM }, { "mov", FILM }, { "avi", FILM }, { "divx", FILM }, { "xvid", FILM }, { "mkv", FILM }, { "mpg", FILM }, { "mpeg", FILM }, { "ts", FILM }, { "vob", FILM },
        { "mp3", SONG }, { "wma", SONG }, { "wav", SONG }, { "flac", SONG }, { "opus", SONG }, { "jpg", PICTURE }, { "jpeg", PICTURE }, { "png", PICTURE }, { "bmp", PICTURE } };
    const char* d = dot(name); if (name[0] == '.' && name[1] == '_') return 0; for (int i = 0; i < sizeof t / sizeof *t; i++) if (!_stricmp(d, t[i].e)) return t[i].k; return plugins::decodes(name) ? SONG : 0;   // "._name" is what a Mac leaves on sticks
}
static void sizeText(char* to, int cap, ULONGLONG b) { if (b >= 1ull << 30) _snprintf_s(to, cap, _TRUNCATE, "%.1f GB", b / 1073741824.0); else if (b >= 1 << 20) _snprintf_s(to, cap, _TRUNCATE, "%u MB", (UINT)(b >> 20)); else _snprintf_s(to, cap, _TRUNCATE, "%u KB", (UINT)(b >> 10)); }
static void timeText(char* to, int cap, DWORD s) { if (s >= 3600) _snprintf_s(to, cap, _TRUNCATE, "%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60); else _snprintf_s(to, cap, _TRUNCATE, "%u:%02u", s / 60, s % 60); }
static DWORD hash(const char* s) { DWORD h = 2166136261u; for (; *s; s++) h = (h ^ (BYTE)tolower((BYTE)*s)) * 16777619u; return h ? h : 1; }

// ---- media.txt: one fact per line
enum { FILM_LINES = 14000 };
static void save()                                                                       // worker thread
{
    HANDLE f = CreateFileA(MEDIA_HOME "media.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) { sys::logf("media: settings not saved, error %u\n", GetLastError()); return; }
    char s[320]; DWORD g; _snprintf_s(s, sizeof s, _TRUNCATE, "shuffle %d\r\nrepeat %d\r\nvolume %d\r\n", shuffle, repeat, volume); WriteFile(f, s, strlen(s), &g, NULL); EnterCriticalSection(&lock);
    for (int i = 0; i < folders; i++) { _snprintf_s(s, sizeof s, _TRUNCATE, "folder %d %s\r\n", folder[i].kinds, folder[i].path); WriteFile(f, s, strlen(s), &g, NULL); } for (int i = 0; i < marks; i++) { _snprintf_s(s, sizeof s, _TRUNCATE, "left %u %u\r\n", mark[i].key, mark[i].seconds); WriteFile(f, s, strlen(s), &g, NULL); } LeaveCriticalSection(&lock);
    static char t[FILM_LINES]; const int n = media_tracks::lines(t, sizeof t); WriteFile(f, t, n, &g, NULL); CloseHandle(f);
}
static void restore()
{
    HANDLE f = CreateFileA(MEDIA_HOME "media.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; static char s[24000 + FILM_LINES]; DWORD g = 0; ReadFile(f, s, sizeof s - 1, &g, NULL); CloseHandle(f); s[g] = 0;
    for (char* p = s; *p;)
    {
        char* e = p; while (*e && *e != '\r' && *e != '\n') e++; const char c = *e; *e = 0; int k = 0; unsigned a = 0, b = 0;
        if (!strncmp(p, "folder ", 7) && p[7] >= '1' && p[7] <= '7' && p[8] == ' ' && folders < MAX_FOLDERS) { folder[folders].kinds = p[7] - '0'; strncpy_s(folder[folders++].path, p + 9, _TRUNCATE); }
        else if (sscanf_s(p, "left %u %u", &a, &b) == 2 && marks < MAX_MARKS) { mark[marks].key = a; mark[marks++].seconds = b; }
        else if (media_tracks::line(p)) {}
        else if (sscanf_s(p, "shuffle %d", &k) == 1) shuffle = k != 0; else if (sscanf_s(p, "repeat %d", &k) == 1) repeat = k != 0; else if (sscanf_s(p, "volume %d", &k) == 1) volume = max(0, min(100, k));
        p = e + (c != 0); while (*p == '\r' || *p == '\n') p++;
    }
}
static DWORD leftAt(const char* path) { const DWORD k = hash(path); DWORD v = 0; EnterCriticalSection(&lock); for (int i = 0; i < marks; i++) if (mark[i].key == k) v = mark[i].seconds; LeaveCriticalSection(&lock); return v; }
static void leave(const char* path, DWORD seconds)                                        // 0 = seen to the end. The newest is kept last, the oldest falls out
{
    const DWORD k = hash(path); EnterCriticalSection(&lock); int n = 0; for (int i = 0; i < marks; i++) if (mark[i].key != k) mark[n++] = mark[i]; marks = n;
    if (seconds) { if (marks == MAX_MARKS) { memmove(mark, mark + 1, (MAX_MARKS - 1) * sizeof(Mark)); marks--; } mark[marks].key = k; mark[marks++].seconds = seconds; } LeaveCriticalSection(&lock); save();
}

// ---- drives. The links are made once; a stick that comes later simply starts to answer.
static void mount() { for (int i = 0; i < DRIVES; i++) { char l[32]; sprintf_s(l, "\\??\\%s", drive[i].link); MediaString a, b; RtlInitAnsiString(&a, l); RtlInitAnsiString(&b, drive[i].device); const LONG r = ObCreateSymbolicLink(&a, &b); if (r < 0) sys::logf("media: %s not linked, %08x\n", drive[i].link, r); } }
static DWORD drives()                                                                    // looks which are there; the result changes when one comes or goes
{
    DWORD v = 0; for (int i = 0; i < DRIVES; i++) { Drive& d = drive[i]; char r[16]; sprintf_s(r, "%s\\", d.link); ULARGE_INTEGER a, t, f; a.QuadPart = t.QuadPart = f.QuadPart = 0; d.here = GetDiskFreeSpaceExA(r, &a, &t, &f) != 0; d.free = a.QuadPart; d.total = t.QuadPart; if (d.here) v |= 1u << i; } return v;
}
static const char* driveName(const char* path) { for (int i = 0; i < DRIVES; i++) if (!_strnicmp(path, drive[i].link, strlen(drive[i].link))) return drive[i].name; return ""; }
static void shown(char* to, int cap, const char* path) { const char* d = driveName(path); const char* c = strchr(path, ':'); if (*d && c) _snprintf_s(to, cap, _TRUNCATE, "%s%s", d, c + 1 + (c[1] == '\\' && !c[2])); else strncpy_s(to, cap, path, _TRUNCATE); }

// ---- tags
typedef media_image::Input Input;
static void tidy(char* s) { int n = strlen(s); while (n && (BYTE)s[n - 1] <= ' ') s[--n] = 0; int k = 0; while (s[k] && (BYTE)s[k] <= ' ') k++; if (k) memmove(s, s + k, n - k + 1); }
static void tagText(char* to, int cap, const BYTE* s, int n, int coding)                  // 0 Latin-1, 1 UTF-16 with mark, 2 UTF-16 big, 3 UTF-8, 4 UTF-16 little. What says Latin-1 and is UTF-8 is read as UTF-8
{
    int k = 0; bool little = coding == 4; if (coding == 1 && n >= 2) { little = s[0] == 0xff; if (s[0] >= 0xfe) { s += 2; n -= 2; } }
    if (coding == 0 || coding == 3 || coding > 4) { char b[520]; n = max(0, min(n, (int)sizeof b - 1)); memcpy(b, s, n); b[n] = 0; if (coding == 3) letters::whole(b, n + 1); const char* p = b; while (const UINT c = letters::next(p)) if (!letters::add(to, k, cap, c)) break; }
    else for (; n >= 2; s += 2, n -= 2) { UINT c = little ? s[0] | s[1] << 8 : s[0] << 8 | s[1]; if (!c) break; if (c >= 0xD800 && c < 0xDC00 && n >= 4) { const UINT d = little ? s[2] | s[3] << 8 : s[2] << 8 | s[3]; if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); s += 2; n -= 2; } } if (!letters::add(to, k, cap, c)) break; }
    to[k] = 0; tidy(to);
}
static void mp3(Input& in, Song& s)
{
    BYTE h[10], b[512]; in.read(h, 10); DWORD at = 0;
    if (!memcmp(h, "ID3", 3))
    {
        const DWORD size = h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9], end = 10 + size; at = 10; const int v = h[3], head = v == 2 ? 6 : 10; if (h[5] & 0x40 && v > 2) { const DWORD x = in.be32(); at += v == 4 ? (x >> 3 & 0xfe00000) | (x >> 2 & 0x1fc000) | (x >> 1 & 0x3f80) | (x & 0x7f) : x + 4; in.seek(at); }
        while (at + head < end && !in.end)
        {
            memset(h, 0, 10); in.read(h, head); if (!h[0]) break; const DWORD n = v == 2 ? h[3] << 16 | h[4] << 8 | h[5] : v == 4 ? h[4] << 21 | h[5] << 14 | h[6] << 7 | h[7] : h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7]; if (n > end) break; at += head + n;
            char* to = NULL; bool track = false, len = false; if (v == 2) { to = !memcmp(h, "TT2", 3) ? s.title : !memcmp(h, "TP1", 3) ? s.artist : !memcmp(h, "TAL", 3) ? s.album : !memcmp(h, "TP2", 3) ? s.owner : NULL; track = !memcmp(h, "TRK", 3); } else { to = !memcmp(h, "TIT2", 4) ? s.title : !memcmp(h, "TPE1", 4) ? s.artist : !memcmp(h, "TALB", 4) ? s.album : !memcmp(h, "TPE2", 4) ? s.owner : NULL; track = !memcmp(h, "TRCK", 4); len = !memcmp(h, "TLEN", 4); }
            if ((to || track || len) && n > 1 && n < sizeof b) { in.read(b, n); char t[40]; tagText(to ? to : t, to ? sizeof s.title : sizeof t, b + 1, n - 1, b[0]); if (track) s.track = atoi(t); if (len) s.ms = atoi(t); } else if (n < 4096) in.skip(n); else in.seek(at);
        }
        at = end;
    }
    in.seek(at); for (int i = 0; i < 4096 && !in.end; i++) if (in.byte() == 0xff && in.at + 3 < in.have && (in.buf[in.at] & 0xe0) == 0xe0)   // first frame: length from the Xing count, or from the bit rate
    {
        const BYTE* f = in.buf + in.at - 1; const int ver = f[1] >> 3 & 3, layer = f[1] >> 1 & 3, r = f[2] >> 4, q = f[2] >> 2 & 3; if (ver == 1 || layer != 1 || r == 0 || r == 15 || q == 3) continue;
        static const WORD k1[15] = { 0,32,40,48,56,64,80,96,112,128,160,192,224,256,320 }, k2[15] = { 0,8,16,24,32,40,48,56,64,80,96,112,128,144,160 }; static const int hz[3] = { 44100, 48000, 32000 }; const int rate = hz[q] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2), kbps = ver == 3 ? k1[r] : k2[r], side = ver == 3 ? ((f[3] >> 6) == 3 ? 17 : 32) : ((f[3] >> 6) == 3 ? 9 : 17);
        if (in.at + side + 16 < in.have && (!memcmp(f + 4 + side, "Xing", 4) || !memcmp(f + 4 + side, "Info", 4)) && f[11 + side] & 1) { const BYTE* c = f + 12 + side; const DWORD n = c[0] << 24 | c[1] << 16 | c[2] << 8 | c[3]; s.ms = (DWORD)((ULONGLONG)n * (ver == 3 ? 1152 : 576) * 1000 / rate); } else if (!s.ms && s.size > at) s.ms = (DWORD)((ULONGLONG)(s.size - at) * 8 / kbps); break;
    }
    if (!s.title[0] && s.size > 128) { in.seek(s.size - 128); in.read(b, 128); if (!memcmp(b, "TAG", 3)) { tagText(s.title, 31, b + 3, 30, 0); tagText(s.artist, 31, b + 33, 30, 0); tagText(s.album, 31, b + 63, 30, 0); if (!b[125]) s.track = b[126]; } }
}
static void wma(Input& in, Song& s)
{
    BYTE g[16], *b; in.read(g, 16); if (g[0] != 0x30 || g[1] != 0x26) return; in.skip(8); const DWORD n = min(in.le32(), 200u); in.skip(2); DWORD at = 30;
    for (DWORD i = 0; i < n && !in.end; i++)
    {
        in.seek(at); in.read(g, 16); const DWORD size = in.le32(); in.skip(4); if (size < 24 || size > 1 << 24) return; at += size; const DWORD len = min(size - 24, 32768u); const bool desc = g[0] == 0x33 && g[1] == 0x26 && g[2] == 0xb2, more = g[0] == 0x40 && g[1] == 0xa4 && g[2] == 0xd0, prop = g[0] == 0xa1 && g[1] == 0xdc && g[2] == 0xab; if (!desc && !more && !prop) continue;
        b = new BYTE[len + 2]; in.read(b, len);
        if (prop && len >= 64) { ULONGLONG t = 0, p = 0; for (int k = 7; k >= 0; k--) { t = t << 8 | b[40 + k]; p = p << 8 | b[56 + k]; } t /= 10000; s.ms = (DWORD)(t > p ? t - p : t); }
        if (desc && len >= 10) { const DWORD a = b[0] | b[1] << 8, c = b[2] | b[3] << 8; if (10 + a + c <= len) { tagText(s.title, sizeof s.title, b + 10, a, 4); tagText(s.artist, sizeof s.artist, b + 10 + a, c, 4); } }
        if (more) { DWORD o = 2; const int k = b[0] | b[1] << 8; for (int j = 0; j < k && o + 6 < len; j++) { const DWORD nl = b[o] | b[o + 1] << 8; char name[32]; if (o + 6 + nl > len) break; tagText(name, 32, b + o + 2, nl, 4); o += 2 + nl; const DWORD type = b[o] | b[o + 1] << 8, vl = b[o + 2] | b[o + 3] << 8; o += 4; if (o + vl > len) break; if (!strcmp(name, "WM/AlbumTitle") && !type) tagText(s.album, sizeof s.album, b + o, vl, 4); if (!strcmp(name, "WM/AlbumArtist") && !type) tagText(s.owner, sizeof s.owner, b + o, vl, 4); if (!strcmp(name, "WM/TrackNumber")) { if (type) s.track = b[o]; else { char t[8]; tagText(t, 8, b + o, vl, 4); s.track = atoi(t); } } o += vl; } }
        delete[] b;
    }
}
static int tagRead(void* h, unsigned char* to, int n) { Input& in = *(Input*)h; const DWORD at = (DWORD)in.base + in.at; in.read(to, n); if (!in.end) return n; const DWORD size = GetFileSize(in.file, NULL); return at < size ? min(n, (int)(size - at)) : 0; }
static int tagSeek(void* h, unsigned at) { Input& in = *(Input*)h; if (at >= in.base && at <= in.base + in.have) in.at = at - (DWORD)in.base; else in.seek(at); return 1; }
static void other(Input& in, Song& s)                                                    // WAV, FLAC, Opus: the console plays them only with the NXEfix plugin
{
    media_tags::McIo io = { &in, tagRead, tagSeek, s.size }; media_tags::Tags t; if (!media_tags::ReadTags(&io, t)) return; sys::narrow(s.title, sizeof s.title, (WCHAR*)t.title); sys::narrow(s.artist, sizeof s.artist, (WCHAR*)(t.artist[0] ? t.artist : t.albumArtist)); sys::narrow(s.owner, sizeof s.owner, (WCHAR*)t.albumArtist); sys::narrow(s.album, sizeof s.album, (WCHAR*)t.album); s.track = t.track + (t.disc > 1 ? t.disc * 1000 : 0); s.ms = t.ms;
}
static bool byPlugin(Song& s)                                                              // false: not a song it can play
{
    static plugins::Sound a; if (!plugins::soundOpen(s.path, a)) return false; strncpy_s(s.title, a.about.title, _TRUNCATE); strncpy_s(s.artist, a.about.artist, _TRUNCATE); strncpy_s(s.album, a.about.album, _TRUNCATE); s.track = max(0, a.about.track) + (a.about.disc > 1 ? a.about.disc * 1000 : 0); s.ms = a.about.ms; plugins::soundClose(a); return true;
}
static bool known(const char* e) { return !_stricmp(e, "mp3") || !_stricmp(e, "wma") || !_stricmp(e, "wav") || !_stricmp(e, "flac") || !_stricmp(e, "opus"); }   // formats Jupiter reads the tags of itself
static bool readTags(Song& s)                                                             // false: only looks like a song
{
    if (!known(dot(s.path)) && !byPlugin(s)) return false;
    Input in; if (known(dot(s.path)) && in.open(s.path)) { const char* e = dot(s.path); if (!_stricmp(e, "wma")) wma(in, s); else if (!_stricmp(e, "mp3")) mp3(in, s); else other(in, s); } in.close(); if (!s.title[0]) stem(s.title, sizeof s.title, s.path);
    if (!s.album[0]) { char d[260]; parent(d, 260, s.path); const char* l = leaf(d); if (!strchr(l, ':')) strncpy_s(s.album, l, _TRUNCATE); } if (!s.artist[0]) { strcpy_s(s.artist, s.owner); s.owner[0] = 0; } if (!_stricmp(s.owner, s.artist)) s.owner[0] = 0; return true;
}

// ---- looking through folders
static bool skipDir(const char* n) { static const char* const t[] = { "Content", "Cache", "Compatibility", "System Volume Information", "Games", "Emulators", "Homebrew", "DEVKIT", "Apps", "Applications", "Aurora", "Freestyle", "FreeStyleDash", "FSD", "XeXMenu", "Dashboards", "Plugins", "Launch", "GOD", "XBLA", "DLC", "ROMs", "Saves", "Profiles", "Backup", "NAND", "$RECYCLE.BIN", "RECYCLER" }; if (n[0] == '$' || n[0] == '.') return true; for (int i = 0; i < sizeof t / sizeof *t; i++) if (!_stricmp(n, t[i])) return true; return false; }
static DWORD opened, published; static int walked;                                       // files opened for their tags, when the last lists went out, folders read
static void publish(const Library& l, bool done);
static void walk(Library& l, const Library* old, const char* dir, int kinds, int deep)
{
    if (deep > 6 || stopScan) return; for (int i = 0; i < l.albums.n; i++) if (!_stricmp(l.albums.at[i].path, dir)) kinds &= ~PICTURE;
    char p[260]; if (!join(p, dir, "*")) return; WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(p, &d); if (h == INVALID_HANDLE_VALUE) return; walked++; int album = -1; List<Album> sub; memset(&sub, 0, sizeof sub);
    do
    {
        sys::rest(); if (stopScan) break; if (GetTickCount() - published > 1500) publish(l, false); if (!strcmp(d.cFileName, ".") || !strcmp(d.cFileName, "..")) continue; if (!join(p, dir, d.cFileName)) continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (!skipDir(d.cFileName)) { Album* a = sub.add(); if (a) strcpy_s(a->path, p); } continue; }
        const int k = kindOf(d.cFileName) & kinds; if (!k) { if (!_stricmp(d.cFileName, "default.xex")) { sub.clear(); break; } continue; }   // a game or a program: leave its files alone
        if (k == FILM && d.nFileSizeLow + d.nFileSizeHigh && l.films.n < 4000) { Film* f = l.films.add(); if (f) { strcpy_s(f->path, p); f->size = (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; } }
        if (k == SONG && l.songs.n < MOST_FILES)
        {
            Song* s = l.songs.add(); if (!s) continue; strcpy_s(s->path, p); s->size = d.nFileSizeLow; const Song* was = NULL; if (old) { const int c = old->songs.n; for (int i = 0, j = min(l.songs.n - 1, max(0, c - 1)); i < c; i++, j = (j + 1) % c) if (old->songs.at[j].size == s->size && !strcmp(old->songs.at[j].path, p)) { was = &old->songs.at[j]; break; } }   // same place as last time first
            if (was) *s = *was; else { opened++; if (!readTags(*s)) l.songs.n--; }
        }
        if (k == PICTURE) { if (album < 0) { Album* a = l.albums.add(); if (!a) continue; strcpy_s(a->path, dir); album = l.albums.n - 1; } Album& a = l.albums.at[album]; if (!a.count++) strncpy_s(a.first, d.cFileName, _TRUNCATE); }
    } while (FindNextFileA(h, &d));
    FindClose(h); for (int i = 0; i < sub.n; i++) walk(l, old, sub.at[i].path, kinds, deep + 1); sub.clear();
}
static int __cdecl byFilm(const void* a, const void* b) { const int c = _stricmp(leaf(((Film*)a)->path), leaf(((Film*)b)->path)); return c ? c : _stricmp(((Film*)a)->path, ((Film*)b)->path); }
static int __cdecl byAlbum(const void* a, const void* b) { return _stricmp(leaf(((Album*)a)->path), leaf(((Album*)b)->path)); }
static int __cdecl bySong(const void* a, const void* b) { const Song *x = (Song*)a, *y = (Song*)b; int c = _stricmp(by(*x), by(*y)); if (!c) c = _stricmp(x->album, y->album); if (!c) c = (int)x->track - (int)y->track; if (!c) c = _stricmp(x->title, y->title); if (!c) c = (int)plugins::remote(x->path) - (int)plugins::remote(y->path); return c ? c : _stricmp(x->path, y->path); }
static int __cdecl bySongAt(const void* a, const void* b) { return bySong(*(const void**)a, *(const void**)b); }
static void sortSongs(List<Song>& l)                                                       // their places first, then every song moves once
{
    if (l.n < 2) return; const Song** p = (const Song**)media_image::big(l.n * sizeof(Song*)); Song* t = (Song*)media_image::big(l.n * sizeof(Song)); if (p && t) { for (int i = 0; i < l.n; i++) p[i] = l.at + i; qsort(p, l.n, sizeof *p, bySongAt); for (int i = 0; i < l.n; i++) t[i] = *p[i]; media_image::toss(l.at); l.at = t; l.cap = l.n; } else media_image::toss(t); media_image::toss(p);
}

// ---- songs from somewhere else, brought by plugins. Kept as text one behind the other, a tenth of what a list of them would take
struct Pack { char* at; DWORD n, cap; int songs; void clear() { media_image::toss(at); at = NULL; n = cap = 0; songs = 0; } }; static Pack packs[plugins::SOURCES], coming[plugins::SOURCES]; static CRITICAL_SECTION shelf; static volatile LONG mixed;   // mixed: the lists must be put together again
static bool put(Pack& p, const char* s, int cap) { char t[260]; letters::copy(t, min(cap, (int)sizeof t), s ? s : ""); for (char* c = t; *c; c++) if ((BYTE)*c < ' ') *c = ' '; const DWORD n = strlen(t) + 1; if (p.n + n > p.cap) return false; memcpy(p.at + p.n, t, n); p.n += n; return true; }
static bool fromSource(int k, const JupiterSong* s, int n, bool first, bool last)            // any thread
{
    EnterCriticalSection(&shelf); Pack& p = coming[k]; if (first) p.clear(); bool ok = true;
    for (int i = 0; i < n && ok; i++)
    {
        if (p.songs >= MOST_SONGS - MOST_FILES) { ok = false; break; } if (!s[i].id || !*s[i].id) continue; if (p.cap - p.n < 1200) { const DWORD c = p.cap ? p.cap * 2 : 65536; char* t = (char*)media_image::big(c); if (!t) { ok = false; break; } if (p.n) memcpy(t, p.at, p.n); media_image::toss(p.at); p.at = t; p.cap = c; }
        char q[260]; plugins::remotePath(q, sizeof q, k, s[i]); const DWORD x[2] = { (DWORD)(max(0, s[i].track) + (s[i].disc > 1 ? s[i].disc * 1000 : 0)), (DWORD)max(0, s[i].ms) }; memcpy(p.at + p.n, x, 8); p.n += 8; const bool same = !s[i].albumArtist || s[i].artist && !_stricmp(s[i].albumArtist, s[i].artist); put(p, q, 260); put(p, s[i].title, 128); put(p, s[i].artist, 128); put(p, s[i].album, 128); put(p, same ? "" : s[i].albumArtist, 128); p.songs++;
    }
    if (last) { packs[k].clear(); packs[k] = p; memset(&p, 0, sizeof p); InterlockedExchange(&mixed, 1); SetEvent(wake); } LeaveCriticalSection(&shelf); return ok;
}
static void unpack(List<Song>& to)                                                         // behind the songs that are there
{
    EnterCriticalSection(&shelf); int n = to.n; for (int k = 0; k < plugins::SOURCES; k++) n += packs[k].songs; if (n > to.n) { Song* t = (Song*)media_image::big(n * sizeof(Song)); if (t) { if (to.n) memcpy(t, to.at, to.n * sizeof(Song)); media_image::toss(to.at); to.at = t; to.cap = n; } }
    for (int k = 0; k < plugins::SOURCES; k++) { const char* c = packs[k].at; for (int i = 0; i < packs[k].songs && to.n < to.cap; i++) { Song& s = to.at[to.n++]; memset(&s, 0, sizeof s); memcpy(&s.track, c, 4); memcpy(&s.ms, c + 4, 4); c += 8; char* const f[5] = { s.path, s.title, s.artist, s.album, s.owner }; for (int j = 0; j < 5; j++) { const DWORD m = strlen(c) + 1; memcpy(f[j], c, m); c += m; } } } LeaveCriticalSection(&shelf);
}
static void twins(List<Song>& l) { int n = min(l.n, 1); for (int i = 1; i < l.n; i++) { const Song &a = l.at[n - 1], &b = l.at[i]; if (plugins::remote(b.path) && !plugins::remote(a.path) && a.track == b.track && !_stricmp(a.title, b.title) && !_stricmp(a.album, b.album) && !_stricmp(by(a), by(b))) continue; if (n != i) l.at[n] = b; n++; } l.n = n; }   // a song that is on the console as well: only that one
static const struct { const char* name; int kinds; } kUsual[] = { { "Films", FILM }, { "Movies", FILM }, { "Videos", FILM }, { "Video", FILM }, { "Music", SONG }, { "MP3", SONG }, { "Pictures", PICTURE }, { "Photos", PICTURE }, { "Images", PICTURE }, { "DCIM", PICTURE }, { "Media", ALL } };

static const DWORD kCache = 0x4a4d5331;                                                   // songs with their tags, so that only new files are opened next time
static void keep(const Library& l) { HANDLE f = CreateFileA(MEDIA_HOME "media_songs.bin", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; DWORD g, h[3] = { kCache, sizeof(Song), l.songs.n }; WriteFile(f, h, 12, &g, NULL); if (l.songs.n) WriteFile(f, l.songs.at, l.songs.n * sizeof(Song), &g, NULL); CloseHandle(f); }
static Library* remembered()
{
    Library* l = new Library; memset(l, 0, sizeof *l); HANDLE f = CreateFileA(MEDIA_HOME "media_songs.bin", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return l; DWORD g = 0, h[3];
    if (ReadFile(f, h, 12, &g, NULL) && g == 12 && h[0] == kCache && h[1] == sizeof(Song) && h[2] <= MOST_FILES && h[2]) { l->songs.at = (Song*)media_image::big(h[2] * sizeof(Song)); if (l->songs.at && ReadFile(f, l->songs.at, h[2] * sizeof(Song), &g, NULL) && g == h[2] * sizeof(Song)) l->songs.n = l->songs.cap = h[2]; } CloseHandle(f); return l;
}
static void freeLibrary(Library* l) { if (l) { l->films.clear(); l->songs.clear(); l->albums.clear(); delete l; } }
template <class T> static void copyList(List<T>& to, const List<T>& from) { to.at = from.n ? (T*)media_image::big(from.n * sizeof(T)) : NULL; to.n = to.cap = to.at ? from.n : 0; if (to.n) memcpy(to.at, from.at, to.n * sizeof(T)); }
template <class T> static void unique(List<T>& l) { int n = min(l.n, 1); for (int i = 1; i < l.n; i++) if (_stricmp(l.at[i].path, l.at[n - 1].path)) l.at[n++] = l.at[i]; l.n = n; }
static void publish(const Library& l, bool done)                                         // hands sorted copies to the pages: every second and a half while looking, and at the end
{
    published = GetTickCount(); if (fresh && !done) return; Library* c = new Library; memset(c, 0, sizeof *c); copyList(c->films, l.films); copyList(c->songs, l.songs); copyList(c->albums, l.albums); unpack(c->songs);
    if (c->films.n) qsort(c->films.at, c->films.n, sizeof(Film), byFilm); if (c->albums.n) qsort(c->albums.at, c->albums.n, sizeof(Album), byAlbum); sortSongs(c->songs); unique(c->films); unique(c->songs); twins(c->songs); c->done = done;
    if (!done) sys::logf("media: so far %d films, %d songs, %d picture folders, %d folders read, %u files opened\n", c->films.n, c->songs.n, c->albums.n, walked, opened); while (fresh) Sleep(20); fresh = c; InterlockedIncrement(&found);
}
static DWORD mark_(const Library& l) { DWORD h = l.songs.n; for (int i = 0; i < l.songs.n; i++) h = h * 31 + hash(l.songs.at[i].path) + l.songs.at[i].size; return h; }
static DWORD WINAPI scanner(void*)
{
    Library* old = remembered(); DWORD kept = mark_(*old);                                  // old: what the last look brought
    for (;;)
    {
        WaitForSingleObject(wake, INFINITE); if (!InterlockedExchange(&wanted, 0)) { if (InterlockedExchange(&mixed, 0)) publish(*old, true); continue; } looking = 1; stopScan = 0; const DWORD t = GetTickCount(); published = t; opened = 0; walked = 0; Library l; memset(&l, 0, sizeof l);
#ifdef TEST_MEDIA
        walk(l, old, "game:\\testdata", ALL, 0);
#endif
#ifdef TEST_PLAYER
        walk(l, old, "game:\\testdata\\music", ALL, 0);
#endif
#if !defined TEST_PLAYER && !defined TEST_MEDIA || defined TEST_MEDIA_REAL
        char p[260]; for (int i = 0; i < DRIVES; i++) if (drive[i].here) { if (i) { walk(l, old, drive[i].link, ALL, 0); continue; } for (int k = 0; k < sizeof kUsual / sizeof *kUsual; k++) { join(p, drive[i].link, kUsual[k].name); walk(l, old, p, kUsual[k].kinds, 0); } }   // a stick: everything on it; the hard drive: the usual folder names
#endif
        for (int i = 0;; i++) { EnterCriticalSection(&lock); const bool more = i < folders; const Folder f = folder[more ? i : 0]; LeaveCriticalSection(&lock); if (!more) break; walk(l, old, f.path, f.kinds, 0); }
        sys::logf("media: %d films, %d songs, %d picture folders in %u ms, %d folders read, %u files opened%s\n", l.films.n, l.songs.n, l.albums.n, GetTickCount() - t, walked, opened, stopScan ? ", stopped" : "");
        if (stopScan) for (int i = 0; i < old->songs.n; i++) { Song* s = l.songs.add(); if (s) *s = old->songs.at[i]; }                                                           // begun again: what was read stays known
        else { InterlockedExchange(&mixed, 0); publish(l, true); old->films.clear(); old->albums.clear(); old->films = l.films; old->albums = l.albums; memset(&l.films, 0, sizeof l.films); memset(&l.albums, 0, sizeof l.albums); } sortSongs(l.songs); unique(l.songs); const DWORD m = mark_(l); if (m != kept) { kept = m; keep(l); } old->songs.clear(); old->songs = l.songs; l.films.clear(); l.albums.clear(); looking = 0;
    }
}
static void look() { stopScan = 1; InterlockedExchange(&wanted, 1); SetEvent(wake); }
static bool take() { Library* l = fresh; if (!l) return false; freeLibrary(now); now = l; fresh = NULL; return true; }   // worker thread, between pages
static void load()
{
    InitializeCriticalSection(&shelf); plugins::songsOf = fromSource; InitializeCriticalSection(&lock); wake = CreateEvent(NULL, FALSE, FALSE, NULL); now = new Library; memset(now, 0, sizeof *now); mount(); drives(); restore();
    HANDLE h = CreateThread(NULL, 512 * 1024, scanner, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 3); SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(h); CloseHandle(h); look();
}
}
