// Media servers on the home network (UPnP, also called DLNA): Windows media sharing, a NAS, a router with a disk. Finding and describing them is
// done by the console's own UPnP calls, the ones the stock dashboard uses; the lists come over plain HTTP. Worker thread only, except fetch().
#pragma once
#include <winsockx.h>
namespace media_net
{
// As in the console's own type library, checked against dash.xex and xam.xex 17559
struct UpnpDevice { CHAR uuid[128]; struct sockaddr_in host; CHAR path[256]; DWORD updated; };
struct UpnpService; struct UpnpDescription { CHAR uuid[128], type[128], name[65], maker[65], makerUrl[256], model[33], modelText[129], modelNumber[33], modelUrl[256], serial[65], upc[13]; UpnpDescription *parent, *next, *child; UpnpService* service; };
struct UpnpService { CHAR type[128], id[129]; WORD describePort; CHAR describeUrl[256]; WORD controlPort; CHAR controlUrl[256]; WORD eventPort; CHAR eventUrl[256]; UpnpDescription* owner; UpnpService* next; };
C_ASSERT(sizeof(UpnpDevice) == 404); C_ASSERT(sizeof(UpnpDescription) == 1188); C_ASSERT(sizeof(UpnpService) == 1040);
enum { TITLE = 1, MAX_SERVERS = 12, PAGE_ITEMS = 200, LIMIT = 4 << 20 };
struct Server { char name[65], url[256]; IN_ADDR ip; WORD port; }; static Server server[MAX_SERVERS]; static int serverCount; static bool searched; static DWORD searchedAt;

static CRITICAL_SECTION startDoor;                                                       // made in tab_media.h's load(): plugins ask from their own threads
static bool ready()                                                                      // starts the network once; false = no address
{
    static bool on; EnterCriticalSection(&startDoor); if (!on) { XNetStartupParams p; ZeroMemory(&p, sizeof p); p.cfgSizeOfStruct = sizeof p; p.cfgFlags = XNET_STARTUP_BYPASS_SECURITY; int e = XNetStartup(&p); WSADATA w; const int e2 = WSAStartup(MAKEWORD(2, 2), &w); sys::logf("media: network start %d, %d\n", e, e2); on = !e2; } LeaveCriticalSection(&startDoor);   // plain connections on the home network, as every server on it expects
    if (!on) return false; XNADDR a; for (int i = 0; i < 60; i++) { ZeroMemory(&a, sizeof a); const DWORD s = XNetGetTitleXnAddr(&a); if (s != XNET_GET_XNADDR_PENDING) return a.ina.s_addr != 0 && !(s & XNET_GET_XNADDR_NONE); Sleep(50); } return false;
}
static bool waitFor(SOCKET s, bool write, DWORD ms) { fd_set f, e; FD_ZERO(&f); FD_SET(s, &f); FD_ZERO(&e); FD_SET(s, &e); timeval t = { ms / 1000, (ms % 1000) * 1000 }; return select(0, write ? NULL : &f, write ? &f : NULL, &e, &t) > 0 && FD_ISSET(s, &f); }
// One request, the whole answer in memory (from media_image::big, one 0 behind it). NULL on any failure.
static char* http(IN_ADDR ip, WORD port, const char* head, const char* body, DWORD limit, DWORD& size)
{
    size = 0; SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return NULL; BOOL open = TRUE; setsockopt(s, SOL_SOCKET, 0x5801, (char*)&open, sizeof open); u_long on = 1; ioctlsocket(s, FIONBIO, &on);   // 0x5801: this socket talks to ordinary computers
    sockaddr_in a; ZeroMemory(&a, sizeof a); a.sin_family = AF_INET; a.sin_addr = ip; a.sin_port = port; char* b = NULL; DWORD cap = 0, n = 0; bool ok = false;
    if ((!connect(s, (sockaddr*)&a, sizeof a) || WSAGetLastError() == WSAEWOULDBLOCK) && waitFor(s, true, 4000))
    {
        ok = true; for (int part = 0; part < 2 && ok; part++) { const char* p = part ? body : head; int left = p ? (int)strlen(p) : 0; while (left > 0 && ok) { const int k = send(s, p, left, 0); if (k > 0) { p += k; left -= k; } else ok = WSAGetLastError() == WSAEWOULDBLOCK && waitFor(s, true, 4000); } }
        DWORD want = 0xffffffff; while (ok && n < want)
        {
            if (n + 16385 > cap) { const DWORD c = cap ? cap * 2 : 65536; char* t = c > limit * 2 + 65536 ? NULL : (char*)media_image::big(c); if (!t) { ok = false; break; } if (n) memcpy(t, b, n); media_image::toss(b); b = t; cap = c; }
            const int k = recv(s, b + n, min(16384, (int)(cap - n - 1)), 0); if (k == 0) break; if (k < 0) { if (WSAGetLastError() != WSAEWOULDBLOCK || !waitFor(s, false, 8000)) { ok = WSAGetLastError() == WSAECONNRESET && n > 0; break; } continue; } n += k; b[n] = 0;
            if (want == 0xffffffff) { const char* e = strstr(b, "\r\n\r\n"); if (e) { for (const char* h = b; h < e; h++) if (*h == '\n' && !_strnicmp(h + 1, "Content-Length:", 15)) { want = (DWORD)(e + 4 - b) + atoi(h + 16); if (want > limit) ok = false; } if (want == 0xffffffff) want = limit; } }
        }
    }
    closesocket(s); if (!ok || !b) { media_image::toss(b); return NULL; } char* e = strstr(b, "\r\n\r\n"); if (!e || strncmp(b, "HTTP/1.", 7) || atoi(b + 9) / 100 != 2) { sys::logf("media: server answered %.30s\n", b); media_image::toss(b); return NULL; }
    bool chunks = false; for (char* h = b; h < e; h++) if (*h == '\n' && !_strnicmp(h + 1, "Transfer-Encoding: chunked", 26)) chunks = true; e += 4; DWORD len = (DWORD)(b + n - e); if (chunks) { char *r = e, *w = b, *z = b + n; while (r < z) { const DWORD k = strtoul(r, &r, 16); while (r < z && *r != '\n') r++; r++; if (!k || r + k > z) break; memmove(w, r, k); w += k; r += k + 2; } len = (DWORD)(w - b); } else memmove(b, e, len); b[len] = 0; size = len; return b;
}
static bool split(const char* url, IN_ADDR& ip, WORD& port, const char*& path)           // http://1.2.3.4:80/x
{
    if (_strnicmp(url, "http://", 7)) return false; char h[64]; const char* p = url + 7; int n = 0; while (*p && *p != '/' && *p != ':' && n < 63) h[n++] = *p++; h[n] = 0; port = 80; if (*p == ':') port = (WORD)atoi(++p); while (*p && *p != '/') p++; path = *p ? p : "/"; ip.s_addr = inet_addr(h); port = htons(port); return ip.s_addr != INADDR_NONE;
}
static BYTE* fetch(const char* url, DWORD& size)                                         // for pictures; any thread
{
    IN_ADDR ip; WORD port; const char* path; if (!split(url, ip, port, path)) return NULL; char h[700]; if (_snprintf_s(h, sizeof h, _TRUNCATE, "GET %s HTTP/1.0\r\nHost: %u.%u.%u.%u:%u\r\nConnection: close\r\n\r\n", path, ip.S_un.S_un_b.s_b1, ip.S_un.S_un_b.s_b2, ip.S_un.S_un_b.s_b3, ip.S_un.S_un_b.s_b4, ntohs(port)) < 0) return NULL; return (BYTE*)http(ip, port, h, NULL, 24 << 20, size);
}

#define UPNP(ordinal, args, name) XAM_PROC(ordinal, DWORD, args, name)
static bool find()                                                                       // about three seconds
{
    serverCount = 0; if (!ready()) return false; UPNP(251, (DWORD), startup); UPNP(253, (DWORD, const CHAR*, DWORD, DWORD, DWORD, HANDLE, DWORD, HANDLE*), searchCreate); UPNP(254, (DWORD, HANDLE, UpnpDevice*, DWORD*), searchGet); UPNP(255, (DWORD, UpnpDevice*, DWORD, DWORD, HANDLE, HANDLE*), describeCreate); UPNP(256, (DWORD, HANDLE, UpnpDescription**, DWORD*, UpnpService**, DWORD*), describeGet); UPNP(263, (DWORD, HANDLE, DWORD), work); UPNP(264, (DWORD, HANDLE), closeHandle);
    if (!startup || !searchCreate || !searchGet || !describeCreate || !describeGet || !work || !closeHandle) return false; static bool on; if (!on) { const DWORD e = startup(TITLE); if ((LONG)e < 0) { sys::logf("media: upnp start %08x\n", e); return false; } on = true; }
    HANDLE h = NULL; DWORD e = searchCreate(TITLE, "urn:schemas-upnp-org:service:ContentDirectory:1", MAX_SERVERS, 0, 0, NULL, 0, &h); if (e) { sys::logf("media: upnp search %08x\n", e); return false; } static UpnpDevice dev_[MAX_SERVERS]; DWORD n = 0; const DWORD t = GetTickCount();
    while (GetTickCount() - t < 3200) { if (!shell::progress("Looking for media servers", (GetTickCount() - t) / 3200.0f)) break; work(TITLE, h, 100); Sleep(20); DWORD k = MAX_SERVERS; e = searchGet(TITLE, h, dev_, &k); if (!e) n = min(k, (DWORD)MAX_SERVERS); } closeHandle(TITLE, h); sys::logf("media: %u media servers answered\n", n);
    for (DWORD i = 0; i < n && !shell::work.cancel; i++)
    {
        HANDLE d = NULL; if (describeCreate(TITLE, &dev_[i], 5, 15, NULL, &d)) continue; const DWORD s = GetTickCount(); for (;;) { const DWORD w = work(TITLE, d, 100); UpnpDescription* a = NULL; UpnpService* v = NULL; DWORD na = 0, nv = 0; const DWORD g = describeGet(TITLE, d, &a, &na, &v, &nv);
            if (!g && na) { for (DWORD k = 0; k < nv; k++) if (!strcmp(v[k].type, "urn:schemas-upnp-org:service:ContentDirectory:1") && serverCount < MAX_SERVERS) { Server& z = server[serverCount++]; const char* nm = v[k].owner ? v[k].owner->name : a[0].name; media_files::tagText(z.name, sizeof z.name, (const BYTE*)nm, strlen(nm), 3); strcpy_s(z.url, v[k].controlUrl); z.ip = dev_[i].host.sin_addr; z.port = htons(v[k].controlPort); } break; }
            if ((LONG)w < 0 || GetTickCount() - s > 4000) { sys::logf("media: server not described, %08x %08x\n", w, g); break; } Sleep(20); } closeHandle(TITLE, d);
    }
    shell::progressEnd(); searched = true; searchedAt = GetTickCount(); return true;
}

// ---- lists
struct Item { const char *id, *url; char title[128]; int kind; DWORD seconds; };          // kind 0 = folder; id and url point into the text
struct Shelf { char* text; Item item[PAGE_ITEMS]; int n; DWORD total; bool ok; }; static Shelf* shelf[shell::MAX_DEPTH];
static char* unescape(char* s)                                                           // &lt; and friends, in place
{
    static const struct { const char* e; char c; } t[] = { { "&lt;", '<' }, { "&gt;", '>' }, { "&amp;", '&' }, { "&quot;", '"' }, { "&apos;", '\'' } }; char *r = s, *w = s;
    while (*r) { if (*r == '&') { int i = 0; for (; i < 5; i++) if (!strncmp(r, t[i].e, strlen(t[i].e))) { *w++ = t[i].c; r += strlen(t[i].e); break; } if (i < 5) continue; if (r[1] == '#') { char* e; const DWORD v = r[2] == 'x' ? strtoul(r + 3, &e, 16) : strtoul(r + 2, &e, 10); if (*e == ';') { int n = 0; letters::write(w, n, 8, v); w += n; r = e + 1; continue; } } } *w++ = *r++; } *w = 0; return s;
}
static void escape(char* to, int cap, const char* s) { int n = 0; for (; *s && n + 7 < cap; s++) { const char* e = *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" : NULL; if (e) { strcpy_s(to + n, cap - n, e); n += strlen(e); } else to[n++] = *s; } to[n] = 0; }
static char* between(char* s, const char* open, const char* close, char*& after)         // the text of an element; cuts it off with a 0. open without its end, attributes may follow
{
    char* a = strstr(s, open); if (!a) return NULL; a = strchr(a, '>'); if (!a) return NULL; if (a[-1] == '/') { after = a + 1; *a = 0; return a; } char* b = strstr(++a, close); if (!b) return NULL; *b = 0; after = b + strlen(close); return a;
}
static char* attribute(char* tag, char* end, const char* name) { const int n = strlen(name); for (char* p = tag; p + n + 2 < end; p++) if ((*p == ' ' || *p == '\n') && !strncmp(p + 1, name, n) && p[1 + n] == '=' && p[2 + n] == '"') return p + 3 + n; return NULL; }   // runs up to the next quote
static int kindOf(const char* mime) { return !_strnicmp(mime, "image/jpeg", 10) || !_strnicmp(mime, "image/png", 9) || !_strnicmp(mime, "image/bmp", 9) ? media_files::PICTURE : !_strnicmp(mime, "video/", 6) ? media_files::FILM : !_strnicmp(mime, "audio/", 6) ? media_files::SONG : 0; }
static bool parse(Shelf& f, char* xml)
{
    char* z; char* r = between(xml, "<Result", "</Result>", z); if (!r) return false; char* after; char* t = between(z, "<TotalMatches", "</TotalMatches>", after); f.total = t ? atoi(t) : 0; unescape(r); char* p = r;
    while (f.n < PAGE_ITEMS)
    {
        char *c = strstr(p, "<container"), *i = strstr(p, "<item"); if (!c && !i) break; const bool folder = c && (!i || c < i); char* s = folder ? c : i; char* e = strstr(s, folder ? "</container>" : "</item>"); char* h = strchr(s, '>'); if (!e || !h) break; *e = 0; p = e + 1;
        Item& m = f.item[f.n]; memset(&m, 0, sizeof m); char* id = attribute(s, h, "id"); char *u, *body = h + 1; char* title = between(body, "<dc:title", "</dc:title>", u); if (!id || !title) continue; char* rest = u; char* q = strchr(id, '"'); if (!q) continue; *q = 0; m.id = unescape(id); unescape(title); media_files::tagText(m.title, sizeof m.title, (BYTE*)title, strlen(title), 3); if (folder) { f.n++; continue; }
        DWORD bestArea = 0; for (char* a = rest; (a = strstr(a, "<res")) != NULL;)       // several offers of the same thing: the largest picture up to the screen, else the first
        {
            char* k = strchr(a, '>'); if (!k) break; char* v = attribute(a, k, "protocolInfo"); char* d = attribute(a, k, "duration"); char* o = attribute(a, k, "resolution"); char* x = strstr(k, "</res>"); if (!x) break; int kind = 0; if (v && !strncmp(v, "http-get:", 9)) { const char* w = strchr(v + 9, ':'); if (w) kind = kindOf(w + 1); }
            DWORD area = 1; if (o && kind == media_files::PICTURE) { const int w = atoi(o); const char* l = strchr(o, 'x'); area = l ? w * atoi(l + 1) : 1; if (area > 12000000) area = 2; } if (d) m.seconds = 0; if (kind && (!m.url || (kind == media_files::PICTURE && area > bestArea))) { if (d) { int H = 0, M = 0, S = 0; if (sscanf_s(d, "%d:%d:%d", &H, &M, &S) == 3) m.seconds = H * 3600 + M * 60 + S; } *x = 0; m.url = unescape(k + 1); m.kind = kind; bestArea = area; } a = x + 6;
        }
        if (m.kind) f.n++;
    }
    return true;
}
static bool ask(const Server& s, const char* id, DWORD from, Shelf& f)
{
    media_image::toss(f.text); f.text = NULL; f.n = 0; f.total = 0; f.ok = false; char e[600], *body = new char[1600], *head = new char[900]; escape(e, sizeof e, id);
    _snprintf_s(body, 1600, _TRUNCATE, "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:Browse xmlns:u=\"urn:schemas-upnp-org:service:ContentDirectory:1\"><ObjectID>%s</ObjectID><BrowseFlag>BrowseDirectChildren</BrowseFlag><Filter>*</Filter><StartingIndex>%u</StartingIndex><RequestedCount>%d</RequestedCount><SortCriteria></SortCriteria></u:Browse></s:Body></s:Envelope>", e, from, PAGE_ITEMS);
    _snprintf_s(head, 900, _TRUNCATE, "POST %s%s HTTP/1.0\r\nHost: %u.%u.%u.%u:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPACTION: \"urn:schemas-upnp-org:service:ContentDirectory:1#Browse\"\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", s.url[0] == '/' ? "" : "/", s.url, s.ip.S_un.S_un_b.s_b1, s.ip.S_un.S_un_b.s_b2, s.ip.S_un.S_un_b.s_b3, s.ip.S_un.S_un_b.s_b4, ntohs(s.port), strlen(body));
    DWORD size; const DWORD t = GetTickCount(); f.text = http(s.ip, s.port, head, body, LIMIT, size); f.ok = f.text && parse(f, f.text); sys::logf("media: server list %u bytes, %d of %u items, %u ms\n", size, f.n, f.total, GetTickCount() - t); delete[] body; delete[] head; return f.ok;
}

// ---- pages. A server page's arg is "number|object id"; page data = first item
static const char* summary() { static char s[32]; if (!searched) return "Media servers"; sprintf_s(s, serverCount == 1 ? "1 media server" : "%d media servers", serverCount); return serverCount ? s : "No media server found"; }
static void servers(shell::Page& p, DWORD kind)
{
    strcpy_s(p.y, "Look again"); if ((!searched || GetTickCount() - searchedAt > 60000) && !find()) { shell::progressEnd(); p.state = shell::FAILED; strcpy_s(p.note, "The console is not connected to a network"); p.a[0] = 0; return; }
    for (int i = 0; i < serverCount; i++) { shell::Row* r = p.add(server[i].name[0] ? server[i].name : "Media server", "%u.%u.%u.%u", server[i].ip.S_un.S_un_b.s_b1, server[i].ip.S_un.S_un_b.s_b2, server[i].ip.S_un.S_un_b.s_b3, server[i].ip.S_un.S_un_b.s_b4); r->flags = shell::PAGE; r->id = kind; r->data = 0; }
    if (!serverCount) { p.a[0] = 0; strcpy_s(p.note, "No media server answered. Turn on media streaming on a Windows computer, or the media server of a NAS or router."); }
}
static void browse(shell::Page& p, DWORD kind, DWORD id)
{
    const int k = atoi(p.arg); const char* o = strchr(p.arg, '|'); if (!o || k < 0 || k >= serverCount) { p.state = shell::FAILED; strcpy_s(p.note, "This server is gone"); return; } if (!shelf[p.depth]) { shelf[p.depth] = (Shelf*)media_image::big(sizeof(Shelf)); if (!shelf[p.depth]) { p.state = shell::FAILED; strcpy_s(p.note, "Not enough memory"); return; } } Shelf& f = *shelf[p.depth];
    if (!ask(server[k], o + 1, (DWORD)p.data, f)) { p.state = shell::FAILED; strcpy_s(p.note, "The server did not answer. It may ask its owner to allow this console first."); return; }
    for (int i = 0; i < f.n; i++) { const Item& m = f.item[i]; shell::Row* r; if (!m.kind) { r = p.add(m.title, "Folder"); r->flags = shell::PAGE; r->id = kind; r->data = 0; continue; } char t[24] = ""; if (m.seconds) media_files::timeText(t, sizeof t, m.seconds); r = p.add(m.title, "%s%s%s", m.kind == media_files::FILM ? "Film" : m.kind == media_files::SONG ? "Music" : "Picture", t[0] ? ", " : "", t); r->id = id; r->data = i; }
    const DWORD next = (DWORD)p.data + PAGE_ITEMS; if (f.total > next) { shell::Row* r = p.add("More", "from %u of %u", next + 1, f.total); r->flags = shell::PAGE; r->id = kind; r->data = next; } if (!p.count) { p.a[0] = 0; strcpy_s(p.note, "Nothing here that the console can show"); }
}
static void open(const shell::Page& p, int row, char* arg)
{
    if (p.kind != p.rows[row].id) { sprintf_s(arg, 260, "%d|0", row); return; } const Shelf* f = shelf[p.depth]; if (f && row < f->n) _snprintf_s(arg, 260, _TRUNCATE, "%d|%s", atoi(p.arg), f->item[row].id);
}
static shell::Result act(const shell::Page& p, int row, bool a, bool slides)
{
    Shelf* f = shelf[p.depth]; if (!f || row < 0) return shell::STAY; if (slides) { row = 0; while (row < f->n && f->item[row].kind != media_files::PICTURE) row++; } if (row >= f->n || !f->item[row].kind || (!a && !slides)) return shell::STAY; const Item& m = f->item[row];
    if (m.kind != media_files::PICTURE) { if (strlen(m.url) >= 500) { shell::toast("The server's address for this is too long"); return shell::STAY; } media_music::makeRoom(); media_view::openFilm(m.url, m.title, media_files::leftAt(m.url)); return shell::STAY; }
    int n = 0, first = 0; for (int i = 0; i < f->n; i++) if (f->item[i].kind == media_files::PICTURE && strlen(f->item[i].url) < 260) { if (i == row) first = n; n++; } char (*to)[260] = n ? (char (*)[260])media_image::big(n * 260) : NULL; if (!to) return shell::STAY; n = 0; for (int i = 0; i < f->n; i++) if (f->item[i].kind == media_files::PICTURE && strlen(f->item[i].url) < 260) strcpy_s(to[n++], f->item[i].url); if (!media_view::openPictures(to, n, first, slides)) shell::toast("Not enough memory to show pictures"); return shell::STAY;
}
static void again() { searched = false; }
}
