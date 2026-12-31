// The connection to the server: TLS (BearSSL), HTTP, JSON. Nothing of the console in here: Navidrome.cpp and the test on a PC (test/pc.cpp) give the functions in "namespace host".
#pragma once
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "bearssl.h"
#include "../../presence/roots.inl"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64; typedef long long s64;
#define AGENT "Jupiter/1.5"

namespace host                                                                           // any thread may call all of these
{
int open(const char* name, int port);                                                    // -1: no connection. Sockets do not block
void close(int s); int read(int s, void* to, int n); int write(int s, const void* from, int n);   // 0: not now, -1: over
void wait(int s, int ms);                                                                // until there is something to read, or ms are over
u32 ticks(); void random(void* to, int n); void sleep(int ms); void logf(const char* format, ...);   // never a password, a token or an address with one
void* big(size_t n); void toss(void* p);                                                 // memory, zeroed; NULL when there is none
struct Lock { u64 room[8]; void make(); void enter(); void leave(); };
bool thread(void (*run)(void*), void* user);
}

namespace nav
{
static volatile long halt;                                                               // the plugin stops: everything that waits looks here
struct Held { host::Lock& l; Held(host::Lock& x) : l(x) { l.enter(); } ~Held() { l.leave(); } private: Held& operator=(const Held&); };
static void copy(char* to, const char* from, int size) { int n = 0; while (n < size - 1 && from[n]) { to[n] = from[n]; n++; } while (n && from[n] && ((u8)from[n] & 0xC0) == 0x80) n--; to[n] = 0; }   // never half a letter
static bool since(u32 t, u32 ms) { return host::ticks() - t >= ms; }

// ---- text
struct Text
{
    char* at; int n, cap; bool full;
    Text(char* to, int size) : at(to), n(0), cap(size), full(false) { to[0] = 0; }
    Text& raw(const char* s, int k = -1) { if (k < 0) k = (int)strlen(s); if (n + k >= cap) { full = true; return *this; } memcpy(at + n, s, k); n += k; at[n] = 0; return *this; }
    Text& number(u64 v) { char t[24]; int i = 24; do t[--i] = (char)('0' + v % 10); while (v /= 10); return raw(t + i, 24 - i); }
    Text& hex(const u8* p, int k) { while (k--) { const char h[2] = { "0123456789abcdef"[*p >> 4], "0123456789abcdef"[*p & 15] }; raw(h, 2); p++; } return *this; }
    Text& form(const char* s) { for (; *s; s++) { if ((u8)((*s | 32) - 'a') < 26 || (u8)(*s - '0') < 10 || *s == '-' || *s == '.' || *s == '_') raw(s, 1); else { const char h[3] = { '%', "0123456789ABCDEF"[(u8)*s >> 4], "0123456789ABCDEF"[*s & 15] }; raw(h, 3); } } return *this; }
};

// ---- JSON as it comes in, of any length: every value is handed on with its path ("a.user.name"; the parts of a list have the list's path and "[]"), and so is the end of every object
struct Json
{
    typedef void (*On)(void* user, const char* path, const char* value); On on; void* user;   // value NULL: the object at this path is complete
    char path[160], value[2048]; int mark[24], depth, pathN, n, uni; u8 list[24]; u32 code, high; bool in, esc, key, bare;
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
                if (uni) { code = code << 4 | ((c <= '9' ? c - '0' : (c | 32) - 'a' + 10) & 15); if (!--uni) { if (code >= 0xD800 && code < 0xDC00) high = code; else { letter(high && code >= 0xDC00 && code < 0xE000 ? 0x10000 + ((high - 0xD800) << 10) + (code - 0xDC00) : code); high = 0; } } }
                else if (esc) { esc = false; if (c == 'u') { uni = 4; code = 0; } else add(c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c); }
                else if (c == '\\') esc = true; else if (c == '"') { in = false; if (key) { value[n] = 0; name(value); n = 0; } else done(); } else add(c);
                continue;
            }
            if (bare && (c == ',' || c == '}' || c == ']' || (u8)c <= ' ')) { bare = false; done(); }
            switch (c)
            {
            case '"': in = true; n = 0; break;
            case '{': case '[': if (c == '[' && pathN < (int)sizeof path - 3) { path[pathN++] = '['; path[pathN++] = ']'; path[pathN] = 0; } depth++; if (depth < 24) { mark[depth] = pathN; list[depth] = c == '['; } key = c == '{'; break;
            case '}': case ']': if (c == '}') { cut(); on(user, path, NULL); } if (depth) depth--; key = false; cut(); break;
            case ':': key = false; break;
            case ',': key = depth < 24 && !list[depth]; break;
            default: if ((u8)c > ' ') { if (!bare) { bare = true; n = 0; } add(c); }
            }
        }
    }
};

