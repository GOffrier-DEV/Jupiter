// Plugins: programs of others inside Jupiter. The interface they are written against is sdk/jupiter_plugin.h; this is the other side of it.
// plugins\Name\Name.xex (or plugins\Name.xex) next to jupiter.xex is found while Jupiter runs, loaded, and loaded again when the file changes. Everything runs on the
// shell's worker thread. A plugin that faults is cut off and stays off; one that takes Jupiter down while it starts is skipped the next time.
#pragma once
#include <stddef.h>
#include "../../sdk/jupiter_plugin.h"
#ifdef TEST_PLUGINS
namespace plugins_test { static void run(); }
#endif
#ifdef TEST_DECODE
namespace decode_test { static void run(); }
#endif
namespace media_image { static void* big(size_t n); }                                                       // big blocks of memory, media_image.h
namespace plugins
{
using namespace homebrew;
enum { MOST = 32, PAGES = 128, SETTINGS = 256, ID = 0x50000000 };                        // ids of plugin rows and kinds of plugin pages: ID | number of the page << 16 | the plugin's own id
enum State { NONE, OFF, ON_, FAULT, REFUSED };                                           // REFUSED: it could not be loaded or did not want to start; tried again when the file changes
struct Plugin
{
    State state; char file[48], path[PATH], folder[PATH], why[96]; HMODULE module; const JupiterInfo* info; JupiterHost host; FILETIME time, pending; DWORD size; int calm;   // file: the name without .xex, its name in plugins.ini
    char name[48], version[24], author[48], licence[48], about[128], built[32]; void (*hear)(int, int, const char*, void*); void* hearUser; int (*idle)(void*); void* idleUser; char* saved; volatile LONG stale, broken;   // saved: its settings.ini as text
};
struct Page_ { int owner; JupiterPage d; char name[64], files[128]; };                   // owner -1 = free
struct Setting { int owner; JupiterSetting d; char key[32], name[64], text[64]; int value; };
struct Dec { int owner; JupiterDecoder d; char files[1024]; }; enum { DECODERS = 16 }; static Dec decs[DECODERS]; static CRITICAL_SECTION decDoor; struct Filmer { int owner; JupiterFilms f; }; static Filmer filmers[DECODERS]; static const JupiterMf* mfParts; static int speakers(); static bool filmsBusy(); static volatile LONG decSerial; static void (*dropped)(int owner);
enum { SOURCES = 4 }; struct Source { int owner, plugin; JupiterMusic m; char scheme[24]; volatile LONG calls; }; static Source sources[SOURCES];   // music from somewhere else. owner -1: no new calls; plugin: whose songs are in the library; calls: how many threads are inside it now. The scheme stays, so that its songs are known as such afterwards
static bool (*online)(); static bool (*songsOf)(int source, const JupiterSong* s, int n, bool first, bool last); static bool (*playOf)(int source, const JupiterSong* s, int n, int first, bool shuffle); static DWORD netKind = 0xFFFFFFFF, musicKind = 0xFFFFFFFF;   // the player's side, set by the media files; the kinds of the two Media pages plugins add rows to
    // decDoor: held during every call into a decoder. dropped: the player closes what it has open
static Plugin all[MOST]; static Page_ pages[PAGES]; static Setting sets[SETTINGS]; static bool begun, safe; static DWORD thread; static int lastTab = -1; static const shell::Tab* inner[WORLDS]; static shell::Tab outer[WORLDS];
#if defined TEST_PAD || defined TEST_DUMP
#define PLUGINS_DATA "game:\\testdata\\"
#else
#define PLUGINS_DATA "game:\\"
#endif
static const char* const kFolder = "game:\\plugins"; static const char* const kList = PLUGINS_DATA "plugins.ini";
static JupiterRow lent[shell::MAX_ROWS];                                                 // a plugin gets its page's rows here, with shorter names than ours hold

// ---- plugins.ini: one line for every plugin that is not simply on: Name=off, Name=fault and what the file was like, and Name=starting while it starts (starting2 the second time in a row: one start that was cut off, by switching the console off for example, is no reason to give a plugin up)
static char listText[4096]; static bool unsaved;                                          // unsaved: the file could not be written, stamp() tries again
static void readList() { DWORD n = 0; if (!readSmall(kList, listText, sizeof listText - 1, n)) n = 0; listText[n] = 0; }
static bool lookUp(const char* text, const char* key, char* value, int cap)               // key=value on a line of its own
{
    const size_t n = strlen(key); for (const char* l = text; l && *l;) { while (*l == '\r' || *l == '\n') l++; if (!_strnicmp(l, key, n) && l[n] == '=') { l += n + 1; int k = 0; while (*l && *l != '\r' && *l != '\n' && k + 1 < cap) value[k++] = *l++; value[k] = 0; return true; } l = strpbrk(l, "\r\n"); } return false;
}
static void saveList() { unsaved = !(listText[0] ? writeSmall(kList, listText, (DWORD)strlen(listText)) : DeleteFileA(kList) || GetLastError() == ERROR_FILE_NOT_FOUND); if (unsaved) sys::logf("PLUGIN plugins.ini could not be written\n"); }
static void mark(const Plugin& p, const char* value)                                     // NULL = on
{
    char was[24] = ""; const bool had = lookUp(listText, p.file, was, sizeof was); if (value ? had && !strcmp(was, value) : !had) return; static char t[sizeof listText]; int n = 0; const size_t k = strlen(p.file);
    for (const char* l = listText; *l;) { while (*l == '\r' || *l == '\n') l++; const char* e = strpbrk(l, "\r\n"); if (!e) e = l + strlen(l); if (e > l && !(!_strnicmp(l, p.file, k) && l[k] == '=') && n + (e - l) + 80 < sizeof t) n += _snprintf_s(t + n, sizeof t - n, _TRUNCATE, "%.*s\r\n", (int)(e - l), l); l = e; }
    if (value) n += _snprintf_s(t + n, sizeof t - n, _TRUNCATE, "%s=%s\r\n", p.file, value); t[max(n, 0)] = 0; strcpy_s(listText, t); saveList();
}

// A fault counts for this very file: after an update the plugin gets another chance
static void faultText(const Plugin& p, char* t, int cap) { sprintf_s(t, cap, "fault %08X", p.time.dwLowDateTime ^ p.time.dwHighDateTime ^ p.size); }
static void markFault(const Plugin& p) { char t[24]; faultText(p, t, sizeof t); mark(p, t); }

// ---- every call into a plugin goes through call(), which survives its faults
static void dropDecoders(int i) { bool any = false; EnterCriticalSection(&decDoor); for (int k = 0; k < DECODERS; k++) if (decs[k].owner == i) { decs[k].owner = -1; any = true; } for (int k = 0; k < DECODERS; k++) if (filmers[k].owner == i) { filmers[k].owner = -1; any = true; } int gone = -1; for (int k = 0; k < SOURCES; k++) if (sources[k].plugin == i) { sources[k].owner = sources[k].plugin = -1; gone = k; any = true; } LeaveCriticalSection(&decDoor); if (gone >= 0 && songsOf) songsOf(gone, NULL, 0, true, true); if (any) { if (dropped) dropped(i); InterlockedIncrement(&decSerial); } }
static void forget(int i) { dropDecoders(i); for (int k = 0; k < PAGES; k++) if (pages[k].owner == i) pages[k].owner = -1; for (int k = 0; k < SETTINGS; k++) if (sets[k].owner == i) sets[k].owner = -1; all[i].hear = NULL; all[i].idle = NULL; }
struct Call { enum Op { ENTRY, START, STOP, DETAIL, FILL, ACT, OPEN, HEAR, IDLE } op; int owner; const JupiterPage* page; JupiterView* view; const JupiterRow* row; WORD button; char* text; int cap, event, value; const char* what; bool ok; int result; };
static void carryOut(Call& c)
{
    Plugin& p = all[c.owner]; typedef const JupiterInfo* (*Entry)(const JupiterHost*);
    switch (c.op)
    {
    case Call::ENTRY: { Entry e = (Entry)GetProcAddress(p.module, (LPCSTR)1); p.info = e ? e(&p.host) : NULL; break; }
    case Call::START: c.result = p.info->start(); break; case Call::STOP: if (p.info->stop) p.info->stop(); break;
    case Call::DETAIL: c.page->detail(c.text, c.cap, c.page->user); break; case Call::FILL: c.page->fill(c.view, c.page->user); break;
    case Call::ACT: c.result = c.page->act(c.view, c.row, c.button, c.page->user); break; case Call::OPEN: c.page->open(c.view, c.row, c.text, c.page->user); break;
    case Call::HEAR: p.hear(c.event, c.value, c.what, p.hearUser); break; case Call::IDLE: c.result = p.idle(p.idleUser); break;
    }
}
static int noteFault(EXCEPTION_POINTERS* e, Plugin& p) { sys::logf("PLUGIN %s fault %08X at %p\n", p.file, e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress); _snprintf_s(p.why, sizeof p.why, _TRUNCATE, "Stopped after a fault (%08X)", e->ExceptionRecord->ExceptionCode); return EXCEPTION_EXECUTE_HANDLER; }
static bool guarded(Call& c) { __try { carryOut(c); return true; } __except (noteFault(GetExceptionInformation(), all[c.owner])) { return false; } }
static void fault(int i) { Plugin& p = all[i]; if (!p.why[0]) strcpy_s(p.why, "Stopped after a fault"); p.state = FAULT; p.info = NULL; forget(i); markFault(p); shell::toast("%s was switched off after a fault", p.name[0] ? p.name : p.file); p.stale = 1; }   // its module stays where it is: nobody knows what still points into it
static bool call(Call& c)
{
    Plugin& p = all[c.owner]; c.result = 0; const DWORD t = GetTickCount(); const bool ok = guarded(c); const DWORD ms = GetTickCount() - t; if (ok && ms > 200 && (c.op == Call::IDLE || c.op == Call::HEAR || c.op == Call::DETAIL)) sys::logf("PLUGIN %s was slow: %u ms\n", p.file, ms);
    if (!ok) { shell::progressEnd(); fault(c.owner); } return ok;
}
static Call make(Call::Op op, int owner) { Call c; ZeroMemory(&c, sizeof c); c.op = op; c.owner = owner; return c; }

static bool inList(const char* s, const char* ext) { const size_t m = strlen(ext); while (*s) { const size_t n = strcspn(s, ";"); if (n == m && !_strnicmp(s, ext, n)) return true; s += n; if (*s) s++; } return false; }

// ---- what plugins call. self = the Plugin
#define SELF Plugin& p = *(Plugin*)self; const int me = (int)(&p - all)
static bool ours(Plugin& p, const char* what) { if (GetCurrentThreadId() == thread) return true; sys::logf("PLUGIN %s: %s from another thread is refused\n", p.file, what); return false; }
static int hPage(void* self, const JupiterPage* d)
{
    SELF; if (!ours(p, "page") || !d || d->size < sizeof(JupiterPage) || !d->name || (!d->fill && !d->act) || d->place < 0 || d->place > JUPITER_MUSIC || (d->place == JUPITER_FILES && (!d->files || !d->fill))) { sys::logf("PLUGIN %s: a page was refused\n", p.file); return 0; }
    for (int i = 0; i < PAGES; i++) if (pages[i].owner < 0) { Page_& g = pages[i]; g.owner = me; g.d = *d; strncpy_s(g.name, d->name, _TRUNCATE); strncpy_s(g.files, d->files ? d->files : "", _TRUNCATE); return 1; } return 0;
}
static Setting* find(int me, const char* key) { for (int i = 0; i < SETTINGS; i++) if (sets[i].owner == me && !strcmp(sets[i].key, key)) return &sets[i]; return NULL; }
static int hSetting(void* self, const JupiterSetting* d)
{
    SELF; if (!ours(p, "setting") || !d || d->size < sizeof(JupiterSetting) || !d->key || !d->name || strlen(d->key) > 31 || strpbrk(d->key, "=\r\n") || d->high < d->low || (d->kind == JUPITER_CHOICE && !d->choices) || find(me, d->key)) { sys::logf("PLUGIN %s: a setting was refused\n", p.file); return 0; }
    for (int i = 0; i < SETTINGS; i++) if (sets[i].owner < 0)
    {
        Setting& s = sets[i]; ZeroMemory(&s, sizeof s); s.owner = me; s.d = *d; strcpy_s(s.key, d->key); strncpy_s(s.name, d->name, _TRUNCATE); s.value = d->first; strncpy_s(s.text, d->firstText ? d->firstText : "", _TRUNCATE); char v[64];
        if (p.saved && lookUp(p.saved, s.key, v, sizeof v)) { if (d->kind == JUPITER_TEXT) strcpy_s(s.text, v); else { char* e; const long n = strtol(v, &e, 10); if (e != v && n >= d->low && n <= d->high) s.value = (int)n; } } return 1;
    } return 0;
}
static int hDecoder(void* self, const JupiterDecoder* d)
{
    SELF; if (!ours(p, "decoder") || !d || d->size < sizeof(JupiterDecoder) || !d->files || strlen(d->files) > 1023 || !d->open || !d->read || !d->close) { sys::logf("PLUGIN %s: a decoder was refused\n", p.file); return 0; }
    for (int k = 0; k < DECODERS; k++) if (decs[k].owner < 0) { EnterCriticalSection(&decDoor); decs[k].d = *d; strcpy_s(decs[k].files, d->files); decs[k].owner = me; LeaveCriticalSection(&decDoor); InterlockedIncrement(&decSerial); return 1; } return 0;
}
static int hFilms(void* self, const JupiterFilms* f)
{
    SELF; if (!ours(p, "films") || !f || f->size < offsetof(JupiterFilms, stats) || !f->busy) { sys::logf("PLUGIN %s: its films were refused\n", p.file); return 0; }
    for (int k = 0; k < DECODERS; k++) if (filmers[k].owner < 0) { EnterCriticalSection(&decDoor); ZeroMemory(&filmers[k].f, sizeof filmers[k].f); memcpy(&filmers[k].f, f, min(f->size, (DWORD)sizeof(JupiterFilms))); filmers[k].owner = me; LeaveCriticalSection(&decDoor); return 1; } return 0;
}
static int hSpeakers(void*) { return speakers(); }
static int hNetwork(void*) { return online && online(); }
static int hMusic(void* self, const JupiterMusic* m)
{
    SELF; bool ok = ours(p, "music") && m && m->size >= sizeof(JupiterMusic) && m->scheme && m->open && m->ready && m->close; const size_t n = ok ? strlen(m->scheme) : 0; if (n < 3 || n > 20) ok = false; for (size_t i = 0; ok && i < n; i++) if (!isalnum((BYTE)m->scheme[i])) ok = false; int at = -1;
    if (ok) { EnterCriticalSection(&decDoor); for (int k = 0; k < SOURCES; k++) { Source& s = sources[k]; if (s.owner >= 0 && (s.owner == me || !_stricmp(s.scheme, m->scheme))) { at = -1; break; } if (s.owner < 0 && !s.calls && (at < 0 || !_stricmp(s.scheme, m->scheme) || sources[at].scheme[0] && !s.scheme[0] && _stricmp(sources[at].scheme, m->scheme))) at = k; } if (at >= 0) { Source& s = sources[at]; s.m = *m; strcpy_s(s.scheme, m->scheme); s.plugin = s.owner = me; } LeaveCriticalSection(&decDoor); }
    if (at < 0) sys::logf("PLUGIN %s: its music was refused\n", p.file); return at >= 0;
}
static int mySource(int me) { for (int k = 0; k < SOURCES; k++) if (sources[k].owner == me) return k; return -1; }
static int hSongs(void* self, const JupiterSong* s, int n, int first, int last) { SELF; (void)p; const int k = mySource(me); return k >= 0 && songsOf && (s || !n) && songsOf(k, s, n, first != 0, last != 0); }
static int hPlay(void* self, const JupiterSong* s, int n, int first, int shuffle) { SELF; const int k = mySource(me); return ours(p, "play") && k >= 0 && playOf && s && n > 0 && first >= 0 && first < n && playOf(k, s, n, first, shuffle != 0); }
static int hListen(void* self, void (*fn)(int, int, const char*, void*), void* user) { SELF; (void)me; p.hearUser = user; p.hear = fn; return 1; }
static int hIdle(void* self, int (*fn)(void*), void* user) { SELF; (void)me; p.idleUser = user; p.idle = fn; return 1; }
static JupiterRow* hAdd(JupiterView* v, const char* name, const char* detail)
{
    if (v->count >= shell::MAX_ROWS) return &v->rows[shell::MAX_ROWS - 1]; JupiterRow& r = v->rows[v->count++]; ZeroMemory(&r, sizeof r); r.image = -1; letters::copy(r.name, sizeof r.name, name); letters::copy(r.detail, sizeof r.detail, detail); return &r;
}
static void hLog(void* self, const char* t) { SELF; (void)me; sys::logf("[%s] %s\n", p.file, t); }
static void hToast(void*, const char* t) { shell::toast("%s", t); }
static void hRefresh(void* self) { SELF; (void)me; InterlockedExchange(&p.stale, 1); shell::ring(); }
static int hAsk(void* self, const char* t, const char* yes, const char* no, int hold) { SELF; (void)me; return ours(p, "ask") && shell::ask(t, yes, no, hold != 0); }
static int hProgress(void* self, const char* t, float part) { SELF; (void)me; return ours(p, "progress") && shell::progress(t, part); }
static void hProgressEnd(void* self) { SELF; (void)me; if (ours(p, "progressEnd")) shell::progressEnd(); }
static int hKeyboard(void* self, const char* title, const char* first, char* out, int cap) { SELF; (void)me; return ours(p, "keyboard") && shell::keyboard(anyPad(), title, first, out, cap); }
static short hImage(void* self, ULONGLONG key, const void* b, DWORD n) { SELF; (void)me; return ours(p, "image") ? shell::image(hashOf(p.path) ^ (key + 1) * 0x9E3779B97F4A7C15ull, b, n) : -1; }
static int hLaunch(void* self, const char* path) { SELF; (void)me; return ours(p, "launch") ? homebrew::start(path) : JUPITER_STAY; }
static int hNumber(void* self, const char* key) { SELF; (void)p; const Setting* s = find(me, key); return s ? s->value : 0; }
static const char* hText(void* self, const char* key) { SELF; (void)p; const Setting* s = find(me, key); return s ? s->text : ""; }
static bool replaceFile(const char* path, const void* b, DWORD n)                        // a new file first, then in the old one's place
{
    char t[PATH]; if (_snprintf_s(t, sizeof t, _TRUNCATE, "%s.new", path) < 0 || !writeSmall(t, (const char*)b, n)) return false; DeleteFileA(path); return MoveFileA(t, path) != FALSE;
}
static void settingsPath(const Plugin& p, char* to) { if (PLUGINS_DATA[5] == '\\' && PLUGINS_DATA[6]) _snprintf_s(to, PATH, _TRUNCATE, "%s%s.ini", PLUGINS_DATA, p.file); else _snprintf_s(to, PATH, _TRUNCATE, "%ssettings.ini", p.folder); }
static bool keep(int me)
{
    Plugin& p = all[me]; char* t = (char*)malloc(32768); if (!t) return false; int n = 0; t[0] = 0;
    for (int i = 0; i < SETTINGS; i++) if (sets[i].owner == me && n < 32000) n += sets[i].d.kind == JUPITER_TEXT ? _snprintf_s(t + n, 32768 - n, _TRUNCATE, "%s=%s\r\n", sets[i].key, sets[i].text) : _snprintf_s(t + n, 32768 - n, _TRUNCATE, "%s=%d\r\n", sets[i].key, sets[i].value);
    char q[PATH]; settingsPath(p, q); CreateDirectoryA(p.folder, NULL); const bool ok = replaceFile(q, t, (DWORD)n); free(p.saved); p.saved = t; if (!ok) shell::toast("The settings of %s could not be saved", p.name); return ok;
}
static void (*settled)(const char* key);                                                 // the user changed a setting of a plugin
static bool changed(int me, const char* key) { const bool ok = keep(me); Plugin& p = all[me]; p.stale = 1; if (p.hear) { Call c = make(Call::HEAR, me); c.event = JUPITER_EVENT_SETTING; c.what = key; call(c); } return ok; }
static int hSetNumber(void* self, const char* key, int v) { SELF; Setting* s = ours(p, "setNumber") ? find(me, key) : NULL; if (!s || s->d.kind == JUPITER_TEXT || v < s->d.low || v > s->d.high) return 0; if (s->value == v) return 1; s->value = v; return keep(me); }
static int hSetText(void* self, const char* key, const char* v) { SELF; Setting* s = ours(p, "setText") ? find(me, key) : NULL; if (!s || s->d.kind != JUPITER_TEXT || strpbrk(v, "\r\n")) return 0; strncpy_s(s->text, v, _TRUNCATE); return keep(me); }
static void* hRead(void*, const char* path, DWORD most, DWORD* size) { const ULONGLONG n = fileSize(path); if (size) *size = 0; if (n > most || isFolder(path)) return NULL; char* b = (char*)malloc((size_t)n + 1); DWORD got = 0; if (!b || !readSmall(path, b, (DWORD)n, got)) { free(b); return NULL; } b[got] = 0; if (size) *size = got; return b; }
static void hRelease(void*, void* b) { free(b); }
static int hWrite(void* self, const char* path, const void* b, DWORD n) { SELF; (void)me; if (within(path, p.folder)) CreateDirectoryA(p.folder, NULL); return replaceFile(path, b, n); }
static int hTab(void*) { return shell::front; }

// ---- loading
static bool emptied(int i, Source* s) { for (int t = 0; t < 1600; t++) { bool any = false; for (int k = 0; k < SOURCES; k++) if (s[k].calls) any = true; if (!any) return true; Sleep(10); } sys::logf("PLUGIN %s still works for the player, it stays loaded\n", all[i].file); return false; }
static bool dropFilms(int i); static bool stop(int i, State next)                          // false: a film is still busy, nothing was changed
{
    Plugin& p = all[i]; if (p.module && p.state != FAULT && !dropFilms(i)) return false; const bool source = mySource(i) >= 0; dropDecoders(i); if (p.state == ON_ && p.info) { Call c = make(Call::STOP, i); if (!call(c)) return true; } forget(i); if (p.module && p.state != FAULT && (!source || emptied(i, sources))) { FreeLibrary(p.module); p.module = NULL; } p.info = NULL; free(p.saved); p.saved = NULL; p.state = next; p.why[0] = 0; for (int t = 0; t < WORLDS; t++) shell::refresh(t); return true;
}
static bool refuse(int i, const char* why) { Plugin& p = all[i]; sys::logf("PLUGIN %s: %s\n", p.file, why); if (!stop(i, REFUSED)) { dropDecoders(i); p.state = REFUSED; } strncpy_s(p.why, why, _TRUNCATE); mark(p, NULL); return false; }
static bool said(const char* s) { return s && *s; }
static bool start(int i)
{
    Plugin& p = all[i]; if (p.module) { strcpy_s(p.why, "Restart Jupiter to load it again"); return false; }   // it was kept after a fault, because something may still point into it: a second try must not free it
     const DWORD t = GetTickCount(); Xex x; if (!readXex(p.path, x)) return refuse(i, "This is not a program file"); if (!x.isDll()) return refuse(i, "This is a program, not a plugin"); { char was[24] = ""; lookUp(listText, p.file, was, sizeof was); mark(p, !strcmp(was, "starting") ? "starting2" : "starting"); moment("plugin"); }
    ZeroMemory(&p.host, sizeof p.host); JupiterHost& h = p.host; h.size = sizeof h; h.api = JUPITER_API; h.self = &p; h.version = JUPITER_VERSION; h.folder = p.folder; h.page = hPage; h.setting = hSetting; h.listen = hListen; h.idle = hIdle; h.add = hAdd; h.log = hLog; h.toast = hToast; h.refresh = hRefresh; h.ask = hAsk; h.progress = hProgress;
    h.progressEnd = hProgressEnd; h.keyboard = hKeyboard; h.image = hImage; h.launch = hLaunch; h.number = hNumber; h.text = hText; h.setNumber = hSetNumber; h.setText = hSetText; h.read = hRead; h.release = hRelease; h.write = hWrite; h.tab = hTab; h.decoder = hDecoder; h.films = hFilms; h.mf = mfParts; h.speakers = hSpeakers; h.network = hNetwork; h.music = hMusic; h.songs = hSongs; h.play = hPlay;
    p.module = LoadLibrary(p.path); if (!p.module && GetLastError() == ERROR_INVALID_ADDRESS) { char q[PATH]; strcpy_s(q, p.path); q[strlen(q) - 4] = 0; strcat_s(q, ".alt.xex"); if (exists(q)) p.module = LoadLibrary(q); else SetLastError(ERROR_INVALID_ADDRESS); }   // its place in memory is taken: the same plugin, linked for another one
    if (!p.module) { char s[96]; const DWORD e = GetLastError(); if (e == ERROR_INVALID_ADDRESS) return refuse(i, "Another plugin has its place in memory"); _snprintf_s(s, sizeof s, _TRUNCATE, "The console did not load it (error %u)", e); return refuse(i, s); }
    Call c = make(Call::ENTRY, i); if (!call(c)) return false; if (!p.info || p.info->size < sizeof(JupiterInfo) || !p.info->start) return refuse(i, "This is not a Jupiter plugin"); if (!said(p.info->name) || !said(p.info->author) || !said(p.info->licence)) return refuse(i, "It does not say its name, author and licence"); if (!said(p.info->version) || strspn(p.info->version, "0123456789.") != strlen(p.info->version)) return refuse(i, "Its version is not a number like 1.0"); if (p.info->api > JUPITER_API) return refuse(i, "It needs a newer Jupiter");
    strncpy_s(p.name, p.info->name, _TRUNCATE); strncpy_s(p.version, p.info->version, _TRUNCATE); strncpy_s(p.author, p.info->author, _TRUNCATE); strncpy_s(p.licence, p.info->licence, _TRUNCATE); strncpy_s(p.built, p.info->built ? p.info->built : "", _TRUNCATE); strncpy_s(p.about, p.info->about ? p.info->about : "", _TRUNCATE);
    { char q[PATH]; settingsPath(p, q); DWORD n = 0; p.saved = (char*)malloc(32769); if (p.saved) { if (!readSmall(q, p.saved, 32768, n)) n = 0; p.saved[n] = 0; } }
    c = make(Call::START, i); if (!call(c)) return false; if (!c.result) return refuse(i, "It decided not to start"); p.state = ON_; p.why[0] = 0; mark(p, NULL); moment("plugin on"); sys::logf("PLUGIN %s: %s %s is on, %u ms, at %p\n", p.file, p.name, p.version, GetTickCount() - t, p.module); for (int k = 0; k < WORLDS; k++) shell::refresh(k); return true;
}
static void found(const char* path, const char* file, const Entry& e)
{
    char n[48]; strncpy_s(n, file, _TRUNCATE); if (isXex(n)) n[strlen(n) - 4] = 0; int at = -1; for (int i = 0; i < MOST; i++) { if (all[i].state != NONE && !_stricmp(all[i].file, n)) { at = i; break; } if (all[i].state == NONE && at < 0) at = i; } if (at < 0) return; Plugin& p = all[at];
    if (p.state == NONE)
    {
        ZeroMemory(&p, sizeof p); strcpy_s(p.file, n); strcpy_s(p.name, n); strcpy_s(p.path, path); _snprintf_s(p.folder, sizeof p.folder, _TRUNCATE, "%s\\%s\\", kFolder, n); p.time = p.pending = e.time; p.size = (DWORD)e.size; char v[24] = ""; lookUp(listText, n, v, sizeof v);
        if (!strcmp(v, "starting")) v[0] = 0; if (!strcmp(v, "starting2")) { markFault(p); strcpy_s(v, "fault"); shell::toast("%s was skipped: Jupiter stopped while it started", n); } if (!strncmp(v, "fault ", 6)) { char now_[24]; faultText(p, now_, sizeof now_); if (strcmp(v, now_)) { v[0] = 0; mark(p, NULL); } else strcpy_s(v, "fault"); } p.state = !strcmp(v, "fault") ? FAULT : OFF; if (p.state == FAULT) strcpy_s(p.why, "Switched off after a fault"); if (!v[0] && !safe) start(at); return;
    }
    if (!CompareFileTime(&p.time, &e.time) && p.size == (DWORD)e.size) return; if (CompareFileTime(&p.pending, &e.time) || p.size != (DWORD)e.size) { p.pending = e.time; p.size = (DWORD)e.size; p.calm = 0; return; } if (++p.calm < 2) return;   // it may still be on its way: two quiet looks first
    if (p.state == ON_ && filmsBusy()) return;                                           // a film runs with it: afterwards
    const bool was = p.state == ON_; if (was && !stop(at, OFF)) return; p.time = e.time; if (p.state == OFF && !was || p.module && p.state == FAULT) return; sys::logf("PLUGIN %s changed\n", p.file); if (p.state != FAULT || !p.module) start(at);
}
static int look()                                                                        // new, changed and vanished files. Cheap enough for once a second: a folder with a handful of entries
{
    Listing l; bool seen[MOST]; ZeroMemory(seen, sizeof seen); if (exists(kFolder)) list(kFolder, l); int n = 0;
    for (int i = 0; i < l.n; i++)
    {
        char q[PATH], f[PATH]; Entry e = l.v[i]; if (!join(q, kFolder, e.name)) continue; if (e.folder) { _snprintf_s(f, sizeof f, _TRUNCATE, "%s\\%s.xex", q, e.name); WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(f, GetFileExInfoStandard, &d)) continue; e.size = d.nFileSizeLow; e.time = d.ftLastWriteTime; found(f, e.name, e); } else if (isXex(e.name) && !strstr(e.name, ".alt.")) found(q, e.name, e); else continue;
        for (int k = 0; k < MOST; k++) { char m[48]; strncpy_s(m, e.name, _TRUNCATE); if (!e.folder && isXex(m)) m[strlen(m) - 4] = 0; if (all[k].state != NONE && !_stricmp(all[k].file, m)) seen[k] = true; }
    }
    for (int k = 0; k < MOST; k++) if (all[k].state != NONE) { if (seen[k] || filmsBusy()) n++; else { if (!stop(k, NONE)) { n++; continue; } sys::logf("PLUGIN %s is gone\n", all[k].file); if (!all[k].module) all[k].state = NONE; } } return n;
}
static int count(bool on) { int n = 0; for (int i = 0; i < MOST; i++) if (on ? all[i].state == ON_ : all[i].state != NONE) n++; return n; }
static void tell(int event, int value) { for (int i = 0; i < MOST; i++) if (all[i].state == ON_ && all[i].hear) { Call c = make(Call::HEAR, i); c.event = event; c.value = value; call(c); } }
static void leaving() { if (GetCurrentThreadId() == thread) tell(JUPITER_EVENT_LEAVING, 0); }

