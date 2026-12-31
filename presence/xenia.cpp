// presence.xex by itself in Xenia, loaded the way Jupiter does it: .\xenia.ps1 -Xenia <xenia_canary.exe>. Xenia has no name lookup, so Discord cannot be reached: that must end in a message and nothing worse.
// What this cannot show: a connection, the console's own start (network, LIVE) next to it, and memory rules only the hardware has.
#include <xtl.h>
#include <stdio.h>
#include <xonline.h>
#include "presence.h"
extern "C" { DWORD WINAPI XexGetModuleHandle(const char* name, HANDLE* module); DWORD WINAPI XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address); LONG XexLoadImage(const char* name, DWORD kind, DWORD version, HANDLE* module); LONG ExCreateThread(HANDLE* thread, DWORD stack, DWORD* id, void* startup, LPTHREAD_START_ROUTINE start, void* parameter, DWORD flags); }
static void say(const char* f, ...) { char s[600]; va_list a; va_start(a, f); _vsnprintf_s(s, sizeof s, _TRUNCATE, f, a); va_end(a); OutputDebugStringA(s); }
static HANDLE module; static LONG result = -1; static int bad;
static DWORD WINAPI bring(void*) { result = XexLoadImage("game:\\presence.xex", 8, 0, &module); return 0; }
static void check(const char* what, bool good) { if (!good) bad++; say("PRESENCE %s: %s\n", good ? "ok  " : "FAIL", what); }
static bool until(const PresenceShared* s, long status, int seconds) { for (int i = 0; i < seconds * 10 && s->status != status; i++) Sleep(100); return s->status == status; }
void __cdecl main()
{
    HANDLE t; DWORD id; if (ExCreateThread(&t, 0x8000, &id, NULL, bring, NULL, 2 | 1 << 28) >= 0) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
    say("PRESENCE load %08x\n", result); check("the module loads", result >= 0 && module); if (!module) { say("PRESENCE done, %d bad\n", bad); for (;;) Sleep(1000); }
    const DWORD start = *(const DWORD*)((const BYTE*)module + 0x3C); PresenceCall c = { PRESENCE_VERSION, "\\CACHE", NULL, NULL };
    check("its entry point answers", ((BOOL (WINAPI*)(HANDLE, DWORD, void*))start)(module, PRESENCE_CALL, &c) && c.shared && c.shared->size == sizeof(PresenceShared)); PresenceShared* s = c.shared;
    s->on = 1; Sleep(3000); check("without an account it leaves the network alone", !strstr(c.log, "XNetStartup")); s->order = PRESENCE_LINK; check("a link asked for too early (Xenia starts with the cable out) waits", until(s, PRESENCE_ASKING, 3));
    Sleep(2000); check("and still leaves the network alone", s->status == PRESENCE_ASKING && !strstr(c.log, "XNetStartup")); s->order = PRESENCE_CANCEL; check("it can be called off", until(s, PRESENCE_UNLINKED, 3));
    void (WINAPI* tell)(DWORD, ULONG_PTR) = NULL; HANDLE xam; if (!XexGetModuleHandle("xam.xex", &xam)) XexGetProcedureAddress(xam, 654, (void**)&tell); check("Xenia can send a notice", tell != NULL); if (!tell) { say("PRESENCE done, %d bad\n", bad); for (;;) Sleep(1000); }
    tell(XN_LIVE_LINK_STATE_CHANGED, FALSE); tell(XN_LIVE_CONNECTIONCHANGED, XONLINE_S_LOGON_CONNECTION_ESTABLISHED); Sleep(4000); check("it hears the notices", strstr(c.log, "cable out") && strstr(c.log, "LIVE 001510F0")); check("without an account they start nothing", !strstr(c.log, "XNetStartup"));
    tell(XN_LIVE_LINK_STATE_CHANGED, FALSE); Sleep(500); s->order = PRESENCE_LINK; Sleep(3000); check("with the cable out it waits", s->status == PRESENCE_ASKING && !strstr(c.log, "XNetStartup")); s->order = PRESENCE_CANCEL; until(s, PRESENCE_UNLINKED, 3);
    tell(XN_LIVE_LINK_STATE_CHANGED, TRUE); Sleep(500); s->order = PRESENCE_LINK; for (int i = 0; i < 80 && !strstr(c.log, "network started"); i++) Sleep(100); check("then a link opens the network", strstr(c.log, "network started") != NULL); check("no connection ends in a message", until(s, PRESENCE_UNLINKED, 25) && !strcmp(s->problem, "Discord could not be reached"));
    static char log[4096]; memcpy(log, c.log, sizeof log); log[4095] = 0; for (char* p = log, *e; (e = strchr(p, '\n')) != NULL; p = e + 1) { *e = 0; say("PRESENCE log %s\n", p); } say("PRESENCE done, %d bad\n", bad); for (;;) Sleep(1000);
}
