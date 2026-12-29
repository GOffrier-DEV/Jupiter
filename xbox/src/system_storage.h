// Storage devices and what fills them. The measuring runs on a thread of its own with the lowest priority, so it never holds the shared worker; pages show what is known so far.
#pragma once
namespace storage
{
XAM_PROC(605, DWORD, (DWORD types, DWORD flags, DWORD count, DWORD* bytes, HANDLE* enumerator), XamContentCreateDeviceEnumerator);
XAM_PROC(1553, DWORD, (DWORD device, char* path, DWORD size, BOOL slash), XamContentGetDeviceVolumePath);
KRNL_PROC(259, LONG, (void* link, void* target), ObCreateSymbolicLink);
KRNL_PROC(260, LONG, (void* link), ObDeleteSymbolicLink);
struct Text { WORD length, size; const char* p; Text(const char* s) { length = (WORD)strlen(s); size = length + 1; p = s; } };

enum { DEVICES = 8, FOLDERS = 24 };
enum { GAMES, EXTRAS, SAVES, UPDATES, MEDIA, OTHER, KINDS }; static const char* const kKind[KINDS] = { "Games", "Game add-ons", "Saved games and profiles", "Updates", "Videos", "Other system content" };
static XDEVICE_DATA device[DEVICES]; static int devices; static DWORD listed;
enum { IDLE, WAITING, RUNNING, DONE, BROKEN };
struct Usage { DWORD id; volatile LONG state; volatile ULONGLONG kind[KINDS], folder[FOLDERS]; char name[FOLDERS][40]; volatile LONG folders, files, unread; }; static Usage use[DEVICES];
static volatile LONG running, serial;

static int kindOf(DWORD type)                                                            // content folders are named after their type
{
    switch (type)
    {
    case 0x1: case 0x60000: case 0x10000: return SAVES;
    case 0x2: case 0x9000: case 0x20000: case 0x30000: return EXTRAS;
    case 0x1000: case 0x4000: case 0x5000: case 0x7000: case 0x70000: case 0x80000: case 0xA0000: case 0xD0000: case 0xE0000: return GAMES;
    case 0xB0000: return UPDATES;
    case 0x90000: case 0xC0000: case 0x100000: case 0x200000: case 0x300000: case 0x400000: case 0x500000: case 0x600000: return MEDIA;
    } return OTHER;
}
static void list()
{
    HANDLE h; devices = 0; listed = GetTickCount(); if (!XamContentCreateDeviceEnumerator || XamContentCreateDeviceEnumerator(0xffffffff, 0, 1, NULL, &h)) return;
    XDEVICE_DATA d; DWORD n = 0; while (devices < DEVICES && XEnumerate(h, &d, sizeof d, &n, NULL) == ERROR_SUCCESS && n) if (d.DeviceType != XCONTENTDEVICETYPE_ODD) device[devices++] = d; CloseHandle(h);
}
static const XDEVICE_DATA* find(DWORD id) { for (int i = 0; i < devices; i++) if (device[i].DeviceID == id) return &device[i]; return NULL; }
static Usage* usage(DWORD id) { for (int i = 0; i < DEVICES; i++) if (use[i].id == id && use[i].state != IDLE) return &use[i]; return NULL; }

struct Walk { Usage* u; char path[400]; };
static void walk(Walk& w, int n, int depth, bool content, volatile ULONGLONG* to)        // depth below the root; inside Content the third level is the type
{
    if (depth > 24 || n > 380 || shell::leaving) { InterlockedIncrement(&w.u->unread); return; }
    WIN32_FIND_DATAA f; strcpy_s(w.path + n, sizeof w.path - n, "*"); HANDLE h = FindFirstFileA(w.path, &f); w.path[n] = 0;
    if (h == INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); if (e != ERROR_FILE_NOT_FOUND && e != ERROR_NO_MORE_FILES) InterlockedIncrement(&w.u->unread); return; }
    do
    {
        sys::rest(); if (shell::leaving) break; const int k = (int)strlen(f.cFileName); if (f.cFileName[0] == '.' && (k == 1 || (k == 2 && f.cFileName[1] == '.'))) continue;
        const bool dir = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; volatile ULONGLONG* at = to; bool in = content;
        if (!depth)                                                                      // every folder in the root gets a line of its own, Content is split by type
        {
            if (dir && !_stricmp(f.cFileName, "Content")) { in = true; at = &w.u->kind[OTHER]; }
            else { const int i = min(w.u->folders, FOLDERS - 1); if (!dir || i == FOLDERS - 1) at = &w.u->folder[FOLDERS - 1]; else { strncpy_s(w.u->name[i], f.cFileName, _TRUNCATE); at = &w.u->folder[i]; InterlockedIncrement(&w.u->folders); } }
        }
        else if (content && depth == 3 && dir) at = &w.u->kind[kindOf(strtoul(f.cFileName, NULL, 16))];
        if (!dir) { *at += (ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow; if ((InterlockedIncrement(&w.u->files) & 63) == 0) Sleep(1); continue; }
        if (n + k + 2 >= sizeof w.path) { InterlockedIncrement(&w.u->unread); continue; }
        strcpy_s(w.path + n, sizeof w.path - n, f.cFileName); w.path[n + k] = '\\'; w.path[n + k + 1] = 0; walk(w, n + k + 1, depth + 1, in, at); w.path[n] = 0;
    } while (FindNextFileA(h, &f)); FindClose(h);
}
static DWORD WINAPI measuring(void*)
{
    for (;;)
    {
        Usage* u = NULL; for (int i = 0; i < DEVICES; i++) if (use[i].state == WAITING) { u = &use[i]; break; } if (!u || shell::leaving) break;
        u->state = RUNNING; char target[256] = ""; static Walk w; w.u = u; const DWORD t = GetTickCount(); bool ok = false;
        if (XamContentGetDeviceVolumePath && ObCreateSymbolicLink && ObDeleteSymbolicLink && !XamContentGetDeviceVolumePath(u->id, target, sizeof target, FALSE) && target[0])
        {
            Text link("\\??\\jupuse:"), to(target); ObDeleteSymbolicLink(&link);
            if (ObCreateSymbolicLink(&link, &to) >= 0) { strcpy_s(w.path, "jupuse:\\"); ok = GetFileAttributesA(w.path) != settings::kNoFile; if (ok) walk(w, 8, 0, false, &u->folder[FOLDERS - 1]); ObDeleteSymbolicLink(&link); }
        }
        InterlockedExchange(&u->state, ok ? DONE : BROKEN); InterlockedIncrement(&serial); sys::logf("storage: %d files measured in %u ms, %d not read, %s\n", u->files, GetTickCount() - t, u->unread, ok ? "ok" : "no way in");
    }
    running = 0; return 0;
}
static void measure(DWORD id, bool again = false)
{
    Usage* u = usage(id); if (u && !(again && u->state >= DONE)) return;
    if (!u) for (int i = 0; i < DEVICES && !u; i++) if (use[i].state == IDLE) u = &use[i]; if (!u) for (int i = 0; i < DEVICES && !u; i++) if (use[i].state >= DONE) u = &use[i]; if (!u) return;
    ZeroMemory(u, sizeof *u); u->id = id; InterlockedExchange(&u->state, WAITING);
    if (!InterlockedExchange(&running, 1)) { HANDLE h = CreateThread(NULL, 64 * 1024, measuring, NULL, CREATE_SUSPENDED, NULL); if (!h) { running = 0; return; } SetThreadPriority(h, THREAD_PRIORITY_LOWEST); XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h); }
}
static void resume() { for (int i = 0; i < DEVICES; i++) if (use[i].state == WAITING && !InterlockedExchange(&running, 1)) { HANDLE h = CreateThread(NULL, 64 * 1024, measuring, NULL, CREATE_SUSPENDED, NULL); if (!h) { running = 0; return; } SetThreadPriority(h, THREAD_PRIORITY_LOWEST); XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h); return; } }   // a request that came in just as the thread was ending

static const char* bytes(ULONGLONG b)                                                    // four results stay valid, enough for one line
{
    static char s[4][24]; static int k; char* t = s[k = (k + 1) & 3]; const double g = b / 1073741824.0, m = b / 1048576.0;
    if (g >= 100) sprintf_s(t, 24, "%.0f GB", g); else if (g >= 1) sprintf_s(t, 24, "%.1f GB", g); else if (m >= 1) sprintf_s(t, 24, "%.0f MB", m); else sprintf_s(t, 24, "%u KB", (UINT)((b + 1023) / 1024)); return t;
}
}
