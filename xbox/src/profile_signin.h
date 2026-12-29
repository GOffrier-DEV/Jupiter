// Signs the chosen profile in when the console starts, in the background, while the scene is already there.
// Why Jupiter does it: with the console's own automatic sign-in Dashlaunch's lhelper.xex signs the profile in first, waits until Xbox LIVE has answered (29 s measured), and only then starts Jupiter. All that
// time the console shows its splash screen. With the console's own switched off, the scene is there about 30 s earlier and the same sign-in runs afterwards.
// signin.txt next to jupiter.xex holds the profile's offline ID; without the file nobody is signed in. Test builds never sign anybody in.
#pragma once
namespace signin
{
#if defined TEST_TAB || defined TEST_PAD || defined TEST_DUMP || defined TEST_SYSTEM || defined TEST_PROFILE || defined TEST_DECODE || defined TEST_READS || defined TEST_PLUGINS || defined TEST_MEDIA || defined TEST_PLAYER || defined TEST_BENCH || defined TEST_SHOTS || defined TEST_TOUR
enum { ALLOWED = 0 };
#else
enum { ALLOWED = 1 };
#endif
enum { START = 120000, LIMIT = 60000 };                                                  // ms: only this soon after the console was switched on, so that a player who signed out is not signed in again after a game; how long the page says that it is under way
static const char* const kFile = SETTINGS_DIR "signin.txt"; static XUID who; static volatile LONG begun; static DWORD since;
static bool anybody() { for (DWORD i = 0; i < 4; i++) if (prof::in(i)) return true; return false; }
static bool underWay() { return begun && !anybody() && GetTickCount() - since < LIMIT; }
static bool consoleOwn()                                                                  // the console's own automatic sign-in, asked for as lhelper.xex does
{
    KRNL_PROC(16, LONG, (WORD category, WORD setting, void* to, WORD size, WORD* need), read); DWORD v = 0; WORD n = 0; return read && read(3, 12, &v, 4, &n) >= 0 && v & 0x40;
}
static bool choose(XUID x)                                                                // 0: nobody
{
    if (x) { char t[24]; sprintf_s(t, "%016I64X\r\n", x); if (!homebrew::writeSmall(kFile, t, (DWORD)strlen(t))) return false; } else if (!DeleteFileA(kFile) && GetLastError() != ERROR_FILE_NOT_FOUND) return false; who = x; return true;
}
static DWORD WINAPI run(void*)                                                            // a thread of its own: should the call wait after all, nobody waits with it
{
    XAM_PROC(523, LONG, (const XUID* four, DWORD flags, XOVERLAPPED* o), logon); if (!logon) return 0; const XUID four[4] = { who, 0, 0, 0 };
    const LONG r = logon(four, 0x80004 | 0x40, NULL); sys::logf("signin: asked for, %08x after %u ms\n", r, GetTickCount() - since); return 0;   // lhelper's own flags and 0x40, "do not wait"
}
static void begin()                                                                      // worker thread, once, when the scene is up
{
    char t[24]; DWORD n = 0; if (!homebrew::readSmall(kFile, t, sizeof t - 1, n)) return; t[n] = 0; XUID x = 0; if (sscanf_s(t, "%I64x", &x) != 1 || !x) return; who = x;
    if (!ALLOWED || begun || GetTickCount() > START || anybody()) return; since = GetTickCount(); begun = 1; HANDLE h = CreateThread(NULL, 64 * 1024, run, NULL, CREATE_SUSPENDED, NULL); if (!h) { begun = 0; return; } XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h);
}
}
