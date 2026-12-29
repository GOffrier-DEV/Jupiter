// Emulators and other homebrew programs: every program file in the usual folders of every drive, with what the file says about itself.
#pragma once
namespace homebrew
{
struct App { char path[PATH], name[48]; int group; ULONGLONG size; short image; bool package; }; enum { MAX_APPS = 300, EMULATOR = 0, PROGRAM = 1, OTHER = 2 };
static App* apps; static int appCount; static bool appsKnown;                            // worker thread only
static bool hasWord(const char* text, const char* const* words) { char t[PATH]; strncpy_s(t, text, _TRUNCATE); _strlwr_s(t); for (; *words; words++) if (strstr(t, *words)) return true; return false; }

static int groupOf(const char* text, const char* more)
{
    static const char* const kEmulators[] = { "emulator", "\\emu", "retroarch", "libretro", "snes", "fceu", "nes360", "vba", "gba", "genesis", "genplus", "mame", "fba", "fbanext", "finalburn", "mupen", "n64", "pcsx", "psx", "dosbox", "scumm", "stella", "mednafen", "atari", "neogeo", "dreamcast", "xenia", "cps", "wonderswan", "pcengine", "hugo", NULL };
    static const char* const kOthers[] = { "test", "debug", "trace", "sample", "demo", "backup", NULL }; return hasWord(text, kEmulators) || hasWord(more, kEmulators) ? EMULATOR : hasWord(text, kOthers) ? OTHER : PROGRAM;
}
// What programs say about themselves in their title resource, name and picture, read by the Games tab's code (games_files.h, games_crypt.h, games_lzx.h; plain where the file is plain,
// decrypted in memory where it is not, and only as far as the resource). The answers are kept in homebrew.bin, so a program is opened once; READER goes up when the reader learns something
// new, and then every entry without a picture gets one more try.
enum { READER = 2, MAX_KNOWN = 600, KNOWN_MAGIC = 'JHBP' };
struct KnownHead { ULONGLONG key; DWORD tried, picture; char name[48]; }; struct Known { KnownHead h; BYTE* picture; }; static Known known[MAX_KNOWN]; static int knownCount; static bool knownRead, knownNew;
#if defined TEST_HB || defined TEST_PAD
static const char* const kKnown = "game:\\testdata\\homebrew.bin";
#else
static const char* const kKnown = "game:\\homebrew.bin";
#endif
static ULONGLONG sumOf(const BYTE* b, DWORD n) { ULONGLONG h = 14695981039346656037ull; while (n--) h = (h ^ *b++) * 1099511628211ull; return h; }
static void loadKnown()                                                                  // head: magic, count, sum of the rest; then the entries, each followed by its picture
{
    if (knownRead) return; knownRead = true; const ULONGLONG size = fileSize(kKnown); if (size == ~0ull || size < 16 || size > 8 << 20) return; BYTE* b = (BYTE*)malloc((size_t)size); DWORD n = 0; if (!b) return;
    if (readSmall(kKnown, (char*)b, (DWORD)size, n) && *(DWORD*)b == KNOWN_MAGIC && *(ULONGLONG*)(b + 8) == sumOf(b + 16, n - 16))
        for (DWORD at = 16, left = *(DWORD*)(b + 4); left-- && at + sizeof(KnownHead) <= n && knownCount < MAX_KNOWN;) { Known& k = known[knownCount]; memcpy(&k.h, b + at, sizeof k.h); at += sizeof k.h; if (k.h.picture > 0x4000 || k.h.picture > n - at) break; k.h.name[47] = 0; k.picture = k.h.picture ? (BYTE*)malloc(k.h.picture) : NULL; if (k.h.picture && !k.picture) break; if (k.picture) memcpy(k.picture, b + at, k.h.picture); at += k.h.picture; knownCount++; }
    free(b);
}
static void saveKnown()
{
    if (!knownNew) return; knownNew = false; DWORD n = 16; for (int i = 0; i < knownCount; i++) n += sizeof(KnownHead) + known[i].h.picture; BYTE* b = (BYTE*)malloc(n); if (!b) return; DWORD at = 16;
    for (int i = 0; i < knownCount; i++) { memcpy(b + at, &known[i].h, sizeof(KnownHead)); at += sizeof(KnownHead); if (known[i].picture) memcpy(b + at, known[i].picture, known[i].h.picture); at += known[i].h.picture; }
    *(DWORD*)b = KNOWN_MAGIC; *(DWORD*)(b + 4) = knownCount; *(ULONGLONG*)(b + 8) = sumOf(b + 16, n - 16); if (!writeSmall(kKnown, (char*)b, n)) DeleteFileA(kKnown); free(b);
}
static bool titleOf(const char* path, char* name, int cap, short& image)                  // false: stopped by the user
{
    loadKnown(); WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return true; const ULONGLONG key = hashOf(path) ^ d.nFileSizeLow ^ (ULONGLONG)d.ftLastWriteTime.dwLowDateTime << 32 ^ d.ftLastWriteTime.dwHighDateTime; Known* k = NULL; for (int i = 0; i < knownCount && !k; i++) if (known[i].h.key == key) k = &known[i];
    if (!k || !k->picture && k->h.tried < READER)
    {
        char device[PATH + 64]; games::Facts f; games::Resource r; games::Png icon = { NULL, 0 }; const DWORD t = GetTickCount(); int result = -1, slices = 0; if (!native(path, device, sizeof device) || !games::readProgram(device, f, &r)) return true;
        if (r.size) { static games::Unpacker u; if (u.begin(device, r)) { while ((result = u.step()) == 0) { slices++; if (!shell::progress("Reading names and pictures", -1)) { u.finish(); return false; } } if (result > 0) games::readResource(u.out, u.r.size, f, &icon); u.finish(); } sys::logf("homebrew: %s %s, packing %u, result %d, picture %u bytes, %u ms in %d slices\n", leaf(path), r.encrypted ? "encrypted" : "plain", r.packing, result, icon.size, GetTickCount() - t, slices + 1); }
        if (!k) { if (knownCount == MAX_KNOWN) { free(known[0].picture); memmove(known, known + 1, (MAX_KNOWN - 1) * sizeof *known); knownCount--; } k = &known[knownCount++]; ZeroMemory(k, sizeof *k); k->h.key = key; }
        k->h.tried = READER; strncpy_s(k->h.name, f.name, _TRUNCATE); if (icon.size && (k->picture = (BYTE*)malloc(icon.size)) != NULL) { memcpy(k->picture, icon.bytes, icon.size); k->h.picture = icon.size; } icon.drop(); knownNew = true;
    }
    if (k->h.name[0]) strncpy_s(name, cap, k->h.name, _TRUNCATE); if (k->picture) image = shell::image(hashOf(path), k->picture, k->h.picture); return true;
}
static bool addApp(const char* path, ULONGLONG size, bool alone)                          // alone = the only program of its folder, which then gives the name
{
    Xex x; if (appCount == MAX_APPS || within(path, "game:\\") || !readXex(path, x) || x.isDll()) return true; const DWORD maker = x.titleId >> 16; if (maker == 0x5841 || maker == 0x4D53 || maker == 0x584E) return true;   // Arcade, Microsoft and Indie titles belong to Games
    char folder[PATH]; strcpy_s(folder, path); parent(folder); const char* file = leaf(path); App& a = apps[appCount]; ZeroMemory(&a, sizeof a); a.image = -1; strcpy_s(a.path, path); a.size = size;
    if ((alone || !_stricmp(file, "default.xex")) && !isRoot(folder)) shown(a.name, sizeof a.name, leaf(folder)); else { shown(a.name, sizeof a.name, file); const size_t n = strlen(a.name); if (isXex(a.name)) a.name[n - 4] = 0; }
    a.group = groupOf(path + strlen(driveOf(path)->link), x.program); if (a.group != EMULATOR) a.group = groupOf(a.name, x.program); appCount++; return titleOf(path, a.name, sizeof a.name, a.image);
}
static bool scan(const char* folder, int level)
{
    if (!shell::progress("Looking for programs", -1)) return false; Listing l; if (!list(folder, l)) return true; char q[PATH]; int files = 0; bool main = false; for (int i = 0; i < l.n; i++) if (!l.v[i].folder && isXex(l.v[i].name)) { files++; if (!_stricmp(l.v[i].name, "default.xex")) main = true; }
    for (int i = 0; i < l.n; i++) if (!l.v[i].folder && isXex(l.v[i].name) && (!main || level == 0 || !_stricmp(l.v[i].name, "default.xex")) && join(q, folder, l.v[i].name) && !addApp(q, l.v[i].size, files == 1 && level > 0)) return false;
    if (level < 3 && (!main || level == 0)) for (int i = 0; i < l.n; i++) if (l.v[i].folder && join(q, folder, l.v[i].name) && !within(q, "game:\\") && !scan(q, level + 1)) return false; return true;   // below a program's own folder there are only its files
}
static void addPackages(const char* drive)                                               // homebrew that was packed as a demo or arcade title. The Games tab leaves the same ones out
{
    char root[PATH]; sprintf_s(root, "%s\\Content\\0000000000000000", drive); Listing t; if (!isFolder(root) || !list(root, t, false)) return;
    for (int i = 0; i < t.n; i++) for (int k = 0; k < 2; k++)
    {
        DWORD id; char f[PATH], q[PATH]; if (!t.v[i].folder || !hex8(t.v[i].name, id)) continue; sprintf_s(f, "%s\\%s\\%s", root, t.v[i].name, k ? "000D0000" : "00080000"); Listing l; if (!isFolder(f) || !list(f, l, false)) continue;
        for (int j = 0; j < l.n && appCount < MAX_APPS; j++) { if (l.v[j].folder || !join(q, f, l.v[j].name) || !homebrewPackage(q)) continue; Package p; App& a = apps[appCount]; ZeroMemory(&a, sizeof a); a.image = -1; if (!readPackage(q, p, &a.image)) continue; strcpy_s(a.path, q); strcpy_s(a.name, p.name[0] ? p.name : p.game[0] ? p.game : l.v[j].name); a.size = l.v[j].size; a.package = true; a.group = groupOf(a.name, ""); appCount++; }
    }
}
static shell::Result startPackage(const void* content, const char* name);
// The console's own description of a package (512 bytes, XCONTENT_DATA first; xam 8167C4C0 fills it from a path the same way): device, type, file name at 264, owner at 312, title ID at 320
static shell::Result startApp(const App& a)
{
    if (!a.package) return start(a.path); if (!exists(a.path)) { shell::toast("It is no longer there"); return shell::REFRESH; }
    __declspec(align(16)) BYTE c[512]; ZeroMemory(c, sizeof c); char dev[300], root[PATH]; if (!native(a.path, dev, sizeof dev)) return shell::STAY; XAM_PROC(1553, DWORD, (DWORD device, char* path, DWORD size, BOOL slash), XamContentGetDeviceVolumePath);
    DWORD device = 0; for (DWORD i = 1; XamContentGetDeviceVolumePath && i < 32 && !device; i++) { root[0] = 0; if (XamContentGetDeviceVolumePath(i, root, sizeof root, FALSE) || !root[0]) continue; const size_t n = strlen(root); if (!_strnicmp(dev, root, n) && dev[n] == '\\') device = i; } if (!device) { shell::toast("The console does not know this drive"); return shell::STAY; }
    Package p; if (!readPackage(a.path, p, NULL)) return shell::REFRESH; XCONTENT_DATA& d = *(XCONTENT_DATA*)c; d.DeviceID = device; d.dwContentType = p.type; sys::widen(d.szDisplayName, 128, a.name); strncpy_s((char*)c + 264, 43, leaf(a.path), _TRUNCATE); *(DWORD*)(c + 320) = p.title; stop(); return startPackage(c, a.name);
}
static int __cdecl byGroup(const void* a, const void* b) { const App *x = (const App*)a, *y = (const App*)b; return x->group != y->group ? x->group - y->group : _stricmp(x->name, y->name); }
static void findApps()
{
    static const char* const kPlaces[] = { "Homebrew", "Apps", "Applications", "Emulators", "Emulator", "Emus", "Emulation", "DEVKIT\\Homebrew", "DEVKIT\\Apps", "DEVKIT\\Emulators" }; if (!apps) apps = (App*)malloc(MAX_APPS * sizeof(App)); appCount = 0; if (!apps) return; bool on = true;
    for (int i = 0; on && i < DRIVES; i++) { char r[PATH]; ULONGLONG f, t; sprintf_s(r, "%s\\", kDrives[i].link); if (!kDrives[i].writable || !space(r, f, t)) continue; for (int k = 0; on && k < sizeof kPlaces / sizeof *kPlaces; k++) { sprintf_s(r, "%s\\%s", kDrives[i].link, kPlaces[k]); if (isFolder(r)) on = scan(r, 0); } if (on) addPackages(kDrives[i].link); }
    shell::progressEnd(); saveKnown(); if (appCount > 1) qsort(apps, appCount, sizeof *apps, byGroup); appsKnown = on;
}
static void fillApps(shell::Page& p)
{
    if (!appsKnown) findApps(); strcpy_s(p.a, "Start"); strcpy_s(p.x, "Search again"); strcpy_s(p.note, "No programs in Homebrew, Apps or Emulators on any drive"); static const char* const kGroups[] = { "Emulators", "Homebrews", "Tests and samples" };
    for (int i = 0, last = -1; i < appCount; i++) { const App& a = apps[i]; if (a.group != last) p.add(kGroups[last = a.group])->flags = shell::HEADER; char f[PATH], n[PATH + 20], s[24]; strcpy_s(f, a.path); parent(f); nicePath(n, sizeof n, f); if (a.package) strcpy_s(n, "installed package"); sizeText(s, sizeof s, a.size); shell::Row* r = p.add(a.name, "%s, %s", s, n); r->image = a.image; r->data = hashOf(a.path); }
}
static shell::Result actApps(const shell::Page& p, int row, WORD button)
{
    if (button == XINPUT_GAMEPAD_X) { appsKnown = false; return shell::REFRESH; } if (row < 0 || button != XINPUT_GAMEPAD_A) return shell::STAY;
    for (int i = 0; i < appCount; i++) if (hashOf(apps[i].path) == p.rows[row].data) return startApp(apps[i]); return shell::REFRESH;
}
}
