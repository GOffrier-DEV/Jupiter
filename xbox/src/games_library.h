// The library: what is installed, found in small steps so the worker is never held for long, and remembered in library.bin.
// Where packages lie is asked from XAM (device paths, package records); which files are new is seen from the folders, so only new packages are opened.
#pragma once
#include "games_files.h"
#include "games_xbe.h"
#ifndef PACKAGE_SIGN                                                                     // stand-in until package_sign.h is included before this file: true = homebrew, listed by the Homebrew tab
static bool homebrewPackage(const char*) { return false; }
#endif
namespace games
{
#ifndef GAMES_DATA                                                                       // test builds leave the real files alone
#if defined(TEST_DUMP) || defined(TEST_PAD) || defined(TEST_TAB) || defined(TEST_GAMES) || defined(TEST_SHOTS) || defined(TEST_BENCH)
#define GAMES_DATA "game:\\testdata\\"
#define GAMES_TEST_DATA
#else
#define GAMES_DATA "game:\\"
#endif
#endif
enum { T_FOLDER = 0, T_DISC = 0x4000, T_ORIGINAL = 0x5000, T_DEMAND = 0x7000, T_DEMO = 0x80000, T_UPDATE = 0xB0000, T_ARCADE = 0xD0000, T_XNA = 0xE0000, T_INDIE = 0x2000000 };   // content types; 0 = an extracted game
enum { MAX_GAMES = 768, SLICE = 100 };                                                   // SLICE = ms of work a second
struct Content { XCONTENT_DATA data; BYTE more[512 - sizeof(XCONTENT_DATA)]; DWORD title() const { return *(const DWORD*)((const BYTE*)this + 320); } DWORD flags() const { return *(const DWORD*)((const BYTE*)this + 508); } };   // XCONTENT_DATA_INTERNAL of xam.xex; flags: 1 = incomplete, 2 = damaged
struct Game
{
    ULONGLONG key, size; DWORD type; Facts facts; char path[232], folder[64], shared[64]; Content content; FILETIME time; DWORD bytes; BYTE sized, seen, hidden, borrowed, original, tried, homebrew; Png icon;   // path = the XEX or the package; folder = the folder's name; original = a default.xbe; shared = the name other packages of the title give; borrowed = those were looked at; tried = its own resource was looked at
    const char* name() const;
};
struct Update { ULONGLONG key; DWORD title, media, version, bytes; FILETIME time; BYTE seen; };
struct Played { DWORD title, achievements, earned, points, pointsEarned, more[3]; FILETIME last; WCHAR name[64]; };   // 168 bytes, as XamUserCreateTitlesPlayedEnumerator writes them
XAM_PROC(1553, DWORD, (DWORD device, char* path, DWORD size, BOOL slash), XamContentGetDeviceVolumePath);
XAM_PROC(633, DWORD, (ULONGLONG xuid, DWORD device, DWORD type, DWORD title, HANDLE* e), XamContentAggregateCreateEnumerator);   // xuid 0, device 0 = any
XAM_PROC(592, DWORD, (HANDLE e, DWORD flags, void* to, DWORD size, DWORD* got, XOVERLAPPED* o), XamEnumerate);
XAM_PROC(605, DWORD, (DWORD types, DWORD flags, DWORD items, DWORD* size, HANDLE* e), XamContentCreateDeviceEnumerator);
XAM_PROC(755, DWORD, (DWORD title, DWORD user, ULONGLONG xuid, DWORD start, DWORD items, DWORD* size, HANDLE* e), XamUserCreateTitlesPlayedEnumerator);
XAM_PROC(625, DWORD, (const char* root, const void* content, DWORD flags, DWORD* disposition, DWORD* licence, DWORD cache, ULONGLONG size, XOVERLAPPED* o), XamContentCreateInternal);
XAM_PROC(624, DWORD, (const void* content, XOVERLAPPED* o), XamContentDeleteInternal);
XAM_PROC(483, DWORD, (DWORD* media, DWORD* title, DWORD* extra), XamLoaderGetMediaInfoEx);

static Game* list[MAX_GAMES]; static int count; static Update updates[512]; static int updateCount; static Played* played; static int playedCount; static ULONGLONG playedBy;
static DWORD serial = 1, lastScan; static bool scanning, complete, dirty, broken; static int skippedPackages; static char roots[32][232], skips[32][232]; static int rootCount, skipCount;
static struct { DWORD media, title; char name[64]; Png icon; } disc;

static ULONGLONG hash(const char* s) { ULONGLONG h = 14695981039346656037ULL; for (; *s; s++) h = (h ^ (BYTE)tolower((BYTE)*s)) * 1099511628211ULL; return h; }
static ULONGLONG hash(const BYTE* s, DWORD n) { ULONGLONG h = 14695981039346656037ULL; while (n--) h = (h ^ *s++) * 1099511628211ULL; return h; }
static Game* find(ULONGLONG key) { for (int i = 0; i < count; i++) if (list[i]->key == key) return list[i]; return NULL; }
static const Played* history(DWORD title) { for (int i = 0; title && i < playedCount; i++) if (played[i].title == title) return &played[i]; return NULL; }
// Packages another homebrew of the user makes as shortcuts: seen on the console as PRISM_ and eight digits. They are never opened, listed, counted or deleted here, and its drive is left out as well.
static bool foreign(const char* name) { return !_strnicmp(name, "PRISM_", 6) || !_strnicmp(name, "PRSM", 4); }
static const char* playedName(DWORD title) { const Played* p = history(title); static char s[64]; if (!p) return ""; tidy(s, sizeof s, p->name, 64); return s; }
const char* Game::name() const { if (facts.name[0]) return facts.name; if (shared[0]) return shared; const char* p = playedName(facts.title); return p[0] ? p : folder; }
static void remove(int i) { list[i]->icon.drop(); delete list[i]; for (count--; i < count; i++) list[i] = list[i + 1]; serial++; dirty = true; }
static void remove(Game* g) { for (int i = 0; i < count; i++) if (list[i] == g) { remove(i); return; } }

// ---- folders.txt
static void readFolders()
{
    static const char standard[] = "; Folders with extracted games. Each game is a folder with a default.xex (or default.xbe), directly in the folder named here or one level deeper.\r\n; Drives: HDD: (the hard drive; the PC tools show HDD:\\DEVKIT as E:), USB0:, USB1:, USB2:. A line that begins with - leaves a folder out.\r\nHDD:\\Games\r\nHDD:\\Xbox1\r\nHDD:\\Xbox\r\nHDD:\\DEVKIT\r\n-HDD:\\DEVKIT\\Homebrew\r\n-HDD:\\DEVKIT\\dumps\r\nUSB0:\\Games\r\nUSB1:\\Games\r\nUSB2:\\Games\r\n";
    static char text[8192]; DWORD got = 0; HANDLE h = CreateFileA(GAMES_DATA "folders.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        got = sizeof standard - 1; memcpy(text, standard, got); if (GetLastError() == ERROR_FILE_NOT_FOUND) { h = CreateFileA(GAMES_DATA "folders.txt", GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL); DWORD n; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, standard, got, &n, NULL); CloseHandle(h); } }
    }
    else { ReadFile(h, text, sizeof text - 1, &got, NULL); CloseHandle(h); }
    text[got] = 0; rootCount = skipCount = 0; char* next = NULL; char* s = text; if (!memcmp(s, "\xEF\xBB\xBF", 3)) s += 3;
    for (s = strtok_s(s, "\r\n", &next); s; s = strtok_s(NULL, "\r\n", &next))
    {
        while (*s == ' ' || *s == '\t') s++; const bool skip = *s == '-'; if (skip) s++; if (!*s || *s == ';' || *s == '#') continue; size_t n = strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\\' || s[n - 1] == '\t')) s[--n] = 0;
        int& c = skip ? skipCount : rootCount; char (*to)[232] = skip ? skips : roots; if (c == 32 || !devicePath(s, to[c], 232)) { sys::logf("GAMES folders.txt: cannot use %s\n", s); continue; }
        bool known = false; for (int i = 0; i < c; i++) if (!_stricmp(to[i], to[c])) known = true; if (!known) c++;
    }
}
static bool skipped(const char* path) { for (int i = 0; i < skipCount; i++) if (under(path, skips[i])) return true; return false; }

// ---- library.bin: head, games each followed by its picture, updates
struct Head { DWORD magic, layout, games, updates; ULONGLONG check; };
enum { MAGIC = 'JLIB', LAYOUT = 5 << 24 | sizeof(Game) << 8 | sizeof(Update) };
static void save()
{
    DWORD n = sizeof(Head) + updateCount * sizeof(Update); for (int i = 0; i < count; i++) n += sizeof(Game) + list[i]->icon.size; BYTE* b = new BYTE[n]; BYTE* p = b + sizeof(Head);
    for (int i = 0; i < count; i++) { memcpy(p, list[i], sizeof(Game)); p += sizeof(Game); memcpy(p, list[i]->icon.bytes, list[i]->icon.size); p += list[i]->icon.size; } memcpy(p, updates, updateCount * sizeof(Update));
    const Head h = { MAGIC, LAYOUT, count, updateCount, hash(b + sizeof(Head), n - sizeof(Head)) }; memcpy(b, &h, sizeof h); DWORD got = 0;
    HANDLE f = CreateFileA(GAMES_DATA "library.bin", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f != INVALID_HANDLE_VALUE) { WriteFile(f, b, n, &got, NULL); CloseHandle(f); } delete[] b; dirty = false; sys::logf("GAMES library.bin %u of %u bytes, %d games\n", got, n, count);
}
static void restore()
{
    HANDLE f = CreateFileA(GAMES_DATA "library.bin", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; const DWORD n = GetFileSize(f, NULL); DWORD got = 0; if (n < sizeof(Head) || n > 32 << 20) { CloseHandle(f); return; }
    BYTE* b = new BYTE[n]; ReadFile(f, b, n, &got, NULL); CloseHandle(f); const Head h = *(Head*)b; const BYTE *p = b + sizeof h, *end = b + n;
    if (got == n && h.magic == MAGIC && h.layout == LAYOUT && h.games <= MAX_GAMES && h.updates <= 512 && h.check == hash(p, n - sizeof h))
    {
        for (DWORD i = 0; i < h.games && p + sizeof(Game) <= end; i++) { Game* g = new Game; memcpy(g, p, sizeof *g); p += sizeof *g; const DWORD k = g->icon.size; g->icon.bytes = NULL; g->icon.size = 0; if (p + k > end) { delete g; break; } if (k) g->icon.set(p, k); p += k; list[count++] = g; }
        if (p + h.updates * sizeof(Update) == end) { memcpy(updates, p, h.updates * sizeof(Update)); updateCount = h.updates; } complete = count > 0;
    }
    delete[] b;
}

// ---- who played what
static void readPlayed()
{
    ULONGLONG who = 0; DWORD user = 0; for (; user < 4; user++) if (XUserGetSigninState(user) != eXUserSigninState_NotSignedIn) { XUserGetXUID(user, &who); break; }
    if (who == playedBy) return; playedBy = who; playedCount = 0; serial++; if (!who || !XamUserCreateTitlesPlayedEnumerator || !XamEnumerate) return;
    enum { MOST = 1000 }; if (!played) played = new Played[MOST]; HANDLE e; DWORD size = 0, n = 0; if (XamUserCreateTitlesPlayedEnumerator(0, user, 0, 0, MOST, &size, &e)) return; if (!XamEnumerate(e, 0, played, sizeof(Played) * MOST, &n, NULL)) playedCount = min(n, (DWORD)MOST); CloseHandle(e);
}

// ---- work, a stack of small jobs
enum { ROOT, FOLDER, DEVICE, TITLE, KIND, PACKAGE, UPDATE, BORROW, FINISH, MEASURE, UNPACK, ART, SAVE };
struct Job { int op, level; ULONGLONG key; DWORD device, title, type; WIN32_FIND_DATAA file; char path[260]; };
static Job* jobs; static int jobCount, jobRoom; static Unpacker unpacker; static bool unpacking; static Game* measured; static ULONGLONG sum;   // measured = the game whose files are being added up
static Job* add(int op, const char* path)
{
    if (jobCount == jobRoom) { Job* b = new Job[jobRoom = jobRoom ? jobRoom * 2 : 256]; memcpy(b, jobs, jobCount * sizeof(Job)); delete[] jobs; jobs = b; } Job& j = jobs[jobCount++]; ZeroMemory(&j, sizeof j); j.op = op; strncpy_s(j.path, path, _TRUNCATE); return &j;
}
template<class F> static bool each(const char* folder, F& f) { char p[260], w[280]; if (_snprintf_s(p, _TRUNCATE, "%s\\*", folder) < 0) return false; WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(disk(p, w, sizeof w), &d); if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); if (e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND && under(folder, kDrives[0].device)) broken = true; return e == ERROR_FILE_NOT_FOUND; } do if (strcmp(d.cFileName, ".") && strcmp(d.cFileName, "..")) f(d); while (FindNextFileA(h, &d)); FindClose(h); return true; }
static bool isFolder(const WIN32_FIND_DATAA& d) { return (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
static ULONGLONG sizeOf(const WIN32_FIND_DATAA& d) { return (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; }
static Game* enter(const char* path, DWORD type, const WIN32_FIND_DATAA& d, bool& fresh)   // the entry for this file; fresh = it must be read
{
    const ULONGLONG key = hash(path); Game* g = find(key); if (g && g->bytes == d.nFileSizeLow && !CompareFileTime(&g->time, &d.ftLastWriteTime)) { g->seen = 1; fresh = false; return g; }
    if (!g) { if (count == MAX_GAMES) return NULL; g = new Game; list[count++] = g; } else g->icon.drop(); ZeroMemory(g, sizeof *g); g->key = key; g->type = type; strcpy_s(g->path, path); g->bytes = d.nFileSizeLow; g->time = d.ftLastWriteTime; g->seen = 1; fresh = dirty = true; return g;
}
static void scan()                                                                       // start over; what is known stays on screen meanwhile
{
    if (scanning) return; scanning = true; lastScan = GetTickCount(); jobCount = 0; measured = NULL; broken = false; skippedPackages = 0; if (unpacking) { unpacker.finish(); unpacking = false; } readFolders(); for (int i = 0; i < count; i++) list[i]->seen = 0; for (int i = 0; i < updateCount; i++) updates[i].seen = 0;
    add(FINISH, ""); HANDLE e; DWORD size; static XDEVICE_DATA d[16]; DWORD n = 0;
    if (XamContentCreateDeviceEnumerator && XamContentGetDeviceVolumePath && !XamContentCreateDeviceEnumerator(0, 0, 16, &size, &e)) { XEnumerate(e, d, sizeof d, &n, NULL); CloseHandle(e); }
    for (DWORD i = 0; i < n; i++) { char p[80] = ""; if (XamContentGetDeviceVolumePath(d[i].DeviceID, p, 64, FALSE) || strstr(p, "NetworkStorageCache") || strstr(p, "Prsm")) continue; char name[64]; sys::narrow(name, 64, d[i].wszFriendlyName); if (foreign(name)) continue; strcat_s(p, "Content\\0000000000000000"); add(DEVICE, p)->device = d[i].DeviceID; }
    for (int i = rootCount; i--;) add(ROOT, roots[i]);
}
struct RootList { const Job& j; void operator()(const WIN32_FIND_DATAA& d) { char p[260]; if (!isFolder(d) || _snprintf_s(p, _TRUNCATE, "%s\\%s", j.path, d.cFileName) < 0 || skipped(p)) return; add(FOLDER, p)->level = j.level + 1; } };
// Development builds rarely are called default.xex. Under HDD:\DEVKIT the program named after its folder counts, else the first one that is not a debug, team or profiling variant, else the first.
static bool devFolder(const char* path) { static const char at[] = "\\Device\\Harddisk0\\Partition1\\DEVKIT\\"; return !_strnicmp(path, at, sizeof at - 1); }
struct DevList
{
    const char* folder; WIN32_FIND_DATAA* best; int rank;
    void operator()(const WIN32_FIND_DATAA& d)
    {
        const size_t n = strlen(d.cFileName), f = strlen(folder); if (isFolder(d) || n < 5 || _stricmp(d.cFileName + n - 4, ".xex")) return; char low[64]; strncpy_s(low, d.cFileName, _TRUNCATE); _strlwr_s(low);
        const int k = n == f + 4 && !_strnicmp(d.cFileName, folder, f) ? 3 : strstr(low, "debug") || strstr(low, "team") || strstr(low, "test") || strstr(low, "profile") || strstr(low, "_ltcg") ? 1 : 2; if (k > rank) { rank = k; *best = d; }
    }
};
static bool devProgram(const char* path, char* program, WIN32_FIND_DATAA& d) { DevList l = { strrchr(path, '\\') + 1, &d, 0 }; each(path, l); if (l.rank) _snprintf_s(program, 260, _TRUNCATE, "%s\\%s", path, d.cFileName); return l.rank > 0; }
static void folder(const Job& j)
{
    char p[260], w[280]; if (strlen(j.path) > 215) return; WIN32_FIND_DATAA d; bool found = false, old = false;
    for (int k = 0; k < 2 && !found; k++) { old = k == 1; sprintf_s(p, "%s\\%s", j.path, old ? "default.xbe" : "default.xex"); HANDLE h = FindFirstFileA(disk(p, w, sizeof w), &d); if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); if (e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND && under(j.path, kDrives[0].device)) broken = true; } else { found = !isFolder(d); FindClose(h); } }
    if (!found) old = false; if (!found && devFolder(j.path)) found = devProgram(j.path, p, d);
    if (!found) { if (j.level < 2) add(ROOT, j.path)->level = j.level; return; }
    bool fresh; Game* g = enter(p, T_FOLDER, d, fresh); if (!g || !fresh) return; strcpy_s(g->folder, strrchr(j.path, '\\') + 1); g->original = old; Resource r; ZeroMemory(&r, sizeof r); if (!(old ? readOriginal(p, g->facts, &g->icon) : readProgram(p, g->facts, &r))) { sys::logf("GAMES not a program for this console: %s\n", p); remove(g); return; }
    if (!old) { Job* n = add(ART, p); n->key = g->key; n->level = r.size && !r.encrypted; } serial++;
}
static void art(const Job& j)                                                            // the disc's own artwork package, which the dashboard shows for a disc
{
    Game* g = find(j.key); if (!g) return; char p[260]; strcpy_s(p, j.path); strcpy_s(strrchr(p, '\\') + 1, 8, "nxeart"); Facts a; if (readPackage(p, a, &g->icon) && a.title == g->facts.title) strcpy_s(g->facts.name, a.titleName[0] ? a.titleName : a.name);
    if (j.level && (!g->facts.name[0] || !g->icon.bytes)) add(UNPACK, j.path)->key = g->key; serial++; dirty = true;
}
static void sift();
static void unpack(const Job& j)                                                         // name and picture out of the program itself
{
    static DWORD since; Game* g = find(j.key); if (!unpacking) { Facts f; Resource r; File* open = NULL; if (!g || !readProgram(j.path, f, &r, &open)) { delete open; return; } g->tried = 1; dirty = true; if (!unpacker.begin(j.path, r, open)) return; unpacking = true; since = GetTickCount(); }
    const int k = unpacker.step(); if (!k) { if (g) g->tried = 0; add(UNPACK, j.path)->key = j.key; return; } if (g) { g->tried = 1; if (k > 0) readResource(unpacker.out, unpacker.r.size, g->facts, &g->icon); if (!g->icon.bytes) { char p[260]; Facts a; strcpy_s(p, g->path); strcpy_s(strrchr(p, '\\') + 1, 8, "nxeart"); readPackage(p, a, &g->icon); } serial++; dirty = true; sys::logf("GAMES read %s from its program: result %d, picture %u bytes, %u ms\n", g->folder, k, g->icon.size, GetTickCount() - since); } unpacker.finish(); unpacking = false; if (!scanning) sift(); if (!jobCount && dirty) add(SAVE, "");
}
struct DeviceList { const Job& j; void operator()(const WIN32_FIND_DATAA& d) { char* end; const DWORD t = strtoul(d.cFileName, &end, 16); if (!isFolder(d) || strlen(d.cFileName) != 8 || *end || t == 0xFFFE07DF) return; char p[260]; sprintf_s(p, "%s\\%s", j.path, d.cFileName); Job* n = add(TITLE, p); n->device = j.device; n->title = t; } };
struct TitleList
{
    const Job& j; void operator()(const WIN32_FIND_DATAA& d)
    {
        char* end; const DWORD t = strtoul(d.cFileName, &end, 16); if (!isFolder(d) || *end) return; const bool game = t == T_DEMAND || t == T_DISC || t == T_ORIGINAL || t == T_DEMO || t == T_ARCADE || t == T_XNA || t == T_INDIE || t == T_UPDATE;
        bool poor = false; for (int i = 0; i < count; i++) if (!list[i]->type && list[i]->facts.title == j.title && !list[i]->borrowed && (!list[i]->facts.name[0] || !list[i]->icon.bytes)) poor = true; if (!game && !(poor && t == 2)) return;
        char p[260]; sprintf_s(p, "%s\\%s", j.path, d.cFileName); if (game) { Job* n = add(KIND, p); n->device = j.device; n->title = j.title; n->type = t; } if (poor) { Job* n = add(BORROW, p); n->title = j.title; n->type = t; }
    }
};
struct KindList { const Job& j; void operator()(const WIN32_FIND_DATAA& d) { char p[260]; if (isFolder(d) || _snprintf_s(p, _TRUNCATE, "%s\\%s", j.path, d.cFileName) < 0 || strlen(p) > 231) return; if (foreign(d.cFileName)) { skippedPackages++; return; } Job* n = add(j.type == T_UPDATE ? UPDATE : PACKAGE, p); n->device = j.device; n->title = j.title; n->type = j.type; n->file = d; } };
struct Sum { ULONGLONG n; void operator()(const WIN32_FIND_DATAA& d) { n += sizeOf(d); } };
static void package(const Job& j)
{
    bool fresh; Game* g = enter(j.path, j.type, j.file, fresh); if (!g) return; char w[280]; g->homebrew = (j.type == T_DEMO || j.type == T_ARCADE) && homebrewPackage(disk(j.path, w, sizeof w)); if (!fresh) return; HANDLE e; bool ok = false; const char* file = strrchr(j.path, '\\') + 1;
    if (XamContentAggregateCreateEnumerator && XamEnumerate && !XamContentAggregateCreateEnumerator(0, j.device, j.type, j.title, &e)) { Content c; DWORD n; while (!ok && !XamEnumerate(e, 0, &c, sizeof c, &n, NULL) && n) if (!_strnicmp(c.data.szFileName, file, XCONTENT_MAX_FILENAME_LENGTH) && c.data.DeviceID == j.device) { g->content = c; ok = true; } CloseHandle(e); }
    ok = ok && readPackage(j.path, g->facts, &g->icon); if (!ok) { sys::logf("GAMES not a usable package: %s\n", j.path); remove(g); return; }
    char p[260]; sprintf_s(p, "%s.data", j.path); Sum s = { sizeOf(j.file) }; if (j.type == T_DEMAND || j.type == T_DISC || j.type == T_ORIGINAL) each(p, s); g->size = s.n; g->sized = 1; serial++;
}
static void update(const Job& j)
{
    const ULONGLONG key = hash(j.path); Update* u = NULL; for (int i = 0; i < updateCount; i++) if (updates[i].key == key) u = &updates[i]; if (u && u->bytes == j.file.nFileSizeLow && !CompareFileTime(&u->time, &j.file.ftLastWriteTime)) { u->seen = 1; return; }
    if (!u) { if (updateCount == 512) return; u = &updates[updateCount++]; } ZeroMemory(u, sizeof *u); Facts f; readPackage(j.path, f, NULL); u->key = key; u->title = f.title; u->media = f.media; u->version = f.version; u->bytes = j.file.nFileSizeLow; u->time = j.file.ftLastWriteTime; u->seen = 1; dirty = true; serial++;
}
struct FirstFile { char name[64]; void operator()(const WIN32_FIND_DATAA& d) { if (!name[0] && !isFolder(d) && !foreign(d.cFileName)) strncpy_s(name, d.cFileName, _TRUNCATE); } };
static void borrow(const Job& j)                                                         // an extracted game without a name or picture of its own: another package of the same title has both
{
    FirstFile first = { "" }; each(j.path, first); if (!first.name[0]) return; char p[260]; if (_snprintf_s(p, _TRUNCATE, "%s\\%s", j.path, first.name) < 0) return; Facts f; Png icon = { NULL, 0 }; if (!readPackage(p, f, &icon)) return;
    for (int i = 0; i < count; i++) { Game& g = *list[i]; if (g.type || g.facts.title != j.title) continue; g.icon.set(icon.bytes, icon.size); if (!g.shared[0] && (j.type == 2 || j.type == T_UPDATE)) strcpy_s(g.shared, f.titleName); serial++; dirty = true; } icon.drop();
}
static bool twin(const Game& a, const Game& b) { return a.facts.title && a.facts.title == b.facts.title && a.facts.media == b.facts.media && a.facts.disc == b.facts.disc && a.facts.version == b.facts.version && !_stricmp(a.name(), b.name()); }
static void sift()                                                                       // hides what would stand in the list twice
{
    for (int i = 0; i < count; i++)
    {
        Game& g = *list[i]; const BYTE was = g.hidden; g.hidden = g.homebrew; for (int k = 0; k < count && !g.hidden; k++) { const Game& o = *list[k]; if (k == i || o.hidden || !twin(g, o)) continue; if (!g.type != !o.type ? !g.type : g.type && k < i && g.type == o.type) g.hidden = 1; }   // of a package and a folder with the same game the package stays
        if (g.hidden != was) { serial++; dirty = true; }
    }
}
struct MeasureList { const Job& j; void operator()(const WIN32_FIND_DATAA& d) { if (!isFolder(d)) { sum += sizeOf(d); return; } char p[260]; if (_snprintf_s(p, _TRUNCATE, "%s\\%s", j.path, d.cFileName) >= 0) add(MEASURE, p)->key = j.key; } };
static void measure(Game& g) { measured = &g; sum = 0; char p[260]; strcpy_s(p, g.path); *strrchr(p, '\\') = 0; add(MEASURE, p)->key = g.key; }   // how large an extracted game is: every file of it
static void finish()
{
    if (broken) sys::logf("GAMES a folder could not be read, nothing is taken off the list\n"); for (int i = count; !broken && i--;) if (!list[i]->seen) remove(i); int n = 0; for (int i = 0; i < updateCount; i++) if (updates[i].seen || broken) updates[n++] = updates[i]; if (n != updateCount) { updateCount = n; dirty = true; serial++; }
    for (int i = 0; i < count; i++) if (!list[i]->type) list[i]->borrowed = 1;
    // what no plain source has is taken out of the program, after everything else
    for (int i = 0; i < count; i++) for (int k = 0; k < count; k++) { Game &g = *list[i], &o = *list[k]; if (!g.type && !g.original && !g.tried && g.facts.title != o.facts.title && g.icon.bytes && o.icon.bytes && g.icon.size == o.icon.size && !memcmp(g.icon.bytes, o.icon.bytes, g.icon.size)) { g.icon.drop(); break; } }   // Modern Warfare 2 has the picture of Call of Duty 4 in its artwork package: two games with one picture ask the program itself
    for (int i = count; i--;) { Game& g = *list[i]; if (!g.type && !g.original && !g.tried && (!g.facts.name[0] || !g.icon.bytes)) add(UNPACK, g.path)->key = g.key; }
    sift(); scanning = false; if (!complete) serial++; complete = true; if (dirty) add(SAVE, ""); sys::logf("GAMES scan finished after %u ms, %d entries, %d foreign packages skipped\n", GetTickCount() - lastScan, count, skippedPackages);
}
static bool step()                                                                       // one small job; false: nothing left to do
{
    if (!jobCount)
    {
        if (measured) { Game* g = measured; measured = NULL; if (g->size != sum || !g->sized) { g->size = sum; g->sized = 1; dirty = true; serial++; } return true; }
        for (int i = 0; i < count; i++) if (!list[i]->sized) { measure(*list[i]); return true; } if (dirty) { add(SAVE, ""); return true; } return false;
    }
    const Job j = jobs[--jobCount];
#ifdef TEST_GAMES
    struct Clock { const Job& j; DWORD t; ~Clock() { if (GetTickCount() - t > 60) sys::logf("GAMES job %d took %u ms %s\n", j.op, GetTickCount() - t, j.path); } } clock = { j, GetTickCount() };
#endif
    switch (j.op)
    {
    case ROOT: { RootList f = { j }; each(j.path, f); break; } case FOLDER: folder(j); break; case DEVICE: { DeviceList f = { j }; each(j.path, f); break; } case TITLE: { TitleList f = { j }; each(j.path, f); break; }
    case KIND: { KindList f = { j }; each(j.path, f); break; } case PACKAGE: package(j); break; case UPDATE: update(j); break; case BORROW: borrow(j); break; case MEASURE: { MeasureList f = { j }; each(j.path, f); break; } case UNPACK: unpack(j); break; case ART: art(j); break; case SAVE: save(); break; case FINISH: finish(); break;
    }
    return true;
}
static bool work(DWORD ms)                                                               // a job is only begun when it will probably fit into what is left
{
    const DWORD t = GetTickCount(); for (;;) { if (!step()) return false; const int next = jobCount ? jobs[jobCount - 1].op : 0; if (GetTickCount() - t + (next == UNPACK ? 80 : next == SAVE ? ms : 45) >= ms) return true; }   // the list may be empty here
}
static void forget(Game* g) { if (measured == g) { measured = NULL; jobCount = 0; } remove(g); if (scanning) { scanning = false; jobCount = 0; } sift(); save(); }   // after deleting; a scan under way starts over with the next one

static bool readDisc()                                                                   // true: another disc, or none
{
    DWORD media = 0, title = 0, extra = 0; if (!XamLoaderGetMediaInfoEx) return false; XamLoaderGetMediaInfoEx(&media, &title, &extra); if (media != 1 && media != 2) media = title = 0; if (media == disc.media && title == disc.title) return false;   // 1 = Xbox 360 game, 2 = original Xbox game
    disc.icon.drop(); ZeroMemory(&disc, sizeof disc); disc.media = media; disc.title = title; if (!media) return true; Facts f; if (readPackage("\\Device\\CdRom0\\nxeart", f, &disc.icon)) strcpy_s(disc.name, f.titleName[0] ? f.titleName : f.name);
    if (!disc.name[0] && media == 2 && readOriginal("\\Device\\CdRom0\\default.xbe", f, &disc.icon)) strcpy_s(disc.name, f.name); if (!disc.name[0]) strcpy_s(disc.name, playedName(title)); return true;
}
}
