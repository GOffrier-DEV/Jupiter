// The core on a PC (Linux), against the real servers: build and run with test.sh. "pc check" needs no account: the gateway's greeting, its answer to a false token, the catalogue,
// and the JSON and WebSocket readers with every possible cut. "pc link" does everything with a real account: it prints the code, then shows a dashboard, a song, a film and a game in turn.
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <pthread.h>
#include "core.h"
static u32 runs = 0xFFFE07D1; static const char* folder = ".";
namespace host
{
int open(const char* name, int port)
{
    addrinfo h, *a = NULL; memset(&h, 0, sizeof h); h.ai_socktype = SOCK_STREAM; h.ai_family = AF_INET; char p[8]; sprintf(p, "%d", port); if (getaddrinfo(name, p, &h, &a)) return -1;
    int s = socket(a->ai_family, SOCK_STREAM, 0); if (connect(s, a->ai_addr, a->ai_addrlen)) { ::close(s); s = -1; } else fcntl(s, F_SETFL, O_NONBLOCK); freeaddrinfo(a); return s;
}
void close(int s) { ::close(s); }
int read(int s, void* to, int n) { const int k = (int)recv(s, to, n, 0); return k > 0 ? k : k < 0 && errno == EAGAIN ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = (int)::send(s, from, n, MSG_NOSIGNAL); return k > 0 ? k : errno == EAGAIN ? 0 : -1; }
void wait(int s, int ms) { pollfd p = { s, POLLIN, 0 }; poll(&p, s == -1 ? 0 : 1, ms); }
u32 ticks() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
void random(void* to, int n) { FILE* f = fopen("/dev/urandom", "rb"); if (fread(to, 1, n, f) != (size_t)n) abort(); fclose(f); }
static FILE* slot(int i, const char* how) { char p[300]; snprintf(p, sizeof p, "%s/account%d.bin", folder, i); return fopen(p, how); }
int load(int i, void* to, int n) { FILE* f = slot(i, "rb"); if (!f) return 0; const int k = (int)fread(to, 1, n, f); fclose(f); return k; }
bool save(int i, const void* from, int n) { FILE* f = slot(i, "wb"); if (!f) return false; fchmod(fileno(f), 0600); const bool ok = fwrite(from, 1, n, f) == (size_t)n; fclose(f); return ok; }
void title(u32& id, char* file, int size) { id = runs; snprintf(file, size, "\\Device\\Harddisk0\\Partition1\\Homebrew\\My Tool\\default.xex"); }
void logf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
}
using namespace core;
static char got[4000]; static void note(void*, const char* p, const char* v) { strcat(got, p); strcat(got, "="); strcat(got, v); strcat(got, ";"); }
static int bad; static void must(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok; }
static void readers()
{
    const char* t = "{\"t\":\"READY\",\"s\":1,\"d\":{\"v\":10,\"user\":{\"username\":\"a\\\"b\\u00e9\\ud83c\\udfae\",\"n\":null},\"l\":[1,{\"x\":\"y\"},[true]],\"e\":[],\"z\":-2.5},\"op\":0}"; const int n = (int)strlen(t); static Json j;
    const char* want = "t=READY;s=1;d.v=10;d.user.username=a\"b\xC3\xA9\xF0\x9F\x8E\xAE;d.user.n=null;d.l[]=1;d.l[].x=y;d.l[][]=true;d.z=-2.5;op=0;"; bool ok = true;
    for (int c = 1; c < n; c++) { got[0] = 0; j.start(note, NULL); for (int i = 0; i < n; i += c) j.feed(t + i, i + c < n ? c : n - i); if (strcmp(got, want)) { if (ok) printf("%s\n", got); ok = false; } } must(ok, "JSON, cut everywhere");
    static char big[70100]; int k = 0; big[k++] = (char)0x81; big[k++] = 127; const char* a = "{\"op\":0,\"s\":7,\"t\":\"READY\",\"d\":{\"p\":\""; const int len = 70000; for (int i = 7; i >= 0; i--) big[k++] = (char)((u64)len >> (i * 8)); memcpy(big + k, a, strlen(a)); memset(big + k + strlen(a), 'x', len - strlen(a) - 3); memcpy(big + k + len - 3, "\"}}", 3); k += len; big[k++] = (char)0x81; big[k++] = 9; memcpy(big + k, "{\"op\":11}", 9); k += 9;
    ok = true; for (int c = 1; c < 5000; c = c * 3 + 1) { memset(&ws, 0, sizeof ws); for (int i = 0; i < k; i += c) feed(big + i, i + c < k ? c : k - i); if (ws.seq != 7 || !ws.ready || !ws.acked) ok = false; } must(ok, "WebSocket, a long message and a short one, cut everywhere");
    char s[64]; Text x(s, sizeof s); x.json("a\"\\\n\xE9\xC3\xA9"); must(!strcmp(s, "\"a\\\"\\\\ \xC3\xA9\xC3\xA9\""), "texts for JSON"); date("Wed, 30 Dec 2026 21:01:41 GMT"); const u64 c = wall() / 1000; must(c >= 1798664501 && c < 1798664503, "the date");
}
static void put(unsigned kind, unsigned title, const char* a, const char* b, const char* c, unsigned at, unsigned length) { shared.turn++; PresenceState& s = shared.state; memset(&s, 0, sizeof s); s.kind = kind; s.title = title; copy(s.name, a, 260); copy(s.line, b, 260); copy(s.extra, c, 260); s.at = at; s.length = length; shared.turn++; }
static void* thread(void*) { run(); return NULL; }
int main(int n, char** v)
{
    shared.on = 1; shared.show = 7; if (n > 2) folder = v[2];
    if (n > 1 && !strcmp(v[1], "check"))
    {
        prepare(); gate.s = side.s = -1; readers(); lookup(0x4D5307E6); must(game.known && !strcmp(game.name, "Halo 3") && !strcmp(game.maker, "Bungie Studios"), "the catalogue"); must(strstr(game.tile, "http://download.xbox.com/") == game.tile, "the picture of the game");
        struct { const char *artist, *album, *title; bool there; } kSongs[] = { { "Daft Punk", "Discovery", "One More Time", true }, { "daft punk", "DISCOVERY (Remastered)", "x", true }, { "The Beatles", "Abbey Road", "x", true }, { "Beyonc\xC3\xA9", "Lemonade", "x", true }, { "Oasis", "(What's the Story) Morning Glory?", "x", true }, { "Simon and Garfunkel", "Bookends", "x", true }, { "Daft Punk", "", "One More Time", true }, { "Daft Punk", "An album that is not there", "x", false }, { "Nobody At All 123", "Discovery", "x", false }, { "", "Discovery", "x", false } };
        for (int i = 0; i < 10; i++) { static PresenceState s; memset(&s, 0, sizeof s); copy(s.name, kSongs[i].title, 260); copy(s.line, kSongs[i].artist, 260); copy(s.extra, kSongs[i].album, 260); const char* c = cover(s); printf("     %s\n", c); must((c[0] != 0) == kSongs[i].there && !strcmp(cover(s), c), kSongs[i].album[0] ? kSongs[i].album : "a song without an album"); }
        lookup(0x12345678); must(!game.known && !game.tile[0], "a title it does not have");
        const u64 real = (u64)time(NULL) * 1000; const u64 c = wall(); must(c + 5000 > real && c < real + 5000, "the clock from the server"); strcpy(account.access, "false"); const int r = session(); must(r == 4004 && ws.beatEvery > 1000, "the gateway greets and refuses a false token");
        const int h = discord("/api/v10/users/@me", kForm, "false", NULL); must(h == 401, "discord.com"); must(!open(side, "expired.badssl.com", true) || !send(side, "x", 1), "a server without one of our roots"); printf(bad ? "%d BAD\n" : "all good\n", bad); return bad;
    }
    if (n > 1 && !strcmp(v[1], "pictures"))                                             // does Discord take them (it does not look whether they are there)
    {
        prepare(); gate.s = side.s = -1; loadAccount(); if (!account.access[0]) { printf("not linked\n"); return 1; } lookup(0x4D5307E6); const char* all[] = { game.tile, "http://image.xboxlive.com/global/t.545407f2/icon/0/8000", PRESENCE_ORB };
        for (int i = 0; i < 3; i++) must(picture(all[i])[0] != 0, all[i]); return bad;
    }
    pthread_t t; pthread_create(&t, NULL, thread, NULL); usleep(500000); if (shared.status == PRESENCE_UNLINKED) shared.order = PRESENCE_LINK; bool code = false; int s = 0; const int each = 25;
    for (;; usleep(1000000))
    {
        shared.beat++; if (shared.status == PRESENCE_CODE && !code) { code = true; printf("CODE %s at %s\n", shared.code, shared.link); fflush(stdout); } if (shared.status == PRESENCE_UNLINKED && code) return 1; if (shared.status != PRESENCE_ONLINE) continue;
        if (s == 0) put(PRESENCE_DASHBOARD, 0, "Homebrew", "", "", 0, 0); if (s == each) put(PRESENCE_MUSIC, 0, "Test Song", "Test Artist", "Test Album", 30000, 200000); if (s == each * 2) put(PRESENCE_FILM, 0, "A film.mkv", "1920 x 800, H.264", "", 600000, 7200000); if (s == each * 3) put(PRESENCE_GAME, 0x4D5307E6, "halo", "", "", 0, 0);
        if (s++ > each * 4) { shared.on = 0; usleep(2000000); stop = 1; pthread_join(t, NULL); return 0; }
    }
}
