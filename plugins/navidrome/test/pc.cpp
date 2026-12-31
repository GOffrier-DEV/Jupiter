// The plugin's core on a PC (Linux): build and run with test.sh. "pc read <server> <user> <file with the password>" only reads from the server; "pc write …" also makes a play list, stars, rates and scrobbles: only for a server of your own that may change.
#include <sys/socket.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include "../stream.h"
typedef char fits[sizeof(pthread_mutex_t) <= sizeof(host::Lock) ? 1 : -1];
namespace host
{
int open(const char* name, int port)
{
    addrinfo h, *a = NULL; memset(&h, 0, sizeof h); h.ai_socktype = SOCK_STREAM; h.ai_family = AF_INET; char p[8]; sprintf(p, "%d", port); if (getaddrinfo(name, p, &h, &a)) return -1;
    int s = socket(a->ai_family, SOCK_STREAM, 0); fcntl(s, F_SETFL, O_NONBLOCK); if (connect(s, a->ai_addr, a->ai_addrlen)) { pollfd q = { s, POLLOUT, 0 }; int e = 1; socklen_t n = sizeof e; if (poll(&q, 1, 6000) != 1 || getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &n) || e) { ::close(s); s = -1; } } freeaddrinfo(a); return s;
}
void close(int s) { ::close(s); }
int read(int s, void* to, int n) { const int k = (int)recv(s, to, n, 0); return k > 0 ? k : k < 0 && errno == EAGAIN ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = (int)::send(s, from, n, MSG_NOSIGNAL); return k > 0 ? k : errno == EAGAIN ? 0 : -1; }
void wait(int s, int ms) { pollfd p = { s, POLLIN, 0 }; poll(&p, s == -1 ? 0 : 1, ms); }
u32 ticks() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
void random(void* to, int n) { FILE* f = fopen("/dev/urandom", "rb"); if (fread(to, 1, n, f) != (size_t)n) abort(); fclose(f); }
void sleep(int ms) { usleep(ms * 1000); }
void logf(const char* f, ...) { va_list a; va_start(a, f); printf("     log: "); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
void* big(size_t n) { return calloc(1, n); } void toss(void* p) { free(p); }
void Lock::make() { pthread_mutex_init((pthread_mutex_t*)room, NULL); } void Lock::enter() { pthread_mutex_lock((pthread_mutex_t*)room); } void Lock::leave() { pthread_mutex_unlock((pthread_mutex_t*)room); }
struct Job { void (*run)(void*); void* user; }; static void* go(void* p) { Job j = *(Job*)p; free(p); j.run(j.user); return NULL; }
bool thread(void (*run)(void*), void* user) { pthread_t t; Job* j = (Job*)malloc(sizeof(Job)); j->run = run; j->user = user; if (pthread_create(&t, NULL, go, j)) return false; pthread_detach(t); return true; }
}
using namespace nav;
static int bad; static void must(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); fflush(stdout); bad += !ok; }
static void texts()
{
    Place p[3]; char s[300]; struct { const char* in; int n; const char* first; } t[] = { { "192.168.1.20", 3, "192.168.1.20:4533" }, { "music.example.org", 3, "https://music.example.org" }, { "https://x.org/navi/", 1, "https://x.org/navi" }, { "nas:8080/music", 2, "nas:8080/music" }, { "http://nas", 2, "nas" }, { "http://a.b:4533/app/#/login", 1, "a.b:4533" }, { "", 0, "" }, { "a b", 3, "a:4533" }, { "x:99999", 0, "" }, { "ftp://x", 0, "" } };
    bool ok = true; for (unsigned i = 0; i < sizeof t / sizeof *t; i++) { const int n = places(t[i].in, p); s[0] = 0; if (n) shown(p[0], s, sizeof s); if (n != t[i].n || strcmp(s, t[i].first)) { ok = false; printf("     '%s' gave %d '%s'\n", t[i].in, n, s); } } must(ok, "addresses");
    const char* j = "{\"subsonic-response\":{\"status\":\"ok\",\"type\":\"navidrome\",\"album\":{\"id\":\"al\",\"song\":[{\"id\":\"1\",\"title\":\"A\\u00e9\\ud83c\\udfae\",\"artists\":[{\"id\":\"x\",\"name\":\"n\"}],\"track\":3,\"genres\":[{\"name\":\"g\"}],\"contributors\":[{\"role\":\"r\",\"artist\":{\"id\":\"c\",\"name\":\"d\"}}],\"starred\":\"2026\"},{\"id\":\"2\",\"replayGain\":{\"trackGain\":-2.5},\"artist\":\"B\"}],\"name\":\"N\",\"songCount\":2}}}"; const int n = (int)strlen(j); Found* f = newFound(); static Json x; ok = true;
    for (int c = 1; c <= n; c++) { f->reset(); x.start(answer, f); for (int i = 0; i < n; i += c) x.feed(j + i, i + c < n ? c : n - i); const Item* a = f->list.at; if (f->list.n != 2 || strcmp(a[0].title, "A\xC3\xA9\xF0\x9F\x8E\xAE") || strcmp(a[0].id, "1") || a[0].track != 3 || !a[0].star || a[1].star || strcmp(a[1].artist, "B") || strcmp(f->head.text[1], "N") || strcmp(f->head.text[0], "al") || f->head.i.count != 2) ok = false; } must(ok, "JSON, cut everywhere"); drop(f);
    Pack k; k.make(); Draft d; d.clear(); strcpy(d.text[0], "id"); strcpy(d.text[1], "T"); d.i.seconds = 7; d.i.track = 2; d.i.disc = 1; List l; l.make(); l.add(d); k.add(l.at[0]); k.add(l.at[0]); u32 at = 0; Pack::Song g; int m = 0; while (k.next(at, g)) { m++; ok = ok && g.ms == 7000 && g.track == 2 && g.disc == 1 && !strcmp(g.title, "T"); } must(ok && m == 2, "packed songs"); k.n -= 3; at = 0; while (k.next(at, g)) {} k.clear(); l.clear();
}
static u8* whole; static int wholeN;
static bool get(const char* id, const char* how, u32 seed)                                // the song read in jumps must be the song read in one go
{
    Stream* s = openStream(id, how); long long size = -1; u32 t = host::ticks(); int r; while (!(r = readyStream(s, &size)) && !since(t, 15000)) usleep(1000); printf("     first bytes after %u ms, size %lld, ready %d\n", host::ticks() - t, size, r); if (r < -1 || !r) { closeStream(s); return false; }
    int cap = 1 << 20; free(whole); whole = (u8*)malloc(cap); wholeN = 0; for (;;) { if (wholeN + 65536 > cap) whole = (u8*)realloc(whole, cap *= 2); const int k = readStream(s, whole + wholeN, 65536); if (k < 0) { closeStream(s); return false; } if (!k) break; wholeN += k; } readyStream(s, &size); printf("     %d bytes in %u ms\n", wholeN, host::ticks() - t); bool ok = size == wholeN; closeStream(s); if (!strstr(how, "raw")) return ok && wholeN > 10000;
    s = openStream(id, how); static u8 b[70000]; srand(seed); t = host::ticks(); for (int i = 0; i < 60 && ok; i++) { while (!readyStream(s, &size)) usleep(1000); const int to = i == 0 ? 0 : i == 1 ? wholeN - 65307 > 0 ? wholeN - 65307 : 0 : i == 2 ? wholeN - 128 : i == 3 ? 5000 : rand() % wholeN; if (seekStream(s, to) != to) { ok = false; break; } int at = to; const int until = to + 1 + rand() % 300000; while (at < until) { const int k = readStream(s, b, 1 + rand() % sizeof b); if (k < 0) { ok = false; printf("     read failed at %d\n", at); break; } if (!k) { ok = ok && at == wholeN; break; } if (memcmp(b, whole + at, k)) { ok = false; printf("     other bytes at %d\n", at); break; } at += k; } } printf("     60 jumps in %u ms\n", host::ticks() - t); closeStream(s); return ok;
}
static int number(Found& f, const char* e, const char* q = "") { ask(f, e, q); return f.code ? -1 : f.list.n; }
int main(int argc, char** argv)
{
    begin(); beginStreams(); texts(); if (argc < 5) return bad; const bool write = !strcmp(argv[1], "write"); char pass[200] = ""; FILE* pf = fopen(argv[4], "rb"); if (pf) { const size_t n = fread(pass, 1, sizeof pass - 1, pf); pass[n] = 0; fclose(pf); while (*pass && (u8)pass[strlen(pass) - 1] <= ' ') pass[strlen(pass) - 1] = 0; }
    Found& f = *newFound(); Place at; u32 t = host::ticks(); int c = look(argv[2], at, f, NULL); if (c == UNKNOWN_CERTIFICATE) { char h[65]; Text(h, 65).hex(f.hash, 32); printf("     certificate %s\n", h); at.pinned = true; memcpy(at.pin, f.hash, 32); c = FINE; } must(c == FINE, "found the server"); printf("     %u ms, %s\n", host::ticks() - t, f.type); if (c) { printf("     %s\n", words(f)); return 1; }
    if (write) must(enter(at, argv[3], "wrong", f, NULL) == 40, "wrong password"); c = enter(at, argv[3], pass, f, NULL); must(c == FINE, "signed in"); if (c) { printf("     %s\n", words(f)); return 1; }
    Pack p; p.make(); t = host::ticks(); must(collect(f, p, NULL) == FINE && p.songs, "all songs"); printf("     %d songs, %u bytes, %u ms\n", p.songs, p.n, host::ticks() - t); char st[56]; bool busy; must(stamp(f, st, sizeof st, &busy) == FINE, "state"); printf("     '%s' busy %d\n", st, busy);
    must(number(f, "getArtists") > 0, "artists"); char q[600], id[128]; copy(id, f.list.at[0].id, 128); { Text x(q, 600); x.raw("&id=").form(id); } must(number(f, "getArtist", q) > 0 && f.head.text[1][0], "an artist's albums"); copy(id, f.list.at[0].id, 128); { Text x(q, 600); x.raw("&id=").form(id); } must(number(f, "getAlbum", q) > 0 && f.head.text[1][0] && f.list.at[0].id[0], "an album"); char song[128], suffix[16]; copy(song, f.list.at[0].id, 128); copy(suffix, f.list.at[0].suffix, 16);
    must(number(f, "getAlbumList2", "&type=newest&size=50") > 0, "new albums"); must(number(f, "getGenres") >= 0, "genres"); must(number(f, "getRandomSongs", "&size=500") > 0, "random"); must(number(f, "getStarred2") >= 0, "favourites"); must(number(f, "getPlaylists") >= 0, "play lists"); must(number(f, "getSong", "&id=nothing") < 0 && f.code == 70, "a song that is not there");
    { Text x(q, 600); x.raw("&size=64&id=").form(song); u32 n; u8* b = fetch("getCoverArt", q, 1 << 20, &n); printf("     cover: %u bytes\n", n); free(b); } printf("     song: %s\n", suffix); must(get(song, "&format=raw", 1), "the song as it is"); must(get(song, "&format=mp3&maxBitRate=192", 1), "the song as MP3");
    { int kinds = 0; char seen[8][16]; u32 pos = 0; Pack::Song s; while (p.next(pos, s) && kinds < 8) { int k = 0; while (k < kinds && strcmp(seen[k], s.suffix)) k++; if (k < kinds) continue; copy(seen[kinds++], s.suffix, 16); char w[64]; sprintf(w, "a file of the kind %s", s.suffix); must(get(s.id, "&format=raw", kinds), w); } }
    { Stream* s = openStream("nothing", "&format=raw"); int r; t = host::ticks(); while (!(r = readyStream(s, NULL)) && !since(t, 5000)) usleep(1000); must(r == STREAM_NO_SONG, "a song that is not there"); closeStream(s); }
    if (write)
    {
        { Text x(q, 600); x.raw("&name=").form("T\xC3\xA9st & 1").raw("&songId=").form(song); } must(ask(f, "createPlaylist", q) == FINE, "new play list"); must(number(f, "getPlaylists") > 0, "play lists"); copy(id, "", 2); for (int i = 0; i < f.list.n; i++) if (!strcmp(f.list.at[i].title, "T\xC3\xA9st & 1")) copy(id, f.list.at[i].id, 128); { Text x(q, 600); x.raw("&playlistId=").form(id).raw("&songIdToAdd=").form(song); } must(id[0] && ask(f, "updatePlaylist", q) == FINE, "one more song"); { Text x(q, 600); x.raw("&id=").form(id); } must(number(f, "getPlaylist", q) == 2, "both are there"); { Text x(q, 600); x.raw("&playlistId=").form(id).raw("&songIndexToRemove=0"); } must(ask(f, "updatePlaylist", q) == FINE, "one less"); { Text x(q, 600); x.raw("&id=").form(id); } must(number(f, "getPlaylist", q) == 1, "one is left"); must(ask(f, "deletePlaylist", q) == FINE, "gone");
        { Text x(q, 600); x.raw("&id=").form(song); } must(ask(f, "star", q) == FINE && number(f, "getStarred2") > 0, "favourite"); must(ask(f, "unstar", q) == FINE, "no favourite"); { Text x(q, 600); x.raw("&rating=4&id=").form(song); } must(ask(f, "setRating", q) == FINE, "rating"); { Text x(q, 600); x.raw("&id=").form(song); } ask(f, "getSong", q); must(f.head.i.rating == 4, "rating read"); const int plays = f.head.i.plays;
        hear(song, true, 0, 4000); for (int i = 1; i < 4; i++) { usleep(1000000); hear(song, true, i * 1000, 4000); } must(report(f) && !ears.n, "play reported"); ask(f, "getSong", q); must(f.head.i.plays == plays + 1, "play counted");
    }
    p.clear(); drop(&f); free(whole); halt = 1; usleep(300000); printf(bad ? "%d BAD\n" : "all good\n", bad); return bad;
}
