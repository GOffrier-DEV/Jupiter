// Playlists the user saves from the list that plays: text files in "playlists", an extended M3U that other players can read too. A line of our own keeps what the file name does not tell.
#pragma once
namespace media_lists
{
using media_files::Song; enum { MOST = 100, LETTERS = 32, SONGS = media_music::MAX_LIST }; static char name[MOST][LETTERS + 6]; static int n; static Song* song;   // song: of the list that is open
#define LISTS_HOME MEDIA_HOME "playlists\\"
static void pathOf(char* to, int cap, const char* s) { _snprintf_s(to, cap, _TRUNCATE, LISTS_HOME "%s.m3u", s); }
static int __cdecl order(const void* a, const void* b) { return _stricmp((const char*)a, (const char*)b); }
static void look()
{
    n = 0; WIN32_FIND_DATAA f; HANDLE h = FindFirstFileA(LISTS_HOME "*", &f); if (h == INVALID_HANDLE_VALUE) return;
    do { const int k = (int)strlen(f.cFileName) - 4; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || k < 1 || k >= (int)sizeof name[0] || _stricmp(f.cFileName + k, ".m3u")) continue; memcpy(name[n], f.cFileName, k); name[n++][k] = 0; } while (n < MOST && FindNextFileA(h, &f)); FindClose(h); qsort(name, n, sizeof name[0], order);
}
static bool remove(const char* s) { char p[260]; pathOf(p, sizeof p, s); return DeleteFileA(p) != 0; }
static bool write(const char* to, const Song* const* s, int count)
{
    CreateDirectoryA(MEDIA_HOME "playlists", NULL); HANDLE f = CreateFileA(to, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return false; static char t[1200]; DWORD g; bool ok = WriteFile(f, "#EXTM3U\r\n", 9, &g, NULL) && g == 9;
    for (int i = 0; i < count && ok; i++) { const Song& o = *s[i]; const int k = _snprintf_s(t, sizeof t, _TRUNCATE, "#EXTINF:%u,%s - %s\r\n#JUPITER:%u|%u|%u|%s\t%s\t%s\t%s\r\n%s\r\n", o.ms / 1000, o.artist, o.title, o.track, o.ms, o.size, o.title, o.artist, o.album, o.owner, o.path); ok = k > 0 && WriteFile(f, t, k, &g, NULL) && (int)g == k; }
    CloseHandle(f); if (!ok) DeleteFileA(to); return ok;
}
static bool keep()                                                                       // the list that plays gets a name. false: the user changed their mind, or it did not work
{
    char typed[128] = "", clean[LETTERS + 1], p[260]; if (!shell::keyboard(XUSER_INDEX_ANY, "Save Playlist", "", typed, sizeof typed)) return false; int k = 0; for (const char* c = typed; *c && k < LETTERS; c++) if ((BYTE)*c >= 32 && (BYTE)*c < 127 && !strchr("\"*/:<>?\\|+,;=[]", *c)) if (k || *c != ' ') clean[k++] = *c; while (k && (clean[k - 1] == ' ' || clean[k - 1] == '.')) k--; clean[k] = 0;
    if (!k) { shell::toast("Enter a name for this playlist."); return false; } pathOf(p, sizeof p, clean); char q[200]; sprintf_s(q, "The saved playlist '%s' already exists. Do you want to replace it?", clean); if (GetFileAttributesA(p) != (DWORD)-1 && !shell::ask(q, "Replace", "No")) return false;
    static const Song* s[SONGS]; const int count = media_music::copyList(s, SONGS); if (!count || !write(p, s, count)) { sys::logf("media: playlist of %d songs not saved, error %u\n", count, GetLastError()); shell::toast("The playlist could not be saved"); return false; } shell::toast("Playlist saved"); return true;
}
static void shut() { media_image::toss(song); song = NULL; }
static int open(const char* s)                                                           // into "song"; files that are gone are left out
{
    shut(); char p[260]; pathOf(p, sizeof p, s); HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0; const DWORD size = GetFileSize(f, NULL); char* t = size && size < 2000000 ? (char*)media_image::big(size + 1) : NULL; DWORD g = 0; if (t) { ReadFile(f, t, size, &g, NULL); t[g] = 0; } CloseHandle(f); song = t ? (Song*)media_image::big(SONGS * sizeof(Song)) : NULL; int count = 0;
    if (song) { static Song o; ZeroMemory(&o, sizeof o); for (char* c = t; *c && count < SONGS;)
    {
        char* e = c; while (*e && *e != '\r' && *e != '\n') e++; const char was = *e; *e = 0;
        if (!strncmp(c, "#JUPITER:", 9)) { char* v = c + 9; o.track = strtoul(v, &v, 10); if (*v == '|') o.ms = strtoul(v + 1, &v, 10); if (*v == '|') o.size = strtoul(v + 1, &v, 10); if (*v == '|') { char* to[4] = { o.title, o.artist, o.album, o.owner }; v++; for (int i = 0; i < 4; i++) { char* z = strchr(v, '\t'); if (z) *z = 0; letters::copy(to[i], 128, v); if (!z) break; v = z + 1; } } }
        else if (*c && *c != '#') { strncpy_s(o.path, c, _TRUNCATE); if (!o.title[0]) media_files::stem(o.title, sizeof o.title, o.path); if (plugins::remote(o.path) || GetFileAttributesA(o.path) != (DWORD)-1) song[count++] = o; ZeroMemory(&o, sizeof o); }
        c = e + (was != 0); while (*c == '\r' || *c == '\n') c++;
    } }
    media_image::toss(t); return count;
}
}