// ---- where the server is
struct Place { bool tls, pinned; int port; char name[128], base[128]; u8 pin[32]; };       // base: what stands before /rest, "" or "/music". pin: the certificate the user trusts by hand
static bool local(const char* n)                                                         // an address of the home network
{
    int a = -1, b = -1; if (sscanf(n, "%d.%d.", &a, &b) == 2) return a == 10 || a == 127 || a == 192 && b == 168 || a == 172 && b >= 16 && b < 32 || a == 169 && b == 254; const char* d = strrchr(n, '.'); return !d || !strcmp(d, ".local") || !strcmp(d, ".lan") || !strcmp(d, ".home");
}
static int places(const char* s, Place* to)                                              // what the user typed, as the addresses to try, the best first. At most 3; 0: that is no address
{
    while (*s == ' ') s++; int way = 0; if (!strncmp(s, "http://", 7)) { way = 1; s += 7; } else if (!strncmp(s, "https://", 8)) { way = 2; s += 8; } Place p; memset(&p, 0, sizeof p); int n = 0; while (s[n] && s[n] != ':' && s[n] != '/' && s[n] != ' ') n++; if (!n || n > 127) return 0; memcpy(p.name, s, n); s += n;
    for (const char* c = p.name; *c; c++) if (!((u8)((*c | 32) - 'a') < 26 || (u8)(*c - '0') < 10 || *c == '-' || *c == '.' || *c == '_')) return 0; if (*s == ':') { p.port = atoi(++s); while ((u8)(*s - '0') < 10) s++; if (p.port < 1 || p.port > 65535) return 0; }
    if (*s && *s != '/' && *s != ' ') return 0; n = 0; while (s[n] && s[n] != ' ' && s[n] != '?' && s[n] != '#' && n < 127) n++; memcpy(p.base, s, n); while (n && p.base[n - 1] == '/') n--; p.base[n] = 0; if (n >= 4 && !strcmp(p.base + n - 4, "/app")) p.base[n - 4] = 0;   // the address of its pages in a browser
    int k = 0; if (way) { p.tls = way == 2; if (!p.port) p.port = p.tls ? 443 : 80; to[k++] = p; if (way == 1 && p.port == 80 && local(p.name)) { p.port = 4533; to[k++] = p; } return k; }
    if (p.port) { p.tls = p.port == 443 || p.port == 8443; to[k++] = p; p.tls = !p.tls; to[k++] = p; return k; }
    if (local(p.name)) { p.port = 4533; to[k++] = p; p.port = 80; to[k++] = p; p.tls = true; p.port = 443; to[k++] = p; } else { p.tls = true; p.port = 443; to[k++] = p; p.tls = false; p.port = 4533; to[k++] = p; p.port = 80; to[k++] = p; } return k;
}
static void shown(const Place& p, char* to, int cap) { Text t(to, cap); if (p.tls) t.raw("https://"); t.raw(p.name); if (p.port != (p.tls ? 443 : 80)) t.raw(":").number(p.port); t.raw(p.base); }

