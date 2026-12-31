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
void mark(const char* f, ...); u32 ticks();
int open(const char* name, int port, u32& ip)
{
    if (ip) { sockaddr_in to; memset(&to, 0, sizeof to); to.sin_family = AF_INET; to.sin_port = htons(port); to.sin_addr.s_addr = ip; int s = socket(AF_INET, SOCK_STREAM, 0); if (!connect(s, (sockaddr*)&to, sizeof to)) { fcntl(s, F_SETFL, O_NONBLOCK); return s; } ::close(s); ip = 0; }
    addrinfo h, *a = NULL; memset(&h, 0, sizeof h); h.ai_socktype = SOCK_STREAM; h.ai_family = AF_INET; char p[8]; sprintf(p, "%d", port); if (getaddrinfo(name, p, &h, &a)) return -1;
    int s = socket(a->ai_family, SOCK_STREAM, 0); if (connect(s, a->ai_addr, a->ai_addrlen)) { ::close(s); s = -1; } else { fcntl(s, F_SETFL, O_NONBLOCK); ip = ((sockaddr_in*)a->ai_addr)->sin_addr.s_addr; } freeaddrinfo(a); return s;
}
void close(int s) { ::close(s); }
int read(int s, void* to, int n) { const int k = (int)recv(s, to, n, 0); return k > 0 ? k : k < 0 && errno == EAGAIN ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = (int)::send(s, from, n, MSG_NOSIGNAL); return k > 0 ? k : errno == EAGAIN ? 0 : -1; }
void wait(int s, int ms) { pollfd p = { s, POLLIN, 0 }; poll(&p, s == -1 ? 0 : 1, ms); }
u32 ticks() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
bool online() { return true; } void hurry(bool) {}
void random(void* to, int n) { FILE* f = fopen("/dev/urandom", "rb"); if (fread(to, 1, n, f) != (size_t)n) abort(); fclose(f); }
static FILE* slot(int i, const char* how) { char p[300]; snprintf(p, sizeof p, "%s/account%d.bin", folder, i); return fopen(p, how); }
int load(int i, void* to, int n) { FILE* f = slot(i, "rb"); if (!f) return 0; const int k = (int)fread(to, 1, n, f); fclose(f); return k; }
bool save(int i, const void* from, int n) { FILE* f = slot(i, "wb"); if (!f) return false; fchmod(fileno(f), 0600); const bool ok = fwrite(from, 1, n, f) == (size_t)n; fclose(f); return ok; }
static const char* program = "\\Device\\Harddisk0\\Partition1\\Homebrew\\My Tool\\default.xex";
void title(u32& id, char* file, int size) { id = runs; snprintf(file, size, "%s", program); }
static const char *board = "Falcon", *tag = "Player One", *level = "Gold";
void console(char* b, int bn, u32& kernel, char* t, int tn, const char*& tier) { tier = level; snprintf(b, bn, "%s", board); kernel = 17559; snprintf(t, tn, "%s", tag); }
void logf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
void mark(const char* f, ...) { printf("%u ms: ", ticks()); va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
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
// Jupiter starts programs, as the console shows it: the file, the number and Jupiter's last words change one after the other
static void starts()
{
    static Now w; const char *jupiter = "\\Device\\J\\jupiter.xex", *was = host::program; const u32 id = runs; copy(mine, jupiter, sizeof mine);
    auto say = [](u32 kind, const char* name) { shared.turn++; memset(&shared.state, 0, sizeof shared.state); shared.state.kind = kind; copy(shared.state.name, name, sizeof shared.state.name); shared.turn++; shared.beat++; };
    auto is = [](u32 kind, u32 title, const char* name) { return w.s.kind == kind && w.s.title == title && !strcmp(w.s.name, name); };
    host::program = jupiter; runs = 0xFFFE07D1; say(PRESENCE_DASHBOARD, "Games"); look(w); must(w.ours && is(PRESENCE_DASHBOARD, 0, "Games"), "Jupiter's page");
    say(PRESENCE_GAME, "Skate 3"); look(w); must(w.ours && is(PRESENCE_GAME, 0, "Skate 3"), "a game is about to start"); host::program = "\\Device\\Flash\\lhelper.xex"; runs = 0; look(w); look(w); must(is(PRESENCE_GAME, 0, "Skate 3"), "the console's helper is not shown");
    host::program = "\\Device\\G\\Skate 3\\default.xex"; runs = 0xFFFE07D1; look(w); must(is(PRESENCE_GAME, 0, "Skate 3"), "the number comes later than the file"); runs = 0x454108E6; look(w); look(w); must(!w.ours && is(PRESENCE_GAME, 0x454108E6, "Skate 3"), "the game has its number right away");
    for (int i = 0; i < 5; i++) look(w); must(is(PRESENCE_GAME, 0x454108E6, "Skate 3"), "and keeps it"); host::program = "\\Device\\G\\Other\\default.xex"; runs = 0x4D5307E6; look(w); look(w); must(is(PRESENCE_GAME, 0x4D5307E6, ""), "another game does not get its name");
    host::program = jupiter; runs = 0xFFFE07D1; look(w); must(is(PRESENCE_DASHBOARD, 0, ""), "back in Jupiter before it speaks"); say(PRESENCE_GAME, "Halo 3"); host::program = "\\Device\\G\\Halo 3\\default.xex"; runs = 0x4D5307E6; look(w); look(w); must(is(PRESENCE_GAME, 0x4D5307E6, "Halo 3"), "a start between two looks");
    mine[0] = 0; host::program = was; runs = id; shared.beat = 0; memset(&shared.state, 0, sizeof shared.state);
}
int main(int n, char** v)
{
    shared.on = 1; shared.show = 7; if (n > 2) folder = v[2];
    if (n > 1 && !strcmp(v[1], "check"))
    {
        prepare(); gate.s = side.s = -1; readers(); lookup(0x4D5307E6); must(game.known && !strcmp(game.name, "Halo 3") && !strcmp(game.maker, "Bungie Studios"), "the catalogue"); must(strstr(game.tile, "http://download.xbox.com/") == game.tile, "the picture of the game");
        struct { const char *artist, *album, *title; bool there; } kSongs[] = { { "Daft Punk", "Discovery", "One More Time", true }, { "Andrew W.K.", "I Get Wet", "Ready To Die", true }, { "JID feat. EARTHGANG", "The Forever Story", "Can't Punk Me", true }, { "daft punk", "DISCOVERY (Remastered)", "x", true }, { "The Beatles", "Abbey Road", "x", true }, { "Beyonc\xC3\xA9", "Lemonade", "x", true }, { "Oasis", "(What's the Story) Morning Glory?", "x", true }, { "Simon and Garfunkel", "Bookends", "x", true }, { "Daft Punk", "", "One More Time", true }, { "Daft Punk", "An album that is not there", "x", false }, { "Nobody At All 123", "Discovery", "x", false }, { "", "Discovery", "x", false } };
        for (int i = 0; i < 12; i++) { static PresenceState s; memset(&s, 0, sizeof s); copy(s.name, kSongs[i].title, 260); copy(s.line, kSongs[i].artist, 260); copy(s.extra, kSongs[i].album, 260); const char* c = cover(s); printf("     %s\n", c); must((c[0] != 0) == kSongs[i].there && !strcmp(cover(s), c), kSongs[i].album[0] ? kSongs[i].album : "a song without an album"); }
        struct { const char *artist, *album, *title, *release, *isrc, *from; int soon; } kNumbers[] = { { "Nobody 123", "Not an album", "x", "76df3287-6cda-33eb-8e9a-044b5e15ffdd", "", "https://coverartarchive.org/release/76df3287-6cda-33eb-8e9a-044b5e15ffdd/front-500", 0 }, { "Nobody 123", "Discovery", "Um a mais", "", "GBDUW0000053", ".dzcdn.net/images/cover/", 0 },
            { "Daft Punk", "Not an album 2", "x", "", "GBDUW0000053", ".dzcdn.net/images/cover/", 0 }, { "Nobody 123", "Not an album 3", "x", "", "GBDUW0000053", "", 0 }, { "Nobody 123", "Not an album 4", "x", "00000000-0000-0000-0000-000000000000", "XXXXX0000000", "", 0 }, { "Nobody 123", "Not an album 5", "x", "not a number", "../../search", "", 0 }, { "Daft Punk", "Homework", "Da Funk", "", "", "", 1 }, { "Daft Punk", "Homework", "Da Funk", "", "", "https://", 0 } };
        static const char* const kSaid[] = { "a release number", "an ISRC, the album fits", "an ISRC, another album of the artist", "an ISRC, neither fits", "numbers nobody knows", "numbers that are none", "the numbers are still being looked for", "and then it is looked up" };
        for (int i = 0; i < 8; i++) { static PresenceState s; memset(&s, 0, sizeof s); copy(s.name, kNumbers[i].title, 260); copy(s.line, kNumbers[i].artist, 260); copy(s.extra, kNumbers[i].album, 260); copy(s.release, kNumbers[i].release, sizeof s.release); copy(s.isrc, kNumbers[i].isrc, sizeof s.isrc); s.soon = kNumbers[i].soon; waits = false; const char* c = cover(s); printf("     %s\n", c); must((kNumbers[i].from[0] ? strstr(c, kNumbers[i].from) != NULL : !c[0]) && waits == (kNumbers[i].soon != 0), kSaid[i]); }
        { const char* hosts[][2] = { { "api.deezer.com", "/track/isrc:GBDUW0000053" }, { "itunes.apple.com", "/search?media=music&limit=1&entity=song&term=daft" }, { "coverartarchive.org", "/release/76df3287-6cda-33eb-8e9a-044b5e15ffdd/front-500" }, { "discord.com", "/api/v10/gateway" }, { "media.discordapp.net", "/" } };
          for (int i = 0; i < 5; i++) { u8 id[32]; int same_ = 0, r[2]; u32 ms[2]; memset(pasts, 0, sizeof pasts); for (int k = 0; k < 2; k++) { for (int j = 0; j < 4; j++) shut(sides[j]); const u64 a = now(); r[k] = ask(hosts[i][0], true, hosts[i][1], NULL, NULL, NULL, nothing, NULL); ms[k] = (u32)(now() - a); Past* p = past(hosts[i][0]); if (k) same_ = p->keys.session_id_len && !memcmp(id, p->keys.session_id, 32); memcpy(id, p->keys.session_id, 32); must(p->trusted, "its certificate is known"); if (k) { const u64 b = now(); const int again = ask(hosts[i][0], true, hosts[i][1], NULL, NULL, NULL, nothing, NULL); printf("     third %d in %u ms\n", again, (u32)(now() - b)); must(again == r[0], "and once more"); } } printf("     %s: %d in %u ms, again %d in %u ms, %s\n", hosts[i][0], r[0], ms[0], r[1], ms[1], same_ ? "short handshake" : "full handshake"); must(r[0] > 0 && r[0] == r[1], hosts[i][0]); } }
        { static PresenceState z; memset(&z, 0, sizeof z); shared.show = 15; put(PRESENCE_MUSIC, 0, "One More Time", "Daft Punk", "Discovery", 0, 200000); shared.next = z; shared.next.kind = PRESENCE_MUSIC; copy(shared.next.name, "Computer Love", 260); copy(shared.next.line, "Kraftwerk", 260); copy(shared.next.extra, "Computer World", 260); waits = false; ahead(); const u64 a = now(); const char* c = cover(shared.next); must(c[0] && now() - a < 5, "the next song's cover is there before it starts"); z.kind = PRESENCE_MUSIC; copy(z.name, "Skipped", 260); copy(z.line, "Neu!", 260); copy(z.extra, "Neu! 75", 260); must(gone(z) && !cover(z)[0], "a song that was skipped is not looked for"); memset(&shared.next, 0, sizeof shared.next); memset(&shared.state, 0, sizeof shared.state); shared.show = 7; waits = false; }
        starts();
        { static Now w; memset(&w, 0, sizeof w); w.ours = true; w.s.kind = PRESENCE_GAME; copy(w.s.name, "Halo 3", 260); static char text[2048]; char said[260]; u64 a, b; { Text t(text, sizeof text); build(w, t, a, b, said, sizeof said); } must(waits, "a game that is about to start waits for its picture"); w.ours = false; w.s.title = 0x4D5307E6; { Text t(text, sizeof text); build(w, t, a, b, said, sizeof said); } must(!waits && strstr(text, "Bungie") != NULL, "name and details come at once"); }
        { static Now w; memset(&w, 0, sizeof w); w.ours = true; w.s.kind = PRESENCE_DASHBOARD; copy(w.s.name, "Games", 260); static char text[2048]; char said[260]; u64 a, b; { Text t(text, sizeof text); build(w, t, a, b, said, sizeof said); } must(strstr(text, "\"details\":\"Falcon, kernel 17559\",\"state\":\"Player One, Gold\"") && !strstr(text, "Games") && !strstr(text, "dashboard"), "the dashboard: console, kernel, gamertag, membership, no tab"); host::level = ""; { Text t(text, sizeof text); build(w, t, a, b, said, sizeof said); } must(strstr(text, "\"state\":\"Player One\"") != NULL, "a profile without LIVE");
          host::board = host::tag = ""; { Text t(text, sizeof text); build(w, t, a, b, said, sizeof said); } must(strstr(text, "\"details\":\"Kernel 17559\"") && !strstr(text, "\"state\""), "nobody signed in, an unknown console"); }
        lookup(0x12345678); must(!game.known && !game.tile[0], "a title it does not have");
        const u64 real = (u64)time(NULL) * 1000; const u64 c = wall(); must(c + 5000 > real && c < real + 5000, "the clock from the server"); strcpy(account.access, "false"); const int r = session(); must(r == 4004 && ws.beatEvery > 1000, "the gateway greets and refuses a false token");
        { closing = host::ticks() | 1; const u64 a = now(); must(ask("api.deezer.com", true, "/infos", NULL, NULL, NULL, nothing, NULL) == -1 && now() - a < 1000 && halted(), "the console goes off: a search is dropped"); closing = 0; }
        const int h = discord("/api/v10/users/@me", kForm, "false", NULL); must(h == 401, "discord.com"); must(!open(side, "expired.badssl.com", true) || !send(side, "x", 1), "a server without one of our roots"); printf(bad ? "%d BAD\n" : "all good\n", bad); return bad;
    }
    if (n > 1 && !strcmp(v[1], "pictures"))                                             // does Discord take them (it does not look whether they are there)
    {
        prepare(); gate.s = side.s = -1; loadAccount(); if (!account.access[0]) { printf("not linked\n"); return 1; } lookup(0x4D5307E6); const char* all[] = { game.tile, "http://image.xboxlive.com/global/t.545407f2/icon/0/8000", PRESENCE_ORB, "https://coverartarchive.org/release/76df3287-6cda-33eb-8e9a-044b5e15ffdd/front-500" };
        for (int i = 0; i < 4; i++) must(picture(all[i])[0] != 0, all[i]); must(loads(all[3]), "Discord follows the archive to the picture");
        const char* songs[][2] = { { "Kraftwerk", "Computer World" }, { "Tom Waits", "Rain Dogs" }, { "Can", "Tago Mago" }, { "Neu!", "Neu! 75" } };
        for (int i = 0; i < 4; i++) { static PresenceState s; memset(&s, 0, sizeof s); copy(s.name, "x", 260); copy(s.line, songs[i][0], 260); copy(s.extra, songs[i][1], 260); u64 a = now(); const char* c = cover(s); u64 b = now(); char path[600]; Text p(path, sizeof path); p.raw("/").raw(picture(c)); u64 d = now(); int r1 = ask("media.discordapp.net", true, path, NULL, NULL, NULL, nothing, NULL); u64 e = now(); int r2 = ask("media.discordapp.net", true, path, NULL, NULL, NULL, nothing, NULL); u64 f = now(); printf("%s: cover %d ms, name %d ms, first load %d in %d ms, second %d in %d ms\n", songs[i][1], int(b - a), int(d - b), r1, int(e - d), r2, int(f - e)); }
        return bad;
    }
    if (n > 1 && !strcmp(v[1], "boot"))                                                 // a start of the console, with what the last one has kept: run it twice
    {
        shared.show = 15; shared.on = 1; put(PRESENCE_DASHBOARD, 0, "Games", "", "", 0, 0); pthread_t b; pthread_create(&b, NULL, thread, NULL); for (int i = 0; i < 80 && shared.status != PRESENCE_ONLINE; i++) { shared.beat++; usleep(100000); }
        must(shared.status == PRESENCE_ONLINE, "online"); usleep(6500000); must(kept.magic != 0 && kept.one[0].trusted && kept.orb[0], "kept for the next start"); shared.on = 0; usleep(800000); stop = 1; pthread_join(b, NULL); return bad;
    }
    pthread_t t; pthread_create(&t, NULL, thread, NULL); usleep(500000); shared.show = 15; if (shared.status == PRESENCE_UNLINKED) shared.order = PRESENCE_LINK; bool code = false; int s = 0; const int each = 9;
    for (;; usleep(1000000))
    {
        shared.beat++; if (shared.status == PRESENCE_CODE && !code) { code = true; printf("CODE %s at %s\n", shared.code, shared.link); fflush(stdout); } if (shared.status == PRESENCE_UNLINKED && code) return 1; if (shared.status != PRESENCE_ONLINE) continue;
        if (s == 0) put(PRESENCE_DASHBOARD, 0, "Homebrew", "", "", 0, 0); if (s == each) put(PRESENCE_MUSIC, 0, "Discovery", "Daft Punk", "Discovery", 30000, 200000); if (s == each * 2) put(PRESENCE_FILM, 0, "A film.mkv", "1920 x 800, H.264", "", 600000, 7200000); if (s == each * 3) put(PRESENCE_GAME, 0, "Halo 3", "", "", 0, 0); if (s == each * 3 + 3) put(PRESENCE_GAME, 0x4D5307E6, "Halo 3", "", "", 0, 0);
        if (s++ > each * 4) { const u32 a = host::ticks(); closing = a | 1; while (shared.status != PRESENCE_OFF && host::ticks() - a < 5000) usleep(5000); must(shared.status == PRESENCE_OFF && ws.closed == 0, "the console goes off: goodbye"); printf("after %u ms\n", host::ticks() - a); usleep(2000000); stop = 1; pthread_join(t, NULL); return 0; }
    }
}
