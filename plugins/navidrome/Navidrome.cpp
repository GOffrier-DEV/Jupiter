// Navidrome for Jupiter: the user's own music server (Navidrome, or another one that speaks the Subsonic API). Its songs stand in Media > Music beside the files on the drives, and
// Media > Network share > Navidrome has the rest: signing in, search, play lists, favourites, ratings. net.h, server.h and stream.h talk to the server, here are the console and the pages.
#include "jupiter_plugin.h"
#include <process.h>
#include "stream.h"
JUPITER_PLUGIN("Navidrome", "1.0", "GOffrier-DEV", "GPL-2.0-or-later", "Plays the music of your own Navidrome or Subsonic server. Its songs appear in Media > Music, and everything else is under Media > Network share")
extern "C" { void XeCryptRandom(BYTE* to, DWORD n); LONG XeKeysObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size); BOOL XeKeysUnObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size); }   // the first gives a status, 0 = done; the second TRUE = done and unchanged

// ---- the console
namespace host
{
static CRITICAL_SECTION threadDoor; static HANDLE threads[64];
static bool in(SOCKET s, const fd_set& f) { for (u_int i = 0; i < f.fd_count; i++) if (f.fd_array[i] == s) return true; return false; }
int open(const char* name, int port)
{
    if (!jupiter::network()) return -1; sockaddr_in a; ZeroMemory(&a, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((WORD)port); a.sin_addr.s_addr = inet_addr(name);
    if (a.sin_addr.s_addr == INADDR_NONE) { XNDNS* d = NULL; if (XNetDnsLookup(name, NULL, &d) || !d) return -1; for (int i = 0; i < 200 && d->iStatus == WSAEINPROGRESS && !nav::halt; i++) Sleep(30); const bool found = !d->iStatus && d->cina; if (found) a.sin_addr = d->aina[0]; XNetDnsRelease(d); if (!found) return -1; }
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return -1; BOOL on = TRUE; u_long yes = 1; int room = 128 << 10; setsockopt(s, SOL_SOCKET, 0x5801, (const char*)&on, sizeof on); setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char*)&room, sizeof room);   // 0x5801: without the console's own encryption
    if (!ioctlsocket(s, FIONBIO, &yes)) { connect(s, (const sockaddr*)&a, sizeof a); for (int i = 0; i < 300 && !nav::halt; i++) { fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e); timeval t = { 0, 0 }; const int k = select(0, NULL, &w, &e, &t); if (k > 0 && in(s, w)) return (int)s; if (k) break; Sleep(i < 50 ? 2 : 25); } }
    closesocket(s); return -1;
}
void close(int s) { shutdown((SOCKET)s, SD_BOTH); closesocket((SOCKET)s); }
int read(int s, void* to, int n) { const int k = recv((SOCKET)s, (char*)to, n, 0); return k > 0 ? k : k < 0 && WSAGetLastError() == WSAEWOULDBLOCK ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = ::send((SOCKET)s, (const char*)from, n, 0); return k > 0 ? k : k < 0 && WSAGetLastError() == WSAEWOULDBLOCK ? 0 : -1; }
void wait(int s, int ms) { fd_set r; FD_ZERO(&r); FD_SET((SOCKET)s, &r); for (int i = 0; i < ms; i += 2) { fd_set x = r; timeval t = { 0, 0 }; if (select(0, &x, NULL, NULL, &t)) return; Sleep(2); } }   // never a select() that waits itself: it does not come back when the network goes down meanwhile
u32 ticks() { return GetTickCount(); } void random(void* to, int n) { XeCryptRandom((BYTE*)to, n); } void sleep(int ms) { Sleep(ms); }
void logf(const char* f, ...) { char t[300]; va_list a; va_start(a, f); _vsnprintf_s(t, sizeof t, _TRUNCATE, f, a); va_end(a); jupiter::log("%s", t); }
void* big(size_t n) { return calloc(1, n); } void toss(void* p) { free(p); }
void Lock::make() { InitializeCriticalSection((CRITICAL_SECTION*)room); } void Lock::enter() { EnterCriticalSection((CRITICAL_SECTION*)room); } void Lock::leave() { LeaveCriticalSection((CRITICAL_SECTION*)room); }
typedef char fits[sizeof(CRITICAL_SECTION) <= sizeof(Lock) ? 1 : -1];
struct Job { void (*run)(void*); void* user; }; static unsigned __stdcall go(void* p) { Job j = *(Job*)p; free(p); j.run(j.user); return 0; }
bool thread(void (*run)(void*), void* user)
{
    Job* j = (Job*)malloc(sizeof(Job)); if (!j) return false; j->run = run; j->user = user; EnterCriticalSection(&threadDoor); int k = -1; for (int i = 0; i < 64; i++) { if (threads[i] && WaitForSingleObject(threads[i], 0) == WAIT_OBJECT_0) { CloseHandle(threads[i]); threads[i] = NULL; } if (!threads[i] && k < 0) k = i; }
    if (k >= 0 && !nav::halt) { threads[k] = (HANDLE)_beginthreadex(NULL, 64 << 10, go, j, CREATE_SUSPENDED, NULL); if (threads[k]) { XSetThreadProcessor(threads[k], 5); ResumeThread(threads[k]); } else k = -1; } else k = -1; LeaveCriticalSection(&threadDoor); if (k < 0) free(j); return k >= 0;
}
static void ended() { for (int i = 0; i < 64; i++) if (threads[i]) { WaitForSingleObject(threads[i], INFINITE); CloseHandle(threads[i]); threads[i] = NULL; } }   // every one looks at "halt"
}
using namespace nav;

// ---- files: the account, scrambled with a key only this console has, and the list of all songs
static void path(char* to, const char* name) { sprintf_s(to, 300, "%s%s", jupiter::folder(), name); }
static bool store(const char* name, const void* a, DWORD na, const void* b = NULL, DWORD nb = 0)   // any thread
{
    char p[300], q[300]; path(p, name); sprintf_s(q, "%s.new", p); const HANDLE f = CreateFileA(q, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); if (f == INVALID_HANDLE_VALUE) return false; DWORD k = 0; bool ok = WriteFile(f, a, na, &k, NULL) && k == na; if (nb) ok = WriteFile(f, b, nb, &k, NULL) && k == nb && ok; CloseHandle(f); if (!ok) { DeleteFileA(q); return false; } DeleteFileA(p); return MoveFileA(q, p) != 0;
}
static u8* fetchFile(const char* name, DWORD most, DWORD* n)                             // any thread; give it back with free
{
    char p[300]; path(p, name); *n = 0; const HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return NULL; const DWORD size = GetFileSize(f, NULL); u8* b = size && size <= most ? (u8*)malloc(size) : NULL; DWORD k = 0; if (b && (!ReadFile(f, b, size, &k, NULL) || k != size)) { free(b); b = NULL; } CloseHandle(f); if (b) *n = size; return b;
}
static void gone(const char* name) { char p[300]; path(p, name); DeleteFileA(p); }
struct Kept { u32 magic; Account a; }; enum { ACCOUNT = 0x4E415641 };
static void keep() { Kept k; ZeroMemory(&k, sizeof k); k.magic = ACCOUNT; k.a = who(); k.a.refused = false; BYTE out[sizeof(Kept) + 64]; DWORD n = sizeof out; if (XeKeysObfuscate(FALSE, (const BYTE*)&k, sizeof k, out, &n) || !store("account.bin", out, n)) jupiter::log("the account could not be kept"); }
static void remember() { DWORD n; u8* b = fetchFile("account.bin", sizeof(Kept) + 64, &n); if (!b) return; Kept k; BYTE* o = (BYTE*)calloc(1, sizeof k + 64); DWORD m = sizeof k + 64; if (o && XeKeysUnObfuscate(FALSE, b, n, o, &m) && m == sizeof k) { memcpy(&k, o, sizeof k); if (k.magic == ACCOUNT && k.a.on) { Held h(door); account = k.a; } } else jupiter::log("the kept account cannot be read"); free(o); free(b); }

