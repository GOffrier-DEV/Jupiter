// Discord: what the player does shows on their Discord profile. presence.xex (folder presence of the sources) talks to Discord by itself and stays loaded while games run; here it is loaded, told what goes on,
// and asked for the code to link an account. It is loaded only when the setting is on, by Jupiter itself: launch.ini is never touched, and without Jupiter nothing of it runs.
// Test flag: TEST_DISCORD=1 switches it on for this run, writes the module's messages to t_discord.txt, asks for a code after 5 s when no account is linked (the code itself is not printed) and cancels it after 15 s.
#pragma once
#include "../../presence/presence.h"
#include "media_numbers.h"
namespace presence
{
KRNL_PROC(409, LONG, (const char* name, DWORD kind, DWORD version, HANDLE* module), XexLoadImage);
KRNL_PROC(13, LONG, (HANDLE* thread, DWORD stack, DWORD* id, void* startup, LPTHREAD_START_ROUTINE start, void* parameter, DWORD flags), ExCreateThread);
#ifdef TEST_DISCORD
static void writeNote(const char* format, ...) { char s[400]; va_list a; va_start(a, format); _vsnprintf_s(s, sizeof s, _TRUNCATE, format, a); va_end(a); static bool old; HANDLE h = CreateFileA("game:\\t_discord.txt", GENERIC_WRITE, FILE_SHARE_READ, NULL, old ? OPEN_ALWAYS : CREATE_ALWAYS, 0, NULL); old = true; if (h == INVALID_HANDLE_VALUE) return; DWORD n; SetFilePointer(h, 0, NULL, FILE_END); WriteFile(h, s, strlen(s), &n, NULL); CloseHandle(h); }
#define NOTE(...) writeNote(__VA_ARGS__)
#else
#define NOTE(...)
#endif
struct Load { const char* path; HANDLE module; LONG result; };
static DWORD WINAPI bring(void* p) { Load& l = *(Load*)p; l.result = XexLoadImage(l.path, 8, 0, &l.module); return 0; }
static PresenceShared* shared; static const char* log_; static const char* problem = ""; static bool tried; static volatile int page = -1;   // page: the world on screen
static void utf8(char* to, int cap, const char* from) { WCHAR w[260]; sys::widen(w, 260, from); if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, to, cap, NULL, NULL)) to[0] = 0; }
static bool load()                                                                       // once in a run
{
    if (shared) return true; if (tried) return false; tried = true; HANDLE m = NULL; char me[260], d[260]; const char* name = "presence.xex";
    if (!games::devicePath("game:\\presence.xex", d, sizeof d)) { problem = "Jupiter's folder was not found"; return false; }
    if (XexGetModuleHandle(name, &m) || !m) { if (GetFileAttributesA("game:\\presence.xex") == 0xffffffff) { problem = "presence.xex is missing"; return false; } Load l = { d, NULL, -1 }; HANDLE t; DWORD id;   // the console refuses it to a thread of the program (C0000022): a system thread does it
        if (XexLoadImage && ExCreateThread && ExCreateThread(&t, 0x8000, &id, NULL, bring, &l, 2 | 1 << 28) >= 0) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
        static char why[64]; if (l.result < 0 || !l.module) { sprintf_s(why, "The console did not load presence.xex (%08X)", l.result); problem = why; return false; } m = l.module; }
    strcpy_s(me, d); *strrchr(me, '\\') = 0; const BYTE* e = (const BYTE*)m; const DWORD size = *(const DWORD*)(e + 0x38), base = *(const DWORD*)(e + 0x1C), start = *(const DWORD*)(e + 0x3C);   // the kernel's entry for a module: its address, size and entry point
    NOTE("module %08x size %x entry %08x\n", base, size, start); if (start < base || start >= base + size) { problem = "presence.xex is another version"; return false; } PresenceCall c = { PRESENCE_VERSION, me, NULL, NULL };
    if (!((BOOL (WINAPI*)(HANDLE, DWORD, void*))start)(m, PRESENCE_CALL, &c) || !c.shared || c.shared->size != sizeof(PresenceShared)) { problem = "Restart the console to use the new presence.xex"; return false; }
    shared = c.shared; log_ = c.log; sys::logf("presence: at %08x, status %d\n", base, shared->status); return true;
}
static void apply() { const settings::Values& v = settings::now; if (v.discord) load(); if (shared) { shared->show = (v.discordMusic ? PRESENCE_SHOW_MUSIC : 0) | (v.discordFilms ? PRESENCE_SHOW_FILMS : 0) | (v.discordGames ? PRESENCE_SHOW_GAMES : 0) | (v.discordCovers ? PRESENCE_SHOW_COVERS : 0); __lwsync(); shared->on = v.discord; } }
static CRITICAL_SECTION door; static bool handed;
static void put(const PresenceState& s, const PresenceState* next = NULL) { InterlockedIncrement(&shared->turn); __lwsync(); shared->state = s; if (next) shared->next = *next; else shared->next.kind = PRESENCE_NOTHING; __lwsync(); InterlockedIncrement(&shared->turn); }
static void starting(const char* name)                                                   // just before another program takes over; NULL: it did not start after all
{
    if (!shared) return; if (!name) { handed = false; return; } EnterCriticalSection(&door); PresenceState s; ZeroMemory(&s, sizeof s); s.kind = PRESENCE_GAME; utf8(s.name, sizeof s.name, name); put(s); handed = true; InterlockedIncrement(&shared->beat); LeaveCriticalSection(&door);
}
static void ending() { if (!shared || !shared->on) return; shared->on = 0; for (int i = 0; i < 50 && shared->status != PRESENCE_OFF; i++) Sleep(20); }   // the console goes off or starts again: Discord is told first, for a second at most
static struct Numbers { char path[260], release[40], isrc[16]; } numbers[4]; static volatile LONG found;   // of the songs at path, the last four; under door
static const Numbers* known(const char* p) { for (int i = 0; i < 4; i++) if (!strcmp(numbers[i].path, p)) return &numbers[i]; return NULL; }
static void look()                                                                       // for the numbers of the song and of the next one; a thread of its own, because a server may take its time
{
    static char p[260], q[260]; static int turn; if (!media_music::faced) return; EnterCriticalSection(&media_music::faceDoor); strcpy_s(p, media_music::where); strcpy_s(q, media_music::after.path); LeaveCriticalSection(&media_music::faceDoor); if (!p[0]) return; if (known(p)) { if (!q[0] || known(q)) return; strcpy_s(p, q); }
    char release[40], isrc[16]; if (plugins::remote(p)) plugins::remoteNumbers(p, release, isrc); else media_numbers::find(p, release, isrc); sys::logf("presence: the song has %s%s\n", release[0] ? "a release number, " : "no release number, ", isrc[0] ? "an ISRC" : "no ISRC");
    EnterCriticalSection(&door); Numbers& n = numbers[turn = (turn + 1) & 3]; strcpy_s(n.path, p); strcpy_s(n.release, release); strcpy_s(n.isrc, isrc); LeaveCriticalSection(&door); InterlockedIncrement(&found);
}
static DWORD WINAPI looking(void*) { for (;;) { Sleep(50); if (shared && shared->on && settings::now.discordCovers && settings::now.discordMusic) look(); } }
static void number(PresenceState& s, const char* p) { if (!p[0]) return; EnterCriticalSection(&door); const Numbers* n = known(p); if (n) { strcpy_s(s.release, n->release); strcpy_s(s.isrc, n->isrc); } else s.soon = 1; LeaveCriticalSection(&door); }
static void tell()
{
    PresenceState s; static PresenceState n; ZeroMemory(&s, sizeof s); ZeroMemory(&n, sizeof n);
    if (media_view::mode == media_view::FILM && media_view::went)
    {
        s.kind = PRESENCE_FILM; utf8(s.name, sizeof s.name, media_view::filmName); s.paused = media_view::paused; s.at = (DWORD)(media_view::pos * 1000); s.length = (DWORD)(media_view::len * 1000); if (media_view::wide > 0) sprintf_s(s.line, "%d x %d", media_view::wide, media_view::high);
    }
    else if (media_music::state != XMP_STATE_IDLE && media_music::title[0])
    {
        s.kind = PRESENCE_MUSIC; s.at = media_music::place(media_music::face); s.length = media_music::length; s.paused = media_music::state != XMP_STATE_PLAYING;
        utf8(s.name, sizeof s.name, media_music::title); utf8(s.line, sizeof s.line, media_music::artist); utf8(s.extra, sizeof s.extra, media_music::album);
        if (media_music::faced && settings::now.discordCovers) { static char p[260]; EnterCriticalSection(&media_music::faceDoor); strcpy_s(p, media_music::where); static char t[3][128], q[260]; strcpy_s(q, media_music::after.path); strcpy_s(t[0], media_music::after.title); strcpy_s(t[1], media_music::after.artist); strcpy_s(t[2], media_music::after.album); LeaveCriticalSection(&media_music::faceDoor); number(s, p);
            if (q[0] && t[0][0]) { n.kind = PRESENCE_MUSIC; utf8(n.name, sizeof n.name, t[0]); utf8(n.line, sizeof n.line, t[1]); utf8(n.extra, sizeof n.extra, t[2]); number(n, q); } }
    }
    else { static const char* const kPage[] = { "Games", "Homebrew", "Media", "Profile", "System" }; s.kind = PRESENCE_DASHBOARD; if (page >= 0 && page < 5) strcpy_s(s.name, kPage[page]); }
    EnterCriticalSection(&door); if (!handed) { put(s, &n); InterlockedIncrement(&shared->beat); } LeaveCriticalSection(&door);
}
static DWORD WINAPI loop(void*)
{
    for (;;)
    {
        static LONG was[5]; for (int i = 0; i < 20; i++) { Sleep(50); const LONG is[5] = { media_music::serial, found, media_view::mode, media_view::paused, page }; if (memcmp(was, is, sizeof is)) { memcpy(was, is, sizeof is); break; } } if (shared && shared->on) tell();   // at once when something changes, else once a second
#ifdef TEST_DISCORD
        static int second; static DWORD seen; second++; if (!shared) { if (second == 3) NOTE("%s\n", problem); continue; } static char t[4096]; memcpy(t, log_, sizeof t); t[4095] = 0; const DWORD n = strlen(t);
        for (char* p = t + (seen < n ? seen : n), *e; *p; p = e) { e = strchr(p, '\n'); if (!e) break; *e++ = 0; NOTE("%s\n", p); seen = e - t; }
        if (second == 5 && shared->status == PRESENCE_UNLINKED) shared->order = PRESENCE_LINK; if (second == 20 && shared->status == PRESENCE_CODE) { NOTE("code of %d letters, %s\n", strlen(shared->code), shared->link); shared->order = PRESENCE_CANCEL; } if (second == 24) NOTE("done, status %d %s\n", shared->status, shared->problem);
#endif
    }
}
static HANDLE early; static DWORD WINAPI bringing(void*) { apply(); return 0; }
static void first() { early = CreateThread(NULL, 32768, bringing, NULL, CREATE_SUSPENDED, NULL); if (early) { XSetThreadProcessor(early, 4); ResumeThread(early); } }   // the first thing after the settings are read: the module needs seconds less until Discord knows, when it need not wait for the scene
static void begin() { if (early) { WaitForSingleObject(early, INFINITE); CloseHandle(early); early = NULL; } InitializeCriticalSection(&door); shell::onStart = starting; shell::onEnd = ending;
#ifdef TEST_DISCORD
    settings::now.discord = 1;
#endif
    apply(); HANDLE h = CreateThread(NULL, 32768, loop, NULL, CREATE_SUSPENDED, NULL); if (h) { XSetThreadProcessor(h, 4); SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(h); CloseHandle(h); } h = CreateThread(NULL, 65536, looking, NULL, CREATE_SUSPENDED, NULL); if (h) { XSetThreadProcessor(h, 4); SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(h); CloseHandle(h); } }
}
