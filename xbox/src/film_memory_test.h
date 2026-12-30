// Test builds only (TEST_FILM_MEMORY, with TEST_FAKE): gives the scene's memory away and takes it back again and again, as films would, and leaves for jupiter.xex. No sound, no debug text; the report is testdata\jupmem\report.txt.
#pragma once
namespace film_test
{
enum Kind { WHOLE, AT_ONCE, AGAIN, UNSEEN, IN_FADE, MISSING, SHORT_, STAYS_SHORT, SHOTS };   // a normal film; closed in the frame it opened, and to another tab; the next film while the textures come, twice; while the pictures are still unseen; in the middle of the fade; files missing; no memory for a while; hardly any to the end; three pictures
static const char* const kName[] = { "whole", "closed at once, jump", "next film while loading", "next film while unseen", "next film in the fade", "file missing", "memory short", "memory stays short", "with pictures" };
static const BYTE kPlan[] = { WHOLE, MISSING, SHORT_, AGAIN, UNSEEN, IN_FADE, AT_ONCE, STAYS_SHORT, SHOTS };
enum { TURN = 4, CYCLES = sizeof kPlan, FIRST = 120, CALM = 420, BLOCKS = 128, LATE = 45000, END = 53000 }; static char text[16384]; static int used; static CRITICAL_SECTION pen; static DWORD born; static volatile LONG over; static bool waits;   // LATE: no more rounds but the last; waits: a film was "opened", the scene fades out
static UINT freeMb() { MEMORYSTATUS m; m.dwLength = sizeof m; GlobalMemoryStatus(&m); return (UINT)(m.dwAvailPhys >> 20); }
static void save() { HANDLE h = CreateFileA("game:\\testdata\\jupmem\\report.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD n; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, text, used, &n, NULL); CloseHandle(h); } }
static void note(const char* format, ...) { EnterCriticalSection(&pen); va_list a; va_start(a, format); const int n = _vsnprintf_s(text + used, sizeof text - used, _TRUNCATE, format, a); va_end(a); if (n > 0) used += n; LeaveCriticalSection(&pen); }
static void quit(const char* why) { if (InterlockedExchange(&over, 1)) for (;;) Sleep(1000); note("%s after %u ms\r\n", why, GetTickCount() - born); save(); XLaunchNewImage("game:\\jupiter.xex", 0); }
static DWORD WINAPI watch(void*) { while (GetTickCount() - born < 57000) Sleep(200); quit("TIME LIMIT"); return 0; }
static void start() { InitializeCriticalSection(&pen); born = GetTickCount(); CreateDirectoryA("game:\\testdata", NULL); CreateDirectoryA("game:\\testdata\\jupmem", NULL); HANDLE h = CreateThread(NULL, 64 * 1024, watch, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 4); SetThreadPriority(h, THREAD_PRIORITY_HIGHEST); ResumeThread(h); CloseHandle(h); }
static void died(const char* what) { note("DIED: %s\r\n", what); quit("ended"); }

static DWORD sum[sizeof film_memory::piece / sizeof *film_memory::piece];
static DWORD look(const film_memory::Piece& p) { DWORD h = 2166136261u; const volatile DWORD* d = (const volatile DWORD*)p.mem; for (UINT i = 0; i < p.base / 4; i += 251) h = (h ^ d[i]) * 16777619u; return h; }   // the largest level only: around small ones there is memory nobody writes
static bool sure(const film_memory::Piece& p) { return p.w >= 256 && p.h >= 128 && p.kind < film_memory::CUBE; }
static int wrong() { int n = 0; for (int i = 0; i < film_memory::pieces; i++) if (sure(film_memory::piece[i]) && (!film_memory::piece[i].mem || look(film_memory::piece[i]) != sum[i])) n++; return n; }
static int miss(int n, int i) { return n < TURN ? (i ? 5 : 0) : i ? 11 : 9; }                 // hull and a planet, then sky and fx: the files in the order of loading
static void* block[BLOCKS * 4]; static int blocks;
static void grab(UINT size, int most) { while (blocks < most && (block[blocks] = XPhysicalAlloc(size, MAXULONG_PTR, 0, PAGE_READWRITE)) != NULL) blocks++; }
static void drop(int keep = 0) { while (blocks > keep) XPhysicalFree(block[--blocks]); }
static void shot(int k)                                                                  // the picture shown last, for tools/shot.mjs. 3: before anything was given away; 0, 1, 2: just before the fade, in the middle of it, after it
{
    D3DTexture* pic = front[(jupiterFrames[0] + 2) % 3]; dev->BlockUntilIdle(); D3DLOCKED_RECT r; pic->LockRect(0, &r, NULL, D3DLOCK_READONLY); BYTE* b = (BYTE*)XPhysicalAlloc(outW * outH * 4, MAXULONG_PTR, 0, PAGE_READWRITE); if (!b) { pic->UnlockRect(0); return; }
    XGUntileTextureLevel(outW, outH, 0, XGGetGpuFormat(D3DFMT_LE_X2R10G10B10), 0, b, outW * 4, NULL, r.pBits, NULL); pic->UnlockRect(0); char s[64]; sprintf_s(s, "game:\\testdata\\jupmem\\shot%d.bin", k);
    HANDLE h = CreateFileA(s, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD n; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, b, outW * outH * 4, &n, NULL); CloseHandle(h); } XPhysicalFree(b);
}
// Refreshes that showed an old picture, by what was on screen. A swap is counted up to two frames after its picture was made, so each is put down to the frame two before; the test's own work (sums, filling memory, writing files) is kept apart for five frames
enum { START, BEFORE, FILM, BLACK, UNSEEN_, FADE, SCENE_, AFTER, OUT_, OWN, SORTS }; static const char* const kSort[] = { "start", "scene, before the first film", "film", "interface on black, loading", "scene drawn, not shown", "fade in", "scene, between films", "scene, after the last film", "fade out", "the test's own work" };
struct Miss { UINT frame; int round, sort, n; float gpu, ship, flight; }; static Miss miss_[96]; static int misses, own, round_, fadeLost; static UINT lost_[SORTS], frames_[SORTS], bang[SORTS], bangLost[SORTS];   // bang: frames in which a ship breaks up
static void count(Director& d, UINT frame, int now)
{
    static int was[2] = { START, START }; static LONG seen_; static float gpu[3]; const LONG m = missed; const int k = own > 0 ? OWN : was[1], n = m - seen_; const bool b = ships::breakup().ship >= 0; seen_ = m; gpu[2] = gpu[1]; gpu[1] = gpu[0]; gpu[0] = gpuTicks * (1000.0f / 49875000.0f);
    lost_[k] += n; frames_[k]++; if (b) { bang[k]++; bangLost[k] += n; } if (k == FADE) fadeLost += n; if (n > 0 && k != START && k != OWN && misses < sizeof miss_ / sizeof *miss_) { const Miss x = { frame, round_, k, n, max(gpu[0], max(gpu[1], gpu[2])), b ? ships::breakup().t : -1.0f, d.fl.on ? d.fl.t : -1.0f }; miss_[misses++] = x; }
    if (own > 0) own--; was[1] = was[0]; was[0] = now;
}
static DWORD state() { using namespace film_memory; DWORD h = there; for (int i = 0; i < pieces; i++) h = (h ^ (DWORD)piece[i].mem) * 16777619u; for (int i = 0; i < sources; i++) h = (h ^ (DWORD)source[i].state) * 16777619u; for (int i = 0; i < targets; i++) h = (h ^ (DWORD)*target_[i].at) * 16777619u; return h; }   // what is loaded, and where
static bool plan(Director& d, UINT frame);
static bool step(Director& d, UINT frame)
{
    using namespace film_memory; const bool film = plan(d, frame); count(d, frame, frame < 60 ? START : film ? FILM : !back ? BLACK : waits ? OUT_ : !settled ? UNSEEN_ : level < 1 ? FADE : round_ == 0 ? BEFORE : round_ > CYCLES ? AFTER : SCENE_); return film;
}
static void finish()
{
    note("%u refreshes missed in all\r\n", (UINT)missed); for (int i = 0; i < SORTS; i++) note("%5u in %5u frames: %s (a ship breaking up: %u in %u)\r\n", lost_[i], frames_[i], kSort[i], bangLost[i], bang[i]);
    note("each miss: frame, round, n, longest GPU time of three frames, ship breaking up since, flight\r\n"); for (int i = 0; i < misses; i++) { const Miss& x = miss_[i]; note("%6u %2d %2d %6.2f ms %6.2f %6.3f %s\r\n", x.frame, x.round, x.n, x.gpu, x.ship, x.flight, kSort[x.sort]); } quit("DONE");
}
static bool plan(Director& d, UINT frame)                                                // true: a film "plays" in this frame. Called before anything of the frame is drawn
{
    using namespace film_memory; enum { REST, LEAVING, PLAYING, COMING }; static int phase, hold, again, pic; static DWORD t, tHere, tFade, tEnd, print; static UINT before, during, most; static char was[2][48]; static int tab, changed; int& n = round_;   // rounds count from 1
    if (n == 0) { if (frame < FIRST) return false; if (frame == FIRST) { for (int i = 0; i < pieces; i++) if (sure(piece[i])) sum[i] = look(piece[i]); note("%d files, %d textures, %d targets, picture %d x %d, %u MB free, start took %u ms\r\n", sources, pieces, targets, outW, outH, freeMb(), GetTickCount() - born); own = 5; tab = d.tab; hold = CALM; } if (--hold > 0) return false; shot(3); own = 5; n = 1; hold = 10; }
    if (n > CYCLES) { if (GetTickCount() - born > END) finish(); return false; }
    const Kind k = (Kind)kPlan[n - 1];
    if (phase == REST) { if (--hold > 0) return false; t = GetTickCount(); before = freeMb(); again = k == AGAIN ? 2 : k == UNSEEN || k == IN_FADE ? 1 : 0; note("%2d %-24s", n, kName[k]); phase = LEAVING; }
    if (phase == LEAVING)
    {
        waits = !dark(); if (waits) return false; const DWORD out = GetTickCount() - t, t0 = GetTickCount(); release(); const DWORD ms = GetTickCount() - t0; during = freeMb(); note(" out %3u ms, let go %2u ms,", out, ms); patience = 5000;
        if (k == WHOLE) { most = 0; grab(4 << 20, BLOCKS); most = blocks * 4; for (int i = 0; i < blocks; i++) memset(block[i], 0xA5, 4 << 20); drop(); own = 5; note(" %u MB in blocks of 4 MB,", most); }
        if (k == MISSING) for (int i = 0; i < 2; i++) { Source& s = source[miss(n, i)]; strcpy_s(was[i], s.path); strcpy_s(s.path, "game:\\media\\none.bin"); }
        if (k == SHORT_ || k == STAYS_SHORT) { grab(1 << 20, BLOCKS * 4); drop(max(0, blocks - (k == SHORT_ ? 5 : 70))); own = 5; if (k == STAYS_SHORT) patience = 1500; }
        phase = PLAYING; hold = k == AT_ONCE ? 0 : 6; if (hold) return true;
    }
    if (phase == PLAYING) { if (hold-- > 0) return true; restore(); t = GetTickCount(); tHere = tFade = 0; fadeLost = changed = pic = 0; phase = COMING; hold = k == SHORT_ ? 40 : 3 + 9 * n; if (k == AT_ONCE) d.go(d.tab + 1); return false; }
    const DWORD ms = GetTickCount() - t; if (back && !tHere) tHere = ms; if (k == SHORT_ && hold > 0 && --hold == 0) drop();
    if (again && (k == AGAIN ? --hold <= 0 : k == UNSEEN ? back && hidden >= 4 : level > .4f)) { again--; note(" next at %u ms (%s),", ms, !back ? "loading" : !settled ? "unseen" : "fade"); t = GetTickCount(); phase = LEAVING; return plan(d, frame); }
    if (k == SHOTS && settled && pic == (level <= 0 ? 0 : level >= 1 ? 2 : level > .45f ? 1 : 9)) { shot(pic++); own = 5; }
    if (settled && level > 0) { const DWORD s = state(); if (!tFade) { tFade = ms; print = s; } else if (s != print) { changed++; print = s; } }
    if (level < 1) return false;                                                         // the fade is over: everything must be there, and nothing may have come since it began
    static int rest; if (!rest) { rest = 40; tEnd = ms; } if (--rest) return false;
    const UINT after = freeMb(); drop(); int lost = 0; for (int i = 0; i < sources; i++) if (source[i].state != HERE) lost++; if (k == MISSING) for (int i = 1; i >= 0; i--) strcpy_s(source[miss(n, i)].path, was[i]);
    const int bad = wrong(); note("\r\n   free %u, %u, %u MB; read %u, all here %u, fade from %u to %u ms (%u); %d missed in it, %d changes since, %d files lost, %d textures wrong\r\n", before, during, after, readIn, tHere, tFade, tEnd, tEnd - tFade, fadeLost, changed, lost, bad); save(); own = 5; n++; phase = REST; hold = 15;
    if (n < CYCLES && GetTickCount() - born > LATE) { note("late: rounds %d to %d left out\r\n", n, CYCLES - 1); n = CYCLES; } if (n > CYCLES) { d.tab = tab; d.fl.on = false; } return false;
}
}