// ---- settings, copied for the threads
static const char* const QUALITY[] = { "Original", "320 kbit/s", "192 kbit/s", "128 kbit/s" }; static const char* const HOW[] = { "&format=raw", "&format=mp3&maxBitRate=320", "&format=mp3&maxBitRate=192", "&format=mp3&maxBitRate=128" };
static volatile LONG inMusic, quality, plays, changed, lookNow; static volatile LONG collecting; static volatile LONG known;   // changed: the settings, so the songs are handed over again. known: how many songs the collection has
static void settings() { const LONG m = jupiter::number("music"), q = jupiter::number("quality"); if (m != inMusic || q != quality) changed = 1; inMusic = m; quality = q; plays = jupiter::number("plays"); }
static const char* suffix(const char* s) { return quality ? "mp3" : s; }

static bool navidrome = true;                                                            // Navidrome gives an album's picture for the album's id, so an album's songs share one
// ---- the thread that keeps the collection up to date and reports what was heard
static void hand(const Pack& p)                                                          // the collection goes to Media > Music
{
    if (!inMusic || !p.songs) { jupiter::songs(NULL, 0, true, true); jupiter::refresh(); return; } JupiterSong* s = (JupiterSong*)calloc(256, sizeof(JupiterSong)); if (!s) return; u32 at = 0; int n = 0; bool first = true; Pack::Song g;
    for (;;) { const bool more = p.next(at, g); if (more) { JupiterSong& j = s[n++]; j.size = sizeof j; j.id = g.id; j.suffix = suffix(g.suffix); j.title = g.title; j.artist = g.artist; j.album = g.album; j.albumArtist = g.albumArtist[0] ? g.albumArtist : NULL; j.track = g.track; j.disc = g.disc; j.ms = g.ms; } if (n == 256 || !more) { if (!jupiter::songs(s, n, first, !more)) { if (more) jupiter::songs(NULL, 0, false, true); jupiter::log("not every song had room in Media > Music"); break; } first = false; n = 0; } if (!more || halt) break; }
    free(s); jupiter::refresh();
}
static bool open(Pack& p, char* stampOf)                                                 // the collection as it was kept
{
    DWORD n; u8* b = fetchFile("songs.bin", 16 << 20, &n); if (!b) return false; Head h; u8 of[16]; ofWhom(who(), of); bool ok = n > sizeof h; if (ok) { memcpy(&h, b, sizeof h); ok = h.magic == MAGIC && h.bytes == n - sizeof h && !memcmp(of, h.of, 16) && h.songs <= MOST_SONGS; }
    if (ok) { p.clear(); ok = p.room(h.bytes); if (ok) { memcpy(p.at, b + sizeof h, h.bytes); p.n = h.bytes; p.songs = h.songs; h.stamp[sizeof h.stamp - 1] = 0; strcpy_s(stampOf, 56, h.stamp); } } free(b); return ok;
}
// signin.ini in the plugin's folder, for those who don't like the keyboard on the screen: three lines, server=, user= and password=. Once it has worked it is deleted, so that no password lies about. False: done with it
static bool fromFile(Found& f)
{
    DWORD n; u8* b = fetchFile("signin.ini", 2048, &n); if (!b) return false; char v[3][256] = { "", "", "" }; static const char* const keys[] = { "server=", "user=", "password=" };
    for (DWORD i = 0; i < n;) { DWORD e = i; while (e < n && b[e] != '\r' && b[e] != '\n') e++; for (int k = 0; k < 3; k++) { const DWORD l = (DWORD)strlen(keys[k]); if (e - i >= l && e - i - l < 256 && !_strnicmp((const char*)b + i, keys[k], l)) { memcpy(v[k], b + i + l, e - i - l); v[k][e - i - l] = 0; } } i = e + 1; } SecureZeroMemory(b, n); free(b);
    Place at; int c = v[0][0] && v[1][0] && v[2][0] ? look(v[0], at, f, NULL) : 40; if (c == FINE && !at.tls && !local(at.name) && _strnicmp(v[0], "http://", 7)) c = UNKNOWN_CERTIFICATE; if (c == FINE) c = enter(at, v[1], v[2], f, NULL); SecureZeroMemory(v, sizeof v); if (c == NO_ANSWER || c == GAVE_UP) return true;   // the network may still be starting: again in a moment
    if (c == FINE) { navidrome = !strcmp(f.type, "navidrome"); keep(); gone("signin.ini"); jupiter::toast("Navidrome: signed in"); } else jupiter::toast("Navidrome: signin.ini did not work. Sign in under Media > Network share"); jupiter::log("signin.ini: %d", c); return false;
}
static void worker(void*)
{
    Pack p; p.make(); char have[56] = "", now[56]; long mine = -1; u32 next = 0, wait = 0; Found* f = newFound(); if (!f) return;
    bool file = true; u32 fileAt = GetTickCount();                                       // signin.ini is still to be looked at
    while (!halt)
    {
        Sleep(200); if (file && (int)(GetTickCount() - fileAt) >= 0) { file = fromFile(*f); fileAt = GetTickCount() + 10000; } const Account a = who(); if (mine != turn) { mine = turn; p.clear(); have[0] = 0; if (a.on) open(p, have); known = p.songs; hand(p); changed = 0; next = GetTickCount(); wait = 0; } if (!a.on || a.refused) continue;
        if (InterlockedExchange(&changed, 0)) hand(p); if (plays) report(*f); else { Held h(ears.l); ears.n = 0; ears.loud[0] = 0; }
        if (InterlockedExchange(&lookNow, 0)) { next = GetTickCount(); have[0] = 0; } if ((int)(GetTickCount() - next) < 0) continue;
        bool busy; if (stamp(*f, now, sizeof now, &busy) < 0 || f->code == GAVE_UP) { wait = wait ? min(wait * 2, 300000u) : 15000; next = GetTickCount() + wait; jupiter::refresh(); continue; } wait = 0; navidrome = !strcmp(f->type, "navidrome"); next = GetTickCount() + 300000; if (f->code || !strcmp(now, have) || mine != turn) continue; if (busy && p.songs) { next = GetTickCount() + 15000; continue; }
        const u32 t = GetTickCount(); Pack q; q.make(); collecting = 1; jupiter::refresh(); const int c = collect(*f, q, NULL); collecting = 0; if (c != FINE || mine != turn) { jupiter::log("collecting the songs: %d", c); q.clear(); next = GetTickCount() + 30000; jupiter::refresh(); continue; }
        p.clear(); p = q; known = p.songs; strcpy_s(have, now); const u32 t2 = GetTickCount(); hand(p); jupiter::log("%d songs in %u ms, handed over in %u ms", p.songs, t2 - t, GetTickCount() - t2); Head h; ZeroMemory(&h, sizeof h); h.magic = MAGIC; h.songs = p.songs; h.bytes = p.n; if (!busy) strcpy_s(h.stamp, have); else { have[0] = 0; next = GetTickCount() + 30000; } ofWhom(a, h.of); if (!store("songs.bin", &h, sizeof h, p.at, p.n)) jupiter::log("the list of songs could not be kept");
    }
    p.clear(); drop(f);
}

