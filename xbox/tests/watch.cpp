// NEVER kill this program, end it with "watch.exe stop": the console keeps the subscription of one that was killed, and from then on waits up to 40 s for it at every start, module and message, until it is switched off.
// watch.exe <console> [title.xex or -] [seconds]: launches a title (or - to only listen) with a debug session, prints its debug text and where it crashes.
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <xbdm.h>
static HANDLE done; static DWORD badThread; static DWORD t0;
static DWORD be(const BYTE* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static DWORD __stdcall on(ULONG n, ULONG_PTR p)
{
    const DWORD k = n & DM_NOTIFICATIONMASK; const DWORD t = GetTickCount() - t0;
    if (badThread && k == DM_EXCEPTION) return 0; if (k == DM_DEBUGSTR) { DMN_DEBUGSTR* d = (DMN_DEBUGSTR*)p; printf("%6u debug: %.*s\n", t, (int)d->Length, d->String); }
    else if (k == DM_EXEC) printf("%6u exec state %u\n", t, (unsigned)p);
    else if (k == DM_MODLOAD) { DMN_MODLOAD* m = (DMN_MODLOAD*)p; printf("%6u module %s at %p size %x\n", t, m->Name, m->BaseAddress, m->Size); }
    else if (k == DM_EXCEPTION && ((DMN_EXCEPTION*)p)->Flags & DM_EXCEPT_FIRSTCHANCE) { DMN_EXCEPTION* e = (DMN_EXCEPTION*)p; printf("%6u fault %08x at %p, first chance\n", t, e->Code, e->Address); static int many; if (++many == 20) { printf("       the same again and again: EXCEPTION loop\n"); SetEvent(done); } }   // it may handle this itself; if not, it comes again without the flag
    else if (k == DM_EXCEPTION) { DMN_EXCEPTION* e = (DMN_EXCEPTION*)p; printf("%6u EXCEPTION %08x at %p flags %u info %08x %08x thread %x\n", t, e->Code, e->Address, e->Flags, e->Information[0], e->Information[1], e->ThreadId); if (e->Code != 0x406D1388) { badThread = e->ThreadId; SetEvent(done); } }
    else if (k == DM_BREAK) { DMN_BREAK* e = (DMN_BREAK*)p; printf("%6u BREAK at %p thread %x\n", t, e->Address, e->ThreadId); badThread = e->ThreadId; SetEvent(done); }
    else if (k == DM_RIP || k == DM_ASSERT) { printf("%6u RIP/ASSERT (%u)\n", t, k); DMN_DEBUGSTR* d = (DMN_DEBUGSTR*)p; if (d) printf("        %.*s\n", (int)d->Length, d->String); if (d) badThread = d->ThreadId; SetEvent(done); }
    else if (k == DM_BUGCHECK) { DMN_BUGCHECK* b = (DMN_BUGCHECK*)p; printf("%6u BUGCHECK %08x %08x %08x %08x %08x\n", t, b->BugCheckData[0], b->BugCheckData[1], b->BugCheckData[2], b->BugCheckData[3], b->BugCheckData[4]); SetEvent(done); }
    fflush(stdout); return 0;
}
static BOOL WINAPI broken(DWORD) { SetEvent(done); Sleep(3000); return 1; }                 // Ctrl+C
int main(int c, char** v)
{
    t0 = GetTickCount(); if (c > 1 && !strcmp(v[1], "stop")) { HANDLE e = OpenEventA(EVENT_MODIFY_STATE, 0, "JupiterWatchStop"); if (e) { SetEvent(e); Sleep(1500); } return 0; }   // ends every other watch.exe the right way
    done = CreateEventA(0, 1, 0, "JupiterWatchStop"); ResetEvent(done); SetConsoleCtrlHandler(broken, 1); PDMN_SESSION s; HRESULT h; const bool quiet = GetEnvironmentVariableA("WATCH_DEBUGGER", NULL, 0) == 0;   // it only listens. As a debugger (WATCH_DEBUGGER=1) it must end by itself: one that is cut off stays registered, and from then on the console waits for it at every debug message
    DmSetXboxNameNoRegister(v[1]);
    if (FAILED(h = DmOpenNotificationSession(quiet ? DM_PERSISTENT : DM_PERSISTENT | DM_DEBUGSESSION, &s))) { printf("session failed %08x\n", h); return 1; }
    const DWORD want[] = { DM_BREAK, DM_DEBUGSTR, DM_EXEC, DM_MODLOAD, DM_EXCEPTION, DM_ASSERT, DM_RIP, DM_BUGCHECK };
    for (int i = 0; i < 8; i++) if (FAILED(h = DmNotify(s, want[i], on))) printf("notify %u failed %08x\n", want[i], h);
    if (!quiet) printf("debugger %08x\n", DmConnectDebugger(TRUE));
    if (c > 2 && v[2][0] != '-') { char dir[260]; strcpy_s(dir, v[2]); *strrchr(dir, '\\') = 0; printf("launch %08x\n", h = DmRebootEx(DMBOOT_TITLE, v[2], dir, "")); }
    WaitForSingleObject(done, (c > 3 ? atoi(v[3]) : 5) * 1000);
    if (badThread)
    {
        Sleep(300); static XCONTEXT x; x.ContextFlags = XCONTEXT_FULL; h = DmGetThreadContext(badThread, &x);
        printf("context %08x iar %08x lr %08x ctr %08x\n", h, (DWORD)x.Iar, (DWORD)x.Lr, (DWORD)x.Ctr);
        const ULONGLONG* g = &x.Gpr0; for (int i = 0; i < 32; i++) printf("r%-2d %08x%s", i, (DWORD)g[i], i % 8 == 7 ? "\n" : "  ");
        DWORD sp = (DWORD)x.Gpr1; for (int i = 0; i < 16 && sp; i++) { BYTE b[8]; DWORD n; DWORD up; if (FAILED(DmGetMemory((void*)(ULONG_PTR)sp, 4, b, &n))) break; up = be(b); if (up <= sp || FAILED(DmGetMemory((void*)(ULONG_PTR)(up - 8), 4, b, &n))) break; printf("  caller %08x\n", be(b)); sp = up; }
    }
    if (badThread) { DmContinueThread(badThread, TRUE); DmGo(); printf("back to dashboard %08x\n", DmReboot(DMBOOT_TITLE)); };
    if (!quiet) DmConnectDebugger(FALSE); DmCloseNotificationSession(s); return 0;
}