// ---- sound files, for the music player and the search for songs; any thread, one call at a time
struct Sound { int owner; JupiterDecoder d; void* sound; HANDLE file; JupiterStream in; JupiterSound about; char name[256]; int from; JupiterMusic src; void* stream; JupiterStream given; };   // from: the source it comes from, -1 = a file; src: its functions, for as long as the stream is open; given: what the source filled in
static int speakers()                                                                     //  what the console is set to: the digital outputs with Dolby Digital or WMA Pro carry six channels, everything else two
{
#ifdef TEST_SPEAKERS
    return TEST_SPEAKERS;
#else
    KRNL_PROC(16, LONG, (WORD category, WORD setting, void* to, WORD size, WORD* need), read); DWORD v = 0; WORD n = 0; const bool ok = read && read(3, 11, &v, 4, &n) >= 0; static DWORD said = 0xFFFFFFFF; if (said != v) { said = v; sys::logf("the console's sound setting is %08X\n", v); } return ok && v & 0x00030000 ? 6 : 2;
#endif
}
static int fileRead(void* f, void* to, int n) { DWORD g = 0; return ReadFile((HANDLE)f, to, n, &g, NULL) ? (int)g : -1; }
static long long fileSeek(void* f, long long to) { LARGE_INTEGER a, b; a.QuadPart = to; return SetFilePointerEx((HANDLE)f, a, &b, FILE_BEGIN) ? b.QuadPart : -1; }
static int decFault(EXCEPTION_POINTERS* e, int owner) { sys::logf("PLUGIN %s fault %08X at %p while decoding\n", all[owner].file, e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress); return EXCEPTION_EXECUTE_HANDLER; }
static int decCall(Sound& s, int what, short* to, int n)                                   // 0 open, 1 read, 2 seek, 3 close
{
    __try { switch (what) { case 0: s.sound = s.d.open(&s.in, &s.about, s.d.user); return s.sound != NULL; case 1: return s.d.read(s.sound, to, n); case 2: return s.d.seek ? s.d.seek(s.sound, n) : 0; default: s.d.close(s.sound); return 0; } }
    __except (decFault(GetExceptionInformation(), s.owner)) { s.sound = NULL; for (int k = 0; k < DECODERS; k++) if (decs[k].owner == s.owner) decs[k].owner = -1; InterlockedExchange(&all[s.owner].broken, 1); InterlockedIncrement(&decSerial); return -1; }   // the worker does the rest in stamp()
}
static int decoderFor(const char* path) { const char* e = strrchr(leaf(path), '.'); if (e) for (int k = 0; k < DECODERS; k++) if (decs[k].owner >= 0 && inList(decs[k].files, e + 1)) return k; return -1; }
static bool decodes(const char* path) { EnterCriticalSection(&decDoor); const bool ok = decoderFor(path) >= 0; LeaveCriticalSection(&decDoor); return ok; }
// from somewhere else: scheme:\id.suffix is the "file". A source gets a call only while calls counts it, so that its plugin is not unloaded under it
static bool remote(const char* path) { const char* c = strchr(path, ':'); if (c && c[1] == '\\') for (int k = 0; k < SOURCES; k++) if (strlen(sources[k].scheme) == (size_t)(c - path) && !_strnicmp(sources[k].scheme, path, c - path)) return true; return false; }
static void remotePath(char* to, int cap, int source, const JupiterSong& s) { _snprintf_s(to, cap, _TRUNCATE, "%s:\\%s.%s", sources[source].scheme, s.id, s.suffix && *s.suffix ? s.suffix : "mp3"); }
static void remoteId(char* to, int cap, const char* path) { const char* c = strchr(path, ':'); strncpy_s(to, cap, c && c[1] ? c + 2 : "", _TRUNCATE); char* d = strrchr(to, '.'); if (d) *d = 0; }
static int enter(const char* path) { int k = -1; const char* c = strchr(path, ':'); if (!c || c[1] != '\\') return -1; EnterCriticalSection(&decDoor); for (int i = 0; i < SOURCES; i++) if (sources[i].owner >= 0 && strlen(sources[i].scheme) == (size_t)(c - path) && !_strnicmp(sources[i].scheme, path, c - path)) { k = i; InterlockedIncrement(&sources[i].calls); break; } LeaveCriticalSection(&decDoor); return k; }
static void leave(int k) { InterlockedDecrement(&sources[k].calls); }
static int sourceFault(EXCEPTION_POINTERS* e, int k) { const int o = sources[k].plugin; sources[k].owner = -1; if (o < 0) return EXCEPTION_EXECUTE_HANDLER; InterlockedExchange(&all[o].broken, 1); return decFault(e, o); }   // the worker does the rest in stamp()
static int sourceCall(Sound& s, int what, const char* id)                                   // 0 open, 1 ready, 2 close
{
    __try { switch (what) { case 0: s.stream = s.src.open(id, &s.given, s.src.user); return s.stream != NULL; case 1: return s.stream ? s.src.ready(s.stream, s.src.user) : JUPITER_NO_SERVER; default: s.src.close(s.stream, s.src.user); s.stream = NULL; return 0; } }
    __except (sourceFault(GetExceptionInformation(), s.from)) { s.stream = NULL; return what ? JUPITER_NO_SERVER : 0; }
}
static int farRead(void* u, void* to, int n) { Sound& s = *(Sound*)u; if (!s.stream) return -1; __try { return s.given.read(s.given.user, to, n); } __except (sourceFault(GetExceptionInformation(), s.from)) { s.stream = NULL; return -1; } }
static long long farSeek(void* u, long long to) { Sound& s = *(Sound*)u; if (!s.stream) return -1; __try { return s.given.seek(s.given.user, to); } __except (sourceFault(GetExceptionInformation(), s.from)) { s.stream = NULL; return -1; } }
static void* askCover(int k, const char* id, int side, DWORD* n) { __try { return sources[k].m.cover(id, side, n, sources[k].m.user); } __except (sourceFault(GetExceptionInformation(), k)) { return NULL; } }
static void giveCover(int k, void* b) { __try { sources[k].m.release(b, sources[k].m.user); } __except (sourceFault(GetExceptionInformation(), k)) {} }
static void* remoteCover(const char* path, int side, DWORD& n)                              // any thread but the one that draws, may wait. From media_image::big, or NULL
{
    n = 0; const int k = enter(path); if (k < 0) return NULL; char id[256]; remoteId(id, sizeof id, path); void* r = NULL; void* b = sources[k].m.cover && sources[k].m.release ? askCover(k, id, side, &n) : NULL; if (b) { r = n ? media_image::big(n) : NULL; if (r) memcpy(r, b, n); giveCover(k, b); } leave(k); return r;
}
static int askNumbers(int k, const char* id, char* release, char* isrc) { __try { return sources[k].m.numbers(id, release, isrc, sources[k].m.user); } __except (sourceFault(GetExceptionInformation(), k)) { return 0; } }
static void remoteNumbers(const char* path, char* release, char* isrc)                      // 40 and 16 bytes; may wait
{
    release[0] = isrc[0] = 0; const int k = enter(path); if (k < 0) return; char id[256], a[256] = "", b[256] = ""; remoteId(id, sizeof id, path); if (sources[k].m.numbers && askNumbers(k, id, a, b)) { a[255] = b[255] = 0; strncpy_s(release, 40, a, _TRUNCATE); strncpy_s(isrc, 16, b, _TRUNCATE); } leave(k);
}
static void sayPlaying(int k, const char* id, int on, int ms, int length) { __try { if (sources[k].m.playing) sources[k].m.playing(id, on, ms, length, sources[k].m.user); } __except (sourceFault(GetExceptionInformation(), k)) {} }
static void hearing(const char* path, bool on, DWORD ms, DWORD length)                       // worker, about once a second; NULL = nothing is loaded
{
    static int was = -1; const int k = path ? enter(path) : -1; if (was >= 0 && was != k && sources[was].owner >= 0) sayPlaying(was, NULL, 0, 0, 0); was = k; if (k < 0) return; char id[256]; remoteId(id, sizeof id, path); sayPlaying(k, id, on, (int)ms, (int)length); leave(k);
}

