// The Games tab: recently played, the disc, all games, details, starting and deleting.
#pragma once
#include "games_launch.h"
#include "games_library.h"
namespace games
{
// The file inside an arcade package that starts it: ArcadeInfo.xml names it (attribute Path), as the stock dashboard reads it. Everything else starts with default.xex or default.xbe.
static void arcadeImage(const Game& g, char* out, int cap)
{
    strcpy_s(out, cap, "default.xex"); if (!XamContentCreateInternal || XamContentCreateInternal("jgpkg", &g.content, XCONTENTFLAG_OPENEXISTING, NULL, NULL, 0, 0, NULL)) return; static BYTE raw[32768]; static char t[32769]; DWORD got = 0; int n = 0;
    HANDLE h = CreateFileA("jgpkg:\\ArcadeInfo.xml", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h != INVALID_HANDLE_VALUE) { ReadFile(h, raw, sizeof raw, &got, NULL); CloseHandle(h); } for (DWORD i = 0; i < got; i++) if (raw[i]) t[n++] = raw[i]; t[n] = 0;   // UTF-16 or UTF-8: without the zeros it is plain text either way
    for (const char* p = strstr(t, "Path"); p; p = strstr(p + 4, "Path")) { if (p == t || !strchr(" \t\r\n", p[-1])) continue; const char* q = p + 4; while (*q && strchr(" \t\r\n=", *q)) q++; if (*q != '"' && *q != '\'') continue; const char* e = strchr(q + 1, *q); if (e && e > q + 1 && e - q < cap) { strncpy_s(out, cap, q + 1, e - q - 1); } break; }
    char p[300]; sprintf_s(p, "jgpkg:\\%s", out); if (GetFileAttributesA(p) == 0xFFFFFFFF) strcpy_s(out, cap, "default.xex"); XContentClose("jgpkg", NULL);
}
static bool refreshDevice(Game& g)                                                       // a storage device may have another number than when the package was found
{
    static XDEVICE_DATA d[16]; HANDLE e; DWORD size, n = 0; if (!XamContentCreateDeviceEnumerator || !XamContentGetDeviceVolumePath || XamContentCreateDeviceEnumerator(0, 0, 16, &size, &e)) return false; XEnumerate(e, d, sizeof d, &n, NULL); CloseHandle(e);
    for (DWORD i = 0; i < n; i++) { char p[80] = ""; if (!XamContentGetDeviceVolumePath(d[i].DeviceID, p, 64, FALSE) && p[0] && !_strnicmp(p, g.path, strlen(p))) { g.content.data.DeviceID = d[i].DeviceID; return true; } } return false;
}
static shell::Result start(Game& g)
{
#if defined(TEST_PAD) || defined(TEST_DUMP)                                              // a test never starts one of the user's games
    shell::toast("Test build: %s not started", g.name()); if (&g) return shell::STAY;
#endif
    if (!g.type) return startXex(g.path, g.name()); if (!refreshDevice(g)) { cannot(g.name(), "is on a drive that isn't connected"); return shell::STAY; }
    if (g.content.flags() & 1) { cannot(g.name(), "is still downloading"); return shell::STAY; } if (g.content.flags() & 2) { cannot(g.name(), "is damaged"); return shell::STAY; }
    if (g.type == T_DISC && (disc.media != 1 || disc.title != g.facts.title)) { cannot(g.name(), "needs its disc"); return shell::STAY; }
    char image[260]; if (g.type == T_ORIGINAL) strcpy_s(image, "default.xbe"); else if (g.type == T_ARCADE) arcadeImage(g, image, sizeof image); else strcpy_s(image, "default.xex"); return startPackage(&g.content, image, g.name());
}

// ---- deleting, only ever after the question
static bool allowed(const char* folder)                                                  // inside one of the listed folders, not one itself, and not the folder this program runs from
{
    char own[260]; if (!devicePath("game:", own, sizeof own) || under(own, folder)) return false; for (int i = 0; i < rootCount; i++) if (under(folder, roots[i]) && strlen(folder) > strlen(roots[i]) + 1) return true; return false;
}
struct Names { char (*name)[MAX_PATH]; BYTE* dir; int n, room; void operator()(const WIN32_FIND_DATAA& d) { if (n < room) { strcpy_s(name[n], d.cFileName); dir[n++] = isFolder(d); } } };
static bool erase(const char* folder, ULONGLONG total, ULONGLONG& gone, const char* text, int deep)
{
    if (deep > 24) return false; bool ok = true; enum { ROOM = 64 }; Names x = { new char[ROOM][MAX_PATH], new BYTE[ROOM], 0, ROOM };
    for (;;)                                                                             // in handfuls, because a folder may hold thousands of files
    {
        x.n = 0; if (!each(folder, x)) ok = false; if (!ok || !x.n) break;
        for (int i = 0; ok && i < x.n; i++)
        {
            char p[260], w[280]; if (_snprintf_s(p, _TRUNCATE, "%s\\%s", folder, x.name[i]) < 0) { ok = false; break; } if (x.dir[i]) { ok = erase(p, total, gone, text, deep + 1); continue; }
            WIN32_FILE_ATTRIBUTE_DATA a; const char* q = disk(p, w, sizeof w); if (GetFileAttributesExA(q, GetFileExInfoStandard, &a)) gone += (ULONGLONG)a.nFileSizeHigh << 32 | a.nFileSizeLow; SetFileAttributesA(q, FILE_ATTRIBUTE_NORMAL); ok = DeleteFileA(q) != 0; if (!ok) break;
            if (!shell::progress(text, total ? min(1.0f, (float)((double)(LONGLONG)gone / (double)(LONGLONG)total)) : -1)) ok = false;
        }
        if (!ok) break;
    }
    delete[] x.name; delete[] x.dir; char w[280]; return ok && RemoveDirectoryA(disk(folder, w, sizeof w));
}
}

