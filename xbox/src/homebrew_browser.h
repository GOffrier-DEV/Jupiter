// The file manager's pages, and the same browser for any tab that wants a folder or a file:
//   shell::Row* r = p.add("Music folder"); r->flags = shell::PAGE; r->id = homebrew::PICK_FOLDER;            // or PICK_FILE with r->data = homebrew::filter(".mp3.wma"), a string that stays alive
//   fill:  if (homebrew::fillPicker(p)) return;      open:  if (homebrew::openPicker(p, row, arg)) return;
//   act:   char path[260]; if (homebrew::picked(p, row, button, path)) { ... return shell::STAY; } if (homebrew::isPicker(p)) return shell::STAY;
#pragma once
namespace homebrew
{
enum { MANAGE = 0x48420001, MANAGE_ITEM, PICK_FOLDER, PICK_FILE, PER_PAGE = 480 };       // page kinds. data: low half = filter text, high half = first entry shown. A picker page with an empty path lists the drives
static ULONGLONG filter(const char* endings) { return (DWORD)endings; }
static bool wanted(const char* name, const char* endings)
{
    if (!endings) return true; const char* dot = strrchr(name, '.'); if (!dot || !dot[1]) return false; const size_t n = strlen(dot);
    for (const char* e = strchr(endings, '.'); e; e = strchr(e + 1, '.')) if (!_strnicmp(e, dot, n) && (!e[n] || e[n] == '.')) return true; return false;
}
#ifdef TEST_HB
static ULONGLONG testRoom;                                                              // pretends that this much is free
#endif
static volatile LONG changes;                                                            // goes up when files changed, so open pages are filled again

// Marked entries of one folder, and what Copy or Move put aside. Worker thread only.
struct Paths { char (*v)[PATH]; int n, cap; bool add(const char* s) { if (n == cap) { const int c = cap ? cap * 2 : 16; void* m = realloc(v, c * PATH); if (!m) return false; v = (char (*)[PATH])m; cap = c; } strcpy_s(v[n++], s); return true; } };
static Paths clip; static bool clipMoves; static char markFolder[PATH]; static ULONGLONG marks[1024]; static int markCount;
static int marked(const char* folder, const char* name) { if (!markCount || _stricmp(folder, markFolder)) return -1; const ULONGLONG h = hashOf(name); for (int i = 0; i < markCount; i++) if (marks[i] == h) return i; return -1; }
static void markedPaths(Paths& p) { Listing l; if (!markCount || !list(markFolder, l)) return; for (int i = 0; i < l.n; i++) { char q[PATH]; if (marked(markFolder, l.v[i].name) >= 0 && join(q, markFolder, l.v[i].name)) p.add(q); } }

// A row holds 127 bytes of a name, in the interface's letters. Longer ones (USB drives) and those with other letters are looked up in the folder itself.
static void repair(char* path)
{
    const char* want = leaf(path); bool odd = strlen(want) == 127; for (const char* c = want; *c; c++) odd |= (BYTE)*c >= 128 || *c == '?'; if (!odd || exists(path)) return; char f[PATH]; strcpy_s(f, path); parent(f); Listing l; if (!list(f, l)) return;
    for (int i = 0; i < l.n; i++) { char t[128], q[PATH]; shown(t, sizeof t, l.v[i].name); if (strcmp(t, want)) continue; if (join(q, f, l.v[i].name)) strcpy_s(path, PATH, q); return; }
}
static void rowPath(const shell::Page& p, int row, char* out)                             // the path of an entry, or of the page itself for its own rows
{
    const shell::Row& r = p.rows[row]; if (r.data >> 32) { strcpy_s(out, PATH, p.arg); return; }
    if (!p.arg[0]) { out[0] = 0; for (int i = 0; i < DRIVES; i++) if (!strcmp(kDrives[i].name, r.name)) sprintf_s(out, PATH, "%s\\", kDrives[i].link); return; }
    if (!join(out, p.arg, r.name)) out[0] = 0;
}
static const ULONGLONG kSelf = 0xFFFFFFFFull << 32;                                      // marks a row that means the page's own folder

static void fillDrives(shell::Page& p)
{
    strcpy_s(p.a, "Open"); strcpy_s(p.note, "No drive was found");
    for (int i = 0; i < DRIVES; i++)
    {
        char r[32], a[24], b[24]; ULONGLONG f, t; sprintf_s(r, "%s\\", kDrives[i].link); if (!space(r, f, t) || p.kind == PICK_FOLDER && !kDrives[i].writable) continue; sizeText(a, sizeof a, f); sizeText(b, sizeof b, t);
        shell::Row* w = kDrives[i].writable ? p.add(kDrives[i].name, "%s free of %s", a, b) : p.add(kDrives[i].name, "%s", b); w->flags = shell::PAGE; w->id = p.kind; w->data = p.data & 0xFFFFFFFF;
    }
}
static void fillFolder(shell::Page& p)
{
    if (!p.arg[0]) { fillDrives(p); return; } repair(p.arg); const bool manage = p.kind == MANAGE; const char* endings = (const char*)(DWORD)p.data; const int first = (int)(p.data >> 32); Listing l;
    if (!list(p.arg, l)) { p.state = shell::FAILED; ULONGLONG f, t; strcpy_s(p.note, space(p.arg, f, t) ? "This folder cannot be read" : "The drive is not connected"); return; }
    const Drive* d = driveOf(p.arg); if (isRoot(p.arg) && d) strcpy_s(p.title, d->name); strcpy_s(p.a, p.kind == PICK_FILE ? "Choose" : "Open");
    if (!first && manage) { shell::Row* r = p.add("Folder options", clip.n ? "Paste, new folder, details" : "New folder, copy, delete, details"); r->flags = shell::PAGE; r->id = MANAGE_ITEM; r->data = kSelf; }
    if (!first && p.kind == PICK_FOLDER) { shell::Row* r = p.add("Choose this folder", "%.60s", isRoot(p.arg) ? "The whole drive" : nameOf(p.arg)); r->data = kSelf; }
    if (manage && d && d->writable) { strcpy_s(p.x, "Mark"); strcpy_s(p.y, clip.n ? "Paste" : "New folder"); } strcpy_s(p.note, manage ? "This folder is empty" : "Nothing to choose here");
    int seen = 0;
    for (int i = 0; i < l.n; i++)
    {
        const Entry& e = l.v[i]; if (!e.folder && (p.kind == PICK_FOLDER || !wanted(e.name, endings))) continue; if (seen++ < first) continue;
        if (seen > first + PER_PAGE) { int rest = 0; for (int k = i; k < l.n; k++) rest += l.v[k].folder || p.kind != PICK_FOLDER && wanted(l.v[k].name, endings); shell::Row* r = p.add("More", "%d more", rest); r->flags = shell::PAGE; r->id = p.kind; r->data = (ULONGLONG)(first + PER_PAGE) << 32 | (DWORD)p.data; break; }
        char s[24], t[24]; dateText(t, sizeof t, e.time); if (!e.folder) sizeText(s, sizeof s, e.size); const bool m = manage && marked(p.arg, e.name) >= 0;
        char name[128]; shown(name, sizeof name, e.name); shell::Row* r = p.add(name, "%s%s%s%s", m ? "Marked, " : "", e.folder ? "Folder" : s, t[0] ? ", " : "", t); r->id = e.folder ? p.kind : MANAGE_ITEM; r->flags = e.folder || manage ? shell::PAGE : 0; r->data = e.folder ? (DWORD)p.data : 0;
        if (strlen(p.arg) + strlen(e.name) + 2 >= PATH) r->flags = shell::DIM;
    }
}
static bool isPicker(const shell::Page& p) { return p.kind == PICK_FOLDER || p.kind == PICK_FILE; }
static bool fillPicker(shell::Page& p) { if (!isPicker(p)) return false; fillFolder(p); return true; }
static bool openPicker(const shell::Page& p, int row, char* arg) { if (!isPicker(p)) return false; rowPath(p, row, arg); return true; }
static bool picked(const shell::Page& p, int row, WORD button, char* path) { if (!isPicker(p) || row < 0 || button != XINPUT_GAMEPAD_A || p.rows[row].flags & (shell::PAGE | shell::DIM)) return false; rowPath(p, row, path); repair(path); return path[0] != 0; }

// ---- care with things the console or Jupiter needs
enum { FREE, WARN, REFUSE };
static int guard(const char* path, char* why, int cap)
{
    why[0] = 0; const Drive* d = driveOf(path); if (!d || isRoot(path)) { strncpy_s(why, cap, "A whole drive cannot be changed", _TRUNCATE); return REFUSE; } if (!d->writable) { strncpy_s(why, cap, "The disc cannot be changed", _TRUNCATE); return REFUSE; }
    if (within("game:\\", path)) { strncpy_s(why, cap, "Jupiter is running from here and will not start without it.", _TRUNCATE); return WARN; }
    if (within(path, "game:\\")) { strncpy_s(why, cap, "This is part of Jupiter.", _TRUNCATE); return WARN; }
    if (const char* f = neededAtStart(path)) { _snprintf_s(why, cap, _TRUNCATE, "The console loads %.40s from here when it starts.", f); return WARN; }
    static const struct { const char *name, *why; } kVital[] = { { "Content", "The console keeps profiles, saved games and installed games here." }, { "Cache", "The console keeps updates and downloads here." }, { "Compatibility", "Original Xbox games need this folder." }, { "launch.ini", "Dashlaunch reads its settings here when the console starts." },
        { "DEVKIT", "Programs from a PC are kept here, Jupiter may be one of them." }, { "mindex", "The console keeps its music library here." }, { "$SystemUpdate", "This belongs to a system update." }, { "System Volume Information", "This belongs to the drive itself." }, { "Xbox360", "The console keeps its content on this USB drive here." } };
    const char* rest = path + strlen(d->link) + 1; for (int i = 0; i < sizeof kVital / sizeof *kVital; i++) if (!_stricmp(rest, kVital[i].name)) { strncpy_s(why, cap, kVital[i].why, _TRUNCATE); return WARN; }
    if (!_strnicmp(rest, "Content\\", 8) && !strchr(rest + 8, '\\')) { strncpy_s(why, cap, strcmp(rest + 8, "0000000000000000") ? "This is everything one profile has saved." : "All installed games, updates and add-ons are here.", _TRUNCATE); return WARN; }
    return FREE;
}
static bool allowed(const Paths& p, const char* what, const char* yes)                    // refuses or warns once for the whole selection
{
    for (int i = 0; i < p.n; i++) { char why[128], q[256]; const int g = guard(p.v[i], why, sizeof why); if (g == REFUSE) { shell::toast("%s", why); return false; } if (g == WARN) { _snprintf_s(q, sizeof q, _TRUNCATE, "%s %s %.42s anyway?", why, what, nameOf(p.v[i])); if (!shell::ask(q, yes, "Cancel", true)) return false; } } return true;
}
static void finish(const Job& j, const char* good, DWORD n) { shell::progressEnd(); InterlockedIncrement(&changes); if (j.error[0]) shell::toast("%s", j.error); else if (j.stopped) shell::toast(n ? "Stopped. %u finished" : "Stopped", n); else shell::toast("%u item%s %s", n, n == 1 ? "" : "s", good); }

static void put(const char* folder, const Paths& from, bool moves)                        // copies or moves everything in from into folder
{
    const Drive* d = driveOf(folder); if (!d || !d->writable || !from.n) return; const Volume v = volume(folder); ULONGLONG need = 0, all = 0, room, size; Job note; char a[PATH], b[PATH]; DWORD done = 0;
    for (int i = 0; i < from.n; i++)                                                     // everything is checked before anything is touched
    {
        strcpy_s(a, from.v[i]); Job t; t.to = v; t.longer = (int)strlen(folder) + (isRoot(folder) ? 0 : 1) + (int)strlen(leaf(a)) - (int)strlen(a); DWORD dirs = 0;
        if (isFolder(a) && within(folder, a)) { shell::toast("A folder cannot be put into itself"); return; } if (!join(b, folder, leaf(a))) { shell::toast("The path is too long"); return; }
        if (!tally(a, t, dirs)) { finish(t, "", 0); return; } if (moves && driveOf(a) == d && !exists(b)) continue; if (moves && within(a, b) && within(b, a)) continue; need += t.total + (ULONGLONG)(t.files + dirs) * 16384; all += t.total;
    }
    if (!space(folder, room, size)) { shell::progressEnd(); shell::toast("The drive is not connected"); return; }
#ifdef TEST_HB
    if (testRoom) room = testRoom;
#endif
    if (need > room) { char x[24], y[24]; sizeText(x, sizeof x, need); sizeText(y, sizeof y, room); shell::progressEnd(); shell::toast("Not enough space: %s needed, %s free", x, y); return; }
    note.total = all; note.to = v; note.verb = moves ? "Moving" : "Copying";
    for (int i = 0; i < from.n && !note.error[0] && !note.stopped; i++)
    {
        strcpy_s(a, from.v[i]); join(b, folder, leaf(a)); if (within(a, b) && within(b, a)) { if (moves) continue; if (!freeName(folder, leaf(a), b)) { note.fail("No free name for %.40s", nameOf(a)); break; } }
        const bool there = exists(b);
        if (there)
        {
            if (isFolder(a) != isFolder(b)) { note.fail(isFolder(b) ? "A folder is already called %.50s" : "A file is already called %.50s", nameOf(b)); break; } char q[256], why[128]; shell::progressEnd(); const bool vital = !isFolder(b) && guard(b, why, sizeof why) == WARN;
            if (vital) _snprintf_s(q, sizeof q, _TRUNCATE, "%s Replace %.60s anyway?", why, nameOf(b)); else _snprintf_s(q, sizeof q, _TRUNCATE, isFolder(b) ? "A folder called %.80s is already here. Add to it and replace files with the same name?" : "A file called %.80s is already here. Replace it?", nameOf(b)); if (!shell::ask(q, "Replace", "Skip", vital)) continue;
        }
        if (moves && !there && driveOf(a) == d) { if (!MoveFileA(a, b)) { note.fail("Cannot move %.60s", nameOf(a)); break; } done++; continue; }
        if (!copyTree(a, b, note)) break; if (moves) { Job x; x.verb = "Tidying up"; if (!deleteTree(a, x)) { note.fail("Copied, but %.50s could not be removed", nameOf(a)); break; } } done++;
    }
    finish(note, moves ? "moved" : "copied", done);
}
static bool removeAll(const Paths& p)                                                     // asks, then deletes. false = nothing was changed
{
    if (!p.n || !allowed(p, "Delete", "Delete")) return false; Job t; DWORD dirs = 0; char a[PATH]; for (int i = 0; i < p.n; i++) { strcpy_s(a, p.v[i]); if (!tally(a, t, dirs)) { finish(t, "", 0); return false; } } shell::progressEnd();
    char q[256], s[24]; sizeText(s, sizeof s, t.total);
    if (p.n > 1) _snprintf_s(q, sizeof q, _TRUNCATE, "Delete %d marked items, %u files, %s? This cannot be undone.", p.n, t.files, s); else if (dirs) _snprintf_s(q, sizeof q, _TRUNCATE, "Delete the folder %.80s with %u files, %s? This cannot be undone.", nameOf(p.v[0]), t.files, s); else _snprintf_s(q, sizeof q, _TRUNCATE, "Delete %.80s, %s? This cannot be undone.", nameOf(p.v[0]), s);
    if (!shell::ask(q, "Delete", "Cancel", true)) return false; Job j; j.verb = "Deleting"; j.total = t.files; DWORD n = 0; for (; n < (DWORD)p.n; n++) { strcpy_s(a, p.v[n]); if (!deleteTree(a, j)) break; } finish(j, "deleted", n); markCount = 0; return true;
}

// ---- a file, or a folder as a whole
enum { DO_START = 1, DO_PASTE, DO_NEW, DO_COPY, DO_MOVE, DO_RENAME, DO_DELETE, DO_COUNT, MARKS_COPY, MARKS_MOVE, MARKS_DELETE, MARKS_CLEAR };
static void option(shell::Page& p, DWORD id, const char* name, const char* detail = "") { p.add(name, "%s", detail)->id = id; }
static void fact(shell::Page& p, const char* name, const char* format, ...) { char t[64]; va_list a; va_start(a, format); _vsnprintf_s(t, sizeof t, _TRUNCATE, format, a); va_end(a); p.add(name, "%s", t); }   // can be chosen, because only the chosen row shows its detail; A does nothing on it
static void fillItem(shell::Page& p)
{
    repair(p.arg); WIN32_FILE_ATTRIBUTE_DATA d; const Drive* v = driveOf(p.arg); const bool root = isRoot(p.arg); if (root && v) strcpy_s(p.title, v->name); else shown(p.title, sizeof p.title, leaf(p.arg));
    if (!v || !root && !GetFileAttributesExA(p.arg, GetFileExInfoStandard, &d)) { p.state = shell::FAILED; strcpy_s(p.note, "It is no longer there"); return; } const bool folder = root || d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY; strcpy_s(p.a, "Select"); char t[64];
    Xex x; const bool program = !folder && isXex(p.arg) && readXex(p.arg, x); if (program && !x.isDll()) option(p, DO_START, "Start", "Leaves Jupiter");
    if (folder && v->writable)
    {
        if (clip.n) { if (clip.n == 1) _snprintf_s(t, sizeof t, _TRUNCATE, "%s %.40s", clipMoves ? "Moves" : "Copies", nameOf(clip.v[0])); else _snprintf_s(t, sizeof t, _TRUNCATE, "%s %d items", clipMoves ? "Moves" : "Copies", clip.n); option(p, DO_PASTE, "Paste here", t); } option(p, DO_NEW, "New folder");
        if (markCount && !_stricmp(markFolder, p.arg)) { sprintf_s(t, markCount == 1 ? "1 item" : "%d items", markCount); option(p, MARKS_COPY, "Copy marked", t); option(p, MARKS_MOVE, "Move marked", t); option(p, MARKS_DELETE, "Delete marked", t); option(p, MARKS_CLEAR, "Remove marks", t); }
    }
    if (!root) { option(p, DO_COPY, folder ? "Copy this folder" : "Copy"); if (v->writable) { option(p, DO_MOVE, folder ? "Move this folder" : "Move"); option(p, DO_RENAME, folder ? "Rename this folder" : "Rename"); option(p, DO_DELETE, folder ? "Delete this folder" : "Delete"); } }
    if (folder) option(p, DO_COUNT, "Count contents", "Files and size"); p.add("Details")->flags = shell::HEADER;
    if (!folder) { const ULONGLONG n = (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; sizeText(t, sizeof t, n); fact(p, "Size", n < 1000 ? "%s" : "%s, %I64u bytes", t, n); }
    if (root) { ULONGLONG f, n; if (space(p.arg, f, n)) { char a[24]; sizeText(a, sizeof a, f); sizeText(t, sizeof t, n); fact(p, "Space", "%s free of %s", a, t); } } else { dateText(t, sizeof t, d.ftLastWriteTime, true); if (t[0]) fact(p, "Changed", "%s", t); char w[PATH]; strcpy_s(w, p.arg); parent(w); char nice[PATH + 20]; nicePath(nice, sizeof nice, w); fact(p, "Where", "%s", nice); }
    if (program) { fact(p, "Kind", x.isDll() ? "System plugin" : "Program"); if (x.program[0]) fact(p, "Built as", "%s", x.program); if (x.titleId) fact(p, "Title ID", "%08X", x.titleId); if (x.version) fact(p, "Version", "%u.%u.%u.%u", x.version >> 28, x.version >> 24 & 15, x.version >> 8 & 0xffff, x.version & 255); }
    char why[128]; if (!root && guard(p.arg, why, sizeof why) == WARN) fact(p, "Take care", "%s", why);
}
static DWORD anyPad() { XINPUT_STATE s; for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) if (XInputGetState(i, &s) == ERROR_SUCCESS) return i; return 0; }
static bool askName(const char* title, const char* start, const char* folder, char* out)  // a new path in folder, checked
{
    char n[PATH - 20], typed[256], was[PATH]; const Volume v = volume(folder); shown(was, sizeof was, start); if (!shell::keyboard(anyPad(), title, was, typed, sizeof typed)) return false; stored(n, sizeof n, typed); const char* bad = badName(n, v); if (!bad && (!join(out, folder, n) || strlen(out) >= TOO_LONG)) bad = "The path would be too long"; if (bad) shell::toast("%s", bad); return !bad;
}
static bool renameTo(const char* from, const char* to) { if (exists(to) && _stricmp(from, to)) { shell::toast("That name is taken"); return false; } if (!MoveFileA(from, to)) { shell::toast("It could not be renamed. It may be in use"); return false; } InterlockedIncrement(&changes); return true; }
static bool makeFolder(const char* path) { if (exists(path)) { shell::toast("That name is taken"); return false; } if (!CreateDirectoryA(path, NULL)) { shell::toast("The folder could not be made (error %u)", GetLastError()); return false; } InterlockedIncrement(&changes); return true; }
static void newFolder(const char* folder) { char to[PATH]; if (askName("New folder", "", folder, to)) makeFolder(to); }
static void setClip(const Paths& p, bool moves) { if (moves && !allowed(p, "Move", "Move")) return; clip.n = 0; for (int i = 0; i < p.n; i++) clip.add(p.v[i]); clipMoves = moves; markCount = 0; InterlockedIncrement(&changes); shell::toast("Now open a folder and choose Paste"); }
static void paste(const char* folder) { put(folder, clip, clipMoves); if (clipMoves) clip.n = 0; }
static shell::Result start(const char* path); static void stop();

static shell::Result actItem(const shell::Page& p, int row, WORD button)
{
    if (row < 0 || button != XINPUT_GAMEPAD_A) return shell::STAY; Paths one; ZeroMemory(&one, sizeof one); const DWORD id = p.rows[row].id; if (id >= MARKS_COPY && id <= MARKS_DELETE) markedPaths(one); else one.add(p.arg); shell::Result r = shell::REFRESH; char to[PATH];
    switch (id)
    {
    case DO_START: r = start(p.arg); break;
    case DO_PASTE: paste(p.arg); break;
    case DO_NEW: newFolder(p.arg); break;
    case DO_COPY: case MARKS_COPY: setClip(one, false); r = shell::BACK; break;
    case DO_MOVE: case MARKS_MOVE: setClip(one, true); r = shell::BACK; break;
    case DO_RENAME: { char f[PATH]; strcpy_s(f, p.arg); parent(f); if (allowed(one, "Rename", "Rename") && askName("Rename", leaf(p.arg), f, to) && renameTo(p.arg, to)) r = shell::BACK; break; }
    case DO_DELETE: case MARKS_DELETE: if (removeAll(one)) r = shell::BACK; break;
    case MARKS_CLEAR: markCount = 0; InterlockedIncrement(&changes); r = shell::BACK; break;
    case DO_COUNT: { Job t; DWORD dirs = 0; char a[PATH], s[24]; bool ok = true; Listing l; list(p.arg, l); for (int i = 0; ok && i < l.n; i++) ok = join(a, p.arg, l.v[i].name) && tally(a, t, dirs); shell::progressEnd(); sizeText(s, sizeof s, t.total); if (ok) shell::toast("%u files in %u folders, %s", t.files, dirs, s); else if (!t.stopped) shell::toast("%s", t.error); r = shell::STAY; break; }
    default: r = shell::STAY;
    }
    free(one.v); return r;
}
static shell::Result actFolder(const shell::Page& p, int row, WORD button)
{
    const Drive* d = driveOf(p.arg); if (!d || !d->writable) return shell::STAY;
    if (button == XINPUT_GAMEPAD_Y) { if (clip.n) paste(p.arg); else newFolder(p.arg); return shell::REFRESH; }
    if (button != XINPUT_GAMEPAD_X || row < 0 || p.rows[row].data >> 32) return shell::STAY; char q[PATH]; rowPath(p, row, q); repair(q); const char* n = leaf(q);
    if (_stricmp(markFolder, p.arg)) { strcpy_s(markFolder, p.arg); markCount = 0; } const int k = marked(p.arg, n); if (k >= 0) marks[k] = marks[--markCount]; else if (markCount < 1024) marks[markCount++] = hashOf(n); return shell::REFRESH;
}
}