static void soundClose(Sound& s) { EnterCriticalSection(&decDoor); if (s.sound) decCall(s, 3, NULL, 0); s.sound = NULL; LeaveCriticalSection(&decDoor); if (s.stream) sourceCall(s, 2, NULL); if (s.file != INVALID_HANDLE_VALUE) CloseHandle(s.file); s.file = INVALID_HANDLE_VALUE; }
static bool channelsOk(int n, int speakers) { return n == 1 || n == 2 || n == 6 && speakers >= 6; }
enum { FIRST = 128 * 1024 };                                                             // so much must have come before a decoder looks at a song from somewhere else
static bool soundAsk(const char* path, Sound& s)                                            // opening in three steps: ask for the bytes, look now and then whether enough are there, let the decoder begin. Only the last one can wait
{
    ZeroMemory(&s, sizeof s); s.from = -1; s.file = INVALID_HANDLE_VALUE; strncpy_s(s.name, leaf(path), _TRUNCATE); if (!remote(path)) { s.file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL); if (s.file == INVALID_HANDLE_VALUE) return false; LARGE_INTEGER z; if (!GetFileSizeEx(s.file, &z)) z.QuadPart = 0; s.in.user = s.file; s.in.read = fileRead; s.in.seek = fileSeek; s.in.size = z.QuadPart; return true; }
    if (!decodes(path)) return false; const int k = enter(path); if (k < 0) return false; s.from = k; s.src = sources[k].m; char id[256]; remoteId(id, sizeof id, path); s.given.size = -1; const bool ok = sourceCall(s, 0, id) != 0; leave(k); return ok && s.given.read && s.given.seek;
}
static int soundReady(Sound& s) { return s.from < 0 ? JUPITER_ALL_READY : sourceCall(s, 1, NULL); }   // as JupiterMusic::ready
static bool soundBegin(const char* path, Sound& s, bool any = false)                       // any: whatever its name says, for tests
{
    if (s.from >= 0) { s.in = s.given; s.in.user = &s; s.in.read = farRead; s.in.seek = farSeek; }
    s.in.name = s.name; s.in.speakers = speakers(); s.about.size = sizeof s.about; EnterCriticalSection(&decDoor); int k = decoderFor(path); for (int i = 0; any && k < 0 && i < DECODERS; i++) if (decs[i].owner >= 0) k = i; bool ok = false; if (k >= 0) { s.owner = decs[k].owner; s.d = decs[k].d; ok = decCall(s, 0, NULL, 0) > 0; } LeaveCriticalSection(&decDoor);
    if (ok && (s.about.rate < 1000 || s.about.rate > 48000 || !channelsOk(s.about.channels, s.in.speakers))) { sys::logf("PLUGIN %s: %d Hz, %d channels is not possible\n", all[s.owner].file, s.about.rate, s.about.channels); ok = false; } if (!ok) soundClose(s); return ok;
}
static bool soundOpen(const char* path, Sound& s, bool any = false) { if (!soundAsk(path, s)) { soundClose(s); return false; } for (int t = 0; t < 1000; t++) { const int r = soundReady(s); if (r == JUPITER_ALL_READY || r >= FIRST) return soundBegin(path, s, any); if (r < 0) break; Sleep(15); } soundClose(s); return false; }   // all three at once
static int soundRead(Sound& s, short* to, int frames) { EnterCriticalSection(&decDoor); const int n = s.sound ? decCall(s, 1, to, frames) : -1; LeaveCriticalSection(&decDoor); return min(n, frames); }
// ---- films, for media_supply.h
static int filmFault(EXCEPTION_POINTERS* e, int owner) { InterlockedExchange(&all[owner].broken, 1); return decFault(e, owner); }
static void* askFilm(const JupiterFilms& f, int owner, const char* path, DWORD kind) { __try { return path ? f.source ? f.source(path, f.user) : NULL : f.decoder ? f.decoder(kind, f.user) : NULL; } __except (filmFault(GetExceptionInformation(), owner)) { return NULL; } }
static bool askBusy(const JupiterFilms& f, int owner) { __try { return f.busy && f.busy(f.user) != 0; } __except (filmFault(GetExceptionInformation(), owner)) { return false; } }
static int filmCalls; static bool filmer(int k, JupiterFilms& f, int& owner) { EnterCriticalSection(&decDoor); owner = filmers[k].owner; if (owner >= 0) f = filmers[k].f; if (owner >= 0) filmCalls++; LeaveCriticalSection(&decDoor); return owner >= 0; }   // a copy: the door is not held while the plugin works. It counts as a call until filmDone(), and stop() unloads nothing meanwhile
static void filmDone() { EnterCriticalSection(&decDoor); filmCalls--; LeaveCriticalSection(&decDoor); }
static void* filmPart(const char* path, DWORD kind) { JupiterFilms f; int o; for (int k = 0; k < DECODERS; k++) if (filmer(k, f, o)) { void* p = askFilm(f, o, path, kind); filmDone(); if (p) return p; } return NULL; }
static bool filmsBusy() { JupiterFilms f; int o; for (int k = 0; k < DECODERS; k++) if (filmer(k, f, o)) { const bool b = askBusy(f, o); filmDone(); if (b) return true; } return false; }
static bool dropFilms(int i)                                                             // false: a film of this plugin runs or is being opened, it must stay loaded. After true no new one can begin
{
    EnterCriticalSection(&decDoor); bool free_ = !filmCalls; for (int k = 0; free_ && k < DECODERS; k++) if (filmers[k].owner == i && askBusy(filmers[k].f, i)) free_ = false; if (free_) for (int k = 0; k < DECODERS; k++) if (filmers[k].owner == i) filmers[k].owner = -1; LeaveCriticalSection(&decDoor); return free_;
}
static bool filmStats(JupiterFilmStats& s, const char*& name)                               // of the plugin that has a part in the film now
{
    JupiterFilms f; int o; for (int k = 0; k < DECODERS; k++) if (filmer(k, f, o)) { ZeroMemory(&s, sizeof s); s.size = sizeof s; if (f.stats) __try { f.stats(&s, f.user); } __except (EXCEPTION_EXECUTE_HANDLER) { filmers[k].f.stats = NULL; ZeroMemory(&s, sizeof s); } filmDone(); s.sound[sizeof s.sound - 1] = 0; if (s.decodes || s.reads) { name = all[o].name; return true; } } return false;
}
static bool filmReaders() { for (int k = 0; k < DECODERS; k++) if (filmers[k].owner >= 0) return true; return false; }

