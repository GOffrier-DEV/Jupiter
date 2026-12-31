// The dashboard's logic, between the interface (hud.h draws and reads the pad) and the five tabs (tab_*.h know where the data comes from).
// Everything a tab does runs on ONE worker thread and may block: disk, LIVE, waiting for the user. The render loop never waits for it.
#pragma once
#include <d3dx9.h>
namespace shell
{
enum State { LOADING, READY, FAILED };
enum { PAGE = 1, HOLD = 2, DIM = 4, TOGGLE = 8, ON = 16, HEADER = 32 };                 // row flags: opens a page; needs A held; cannot be chosen; a switch; the switch is on; a caption between rows
enum Result { STAY, REFRESH, BACK, AWAY, OPEN };                                        // after an action: nothing, fill this page again, close it, the console is about to leave us, open the row as a page although it is no PAGE row
enum { MAX_ROWS = 512, MAX_DEPTH = 8, MAX_IMAGES = 1024, PLAYER = 0x7001, QUEUE = 0x7002 };                 // PLAYER: the page kind that any tab can open, tab_media.h fills it and hud.h draws it as a whole; QUEUE: likewise, for changing the list that plays, only the Blades look has it
struct Row { char name[128], detail[64]; WORD flags; short image; DWORD id; ULONGLONG data; };   // text as in text.h; image from shell::image or -1
struct Page
{
    int tab, depth; DWORD kind; ULONGLONG data; char arg[260];                          // which page: kind 0 is the tab itself, the rest is up to the tab; a child gets kind = row.id, data = row.data, arg = what the parent put in childArg
    char title[128], note[160], tip[160], a[24], x[24], y[24];                                     // note = shown when empty or failed; tip = a quiet line below the list; a, x, y = what the buttons do, empty = nothing
    State state; int count; Row* rows; char childArg[260];
    bool pictures, player; short start; char opened[128];                                                     // start: the row to begin on when the page opens. The others are set by shell.h: some row has a picture; name of the row that opened this page
    Row* add(const char* name, const char* format = "", ...)
    {
        if (count >= MAX_ROWS) return &rows[MAX_ROWS - 1]; Row& r = rows[count++]; ZeroMemory(&r, sizeof r); r.image = -1; letters::copy(r.name, sizeof r.name, name);
        va_list v; va_start(v, format); _vsnprintf_s(r.detail, sizeof r.detail, _TRUNCATE, format, v); va_end(v); letters::whole(r.detail, sizeof r.detail); return &r;
    }
};
struct Tab                                                                              // implemented by tab_*.h
{
    void (*load)();                                                                     // once, on the worker, before anything else
    void (*fill)(Page& p);                                                              // write title, buttons and rows for p.kind. state is READY unless you set FAILED + note
    Result (*act)(const Page& p, int row, WORD button);                                 // A, X or Y on a row (row = -1 on an empty page). For PAGE rows A never gets here: the page opens. May set childArg through open()
    void (*open)(const Page& p, int row, char* arg);                                    // optional: before a PAGE row opens, write the child's arg (260 bytes), for example a path
    DWORD (*stamp)();                                                                   // optional: called about once a second; when the value changes, visible pages are filled again
    bool (*idle)();                                                                     // optional: longer work in slices of 100 ms at most, called again and again while nothing else waits; false = nothing left for now
};
static const Tab* tabs[WORLDS];

// ---- for tabs, worker thread only
struct Dialog { volatile LONG open, answer, serial; char text[256], yes[24], no[24]; bool hold, careful; }; static Dialog dialog;   // hud draws it and sets answer: 1 yes, 2 no. careful = the safe answer is chosen at first
struct Work { volatile LONG on, cancel; char text[96]; float part; }; static Work work;  // progress line; part < 0 = unknown length
struct Toast { volatile LONG serial; char text[128]; }; static Toast toastLine;
static void (*onEnd)();                                                                  // the console is about to go off or start again
static void (*onStart)(const char* name);                                               // another program is about to start; NULL: it did not after all
static void (*onLeave)(); static void leave() { if (onLeave) onLeave(); }                // called by whatever is about to start another program or switch off: servers and players shut down here
static void (*often)();                                                                 // optional, five times a second while the worker has nothing to do
static volatile LONG leaving;                                                           // set while the console is taking over: the interface steps back

// A question that would destroy something starts on the safe answer: every one that needs A held, and those whose "yes" begins like this
static bool destructive(const char* yes) { static const char* const k[] = { "Delete", "Remove", "Erase", "Format", "Reset", "Clear", "Overwrite", "Replace", "Restore", "Turn off", "Restart", "Uninstall", "Sign out" }; for (int i = 0; i < sizeof k / sizeof *k; i++) if (!_strnicmp(yes, k[i], strlen(k[i]))) return true; return false; }
static bool ask(const char* text, const char* yes = "Yes", const char* no = "Cancel", bool hold = false, DWORD limit = 0)   // limit: after this many milliseconds the answer is no
{
    letters::copy(dialog.text, sizeof dialog.text, text); strncpy_s(dialog.yes, yes, _TRUNCATE); strncpy_s(dialog.no, no, _TRUNCATE); dialog.hold = hold; dialog.careful = hold || destructive(yes); dialog.answer = 0; dialog.serial++; __lwsync(); dialog.open = 1;
#ifdef TEST_DUMP
    sys::logf("ASK %s [%s/%s] -> no (test)\n", text, yes, no); dialog.answer = 2;
#endif
    for (const DWORD t = GetTickCount(); !dialog.answer; Sleep(10)) if (limit && GetTickCount() - t > limit) dialog.answer = 2; dialog.open = 0; return dialog.answer == 1;
}
static bool progress(const char* text, float part) { if (!work.on) work.cancel = 0; letters::copy(work.text, sizeof work.text, text); work.part = part; __lwsync(); work.on = 1; return !work.cancel; }   // false: the user pressed B, stop and clean up
static void progressEnd() { work.on = 0; }
static void toast(const char* format, ...) { va_list a; va_start(a, format); _vsnprintf_s(toastLine.text, sizeof toastLine.text, _TRUNCATE, format, a); va_end(a); letters::whole(toastLine.text, sizeof toastLine.text); __lwsync(); InterlockedIncrement(&toastLine.serial); sys::logf("TOAST %s\n", toastLine.text); }
static bool wait(XOVERLAPPED& o, DWORD limit = 30000) { for (DWORD t = GetTickCount(); !XHasOverlappedIoCompleted(&o); Sleep(5)) if (GetTickCount() - t > limit) { XCancelOverlapped(&o); return false; } return XGetOverlappedResult(&o, NULL, TRUE) == ERROR_SUCCESS; }
static bool keyboard(DWORD user, const char* title, const char* start, char* out, int cap)   // the system's own keyboard
{
    static WCHAR t[64], d[256], r[256]; sys::widen(t, 64, title); sys::widen(d, 256, start); ZeroMemory(r, sizeof r); XOVERLAPPED o; ZeroMemory(&o, sizeof o);
    if (XShowKeyboardUI(user, VKBD_DEFAULT, d, t, L"", r, min(cap, 256), &o) != ERROR_IO_PENDING || !wait(o, INFINITE)) return false; sys::narrow(out, cap, r); return true;
}

// Small square pictures (PNG, JPEG, BMP in memory). Turned into 64 x 64 pixels here, on the worker, so a large file never holds up the picture on screen; hud copies the few it shows into its texture.
// Same key = same picture, so asking twice is free. The number handed out also names the turn of its place: once a place holds something else, old numbers show the stand-in, never a wrong picture.
enum { PIC = 64 };
struct Image { ULONGLONG key; DWORD* pixels; volatile LONG state; DWORD used; int turn; }; static Image images[MAX_IMAGES];   // state 0 free, 1 being written, 2 ready
static D3DTexture* easel; static DWORD clock;
static short findImage(ULONGLONG key) { for (int i = 0; i < MAX_IMAGES; i++) if (images[i].state == 2 && images[i].key == key) { images[i].used = ++clock; return (short)(i | images[i].turn << 10); } return -1; }
static short image(ULONGLONG key, const void* bytes, DWORD size)
{
    const short k = findImage(key); if (k >= 0) return k; if (!bytes || !size) return -1;
    D3DXIMAGE_INFO info; if (FAILED(D3DXGetImageInfoFromFileInMemory(bytes, size, &info)) || !info.Width || !info.Height) return -1;
    const UINT side = min(info.Width, info.Height); RECT from = { (info.Width - side) / 2, (info.Height - side) / 2, 0, 0 }; from.right = from.left + side; from.bottom = from.top + side;   // the middle square
    IDirect3DSurface9* s = NULL; if (FAILED(easel->GetSurfaceLevel(0, &s))) return -1;
    const HRESULT hr = D3DXLoadSurfaceFromFileInMemory(s, NULL, NULL, bytes, size, &from, side == PIC ? D3DX_FILTER_NONE : D3DX_FILTER_TRIANGLE, 0, NULL); s->Release(); if (FAILED(hr)) return -1;
    int best = 0; for (int i = 0; i < MAX_IMAGES; i++) { if (!images[i].state) { best = i; break; } if (images[i].used < images[best].used) best = i; }
    Image& m = images[best]; m.state = 1; __lwsync(); if (!m.pixels) m.pixels = new DWORD[PIC * PIC];
    D3DLOCKED_RECT r; easel->LockRect(0, &r, NULL, D3DLOCK_READONLY); for (int y = 0; y < PIC; y++) memcpy(m.pixels + y * PIC, (BYTE*)r.pBits + y * r.Pitch, PIC * 4); easel->UnlockRect(0);
    m.key = key; m.used = ++clock; m.turn = (m.turn + 1) & 31; __lwsync(); m.state = 2; return (short)(best | m.turn << 10);
}

// ---- pages. The interface owns what is visible; the worker fills a spare and hands it over. The worker only ever reads its own copies, so opening and closing pages is safe at any moment.
static Page *stack[WORLDS][MAX_DEPTH]; static int depth[WORLDS], chosen[WORLDS][MAX_DEPTH], moved;   // moved = rows the selection shifted because the list around it changed
struct Job { int op, tab, depth, row; WORD button; DWORD serial, id; ULONGLONG data; char name[128]; };   // op 0 fill, 1 act, 2 first fill of a page just opened. id, data, name = the row it is about
static Job queue[64]; static volatile LONG waiting; static HANDLE bell; static CRITICAL_SECTION door;
static Page *spare, *mine, *above; static Page* finished; static Job done; static volatile LONG hasDone; static volatile DWORD serials[WORLDS][MAX_DEPTH]; static volatile LONG stale[WORLDS][MAX_DEPTH];   // stale = something below changed, fill again when seen
static volatile LONG busy, acting, front;                                               // worker is at work; a button is being carried out; the tab on screen, whose jobs go first

static Page* newPage() { Page* p = new Page; ZeroMemory(p, sizeof *p); p->rows = new Row[MAX_ROWS]; return p; }
static Page* page(int tab) { return stack[tab][depth[tab]]; }
static void copyPage(Page& to, const Page& from) { Row* r = to.rows; to = from; to.rows = r; memcpy(r, from.rows, from.count * sizeof(Row)); }
static bool post(int op, int tab, int d, int row, WORD button, const Row* about = NULL)
{
    Job j; ZeroMemory(&j, sizeof j); j.op = op; j.tab = tab; j.depth = d; j.row = row; j.button = button; j.serial = serials[tab][d]; if (about) { j.id = about->id; j.data = about->data; strcpy_s(j.name, about->name); }
    EnterCriticalSection(&door); bool known = false; if (op != 1) for (int i = 0; i < waiting; i++) if (queue[i].op != 1 && queue[i].tab == tab && queue[i].depth == d && queue[i].serial == j.serial) known = true;
    const bool ok = known || waiting < 64; if (ok && !known) queue[waiting++] = j; LeaveCriticalSection(&door); SetEvent(bell); return ok;
}
static bool take(Job& j)                                                                 // buttons first, then the visible page, then the visible tab, then in order
{
    EnterCriticalSection(&door); int best = -1, rank = -1;
    for (int i = 0; i < waiting; i++) { const Job& q = queue[i]; const int k = q.op == 1 ? 3 : q.tab != front ? 0 : q.depth == depth[q.tab] ? 2 : 1; if (k > rank) { rank = k; best = i; } }
    if (best >= 0) { j = queue[best]; waiting--; memmove(queue + best, queue + best + 1, (waiting - best) * sizeof(Job)); } LeaveCriticalSection(&door); return best >= 0;
}
static void ring() { SetEvent(bell); }                                                   // any thread: something is ready that "swift" should look at now
static bool (*swift)();                                                                   // called each time the worker wakes; true = again in a moment
static void refresh(int tab) { for (int d = 0; d <= depth[tab]; d++) post(0, tab, d, 0, 0); }
static bool same(const Row& r, DWORD id, ULONGLONG data) { return !(r.flags & HEADER) && r.id == id && r.data == data; }
// Where a row went: same id and data, best with the same name, nearest to where it was. -1 = gone
static int findRow(const Page& p, DWORD id, ULONGLONG data, const char* name, int near_, bool strict)
{
    int best = -1, score = 0; for (int i = 0; i < p.count; i++) if (same(p.rows[i], id, data)) { const bool n = !strcmp(p.rows[i].name, name); if (strict && !n) continue; const int s = (n ? 10000 : 5000) - abs(i - near_); if (s > score) { score = s; best = i; } } return best;
}

static const Tab* owner(const Page& p) { return tabs[p.player || p.kind == QUEUE ? 2 : p.tab]; }             // the player belongs to the Media tab wherever it is open
static void fillPage(Page& to, const Page& like)
{
    Row* r = to.rows; const Page k = like; ZeroMemory(&to, sizeof to); to.rows = r; to.tab = k.tab; to.depth = k.depth; to.kind = k.kind; to.data = k.data; memcpy(to.arg, k.arg, sizeof to.arg); strcpy_s(to.title, k.title); strcpy_s(to.opened, k.opened); to.player = k.player;
    to.state = READY; const Tab* o = owner(k); if (o && o->fill) o->fill(to); else { to.state = FAILED; strcpy_s(to.note, "Not available"); }
    for (int i = 0; i < to.count; i++) if (to.rows[i].image >= 0) to.pictures = true;
}
static void handOver(const Job& j, int op, Page* p) { done = j; done.op = op; finished = p; __lwsync(); hasDone = 1; while (hasDone) Sleep(1); __lwsync(); }
static void work_(const Job& j)
{
    EnterCriticalSection(&door); const bool ok = j.serial == serials[j.tab][j.depth]; if (ok) { copyPage(*mine, *stack[j.tab][j.depth]); if (j.op == 2) copyPage(*above, *stack[j.tab][j.depth - 1]); } LeaveCriticalSection(&door); if (!ok) return;
    if (j.op == 2 && tabs[j.tab]->open)                                                  // the row may have moved since the button was pressed
    {
        const int i = findRow(*above, j.id, j.data, j.name, j.row, true); if (i >= 0) tabs[j.tab]->open(*above, i, mine->arg);
        else { copyPage(*spare, *mine); spare->state = FAILED; strcpy_s(spare->note, "This is no longer here"); handOver(j, 0, spare); return; }
    }
    Result r = REFRESH;
    if (j.op == 1)
    {
        const int i = j.row < 0 ? -1 : findRow(*mine, j.id, j.data, j.name, j.row, true); if (j.row >= 0 && i < 0) return;   // never carry out a button on another row than the one the user saw
        const Tab* o = owner(*mine); r = o->act ? o->act(*mine, i, j.button) : STAY; if (r == REFRESH || r == BACK) for (int d = 0; d < j.depth; d++) stale[j.tab][d] = 1;
    }
    if (r == AWAY) leaving = 1; if (r == BACK) handOver(j, 2, NULL); if (r == OPEN) handOver(j, 3, NULL); if (r == REFRESH) { fillPage(*spare, *mine); handOver(j, 0, spare); }
}
static void run()
{
    for (int t = 0; t < WORLDS; t++) if (tabs[t] && tabs[t]->load) tabs[t]->load();
#ifdef TEST_DUMP                                                                         // prints a tab's page and the pages below it, then the program idles
    { Page* a = newPage(); Page* b = newPage(); Page k; ZeroMemory(&k, sizeof k); k.tab = TEST_DUMP; DWORD t = GetTickCount(); fillPage(*a, k); sys::logf("DUMP %s: %d rows, state %d, %s (%u ms)\n", a->title, a->count, a->state, a->note, GetTickCount() - t);
      for (int i = 0; i < a->count; i++) { const Row& r = a->rows[i]; sys::logf("  %s | %s | flags %x image %d\n", r.name, r.detail, r.flags, r.image); if (!(r.flags & PAGE)) continue;
        ZeroMemory(&k, sizeof k); k.tab = TEST_DUMP; k.depth = 1; k.kind = r.id; k.data = r.data; strcpy_s(k.title, r.name); if (tabs[TEST_DUMP]->open) tabs[TEST_DUMP]->open(*a, i, k.arg); t = GetTickCount(); fillPage(*b, k);
        sys::logf("    PAGE %s: %d rows, state %d, %s (%u ms) A=%s X=%s Y=%s\n", b->title, b->count, b->state, b->note, GetTickCount() - t, b->a, b->x, b->y); for (int j = 0; j < min(b->count, 24); j++) sys::logf("      %s | %s | flags %x image %d\n", b->rows[j].name, b->rows[j].detail, b->rows[j].flags, b->rows[j].image); }
      sys::logf("DUMP done\n"); }
#endif
    for (;;)
    {
        { static LONG away; if (away != sys::resting) { away = sys::resting; XSetThreadProcessor(GetCurrentThread(), away ? 3 : 2); } }   // during a film away from the hardware thread that decodes its picture
        static bool more, soon; WaitForSingleObject(bell, more ? 2 : soon ? 20 : often && !sys::resting ? 200 : 1000); const DWORD now = GetTickCount(); { static DWORD t; if (often && now - t >= 190) { t = now; often(); } } static DWORD last, seen[WORLDS];
        if (now - last > 1000) { last = now; for (int t = 0; t < WORLDS; t++) if (tabs[t] && tabs[t]->stamp && (!sys::resting || t == 2)) { const DWORD v = tabs[t]->stamp(); if (v != seen[t]) { seen[t] = v; refresh(t); if (t == 2) for (int k = 0; k < WORLDS; k++) if (k != 2 && page(k)->player) post(0, k, depth[k], 0, 0); } } }
        for (Job j; take(j);) { busy = 1; work_(j); if (work.on) progressEnd(); if (j.op == 1) acting = 0; busy = 0; }
        more = false; for (int t = 0; t < WORLDS && !leaving && !waiting && !sys::resting; t++) if (tabs[t] && tabs[t]->idle) more = tabs[t]->idle() || more;
        soon = swift && !sys::resting && !leaving && swift();
    }
}
static DWORD WINAPI worker(void*) { run(); return 0; }

// ---- for the interface, render thread only
static int settle(const Page& p, int i) { i = max(0, min(i, p.count - 1)); for (int k = i; k < p.count; k++) if (!(p.rows[k].flags & HEADER)) return k; for (int k = i; k > 0; k--) if (!(p.rows[k].flags & HEADER)) return k; return i; }   // never on a caption
static void openRow(int tab, int i);
static void pump()                                                                       // once a frame: takes over what the worker finished
{
    const int f = front; if (stale[f][depth[f]] && post(0, f, depth[f], 0, 0)) stale[f][depth[f]] = 0;
    if (!hasDone) return; __lwsync(); const int t = done.tab, d = done.depth;
    if (done.serial == serials[t][d] && d <= depth[t])
    {
        if (done.op == 2) { if (d > 0 && depth[t] == d) { serials[t][d]++; depth[t]--; } }
        else if (done.op == 3) { const int i = done.row < 0 ? -1 : findRow(*stack[t][d], done.id, done.data, done.name, done.row, true); if (i >= 0 && depth[t] == d) openRow(t, i); }
        else
        {
            Page* old = stack[t][d]; const int was = chosen[t][d]; int now = old->count ? was : max(was, (int)finished->start); if (old->count && was < old->count) { const Row& r = old->rows[was]; const int i = findRow(*finished, r.id, r.data, r.name, was, false); if (i >= 0) now = i; }
            now = settle(*finished, now); if (t == f && d == depth[t] && old->count) moved += now - was; chosen[t][d] = now; stack[t][d] = finished; spare = old;
        }
    }
    __lwsync(); hasDone = 0;
}
static const Row* current(int tab) { const Page& p = *page(tab); return p.count ? &p.rows[chosen[tab][depth[tab]]] : NULL; }
// What a button does on the chosen row, in words; NULL = nothing. The hints and the buttons both go by this, so they cannot disagree.
static const char* label(int tab, WORD button)
{
    const Page& p = *page(tab); const Row* r = current(tab); if (p.state == LOADING || (r && r->flags & (DIM | HEADER))) return NULL;
    if (button == XINPUT_GAMEPAD_X) return p.x[0] ? p.x : NULL; if (button == XINPUT_GAMEPAD_Y) return p.y[0] ? p.y : NULL; if (button == XINPUT_GAMEPAD_DPAD_LEFT) return p.player && p.count ? "Previous" : NULL; if (button == XINPUT_GAMEPAD_DPAD_RIGHT) return p.player && p.count ? "Next" : NULL; if (button == XINPUT_GAMEPAD_BACK) return p.player && p.count ? "Stop" : NULL;
    return r && r->flags & PAGE ? "Open" : p.a[0] ? p.a : r && r->flags & TOGGLE ? "Change" : r && r->flags & HOLD ? "Confirm" : NULL;
}
static void openRow(int tab, int i)
{
    const int d = depth[tab]; const Row* r = &page(tab)->rows[i];
    if (d + 1 >= MAX_DEPTH) return; Page& c = *stack[tab][d + 1]; const bool again = c.tab == tab && c.kind == r->id && c.data == r->data && !strcmp(c.opened, r->name) && serials[tab][d + 1];   // the same page as last time: the selection is where it was
    if (!again) { chosen[tab][d + 1] = 0; if (d + 2 < MAX_DEPTH) stack[tab][d + 2]->opened[0] = 0; }
    EnterCriticalSection(&door); serials[tab][d + 1]++; stale[tab][d + 1] = 0;
    c.tab = tab; c.depth = d + 1; c.kind = r->id; c.data = r->data; c.arg[0] = 0; strcpy_s(c.title, r->name); strcpy_s(c.opened, r->name); c.count = 0; c.pictures = false; c.player = r->id == PLAYER; c.state = LOADING; c.tip[0] = c.note[0] = c.a[0] = c.x[0] = c.y[0] = 0; depth[tab]++;
    LeaveCriticalSection(&door); post(2, tab, d + 1, i, 0, r);
}
static bool openPlayer(int tab, bool list = false)                                       // from any page of any tab; B leads back to it. list: QUEUE, over the player
{
    const char* name = list ? "Edit Current Playlist" : "Now playing"; const int d = depth[tab] + 1; if (d >= MAX_DEPTH || page(tab)->player != list) return false; Page& c = *stack[tab][d]; if (d + 1 < MAX_DEPTH) stack[tab][d + 1]->opened[0] = 0; chosen[tab][d] = 0; EnterCriticalSection(&door); serials[tab][d]++; stale[tab][d] = 0; c.tab = tab; c.depth = d; c.kind = list ? QUEUE : PLAYER; c.data = 0; c.arg[0] = 0; strcpy_s(c.title, name); strcpy_s(c.opened, name);
    c.count = 0; c.pictures = false; c.player = !list; c.state = LOADING; c.tip[0] = c.note[0] = c.a[0] = c.x[0] = c.y[0] = 0; depth[tab]++; LeaveCriticalSection(&door); post(0, tab, d, 0, 0); return true;
}
static bool press(int tab, WORD button)                                                  // A, X or Y on the chosen row of the visible page. False: nothing happens
{
    if (!label(tab, button)) return false; Page& p = *page(tab); const int d = depth[tab], i = p.count ? chosen[tab][d] : -1; const Row* r = i < 0 ? NULL : &p.rows[i];
    if (button != XINPUT_GAMEPAD_A || !r || !(r->flags & PAGE)) { if (acting) return false; acting = 1; if (post(1, tab, d, i, button, r)) return true; acting = 0; return false; }
    if (d + 1 >= MAX_DEPTH) return false; openRow(tab, i); return true;
}
static bool back(int tab) { if (!depth[tab]) return false; EnterCriticalSection(&door); serials[tab][depth[tab]]++; depth[tab]--; LeaveCriticalSection(&door); return true; }
// The buttons our interface may see: none while the system's own screens (guide, keyboard, sign-in, messages) are open, and afterwards none that is still held from there.
// The stock dashboard asks XamIsUIActive before it looks at the pad; the XN_SYS_UI notification is the same switch, announced.
static volatile LONG systemUi;
static WORD pad(WORD down)
{
    XAM_PROC(748, BOOL, (void), isUiActive); static WORD held; static DWORD until; const DWORD now = GetTickCount(); systemUi = isUiActive && isUiActive();
    if (systemUi) until = now + 200; if ((LONG)(until - now) > 0) held = 0xffff; held &= (LONG)(until - now) > 0 ? 0xffff : down; return down & ~held;
}
static bool asking() { return dialog.open && !dialog.answer; }
#ifdef TEST_FAKE
}
#include "hud_test.h"
namespace shell
{
#endif
static void load()
{
#ifdef TEST_FAKE
    for (int t = 0; t < WORLDS; t++) tabs[t] = &fake::tab;
#endif
    InitializeCriticalSection(&door); bell = CreateEvent(NULL, FALSE, FALSE, NULL); spare = newPage(); mine = newPage(); above = newPage();
    CHECK(dev->CreateTexture(PIC, PIC, 1, D3DUSAGE_CPU_CACHED_MEMORY, D3DFMT_LIN_A8R8G8B8, 0, &easel, NULL));
    for (int t = 0; t < WORLDS; t++) for (int d = 0; d < MAX_DEPTH; d++) { stack[t][d] = newPage(); stack[t][d]->tab = t; stack[t][d]->depth = d; stack[t][d]->state = LOADING; if (!d) post(0, t, 0, 0, 0); }
    HANDLE h = CreateThread(NULL, 256 * 1024, worker, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 2); ResumeThread(h); CloseHandle(h);   // core 1, the scene runs on core 0
}
}