// ---- small pictures for the rows: four threads fetch them, idle() hands them to Jupiter
struct Thumb { u64 key; char cover[140]; u8* bytes; u32 n; int state; }; enum { FREE, WANTED, COMING, HERE, NOTHING }; static Thumb thumbs[48]; static host::Lock thumbDoor; static u64 without[256]; static int withoutN;   // without: pictures that cannot be had, so nobody asks again
static u64 keyOf(const char* s) { u64 h = 14695981039346656037ULL; for (; *s; s++) h = (h ^ (u8)*s) * 1099511628211ULL; return h; }
static short picture(const Item& i)                                                      // from fill(): the picture, or -1 and it is fetched
{
    char c[140]; if (navidrome && (i.kind == ALBUM ? i.id : i.albumId)[0]) sprintf_s(c, "al-%.128s", i.kind == ALBUM ? i.id : i.albumId); else copy(c, i.cover[0] ? i.cover : i.id, sizeof c); if (!c[0]) return -1; const u64 key = keyOf(c); const short had = jupiter::image(key, NULL, 0); if (had >= 0) return had;
    Held h(thumbDoor); for (int k = 0; k < 256; k++) if (without[k] == key) return -1; int at = -1; for (int k = 0; k < 48; k++) { if (thumbs[k].state != FREE && thumbs[k].key == key) return -1; if (at < 0 && thumbs[k].state == FREE) at = k; } if (at >= 0) { Thumb& t = thumbs[at]; t.key = key; strcpy_s(t.cover, c); t.bytes = NULL; t.state = WANTED; } return -1;
}
static void forget() { Held h(thumbDoor); for (int k = 0; k < 48; k++) if (thumbs[k].state == WANTED) thumbs[k].state = FREE; }   // another page is shown
static void painter(void*)
{
    while (!halt) { int at = -1; { Held h(thumbDoor); for (int k = 0; k < 48 && at < 0; k++) if (thumbs[k].state == WANTED) { at = k; thumbs[k].state = COMING; } } if (at < 0) { Sleep(15); continue; } char q[512]; Text t(q, sizeof q); t.raw("&size=64&id=").form(thumbs[at].cover); u32 n; u8* b = fetch("getCoverArt", q, 256 << 10, &n); Held h(thumbDoor); thumbs[at].bytes = b; thumbs[at].n = n; thumbs[at].state = b ? HERE : NOTHING; if (b) jupiter::refresh(); }
}
static int hang(void*)                                                                   // one picture at a time, on the plugins' thread
{
    static int fresh; Thumb t; int at = -1; bool more = false; { Held h(thumbDoor); for (int k = 0; k < 48; k++) { if (thumbs[k].state == HERE || thumbs[k].state == NOTHING) { if (at < 0) at = k; else more = true; } } if (at >= 0) { t = thumbs[at]; thumbs[at].state = FREE; } } if (at < 0) { if (fresh) { fresh = 0; jupiter::refresh(); } return 0; }
    if (t.state == HERE && jupiter::image(t.key, t.bytes, t.n) >= 0) fresh++; else if (reach == 1) { Held h(thumbDoor); without[withoutN++ & 255] = t.key; } free(t.bytes); if (fresh >= 8) { fresh = 0; jupiter::refresh(); } return more;
}

// ---- pages. A page is known by the id of the row that opened it and its arg; what the server said for it is kept for a while
enum { ROOT, P_FOUND = 1, P_STARRED, P_LISTS, P_NEW, P_RECENT, P_OFTEN, P_TOP, P_ALBUMS, P_ARTISTS, P_GENRES, P_GENRE, P_ALBUM, P_ARTIST, P_PLAYLIST, P_SONG, P_ADD,
       A_SERVER = 100, A_USER, A_PASSWORD, A_ENTER, A_SEARCH, A_SHUFFLE, A_MUSIC, A_QUALITY, A_PLAYS, A_LOOK, A_LEAVE, A_AGAIN, A_ITEM, A_PLAY, A_STAR, A_RATE, A_NEWLIST, A_INTO, A_RENAME, A_DELETE, A_OUT, A_STARALBUM, A_NOW };
