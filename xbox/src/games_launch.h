// Drives by name and starting programs. Needs only sys.h and shell.h, so every tab may use it:
//   return games::startXex("HDD:\\Homebrew\\Tool\\tool.xex");      AWAY = the console takes over, STAY = it did not start and the user was told why
// Paths may begin with a drive of kDrives, with \Device\..., or with any drive this program has open (game:).
#pragma once
#define GAMES_LAUNCH
namespace games
{
struct AnsiName { USHORT length, capacity; const char* text; };                         // the kernel's STRING
struct LinkName { LONG root; AnsiName* name; DWORD flags; };                             // the kernel's OBJECT_ATTRIBUTES; root -3 = the drive names of the running program
KRNL_PROC(259, LONG, (AnsiName* link, AnsiName* target), ObCreateSymbolicLink);
KRNL_PROC(260, LONG, (AnsiName* link), ObDeleteSymbolicLink);
KRNL_PROC(275, LONG, (LinkName* link, AnsiName* target), ObTranslateSymbolicLink);
XAM_PROC(421, LONG, (const char* image, const char* folder, const char* line, DWORD flags), XamLoaderLaunchTitleEx);   // 0 = refused
XAM_PROC(660, DWORD, (const void* content, const char* image, DWORD flags), XamContentLaunchImageInternalEx);          // content = Content below

static const struct Drive { const char *name, *device; } kDrives[] = {                   // the first name that fits is the one shown
    { "HDD:", "\\Device\\Harddisk0\\Partition1" }, { "USB0:", "\\Device\\Mass0" }, { "USB1:", "\\Device\\Mass1" }, { "USB2:", "\\Device\\Mass2" }, { "DVD:", "\\Device\\CdRom0" },
    { "E:", "\\Device\\Harddisk0\\Partition1\\DEVKIT" }, { "DEVKIT:", "\\Device\\Harddisk0\\Partition1\\DEVKIT" } };   // the last two are what the development tools on a PC call it
enum { DRIVES = sizeof kDrives / sizeof *kDrives, OWN_DRIVES = 5 };

static AnsiName ansi(const char* s) { const USHORT n = (USHORT)strlen(s); const AnsiName a = { n, (USHORT)(n + 1), s }; return a; }
static bool mount(const char* drive, const char* device)                                // drive "abc:" for this program, device "\Device\..." without a backslash at the end
{
    if (!ObCreateSymbolicLink || !ObDeleteSymbolicLink) return false; char l[64]; sprintf_s(l, "\\??\\%s", drive); AnsiName a = ansi(l), b = ansi(device); ObDeleteSymbolicLink(&a); return ObCreateSymbolicLink(&a, &b) >= 0;
}
static bool under(const char* path, const char* folder) { const size_t n = strlen(folder); return !_strnicmp(path, folder, n) && (!path[n] || path[n] == '\\'); }
static bool devicePath(const char* path, char* out, int cap)                             // "HDD:\Games\X" -> "\Device\Harddisk0\Partition1\Games\X"
{
    if (*path == '\\') return !strncpy_s(out, cap, path, _TRUNCATE); const char* c = strchr(path, ':'); if (!c || c - path > 30) return false; const size_t n = c - path + 1;
    for (int i = 0; i < DRIVES; i++) if (strlen(kDrives[i].name) == n && !_strnicmp(path, kDrives[i].name, n)) return _snprintf_s(out, cap, _TRUNCATE, "%s%s", kDrives[i].device, c + 1) > 0;
    char l[40], t[256]; sprintf_s(l, "\\??\\%.*s", (int)n, path); AnsiName a = ansi(l), b = { 0, sizeof t - 1, t }; LinkName link = { 0, &a, 64 };
    if (!ObTranslateSymbolicLink || ObTranslateSymbolicLink(&link, &b) < 0) return false; t[b.length] = 0; if (b.length && t[b.length - 1] == '\\') t[b.length - 1] = 0; return _snprintf_s(out, cap, _TRUNCATE, "%s%s", t, c + 1) > 0;
}
static void friendly(const char* device, char* out, int cap)                             // the other way round, for people
{
    for (int i = 0; i < OWN_DRIVES; i++) if (under(device, kDrives[i].device)) { const char* r = device + strlen(kDrives[i].device); _snprintf_s(out, cap, _TRUNCATE, "%s%s", kDrives[i].name, *r ? r : "\\"); return; }
    strncpy_s(out, cap, strncmp(device, "\\Device\\", 8) ? device : device + 8, _TRUNCATE);
}
// Where Windows-style file functions find a device path. Known drives keep a name of their own for good; for anything else the folder itself is linked, which holds until the next such call.
static const char* disk(const char* device, char* out, int cap)
{
    if (*device != '\\') { strncpy_s(out, cap, device, _TRUNCATE); return out; } static bool ready; if (!ready) { ready = true; for (int i = 0; i < OWN_DRIVES; i++) { char n[8]; sprintf_s(n, "jgv%d:", i); mount(n, kDrives[i].device); } }
    for (int i = 0; i < OWN_DRIVES; i++) if (under(device, kDrives[i].device)) { const char* r = device + strlen(kDrives[i].device); _snprintf_s(out, cap, _TRUNCATE, "jgv%d:%s", i, *r ? r : "\\"); return out; }
    char f[260]; strcpy_s(f, device); char* s = strrchr(f, '\\'); if (!s) { *out = 0; return out; } *s = 0; mount("jgvx:", f); _snprintf_s(out, cap, _TRUNCATE, "jgvx:\\%s", s + 1); return out;
}

static void cannot(const char* what, const char* why) { if (shell::onStart) shell::onStart(NULL); shell::toast("Can't start: %.60s %s", what, why); }
static shell::Result startXex(const char* path, const char* name = NULL)                 // name = what to call it when it does not start; otherwise the file, or for a default.xex its folder
{
    char d[260], folder[260], w[280], n[64]; const char* p = strrchr(path, '\\'); strncpy_s(n, p ? p + 1 : path, _TRUNCATE); if (p && (!_stricmp(n, "default.xex") || !_stricmp(n, "default.xbe"))) { const char* q = p; while (q > path && q[-1] != '\\' && q[-1] != ':') q--; if (q < p) strncpy_s(n, q, min((size_t)(p - q), sizeof n - 1)); } if (!name) name = n;
    if (!devicePath(path, d, sizeof d)) { cannot(name, "is on an unknown drive"); return shell::STAY; }
    HANDLE h = CreateFileA(disk(d, w, sizeof w), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); cannot(name, e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "is gone" : "can't be read"); return shell::STAY; }
    DWORD magic = 0, got = 0; ReadFile(h, &magic, 4, &got, NULL); CloseHandle(h); if (got != 4 || (magic != 'XEX2' && magic != 'XBEH')) { cannot(name, "isn't a program"); return shell::STAY; }
    strcpy_s(folder, d); *strrchr(folder, '\\') = 0; sys::logf("START %s\n", d); if (shell::onStart) shell::onStart(name); shell::leave(); if (!XamLoaderLaunchTitleEx || !XamLoaderLaunchTitleEx(d, folder, NULL, XLAUNCH_FLAG_CLEAR_LAUNCH_DATA)) { cannot(name, "was refused by the console"); return shell::STAY; }
    return shell::AWAY;
}
static const char* whyNot(DWORD e)
{
    switch (e) { case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: return "is gone"; case ERROR_DEVICE_NOT_CONNECTED: case ERROR_NOT_READY: return "is on a drive that isn't connected"; case ERROR_FILE_CORRUPT: case ERROR_DISK_CORRUPT: return "is damaged"; case ERROR_ACCESS_DENIED: return "isn't allowed on this console"; } return NULL;
}
static shell::Result startPackage(const void* content, const char* image, const char* name)   // what the stock dashboard does for every kind of package
{
    if (shell::onStart) shell::onStart(name); shell::leave(); const DWORD e = XamContentLaunchImageInternalEx ? XamContentLaunchImageInternalEx(content, image, 0) : ERROR_NOT_SUPPORTED; if (!e) return shell::AWAY; char t[32]; sprintf_s(t, "gave error %u", e); const char* w = whyNot(e); cannot(name, w ? w : t); return shell::STAY;
}
static shell::Result startDisc()
{
    if (shell::onStart) shell::onStart(""); shell::leave(); if (!XamLoaderLaunchTitleEx || !XamLoaderLaunchTitleEx(NULL, NULL, NULL, 2)) { cannot("the disc", "was refused by the console"); return shell::STAY; } return shell::AWAY;   // 2 = what is in the tray
}
}
