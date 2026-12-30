// Drives, paths and file work: list, count, copy, move, delete. No pages here; the FTP server uses it from its own threads, so nothing keeps state between calls.
// A path is "Hdd:\folder\file". The links are made once by mount(); any part of Jupiter may use the same paths with the normal file functions.
#pragma once
namespace homebrew
{
static const DWORD NO_FILE = 0xFFFFFFFF;                                                  // what GetFileAttributes says about a missing file
enum { PATH = 260, TOO_LONG = 240 };                                                     // the hard drive's own limit is 240 characters
struct Drive { const char *name, *link, *device; bool writable; };
static const Drive kDrives[] = {                                                        // the system's own partitions and the flash memory are left out on purpose
    { "Hard drive", "Hdd:", "\\Device\\Harddisk0\\Partition1", true }, { "USB drive 1", "Usb0:", "\\Device\\Mass0", true }, { "USB drive 2", "Usb1:", "\\Device\\Mass1", true }, { "USB drive 3", "Usb2:", "\\Device\\Mass2", true },
    { "Memory unit 1", "Mu0:", "\\Device\\Mu0", true }, { "Memory unit 2", "Mu1:", "\\Device\\Mu1", true }, { "Built-in memory", "IntUsb:", "\\Device\\BuiltInMuUsb\\Storage", true }, { "Disc", "Dvd:", "\\Device\\CdRom0", false } };
enum { DRIVES = sizeof kDrives / sizeof *kDrives };

struct KString { USHORT len, max; const char* p; }; struct KObject { DWORD root; KString* name; DWORD flags; };
static KString kstr(const char* s) { KString k = { (USHORT)strlen(s), (USHORT)(strlen(s) + 1), s }; return k; }
static void mount()
{
    KRNL_PROC(259, LONG, (KString* link, KString* device), make); if (!make) return;
    for (int i = 0; i < DRIVES; i++) { char l[32]; sprintf_s(l, "\\??\\%s", kDrives[i].link); KString a = kstr(l), b = kstr(kDrives[i].device); make(&a, &b); }   // an existing link is fine
}
// Where a path really is: "game:\x" -> "\Device\Harddisk0\Partition1\...\x". Two names of one place compare equal afterwards.
static bool native(const char* path, char* out, int cap)
{
    typedef LONG (WINAPI* Fn)(KObject*, KString*); static const Fn f = (Fn)sys::proc("xboxkrnl.exe", 275); if (!f || cap < 2) return false;
    char b[PATH + 64]; KString n = kstr(path), o = { 0, sizeof b - 1, b }; KObject k = { *path == '\\' ? 0 : 0xFFFFFFFD, &n, 0x40 }; if (f(&k, &o) < 0) return false;
    int l = min((int)o.len, (int)sizeof b - 1); b[l] = 0; while (l > 1 && b[l - 1] == '\\') b[--l] = 0; strncpy_s(out, cap, b, _TRUNCATE); return true;
}
static bool within(const char* path, const char* folder)                                 // same place or somewhere below it
{
    char a[PATH + 64], b[PATH + 64]; if (!native(path, a, sizeof a) || !native(folder, b, sizeof b)) { strncpy_s(a, path, _TRUNCATE); strncpy_s(b, folder, _TRUNCATE); int l = (int)strlen(b); if (l && b[l - 1] == '\\') b[l - 1] = 0; }
    const size_t n = strlen(b); return !_strnicmp(a, b, n) && (!a[n] || a[n] == '\\');
}
static const Drive* driveOf(const char* path) { for (int i = 0; i < DRIVES; i++) { const size_t n = strlen(kDrives[i].link); if (!_strnicmp(path, kDrives[i].link, n) && (!path[n] || path[n] == '\\')) return &kDrives[i]; } return NULL; }
static bool isRoot(const char* path) { const Drive* d = driveOf(path); return d && strlen(path) <= strlen(d->link) + 1; }
static const char* leaf(const char* path) { const char* s = strrchr(path, '\\'); return s ? s + 1 : path; }
// File names are UTF-8 for the system; the interface keeps what its own font has in single bytes, see text.h
static void shown(char* to, int cap, const char* s) { int n = 0; while (const UINT c = letters::next(s)) if (!letters::add(to, n, cap, c)) break; to[n] = 0; }
static void stored(char* to, int cap, const char* s) { int n = 0; while (const UINT c = letters::next(s)) if (!letters::write(to, n, cap, c)) break; to[n] = 0; }
static const char* nameOf(const char* path)                                              // for messages, worker thread only
{
    static char t[4][64]; static int i; char* o = t[i = (i + 1) & 3]; shown(o, 64, leaf(path)); bool more = false; for (const char* c = o; *c; c++) more = more || letters::follow((BYTE)*c) && ((BYTE)c[1] & 0xC0) == 0x80;
    if (more && strlen(o) > 40) letters::dots(o, letters::fit(o, 37), 64); return o;       // messages take 40 bytes of it, which must not end within a letter
}
static void nicePath(char* out, int cap, const char* path) { const Drive* d = driveOf(path); char t[PATH]; shown(t, sizeof t, d ? path + strlen(d->link) : path); _snprintf_s(out, cap, _TRUNCATE, "%s%s", d ? d->name : "", t); }
static bool join(char* out, const char* folder, const char* name) { const size_t n = strlen(folder); return _snprintf_s(out, PATH, _TRUNCATE, "%s%s%s", folder, n && folder[n - 1] == '\\' ? "" : "\\", name) >= 0; }
static void parent(char* path) { char* s = strrchr(path, '\\'); if (s && s > path) s[s[-1] == ':' ? 1 : 0] = 0; }          // of a drive's root: the root
static bool isXex(const char* name) { const size_t n = strlen(name); return n > 4 && !_stricmp(name + n - 4, ".xex"); }

static DWORD attributes(const char* path) { return GetFileAttributesA(path); }
static bool exists(const char* path) { return attributes(path) != NO_FILE; }
static bool isFolder(const char* path) { const DWORD a = attributes(path); return a != NO_FILE && a & FILE_ATTRIBUTE_DIRECTORY; }
static ULONGLONG fileSize(const char* path) { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return ~0ull; return (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; }
static bool space(const char* path, ULONGLONG& free, ULONGLONG& total)
{
    const char* c = strchr(path, ':'); if (!c) return false; char r[32]; strncpy_s(r, path, min((size_t)(c - path + 1), sizeof r - 2)); strcat_s(r, "\\");
    ULARGE_INTEGER a, t, f; if (!GetDiskFreeSpaceExA(r, &a, &t, &f)) return false; free = a.QuadPart; total = t.QuadPart; return total != 0;
}
struct Volume { DWORD maxName; bool fatx; };
static Volume volume(const char* path)
{
    Volume v = { 42, true }; const char* c = strchr(path, ':'); if (!c) return v; char r[32], fs[16] = ""; strncpy_s(r, path, min((size_t)(c - path + 1), sizeof r - 2)); strcat_s(r, "\\"); DWORD n = 0;
    if (GetVolumeInformationA(r, NULL, 0, NULL, &n, NULL, fs, sizeof fs) && n) { v.maxName = min(n, 200ul); v.fatx = !_stricmp(fs, "FATX"); } return v;
}
static const char* badName(const char* name, const Volume& v)                            // NULL = fine, or what is wrong
{
    const size_t n = strlen(name); if (!n || name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.') return "That name cannot be used"; if (n > v.maxName) return v.maxName == 42 ? "Names can have 42 characters at most" : "That name is too long";
    for (const char* c = name; *c; c++) if ((BYTE)*c < 32 || strchr("\\/:*?\"<>|", *c) || v.fatx && strchr("+,;=", *c)) return "That name has a character the drive does not allow"; return NULL;
}

static void sizeText(char* o, int cap, ULONGLONG b)
{
    if (b < 1000) _snprintf_s(o, cap, _TRUNCATE, b == 1 ? "%u byte" : "%u bytes", (UINT)b); else if (b < 1048576) _snprintf_s(o, cap, _TRUNCATE, "%u KB", (UINT)((b + 1023) >> 10));
    else if (b < 10485760) _snprintf_s(o, cap, _TRUNCATE, "%.1f MB", b / 1048576.0); else if (b < 1000ull << 20) _snprintf_s(o, cap, _TRUNCATE, "%u MB", (UINT)(b >> 20));
    else _snprintf_s(o, cap, _TRUNCATE, b < 100ull << 30 ? "%.1f GB" : "%.0f GB", b / 1073741824.0);
}
static void dateText(char* o, int cap, const FILETIME& t, bool clock = false)
{
    static const char* const m[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }; FILETIME l; SYSTEMTIME s; o[0] = 0;
    if (!(t.dwHighDateTime | t.dwLowDateTime) || !FileTimeToLocalFileTime(&t, &l) || !FileTimeToSystemTime(&l, &s) || s.wMonth < 1 || s.wMonth > 12) return;
    _snprintf_s(o, cap, _TRUNCATE, clock ? "%u %s %u, %02u:%02u" : "%u %s %u", s.wDay, m[s.wMonth - 1], s.wYear, s.wHour, s.wMinute);
}
static ULONGLONG hashOf(const char* s) { ULONGLONG h = 14695981039346656037ull; for (; *s; s++) h = (h ^ (BYTE)tolower((BYTE)*s)) * 1099511628211ull; return h; }

// ---- listing
struct Entry { ULONGLONG size; FILETIME time; bool folder; char name[PATH - 20]; };
struct Listing
{
    Entry* v; int n, cap; Listing() : v(NULL), n(0), cap(0) {} ~Listing() { free(v); }
    Entry* add() { if (n == cap) { const int c = cap ? cap * 2 : 64; Entry* e = (Entry*)realloc(v, c * sizeof(Entry)); if (!e) return NULL; v = e; cap = c; } return &v[n++]; }
private: Listing(const Listing&); void operator=(const Listing&);
};
static int __cdecl byName(const void* a, const void* b) { const Entry *x = (const Entry*)a, *y = (const Entry*)b; return x->folder != y->folder ? (x->folder ? -1 : 1) : _stricmp(x->name, y->name); }
static bool dots(const char* n) { return n[0] == '.' && (!n[1] || n[1] == '.' && !n[2]); }
static bool list(const char* folder, Listing& l, bool sorted = true)                      // false: the folder cannot be read (an empty one can)
{
    char p[PATH]; if (!join(p, folder, "*")) return false; WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(p, &d);
    if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); return (e == ERROR_FILE_NOT_FOUND || e == ERROR_NO_MORE_FILES) && (isRoot(folder) || isFolder(folder)); }
    do { if (dots(d.cFileName)) continue; Entry* e = l.add(); if (!e) break; e->size = (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; e->time = d.ftLastWriteTime; e->folder = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; strncpy_s(e->name, d.cFileName, _TRUNCATE); } while (FindNextFileA(h, &d));
    FindClose(h); if (sorted && l.n > 1) qsort(l.v, l.n, sizeof *l.v, byName); return true;
}

// ---- file work. Every long step goes through Job::step, which shows progress and says when to stop.
struct Job
{
    ULONGLONG done, total; DWORD files, copied; bool stopped; char error[128]; const char* verb; BYTE* buffer; Volume to; int longer;   // longer = how much longer paths get at the new place
    Job() { ZeroMemory(this, sizeof *this); } ~Job() { free(buffer); }
    bool fail(const char* format, ...) { if (!error[0]) { va_list a; va_start(a, format); _vsnprintf_s(error, sizeof error, _TRUNCATE, format, a); va_end(a); } return false; }
    bool step(const char* name) { char t[96]; _snprintf_s(t, sizeof t, _TRUNCATE, "%s %s", verb, name); if (!shell::progress(t, total ? (float)((double)done / total) : -1)) stopped = true; return !stopped; }
private: Job(const Job&); void operator=(const Job&);
};
enum { CHUNK = 512 * 1024 };

// Counts everything below path (the path itself included) and checks names against the target, if there is one. The buffer is extended and put back.
static bool tally(char* path, Job& j, DWORD& folders, int level = 0)
{
    WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return j.fail("Cannot read %.60s", nameOf(path));
    if (j.to.maxName) { const char* bad = badName(leaf(path), j.to); if (bad) return j.fail("%.40s: %s", nameOf(path), bad); if ((int)strlen(path) + j.longer >= TOO_LONG) return j.fail("The path to %.40s would be too long", nameOf(path)); }
    if (!(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { j.files++; j.total += (ULONGLONG)a.nFileSizeHigh << 32 | a.nFileSizeLow; return true; }
    if (level > 40) return j.fail("Too many folders inside each other"); folders++;
    if (!(folders & 15) && !shell::progress("Counting files", -1)) { j.stopped = true; return false; }
    Listing l; if (!list(path, l, false)) return j.fail("Cannot read %.60s", nameOf(path)); const size_t n = strlen(path);
    for (int i = 0; i < l.n; i++)
    {
        const char* name = l.v[i].name; const size_t whole = n + 1 + strlen(name); if (whole >= PATH || j.to.maxName && (int)whole + j.longer >= TOO_LONG) return j.fail("The path to %.40s would be too long", nameOf(name));
        if (!l.v[i].folder) { const char* bad = j.to.maxName ? badName(name, j.to) : NULL; if (bad) return j.fail("%.40s: %s", nameOf(name), bad); j.files++; j.total += l.v[i].size; continue; }
        path[n] = '\\'; strcpy_s(path + n + 1, PATH - n - 1, l.v[i].name); const bool ok = tally(path, j, folders, level + 1); path[n] = 0; if (!ok) return false;
    }
    return true;
}
// Writes to a temporary name next to the target and renames at the end, so a stop or an error never leaves half a file, and an old file lives until the new one is complete.
static bool copyFile(const char* from, const char* to, Job& j)
{
    char temp[PATH], old[PATH]; strcpy_s(temp, to); parent(temp); { char d[PATH]; strcpy_s(d, temp); if (!join(temp, d, "~jupiter.tmp") || !join(old, d, "~jupiter.old")) return j.fail("The path is too long"); }
    if (!j.buffer && !(j.buffer = (BYTE*)malloc(CHUNK))) return j.fail("Not enough memory");
    HANDLE in = CreateFileA(from, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL); if (in == INVALID_HANDLE_VALUE) return j.fail("Cannot read %.60s", nameOf(from));
    LARGE_INTEGER size, zero; zero.QuadPart = 0; FILETIME made, used, wrote; const bool known = GetFileSizeEx(in, &size) != 0, timed = GetFileTime(in, &made, &used, &wrote) != 0;
    HANDLE out = known ? CreateFileA(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, NULL) : INVALID_HANDLE_VALUE;
    if (out == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); CloseHandle(in); return j.fail(e == ERROR_DISK_FULL ? "The drive is full" : "Cannot write to this drive (error %u)", e); }
    bool ok = SetFilePointerEx(out, size, NULL, FILE_BEGIN) && SetEndOfFile(out) && SetFilePointerEx(out, zero, NULL, FILE_BEGIN); if (!ok) j.fail("There is not enough space for %.50s", nameOf(to));   // claims the space first
    ULONGLONG sum = 0;
    while (ok)
    {
        if (!(ok = j.step(nameOf(to)))) break; DWORD got = 0, put = 0; if (!ReadFile(in, j.buffer, CHUNK, &got, NULL)) { ok = j.fail("Cannot read %.60s", nameOf(from)); break; } if (!got) break;
        if (!WriteFile(out, j.buffer, got, &put, NULL) || put != got) { ok = j.fail("Writing %.50s failed", nameOf(to)); break; } sum += got; j.done += got;
    }
    if (ok && timed) SetFileTime(out, &made, &used, &wrote); CloseHandle(in); if (!CloseHandle(out) && ok) ok = j.fail("Writing %.50s failed", nameOf(to));
    if (ok && (sum != (ULONGLONG)size.QuadPart || fileSize(temp) != sum)) ok = j.fail("%.50s did not arrive complete", nameOf(to));
    if (ok)
    {
        const bool there = exists(to); if (there && isFolder(to)) ok = j.fail("A folder is already called %.50s", nameOf(to)); else if (there) { DeleteFileA(old); if (!MoveFileA(to, old)) ok = j.fail("Cannot replace %.60s", nameOf(to)); }
        if (ok && !MoveFileA(temp, to)) { if (there) MoveFileA(old, to); ok = j.fail("Cannot name the new file %.50s", nameOf(to)); } else if (ok && there) DeleteFileA(old);
    }
    if (!ok) DeleteFileA(temp); else j.copied++; return ok;
}
static bool copyTree(char* from, char* to, Job& j)                                       // both buffers hold PATH characters, are extended and put back
{
    if (!isFolder(from)) return copyFile(from, to, j); if (!isFolder(to) && !CreateDirectoryA(to, NULL)) return j.fail("Cannot create the folder %.50s", nameOf(to));
    Listing l; if (!list(from, l)) return j.fail("Cannot read %.60s", nameOf(from)); const size_t a = strlen(from), b = strlen(to);
    for (int i = 0; i < l.n; i++)
    {
        const size_t n = strlen(l.v[i].name); if (a + n + 2 > PATH || b + n + 2 > PATH) return j.fail("The path to %.40s is too long", l.v[i].name);
        from[a] = to[b] = '\\'; strcpy_s(from + a + 1, PATH - a - 1, l.v[i].name); strcpy_s(to + b + 1, PATH - b - 1, l.v[i].name); const bool ok = copyTree(from, to, j); from[a] = to[b] = 0; if (!ok) return false;
    }
    return true;
}
static bool deleteTree(char* path, Job& j)                                               // total = number of files here, done counts up
{
    if (isRoot(path)) return j.fail("A drive cannot be deleted"); if (!j.step(nameOf(path))) return false;
    if (isFolder(path))
    {
        Listing l; if (!list(path, l)) return j.fail("Cannot read %.60s", nameOf(path)); const size_t n = strlen(path);
        for (int i = 0; i < l.n; i++) { if (n + strlen(l.v[i].name) + 2 > PATH) return j.fail("The path to %.40s is too long", l.v[i].name); path[n] = '\\'; strcpy_s(path + n + 1, PATH - n - 1, l.v[i].name); const bool ok = deleteTree(path, j); path[n] = 0; if (!ok) return false; }
        return RemoveDirectoryA(path) || j.fail("Cannot delete the folder %.50s", nameOf(path));
    }
    if (!DeleteFileA(path) && !(SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL) && DeleteFileA(path))) return j.fail("Cannot delete %.50s. It may be in use", nameOf(path)); j.done++; return true;
}
static bool freeName(const char* folder, const char* name, char* out)                     // "x.bin" -> "x (2).bin", kept within the drive's limit
{
    const Volume v = volume(folder); const char* dot = strrchr(name, '.'); if (!dot || dot == name) dot = name + strlen(name);
    for (int i = 2; i < 1000; i++) { char tail[64], n[PATH]; _snprintf_s(tail, sizeof tail, _TRUNCATE, " (%d)%s", i, dot); const int room = (int)v.maxName - (int)strlen(tail); if (room < 1) return false; strncpy_s(n, name, min((int)(dot - name), room)); strcat_s(n, tail); if (!join(out, folder, n)) return false; if (!exists(out)) return true; }
    return false;
}
}
