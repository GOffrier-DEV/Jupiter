// Xbox LIVE Marketplace: Microsoft's public catalogue, which still answers. Lists, prices and pictures come over plain HTTP on a thread of their own; nothing about the user is sent.
// Only for looking: buying and downloading are left to the console's own store screens.
#pragma once
#include "tab_media.h"
namespace market
{
enum { SPOTLIGHT, ARRIVALS, GAMES, VIDEOS, ROOTS, ARCADE = ROOTS, INDIES, ORIGINALS, DEMOS, LISTS, PER = 60, SHOW = 20, MOST = 240 };
static const char* const kList[LISTS] = { "Spotlight", "New Arrivals", "Game Store", "Video Store", "Xbox LIVE Arcade", "Indie Games", "Xbox Originals", "Game Demos" };
static const char* const kQuery[LISTS] = { "producttypes=1.23&orderby=5", "producttypes=1.21.23&orderby=2", "producttypes=1.21.23&orderby=4", "producttypes=34&orderby=2", "producttypes=23&orderby=4", "producttypes=37&orderby=4", "producttypes=21&orderby=4", "producttypes=19&orderby=4" };
struct Item { char title[96], id[37], date[11], url[3][200], text[900], price[24]; DWORD size; float rating; ULONGLONG offer, key; BYTE* volatile pic; DWORD picSize; bool asked; };   // url: small picture, large picture, banner. price: as shown, empty = not for sale
struct List { Item* item[MOST]; volatile LONG n, want; int pages; bool end, failed; DWORD tried; }; static List list[LISTS];   // items are never taken away again, so other threads may keep them
static volatile LONG version; static HANDLE bell; static volatile DWORD watched;          // watched: when the blade was last on screen
static Item shown; static short shownImage = -1;                                         // the product page that is open

XAM_PROC(67, int, (DWORD caller, const char* host, HANDLE event, XNDNS** out), dnsLookup);
XAM_PROC(68, int, (DWORD caller, XNDNS* d), dnsRelease);
static bool find(const char* host, IN_ADDR& ip)
{
    static struct { char name[64]; IN_ADDR ip; DWORD when; } known[4]; for (int i = 0; i < 4; i++) if (!strcmp(known[i].name, host) && GetTickCount() - known[i].when < 600000) { ip = known[i].ip; return true; }
    if (!media_net::ready() || !dnsLookup || !dnsRelease) return false; XNDNS* d = NULL; if (dnsLookup(1, host, NULL, &d) || !d) return false; for (int i = 0; i < 160 && d->iStatus == WSAEINPROGRESS; i++) Sleep(50);
    const bool ok = !d->iStatus && d->cina > 0; if (ok) { static int next; ip = d->aina[0]; strcpy_s(known[next].name, host); known[next].ip = ip; known[next].when = GetTickCount(); next = (next + 1) % 4; } dnsRelease(1, d); return ok;
}
static char* get(const char* url, DWORD limit, DWORD& size)
{
    size = 0; if (strncmp(url, "http://", 7)) return NULL; const char* p = strchr(url + 7, '/'); char host[64], head[700]; if (!p || p - url - 7 >= sizeof host) return NULL; memcpy(host, url + 7, p - url - 7); host[p - url - 7] = 0;
    IN_ADDR ip; if (!find(host, ip) || _snprintf_s(head, _TRUNCATE, "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", p, host) < 0) return NULL; return media_net::http(ip, htons(80), head, NULL, limit, size);
}

// ---- reading the answer
static void plain(char* s)                                                              // the five names XML has, and numbers
{
    char* w = s; for (char* r = s; *r;)
    {
        if (*r != '&') { *w++ = *r++; continue; } static const struct { const char* n; char c; } k[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } }; int i = 0; while (i < 5 && strncmp(r, k[i].n, strlen(k[i].n))) i++;
        if (i < 5) { *w++ = k[i].c; r += strlen(k[i].n); } else if (r[1] == '#') { char* e; const DWORD c = r[2] == 'x' ? strtoul(r + 3, &e, 16) : strtoul(r + 2, &e, 10); if (c < 128) *w++ = c >= 32 ? (char)c : ' '; r = *e == ';' ? e + 1 : r + 1; if (r <= s) r = s + 1; } else *w++ = *r++;
    }
    *w = 0;
}
static const char* tag(const char* b, const char* e, const char* name, char* to, int cap)   // the first one between b and e; returns where it ended, NULL = not there
{
    to[0] = 0; const int n = (int)strlen(name); for (const char* p = b; p < e && (p = strchr(p, '<')) != NULL && p < e; p++) if (!strncmp(p + 1, name, n) && p[n + 1] == '>') { p += n + 2; const char* z = strchr(p, '<'); if (!z || z > e) return NULL; int k = min((int)(z - p), cap - 1); while (k > 0 && z - p > k && (p[k] & 0xC0) == 0x80) k--; memcpy(to, p, k); to[k] = 0; plain(to); return z; } return NULL;
}
static bool readable(const char* s) { int n = 0; for (; *s; s++) { if ((BYTE)*s >= 0xE3) return false; if (isalnum((BYTE)*s)) n++; } return n > 1; }   // no signs the letters here do not have
static int read(List& l, const char* b)                                                  // how many entries the answer had
{
    int all = 0; const char* p = strstr(b, "<a:entry "); while (p)
    {
        const char* e = strstr(p + 9, "<a:entry "); const char* end = e ? e : p + strlen(p); all++; char t[200]; Item* i = new Item; ZeroMemory(i, sizeof *i); if (!tag(p, end, &l == &list[VIDEOS] ? "fullTitle" : "reducedTitle", i->title, sizeof i->title)) tag(p, end, "a:title", i->title, sizeof i->title);
        tag(p, end, "a:id", t, sizeof t); if (!strncmp(t, "urn:uuid:", 9)) strncpy_s(i->id, t + 9, _TRUNCATE); if (!tag(p, end, "reducedDescription", i->text, sizeof i->text) || !i->text[0]) tag(p, end, "fullDescription", i->text, sizeof i->text);
        if (tag(p, end, "globalOriginalReleaseDate", t, sizeof t)) { strncpy_s(i->date, t, 10); if (atoi(t) > 2030) i->date[0] = 0; } for (const char* q = p; (q = tag(q, end, "pricetext", t, sizeof t)) != NULL;) if (t[0] == '$') { strncpy_s(i->price, !strcmp(t, "$0.00") ? "Free" : t, _TRUNCATE); break; } else if (isdigit((BYTE)t[0]) && strncmp(t, "99,999", 6)) { int n = 0; while (isdigit((BYTE)t[n]) || t[n] == ',') n++; t[n] = 0; if (!strcmp(t, "0")) strcpy_s(i->price, "Free"); else sprintf_s(i->price, "%s Points", t); }   // the same thing may have a price in Points and one in dollars; 99,999 Points stands for "dollars only"
        if (tag(p, end, "packageSize", t, sizeof t)) i->size = strtoul(t, NULL, 10); if (tag(p, end, "userRating", t, sizeof t)) i->rating = (float)atof(t); if (tag(p, end, "hexOfferId", t, sizeof t)) i->offer = _strtoui64(t, NULL, 16);
        for (const char* q = p; (q = tag(q, end, "fileUrl", t, sizeof t)) != NULL;) { const char* f = strrchr(t, '/'); if (!f) continue; const int k = !_stricmp(f, "/tile.png") || !_stricmp(f, "/boxartsm.jpg") && !i->url[0][0] ? 0 : !_stricmp(f, "/background.jpg") ? 1 : !_stricmp(f, "/banner.png") ? 2 : -1; if (k >= 0) strcpy_s(i->url[k], t); }
        if (&l != &list[VIDEOS] && tag(p, end, "hexTitleId", t, sizeof t) && !strncmp(t, "0x", 2)) sprintf_s(i->url[0], "http://avatar.xboxlive.com/global/t.%s/icon/0/8000", t + 2);   // the picture of the title itself, indie games and Xbox Originals have it too
        ULONGLONG h = 14695981039346656037ULL; for (const char* c = i->id; *c; c++) h = (h ^ (BYTE)*c) * 1099511628211ULL; i->key = h; bool twice = false; for (int k = 0; k < l.n; k++) if (l.item[k]->key == h || !strcmp(l.item[k]->title, i->title)) twice = true;
        tag(p, end, "productType", t, sizeof t); const int kind = atoi(t); const bool useful = strcmp(i->text, "sell text string") && (i->price[0] || kind == 37) && !(kind == 21 && atoi(i->date) >= 2017) && (&l != &list[SPOTLIGHT] || i->url[1][0] && i->url[2][0]);   // only what the 360's store sold: without an offer it was on disc only, except indie games (37), whose store closed; original Xbox games (21) dated 2017 and later were for newer consoles
         if (!twice && useful && i->id[0] && l.n < MOST && readable(i->title)) { l.item[l.n] = i; __lwsync(); l.n++; } else delete i; p = e;
    }
    return all;
}
static bool more(int which)
{
    List& l = list[which]; char url[400]; sprintf_s(url, "http://marketplace-xb.xboxlive.com/marketplacecatalog/v1/product/en-US?bodytypes=1.3&detailview=detaillevel5&pagenum=%d&pagesize=%d&stores=1&tiers=2.3&offerfilter=1&orderdirection=2&%s", l.pages + 1, (int)PER, kQuery[which]);
    DWORD size; char* b = get(url, 4 << 20, size); l.tried = GetTickCount() | 1; l.failed = !b; if (b) { l.pages++; if (read(l, b) < PER || l.n >= MOST) l.end = true; media_image::toss(b); } sys::logf("market: %s, page %d, %u bytes, %d items\n", kList[which], l.pages, size, l.n); InterlockedIncrement(&version); return b != NULL;
}