// ---- a plugin's own film engine, for media_player.h. Only the thread that draws calls these. A fault ends it like a refusal: the console's player goes on
static struct { const JupiterFilmEngine* e; void *user, *film; int owner; } filming;
#define ENGINE(what) if (filming.film) __try { what; } __except (filmFault(GetExceptionInformation(), filming.owner)) { filming.film = NULL; }
static void* askEngine(const JupiterFilms& f, int owner, const char* path, double from, const JupiterFilmHost& h) { __try { return f.engine->open(path, from, &h, f.user); } __except (filmFault(GetExceptionInformation(), owner)) { return NULL; } }
static bool engineOpen(const char* path, double from, const JupiterFilmHost& h) { JupiterFilms f; int o; for (int k = 0; k < DECODERS; k++) if (filmer(k, f, o)) { void* p = f.engine && f.engine->size >= FIELD_OFFSET(JupiterFilmEngine, about) ? askEngine(f, o, path, from, h) : NULL; filmDone(); if (p) { filming.e = f.engine; filming.user = f.user; filming.owner = o; filming.film = p; return true; } } return false; }
static void engineClose() { ENGINE(filming.e->close(filming.film)) filming.film = NULL; } static void engineRefresh() { ENGINE(filming.e->refresh(filming.film)) } static void engineDraw(float x, float y, float w, float h) { ENGINE(filming.e->draw(filming.film, x, y, w, h)) } static void enginePause(bool on) { ENGINE(filming.e->pause(filming.film, on)) }
static bool engineSeek(double to) { int r = 0; ENGINE(r = filming.e->seek(filming.film, to)) return r != 0; } static bool engineSpeed(float rate) { int r = 0; ENGINE(r = filming.e->speed(filming.film, rate)) return r != 0; }
static int engineAbout(int kind, int n, JupiterFilmTrack& t) { int r = -1; ZeroMemory(&t, sizeof t); t.size = sizeof t; if (filming.film && filming.e->size >= FIELD_OFFSET(JupiterFilmEngine, about) + sizeof(void*) && filming.e->about) { ENGINE(r = filming.e->about(filming.film, kind, n, &t)) } if (!filming.film) r = -1; t.language[sizeof t.language - 1] = t.title[sizeof t.title - 1] = t.format[sizeof t.format - 1] = 0; return r; }   // -1: it cannot say
static bool engineTrack(int kind, int n) { int r = 0; ENGINE(r = filming.e->track(filming.film, kind, n)) return r != 0; }
static void engineLook(JupiterFilmLook& l) { ZeroMemory(&l, sizeof l); l.size = sizeof l; l.state = JUPITER_FILM_REFUSED; ENGINE(filming.e->look(filming.film, &l)) if (!filming.film) { l.state = JUPITER_FILM_REFUSED; l.why = "it stopped after a fault"; l.picture = 0; l.subtitle = NULL; } }
static bool engineFigures(JupiterFilmFigures& f, const char*& name) { ZeroMemory(&f, sizeof f); f.size = sizeof f; ENGINE(filming.e->figures(filming.film, &f)) if (!filming.film) return false; name = all[filming.owner].name; return true; }
#undef ENGINE