struct Page { DWORD id; char arg[264]; Found* f; u32 at, used; long turn; bool on; }; static Page pages[10]; enum { ROWS = 480 };
static Page* cached(DWORD id, const char* arg) { for (int i = 0; i < 10; i++) if (pages[i].on && pages[i].id == id && pages[i].turn == turn && !strcmp(pages[i].arg, arg ? arg : "")) { pages[i].used = GetTickCount(); return &pages[i]; } return NULL; }
static void stale(DWORD id) { for (int i = 0; i < 10; i++) if (pages[i].id == id) pages[i].at = GetTickCount() - 86400000; }
static const char* patience = "Asking the server"; static bool waiting(void* since_) { return !since_ || GetTickCount() - *(u32*)since_ < 400 || jupiter::progress(patience); }   // a word only when it takes a moment; B gives up
static int question(Found& f, const char* e, const char* q) { u32 t = GetTickCount(); return ask(f, e, q, Tick(waiting, &t)); }
static void part(const char* arg, int n, char* to, int cap) { const char* s = arg ? arg : ""; while (n-- && *s) { while (*s && *s != '\n') s++; if (*s) s++; } int k = 0; while (s[k] && s[k] != '\n' && k < cap - 1) { to[k] = s[k]; k++; } to[k] = 0; }   // an arg is made of lines
static Page* page(JupiterView* v, u32 fresh)                                             // from fill(): the page's content, asked for when it is older than this. NULL: it could not be had, the user reads why
{
    Page* p = cached(v->id, v->arg); if (p && !since(p->at, fresh)) return p; char id[200], q[900]; part(v->arg, 0, id, sizeof id); Text t(q, sizeof q); const char* e = "getPlaylists";
    switch (v->id)
    {
    case P_FOUND: e = "search3"; t.raw("&artistCount=20&albumCount=40&songCount=300&query=").form(v->arg); break; case P_STARRED: e = "getStarred2"; break; case P_ALBUMS: e = "getAlbumList2"; t.raw("&type=alphabeticalByName&size=400&offset=").number(atoi(id)); break; case P_ARTISTS: e = "getArtists"; break; case P_GENRES: e = "getGenres"; break;
    case P_NEW: case P_RECENT: case P_OFTEN: case P_TOP: e = "getAlbumList2"; t.raw("&size=100&type=").raw(v->id == P_NEW ? "newest" : v->id == P_RECENT ? "recent" : v->id == P_OFTEN ? "frequent" : "highest"); break;
    case P_GENRE: e = "getSongsByGenre"; t.raw("&count=500&genre=").form(v->arg); break; case P_ALBUM: e = "getAlbum"; t.raw("&id=").form(id); break; case P_ARTIST: e = "getArtist"; t.raw("&id=").form(id); break; case P_PLAYLIST: e = "getPlaylist"; t.raw("&id=").form(id); break; case P_SONG: e = "getSong"; t.raw("&id=").form(id); break;
    }
    Found* f = newFound(); if (!f) { jupiter::fail(v, "Not enough memory"); return NULL; } question(*f, e, q); if (f->code) { if (p && f->code < 0 && f->code != GAVE_UP) { drop(f); strcpy_s(v->tip, "The server does not answer. This is what it said last"); return p; } jupiter::fail(v, "%s", words(*f)); drop(f); return NULL; }
    if (!p) { p = pages; for (int i = 0; i < 10; i++) { if (!pages[i].on) { p = &pages[i]; break; } if (pages[i].used - p->used > 0x80000000u) p = &pages[i]; } } drop(p->f); p->f = f; p->id = v->id; copy(p->arg, v->arg ? v->arg : "", sizeof p->arg); p->at = p->used = GetTickCount(); p->turn = turn; p->on = true; return p;
}
static void length(int s, char* to, int cap) { if (s >= 3600) sprintf_s(to, cap, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else sprintf_s(to, cap, "%d:%02d", s / 60, s % 60); }
static JupiterRow* row(JupiterView* v, const Item& i, int n, bool pictures, bool artist)   // one song, album, artist, play list or genre
{
    char l[24]; length(i.seconds, l, sizeof l); JupiterRow* r = jupiter::add(v, i.title[0] ? i.title : "Without a name"); r->data = n + 1; char d[256]; Text t(d, sizeof d);
    switch (i.kind)
    {
    case SONG: r->id = A_ITEM; if (artist && i.artist[0]) t.raw(i.artist).raw(", "); t.raw(l); break; case ALBUM: r->id = P_ALBUM; if (artist && i.artist[0]) t.raw(i.artist); if (i.year) t.raw(t.n ? ", " : "").number(i.year); if (i.count) t.raw(t.n ? ", " : "").number(i.count).raw(i.count == 1 ? " song" : " songs"); break;
    case ARTIST: r->id = P_ARTIST; t.number(i.count).raw(i.count == 1 ? " album" : " albums"); break; case PLAYLIST: r->id = P_PLAYLIST; t.number(i.count).raw(i.count == 1 ? " song, " : " songs, ").raw(l); break; default: r->id = P_GENRE; t.number(i.count).raw(i.count == 1 ? " song" : " songs"); break;
    }
    if (i.rating) t.raw(", ").number(i.rating).raw(" of 5"); if (i.star) t.raw(", favourite"); copy(r->detail, d[0] == ',' ? d + 2 : d, sizeof r->detail); if (i.kind != SONG) r->flags = JUPITER_OPENS; if (pictures && (i.kind == SONG || i.kind == ALBUM)) r->image = picture(i); return r;
}
static int show(JupiterView* v, Found& f, int kind, const char* caption, bool pictures, bool artist = true) { int n = 0, all = 0; for (int i = 0; i < f.list.n; i++) if (f.list.at[i].kind == kind) { all++; if (v->count >= ROWS) continue; if (!n++ && caption) jupiter::caption(v, caption); row(v, f.list.at[i], i, pictures, artist); } if (all > n) { char t[64]; sprintf_s(t, "and %d more", all - n); jupiter::caption(v, t); } return n; }
static void buttons(JupiterView* v, const char* a, const char* x, const char* y) { strcpy_s(v->a, a); strcpy_s(v->x, x); strcpy_s(v->y, y); }
static void letter(const char* name, char* to) { if (!_strnicmp(name, "the ", 4)) name += 4; const char c = (char)(*name & ~32); if (c >= 'A' && c <= 'Z') { to[0] = c; to[1] = 0; } else strcpy_s(to, 8, (u8)*name >= 0x80 ? "Other" : "0-9"); }
static void inner(JupiterView* v)
{
    static DWORD lastId; static char lastArg[264]; if (lastId != v->id || strncmp(lastArg, v->arg ? v->arg : "", 263)) { forget(); lastId = v->id; copy(lastArg, v->arg ? v->arg : "", sizeof lastArg); }
    Page* p = page(v, v->id == P_LISTS || v->id == P_PLAYLIST || v->id == P_ADD || v->id == P_RECENT || v->id == P_STARRED || v->id == P_SONG ? 60000 : 600000); if (!p) return; Found& f = *p->f; const Draft& h = f.head; char id[200]; part(v->arg, 0, id, sizeof id);
    switch (v->id)
    {
    case P_FOUND: case P_STARRED: copy(v->title, v->id == P_FOUND ? v->arg : "Favourites", sizeof v->title); show(v, f, ARTIST, "Artists", false); show(v, f, ALBUM, "Albums", true); show(v, f, SONG, "Songs", true); strcpy_s(v->note, v->id == P_FOUND ? "Nothing found" : "No favourites yet. Y on a song or an album makes one"); buttons(v, "Choose", "Play", "Options"); break;
    case P_LISTS: { strcpy_s(v->title, "Play lists"); JupiterRow* r = jupiter::add(v, "New play list"); r->id = A_NEWLIST; show(v, f, PLAYLIST, NULL, false); buttons(v, "Choose", "Play", ""); break; }
    case P_NEW: case P_RECENT: case P_OFTEN: case P_TOP: strcpy_s(v->title, v->id == P_NEW ? "Recently added" : v->id == P_RECENT ? "Recently played" : v->id == P_OFTEN ? "Most played" : "Top rated"); show(v, f, ALBUM, NULL, true); strcpy_s(v->note, "Nothing here yet"); buttons(v, "Open", "Play", "Favourite"); break;
    case P_ALBUMS: { strcpy_s(v->title, "Albums"); show(v, f, ALBUM, NULL, true); if (f.list.n >= 400) { JupiterRow* r = jupiter::opens(v, P_ALBUMS, "More albums"); r->data = 0; } strcpy_s(v->note, "No albums"); buttons(v, "Open", "Play", "Favourite"); break; }
    case P_ARTISTS:
        strcpy_s(v->title, "Artists"); strcpy_s(v->note, "No artists"); if (f.list.n <= ROWS || id[0]) { if (id[0]) copy(v->title, id, sizeof v->title); for (int i = 0; i < f.list.n && v->count < ROWS; i++) { char l[8]; letter(f.list.at[i].title, l); if (!id[0] || !strcmp(l, id)) row(v, f.list.at[i], i, false, false); } buttons(v, "Open", "Play", "Favourite"); break; }
        { static const char* const all[] = { "0-9", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "Other" }; for (int k = 0; k < 28; k++) { int n = 0; for (int i = 0; i < f.list.n; i++) { char l[8]; letter(f.list.at[i].title, l); n += !strcmp(l, all[k]); } if (n) jupiter::opens(v, P_ARTISTS, all[k], n == 1 ? "%d artist" : "%d artists", n)->data = 0; } } strcpy_s(v->a, "Open"); break;
    case P_GENRES: strcpy_s(v->title, "Genres"); show(v, f, GENRE, NULL, false); strcpy_s(v->note, "No genres"); buttons(v, "Open", "", ""); break;
    case P_GENRE: copy(v->title, v->arg, sizeof v->title); show(v, f, SONG, NULL, true); strcpy_s(v->note, "No songs"); buttons(v, "Play", "Shuffle", "Options"); break;
    case P_ALBUM:
    {
        copy(v->title, h.text[1], sizeof v->title); copy(v->tip, h.text[2], sizeof v->tip); int disc = 0; for (int i = 0; i < f.list.n && v->count < ROWS; i++) { if (f.list.at[i].disc > 1 || disc) if (f.list.at[i].disc != disc) { char t[32]; sprintf_s(t, "Disc %d", disc = f.list.at[i].disc); jupiter::caption(v, t); } row(v, f.list.at[i], i, false, strcmp(f.list.at[i].artist, h.text[2]) != 0); }
        jupiter::caption(v, "This album"); JupiterRow* r = jupiter::add(v, "Favourite"); r->id = A_STARALBUM; r->flags = JUPITER_SWITCH | (h.i.star ? JUPITER_ON : 0); jupiter::opens(v, P_ADD, "Add to a play list")->data = 0; if (h.text[8][0]) jupiter::opens(v, P_ARTIST, "Go to the artist", "%s", h.text[2])->data = 0; buttons(v, "Choose", "Shuffle", "Options"); break;
    }
    case P_ARTIST: { copy(v->title, h.text[1], sizeof v->title); show(v, f, ALBUM, NULL, true, false); jupiter::caption(v, "This artist"); JupiterRow* r = jupiter::add(v, "Favourite"); r->id = A_STARALBUM; r->flags = JUPITER_SWITCH | (h.i.star ? JUPITER_ON : 0); r = jupiter::add(v, "Shuffle everything"); r->id = A_PLAY; buttons(v, "Choose", "Play", "Favourite"); break; }
    case P_PLAYLIST: { copy(v->title, h.text[1], sizeof v->title); show(v, f, SONG, NULL, true); jupiter::caption(v, f.list.n ? "This play list" : "This play list is empty"); JupiterRow* r = jupiter::add(v, "Rename"); r->id = A_RENAME; r = jupiter::add(v, "Delete"); r->id = A_DELETE; r->flags = JUPITER_HOLD; buttons(v, "Choose", "Shuffle", "Options"); break; }
    case P_SONG:
    {
        const Item& i = h.i; copy(v->title, h.text[1], sizeof v->title); char l[24], from[140]; length(i.seconds, l, sizeof l); JupiterRow* r = jupiter::add(v, "Play"); r->id = A_PLAY; r = jupiter::add(v, "Favourite"); r->id = A_STAR; r->flags = JUPITER_SWITCH | (i.star ? JUPITER_ON : 0); r = jupiter::add(v, "Rating"); r->id = A_RATE; if (i.rating) sprintf_s(r->detail, "%d of 5", i.rating); else strcpy_s(r->detail, "None");
        jupiter::opens(v, P_ADD, "Add to a play list")->data = 0; part(v->arg, 1, from, sizeof from); if (from[0]) { r = jupiter::add(v, "Remove from this play list"); r->id = A_OUT; } if (h.text[7][0]) jupiter::opens(v, P_ALBUM, "Go to the album", "%s", h.text[3])->data = 0; if (h.text[8][0]) jupiter::opens(v, P_ARTIST, "Go to the artist", "%s", h.text[2])->data = 0;
        jupiter::caption(v, "About this song"); r = jupiter::add(v, "Length", "%s", l); r->flags = JUPITER_DIM; r = jupiter::add(v, "Format", "%s, %d kbit/s", h.text[5], i.kbits); r->flags = JUPITER_DIM; if (i.year) { r = jupiter::add(v, "Year", "%d", i.year); r->flags = JUPITER_DIM; } r = jupiter::add(v, "Played", i.plays == 1 ? "once" : "%d times", i.plays); r->flags = JUPITER_DIM; buttons(v, "Choose", "", ""); break;
    }
    case P_ADD: { strcpy_s(v->title, "Add to a play list"); JupiterRow* r = jupiter::add(v, "New play list"); r->id = A_NEWLIST; for (int i = 0; i < f.list.n && v->count < ROWS; i++) { r = row(v, f.list.at[i], i, false, false); r->id = A_INTO; r->flags = 0; } buttons(v, "Add", "", ""); break; }
    }
}

// ---- signing in, and the first page
static char server[256], user[64], password[128];
static void state(char* t, int cap)
{
    const Account a = who(); char s[300]; shown(a.place, s, sizeof s); if (!a.on) strcpy_s(t, cap, "Not signed in"); else if (a.refused) strcpy_s(t, cap, "Sign in again"); else if (collecting) sprintf_s(t, cap, "Collecting songs, %d so far", (int)counted); else if (reach < 0) strcpy_s(t, cap, "The server does not answer"); else _snprintf_s(t, cap, _TRUNCATE, "%d songs from %s", (int)known, s);
}
static void detailNetwork(char* t, int cap, void*) { state(t, cap); } static void detailMusic(char* t, int cap, void*) { const Account a = who(); if (a.on) state(t, cap); }
static void fill(JupiterView* v, void*)
{
    const Account a = who(); JupiterRow* r; if (a.on && !a.refused && v->id) { inner(v); return; } if (v->id) { jupiter::fail(v, "Not signed in"); return; } strcpy_s(v->title, "Navidrome"); strcpy_s(v->a, "Choose");
    if (!a.on || a.refused)
    {
        if (a.on && !server[0]) { shown(a.place, server, sizeof server); strcpy_s(user, a.user); } r = jupiter::add(v, "Server", "%s", server[0] ? server : "Its address, 192.168.1.20 or music.example.org"); r->id = A_SERVER; r = jupiter::add(v, "User name", "%s", user[0] ? user : "Not entered"); r->id = A_USER; r = jupiter::add(v, "Password", password[0] ? "Entered" : "Not entered"); r->id = A_PASSWORD; r = jupiter::add(v, "Sign in"); r->id = A_ENTER; if (!server[0] || !user[0] || !password[0]) r->flags = JUPITER_DIM;
        if (a.on) { r = jupiter::add(v, "Sign out"); r->id = A_LEAVE; } strcpy_s(v->tip, a.refused ? "The server no longer accepts the sign in. Enter the password again" : "Your own music server: Navidrome, or another one with the Subsonic interface"); return;
    }
    char t[64]; r = jupiter::add(v, "Search"); r->id = A_SEARCH; r = jupiter::add(v, "Shuffle everything", "Songs from the whole collection"); r->id = A_SHUFFLE; { Held h(ears.l); if (ears.id[0]) r = jupiter::opens(v, P_SONG, "The song that plays", "Favourite, rating, play lists"); }
    jupiter::opens(v, P_STARRED, "Favourites"); jupiter::opens(v, P_LISTS, "Play lists"); jupiter::opens(v, P_NEW, "Recently added"); jupiter::opens(v, P_RECENT, "Recently played"); jupiter::opens(v, P_OFTEN, "Most played"); jupiter::opens(v, P_TOP, "Top rated"); jupiter::opens(v, P_ARTISTS, "Artists"); jupiter::opens(v, P_ALBUMS, "Albums"); jupiter::opens(v, P_GENRES, "Genres");
    jupiter::caption(v, "Settings"); r = jupiter::add(v, "Show the songs in Music", "Beside the songs on your drives"); r->id = A_MUSIC; r->flags = JUPITER_SWITCH | (inMusic ? JUPITER_ON : 0); r = jupiter::add(v, "Quality", "%s", QUALITY[quality]); r->id = A_QUALITY; r = jupiter::add(v, "Report what is played", "Play counts, recently played, scrobbling"); r->id = A_PLAYS; r->flags = JUPITER_SWITCH | (plays ? JUPITER_ON : 0);
    state(t, sizeof t); r = jupiter::add(v, "Look for changes", "%s", t); r->id = A_LOOK; r = jupiter::add(v, "Sign out", "%s", a.user); r->id = A_LEAVE; r->flags = JUPITER_HOLD;
}
static bool signingIn(void*) { return jupiter::progress("Signing in"); } static bool searching(void*) { return jupiter::progress("Looking for the server"); }
static int signIn()
{
    Found* f = newFound(); if (!f) return JUPITER_STAY; Place at; ZeroMemory(&at, sizeof at); if (!jupiter::network()) { drop(f); jupiter::toast("The console is not connected to a network"); return JUPITER_STAY; } int c = look(server, at, *f, searching);
    if (c == UNKNOWN_CERTIFICATE) { char h[72], t[400]; Text(h, sizeof h).hex(f->hash, 8); sprintf_s(t, "The certificate of %s does not come from a known authority. That is normal for one you made yourself.\nIt begins with %s. Trust it from now on?", at.name, h); if (jupiter::ask(t, "Trust it")) { at.pinned = true; memcpy(at.pin, f->hash, 32); c = FINE; } else c = GAVE_UP; }
    if (c == FINE && !at.tls && !local(at.name)) { if (!jupiter::ask("This server is on the internet and has no encryption (https). Others on the way could listen in and use your account.\nSign in all the same?", "Sign in")) c = GAVE_UP; } if (c == FINE) c = enter(at, user, password, *f, signingIn);
    if (c == FINE) { navidrome = !strcmp(f->type, "navidrome"); SecureZeroMemory(password, sizeof password); keep(); jupiter::toast("Signed in"); } else if (c != GAVE_UP) jupiter::toast("%s", words(*f)); drop(f); return JUPITER_REFRESH;
}
static void signOut() { { Held h(door); ZeroMemory(&account, sizeof account); } turn++; gone("account.bin"); gone("songs.bin"); gone("plays.bin"); { Held h(ears.l); ears.n = 0; ears.id[0] = ears.loud[0] = 0; } for (int i = 0; i < 10; i++) { drop(pages[i].f); pages[i].f = NULL; pages[i].on = false; } SecureZeroMemory(password, sizeof password); }

// ---- what the buttons do
static int play(const List& l, int first, bool shuffle)                                  // the songs of a list, from item number first on (-1: the first one)
{
    int n = 0, at = 0; JupiterSong* s = (JupiterSong*)calloc(l.n + 1, sizeof(JupiterSong)); if (!s) return JUPITER_STAY; for (int i = 0; i < l.n; i++) { const Item& x = l.at[i]; if (x.kind != SONG) continue; if (i == first) at = n; JupiterSong& j = s[n++]; j.size = sizeof j; j.id = x.id; j.suffix = suffix(x.suffix); j.title = x.title; j.artist = x.artist; j.album = x.album; j.albumArtist = x.albumArtist[0] ? x.albumArtist : NULL; j.track = x.track; j.disc = x.disc; j.ms = x.seconds * 1000; }
    if (n) jupiter::play(s, n, at, shuffle); else jupiter::toast("There are no songs in it"); free(s); return JUPITER_STAY;
}
static bool gather(Found& f, const Item& i, List& to)                                    // all songs of an album, artist or play list
{
    char q[600]; { Text t(q, sizeof q); t.raw("&id=").form(i.id); } if (question(f, i.kind == ALBUM ? "getAlbum" : i.kind == ARTIST ? "getArtist" : "getPlaylist", q)) return false; if (i.kind != ARTIST) { for (int k = 0; k < f.list.n; k++) to.add(f.list.at[k]); return !to.full; }
    List albums = f.list; f.list.make(); bool ok = true; for (int k = 0; k < albums.n && ok && to.n < 2000; k++) { Text t(q, sizeof q); t.raw("&id=").form(albums.at[k].id); ok = !question(f, "getAlbum", q); for (int m = 0; ok && m < f.list.n; m++) to.add(f.list.at[m]); } albums.clear(); return ok && !to.full;
}
static int playItem(const Item& i, bool shuffle) { Found* f = newFound(); if (!f) return JUPITER_STAY; List l; l.make(); if (gather(*f, i, l)) play(l, -1, shuffle); else if (f->code != GAVE_UP) jupiter::toast("%s", words(*f)); l.clear(); drop(f); return JUPITER_STAY; }
static bool tell(const char* e, const char* q) { Found* f = newFound(); if (!f) return false; const bool ok = !question(*f, e, q); if (!ok && f->code != GAVE_UP) jupiter::toast("%s", words(*f)); drop(f); return ok; }
static bool star(int kind, const char* id, bool on)                                      // also in the lists that are kept
{
    char q[600]; Text t(q, sizeof q); t.raw(kind == ALBUM ? "&albumId=" : kind == ARTIST ? "&artistId=" : "&id=").form(id); if (!tell(on ? "star" : "unstar", q)) return false; for (int i = 0; i < 10; i++) if (pages[i].on) { Found& f = *pages[i].f; if (f.head.i.kind == kind && !strcmp(f.head.text[0], id)) f.head.i.star = on; for (int k = 0; k < f.list.n; k++) if (f.list.at[k].kind == kind && !strcmp(f.list.at[k].id, id)) f.list.at[k].star = on; } stale(P_STARRED); jupiter::toast(on ? "Now a favourite" : "No longer a favourite"); return true;
}
static int into(const char* arg, const char* list, const char* name)                      // a song, or a whole album, goes into a play list; list NULL: into a new one with this name
{
    Found* f = newFound(); if (!f) return JUPITER_STAY; char id[200], what[8], q[3000]; part(arg, 0, id, sizeof id); part(arg, 1, what, sizeof what); List l; l.make(); Draft* d = (Draft*)calloc(1, sizeof(Draft)); bool ok = d != NULL;
    if (ok && id[0]) { if (what[0]) { Item i; ZeroMemory(&i, sizeof i); i.kind = ALBUM; i.id = id; ok = gather(*f, i, l); } else { copy(d->text[0], id, 256); l.add(*d); } } char at[200] = ""; if (list) copy(at, list, sizeof at); int k = 0; bool begun = false;
    while (ok && (k < l.n || !begun)) { Text t(q, sizeof q); if (!at[0]) t.raw("&name=").form(name); else t.raw("&playlistId=").form(at); for (int m = 0; m < 40 && k < l.n; m++, k++) t.raw(at[0] ? "&songIdToAdd=" : "&songId=").form(l.at[k].id); ok = !t.full && !question(*f, at[0] ? "updatePlaylist" : "createPlaylist", q); begun = true; if (ok && !at[0]) { copy(at, f->head.text[0], sizeof at); if (!at[0] && k < l.n) ok = false; } }   // the answer has the new list's id
    if (ok) jupiter::toast(list ? "Added to %s" : id[0] ? "Added to the new play list %s" : "New play list: %s", name); else if (f->code != GAVE_UP) jupiter::toast("%s", words(*f)); l.clear(); free(d); drop(f); stale(P_LISTS); stale(P_ADD); stale(P_PLAYLIST); return ok ? id[0] ? JUPITER_BACK : JUPITER_REFRESH : JUPITER_STAY;
}
static char asked[200];                                                                  // what was searched for
static int root(const JupiterRow* r)
{
    switch (r->id)
    {
    case A_SERVER: jupiter::keyboard("Address of the server", server, server, sizeof server); return JUPITER_REFRESH; case A_USER: jupiter::keyboard("User name", user, user, sizeof user); return JUPITER_REFRESH; case A_PASSWORD: jupiter::keyboard("Password", "", password, sizeof password); return JUPITER_REFRESH; case A_ENTER: return signIn();
    case A_SEARCH: { char t[200]; if (!jupiter::keyboard("Search", asked, t, sizeof t) || !t[0]) return JUPITER_STAY; strcpy_s(asked, t); return JUPITER_OPEN; }
    case A_SHUFFLE: { Found* f = newFound(); if (!f) return JUPITER_STAY; if (question(*f, "getRandomSongs", "&size=500")) { if (f->code != GAVE_UP) jupiter::toast("%s", words(*f)); } else play(f->list, -1, true); drop(f); return JUPITER_STAY; }
    case A_MUSIC: jupiter::setNumber("music", !inMusic); settings(); return JUPITER_REFRESH; case A_QUALITY: jupiter::setNumber("quality", (quality + 1) % 4); settings(); return JUPITER_REFRESH; case A_PLAYS: jupiter::setNumber("plays", !plays); settings(); return JUPITER_REFRESH;
    case A_LOOK: lookNow = 1; for (int i = 0; i < 10; i++) stale(pages[i].id); return JUPITER_REFRESH; case A_LEAVE: signOut(); jupiter::toast("Signed out"); return JUPITER_REFRESH;
    } return JUPITER_STAY;
}
static int act(const JupiterView* v, const JupiterRow* r, WORD button, void*)
{
    if (!r) return JUPITER_STAY; if (!v->id) return button == JUPITER_A ? root(r) : JUPITER_STAY; Page* p = cached(v->id, v->arg); if (!p) return JUPITER_REFRESH; Found& f = *p->f; Draft& h = f.head; char q[900], id[200], name[128]; part(v->arg, 0, id, sizeof id); Text t(q, sizeof q); const int n = (int)r->data - 1; const Item* i = n >= 0 && n < f.list.n ? &f.list.at[n] : NULL;
    if (i && r->id != A_INTO)                                                             // a song, album, artist, play list or genre
    {
        if (i->kind == SONG) { if (button == JUPITER_Y) return JUPITER_OPEN; return play(f.list, n, button == JUPITER_X); } if (button == JUPITER_X && i->kind != GENRE) return playItem(*i, false); if (button == JUPITER_Y && (i->kind == ALBUM || i->kind == ARTIST)) return star(i->kind, i->id, !i->star) ? JUPITER_REFRESH : JUPITER_STAY; return JUPITER_STAY;
    }
    if (button != JUPITER_A) return JUPITER_STAY;
    switch (r->id)
    {
    case A_NEWLIST: if (!jupiter::keyboard("Name of the play list", "", name, sizeof name) || !name[0]) return JUPITER_STAY; return into(v->id == P_ADD ? v->arg : "", NULL, name); case A_INTO: if (!i) return JUPITER_STAY; copy(name, i->title, sizeof name); copy(id, i->id, sizeof id); return into(v->arg, id, name);
    case A_STARALBUM: return star(v->id == P_ARTIST ? ARTIST : ALBUM, id, !h.i.star) ? JUPITER_REFRESH : JUPITER_STAY; case A_STAR: return star(SONG, id, !h.i.star) ? JUPITER_REFRESH : JUPITER_STAY;
    case A_PLAY: { if (v->id == P_ARTIST) { Item x = h.i; x.kind = ARTIST; x.id = id; return playItem(x, true); } List l; l.make(); l.add(h); l.at[0].kind = SONG; play(l, 0, false); l.clear(); return JUPITER_STAY; }
    case A_RATE: { const int k = (h.i.rating + 1) % 6; t.raw("&id=").form(id).raw("&rating=").number(k); if (!tell("setRating", q)) return JUPITER_STAY; h.i.rating = (u8)k; for (int a = 0; a < 10; a++) if (pages[a].on) for (int b = 0; b < pages[a].f->list.n; b++) { Item& x = pages[a].f->list.at[b]; if (x.kind == SONG && !strcmp(x.id, id)) x.rating = (u8)k; } stale(P_TOP); return JUPITER_REFRESH; }
    case A_RENAME: if (!jupiter::keyboard("Name of the play list", h.text[1], name, sizeof name) || !name[0]) return JUPITER_STAY; t.raw("&playlistId=").form(id).raw("&name=").form(name); if (!tell("updatePlaylist", q)) return JUPITER_STAY; copy(h.text[1], name, 256); stale(P_LISTS); stale(P_ADD); return JUPITER_REFRESH;
    case A_DELETE: if (!jupiter::ask("Delete this play list from the server? The songs stay.", "Delete")) return JUPITER_STAY; t.raw("&id=").form(id); if (!tell("deletePlaylist", q)) return JUPITER_STAY; stale(P_LISTS); stale(P_ADD); jupiter::toast("Deleted"); return JUPITER_BACK;
    case A_OUT:                                                                          // the server knows a play list's songs only by their place: look first whether it is still there
    {
        char list[140], place[12]; part(v->arg, 1, list, sizeof list); part(v->arg, 2, place, sizeof place); Found* g = newFound(); if (!g) return JUPITER_STAY; t.raw("&id=").form(list); int at = atoi(place); const int c = question(*g, "getPlaylist", q); if (!c && (at >= g->list.n || strcmp(g->list.at[at].id, id))) { at = -1; for (int k = 0; k < g->list.n && at < 0; k++) if (!strcmp(g->list.at[k].id, id)) at = k; }
        if (c) { if (c != GAVE_UP) jupiter::toast("%s", words(*g)); drop(g); return JUPITER_STAY; } drop(g); stale(P_PLAYLIST); stale(P_LISTS); if (at < 0) { jupiter::toast("It is not in the play list any more"); return JUPITER_BACK; } Text u(q, sizeof q); u.raw("&playlistId=").form(list).raw("&songIndexToRemove=").number(at); if (!tell("updatePlaylist", q)) return JUPITER_STAY; jupiter::toast("Removed"); return JUPITER_BACK;
    }
    } return JUPITER_STAY;
}
static void arg(const JupiterView* v, const JupiterRow* r, char* to, void*)              // which album, artist, … a row opens
{
    Text t(to, 260); if (!v->id) { if (r->id == A_SEARCH) copy(to, asked, 200); else if (r->id == P_SONG) { Held h(ears.l); copy(to, ears.id, 200); } return; } Page* p = cached(v->id, v->arg); if (!p) return; const Found& f = *p->f; const Draft& h = f.head; char id[200]; part(v->arg, 0, id, sizeof id); const int n = (int)r->data - 1; const Item* i = n >= 0 && n < f.list.n ? &f.list.at[n] : NULL;
    if (i) { copy(to, i->kind == GENRE ? i->title : i->id, 200); if (i->kind == SONG && v->id == P_PLAYLIST) { t.n = (int)strlen(to); t.raw("\n").raw(id).raw("\n").number(n); } return; }
    switch (r->id) { case P_ALBUMS: t.number(atoi(id) + 400); break; case P_ARTISTS: copy(to, r->name, 16); break; case P_ALBUM: copy(to, h.text[7], 200); break; case P_ARTIST: copy(to, h.text[8], 200); break; case P_ADD: t.raw(id); if (v->id == P_ALBUM) t.raw("\nalbum"); break; }
}

// ---- what Jupiter's player asks for
struct Song { Stream* s; JupiterStream* told; };
static int songRead(void* u, void* to, int n) { return readStream(((Song*)u)->s, to, n); } static long long songSeek(void* u, long long to) { return seekStream(((Song*)u)->s, to); }
static void* songOpen(const char* id, JupiterStream* s, void*) { Song* g = (Song*)calloc(1, sizeof(Song)); if (!g) return NULL; g->s = openStream(id, HOW[quality]); g->told = s; if (!g->s) { free(g); return NULL; } s->user = g; s->read = songRead; s->seek = songSeek; s->size = -1; return g; }
static int songReady(void* u, void*) { Song* g = (Song*)u; long long size; const int k = readyStream(g->s, &size); if (k) g->told->size = size; return k; } static void songClose(void* u, void*) { closeStream(((Song*)u)->s); free(u); }
static void* songCover(const char* id, int side, DWORD* n, void*) { char q[600]; Text t(q, sizeof q); t.raw("&size=").number(side).raw("&id=").form(id); u32 k; u8* b = fetch("getCoverArt", q, 1 << 20, &k); *n = k; return b; } static void coverDone(void* p, void*) { free(p); }
static int songNumbers(const char* id, char* release, char* isrc, void*)                  // the song knows its ISRC, its album the release
{
    Found* f = newFound(); if (!f) return 0; char q[400]; { Text t(q, sizeof q); t.raw("&id=").form(id); } if (ask(*f, "getSong", q, NULL, 6000) == FINE) { copy(isrc, f->isrc, 16); Text t(q, sizeof q); t.raw("&id=").form(f->head.text[7]); if (f->head.text[7][0] && ask(*f, "getAlbum", q, NULL, 6000) == FINE) copy(release, f->release, 40); } drop(f); return release[0] || isrc[0];
}
static void songPlaying(const char* id, int on, int ms, int length, void*) { hear(id, on != 0, ms, length); }
static void event(int e, int, const char*, void*)
{
    if (e == JUPITER_EVENT_SETTING) settings(); else if (e == JUPITER_EVENT_SECOND) { static LONG was; if (collecting && was != counted) { was = counted; jupiter::refresh(); } static LONG no; const Account a = who(); if (a.refused && !no) { no = 1; jupiter::toast("Navidrome: sign in again under Media > Network share"); } if (!a.refused) no = 0; }
    else if (e == JUPITER_EVENT_LEAVING) { Held h(ears.l); if (ears.n) store("plays.bin", ears.queue, ears.n * sizeof *ears.queue); }   // what could not be reported yet
}
static bool start()
{
    InitializeCriticalSection(&host::threadDoor); begin(); beginStreams(); thumbDoor.make(); jupiter::toggle("music", "Show the songs in Music", true); jupiter::choice("quality", "Quality", QUALITY, 4, 0); jupiter::toggle("plays", "Report what is played", true); settings(); remember();
    DWORD n; u8* b = fetchFile("plays.bin", sizeof ears.queue, &n); if (b) { ears.n = n / sizeof *ears.queue; memcpy(ears.queue, b, ears.n * sizeof *ears.queue); for (int i = 0; i < ears.n; i++) ears.queue[i].id[127] = 0; free(b); gone("plays.bin"); }
    JupiterMusic m; ZeroMemory(&m, sizeof m); m.size = sizeof m; m.scheme = "navidrome"; m.open = songOpen; m.ready = songReady; m.close = songClose; m.cover = songCover; m.release = coverDone; m.playing = songPlaying; m.numbers = songNumbers; if (!jupiter::music(m)) return false;
    JupiterPage p; ZeroMemory(&p, sizeof p); p.size = sizeof p; p.place = JUPITER_NETWORK; p.name = "Navidrome"; p.detail = detailNetwork; p.fill = fill; p.act = act; p.open = arg; if (!jupiter::page(p)) return false; p.place = JUPITER_MUSIC; p.detail = detailMusic; if (!jupiter::page(p)) return false;
    jupiter::listen(event); jupiter::idle(hang); return host::thread(worker, NULL) && host::thread(painter, NULL) && host::thread(painter, NULL) && host::thread(painter, NULL) && host::thread(painter, NULL);
}
static void stop() { halt = 1; host::ended(); for (int i = 0; i < 10; i++) drop(pages[i].f); for (int k = 0; k < 48; k++) free(thumbs[k].bytes); ZeroMemory(pages, sizeof pages); ZeroMemory(thumbs, sizeof thumbs); }
