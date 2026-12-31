// The part of presence.xex that knows nothing of the console: TLS (BearSSL), HTTP, WebSocket, JSON, the sign-in with a code, Discord's gateway and the LIVE catalogue.
// The console's side (plugin.cpp) and the test on a PC (pc.cpp) give it the functions in "namespace host". One thread runs all of it.
//
// Sent to Discord: the sign-in, and what is being played; on the dashboard the kind of console, its kernel version, the gamertag and its membership (Gold or Silver). Sent to the LIVE catalogue and its pictures: the title ID of the game.
// Sent to look for a cover, only with PRESENCE_SHOW_COVERS: the song's numbers (ISRC to Deezer, MusicBrainz release to the Cover Art Archive), or its artist, album and title to the music searches of Apple and Deezer. Nothing else, to nobody else.
#pragma once
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "bearssl.h"
#include "presence.h"
#include "roots.inl"
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
#define PRESENCE_APP "1587938310116872316"
#define PRESENCE_AGENT "Jupiter (https://github.com/GOffrier-DEV/jupiter, 1.5)"
#define PRESENCE_PICTURES "https://raw.githubusercontent.com/GOffrier-DEV/jupiter/main/assets/discord/"
#define PRESENCE_ORB PRESENCE_PICTURES "orb.png"                                               // whenever nothing is loaded

namespace host
{
int open(const char* name, int port, u32& ip);                                           // -1: no connection. Sockets do not block. ip: where it was last time, tried first, 0 = not known; comes back as it is now
void close(int s); int read(int s, void* to, int n); int write(int s, const void* from, int n);   // 0: not now, -1: over
void wait(int s, int ms);                                                                // until there is something to read, or ms are over; s = -1: only the time
bool online();                                                                           // the network may be used: not while the console itself is still starting, and not with the cable out
void hurry(bool on);                                                                     // on: Jupiter is in front, so this need not wait behind everything else
u32 ticks(); void random(void* to, int n);
int load(int slot, void* to, int size); bool save(int slot, const void* from, int size); // two places for the account, encrypted for this console
void title(u32& id, char* file, int size);                                               // what is running
void console(char* board, int boardSize, u32& kernel, char* tag, int tagSize, const char*& tier);   // the kind of console ("Falcon"), its system version, who is signed in, "Gold" or "Silver"; "" and 0 = not known
void logf(const char* format, ...);                                                      // never a token or a code
void mark(const char* format, ...);                                                      // the same with the time, and it is kept for later
}