// ---- pages of plugins, between the shell and the tab
static JupiterView view; static bool mineId(DWORD id) { return (id & 0xF0000000) == ID; } static Page_* pageOf(DWORD id) { Page_& g = pages[id >> 16 & 0xfff]; return mineId(id) && (id >> 16 & 0xfff) < PAGES && g.owner >= 0 ? &g : NULL; }
static void lend(JupiterRow& to, const shell::Row& r) { ZeroMemory(&to, sizeof to); letters::copy(to.name, sizeof to.name, r.name); strcpy_s(to.detail, r.detail); to.flags = r.flags; to.image = r.image; to.id = mineId(r.id) ? r.id & 0xffff : r.id; to.data = r.data; }
static void in(const shell::Page& p)
{
    ZeroMemory(&view, sizeof view); view.size = sizeof view; const bool own = mineId(p.kind); view.id = own ? p.kind & 0xffff : 0; view.data = own ? p.data : 0; view.arg = p.arg; letters::copy(view.title, sizeof view.title, p.title); strcpy_s(view.note, p.note); strcpy_s(view.tip, p.tip); strcpy_s(view.a, p.a); strcpy_s(view.x, p.x); strcpy_s(view.y, p.y);
    view.rows = lent; view.count = p.count; for (int i = 0; i < p.count; i++) lend(lent[i], p.rows[i]);
}
static int home(const shell::Page& p) { return p.player ? 2 : p.tab; }                     // as shell::owner: the player belongs to the Media tab wherever it is open
static void fill(shell::Page& p)
{
    if (mineId(p.kind))
    {
        Page_* g = pageOf(p.kind); if (!g || !g->d.fill) { p.state = shell::FAILED; strcpy_s(p.note, "This plugin is off"); return; } in(p); Call c = make(Call::FILL, g->owner); c.page = &g->d; c.view = &view; if (!call(c)) { p.count = 0; p.state = shell::FAILED; strcpy_s(p.note, "This plugin was switched off after a fault"); return; }
        p.count = max(0, min(view.count, (int)shell::MAX_ROWS)); view.title[sizeof view.title - 1] = 0; letters::copy(p.title, sizeof p.title, view.title); strncpy_s(p.note, view.note, _TRUNCATE); strncpy_s(p.tip, view.tip, _TRUNCATE); strncpy_s(p.a, view.a, _TRUNCATE); strncpy_s(p.x, view.x, _TRUNCATE); strncpy_s(p.y, view.y, _TRUNCATE); if (view.failed) p.state = shell::FAILED;
        for (int i = 0; i < p.count; i++) { JupiterRow& l = lent[i]; shell::Row& r = p.rows[i]; l.name[sizeof l.name - 1] = l.detail[sizeof l.detail - 1] = 0; ZeroMemory(&r, sizeof r); strcpy_s(r.name, l.name); strcpy_s(r.detail, l.detail); r.flags = l.flags; r.image = l.image; r.id = ID | (DWORD)(g - pages) << 16 | (l.id & 0xffff); r.data = l.data; } return;
    }
    if (inner[home(p)]->fill) inner[home(p)]->fill(p); else { p.state = shell::FAILED; strcpy_s(p.note, "Not available"); } const bool root = !p.kind, file = p.tab == 1 && p.kind == MANAGE_ITEM && p.state == shell::READY && !isFolder(p.arg), net = home(p) == 2 && p.kind == netKind, music = home(p) == 2 && p.kind == musicKind; int first = 0;
    for (int i = 0; i < PAGES && (root || file || net || music); i++)
    {
        Page_& g = pages[i]; if (g.owner < 0 || g.d.place != (root ? p.tab : net ? JUPITER_NETWORK : music ? JUPITER_MUSIC : JUPITER_FILES)) continue;
        if (file) { const char* dot = strrchr(leaf(p.arg), '.'); bool fits = !strcmp(g.files, "*"); for (const char* s = g.files; dot && !fits && *s;) { fits = inList(s, dot + 1); break; } if (!fits) continue; }
        char t[64] = ""; if (g.d.detail) { Call c = make(Call::DETAIL, g.owner); c.page = &g.d; c.text = t; c.cap = sizeof t; if (!call(c)) continue; t[63] = 0; } if (music && !t[0]) continue; if (p.count >= shell::MAX_ROWS) break; if (!p.count || net) p.state = shell::READY;
        shell::Row* r = p.add(g.name, "%s", t); r->id = ID | i << 16; r->flags = g.d.fill ? shell::PAGE : 0; if (g.d.icon) r->image = hImage(&all[g.owner], 0xFFFF0000ull + i, g.d.icon, g.d.iconBytes);
        if (file || net) { shell::Row k = *r; memmove(p.rows + first + 1, p.rows + first, (p.count - 1 - first) * sizeof k); p.rows[first++] = k; if (net) strcpy_s(p.a, "Open"); }   // on a file: before copying, moving and deleting; on the network page: before the servers that were found
    }
}
static shell::Result act(const shell::Page& p, int row, WORD button)
{
    const DWORD id = mineId(p.kind) ? p.kind : row >= 0 ? p.rows[row].id : 0; if (!mineId(id)) return inner[home(p)]->act ? inner[home(p)]->act(p, row, button) : shell::STAY; Page_* g = pageOf(id); if (!g) return shell::REFRESH; if (!g->d.act) return shell::STAY;
    const bool own = mineId(p.kind); if (!own && button != XINPUT_GAMEPAD_A) return shell::STAY; in(p); Call c = make(Call::ACT, g->owner); c.page = &g->d; c.view = &view; c.row = own && row >= 0 ? &lent[row] : NULL; c.button = button; const bool ok = call(c);
    return !ok ? shell::REFRESH : c.result >= shell::STAY && c.result <= (row >= 0 ? shell::OPEN : shell::AWAY) ? (shell::Result)c.result : shell::STAY;
}
static void open(const shell::Page& p, int row, char* arg)
{
    const DWORD id = p.rows[row].id; if (!mineId(id)) { if (inner[home(p)]->open) inner[home(p)]->open(p, row, arg); return; } if (!mineId(p.kind)) { if (p.tab == 1 && p.kind == MANAGE_ITEM) strcpy_s(arg, PATH, p.arg); return; }
    Page_* g = pageOf(id); if (!g || !g->d.open) return; in(p); Call c = make(Call::OPEN, g->owner); c.page = &g->d; c.view = &view; c.row = &lent[row]; c.text = arg; call(c); arg[PATH - 1] = 0;
}
static DWORD stamp()                                                                     // about once a second
{
    if (begun) { if (unsaved) saveList(); static int n = -1; const int was = n; n = look(); if (was >= 0 && n != was) shell::refresh(1); tell(JUPITER_EVENT_SECOND, 0); if (shell::front != lastTab) { lastTab = shell::front; tell(JUPITER_EVENT_TAB, lastTab); } bool stale = false; for (int i = 0; i < MOST; i++) if (InterlockedExchange(&all[i].broken, 0) && all[i].state == ON_) fault(i); for (int i = 0; i < MOST; i++) if (InterlockedExchange(&all[i].stale, 0)) stale = true; if (stale) for (int t = 0; t < WORLDS; t++) shell::refresh(t); }
    return inner[1]->stamp ? inner[1]->stamp() : 0;
}
static bool swift()                                                                       // refresh() shows on the tab in front at once, elsewhere with the next stamp()
{
    static DWORD last; bool any = false; for (int i = 0; i < MOST; i++) any |= all[i].stale == 1; if (!any) return false; if (GetTickCount() - last < 100) return true;
    last = GetTickCount(); for (int i = 0; i < MOST; i++) InterlockedCompareExchange(&all[i].stale, 2, 1); shell::refresh(shell::front); return false;
}
static bool idle()
{
    if (!begun)
    {
        begun = true; thread = GetCurrentThreadId(); readList(); WORD b = 0; XINPUT_STATE s; for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) if (XInputGetState(i, &s) == ERROR_SUCCESS) b |= s.Gamepad.wButtons; safe = (b & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER)) == (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER); look(); if (safe && count(false)) shell::toast("Started without plugins");