// ---- a connection, with or without TLS
// Certificates: the usual authorities, or the very certificate the user said yes to. Their dates do not count, for the console's clock is no help
struct Judge { const br_x509_class* vtable; br_x509_minimal_context usual; br_x509_decoder_context first; br_sha256_context sum; u8 hash[32], pin[32]; bool pinned, trusted; int cert, why; };
static void judgeStart(const br_x509_class** c, const char* name) { Judge& j = *(Judge*)c; j.cert = -1; j.why = 0; j.trusted = false; j.usual.vtable->start_chain(&j.usual.vtable, name); }
static void judgeCert(const br_x509_class** c, uint32_t n) { Judge& j = *(Judge*)c; j.cert++; if (!j.cert) { br_x509_decoder_init(&j.first, NULL, NULL); br_sha256_init(&j.sum); } j.usual.vtable->start_cert(&j.usual.vtable, n); }
static void judgeMore(const br_x509_class** c, const unsigned char* p, size_t n) { Judge& j = *(Judge*)c; if (!j.cert) { br_x509_decoder_push(&j.first, p, n); br_sha256_update(&j.sum, p, n); } j.usual.vtable->append(&j.usual.vtable, p, n); }
static void judgeCertEnd(const br_x509_class** c) { Judge& j = *(Judge*)c; if (!j.cert) br_sha256_out(&j.sum, j.hash); j.usual.vtable->end_cert(&j.usual.vtable); }
static unsigned judgeEnd(const br_x509_class** c) { Judge& j = *(Judge*)c; j.why = j.usual.vtable->end_chain(&j.usual.vtable); if (j.why && j.pinned && j.cert >= 0 && !memcmp(j.pin, j.hash, 32) && br_x509_decoder_get_pkey(&j.first)) { j.trusted = true; return 0; } return j.why; }
static const br_x509_pkey* judgeKey(const br_x509_class* const* c, unsigned* use) { Judge& j = *(Judge*)c; if (!j.trusted) return j.usual.vtable->get_pkey(&j.usual.vtable, use); if (use) *use = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN; return br_x509_decoder_get_pkey(&j.first); }
static const br_x509_class kJudge = { sizeof(Judge), judgeStart, judgeCert, judgeMore, judgeCertEnd, judgeEnd, judgeKey };
static int anyTime(void*, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }
static br_x509_trust_anchor anchors[sizeof kRoots / sizeof *kRoots]; static host::Lock tlsDoor; static br_ssl_session_parameters session; static bool haveSession; static Place sessionOf;   // the last session: the next connection to the same server begins faster
static void prepare()                                                                    // once
{
    tlsDoor.make(); haveSession = false; for (unsigned i = 0; i < sizeof kRoots / sizeof *kRoots; i++)
    {
        const Root& r = kRoots[i]; br_x509_trust_anchor& a = anchors[i]; a.dn.data = (u8*)r.name; a.dn.len = r.nameSize; a.flags = BR_X509_TA_CA;
        if (r.curve) { a.pkey.key_type = BR_KEYTYPE_EC; a.pkey.key.ec.curve = r.curve; a.pkey.key.ec.q = (u8*)r.key; a.pkey.key.ec.qlen = r.keySize; }
        else { a.pkey.key_type = BR_KEYTYPE_RSA; a.pkey.key.rsa.n = (u8*)r.key; a.pkey.key.rsa.nlen = r.keySize; a.pkey.key.rsa.e = (u8*)r.e; a.pkey.key.rsa.elen = r.eSize; }
    }
}
struct Link { int s, error; bool tls, over, kept; Place to; br_ssl_client_context c; Judge x; u8 in[BR_SSL_BUFSIZE_INPUT], out[BR_SSL_BUFSIZE_OUTPUT]; };
static void shut(Link& l) { if (l.s != -1) host::close(l.s); l.s = -1; l.over = true; }
static bool open(Link& l, const Place& p)
{
    l.tls = p.tls; l.over = l.kept = false; l.error = 0; l.to = p; l.x.cert = -1; l.x.why = 0; l.s = host::open(p.name, p.port); if (l.s == -1) { l.over = true; return false; } if (!l.tls) return true;
    static const uint16_t suites[] = { BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384 };
    br_ssl_client_init_full(&l.c, &l.x.usual, anchors, sizeof anchors / sizeof *anchors); br_ssl_engine_set_versions(&l.c.eng, BR_TLS12, BR_TLS12); br_ssl_engine_set_suites(&l.c.eng, suites, 6); br_x509_minimal_set_time_callback(&l.x.usual, NULL, anyTime);
    l.x.vtable = &kJudge; l.x.pinned = p.pinned; memcpy(l.x.pin, p.pin, 32); br_ssl_engine_set_x509(&l.c.eng, &l.x.vtable); br_ssl_engine_set_buffers_bidi(&l.c.eng, l.in, sizeof l.in, l.out, sizeof l.out);
    u8 seed[32]; host::random(seed, sizeof seed); br_ssl_engine_inject_entropy(&l.c.eng, seed, sizeof seed); bool again = false; { Held h(tlsDoor); if (haveSession && !memcmp(&sessionOf, &p, sizeof p)) { br_ssl_engine_set_session_parameters(&l.c.eng, &session); again = true; } }
    if (br_ssl_client_reset(&l.c, p.name, again)) return true; shut(l); return false;
}
static bool move(Link& l)                                                                // what can be sent and received now; true = something was
{
    bool did = false; br_ssl_engine_context* e = &l.c.eng; size_t n; u8* b;
    if ((b = br_ssl_engine_sendrec_buf(e, &n)) != NULL) { const int k = host::write(l.s, b, (int)n); if (k < 0) l.over = true; else if (k) { br_ssl_engine_sendrec_ack(e, k); did = true; } }
    if (!l.over && (b = br_ssl_engine_recvrec_buf(e, &n)) != NULL) { const int k = host::read(l.s, b, (int)n); if (k < 0) l.over = true; else if (k) { br_ssl_engine_recvrec_ack(e, k); did = true; } }
    const unsigned state = br_ssl_engine_current_state(e); if (state == BR_SSL_CLOSED) { const int why = br_ssl_engine_last_error(e); if (why && !l.error) { l.error = why; host::logf("TLS error %d", why); Held h(tlsDoor); haveSession = false; } l.over = true; }
    else if (!l.kept && state & BR_SSL_SENDAPP) { l.kept = true; Held h(tlsDoor); br_ssl_engine_get_session_parameters(e, &session); sessionOf = l.to; haveSession = true; } return did;
}
struct Tick { bool (*go)(void*); void* user; Tick(bool (*g)(void*) = NULL, void* u = NULL) : go(g), user(u) {} };   // called while a request waits; false = give up
static bool stopped(Tick t) { return halt || t.go && !t.go(t.user); }
static bool send(Link& l, const char* p, int k, Tick tick)
{
    const u32 t = host::ticks(); if (l.s == -1) return false;
    while (k > 0)
    {
        if (since(t, 15000) || l.over || stopped(tick)) return false; int did = 0;
        if (l.tls) { size_t n; u8* b = br_ssl_engine_sendapp_buf(&l.c.eng, &n); if (b) { did = (int)n < k ? (int)n : k; memcpy(b, p, did); br_ssl_engine_sendapp_ack(&l.c.eng, did); br_ssl_engine_flush(&l.c.eng, 0); } }
        else { did = host::write(l.s, p, k); if (did < 0) { l.over = true; return false; } }
        p += did; k -= did; if (l.tls && move(l)) continue; if (!did) host::wait(l.s, 20);
    }
    while (l.tls && (br_ssl_engine_current_state(&l.c.eng) & BR_SSL_SENDREC)) { if (since(t, 15000) || l.over || stopped(tick)) return false; if (!move(l)) host::sleep(5); } return true;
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

// ---- HTTP: one request, its answer in pieces
static volatile long clockSet; static u32 clockTicks; static u64 clockWall;                // ms since 1970 at clockTicks, told by the server: the console's own clock is often wrong
static u64 wall() { return clockSet ? clockWall + (host::ticks() - clockTicks) : 0; }       // 0 = not known yet
static void date(const char* s)                                                          // "Wed, 30 Dec 2026 21:01:41 GMT"
{
    if (strlen(s) < 25) return; static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; int m = 0; while (m < 12 && memcmp(months + m * 3, s + 8, 3)) m++; if (m == 12) return; const int d = atoi(s + 5), y0 = atoi(s + 12), h = atoi(s + 17), min = atoi(s + 20), sec = atoi(s + 23); if (y0 < 2024 || y0 > 2200 || d < 1 || d > 31) return;
    const int y = y0 - (m < 2), mm = (m + 10) % 12; const u64 days = (u64)365 * y + y / 4 - y / 100 + y / 400 + (mm * 306 + 5) / 10 + d - 1 - 719468; Held l(tlsDoor); clockWall = ((days * 24 + h) * 60 + min) * 60000 + sec * 1000; clockTicks = host::ticks(); clockSet = 1;
}
static bool same(const char* line, const char* name) { for (; *name; line++, name++) if ((u8)(*line - 'A') < 26 ? (*line | 32) != *name : *line != *name) return false; return true; }   // name in small letters
struct Http
{
    Link l; int status; bool chunked, json, whole; s64 length, from, total, got; char location[512];   // length: of this answer, -1 = not told; from, total: of the piece that was asked for and the whole thing, total -1 = not told; whole: everything came
    char line[600]; int n; bool headed; int left, size, phase; char in[16384]; int at, have;
    bool start(const Place& p, const char* path, s64 first, s64 last, Tick tick, u32 ms)       // path with everything behind the server's name. first -1: all of it; -2: the last so many bytes. false: no answer
    {
        status = n = left = size = phase = at = have = 0; chunked = json = whole = headed = false; length = total = -1; from = got = 0; location[0] = 0; const u32 t = host::ticks(); char* out = (char*)malloc(4096); if (!out) return false; Text q(out, 4096); q.raw("GET ").raw(path).raw(" HTTP/1.1\r\nHost: ").raw(p.name); if (p.port != (p.tls ? 443 : 80)) q.raw(":").number(p.port);
        q.raw("\r\nUser-Agent: " AGENT "\r\nAccept: */*\r\nConnection: close\r\n"); if (first != -1) { q.raw("Range: bytes="); if (first >= 0) q.number(first); q.raw("-"); if (last >= 0) q.number(last); q.raw("\r\n"); } q.raw("\r\n"); const bool sent = !q.full && open(l, p) && send(l, out, q.n, tick); free(out); if (!sent) { end(); return false; }
        while (!headed) { if (since(t, ms) || stopped(tick)) { end(); return false; } const int k = receive(l, in, sizeof in); if (k < 0) { end(); return false; } if (!k) { host::wait(l.s, 30); continue; } have = k; for (at = 0; at < have && !headed;) head(in[at++]); }
        if (length == 0 && !chunked || status == 204 || status == 304) whole = true; return true;
    }
    void head(char c)
    {
        if (c != '\n') { if (c != '\r' && n < (int)sizeof line - 1) line[n++] = c; return; } line[n] = 0; if (!n) { if (status) headed = true; return; }
        if (!status) { const char* p = strchr(line, ' '); status = p && strlen(p) > 3 ? atoi(p + 1) : 999; if (status == 100) status = 0; }
        else if (same(line, "date: ")) date(line + 6); else if (same(line, "transfer-encoding: chunked")) chunked = true; else if (same(line, "content-type: application/json")) json = true; else if (same(line, "location: ")) copy(location, line + 10, sizeof location);
        else if (same(line, "content-length: ")) length = big(line + 16); else if (same(line, "content-range: bytes ")) { from = big(line + 21); const char* s = strchr(line, '/'); if (s && s[1] != '*') total = big(s + 1); } n = 0;
    }
    static s64 big(const char* s) { s64 v = 0; while (*s == ' ') s++; for (int i = 0; (u8)(*s - '0') < 10 && i < 17; i++) v = v * 10 + *s++ - '0'; return v; }
    int read(void* to, int k)                                                            // 0: nothing now, -1: over; then "whole" says whether something is missing
    {
        if (whole) return -1; if (at >= have) { const int r = receive(l, in, sizeof in); if (r <= 0) { if (r < 0 && !chunked && length < 0) whole = true; return r; } at = 0; have = r; } if (!chunked) { const int d = have - at < k ? have - at : k; memcpy(to, in + at, d); at += d; got += d; if (length >= 0 && got >= length) whole = true; return d; }
        while (at < have)                                                                 // phases of a piece: its size, the rest of that line, its content, the line's end behind it
        {
            if (phase == 2) { int d = left < have - at ? left : have - at; if (d > k) d = k; memcpy(to, in + at, d); at += d; got += d; if (!(left -= d)) phase = 3; return d; } const char c = in[at++];
            if (phase == 3) { if (c == '\n') { phase = 0; size = 0; } } else if (c == '\n') { left = size; phase = 2; if (!size) { whole = true; return -1; } } else if (c == ';' || c == '\r') phase = 1; else if (!phase) size = size << 4 | ((c <= '9' ? c - '0' : (c | 32) - 'a' + 10) & 15);
        }
        return 0;
    }
    void end() { shut(l); }
};
static Http* newHttp() { Http* h = (Http*)host::big(sizeof(Http)); if (h) h->l.s = -1; return h; }
static void drop(Http* h) { if (h) { h->end(); host::toss(h); } }
}