namespace tab_games
{
using namespace games;
enum { L_XBOX, L_360, L_XNA, L_ALL, L_ARCADE, L_DISC, L_KINECT, L_DEMO, L_INDIE, LOGOS };             // media\logo_*.png, in this order
enum { TOP, ALL, ARCADES, INDIES, DEMOS, DETAILS, PLAY_DISC, NOTHING, DEVKITS, DISCS, ORIGINALS, KINECTS, FOLDERS, RECENTS };
// The kinds of game the stock dashboard tells apart (its content types and the Kinect mark), except that extracted games and Games on Demand are both simply Xbox 360.
static const struct Kind { int id; const char *name, *none; int logo; } kKinds[] = {
    { ALL, "All games", "No games found. The folders to look in are listed in folders.txt next to Jupiter.", L_ALL }, { FOLDERS, "Xbox 360", "No Xbox 360 games found. The folders to look in are listed in folders.txt next to Jupiter.", L_360 }, { ARCADES, "Arcade", "No arcade games on this console.", L_ARCADE }, { INDIES, "Indie games", "No indie games on this console.", L_INDIE },
    { DEVKITS, "Devkit", "No games in HDD:\\DEVKIT.", L_XNA }, { DISCS, "Installed from disc", "No disc is installed on this console.", L_DISC }, { ORIGINALS, "Original Xbox", "No original Xbox games on this console.", L_XBOX }, { KINECTS, "Kinect", "No Kinect games on this console.", L_KINECT }, { DEMOS, "Demos", "No demos on this console.", L_DEMO } };
#ifdef TEST_KINDS                                                                        // test builds: types without games are shown too
static const bool kAllKinds = true;
#else
static const bool kAllKinds = false;
#endif
enum { KINDS = sizeof kKinds / sizeof *kKinds };
static const Kind& kindOf(int id) { for (int i = 0; i < KINDS; i++) if (kKinds[i].id == id) return kKinds[i]; return kKinds[0]; }

static void sizeText(char* s, int cap, ULONGLONG n) { const double m = (double)(LONGLONG)n / 1048576; if (m >= 1024) _snprintf_s(s, cap, _TRUNCATE, "%.1f GB", m / 1024); else if (m >= 1) _snprintf_s(s, cap, _TRUNCATE, "%.0f MB", m); else _snprintf_s(s, cap, _TRUNCATE, "%.0f KB", m * 1024); }
static LONG dayOf(const SYSTEMTIME& t) { SYSTEMTIME d; ZeroMemory(&d, sizeof d); d.wYear = t.wYear; d.wMonth = t.wMonth; d.wDay = t.wDay; FILETIME f; SystemTimeToFileTime(&d, &f); return (LONG)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 864000000000ULL); }
static bool local(const FILETIME& u, SYSTEMTIME& t, int& ago) { if (!u.dwHighDateTime) return false; FILETIME l; SYSTEMTIME now; if (!FileTimeToLocalFileTime(&u, &l) || !FileTimeToSystemTime(&l, &t)) return false; GetLocalTime(&now); ago = dayOf(now) - dayOf(t); return true; }
static const char* const kMonths[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static void playedText(char* s, int cap, const FILETIME& u)                              // "Played yesterday"
{
    SYSTEMTIME t; int d; *s = 0; if (!local(u, t, d)) return; if (d <= 0) strcpy_s(s, cap, "Played today"); else if (d == 1) strcpy_s(s, cap, "Played yesterday"); else if (d < 7) _snprintf_s(s, cap, _TRUNCATE, "Played %d days ago", d); else if (d < 14) strcpy_s(s, cap, "Played last week");
    else if (d < 330) _snprintf_s(s, cap, _TRUNCATE, "Played in %s", kMonths[t.wMonth - 1]); else _snprintf_s(s, cap, _TRUNCATE, "Played in %s %u", kMonths[t.wMonth - 1], t.wYear);
}
static bool devkit(const Game& g);
static const char* place(const Game& g) { return devkit(g) ? "Devkit" : under(g.path, kDrives[0].device) ? "hard drive" : strstr(g.path, "\\Mass") ? "USB drive" : strstr(g.path, "Mu") ? "memory unit" : "storage"; }
// The two consoles' logos, for their entries and for games without a picture of their own.
static BYTE* logo[LOGOS]; static DWORD logoSize[LOGOS];
static void loadLogos()
{
    static const char* const n[LOGOS] = { "xbox", "xbox360", "xna", "all", "arcade", "disc", "kinect", "demo", "indie" };
    for (int i = 0; i < LOGOS; i++) { char p[64]; sprintf_s(p, "game:\\media\\logo_%s.png", n[i]); if (GetFileAttributesA(p) != 0xFFFFFFFF) logo[i] = readFile(p, logoSize[i]); }
}
static short logoOf(int k) { return logo[k] ? shell::image(0x4C4F474F00000000ull + k, logo[k], logoSize[k]) : -1; }
static short picture(const Game& g) { return g.icon.bytes ? shell::image(g.key + g.icon.size, g.icon.bytes, g.icon.size) : logoOf(devkit(g) ? L_XNA : g.original || g.type == T_ORIGINAL ? L_XBOX : g.type == T_ARCADE ? L_ARCADE : g.type == T_INDIE || g.type == T_XNA ? L_INDIE : g.type == T_DEMO ? L_DEMO : L_360); }
static bool devkit(const Game& g) { return devFolder(g.path); }   // where development tools put programs
static bool inGroup(const Game& g, int group) { if (g.hidden) return false; switch (group) { case ALL: return g.type != T_DEMO; case ARCADES: return g.type == T_ARCADE; case INDIES: return g.type == T_INDIE || g.type == T_XNA; case DEMOS: return g.type == T_DEMO; case DISCS: return g.type == T_DISC; case ORIGINALS: return g.type == T_ORIGINAL || g.original; case KINECTS: return g.facts.kinect != 0; case FOLDERS: return ((!g.type && !g.original) || g.type == T_DEMAND) && !devkit(g); case DEVKITS: return devkit(g); } return false; }
static int number(int group) { int n = 0; for (int i = 0; i < count; i++) n += inGroup(*list[i], group); return n; }
static const char* sortName(const Game* g) { const char* n = g->name(); return _strnicmp(n, "The ", 4) ? n : n + 4; }
static int __cdecl byName(const void* a, const void* b) { const Game *x = *(Game**)a, *y = *(Game**)b; const int c = _stricmp(sortName(x), sortName(y)); return c ? c : x->facts.disc != y->facts.disc ? x->facts.disc - y->facts.disc : x->key < y->key ? -1 : 1; }
struct Recent { const Played* p; Game* g; };
static int __cdecl byTime(const void* a, const void* b) { return -CompareFileTime(&((Recent*)a)->p->last, &((Recent*)b)->p->last); }
static void showName(char* s, int cap, const Game& g) { bool more = false; for (int i = 0; i < count; i++) if (!list[i]->hidden && list[i]->facts.title == g.facts.title && list[i]->facts.disc != g.facts.disc) more = true; if (g.facts.discs > 1 && more) _snprintf_s(s, cap, _TRUNCATE, "%s (disc %u)", g.name(), g.facts.disc); else strncpy_s(s, cap, g.name(), _TRUNCATE); }

static int recent(Recent* r)                                                             // the games on this console that were played, the last one first
{
    int n = 0; for (int i = 0; i < playedCount && n < MAX_GAMES; i++) { if (!played[i].last.dwHighDateTime || !played[i].title) continue; for (int k = 0; k < count; k++) if (!list[k]->hidden && !devkit(*list[k]) && list[k]->facts.title == played[i].title) { r[n].p = &played[i]; r[n++].g = list[k]; break; } } qsort(r, n, sizeof *r, byTime); return n;
}
static void top(shell::Page& p)
{
    strcpy_s(p.title, "Games"); strcpy_s(p.a, "Play"); strcpy_s(p.x, "Details"); if (disc.media) { shell::Row* r = p.add("Play disc", "%s", disc.name); r->id = PLAY_DISC; if (disc.icon.bytes) r->image = shell::image(disc.title, disc.icon.bytes, disc.icon.size); }
    static Recent r[MAX_GAMES]; const int n = recent(r);
    if (settings::now.skin > 0 && n) { shell::Row* w = p.add("Recently played", ""); w->id = RECENTS; w->flags = shell::PAGE; }   // a list of its own in the Blades look
    for (int i = 0; i < min(n, 5); i++) { char s[64], t[64]; playedText(s, sizeof s, r[i].p->last); showName(t, sizeof t, *r[i].g); shell::Row* w = p.add(t, "%s", s); w->id = DETAILS; w->data = r[i].g->key; w->image = picture(*r[i].g); }
    for (int i = 0; i < KINDS; i++) { const int k = number(kKinds[i].id); if (!k && kKinds[i].id != ALL && !kAllKinds) continue; shell::Row* w = k ? p.add(kKinds[i].name, "%d installed", k) : p.add(kKinds[i].name, "%s", complete ? "None installed" : "Looking for games"); w->id = kKinds[i].id; w->flags = shell::PAGE; w->image = logoOf(kKinds[i].logo); }
}
static void group(shell::Page& p)
{
    if (p.kind == RECENTS)
    {
        static Recent r[MAX_GAMES]; const int n = recent(r); strcpy_s(p.title, "Recently played"); strcpy_s(p.a, "Play"); strcpy_s(p.x, "Details"); for (int i = 0; i < min(n, (int)shell::MAX_IMAGES / 2); i++) { char s[64], t[64]; playedText(s, sizeof s, r[i].p->last); showName(t, sizeof t, *r[i].g); shell::Row* w = p.add(t, "%s", s); w->id = DETAILS; w->data = r[i].g->key; w->image = picture(*r[i].g); } if (!n) strcpy_s(p.note, "No game was played yet"); return;
    }
    if (!scanning && complete && GetTickCount() - lastScan > 60000) scan();              // games copied over the network announce themselves to nobody
    static Game* g[MAX_GAMES]; int n = 0; for (int i = 0; i < count; i++) if (inGroup(*list[i], p.kind)) g[n++] = list[i]; qsort(g, n, sizeof *g, byName); strcpy_s(p.title, kindOf(p.kind).name);
    if (!n) { strcpy_s(p.note, complete ? kindOf(p.kind).none : "Looking for games"); return; } strcpy_s(p.a, "Play"); strcpy_s(p.x, "Details"); strcpy_s(p.y, "Delete");
    if (p.kind == DEVKITS) strcpy_s(p.tip, "These typically only run on a devkit, or on a retail console with the HvP plugin running.");
    for (int i = 0; i < min(n, (int)shell::MAX_ROWS); i++) { char s[32] = "", t[64]; if (g[i]->sized) sizeText(s, sizeof s, g[i]->size); showName(t, sizeof t, *g[i]); char where[32]; strcpy_s(where, place(*g[i])); if (!s[0]) where[0] = (char)toupper(where[0]); shell::Row* r = p.add(t, s[0] ? "%s, %s" : "%s%s", s, where); r->id = DETAILS; r->data = g[i]->key; if (n <= shell::MAX_IMAGES / 2) r->image = picture(*g[i]); }
}
static const char* sort(ULONGLONG key, const char* other)                                // the kind of one game, in the words of the old dashboard
{
    const Game* g = find(key); return !g ? other : devkit(*g) ? "Devkit" : g->original || g->type == T_ORIGINAL ? "Xbox Originals" : g->type == T_ARCADE ? "Xbox LIVE Arcade" : g->type == T_DEMO ? "Demos" : g->type == T_INDIE || g->type == T_XNA ? "XNA Creators Club" : "Xbox 360 Games";
}
static void info(shell::Page& p, const char* name, const char* format, ...) { char s[64]; va_list a; va_start(a, format); _vsnprintf_s(s, _TRUNCATE, format, a); va_end(a); if (strlen(s) > 26) { p.add(name, "%s", s)->id = NOTHING + p.count; return; } char t[96]; sprintf_s(t, "%s: %s", name, s); p.add(t)->id = NOTHING + p.count; }   // short facts can be read without choosing the row
static void details(shell::Page& p)
{
    Game* f = find(p.data); if (!f) { p.state = shell::FAILED; strcpy_s(p.note, "This game is no longer here"); return; } const Game& g = *f; char s[260], t[64]; showName(t, sizeof t, g); strncpy_s(p.title, t, _TRUNCATE); strcpy_s(p.a, "Play"); strcpy_s(p.y, "Delete");
    const Played* h = history(g.facts.title); shell::Row* r = p.add("Play", "%s", g.original ? "Original Xbox game" : !g.type ? "Extracted game" : g.type == T_DEMAND ? "Games on demand" : g.type == T_ARCADE ? "Arcade game" : g.type == T_DEMO ? "Demo" : g.type == T_DISC ? "Installed disc, needs the disc" : g.type == T_ORIGINAL ? "Original Xbox game" : "Indie game"); r->id = NOTHING;
    if (g.sized) { sizeText(s, sizeof s, g.size); info(p, "Size", "%s", s); } else info(p, "Size", "being measured");
    if (h && h->last.dwHighDateTime) { SYSTEMTIME a; int d; if (local(h->last, a, d)) { if (d <= 1) info(p, "Last played", "%s, %u:%02u", d < 1 ? "Today" : "Yesterday", a.wHour, a.wMinute); else info(p, "Last played", "%u %s %u", a.wDay, kMonths[a.wMonth - 1], a.wYear); } }
    if (h && h->achievements) { sprintf_s(s, "Achievements: %u of %u", h->earned, h->achievements); p.add(s, "%u of %u G", h->pointsEarned, h->points)->id = NOTHING + p.count; }
    const Update* u = NULL; for (int i = 0; i < updateCount; i++) if (updates[i].title == g.facts.title && g.facts.title && (updates[i].media == g.facts.media || !g.facts.media) && (!u || updates[i].version > u->version)) u = &updates[i]; if (u) info(p, "Title update", "%u.%u.%u.%u", u->version >> 28, u->version >> 24 & 15, u->version >> 8 & 0xffff, u->version & 255);
    if (g.facts.discs > 1) info(p, "Disc", "%u of %u", g.facts.disc, g.facts.discs); if (g.facts.title) info(p, "Title ID", "%08X", g.facts.title);
    friendly(g.path, s, sizeof s); if (!g.type) { char* e = strrchr(s, '\\'); if (e) *e = 0; } const size_t n = strlen(s); info(p, "Location", "%s%s", n > 62 ? "..." : "", n > 62 ? s + n - 59 : s);
    static ULONGLONG shown; static DWORD when; if (!g.type && !scanning && measured != f && (!g.sized || shown != g.key || GetTickCount() - when > 60000)) { shown = g.key; when = GetTickCount(); if (!unpacking) { jobCount = 0; measure(*f); } }   // the one on screen first, and again when it is opened later: it may have been copied only half when it was found
}
static void fill(shell::Page& p) { if (p.kind == TOP) top(p); else if (p.kind == DETAILS) details(p); else group(p); }

static shell::Result destroy(Game& g)
{
    char folder[260], s[260], size[32], q[256]; strcpy_s(folder, g.path); if (!g.type) *strrchr(folder, '\\') = 0; friendly(folder, s, sizeof s); if (g.sized) sizeText(size, sizeof size, g.size); if (!g.type && !allowed(folder)) { shell::toast("%s cannot be deleted from here", s); return shell::STAY; }
    _snprintf_s(q, _TRUNCATE, "Delete %s?%s%s%s Saved games stay.%s%s", g.name(), g.sized ? " This frees " : "", g.sized ? size : "", g.sized ? "." : "", g.type ? "" : " Folder: ", g.type ? "" : s); if (!shell::ask(q, "Delete", "Keep", true)) return shell::STAY;
    const bool changed = scanning; if (measured) measured = NULL; jobCount = 0; scanning = false; if (unpacking) { unpacker.finish(); unpacking = false; } char text[96]; _snprintf_s(text, _TRUNCATE, "Deleting %s", g.name()); bool ok; ULONGLONG gone = 0; shell::progress(text, -1);
    if (g.type) { const DWORD e = !refreshDevice(g) ? ERROR_DEVICE_NOT_CONNECTED : XamContentDeleteInternal ? XamContentDeleteInternal(&g.content, NULL) : ERROR_NOT_SUPPORTED; ok = !e; if (e) { const char* w = whyNot(e); if (w) shell::toast("Not deleted: %.60s %s", g.name(), w); else shell::toast("Not deleted: %.60s, error %u", g.name(), e); } }
    else { ok = erase(folder, g.sized ? g.size : 0, gone, text, 0); if (!ok) shell::toast(gone ? "Stopped. Part of %s is already deleted" : "%s was not deleted", g.name()); }
    shell::progressEnd(); if (ok) { shell::toast("%s deleted", g.name()); forget(&g); } if (changed || !ok) scan(); return ok ? shell::BACK : shell::REFRESH;
}
static shell::Result act(const shell::Page& p, int row, WORD button)
{
    if (p.kind != DETAILS && row < 0) return shell::STAY; if (p.kind != DETAILS && p.rows[row].id == PLAY_DISC) return button == XINPUT_GAMEPAD_A ? startDisc() : shell::STAY; if (p.kind != DETAILS && p.rows[row].id != DETAILS) return shell::STAY;
    Game* g = find(p.kind == DETAILS ? p.data : p.rows[row].data); if (!g) return shell::REFRESH; if (button == XINPUT_GAMEPAD_A) return start(*g); if (button == XINPUT_GAMEPAD_X) return p.kind == DETAILS ? shell::STAY : shell::OPEN;
    if (button != XINPUT_GAMEPAD_Y || p.kind == TOP) return shell::STAY; const shell::Result r = destroy(*g); return r == shell::BACK && p.kind != DETAILS ? shell::REFRESH : r;
}
static HANDLE news;
#ifdef TEST_UNPACK                                                                      // reads every folder game out of its program, cached or not, and says where the time goes
static void speed()
{
    LARGE_INTEGER q; QueryPerformanceFrequency(&q); const double k = 1000.0 / q.QuadPart; double all = 0; int n = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < count; i++)
    {
        Game& g = *list[i]; if (g.type) continue; Facts f; Resource r; Png p; ZeroMemory(&p, sizeof p); LARGE_INTEGER a, b, c; QueryPerformanceCounter(&a); File* open = NULL; if (!readProgram(g.path, f, &r, &open)) { delete open; continue; } QueryPerformanceCounter(&b);
        tRead = tAes = 0; bytesIn = 0; const bool ok = unpacker.begin(g.path, r, open); int s = ok ? 0 : -1; while (ok && !(s = unpacker.step())); Facts x; ZeroMemory(&x, sizeof x); if (s > 0) readResource(unpacker.out, unpacker.r.size, x, &p); const DWORD img = unpacker.image, res = r.at; if (ok) unpacker.finish(); QueryPerformanceCounter(&c);
        DWORD check = 2166136261u; for (DWORD z = 0; z < p.size; z++) check = (check ^ p.bytes[z]) * 16777619u; for (const char* z = x.name; *z; z++) check = (check ^ (BYTE)*z) * 16777619u; const double ms = (c.QuadPart - a.QuadPart) * k; if (pass) all += ms, n++; sys::logf("UNPACK pass %d %-22.22s packing %d crypt %d result %d picture %u  image %u KB, resource at %u KB, %u KB in | head %.1f read %.1f aes %.1f rest %.1f total %.1f ms sum %08x\n", pass, g.folder, r.packing, r.encrypted, s, p.size, img >> 10, res >> 10, (DWORD)(bytesIn >> 10), (b.QuadPart - a.QuadPart) * k, tRead * k, tAes * k, (c.QuadPart - b.QuadPart) * k - (tRead + tAes) * k, ms, check); p.drop();
    }
    sys::logf("UNPACK done, %d programs in %.1f ms\n", n, all);
}
#endif
static bool idle() { return work(SLICE); }
#if defined(TEST_GAMES) && TEST_GAMES == 5
static DWORD stamp() { return 1; }
#else
static DWORD stamp()                                                                     // once a second: look, work a little, say whether something on screen may have changed
{
    DWORD id; ULONG_PTR param; bool again = false; if (news) while (XNotifyGetNext(news, 0, &id, &param)) if (id == XN_SYS_STORAGEDEVICESCHANGED || id == XN_LIVE_CONTENT_INSTALLED) again = true; static bool wanted; if (again) wanted = true; if (wanted && !scanning) { wanted = false; scan(); }
    if (readDisc()) serial++; readPlayed(); static DWORD saved; if (dirty && scanning && !unpacking && GetTickCount() - saved > 6000) { save(); saved = GetTickCount(); }   // a scan cut short is not lost
    SYSTEMTIME now; GetLocalTime(&now); return serial << 5 | now.wDay;
}
#endif
#ifdef TEST_GAMES
#include "games_test.h"
#endif
static void load()
{
#ifdef GAMES_TEST_DATA
    CreateDirectoryA("game:\\testdata", NULL);
#endif
    news = XNotifyCreateListener(XNOTIFY_SYSTEM | XNOTIFY_LIVE);
#if defined(TEST_GAMES) && TEST_GAMES == 5
    pretend(); return;
#endif
#ifdef TEST_GAMES
    DeleteFileA("game:\\testdata\\folders.txt");                                        // so the test sees the standard list
#endif
    loadLogos(); restore();
#ifdef TEST_UNPACK
    speed(); 
#endif
    readPlayed(); readDisc(); scan();
#if defined(TEST_GAMES) && TEST_GAMES == 4
    samples();
#elif defined(TEST_GAMES)
    test();
#endif
}
static const shell::Tab tab = { load, fill, act, NULL, stamp, idle };
}