// ---- the two large pictures on the blade: each has two places, one on screen and one to load into
enum { BIG, BANNER, ARTS }; static struct { D3DTexture* tex[2]; int live; volatile LONG loaded; const Item* item[2]; float mix; } art[ARTS]; static const int kArtW[ARTS] = { 512, 512 }, kArtH[ARTS] = { 416, 128 };
static bool make() { for (int i = 0; i < ARTS; i++) for (int k = 0; k < 2; k++) if (FAILED(dev->CreateTexture(kArtW[i], kArtH[i], 1, 0, D3DFMT_LIN_A8R8G8B8, 0, &art[i].tex[k], NULL))) return false; return true; }
static bool paint(int a, const Item* i)
{
    DWORD size; char* b = get(i->url[a + 1], 2 << 20, size); if (!b) return false; D3DXIMAGE_INFO f; bool ok = SUCCEEDED(D3DXGetImageInfoFromFileInMemory(b, size, &f)) && f.Width > 8 && f.Height > 8; const int to = 1 - art[a].live;
    if (ok) { RECT r = { 0, 0, f.Width, f.Height }; if (a == BIG) { const int w = min((int)f.Width, (int)(f.Height * 1.24f)); r.left = (f.Width - w) / 2; r.right = r.left + w; } IDirect3DSurface9* s = NULL; ok = SUCCEEDED(art[a].tex[to]->GetSurfaceLevel(0, &s)) && SUCCEEDED(D3DXLoadSurfaceFromFileInMemory(s, NULL, NULL, b, size, &r, D3DX_FILTER_TRIANGLE, 0, NULL)); if (s) s->Release(); }
    media_image::toss(b); if (ok) { art[a].item[to] = i; __lwsync(); art[a].loaded = 1; } return ok;
}
static DWORD WINAPI run(void*)
{
    int next[ARTS] = { 0, 0 }; DWORD last[ARTS] = { 0, 0 };
    for (;;)
    {
        WaitForSingleObject(bell, 400); bool any = false;
        for (int i = 0; i < LISTS; i++) { List& l = list[i]; if (!l.end && l.n < l.want * SHOW && !(l.failed && GetTickCount() - l.tried < 4000)) { more(i); any = true; } }
        for (int i = 0; i < LISTS && !any; i++) { List& l = list[i]; int got = 0; for (int k = 0; k < l.n && got < 6; k++) { Item& t = *l.item[k]; if (t.asked || !t.url[0][0]) continue; t.asked = true; DWORD size; BYTE* b = (BYTE*)get(t.url[0], 1 << 20, size); if (b) { t.picSize = size; __lwsync(); t.pic = b; got++; } } if (got) { InterlockedIncrement(&version); any = true; } }
        const List& l = list[SPOTLIGHT]; const bool seen = watched && GetTickCount() - watched < 1500;
        for (int a = 0; a < ARTS && seen && l.n; a++) if (!art[a].loaded && (!last[a] || GetTickCount() - last[a] > 12000)) { const Item* i = l.item[(next[a]++ * 2 + a) % l.n]; if (i->url[a + 1][0] && paint(a, i)) last[a] = GetTickCount() | 1; else if (!last[a]) Sleep(200); else last[a] = GetTickCount() - 11000; }
        if (any) SetEvent(bell);
    }
}
static void want(int which, int pages)                                                   // any thread
{
    static volatile LONG on; if (!InterlockedExchange(&on, 1)) { bell = CreateEvent(NULL, FALSE, FALSE, NULL); if (!make()) return; DWORD id; HANDLE t = CreateThread(NULL, 128 << 10, run, NULL, CREATE_SUSPENDED, &id); if (t) { XSetThreadProcessor(t, 5); SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(t); CloseHandle(t); } }
    if (list[which].want < pages) { list[which].want = pages; if (bell) SetEvent(bell); }
}