#ifdef TEST_PLUGINS
        plugins_test::run();
#endif
#ifdef TEST_DECODE
        decode_test::run();
#endif
        return true;
    }
    bool more = inner[1]->idle && inner[1]->idle(); for (int i = 0; i < MOST && !shell::waiting; i++) if (all[i].state == ON_ && all[i].idle) { Call c = make(Call::IDLE, i); if (call(c) && c.result) more = true; } return more;
}
static void wrap()                                                                       // main thread, before the shell starts
{
    InitializeCriticalSection(&decDoor); for (int i = 0; i < SOURCES; i++) sources[i].owner = sources[i].plugin = -1; for (int i = 0; i < DECODERS; i++) decs[i].owner = filmers[i].owner = -1; for (int i = 0; i < PAGES; i++) pages[i].owner = -1; for (int i = 0; i < SETTINGS; i++) sets[i].owner = -1; for (int t = 0; t < WORLDS; t++) { inner[t] = shell::tabs[t]; outer[t] = *inner[t]; outer[t].fill = fill; outer[t].act = act; outer[t].open = open; shell::tabs[t] = &outer[t]; } outer[1].stamp = stamp; outer[1].idle = idle;
}

// ---- Homebrew > Plugins
enum { SWITCH_ = 1, SETTING_ = 1000 };
static void fillList(shell::Page& p, DWORD kind)
{
    strcpy_s(p.note, "No plugins are installed. Each has a folder in the folder plugins next to jupiter.xex"); if (safe) strcpy_s(p.tip, "Jupiter was started with LB and RB held, so plugins are off until you switch them on.");
    for (int i = 0; i < MOST; i++) { const Plugin& q = all[i]; if (q.state == NONE) continue; shell::Row* r = q.state == ON_ ? p.add(q.name, "On, %s", q.version) : p.add(q.name, "%s", q.why[0] ? q.why : "Off"); r->flags = shell::PAGE; r->id = kind; r->data = i; }
}
static void fillOne(shell::Page& p)
{
    const int i = (int)p.data; if (i < 0 || i >= MOST || all[i].state == NONE) { p.state = shell::FAILED; strcpy_s(p.note, "This plugin is no longer there"); return; } const Plugin& q = all[i]; char t[48]; strcpy_s(p.title, q.name); strcpy_s(p.a, "Change"); strcpy_s(p.tip, q.about);
    shell::Row* r = p.add("Use this plugin", "%s", q.state == ON_ ? "On" : q.why[0] ? q.why : "Off"); r->id = SWITCH_; r->flags = shell::TOGGLE | (q.state == ON_ ? shell::ON : 0); bool any = false;
    for (int k = 0; k < SETTINGS; k++) if (sets[k].owner == i)
    {
        const Setting& s = sets[k]; if (!any) { any = true; p.add("Settings")->flags = shell::HEADER; strcpy_s(p.x, "Back a step"); }
        r = s.d.kind == JUPITER_TEXT ? p.add(s.name, "%s", s.text) : s.d.kind == JUPITER_TOGGLE ? p.add(s.name, s.value ? "On" : "Off") : s.d.kind == JUPITER_CHOICE ? p.add(s.name, "%s", s.d.choices[s.value]) : p.add(s.name, "%d", s.value); r->id = SETTING_ + k; if (s.d.kind == JUPITER_TOGGLE) r->flags = shell::TOGGLE | (s.value ? shell::ON : 0);
    }
    p.add("About")->flags = shell::HEADER; if (q.version[0]) { p.add("Version", "%s", q.version); p.add("Built", "%s", q.built); p.add("Author", "%s", q.author); p.add("Licence", "%s", q.licence); } sizeText(t, sizeof t, q.size); p.add("File", "%s.xex, %s", q.file, t);
}
static shell::Result actOne(const shell::Page& p, int row, WORD button)
{
    const int i = (int)p.data; if (row < 0 || i < 0 || i >= MOST || all[i].state == NONE) return shell::REFRESH; Plugin& q = all[i]; const DWORD id = p.rows[row].id; const bool a = button == XINPUT_GAMEPAD_A, x = button == XINPUT_GAMEPAD_X; if (!a && !x) return shell::STAY;
    if (id == SWITCH_ && a) { if (q.state == ON_) { if (!stop(i, OFF)) { shell::toast("A film is still being closed. Try again in a moment"); return shell::STAY; } mark(q, "off"); } else if (!start(i)) { if (q.state == REFUSED || q.module) shell::toast("%s", q.why); } return shell::REFRESH; }
    const int k = (int)id - SETTING_; if (id < SETTING_ || k >= SETTINGS || sets[k].owner != i) return shell::STAY; Setting& s = sets[k]; const int n = s.d.high - s.d.low + 1;
    if (s.d.kind == JUPITER_TEXT) { char t[64]; if (!a || !shell::keyboard(anyPad(), s.name, s.text, t, sizeof t)) return shell::STAY; strcpy_s(s.text, t); } else s.value = s.d.low + (s.value - s.d.low + (a ? 1 : n - 1)) % n; char key[32]; strcpy_s(key, s.key); changed(i, key); if (settled) settled(key); return shell::REFRESH;
}
}
#ifdef TEST_PLUGINS
#include "plugins_test.h"
#endif
#ifdef TEST_DECODE
#include "decode_test.h"
#endif
