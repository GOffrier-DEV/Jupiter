// Jupiter's own plugins: the files in the folder plugins next to jupiter.xex. Nothing loads them yet.
// Dashlaunch's launch.ini is only read, never written: the file manager warns before it deletes a plugin the console loads when it starts.
#pragma once
namespace homebrew
{
enum { MAX_INI = 65536, SLOTS = 5, MAX_PLUGINS = 16 };
struct Plugin { DWORD line, end, digit; int slot; bool on; char file[PATH]; };             // offsets into the text: first character of the line, its end, the number
struct Plugins { int count; bool used[SLOTS + 1]; Plugin v[MAX_PLUGINS]; };              // used: an active line for that number exists, even an empty one

static bool parsePlugins(const char* b, DWORD n, Plugins& p)                              // false: not a file we understand well enough to touch
{
    ZeroMemory(&p, sizeof p); if (!n || n > MAX_INI || memchr(b, 0, n) || (BYTE)b[0] >= 0xEF) return false; bool inside = false; int sections = 0;
    for (DWORD at = 0; at < n;)
    {
        DWORD e = at; while (e < n && b[e] != '\r' && b[e] != '\n') e++; DWORD i = at; while (i < e && (b[i] == ' ' || b[i] == '\t')) i++;
        if (i < e && b[i] == '[') { inside = e - i >= 9 && !_strnicmp(b + i, "[Plugins]", 9); sections += inside; }
        else if (inside && i < e)
        {
            const DWORD start = i; const bool off = b[i] == ';'; if (off) i++;
            if (e - i > 7 && !_strnicmp(b + i, "plugin", 6) && b[i + 6] >= '1' && b[i + 6] <= '0' + SLOTS)
            {
                const DWORD digit = i + 6; i += 7; while (i < e && (b[i] == ' ' || b[i] == '\t')) i++;
                if (i < e && b[i] == '=')
                {
                    i++; while (i < e && (b[i] == ' ' || b[i] == '\t')) i++; DWORD z = e; while (z > i && (b[z - 1] == ' ' || b[z - 1] == '\t')) z--; const int slot = b[digit] - '0'; if (!off) p.used[slot] = true;
                    if (z > i + 4 && z - i < PATH && !_strnicmp(b + z - 4, ".xex", 4)) { if (p.count == MAX_PLUGINS) return false; Plugin& q = p.v[p.count++]; q.line = start; q.end = e; q.digit = digit; q.slot = slot; q.on = !off; memcpy(q.file, b + i, z - i); q.file[z - i] = 0; }
                }
            }
        }
        at = e; while (at < n && (b[at] == '\r' || b[at] == '\n')) at++;
    }
    return sections == 1;
}
static bool readSmall(const char* path, char* b, DWORD cap, DWORD& n)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER z; n = 0; const bool ok = GetFileSizeEx(h, &z) && z.QuadPart <= cap && ReadFile(h, b, (DWORD)z.QuadPart, &n, NULL) && n == z.QuadPart; CloseHandle(h); return ok;
}
static bool writeSmall(const char* path, const char* b, DWORD n)                         // and proves it by reading it again
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false; DWORD put = 0;
    bool ok = WriteFile(h, b, n, &put, NULL) && put == n; ok = FlushFileBuffers(h) && ok; ok = CloseHandle(h) && ok; if (!ok) return false;
    char* c = (char*)malloc(n + 1); DWORD m = 0; ok = c && readSmall(path, c, n + 1, m) && m == n && !memcmp(b, c, n); free(c); return ok;
}
static int findIni(char* first)                                                         // how many drives hold a launch.ini; the first one found
{
    int n = 0; for (int i = 0; i < DRIVES; i++) { char p[PATH]; sprintf_s(p, "%s\\launch.ini", kDrives[i].link); if (!kDrives[i].writable || !exists(p)) continue; if (!n++) strcpy_s(first, PATH, p); } return n;
}
static char iniPath[PATH]; static char* iniText; static DWORD iniSize; static int iniCount; static Plugins plugins; static bool iniGood;   // worker thread only
static void loadPlugins()
{
    iniGood = false; plugins.count = 0; iniPath[0] = 0; iniCount = findIni(iniPath); if (!iniCount) return; if (!iniText) iniText = (char*)malloc(MAX_INI);
    iniGood = iniText && readSmall(iniPath, iniText, MAX_INI, iniSize) && parsePlugins(iniText, iniSize, plugins); if (!iniGood) plugins.count = 0;
}
static const char* neededAtStart(const char* path)                                       // the plugin file that is this path or lies below it
{
    for (int i = 0; i < plugins.count; i++) if (plugins.v[i].on && driveOf(plugins.v[i].file) && within(plugins.v[i].file, path)) return leaf(plugins.v[i].file); return NULL;
}
#ifdef TEST_PLUGINS
static const char* const kPlugins = "Hdd:\\";                                              // test builds: a folder that has some; it is only read
#else
static const char* const kPlugins = "game:\\plugins";
#endif
static int eachPlugin(shell::Page* p)                                                     // how many there are; with a page, one row each
{
    Listing l; if (!exists(kPlugins) || !list(kPlugins, l)) return 0; int n = 0;
    for (int i = 0; i < l.n; i++)
    {
        char f[PATH], name[64], size[32]; Xex x; if (!isXex(l.v[i].name) || !join(f, kPlugins, l.v[i].name) || !readXex(f, x) || !x.isDll()) continue; n++; if (!p) continue;
        strncpy_s(name, l.v[i].name, _TRUNCATE); if (strlen(name) > 4 && isXex(name)) name[strlen(name) - 4] = 0; sizeText(size, sizeof size, fileSize(f)); p->add(name, "%s", size);
    }
    return n;
}
static void fillPlugins(shell::Page& p) { strcpy_s(p.note, "Jupiter has no plugins yet"); eachPlugin(&p); }
}