// ---- pages, filled by the worker
enum { STORE = 900, PRODUCT, REDEEM, DOWNLOADS, MORE, SECTIONS, GET };
static short picture(Item& i) { short k = shell::findImage(i.key); if (k < 0 && i.pic) { BYTE* b = i.pic; k = shell::image(i.key, b, i.picSize); i.pic = NULL; media_image::toss(b); } return k; }
static void roots(shell::Page& p)                                                        // the entries of the blade, only there in the Blades look
{
    for (int i = 0; i < ROOTS; i++) { shell::Row* r = p.add(kList[i]); r->id = i == GAMES ? SECTIONS : STORE; r->data = i; r->flags = shell::PAGE; } p.add("Redeem Code")->id = REDEEM; p.add("Active Downloads")->id = DOWNLOADS;
}
static bool fill(shell::Page& p)
{
    if (p.kind == SECTIONS)
    {
        static const struct { int list; const char *name, *text; } k[] = { { GAMES, "All Games", "The most popular games first." }, { ARCADE, "Xbox LIVE Arcade", "Small games, made for Xbox LIVE." }, { INDIES, "Indie Games", "Games made at home by the community." }, { ORIGINALS, "Xbox Originals", "Games of the first Xbox." }, { DEMOS, "Game Demos", "Try before you buy." } };
        strcpy_s(p.title, kList[GAMES]); strcpy_s(p.a, "Select"); for (int i = 0; i < sizeof k / sizeof *k; i++) { shell::Row* r = p.add(k[i].name, "%s", k[i].text); r->id = STORE; r->data = k[i].list; r->flags = shell::PAGE; } return true;
    }
    if (p.kind == STORE)
    {
        const int w = (int)p.data % LISTS; List& l = list[w]; strcpy_s(p.title, w == GAMES ? "All Games" : kList[w]); strcpy_s(p.a, "Select"); want(w, 1);
        for (int i = 0; i < l.n; i++) { Item& t = *l.item[i]; shell::Row* r = p.add(t.title, "%s%s%s", t.price, t.price[0] && t.date[0] ? ", " : "", t.date); r->id = PRODUCT; r->data = (ULONGLONG)w << 32 | i; r->flags = shell::PAGE; r->image = picture(t); }
        if (!l.n) strcpy_s(p.note, l.failed ? "Xbox LIVE Marketplace does not answer" : "Loading"); else if (!l.end) p.add(l.n < l.want * SHOW ? "Loading" : "More")->id = MORE; return true;
    }
    if (p.kind == PRODUCT)
    {
        List& l = list[(int)(p.data >> 32) % LISTS]; const int i = (int)(p.data & 0xffff); if (i >= l.n) { p.state = shell::FAILED; strcpy_s(p.note, "This is no longer here"); return true; } Item& t = *l.item[i]; shown = t; shownImage = picture(t); strncpy_s(p.title, t.title, _TRUNCATE); strcpy_s(p.a, "Select");
        if (t.offer && t.price[0]) p.add("Open in Marketplace")->id = GET; if (t.price[0]) p.add("Price", "%s", t.price); if (t.size) p.add("Size", t.size >> 30 ? "%.1f GB" : "%.0f MB", t.size >> 30 ? t.size / 1073741824.0 : max(1.0, t.size / 1048576.0)); if (t.date[0]) p.add("Released", "%s", t.date); if (t.rating > 0) p.add("Rating", "%.1f of 5", t.rating); if (!p.count) p.add("Details"); return true;
    }
    return false;
}
static bool act(const shell::Page& p, int row, WORD button, shell::Result& r)
{
    if (row < 0 || row >= p.count) return false; const DWORD id = p.rows[row].id; if (id < STORE || id > GET && p.kind != PRODUCT) return p.kind == STORE || p.kind == PRODUCT || p.kind == SECTIONS ? (r = shell::STAY, true) : false; r = shell::STAY; if (button != XINPUT_GAMEPAD_A) return true; DWORD u = 0; while (u < 4 && XUserGetSigninState(u) != eXUserSigninState_SignedInToLive) u++;
    if (id == MORE) { List& l = list[(int)p.data % LISTS]; want((int)p.data % LISTS, l.n / SHOW + 1); r = shell::REFRESH; return true; } if (id != REDEEM && id != DOWNLOADS && id != GET) return true; if (u > 3) { shell::toast("Sign in to Xbox LIVE first"); return true; }
    if (id == REDEEM) XShowTokenRedemptionUI(u); else if (id == DOWNLOADS) { XAM_PROC(744, DWORD, (DWORD user, DWORD entry, ULONGLONG offer, DWORD kinds, DWORD, DWORD, DWORD, DWORD), show); if (show) show(u, 10, 0, 0, 0, 0, 0, 0); } else XShowMarketplaceUI(u, XSHOWMARKETPLACEUI_ENTRYPOINT_CONTENTITEM, shown.offer, (DWORD)-1); return true;
}
}
