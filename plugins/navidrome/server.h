// What the server knows: the account, its questions and answers (the Subsonic API, version 1.16.1, with the OpenSubsonic additions), the whole collection, and what was heard.
#pragma once
#include "net.h"
namespace nav
{
// ---- lists
enum { SONG, ALBUM, ARTIST, PLAYLIST, GENRE };
struct Item { const char *id, *title, *artist, *album, *albumArtist, *suffix, *cover, *albumId, *artistId; int seconds, count, year, plays, kbits; short track, disc; u8 kind, rating, star; };   // no text is ever NULL. count: how many songs. An album, artist or playlist has its name in title, a playlist its owner in artist
enum { TEXTS = 9 };
struct Draft { char text[TEXTS][256]; Item i; void clear() { for (int k = 0; k < TEXTS; k++) text[k][0] = 0; memset(&i, 0, sizeof i); } };
struct List                                                                              // the texts lie in blocks behind each other; the same text twice in a row is kept once
{
    struct Block { Block* next; int n, cap; }; Block* b; Item* at; int n, cap; bool full;
    void make() { memset(this, 0, sizeof *this); }
    void clear() { while (b) { Block* k = b->next; free(b); b = k; } free(at); make(); }
    const char* keep(const char* s) { const int k = (int)strlen(s) + 1; if (k == 1) return ""; if (!b || b->n + k > b->cap) { const int size = n < 32 ? 4096 : 32768; Block* x = (Block*)malloc(sizeof(Block) + size); if (!x) { full = true; return ""; } x->next = b; x->n = 0; x->cap = size; b = x; } char* to = (char*)(b + 1) + b->n; memcpy(to, s, k); b->n += k; return to; }
    void add(const Draft& d) { if (n == cap) { const int c = cap ? cap * 2 : 32; Item* x = (Item*)realloc(at, c * sizeof(Item)); if (!x) { full = true; return; } at = x; cap = c; } Item i = d.i; const char** t = &i.id; const char** was = n ? &at[n - 1].id : NULL; for (int k = 0; k < TEXTS; k++) t[k] = was && !strcmp(was[k], d.text[k]) ? was[k] : keep(d.text[k]); at[n++] = i; }
    void add(const Item& i) { Draft* d = (Draft*)malloc(sizeof(Draft)); if (!d) { full = true; return; } d->i = i; for (int k = 0; k < TEXTS; k++) copy(d->text[k], (&i.id)[k], 256); add(*d); free(d); }
};

// ---- the account. The password itself is never kept: the server takes an MD5 of it with some letters of ours behind it
struct Account { bool on, refused; Place place; char user[64], salt[20], token[36]; };     // refused: the server did not take it any more. It is not asked again until the user signs in anew: it locks everybody out after a few wrong tries
static host::Lock door; static Account account; static volatile long turn;                 // turn goes up with every sign in and out
static Account who() { Held h(door); return account; }
static void token(Account& a, const char* password) { u8 r[8], m[16]; host::random(r, sizeof r); Text s(a.salt, sizeof a.salt); s.hex(r, 8); br_md5_context c; br_md5_init(&c); br_md5_update(&c, password, strlen(password)); br_md5_update(&c, a.salt, s.n); br_md5_out(&c, m); Text(a.token, sizeof a.token).hex(m, 16); }
static void where(const Account& a, const char* endpoint, const char* more, Text& t) { t.raw(a.place.base).raw("/rest/").raw(endpoint).raw(".view?v=1.16.1&c=Jupiter&f=json"); if (a.token[0]) t.raw("&u=").form(a.user).raw("&t=").raw(a.token).raw("&s=").raw(a.salt); t.raw(more); }

// ---- one question
enum { FINE = 0, NO_ANSWER = -1, NOT_ONE = -2, UNKNOWN_CERTIFICATE = -3, GAVE_UP = -4, NO_MEMORY = -5 };   // or the number of the server's own error: 40 wrong name or password, 50 not allowed, 70 not found
struct Found
{
    int code; char message[160], type[24], version[24], scanned[40]; bool subsonic, scanning; int count; List list; Draft head, now; u8 hash[32]; char release[40], isrc[16];   // head: the album, artist, playlist or song that was asked for; list: what is in it
    void make() { list.make(); reset(); } void reset() { code = FINE; message[0] = type[0] = version[0] = scanned[0] = release[0] = isrc[0] = 0; subsonic = scanning = false; count = 0; head.clear(); now.clear(); list.clear(); }
};
static Found* newFound() { Found* f = (Found*)host::big(sizeof(Found)); if (f) f->make(); return f; }
static void drop(Found* f) { if (f) { f->list.clear(); host::toss(f); } }
static bool ends(const char* s, int n, const char* with) { const int k = (int)strlen(with); return n >= k && !memcmp(s + n - k, with, k) && (n == k || s[n - k - 1] == '.'); }
static int kindOf(const char* p, int n) { return ends(p, n, "song[]") || ends(p, n, "entry[]") ? SONG : ends(p, n, "album[]") ? ALBUM : ends(p, n, "artist[]") ? ARTIST : ends(p, n, "playlist[]") ? PLAYLIST : ends(p, n, "genre[]") ? GENRE : -1; }
static void set(Draft& d, int kind, const char* k, const char* v)
{
    static const struct { const char* key; int text; } texts[] = { { "id", 0 }, { "title", 1 }, { "name", 1 }, { "value", 1 }, { "artist", 2 }, { "owner", 2 }, { "album", 3 }, { "displayAlbumArtist", 4 }, { "suffix", 5 }, { "coverArt", 6 }, { "albumId", 7 }, { "artistId", 8 } }; if (!strcmp(v, "null")) return; Item& i = d.i; i.kind = (u8)kind;
    for (int x = 0; x < (int)(sizeof texts / sizeof *texts); x++) if (!strcmp(k, texts[x].key)) { if (x != 6 || kind == SONG) copy(d.text[texts[x].text], v, 256); return; }
    const int n = atoi(v); if (!strcmp(k, "duration")) i.seconds = n; else if (!strcmp(k, "songCount")) i.count = n; else if (!strcmp(k, "albumCount") && kind == ARTIST) i.count = n; else if (!strcmp(k, "year")) i.year = n; else if (!strcmp(k, "playCount")) i.plays = n; else if (!strcmp(k, "bitRate")) i.kbits = n; else if (!strcmp(k, "track")) i.track = (short)n; else if (!strcmp(k, "discNumber")) i.disc = (short)n; else if (!strcmp(k, "userRating")) i.rating = (u8)n; else if (!strcmp(k, "starred")) i.star = *v != 0;
}
static void answer(void* user, const char* path, const char* v)
{
    Found& f = *(Found*)user; const char root[] = "subsonic-response"; const int r = sizeof root - 1; if (strncmp(path, root, r)) return; f.subsonic = true; const char* p = path + r; if (*p != '.') return; p++; const int n = (int)strlen(p);
    if (!v) { const int k = kindOf(p, n); if (k >= 0) { if (f.now.text[0][0] || k == GENRE) f.list.add(f.now); f.now.clear(); } return; } const char* dot = strrchr(p, '.'); if (!dot) { if (!strcmp(p, "type")) copy(f.type, v, sizeof f.type); else if (!strcmp(p, "serverVersion")) copy(f.version, v, sizeof f.version); return; }
    const char* key = dot + 1; const int d = (int)(dot - p); const int k = kindOf(p, d); if (k >= 0) { set(f.now, k, key, v); return; }
    if (d == 4 && !memcmp(p, "song", 4) && !strcmp(key, "isrc[]")) { if (!f.isrc[0]) copy(f.isrc, v, sizeof f.isrc); return; } if (d == 5 && !memcmp(p, "album", 5) && !strcmp(key, "musicBrainzId")) { copy(f.release, v, sizeof f.release); return; }
    if (d == 5 && !memcmp(p, "error", 5)) { if (!strcmp(key, "code")) { f.code = atoi(v); if (!f.code) f.code = 1; } else if (!strcmp(key, "message")) copy(f.message, v, sizeof f.message); }
    else if (d == 10 && !memcmp(p, "scanStatus", 10)) { if (!strcmp(key, "scanning")) f.scanning = !strcmp(v, "true"); else if (!strcmp(key, "count")) f.count = atoi(v); else if (!strcmp(key, "lastScan")) copy(f.scanned, v, sizeof f.scanned); }
    else if (d == 5 && !memcmp(p, "album", 5)) set(f.head, ALBUM, key, v); else if (d == 6 && !memcmp(p, "artist", 6)) set(f.head, ARTIST, key, v); else if (d == 8 && !memcmp(p, "playlist", 8)) set(f.head, PLAYLIST, key, v); else if (d == 4 && !memcmp(p, "song", 4)) set(f.head, SONG, key, v);
}
static volatile long reach;                                                              // 1: the server answered last time, -1: it did not, 0: not asked yet
static void refuse(const Account& a) { Held h(door); if (!strcmp(a.token, account.token)) account.refused = true; }
static int askAs(const Account& a, Found& f, const char* endpoint, const char* more, Tick tick, u32 ms, char* moved = NULL)   // moved (512 letters): where the server sent us instead
{
    f.reset(); if (moved) moved[0] = 0; struct Work { Http h; Json j; }; Work* w = (Work*)host::big(sizeof(Work)); char* path = (char*)malloc(3600); if (!w || !path) { host::toss(w); free(path); return f.code = NO_MEMORY; } w->h.l.s = -1; Text t(path, 3600); where(a, endpoint, more, t); w->j.start(answer, &f); bool there = false;
    for (int i = 0; i < 2 && !there && !stopped(tick); i++) { there = w->h.start(a.place, path, -1, -1, tick, ms); if (!there && (w->h.l.s != -1 || !w->h.l.error || w->h.l.error >= 32)) break; }   // a TLS session the server has forgotten: once more, without it
    if (!there) { f.code = stopped(tick) ? GAVE_UP : w->h.l.error >= 32 && w->h.l.error <= 62 && w->h.l.x.cert >= 0 ? UNKNOWN_CERTIFICATE : NO_ANSWER; memcpy(f.hash, w->h.l.x.hash, 32); }
    else if (w->h.status >= 300 && w->h.status < 400 && moved) { copy(moved, w->h.location, 512); f.code = NOT_ONE; }
    else
    {
        u32 last = host::ticks(); char* b = (char*)malloc(8192); int k = -1; if (b) for (;;) { if (stopped(tick)) { f.code = GAVE_UP; break; } k = w->h.read(b, 8192); if (k < 0) break; if (k) { w->j.feed(b, k); last = host::ticks(); } else if (since(last, ms)) break; else host::wait(w->h.l.s, 30); } free(b);
        if (f.code == GAVE_UP) {} else if (!w->h.whole) f.code = NO_ANSWER; else if (!f.subsonic) f.code = NOT_ONE; else if (f.list.full) f.code = NO_MEMORY;
    }
    w->h.end(); host::toss(w); free(path); return f.code;
}
static int ask(Found& f, const char* endpoint, const char* more = "", Tick tick = NULL, u32 ms = 20000)
{
    const Account a = who(); if (!a.on || a.refused) { f.reset(); return f.code = 40; } askAs(a, f, endpoint, more, tick, ms); if (f.code == 40) refuse(a); if (f.code == NO_ANSWER || f.code == NOT_ONE) { reach = -1; host::logf("%s: no answer", endpoint); } else if (f.code != GAVE_UP && f.code != NO_MEMORY) reach = 1; return f.code;
}
static const char* words(const Found& f)                                                  // for the user
{
    switch (f.code) { case NO_ANSWER: return "The server does not answer"; case NOT_ONE: return "That is not a Navidrome or Subsonic server"; case UNKNOWN_CERTIFICATE: return "The server's certificate is not known"; case GAVE_UP: return "Stopped"; case NO_MEMORY: return "Not enough memory for this"; case 40: return "The server does not accept the user name or password"; case 41: return "This server cannot sign in without the plain password. Navidrome can"; case 50: return "This user is not allowed to do that"; case 70: return "The server does not have this any more"; }
    return f.message[0] ? f.message : "The server reports an error";
}
static u8* fetch(const char* endpoint, const char* more, u32 most, u32* size)              // a picture, or NULL. Give it back with free
{
    const Account a = who(); *size = 0; if (!a.on || a.refused) return NULL; Http* h = newHttp(); char* path = (char*)malloc(3600); u8* b = NULL; u32 n = 0, cap = 0; bool ok = false;
    if (h && path) { Text t(path, 3600); where(a, endpoint, more, t); if (h->start(a.place, path, -1, -1, NULL, 12000) && h->status == 200 && !h->json) { const u32 from = host::ticks(); for (;;) { if (halt || since(from, 15000)) break; if (n == cap) { cap = cap ? cap * 2 : h->length > 0 && h->length < most ? (u32)h->length + 1 : 32768; if (cap > most * 2) break; u8* x = (u8*)realloc(b, cap); if (!x) break; b = x; } const int k = h->read(b + n, cap - n); if (k < 0) { ok = h->whole && n; break; } if (k) n += k; else host::wait(h->l.s, 30); } } }
    drop(h); free(path); if (!ok) { free(b); return NULL; } *size = n; return b;
}

// ---- signing in
static int look(const char* typed, Place& at, Found& f, Tick tick)                       // finds the server without a name or password. FINE, UNKNOWN_CERTIFICATE (at is it, f.hash its certificate), or why not
{
    Place p[3]; const int n = places(typed, p); int best = n ? NO_ANSWER : NOT_ONE; char* moved = (char*)malloc(512); if (!moved) return NO_MEMORY; if (!n) { f.reset(); f.code = NOT_ONE; }
    for (int i = 0; i < n; i++)
    {
        Account a; memset(&a, 0, sizeof a); a.place = p[i];
        for (int hop = 0; hop < 4; hop++)
        {
            const int c = askAs(a, f, "ping", "", tick, 8000, moved); if (f.subsonic) { at = a.place; free(moved); return f.code = FINE; } if (c == UNKNOWN_CERTIFICATE) { at = a.place; free(moved); return c; } if (c == GAVE_UP) { free(moved); return c; } if (c == NOT_ONE) best = NOT_ONE; if (!moved[0]) break;
            char* rest = strstr(moved, "/rest/ping"); if (!rest) break; *rest = 0; if (moved[0] == '/' || !moved[0]) copy(a.place.base, moved, sizeof a.place.base); else { Place q[3]; if (!places(moved, q)) break; a.place = q[0]; }   // http to https, or a longer address
        }
    }
    free(moved); return f.code = best;
}
static int enter(const Place& at, const char* user, const char* password, Found& f, Tick tick)   // FINE: signed in from now on
{
    Account a; memset(&a, 0, sizeof a); a.on = true; a.place = at; copy(a.user, user, sizeof a.user); token(a, password); askAs(a, f, "ping", "", tick, 15000); if (f.code == FINE) { { Held h(door); account = a; } reach = 1; turn++; } return f.code;
}

// ---- the whole collection, packed: what Media > Music needs of every song, and no more. Also the file it is kept in
struct Head { u32 magic, order, songs, bytes; char stamp[56]; u8 of[16]; };                // stamp: the state of the server it shows. of: which server and user
enum { MAGIC = 0x4E415631, MOST_SONGS = 16000 };
struct Pack
{
    char* at; u32 n, cap; int songs; bool full;
    void make() { memset(this, 0, sizeof *this); } void clear() { free(at); make(); }
    bool room(u32 k) { if (n + k <= cap) return true; u32 c = cap ? cap + cap / 2 : 256 << 10; if (c < n + k) c = n + k; char* x = (char*)realloc(at, c); if (!x) { full = true; return false; } at = x; cap = c; return true; }
    bool add(const Item& i) { const char* t[6] = { i.id, i.suffix, i.title, i.artist, i.album, i.albumArtist }; u32 k = 8; for (int x = 0; x < 6; x++) k += (u32)strlen(t[x]) + 1; if (!room(k)) return false; const u32 a[2] = { (u32)i.seconds * 1000, (u32)(u16)i.track << 16 | (u16)i.disc }; memcpy(at + n, a, 8); n += 8; for (int x = 0; x < 6; x++) { const u32 s = (u32)strlen(t[x]) + 1; memcpy(at + n, t[x], s); n += s; } songs++; return true; }
    struct Song { const char *id, *suffix, *title, *artist, *album, *albumArtist; int ms, track, disc; };
    bool next(u32& p, Song& s) const { if (p + 8 > n) return false; u32 a[2]; memcpy(a, at + p, 8); p += 8; s.ms = (int)a[0]; s.track = (short)(a[1] >> 16); s.disc = (short)a[1]; const char** t = &s.id; for (int x = 0; x < 6; x++) { t[x] = at + p; while (p < n && at[p]) p++; if (p >= n) return false; p++; } return true; }   // nothing in a damaged file leads outside of it
};
static void ofWhom(const Account& a, u8* to) { br_md5_context c; br_md5_init(&c); br_md5_update(&c, a.place.name, strlen(a.place.name)); br_md5_update(&c, &a.place.port, sizeof(int)); br_md5_update(&c, a.place.base, strlen(a.place.base) + 1); br_md5_update(&c, a.user, strlen(a.user)); br_md5_out(&c, to); }
static volatile long counted;                                                            // how many songs have come so far, while collecting
static int stamp(Found& f, char* to, int size, bool* busy) { const int c = ask(f, "getScanStatus"); *busy = f.scanning; Text t(to, size); if (c == FINE) t.number(f.count).raw(" ").raw(f.scanned); return c; }
static int collect(Found& f, Pack& p, Tick tick)                                          // all songs, 500 at a time
{
    counted = 0; for (int at = 0; p.songs < MOST_SONGS;) { char q[96]; Text t(q, sizeof q); t.raw("&query=&artistCount=0&albumCount=0&songCount=500&songOffset=").number(at); const int c = ask(f, "search3", q, tick, 40000); if (c) return c; if (!f.list.n) break; for (int i = 0; i < f.list.n && p.songs < MOST_SONGS; i++) if (!p.add(f.list.at[i])) return f.code = NO_MEMORY; at += f.list.n; counted = p.songs; } return FINE;
}

// ---- what was heard, for the server's play counts, "recently played" and the services it reports to
static struct { host::Lock l; char id[128]; u32 tick, heard; int at; bool now, counted; struct { char id[128]; u64 time; } queue[32]; int n; char loud[128]; } ears;   // loud: to be reported as playing now
static void hear(const char* id, bool on, int ms, int length)                            // about once a second; returns at once
{
    Held h(ears.l); const u32 t = host::ticks(); if (!id) { ears.id[0] = 0; return; } if (strcmp(id, ears.id) || ears.counted && ms < 5000 && ears.at > ms + 10000) { copy(ears.id, id, sizeof ears.id); ears.heard = 0; ears.now = ears.counted = false; ears.tick = t; } const u32 d = t - ears.tick; ears.tick = t; ears.at = ms; if (!on) return; ears.heard += d < 3000 ? d : 3000;
    if (!ears.now && ears.heard >= 1000) { ears.now = true; copy(ears.loud, id, sizeof ears.loud); } u32 need = length > 0 && length / 2 < 240000 ? length / 2 : 240000; if (!ears.counted && ears.heard >= need && need) { ears.counted = true; if (ears.n == 32) { memmove(ears.queue, ears.queue + 1, sizeof ears.queue - sizeof *ears.queue); ears.n--; } copy(ears.queue[ears.n].id, id, 128); const u64 w = wall(); ears.queue[ears.n++].time = w ? w - ears.heard : 0; }   // the time it began
}
static bool report(Found& f)                                                             // sends what waits; true = something was sent
{
    char id[128], q[512]; bool did = false; { Held h(ears.l); copy(id, ears.loud, sizeof id); ears.loud[0] = 0; } if (id[0]) { Text t(q, sizeof q); t.raw("&submission=false&id=").form(id); ask(f, "scrobble", q); did = true; }
    for (;;) { u64 time; { Held h(ears.l); if (!ears.n) break; copy(id, ears.queue[0].id, sizeof id); time = ears.queue[0].time; } Text t(q, sizeof q); t.raw("&submission=true&id=").form(id); if (time) t.raw("&time=").number(time); const int c = ask(f, "scrobble", q); if (c < 0 || c == 40) break; did = true; Held h(ears.l); if (ears.n && !strcmp(ears.queue[0].id, id)) { ears.n--; memmove(ears.queue, ears.queue + 1, ears.n * sizeof *ears.queue); } }
    return did;
}
static void begin() { halt = 0; prepare(); door.make(); ears.l.make(); }
}
