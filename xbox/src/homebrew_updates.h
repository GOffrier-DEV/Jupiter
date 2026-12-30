// Title updates that are really on the drives: packages under Content\0000000000000000\<title>\000B0000, and the older kind the console keeps as Cache\TU_*.
#pragma once
namespace homebrew
{
// Fixed places in a content package (XCONTENT_HEADER, XCONTENT_METADATA): content type 0x344, version 0x358, title ID 0x360, display name 0x411, title name 0x1691, picture sizes 0x1712, pictures 0x171A and 0x571A.
struct Package { DWORD type, version, title; char name[64], game[64]; };
static void bigText(char* to, int cap, const BYTE* from, int chars)    // some packages hold UTF-8 bytes here, one to a character; trademark signs are left out
{
    WCHAR w[129]; int n = 0; for (int i = 0; i < chars && i < 128; i++) { const WCHAR c = (WCHAR)(from[i * 2] << 8 | from[i * 2 + 1]); if (!c) break; if (c == 0x2122) continue; if (n > 1 && c == 0xA2 && (w[n - 1] == 0x84 || w[n - 1] == 0x201E) && w[n - 2] == 0xE2) { n -= 2; continue; } w[n++] = c; } w[n] = 0;
    char t[129]; for (int i = 0; i < n; i++) if (!letters::own(w[i])) { sys::narrow(to, cap, w); return; } for (int i = 0; i <= n; i++) t[i] = (char)letters::own(w[i]); shown(to, cap, t);
}
static DWORD big(const BYTE* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static bool readPackage(const char* path, Package& k, short* picture)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false; enum { N = 0x9400 }; BYTE* b = (BYTE*)malloc(N); bool ok = b && readAt(h, 0, b, N); CloseHandle(h);
    ok = ok && (!memcmp(b, "LIVE", 4) || !memcmp(b, "PIRS", 4) || !memcmp(b, "CON ", 4));
    if (ok)
    {
        k.type = big(b + 0x344); k.version = big(b + 0x358); k.title = big(b + 0x360); bigText(k.name, sizeof k.name, b + 0x411, 128); bigText(k.game, sizeof k.game, b + 0x1691, 64);
        if (picture) { const DWORD a = big(b + 0x1716), c = big(b + 0x1712); const bool game = a > 8 && a <= 0x3D00; const DWORD n = game ? a : c; *picture = n > 8 && n <= 0x3D00 ? shell::image(0x5455000000000000ull | k.title, b + (game ? 0x571A : 0x171A), n) : -1; }
    }
    free(b); return ok;
}
enum { MAX_UPDATES = 256 };
struct Update { char path[PATH]; ULONGLONG size; DWORD title, number; char game[64]; short image; };
static Update* updates; static int updateCount; static bool updatesKnown;                                     // worker thread only
static bool hex8(const char* s, DWORD& v) { char* e; if (strlen(s) != 8) return false; v = strtoul(s, &e, 16); return !*e; }
static void addUpdate(const char* folder, const Entry& e, DWORD title, DWORD number)
{
    if (e.folder || updateCount == MAX_UPDATES) return; Update& u = updates[updateCount]; ZeroMemory(&u, sizeof u); if (!join(u.path, folder, e.name)) return; u.size = e.size; u.title = title; u.number = number; u.image = -1;
    Package k; if (readPackage(u.path, k, &u.image)) { if (k.type != 0xB0000) return; if (k.title) u.title = k.title; strcpy_s(u.game, k.game[0] ? k.game : k.name);
#ifdef TEST_HB
        sys::logf("TU %s header %08x name %u title %08x\n", e.name, k.version, number, k.title);
#endif
    } updateCount++;
}
static DWORD base32(const char* s, int n) { ULONGLONG v = 0; for (int i = 0; i < n; i++) { const char c = (char)toupper((BYTE)s[i]); v = v * 32 + (c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'V' ? c - 'A' + 10 : 0); } return n > 7 ? (DWORD)(v >> 32) : (DWORD)v; }
static int __cdecl byGame(const void* a, const void* b) { const Update *x = (const Update*)a, *y = (const Update*)b; const int c = _stricmp(x->game, y->game); return !x->game[0] != !y->game[0] ? (x->game[0] ? -1 : 1) : c ? c : (int)x->number - (int)y->number; }
static bool findUpdates()
{
    if (!updates) updates = (Update*)malloc(MAX_UPDATES * sizeof(Update)); updateCount = 0; if (!updates) return false; const DWORD began = GetTickCount(); bool on = true;
    for (int i = 0; i < DRIVES && on; i++)
    {
        if (!kDrives[i].writable) continue; char root[PATH]; ULONGLONG f, t; sprintf_s(root, "%s\\", kDrives[i].link); if (!space(root, f, t)) continue; sprintf_s(root, "%s\\Content\\0000000000000000", kDrives[i].link); Listing l;
        if (list(root, l, false)) for (int k = 0; k < l.n && on; k++)
        {
            DWORD id; if (!l.v[k].folder || !hex8(l.v[k].name, id)) continue; char p[PATH]; sprintf_s(p, "%s\\%s\\000B0000", root, l.v[k].name); Listing u; if (!isFolder(p) || !list(p, u, false)) continue;
            if (GetTickCount() - began > 700) on = shell::progress("Looking for title updates", (float)k / l.n);
            for (int j = 0; j < u.n; j++) { char v[9]; strncpy_s(v, u.v[j].name + (!_strnicmp(u.v[j].name, "tu", 2) ? 2 : 0), _TRUNCATE); DWORD n = 0; if (!hex8(v, n)) n = 0; addUpdate(p, u.v[j], id, n); }
        }
        sprintf_s(root, "%s\\Cache", kDrives[i].link); Listing c; if (!isFolder(root) || !list(root, c, false)) continue;
        for (int k = 0; k < c.n; k++) { const char* n = c.v[k].name; if (!_strnicmp(n, "TU_", 3) && strlen(n) >= 24 && n[10] == '_') addUpdate(root, c.v[k], base32(n + 3, 7), base32(n + 11, 13)); }
    }
    shell::progressEnd();
    for (int i = 0; i < updateCount; i++) for (int k = 0; !updates[i].game[0] && k < updateCount; k++) if (updates[k].title == updates[i].title && updates[k].game[0]) strcpy_s(updates[i].game, updates[k].game);
    if (updateCount > 1) qsort(updates, updateCount, sizeof *updates, byGame); return on;
}
static void fillUpdates(shell::Page& p)
{
    if (!updatesKnown) updatesKnown = findUpdates(); strcpy_s(p.y, "Search again"); strcpy_s(p.note, "No title updates on this console"); if (updateCount) strcpy_s(p.x, "Delete");
    for (int i = 0; i < updateCount; i++)
    {
        const Update& u = updates[i]; char s[24], id[16], v[24] = ""; sizeText(s, sizeof s, u.size); sprintf_s(id, "%08X", u.title); if (u.number) sprintf_s(v, "Version %u, ", u.number);
        shell::Row* r = u.game[0] ? p.add(u.game, "%s%s", v, s) : p.add("Unknown game", "%s%s, title ID %s", v, s, id); r->image = u.image; r->data = hashOf(u.path);
    }
}
static shell::Result actUpdates(const shell::Page& p, int row, WORD button)
{
    if (button == XINPUT_GAMEPAD_Y) { updatesKnown = false; return shell::REFRESH; } if (row < 0 || button != XINPUT_GAMEPAD_X) return shell::STAY; const Update* u = NULL; for (int i = 0; i < updateCount; i++) if (hashOf(updates[i].path) == p.rows[row].data) u = &updates[i]; if (!u) return shell::REFRESH;
    char q[256], s[24]; sizeText(s, sizeof s, u->size); _snprintf_s(q, sizeof q, _TRUNCATE, "Delete the title update for %s? This frees %s. The game may ask for it again.", u->game[0] ? u->game : "this game", s); if (!shell::ask(q, "Delete", "Cancel", true)) return shell::STAY;
    char path[PATH]; strcpy_s(path, u->path); updatesKnown = false; if (!DeleteFileA(path)) { shell::toast("The update could not be deleted. It may be in use"); return shell::REFRESH; }
    if (strstr(path, "\\000B0000\\")) { parent(path); RemoveDirectoryA(path); } shell::toast("Title update deleted"); return shell::REFRESH;   // the folder goes only if it is empty now
}
}