namespace core
{
static PresenceShared shared; static volatile long stop; static volatile bool fresh;      // fresh: the network has just come (back), no reason to wait any longer
static u64 now() { static u32 last; static u64 high; const u32 t = host::ticks(); if (t < last) high += (u64)1 << 32; last = t; return high + t; }   // ms
static u64 clockOffset; static u64 wall() { return clockOffset ? now() + clockOffset : 0; }   // ms since 1970, told by the servers: the console's own clock is often wrong. 0 = not known yet
static void copy(char* to, const char* from, int size) { int n = 0; while (n < size - 1 && from[n]) { to[n] = from[n]; n++; } while (n && from[n] && ((u8)from[n] & 0xC0) == 0x80) n--; to[n] = 0; }   // never half a letter
static void status(long s, const char* problem) { if (shared.status == s && !strcmp(shared.problem, problem)) return; copy(shared.problem, problem, sizeof shared.problem); shared.status = s; shared.change++; host::logf("status %d %s\n", (int)s, problem); }
static bool quick = true;                                                                // look at the network every 2 ms: until the first activity is out, and in Jupiter; not in games
static int nap() { return quick ? 2 : 10; }
static volatile u32 closing;                                                             // when the console began to turn itself off; 0 = it does not
static bool halted() { return stop || closing || !shared.on || shared.order; }           // whatever waits looks here

// ---- text
struct Text
{
    char* at; int n, cap; bool full;
    Text(char* to, int size) : at(to), n(0), cap(size), full(false) { to[0] = 0; }
    Text& raw(const char* s, int k = -1) { if (k < 0) k = (int)strlen(s); if (n + k >= cap) { full = true; return *this; } memcpy(at + n, s, k); n += k; at[n] = 0; return *this; }
    Text& number(u64 v) { char t[24]; int i = 24; do t[--i] = (char)('0' + v % 10); while (v /= 10); return raw(t + i, 24 - i); }
    Text& json(const char* s, int most = 120)                                            // in quotes. Bytes that are not UTF-8 count as Latin-1
    {
        raw("\""); int letters = 0;
        for (const u8* p = (const u8*)s; *p && letters < most; letters++)
        {
            const int k = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 && *p > 0xC1 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 && *p < 0xF5 ? 4 : 0; int i = 1; while (i < k && (p[i] & 0xC0) == 0x80) i++;
            if (!k || i < k) { const char two[2] = { (char)(0xC0 | *p >> 6), (char)(0x80 | (*p & 63)) }; raw(two, 2); p++; }
            else { if (*p == '"' || *p == '\\') raw("\\"); if (*p < 32) raw(" "); else raw((const char*)p, k); p += k; }
        }
        if (letters == 1) raw("\xE2\x80\x8B"); return raw("\"");                          // Discord wants two letters at least
    }
    Text& form(const char* s) { for (; *s; s++) { if ((u8)((*s | 32) - 'a') < 26 || (u8)(*s - '0') < 10 || *s == '-' || *s == '.' || *s == '_') raw(s, 1); else { const char h[3] = { '%', "0123456789ABCDEF"[(u8)*s >> 4], "0123456789ABCDEF"[*s & 15] }; raw(h, 3); } } return *this; }
};

// ---- JSON as it comes in, of any length: every value is handed on with its path ("d.user.username"; the parts of a list have the list's path and "[]")
struct Json
{
    typedef void (*On)(void* user, const char* path, const char* value); On on; void* user;
    char path[128], value[2048]; int mark[24], depth, pathN, n, uni; u8 list[24]; u32 code, high; bool in, esc, key, bare;
    void start(On f, void* u) { on = f; user = u; depth = pathN = n = uni = 0; code = high = 0; in = esc = key = bare = false; path[0] = 0; mark[0] = 0; list[0] = 0; }
    void add(char c) { if (n < (int)sizeof value - 1) value[n++] = c; }
    void letter(u32 c) { if (c < 0x80) add((char)c); else { if (c < 0x800) add((char)(0xC0 | c >> 6)); else { if (c < 0x10000) add((char)(0xE0 | c >> 12)); else { add((char)(0xF0 | c >> 18)); add((char)(0x80 | (c >> 12 & 63))); } add((char)(0x80 | (c >> 6 & 63))); } add((char)(0x80 | (c & 63))); } }
    void cut() { pathN = mark[depth < 24 ? depth : 23]; path[pathN] = 0; }
    void name(const char* s) { cut(); if (pathN && pathN < (int)sizeof path - 1) path[pathN++] = '.'; while (*s && pathN < (int)sizeof path - 1) path[pathN++] = *s++; path[pathN] = 0; }
    void done() { value[n] = 0; on(user, path, value); n = 0; }
    void feed(const char* p, int k)
    {
        for (; k--; p++)
        {
            const char c = *p;
            if (in)
            {
                if (uni) { code = code << 4 | (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); if (!--uni) { if (code >= 0xD800 && code < 0xDC00) high = code; else { letter(high && code >= 0xDC00 && code < 0xE000 ? 0x10000 + ((high - 0xD800) << 10) + (code - 0xDC00) : code); high = 0; } } }
                else if (esc) { esc = false; if (c == 'u') { uni = 4; code = 0; } else add(c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c); }
                else if (c == '\\') esc = true; else if (c == '"') { in = false; if (key) { value[n] = 0; name(value); n = 0; } else done(); } else add(c);
                continue;
            }
            if (bare && (c == ',' || c == '}' || c == ']' || (u8)c <= ' ')) { bare = false; done(); }
            switch (c)
            {
            case '"': in = true; n = 0; break;
            case '{': case '[': if (c == '[' ) name2(); depth++; if (depth < 24) { mark[depth] = pathN; list[depth] = c == '['; } key = c == '{'; break;
            case '}': case ']': if (depth) depth--; key = false; cut(); break;
            case ':': key = false; break;
            case ',': key = depth < 24 && !list[depth]; break;
            default: if ((u8)c > ' ') { if (!bare) { bare = true; n = 0; } add(c); }
            }
        }
    }
    void name2() { if (pathN < (int)sizeof path - 3) { path[pathN++] = '['; path[pathN++] = ']'; path[pathN] = 0; } }
};

// ---- a connection, with or without TLS
// The slow part of a connection is to check the server's certificates (about 2 s on the console). So what was checked once is kept: the same certificate of the same server is not checked again
struct Past { char name[32]; u32 ip; br_ssl_session_parameters keys; bool trusted; u8 leaf[32], key[520]; br_x509_pkey pkey; unsigned uses; }; static Past pasts[8];   // keys: of the last connection, with them some servers skip more
static Past* past(const char* name) { static int turn; for (int i = 0; i < 8; i++) if (!strcmp(pasts[i].name, name)) return &pasts[i]; Past& p = pasts[turn = (turn + 1) % 8]; memset(&p, 0, sizeof p); copy(p.name, name, sizeof p.name); return &p; }
struct Check { const br_x509_class* vtable; br_x509_minimal_context x; br_sha256_context hash; u8 leaf[32]; int n; bool skip; Past* p; };   // stands before BearSSL's own check
struct Link
{
    int s; bool tls, over; br_ssl_client_context c; Check k; u8 in[BR_SSL_BUFSIZE_INPUT], out[4096 + 512]; char name[32]; u64 used;
};
static Link gate, sides[4]; static Link& side = sides[0];                                // Discord's gateway; everything else: they stay open for a while, for the next question
static void chainStart(const br_x509_class** c, const char* name) { Check& k = *(Check*)c; k.n = 0; k.skip = false; k.x.vtable->start_chain(&k.x.vtable, name); }
static void certStart(const br_x509_class** c, uint32_t n) { Check& k = *(Check*)c; if (!k.n) br_sha256_init(&k.hash); if (!k.skip) k.x.vtable->start_cert(&k.x.vtable, n); }
static void certPart(const br_x509_class** c, const unsigned char* p, size_t n) { Check& k = *(Check*)c; if (!k.n) br_sha256_update(&k.hash, p, n); if (!k.skip) k.x.vtable->append(&k.x.vtable, p, n); }
static void certEnd(const br_x509_class** c) { Check& k = *(Check*)c; if (!k.skip) k.x.vtable->end_cert(&k.x.vtable); if (!k.n++) { br_sha256_out(&k.hash, k.leaf); k.skip = k.p->trusted && !memcmp(k.leaf, k.p->leaf, 32); } }   // the server's own comes first
static unsigned chainEnd(const br_x509_class** c)
{
    Check& k = *(Check*)c; if (k.skip) return 0; const unsigned r = k.x.vtable->end_chain(&k.x.vtable); if (r) return r; unsigned uses = 0; const br_x509_pkey* a = k.x.vtable->get_pkey(&k.x.vtable, &uses); if (!a) return r; Past& p = *k.p; p.trusted = false; p.pkey = *a; p.uses = uses;
    if (a->key_type == BR_KEYTYPE_EC) { if (a->key.ec.qlen > sizeof p.key) return r; memcpy(p.key, a->key.ec.q, a->key.ec.qlen); p.pkey.key.ec.q = p.key; }
    else { const size_t n = a->key.rsa.nlen, e = a->key.rsa.elen; if (n + e > sizeof p.key) return r; memcpy(p.key, a->key.rsa.n, n); memcpy(p.key + n, a->key.rsa.e, e); p.pkey.key.rsa.n = p.key; p.pkey.key.rsa.e = p.key + n; }
    memcpy(p.leaf, k.leaf, 32); p.trusted = true; return r;
}
static const br_x509_pkey* serverKey(const br_x509_class* const* c, unsigned* uses) { const Check& k = *(const Check*)c; if (!k.skip) return k.x.vtable->get_pkey(&k.x.vtable, uses); if (uses) *uses = k.p->uses; return &k.p->pkey; }
static const br_x509_class kCheck = { sizeof(Check), chainStart, certStart, certPart, certEnd, chainEnd, serverKey };
static int anyTime(void*, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }          // a certificate's dates do not count, the console's clock is no help; its signatures and its name do
static br_x509_trust_anchor anchors[sizeof kRoots / sizeof *kRoots];
static void prepare()
{
    gate.s = -1; for (int i = 0; i < 4; i++) sides[i].s = -1;
    for (unsigned i = 0; i < sizeof kRoots / sizeof *kRoots; i++)
    {
        const Root& r = kRoots[i]; br_x509_trust_anchor& a = anchors[i]; a.dn.data = (u8*)r.name; a.dn.len = r.nameSize; a.flags = BR_X509_TA_CA;
        if (r.curve) { a.pkey.key_type = BR_KEYTYPE_EC; a.pkey.key.ec.curve = r.curve; a.pkey.key.ec.q = (u8*)r.key; a.pkey.key.ec.qlen = r.keySize; }
        else { a.pkey.key_type = BR_KEYTYPE_RSA; a.pkey.key.rsa.n = (u8*)r.key; a.pkey.key.rsa.nlen = r.keySize; a.pkey.key.rsa.e = (u8*)r.e; a.pkey.key.rsa.elen = r.eSize; }
    }
}
static void shut(Link& l) { if (l.s != -1) host::close(l.s); l.s = -1; l.over = true; }
static bool open(Link& l, const char* name, bool tls)
{
    l.tls = tls; l.over = false; copy(l.name, name, sizeof l.name); l.s = host::open(name, tls ? 443 : 80, past(name)->ip); if (l.s == -1) { l.over = true; host::logf("%s: no connection\n", name); return false; } if (!tls) return true;
    static const uint16_t suites[] = { BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256 };
    br_ssl_client_init_full(&l.c, &l.k.x, anchors, sizeof anchors / sizeof *anchors); br_ssl_engine_set_versions(&l.c.eng, BR_TLS12, BR_TLS12); br_ssl_engine_set_suites(&l.c.eng, suites, 4);
    br_x509_minimal_set_time_callback(&l.k.x, NULL, anyTime); br_ssl_engine_set_buffers_bidi(&l.c.eng, l.in, sizeof l.in, l.out, sizeof l.out);
    u8 seed[32]; host::random(seed, sizeof seed); br_ssl_engine_inject_entropy(&l.c.eng, seed, sizeof seed); Past* p = past(name); l.k.vtable = &kCheck; l.k.p = p; br_ssl_engine_set_x509(&l.c.eng, &l.k.vtable); const bool again = p->keys.session_id_len != 0; if (again) br_ssl_engine_set_session_parameters(&l.c.eng, &p->keys); if (br_ssl_client_reset(&l.c, name, again)) return true; shut(l); return false;
}
static bool move(Link& l)                                                                // what can be sent and received now; true = something was
{
    bool did = false; br_ssl_engine_context* e = &l.c.eng; size_t n; u8* b;
    if ((b = br_ssl_engine_sendrec_buf(e, &n)) != NULL) { const int k = host::write(l.s, b, (int)n); if (k < 0) l.over = true; else if (k) { br_ssl_engine_sendrec_ack(e, k); did = true; } }
    if (!l.over && (b = br_ssl_engine_recvrec_buf(e, &n)) != NULL) { const int k = host::read(l.s, b, (int)n); if (k < 0) l.over = true; else if (k) { br_ssl_engine_recvrec_ack(e, k); did = true; } }
    if (br_ssl_engine_current_state(e) == BR_SSL_CLOSED) { const int why = br_ssl_engine_last_error(e); if (why && !l.over) host::logf("TLS error %d\n", why); l.over = true; } return did;
}
static bool dear;                                                                        // the request under way must not be cut: its answer has the account's new keys, and the old ones are used up
static bool cut(const Link& l) { return stop || (closing && &l != &gate && !dear); }     // the console goes off: only the goodbye counts now
static bool send(Link& l, const char* p, int k)
{
    const u64 end = now() + 15000; if (l.s == -1) return false;
    while (k > 0)
    {
        if (now() > end || l.over || cut(l)) return false; int did = 0;
        if (l.tls) { size_t n; u8* b = br_ssl_engine_sendapp_buf(&l.c.eng, &n); if (b) { did = (int)n < k ? (int)n : k; memcpy(b, p, did); br_ssl_engine_sendapp_ack(&l.c.eng, did); br_ssl_engine_flush(&l.c.eng, 0); } }
        else { did = host::write(l.s, p, k); if (did < 0) { l.over = true; return false; } }
        p += did; k -= did; if (l.tls && move(l)) continue; if (!did) host::wait(l.tls && (br_ssl_engine_current_state(&l.c.eng) & BR_SSL_SENDREC) ? -1 : l.s, nap());
    }
    while (l.tls && (br_ssl_engine_current_state(&l.c.eng) & BR_SSL_SENDREC)) { if (now() > end || l.over) return false; if (!move(l)) host::wait(-1, nap()); } return true;
}
static int receive(Link& l, char* to, int k)                                             // 0: nothing now, -1: over
{
    if (l.s == -1) return -1; if (!l.tls) { const int n = host::read(l.s, to, k); if (n < 0) l.over = true; return n; }
    for (;;)
    {
        size_t n; u8* b = br_ssl_engine_recvapp_buf(&l.c.eng, &n); if (b) { const int d = (int)n < k ? (int)n : k; memcpy(to, b, d); br_ssl_engine_recvapp_ack(&l.c.eng, d); return d; }
        if (l.over) return -1; if (!move(l)) return l.over ? -1 : 0;
    }
}

// ---- HTTP
static void date(const char* s)                                                          // "Wed, 30 Dec 2026 21:01:41 GMT"
{
    if (strlen(s) < 25) return; static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; int m = 0; while (m < 12 && memcmp(months + m * 3, s + 8, 3)) m++; if (m == 12) return;
#define TWO(i) ((s[i] - '0') * 10 + s[(i) + 1] - '0')
    const int d = TWO(5), y0 = TWO(12) * 100 + TWO(14), h = TWO(17), min = TWO(20), sec = TWO(23); if (y0 < 2024 || y0 > 2200 || d < 1 || d > 31) return;
#undef TWO
    const int y = y0 - (m < 2), mm = (m + 10) % 12; const u64 days = (u64)365 * y + y / 4 - y / 100 + y / 400 + (mm * 306 + 5) / 10 + d - 1 - 719468; clockOffset = ((days * 24 + h) * 60 + min) * 60000 + sec * 1000 - now();
}
static bool same(const char* line, const char* name) { for (; *name; line++, name++) if ((*line | 32) != (*name | 32)) return false; return true; }
typedef void (*Sink)(void* user, const char* p, int n);
struct Head                                                                              // the lines before the content
{
    char line[256]; int n, status, length; bool chunked, done, last;                     // length: of the content, -1 = not said. last: the server closes the connection behind it
    void start() { n = status = 0; length = -1; chunked = done = last = false; }
    void feed(char c)
    {
        if (c != '\n') { if (c != '\r' && n < 255) line[n++] = c; return; } line[n] = 0; if (!n) { if (status) done = true; return; }
        if (!status) { const char* p = strchr(line, ' '); status = p ? (p[1] - '0') * 100 + (p[2] - '0') * 10 + p[3] - '0' : 999; }
        else if (same(line, "date: ")) date(line + 6); else if (same(line, "transfer-encoding: chunked")) chunked = true; else if (same(line, "connection: close")) last = true; else if (same(line, "content-length: ")) { length = 0; for (const char* c = line + 16; *c >= '0' && *c <= '9' && length < 100000000; c++) length = length * 10 + *c - '0'; } n = 0;
    }
};
static void nothing(void*, const char*, int) {}
static int ask(const char* name, bool tls, const char* path, const char* type, const char* token, const char* body, Sink sink, void* user)   // the answer's status, or -1. body NULL = GET
{
    static char out[6144]; Text t(out, sizeof out); t.raw(body ? "POST " : "GET ").raw(path).raw(" HTTP/1.1\r\nHost: ").raw(name).raw("\r\nUser-Agent: ").raw(!strcmp(name, "discord.com") ? PRESENCE_AGENT : "Xbox360").raw("\r\nAccept: */*\r\nConnection: keep-alive\r\n");
    if (token) t.raw("Authorization: Bearer ").raw(token).raw("\r\n"); if (body) t.raw("Content-Type: ").raw(type).raw("\r\nContent-Length: ").number(strlen(body)).raw("\r\n"); t.raw("\r\n"); if (body) t.raw(body); if (t.full) return -1;
    Link* l = NULL; for (int i = 0; i < 4; i++) if (sides[i].s != -1 && !strcmp(sides[i].name, name) && sides[i].tls == tls) l = &sides[i]; bool kept = l && !l->over && now() - l->used < 50000; if (!l) { l = &sides[0]; for (int i = 1; i < 4; i++) if (l->s != -1 && (sides[i].s == -1 || sides[i].used < l->used)) l = &sides[i]; }
    static Head h; static char in[1024]; bool whole = false;
    for (;; kept = false)                                                                // a connection that was kept may be dead by now: then once more with a new one
    {
        const u64 a = now(); if (!kept) { shut(*l); if (!open(*l, name, tls)) return -1; } const u64 b = now(), end = b + (kept ? 4000 : 12000); h.start(); if (!send(*l, out, t.n)) { shut(*l); if (kept) continue; past(name)->name[0] = 0; return -1; } const u64 c = now();
        int left = 0, size = 0, phase = 0, got = 0;                                      // phases of a piece: its size, the rest of that line, its content, the line's end behind it, and what follows the last one
        while (!whole && (now() < end || (kept && h.done && now() < end + 8000)) && !cut(*l))
        {
            const int k = receive(*l, in, sizeof in); if (k < 0) break; if (!k) { host::wait(l->s, nap()); continue; } int i = 0; while (i < k && !h.done) h.feed(in[i++]); if (!h.done) continue;
            if (!h.chunked) { if (k > i) sink(user, in + i, k - i); got += k - i; whole = h.length >= 0 && got >= h.length; if (sink == nothing && h.length > 200000) break; continue; }
            while (i < k && !whole)
            {
                if (phase == 2) { const int d = left < k - i ? left : k - i; sink(user, in + i, d); i += d; if (!(left -= d)) phase = 3; continue; } const char c = in[i++];
                if (phase == 3) { if (c == '\n') { phase = 0; size = 0; } continue; } if (phase > 3) { if (c == '\n') { whole = phase == 4; phase = 4; } else if (c != '\r') phase = 5; continue; }
                if (c == '\n') { left = size; phase = size ? 2 : 4; } else if (c == ';' || c == '\r') phase = 1; else if (!phase) size = size << 4 | (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            }
        }
        if (h.done || !kept || cut(*l)) { host::logf("%s: %u + %u + %u ms%s\n", name, (u32)(b - a), (u32)(c - b), (u32)(now() - c), kept ? ", kept" : tls && l->k.skip ? ", known" : ""); break; }
    }
    if (h.done && tls) br_ssl_engine_get_session_parameters(&l->c.eng, &past(name)->keys); l->used = now(); if (!whole || h.last || l->over) shut(*l); return h.done ? h.status : -1;
}
static void toJson(void* user, const char* p, int n) { ((Json*)user)->feed(p, n); }
static Json json;                                                                        // for the answers of "ask"; the gateway has its own

// ---- the account: written into two places in turn, so that a cut in the power never costs the link
struct Account { u32 magic, serial, sum, pad; u64 until; char access[1536], refresh[1536], name[96]; }; static Account account;
static u32 sum(const Account& a) { u32 h = 2166136261u; const u8* p = (const u8*)&a.until; for (int n = sizeof a - 16; n--; p++) h = (h ^ *p) * 16777619u; return h ^ a.serial; }
static void loadAccount() { static Account a; memset(&account, 0, sizeof account); for (int i = 0; i < 2; i++) if (host::load(i, &a, sizeof a) == sizeof a && a.magic == 0x4A504431 && a.sum == sum(a) && (!account.magic || (int)(a.serial - account.serial) > 0)) account = a; }
static void saveAccount() { account.magic = 0x4A504431; account.serial++; account.sum = sum(account); if (!host::save(account.serial & 1, &account, sizeof account)) host::logf("the account could not be written\n"); }
static void forget() { const u32 serial = account.serial; memset(&account, 0, sizeof account); account.serial = serial; saveAccount(); saveAccount(); shared.account[0] = 0; }   // both places

struct Reply { char device[256], user[16], link[96], access[1536], refresh[1536], scope[256], error[64], path[1024]; int lives, every; }; static Reply reply;
static void onReply(void*, const char* p, const char* v)
{
#define TAKE(n, f) if (!strcmp(p, n)) { copy(reply.f, v, sizeof reply.f); return; }
    TAKE("device_code", device) TAKE("user_code", user) TAKE("verification_uri", link) TAKE("access_token", access) TAKE("refresh_token", refresh) TAKE("scope", scope) TAKE("error", error) TAKE("[].external_asset_path", path)
#undef TAKE
    int n = 0; for (const char* c = v; *c >= '0' && *c <= '9' && n < 100000000; c++) n = n * 10 + *c - '0'; if (!strcmp(p, "expires_in")) reply.lives = n; else if (!strcmp(p, "interval")) reply.every = n;
}
static int discord(const char* path, const char* type, const char* token, const char* body) { memset(&reply, 0, sizeof reply); json.start(onReply, NULL); dear = strstr(path, "/oauth2/") != NULL; const int r = ask("discord.com", true, path, type, token, body, toJson, &json); dear = false; return r; }
static const char kForm[] = "application/x-www-form-urlencoded";
static bool take() { if (!reply.access[0] || !reply.refresh[0]) return false; copy(account.access, reply.access, sizeof account.access); copy(account.refresh, reply.refresh, sizeof account.refresh); account.until = wall() + (u64)reply.lives * 1000; saveAccount(); return true; }
static void pause(int ms, bool orders = true) { const u64 end = now() + ms; while (now() < end && !stop && !closing && shared.on && !(orders && shared.order)) host::wait(-1, 100); }

static void link()                                                                       // Discord's sign-in for devices: the code goes on the screen, the person enters it at discord.com/activate
{
    status(PRESENCE_ASKING, ""); char body[2048]; int r = discord("/api/v10/oauth2/device/authorize", kForm, NULL, "client_id=" PRESENCE_APP "&scope=openid%20sdk.social_layer_presence");
    if (r != 200 || !reply.device[0]) { host::logf("link: %d %s\n", r, reply.error); status(PRESENCE_UNLINKED, r < 0 ? "Discord could not be reached" : "Discord refused to give a code"); return; }
    Text t(body, sizeof body); t.raw("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&client_id=" PRESENCE_APP "&device_code=").form(reply.device);
    copy(shared.code, reply.user, sizeof shared.code); copy(shared.link, reply.link, sizeof shared.link); const u64 end = now() + (u64)(reply.lives ? reply.lives : 300) * 1000; int every = reply.every > 1 ? reply.every : 5; status(PRESENCE_CODE, "");
    const char* why = "The code has run out"; bool done = false;
    while (now() < end && !done)
    {
        pause(every * 1000); if (halted()) { why = ""; break; } r = discord("/api/v10/oauth2/token", kForm, NULL, body);
        if (r == 200) { done = strstr(reply.scope, "sdk.social_layer_presence") && take(); if (!done) { why = "Discord did not allow to show what you play"; break; } }
        else if (!strcmp(reply.error, "slow_down")) every += 5; else if (!strcmp(reply.error, "access_denied")) { why = "The link was refused"; break; } else if (!strcmp(reply.error, "expired_token")) break;
    }
    memset(shared.code, 0, sizeof shared.code); if (!done) status(PRESENCE_UNLINKED, why); else status(PRESENCE_CONNECTING, "");
}
static int refresh()                                                                     // 1: done, 0: try later, -1: the link is gone
{
    static char body[2048]; Text t(body, sizeof body); t.raw("grant_type=refresh_token&client_id=" PRESENCE_APP "&refresh_token=").form(account.refresh); const int r = discord("/api/v10/oauth2/token", kForm, NULL, body);
    if (r == 200 && take()) return 1; host::logf("refresh: %d %s\n", r, reply.error); return (r == 400 || r == 401) && !strcmp(reply.error, "invalid_grant") ? -1 : 0;
}
static void unlink() { if (account.refresh[0]) { static char body[2048]; Text t(body, sizeof body); t.raw("client_id=" PRESENCE_APP "&token_type_hint=refresh_token&token=").form(account.refresh); discord("/api/v10/oauth2/token/revoke", kForm, NULL, body); } forget(); status(PRESENCE_UNLINKED, ""); }

// ---- the LIVE catalogue: the official name, developer and publisher of a game
struct Game { u32 title; char name[260], maker[128], publisher[128], tile[200]; bool known, brief; }; static Game game;
struct Xml { char tag[64], text[260]; int n, k; bool in; }; static Xml xml;
static void clean(char* s)                                                               // the five letters XML writes in another way
{
    static const char* const from[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;", "&#39;" }; static const char to[] = "&<>\"''"; char* w = s;
    while (*s) { int i = 0; if (*s == '&') { for (; i < 6 && strncmp(s, from[i], strlen(from[i])); i++) {} if (i < 6) { *w++ = to[i]; s += strlen(from[i]); continue; } } *w++ = *s++; } *w = 0;
}
static void toXml(void*, const char* p, int n)
{
    for (; n--; p++)
    {
        Xml& x = xml; if (*p == '<') { x.text[x.k] = 0; if (x.k) { clean(x.text); char* to = NULL; int size = 0; if ((!strcmp(x.tag, "reducedTitle") && !game.brief) || (!strcmp(x.tag, "fullTitle") && !game.brief)) { to = game.name; size = sizeof game.name; }
            else if (!strcmp(x.tag, "developerName") && !game.maker[0]) { to = game.maker; size = sizeof game.maker; } else if (!strcmp(x.tag, "publisherName") && !game.publisher[0]) { to = game.publisher; size = sizeof game.publisher; }
            else if (!strcmp(x.tag, "fileUrl") && !game.tile[0] && x.k > 9 && x.k < 200 && !strcmp(x.text + x.k - 9, "/tile.png")) { to = game.tile; size = sizeof game.tile; }   // the small square picture of the game
            if (to) copy(to, !strncmp(x.text, "Full Game - ", 12) ? x.text + 12 : x.text, size); if (!strcmp(x.tag, "reducedTitle")) game.brief = true; } x.in = true; x.n = x.k = 0; }
        else if (x.in) { if (*p == '>') { x.in = false; x.tag[x.n] = 0; } else if (x.n < 63) x.tag[x.n++] = *p; } else if (x.k < 259) x.text[x.k++] = *p;
    }
}
static bool waits, patient = true;                                                       // waits: a part of the activity is still on its way, so it is not sent yet, as long as we are patient
static void lookup(u32 title)
{
    static u64 again; struct Tell { ~Tell() { if (again) waits = true; } } tell; if (game.title == title && (!again || now() < again)) return; again = 0; memset(&game, 0, sizeof game); memset(&xml, 0, sizeof xml); game.title = title; if (!title || title >> 16 == 0xFFFE) return;
    char path[400]; char id[9]; for (int i = 0; i < 8; i++) id[i] = "0123456789abcdef"[title >> (28 - i * 4) & 15]; id[8] = 0;
    Text t(path, sizeof path); t.raw("/marketplacecatalog/v1/product/en-US/66acd000-77fe-1000-9115-d802").raw(id).raw("?bodytypes=1.3&detailview=detaillevel5&pagenum=1&pagesize=1&stores=1&tiers=2.3&offerfilter=1&producttypes=1.5.18.19.20.21.22.23.30.34.37.46.47.61");
    const int r = ask("marketplace-xb.xboxlive.com", false, path, NULL, NULL, NULL, toXml, NULL); game.known = r == 200 && game.name[0]; host::logf("catalogue %s: %d %s\n", id, r, game.name); if (r < 0) { again = (now() + 2000) | 1; return; } if (game.tile[0]) return;   // no answer: the console may be restarting its network
    Text p(path, sizeof path); p.raw("/global/t.").raw(id).raw("/icon/0/8000"); const int i = ask("image.xboxlive.com", false, path, NULL, NULL, NULL, nothing, NULL); if (i < 0) again = (now() + 2000) | 1; else if (i == 200) { Text u(game.tile, sizeof game.tile); u.raw("http://image.xboxlive.com").raw(path); }   // Discord does not look whether a picture is there
}

// ---- album covers, from the public searches of Apple and Deezer. Only what fits by artist AND album (or title) counts: no cover is better than a wrong one
struct Cover { u32 key, title; bool known, late, only; char url[200]; u64 again; }; static Cover covers[8];
struct Seek { char artist[260], album[260], brief[260], gotArtist[260], gotName[260], url[200], gotUrl[200], spare[200]; bool song; int best, way; }; static Seek seek;
static bool extra(const char* p) { return *p == '(' || *p == '[' || !strncmp(p, " - ", 3) || !strncmp(p, " feat", 5) || !strncmp(p, " ft.", 4); }   // here an addition to the name begins
static void plain(const char* s, char* to, bool brief)                                   // to compare names: small letters, no spaces, signs, "the" or "and"; brief: without "(Deluxe Edition)", "- Single", "feat. ..."
{
    int n = 0; bool word = true; const u8* p = (const u8*)s;
    while (*p && n < 258)
    {
        if (brief && n && extra((const char*)p)) break;
        if (word) { int k = 0; char w[4]; while (k < 4 && (u8)((p[k] | 32) - 'a') < 26) { w[k] = (char)(p[k] | 32); k++; } if (k == 3 && (!memcmp(w, "the", 3) || !memcmp(w, "and", 3)) && p[3] == ' ') { p += 4; continue; } }
        const u8 c = *p; word = c == ' '; if (c >= 0x80) { if (c == 0xE2 && p[1] == 0x80 && p[2]) { p += 3; continue; } to[n++] = (char)c; if (c == 0xC3 && p[1]) { p++; to[n++] = (char)(*p >= 0x80 && *p <= 0x9E && *p != 0x97 ? *p + 32 : *p); } }   // E2 80: typographic quotes and dashes
        else if ((u8)((c | 32) - 'a') < 26) to[n++] = (char)(c | 32); else if ((u8)(c - '0') < 10) to[n++] = (char)c; p++;
    }
    to[n] = 0;
}
enum { BY_ISRC, ARCHIVE, APPLE_ALBUM, APPLE_SONG, DEEZER_SONG, DEEZER_ALBUM, WAYS };                         // one after the other until something fits. First by the numbers in the song's tags, at Deezer and at the Cover Art Archive of MusicBrainz, then by name: Apple's album search does not know every album its song search knows
static bool fits(const char* url)                                                        // gotArtist and gotName: is it ours? Then its picture is kept
{
    Seek& k = seek; static char a[260], b[260]; if (k.best == 2) return false; plain(k.gotArtist, a, false); const bool his = a[0] && (!strcmp(a, k.artist) || (strlen(a) > 3 && !strncmp(k.artist, a, strlen(a))) || (strlen(k.artist) > 3 && !strncmp(a, k.artist, strlen(k.artist)))); if (!his && k.way != BY_ISRC) return false;   // "Daft Punk feat. ..." is Daft Punk
    int f = 0; plain(k.gotName, b, false); if (b[0] && !strcmp(b, k.album)) f = 2; else { plain(k.gotName, b, true); if (b[0] && !strcmp(b, k.brief)) f = 1; } const int n = (int)strlen(url); if (n < 14 || n > 198 || strncmp(url, "https://", 8)) return false;
    if (k.way == BY_ISRC && !f && his && strstr(url, ".dzcdn.net/images/cover/") && !strstr(url, "/cover//")) copy(k.spare, url, sizeof k.spare); if (f <= k.best) return false;   // the same recording on another release: better than nothing
    if (k.way == APPLE_ALBUM || k.way == APPLE_SONG) { if (!strstr(url, ".mzstatic.com/") || strcmp(url + n - 13, "100x100bb.jpg")) return false; copy(k.url, url, sizeof k.url); strcpy(k.url + n - 13, "512x512bb.jpg"); }
    else { if (!strstr(url, ".dzcdn.net/images/cover/") || strstr(url, "/cover//")) return false; copy(k.url, url, sizeof k.url); }   // "//": Deezer has no picture of it
    k.best = f; return true;
}
static void onSeek(void*, const char* p, const char* v)
{
    Seek& k = seek; const bool apple = k.way == APPLE_ALBUM || k.way == APPLE_SONG; const char* r = k.way == BY_ISRC ? "" : apple ? "results[]." : "data[]."; const size_t n = strlen(r); if (strncmp(p, r, n)) return; p += n;
    if (!strcmp(p, apple ? "wrapperType" : "id")) { k.gotArtist[0] = k.gotName[0] = k.gotUrl[0] = 0; return; } if (!strcmp(p, apple ? "artistName" : "artist.name")) copy(k.gotArtist, v, sizeof k.gotArtist);
    if (!strcmp(p, apple ? k.song ? "trackName" : "collectionName" : k.song || k.way == DEEZER_ALBUM ? "title" : "album.title")) copy(k.gotName, v, sizeof k.gotName);
    if (!strcmp(p, apple ? "artworkUrl100" : k.way == DEEZER_ALBUM ? "cover_big" : "album.cover_big")) { if (k.way != DEEZER_ALBUM) fits(v); else copy(k.gotUrl, v, sizeof k.gotUrl); } else if (k.way == DEEZER_ALBUM && !strcmp(p, "artist.name")) fits(k.gotUrl);   // there the artist comes last
}
static bool letter(char c) { return (u8)((c | 32) - 'a') < 26 || (u8)(c - '0') < 10; }
static bool number(const char* s, int n, bool lines) { for (int i = 0; i < n; i++) if (lines && (i == 8 || i == 13 || i == 18 || i == 23) ? s[i] != '-' : !letter(s[i])) return false; return !s[n]; }
static u32 mix(u32 h, const char* p) { for (; *p; p++) h = (h ^ (u8)*p) * 16777619u; return (h ^ 1) * 16777619u; }
static void shorten(char* s, bool artist)                                                // for the search: nothing is found with "(Remastered)" behind the album or "feat. ..." behind the artist
{
    for (char* p = s + 1; s[0] && *p; p++) if (artist ? !strncmp(p, " feat", 5) || !strncmp(p, " Feat", 5) || !strncmp(p, " ft.", 4) || !strncmp(p, " Ft.", 4) || !strncmp(p, " (feat", 6) || !strncmp(p, " (ft", 4) || *p == ';' || !strncmp(p, " \xE2\x80\xA2 ", 5) : extra(p)) { *p = 0; return; }
}
static bool gone(const PresenceState& s) { return shared.state.kind == PRESENCE_MUSIC && shared.next.kind == PRESENCE_MUSIC && !(shared.turn & 1) && strcmp(shared.state.name, s.name) && strcmp(shared.next.name, s.name); }   // skipped meanwhile: nobody needs its cover any more
static const char* picture(const char* url); static bool loads(const char* url);
static const char* cover(const PresenceState& s)                                         // "" = none
{
    if (!s.line[0]) return ""; if (s.soon) { waits = true; return ""; } const bool release = number(s.release, 36, true), code = number(s.isrc, 12, false); const bool song = !s.extra[0]; const char* what = song ? s.name : s.extra; const u32 h = release ? mix(9, s.release) : mix(mix(song ? 7 : 2166136261u, s.line), what), title = mix(1, s.name); static char artist[260], album[260], name[260], path[1800];
    static int turn; Cover* c = NULL; for (int i = 0; i < 8; i++) if (covers[i].again && covers[i].key == h) c = &covers[i]; const bool other = c && c->known && (!c->url[0] || c->only) && c->title != title;   // nothing for the album so far, but this song may lead to it
    if (c && !other && (c->known || now() < c->again)) { waits |= c->late; return c->url; } if (!c) c = &covers[turn = (turn + 1) % 8]; memset(c, 0, sizeof *c); c->key = h; c->title = title;
    copy(artist, s.line, sizeof artist); shorten(artist, true); copy(album, what, sizeof album); shorten(album, false); copy(name, s.name, sizeof name); shorten(name, false);
    memset(&seek, 0, sizeof seek); seek.song = song; plain(artist, seek.artist, false); plain(what, seek.album, false); plain(what, seek.brief, true); if ((!seek.artist[0] || !seek.album[0]) && !release && !code) { c->known = true; c->again = 1; return ""; }
    bool all = true; int way = 0; for (; way < WAYS && (!seek.best || (way == ARCHIVE && release && seek.best < 2)); way++)
    {
        if (gone(s)) { c->late = true; break; } const bool bySong = way == APPLE_SONG || way == DEEZER_SONG; seek.way = way; if (way == BY_ISRC ? !code : way == ARCHIVE ? !release || other : !seek.artist[0] || !seek.album[0] || (bySong ? !name[0] : song || other)) continue;
        if (way == ARCHIVE)                                                              // it answers with where the picture is, or 404. Discord follows that by itself, but not always in time
        {
            char url[120]; Text u(url, sizeof url); u.raw("/release/").raw(s.release).raw("/front-500"); const int r = ask("coverartarchive.org", true, url, NULL, NULL, NULL, nothing, NULL); bool there = r == 200 || r == 302 || r == 307; if (r < 0) c->late = true; if (!there && r != 404) all = false;
            if (there) { char full[160]; Text f(full, sizeof full); f.raw("https://coverartarchive.org").raw(url); there = loads(full); if (there) { copy(seek.url, full, sizeof seek.url); seek.best = 2; } } host::logf("cover: archive %d %s\n", r, there ? "found" : "none"); continue;
        } seek.gotArtist[0] = seek.gotName[0] = seek.gotUrl[0] = 0; const bool apple = way == APPLE_ALBUM || way == APPLE_SONG; Text t(path, sizeof path);
        if (way == BY_ISRC) t.raw("/track/isrc:").raw(s.isrc); else t.raw(way == APPLE_ALBUM ? "/search?media=music&limit=15&entity=album&term=" : way == APPLE_SONG ? "/search?media=music&limit=15&entity=song&term=" : way == DEEZER_SONG ? "/search?limit=10&q=" : "/search/album?limit=10&q=").form(artist).raw("+").form(bySong ? name : album);
        int r = 0; if (!t.full) { json.start(onSeek, NULL); r = ask(apple ? "itunes.apple.com" : "api.deezer.com", true, path, NULL, NULL, NULL, toJson, &json); } if (r != 200) all = false; if (r < 0) c->late = true;
        host::logf("cover: %s %s %d %s\n", apple ? "Apple" : "Deezer", way == BY_ISRC ? "ISRC" : bySong ? "song" : "album", r, seek.best == 2 ? "found" : seek.best ? "found, another edition" : "none");
    }
    if (!seek.best && !c->late && seek.spare[0]) { copy(seek.url, seek.spare, sizeof seek.url); seek.best = 1; c->only = true; } if (seek.best) c->late = false; c->known = seek.best || all; waits |= c->late; c->again = now() + (c->late ? 2000 : 600000); copy(c->url, seek.url, sizeof c->url); return c->url;
}

// ---- pictures: Discord loads them itself from their address and gives a name for each
struct Picture { char url[200], path[512]; u64 again; bool late, dead, old; };            // old: known from before the console was switched on
 static Picture pictures[16];
static const char* picture(const char* url)
{
    static int turn; Picture* p = NULL; for (int i = 0; i < 16; i++) if (!strcmp(pictures[i].url, url)) p = &pictures[i]; if (p && (p->path[0] || now() < p->again)) { waits |= p->late; return p->path; }
    if (!p) { p = &pictures[turn = (turn + 1) % 16]; copy(p->url, url, sizeof p->url); p->path[0] = 0; p->dead = p->old = false; } char body[320]; Text t(body, sizeof body); t.raw("{\"urls\":[").json(url, 199).raw("]}");
    const int r = discord("/api/v9/applications/" PRESENCE_APP "/external-assets", "application/json", account.access, body); if (r == 200) copy(p->path, reply.path, sizeof p->path); else host::logf("picture: %d\n", r); p->late = r < 0 || r == 429; waits |= p->late; p->again = now() + (p->late ? 3000 : 600000);   // 429: asked too often in a short time
    if (p->path[0]) { char at[520]; Text a(at, sizeof at); a.raw("/").raw(p->path); int k = 0; for (int i = 0; i < 2 && k != 200; i++) k = ask("media.discordapp.net", true, at, NULL, NULL, NULL, nothing, NULL); p->dead = k != 200; if (k != 200) host::logf("picture: loaded %d\n", k); }   // Discord fetches a picture when somebody first looks at it: that is us, so it is there with the title
    return p->path;
}

static bool loads(const char* url) { if (!account.access[0] || !picture(url)[0]) return !account.access[0]; for (int i = 0; i < 16; i++) if (!strcmp(pictures[i].url, url)) return !pictures[i].dead; return false; }   // can Discord show it?

// ---- what is kept over power off, so that the next start need not find it out again: where the servers are, their certificates as checked, the keys of the last connection, and Discord's name for the orb.
// host::save encrypts and signs it with the console's own key, like the account. Without it, or when any of it is out of date, everything is only slower
struct Kept
{
    u32 magic, sum; struct One { char name[32]; u32 ip, trusted, uses, type, curve, a, b; br_ssl_session_parameters keys; u8 leaf[32], key[520]; } one[2]; char orb[512];
};
static Kept kept; static const char* const kKeep[2] = { "gateway.discord.gg", "discord.com" }; typedef char keptFits[sizeof(Kept) <= sizeof(Account) ? 1 : -1];
static u32 sum(const Kept& k) { u32 h = 2166136261u; const u8* p = (const u8*)k.one; for (int n = sizeof k - 8; n--; p++) h = (h ^ *p) * 16777619u; return h; }
static void recall()
{
    if (host::load(2, &kept, sizeof kept) != sizeof kept || kept.magic != 0x4A504B31 || kept.sum != sum(kept)) { memset(&kept, 0, sizeof kept); return; }
    for (int i = 0; i < 2; i++)
    {
        const Kept::One& o = kept.one[i]; if (strcmp(o.name, kKeep[i]) || o.a > sizeof o.key || o.b > sizeof o.key || o.a + o.b > sizeof o.key || o.keys.session_id_len > 32) continue; Past& p = *past(o.name); p.ip = o.ip; p.keys = o.keys; if (!o.trusted) continue;
        memcpy(p.leaf, o.leaf, 32); memcpy(p.key, o.key, sizeof p.key); p.uses = o.uses; p.pkey.key_type = (u8)o.type; if (o.type == BR_KEYTYPE_EC) { p.pkey.key.ec.curve = (int)o.curve; p.pkey.key.ec.q = p.key; p.pkey.key.ec.qlen = o.a; } else { p.pkey.key.rsa.n = p.key; p.pkey.key.rsa.nlen = o.a; p.pkey.key.rsa.e = p.key + o.a; p.pkey.key.rsa.elen = o.b; } p.trusted = true;
    }
    if (kept.orb[0]) { Picture& p = pictures[0]; copy(p.url, PRESENCE_ORB, sizeof p.url); copy(p.path, kept.orb, sizeof p.path); p.old = true; }
}
static void keep()                                                                       // written only when something is new
{
    static Kept k; memset(&k, 0, sizeof k); k.magic = 0x4A504B31;
    for (int i = 0; i < 2; i++) for (int j = 0; j < 8; j++) if (!strcmp(pasts[j].name, kKeep[i]))
    {
        const Past& p = pasts[j]; Kept::One& o = k.one[i]; copy(o.name, p.name, sizeof o.name); o.ip = p.ip; o.keys = p.keys; o.trusted = p.trusted; if (!p.trusted) continue; o.uses = p.uses; o.type = p.pkey.key_type; memcpy(o.leaf, p.leaf, 32); memcpy(o.key, p.key, sizeof o.key);
        if (o.type == BR_KEYTYPE_EC) { o.curve = p.pkey.key.ec.curve; o.a = (u32)p.pkey.key.ec.qlen; } else { o.a = (u32)p.pkey.key.rsa.nlen; o.b = (u32)p.pkey.key.rsa.elen; }
    }
    for (int i = 0; i < 16; i++) if (!strcmp(pictures[i].url, PRESENCE_ORB)) copy(k.orb, pictures[i].path, sizeof k.orb); k.sum = sum(k); if (!memcmp(&k, &kept, sizeof k)) return; kept = k; if (!host::save(2, &kept, sizeof kept)) host::logf("what is known could not be written\n");
}
static void again()                                                                      // the orb's name from before is shown at once; whether it is still the right one is asked afterwards
{
    for (int i = 0; i < 16; i++) if (pictures[i].old)
    {
        Picture& p = pictures[i]; static char was[512]; p.old = false; copy(was, p.path, sizeof was); p.path[0] = 0; const bool w = waits; picture(p.url); waits = w; if (!p.path[0]) { copy(p.path, was, sizeof p.path); p.late = false; } else if (strcmp(was, p.path)) host::logf("picture: a new name\n"); return;
    }
}

// ---- what is going on
struct Now { PresenceState s; bool ours; u32 id; char file[260]; };                      // ours: Jupiter is running and tells; else seen here
static char mine[260];                                                                   // Jupiter's own program, set each time it calls
static const char* leaf(const char* p);
static bool same(const char* a, const char* b);
static void look(Now& w)                                                                 // w keeps what it has while a program is only on its way
{
    static long beat, stale = -1; static u64 heard; static PresenceState told, handed; static bool away, bound; static u32 boundTo, idWas; static char boundFile[260], fileWas[260]; const long b = shared.beat; const u64 t = now(); if (b != beat) { beat = b; heard = t; }
    u32 id; char file[260]; host::title(id, file, sizeof file); const long turn = shared.turn; if (!(turn & 1)) { PresenceState s = shared.state; if (shared.turn == turn) told = s; }
    const bool talks = heard && t - heard < PRESENCE_BEAT_LOST;
    if (mine[0] ? !strcmp(file, mine) : talks)
    {
        if (away) { away = false; stale = turn; } w.ours = true; w.id = id; copy(w.file, file, sizeof w.file); copy(fileWas, file, sizeof fileWas); if (turn != stale && (talks || told.kind == PRESENCE_GAME)) { w.s = told; return; }   // a game here: it is about to start
        memset(&w.s, 0, sizeof w.s); w.s.kind = PRESENCE_DASHBOARD; return;               // back, but Jupiter has not said anything new yet
    }
    if (!file[0] || same(leaf(file), "lhelper.xex")) return; if (id != idWas || strcmp(file, fileWas)) { idWas = id; copy(fileWas, file, sizeof fileWas); return; }   // between two programs; the file and the number do not change at the same moment, so both must be seen twice
    if (!away) { away = true; bound = told.kind == PRESENCE_GAME && turn != stale; handed = told; boundTo = id; copy(boundFile, file, sizeof boundFile); }
    if (bound && boundTo != id && strcmp(boundFile, file)) bound = false;                // another program since: Jupiter's name is not for this one
    w.ours = false; w.id = id; copy(w.file, file, sizeof w.file); if (bound) w.s = handed; else memset(&w.s, 0, sizeof w.s); w.s.kind = PRESENCE_GAME; w.s.title = id;
}
static const char* leaf(const char* p) { const char* l = p; for (; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') l = p + 1; return l; }
static void own(const char* file, char* to, int size)                                    // homebrew without a name: its folder, or its file when that says more
{
    char t[260]; copy(t, file, sizeof t); char* l = (char*)leaf(t); if (same(l, "default.xex") && l > t) { l[-1] = 0; l = (char*)leaf(t); } char* dot = strrchr(l, '.'); if (dot) *dot = 0; copy(to, *l ? l : "Homebrew", size);
}
static void about(char* details, int detailsSize, char* state, int stateSize)            // the dashboard: "Falcon, kernel 17559" and "gamertag, Gold"
{
    char board[32] = "", tag[64] = ""; const char* tier = ""; u32 kernel = 0; host::console(board, sizeof board, kernel, tag, sizeof tag, tier); Text d(details, detailsSize); d.raw(board); if (kernel) d.raw(board[0] ? ", kernel " : "Kernel ").number(kernel); Text s(state, stateSize); s.raw(tag); if (tag[0] && tier[0]) s.raw(", ").raw(tier);
}
static u64 begun; static u32 begunKind, begunTitle; static char begunName[260];          // since when it is so
static void build(const Now& w, Text& t, u64& start, u64& end, char* said, int saidSize)   // the activity as JSON, "@" where the times go
{
    const PresenceState& s = w.s; start = end = 0; said[0] = 0; waits = false; const u64 seen = wall(); unsigned kind = s.kind; const u32 title = s.title; const long show = shared.show;
    if ((kind == PRESENCE_MUSIC && !(show & PRESENCE_SHOW_MUSIC)) || (kind == PRESENCE_FILM && !(show & PRESENCE_SHOW_FILMS))) kind = PRESENCE_DASHBOARD; if (!kind || (kind == PRESENCE_GAME && !(show & PRESENCE_SHOW_GAMES))) return;
    const bool stock = kind == PRESENCE_GAME && title == 0xFFFE07D1 && !s.name[0], retail = kind == PRESENCE_GAME && title && title >> 16 != 0xFFFE, early = kind == PRESENCE_GAME && !title && w.ours;   // early: Jupiter says that it starts, what it is shows a moment later
    if (retail) lookup(title); if (early) waits = true;
    const char* name = "Jupiter"; char details[260] = "", state[300] = "", large[300] = "", url[200] = PRESENCE_ORB, own_[260]; int type = 0, display = 0;
    if (kind == PRESENCE_MUSIC) { type = 2; display = 2; copy(url, PRESENCE_PICTURES "music.png", sizeof url); copy(details, s.name, sizeof details); copy(state, s.line, sizeof state); copy(large, s.extra, sizeof large); if (show & PRESENCE_SHOW_COVERS) { const char* c = cover(s); if (c[0]) copy(url, c, sizeof url); } }
    else if (kind == PRESENCE_FILM) { type = 3; display = 2; copy(url, PRESENCE_PICTURES "film.png", sizeof url); copy(details, s.name, sizeof details); if (s.paused) { copy(state, "Paused", sizeof state); if (s.line[0]) strcat(state, ", "); } Text more(own_, sizeof own_); more.raw(s.line); strcat(state, own_); }
    else if (kind == PRESENCE_DASHBOARD) about(details, sizeof details, state, sizeof state);
    else if (stock) { name = "Xbox 360 Dashboard"; about(details, sizeof details, state, sizeof state); }
    else
    {
        const bool k = retail && game.known; if (k) name = game.name; else if (s.name[0]) name = s.name; else if (title == 0xFFFE07D2) name = "Original Xbox game"; else if (retail) name = "Xbox 360 game"; else { own(w.file, own_, sizeof own_); name = own_; }
        if (k) { copy(details, game.maker[0] ? game.maker : game.publisher, sizeof details); if (game.maker[0] && game.publisher[0] && strcmp(game.maker, game.publisher)) { copy(large, game.publisher, sizeof large); strcat(details, ", "); strcat(details, large); large[0] = 0; } }
        copy(state, title == 0xFFFE07D2 ? "Original Xbox" : retail || early ? "Xbox 360" : "Homebrew on Xbox 360", sizeof state); if (k) copy(large, name, sizeof large);
        if (game.title == title && game.tile[0]) copy(url, game.tile, sizeof url);
    }
    if (kind == PRESENCE_MUSIC && s.paused) { copy(state, "Paused", sizeof state); if (s.line[0]) { strcat(state, ", "); Text more(own_, 200); more.raw(s.line); strcat(state, own_); } }
    if (wall() && !begun) begun = wall();
    if (begunKind != kind || begunTitle != title || (kind == PRESENCE_GAME && strcmp(begunName, name))) { begun = wall(); begunKind = kind; begunTitle = title; copy(begunName, name, sizeof begunName); }
    if (kind == PRESENCE_MUSIC || kind == PRESENCE_FILM) { if (!s.paused && s.length && wall()) { start = (seen ? seen : wall()) - s.at; end = start + s.length; } } else start = begun;
    const char* image = picture(url); if (!image[0] && !(waits && patient) && strcmp(url, PRESENCE_ORB)) image = picture(PRESENCE_ORB);
    t.raw("{\"name\":").json(name).raw(",\"type\":").number(type).raw(",\"application_id\":\"" PRESENCE_APP "\",\"status_display_type\":").number(display); if (details[0]) t.raw(",\"details\":").json(details); if (state[0]) t.raw(",\"state\":").json(state);
    if (image[0]) { t.raw(",\"assets\":{\"large_image\":"); char mp[520]; Text m(mp, sizeof mp); m.raw("mp:").raw(image); t.json(mp, 515); if (large[0]) t.raw(",\"large_text\":").json(large); t.raw("}"); } copy(said, type ? details : name, saidSize);
}

static void warm()                                                                       // the first question to Deezer after the start is the slow one, so it is asked before a song needs it: what countries it serves, nothing about anybody
{
    static bool did; const long want = PRESENCE_SHOW_MUSIC | PRESENCE_SHOW_COVERS; if (did || (shared.show & want) != want || shared.state.kind != PRESENCE_DASHBOARD) return; did = true; ask("api.deezer.com", true, "/infos", NULL, NULL, NULL, nothing, NULL);
}
static u64 ahead()                                                                       // the next song's cover, found and handed to Discord while this one plays. When to look again
{
    static PresenceState n; const long turn = shared.turn; if ((shared.show & (PRESENCE_SHOW_MUSIC | PRESENCE_SHOW_COVERS)) != (PRESENCE_SHOW_MUSIC | PRESENCE_SHOW_COVERS) || shared.state.kind != PRESENCE_MUSIC || shared.next.kind != PRESENCE_MUSIC || turn & 1) return now() + 1000; n = shared.next; if (shared.turn != turn) return now() + 1000;
    const bool was = waits; waits = false; const char* c = cover(n); if (c[0]) picture(c); const bool later = waits; waits = was; return now() + (later ? 3000 : 1000);   // what is known costs nothing
}

// ---- the gateway: a WebSocket, JSON in both directions
struct Socket
{
    Json j; int phase, need, opcode, closed; u64 left; bool fin; u8 head[14]; int headN; u8 small_[126]; int smallN;
    int op, seq, beatEvery; bool again, ready, acked; char user[96];
};
static Socket ws;
static void onGate(void*, const char* p, const char* v)
{
    int n = 0; for (const char* c = v; *c >= '0' && *c <= '9' && n < 100000000; c++) n = n * 10 + *c - '0';
    if (!strcmp(p, "op")) ws.op = n; else if (!strcmp(p, "s")) { if (*v != 'n') ws.seq = n; } else if (!strcmp(p, "d.heartbeat_interval")) ws.beatEvery = n; else if (!strcmp(p, "t")) { if (!strcmp(v, "READY")) ws.ready = true; }
    else if (!strcmp(p, "d.user.global_name") && *v && strcmp(v, "null")) copy(ws.user, v, sizeof ws.user); else if (!strcmp(p, "d.user.username") && !ws.user[0]) copy(ws.user, v, sizeof ws.user);
}
static bool frame(int opcode, const char* p, int n)                                      // to the server, masked as the protocol wants it
{
    static u8 out[4096]; if (n > 4000) return false; int k = 0; out[k++] = (u8)(0x80 | opcode); if (n < 126) out[k++] = (u8)(0x80 | n); else { out[k++] = 0x80 | 126; out[k++] = (u8)(n >> 8); out[k++] = (u8)n; }
    u8 mask[4]; host::random(mask, 4); memcpy(out + k, mask, 4); k += 4; for (int i = 0; i < n; i++) out[k + i] = (u8)(p[i] ^ mask[i & 3]); return send(gate, (const char*)out, k + n);
}
static bool say(const Text& t) { return !t.full && frame(1, t.at, t.n); }
static void message() { if (ws.op == 11) ws.acked = true; else if (ws.op == 7 || ws.op == 9) ws.again = true; else if (ws.op == 1) { ws.acked = true; Text t((char*)ws.small_, 64); t.raw("{\"op\":1,\"d\":").number(ws.seq).raw("}"); say(t); } }
static void feed(const char* p, int n)                                                   // bytes from the server, cut anywhere
{
    while (n > 0)
    {
        if (!ws.phase)
        {
            ws.head[ws.headN++] = (u8)*p++; n--; if (ws.headN < 2) continue; const int l = ws.head[1] & 127, want = 2 + (l == 126 ? 2 : l == 127 ? 8 : 0); if (ws.headN < want) continue;
            ws.left = l; if (l > 125) { ws.left = 0; for (int i = 2; i < want; i++) ws.left = ws.left << 8 | ws.head[i]; } ws.fin = (ws.head[0] & 0x80) != 0; ws.opcode = ws.head[0] & 15; ws.headN = 0; ws.smallN = 0; ws.phase = 1;
            if (ws.opcode == 1) { ws.j.start(onGate, NULL); ws.op = -1; }
        }
        if (ws.left)
        {
            const int k = ws.left < (u64)n ? (int)ws.left : n; if (ws.opcode < 8) ws.j.feed(p, k); else for (int i = 0; i < k; i++) if (ws.smallN < 125) ws.small_[ws.smallN++] = (u8)p[i]; p += k; n -= k; ws.left -= k;
        }
        if (!ws.left)
        {
            ws.phase = 0; if (ws.opcode == 9) frame(10, (const char*)ws.small_, ws.smallN); else if (ws.opcode == 8) ws.closed = ws.smallN > 1 ? ws.small_[0] << 8 | ws.small_[1] : 1005; else if (ws.opcode < 2 && ws.fin) message();
        }
    }
}
static int session()                                                                     // one connection, from start to end. The gateway's reason for the end; 0 = none; -1 = never came so far; 1 = wanted
{
    memset(&ws, 0, sizeof ws); static char buf[4096]; static const char name[] = "gateway.discord.gg"; static bool once; const bool start = !once; if (start) host::mark("network"); if (!open(gate, name, true)) return -1; if (start) host::mark("connected"); u8 key[16]; host::random(key, 16); char k64[32]; { static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; int o = 0; for (int i = 0; i < 16; i += 3) { const u32 v = key[i] << 16 | (i + 1 < 16 ? key[i + 1] << 8 : 0) | (i + 2 < 16 ? key[i + 2] : 0); k64[o++] = a[v >> 18]; k64[o++] = a[v >> 12 & 63]; k64[o++] = i + 1 < 16 ? a[v >> 6 & 63] : '='; k64[o++] = i + 2 < 16 ? a[v & 63] : '='; } k64[o] = 0; }
    { Text t(buf, sizeof buf); t.raw("GET /?v=10&encoding=json HTTP/1.1\r\nHost: ").raw(name).raw("\r\nUser-Agent: " PRESENCE_AGENT "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: ").raw(k64).raw("\r\n\r\n"); if (!send(gate, buf, t.n)) { shut(gate); Past* p = past(name); p->ip = 0; p->keys.session_id_len = 0; return -1; } br_ssl_engine_get_session_parameters(&gate.c.eng, &past(name)->keys); if (start) host::mark("greeted%s", gate.k.n ? gate.k.skip ? ", certificate known" : "" : ", session known"); }
    Head h; h.start(); ws.acked = true; const u64 begin = now(); u64 beat = 0, asked = 0, told = 0; fresh = false; bool identified = false; static char last[2048], text[2048], out[2600]; last[0] = 0; u64 lastStart = 0, lastEnd = 0; int result = 0; bool first = true, unsaid = true, soon = false; int tidy = 0; long seen = 1; u64 next = 0;
    while (!stop)
    {
        const int k = receive(gate, buf, sizeof buf); if (k < 0) { result = ws.closed ? ws.closed : identified ? 0 : -1; break; }
        if (k) { int i = 0; while (i < k && !h.done) h.feed(buf[i++]); if (h.done && h.status != 101) { host::logf("gateway: %d\n", h.status); result = -1; break; } if (i < k) feed(buf + i, k - i); }
        if (ws.closed) { result = ws.closed; break; } if (ws.again) break; const u64 t = now(); if (!ws.ready && t - begin > 30000) { result = -1; break; }
        if (ws.beatEvery && !identified)
        {
            // An activity in here is refused with 4000, though the documents allow it for bots: it follows at once on READY
            identified = true; beat = t + ws.beatEvery / 2; Text o(out, sizeof out); o.raw("{\"op\":2,\"d\":{\"token\":\"Bearer ").raw(account.access).raw("\",\"intents\":0,\"compress\":false,\"properties\":{\"os\":\"Xbox 360\",\"browser\":\"Jupiter\",\"device\":\"Xbox 360\"}"); o.raw("}}"); if (!say(o)) break; if (start) host::mark("signing in");
        }
        if (beat && fresh) { fresh = false; if (ws.acked) beat = t; }                    // the network was away: is the connection still there?
        if (beat && !ws.acked && t - asked > 12000) { host::logf("gateway: no answer\n"); break; }
        if (beat && t >= beat) { ws.acked = false; asked = t; Text o(out, 64); o.raw("{\"op\":1,\"d\":"); if (ws.seq) o.number(ws.seq); else o.raw("null"); o.raw("}"); if (!say(o)) break; beat = t + ws.beatEvery; }
        if (ws.ready && first) { first = false; if (strcmp(account.name, ws.user)) { copy(account.name, ws.user, sizeof account.name); saveAccount(); } copy(shared.account, account.name, sizeof shared.account); status(PRESENCE_ONLINE, ""); if (start) { once = true; host::mark("signed in"); } }
        if (halted()) { host::hurry(true); if (ws.ready) { Text o(out, sizeof out); o.raw("{\"op\":3,\"d\":{\"since\":0,\"activities\":[],\"status\":\"online\",\"afk\":false}}"); say(o); } frame(8, "\x03\xE8", 2); result = 1; break; }
        if (ws.ready && (!told || t - told > (soon ? 100u : 900u) || (shared.turn != seen && !(shared.turn & 1))))
        {
            static Now w; host::hurry(w.ours); if (w.ours && !unsaid) quick = true; else if (!w.ours) quick = false; static u64 held, since; seen = shared.turn; soon = true; static u32 heldKind; static char heldName[260]; look(w); if (w.s.kind != heldKind || strcmp(w.s.name, heldName)) { held = 0; since = now(); heldKind = w.s.kind; copy(heldName, w.s.name, sizeof heldName); } patient = !held || now() - held < 8000; u64 start, end; char said[260]; Text a(text, sizeof text); build(w, a, start, end, said, sizeof said); if (gate.over) continue; told = now(); if (!waits) held = 0; else if (patient) { if (!held) held = told; continue; }   // the title and its picture go out together, but nobody waits longer than 8 s for the picture
            // Discord allows five changes in 20 s. Small ones come every 5 s, another song at once; the last of the five is kept for what matters: another game, or its details
            static char nameWas[260]; static u64 sent[5]; static int turn; static u32 kindWas, titleWas; static bool knownWas; const bool known = game.known && game.title == w.s.title, big = unsaid || w.s.kind != kindWas || w.s.title != titleWas || known != knownWas; const u64 newest = sent[(turn + 4) % 5], oldest = sent[turn], fourth = sent[(turn + 1) % 5]; const bool other = strcmp(nameWas, w.s.name) && (!fourth || told - fourth >= 20500);
            if ((oldest && told - oldest < 20500) || (!big && !other && newest && told - newest < 5000)) continue; soon = false;
            const u64 off = start > lastStart ? start - lastStart : lastStart - start; if (strcmp(text, last) || !start != !lastStart || off > 2500 || !end != !lastEnd || unsaid)
            {
                Text o(out, sizeof out); o.raw("{\"op\":3,\"d\":{\"since\":0,\"activities\":["); if (a.n) { o.raw(text); if (start) { o.raw(",\"timestamps\":{\"start\":").number(start); if (end) o.raw(",\"end\":").number(end); o.raw("}"); } o.raw("}"); } o.raw("],\"status\":\"online\",\"afk\":false}}");
                if (!say(o)) break; if (start && unsaid) host::mark("shown"); unsaid = false; sent[turn] = now(); turn = (turn + 1) % 5; kindWas = w.s.kind; titleWas = w.s.title; knownWas = known; strcpy(last, text); lastStart = start; lastEnd = end; if (strcmp(nameWas, w.s.name)) host::logf("new after %u ms\n", (u32)(now() - since)); copy(nameWas, w.s.name, sizeof nameWas); copy(shared.shown, said, sizeof shared.shown); shared.change++; host::logf("shown: %s\n", said);
            }
        }
        if (ws.ready && !unsaid && tidy < 2 && now() - begin > (tidy ? 30000u : 4000u)) { if (tidy++) again(); keep(); } if (ws.ready && !soon && now() >= next) { warm(); next = ahead(); }
        if (!k) host::wait(gate.s, ws.ready ? 200 : nap());
    }
    if (result == -1) { past(name)->ip = 0; past(name)->keys.session_id_len = 0; } shut(gate); shared.shown[0] = 0; host::logf("gateway: end %d\n", result); return result;
}
static void run()
{
    prepare(); gate.s = side.s = -1; loadAccount(); recall(); copy(shared.account, account.name, sizeof shared.account); int bad = 0; u64 since = 0;
    while (!stop)
    {
        if (closing)                                                                     // said goodbye. Should the console stay on after all: go on once something moves again
        {
            status(PRESENCE_OFF, ""); static u32 since, id; static long beat; u32 t; char f[260]; host::title(t, f, sizeof f); if (since != closing) { since = closing; id = t; beat = shared.beat; }
            if ((int)(host::ticks() - closing) > 20000 && (t != id || shared.beat != beat)) closing = 0; host::wait(-1, 100); continue;
        }
        const long order = shared.order; if (order == PRESENCE_LINK && shared.on && !host::online()) { status(PRESENCE_ASKING, ""); host::wait(-1, 300); continue; }
        if (order) { shared.order = 0; if (order == PRESENCE_LINK && shared.on) { bad = 0; link(); } else if (order == PRESENCE_UNLINK) unlink(); continue; }
        if (!shared.on) { status(PRESENCE_OFF, ""); host::wait(-1, 300); continue; } if (!account.refresh[0]) { if (shared.status != PRESENCE_UNLINKED) status(PRESENCE_UNLINKED, shared.status == PRESENCE_OFF ? "" : shared.problem); host::wait(-1, 300); continue; }
        if (!host::online()) { status(PRESENCE_CONNECTING, ""); host::wait(-1, quick ? 5 : 100); continue; } if (!since) since = now();
        if (shared.status != PRESENCE_WAITING) status(PRESENCE_CONNECTING, ""); bool renew = wall() && account.until < wall() + 86400000; int r = 0; if (!renew) { const u64 t = now(); r = session(); if (r == 1) { bad = 0; continue; } renew = r == 4004; if (now() - t > 120000) bad = 0; }
        if (renew) { const int k = refresh(); if (k > 0 && bad < 3) { bad++; continue; } if (k < 0) { forget(); status(PRESENCE_UNLINKED, "Discord has ended the link"); continue; } }
        if (r == 4010 || (r >= 4012 && r <= 4014)) { status(PRESENCE_WAITING, "Discord does not take this version of Jupiter"); pause(3600000); continue; }
        status(PRESENCE_WAITING, "Discord cannot be reached"); if (bad < 7) bad++; fresh = false; const u64 again = now() + (r == -1 && now() - since < 20000 && quick ? 200 : 2500 << bad);   // the address has only just come: the way out may take a moment more
        while (now() < again && !halted() && !fresh) host::wait(-1, 100); if (fresh) bad = 0;
    }
}
}
