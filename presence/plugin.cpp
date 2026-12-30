// presence.xex: a system module, loaded by Jupiter when the setting is on (never by launch.ini), that stays in memory over every change of program. One thread, one connection to Discord.
// Its memory is the system's, not the game's. It changes nothing in the console: no patches, no hooks, and only reads which title is running.
#include <xtl.h>
#include <stdlib.h>
#include "core.h"
typedef struct { USHORT length, capacity; const char* text; } AnsiName; typedef struct { LONG root; AnsiName* name; DWORD flags; } LinkName; typedef struct { LONG status; DWORD count; } IoStatus;
extern "C"
{
    DWORD WINAPI XexGetModuleHandle(const char* name, HANDLE* module); DWORD WINAPI XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG ExCreateThread(HANDLE* thread, DWORD stack, DWORD* id, void* startup, LPTHREAD_START_ROUTINE start, void* parameter, DWORD flags); LONG KeDelayExecutionThread(CHAR mode, BOOLEAN alertable, LARGE_INTEGER* interval);
    void XeCryptRandom(BYTE* to, DWORD n); BOOL XeKeysObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size); BOOL XeKeysUnObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size);
    LONG NtCreateFile(HANDLE* file, DWORD access, LinkName* name, IoStatus* io, LARGE_INTEGER* size, DWORD attributes, DWORD share, DWORD disposition, DWORD options); LONG NtReadFile(HANDLE file, HANDLE event, void* apc, void* context, IoStatus* io, void* to, DWORD n, LARGE_INTEGER* at);
    LONG NtWriteFile(HANDLE file, HANDLE event, void* apc, void* context, IoStatus* io, const void* from, DWORD n, LARGE_INTEGER* at); LONG NtFlushBuffersFile(HANDLE file, IoStatus* io); LONG NtClose(HANDLE h);
    extern const char* ExLoadedImageName;
}
// xam's network functions with the caller in front: 2 = a part of the system. Looked up by number, so that a missing one is no failed launch
enum { SYSTEM = 2 };
#define NET(ordinal, ret, args, name) typedef ret (WINAPI* name##_t) args; static name##_t name
NET(3, SOCKET, (DWORD, int, int, int), nSocket); NET(4, int, (DWORD, SOCKET), nClose); NET(6, int, (DWORD, SOCKET, long, u_long*), nIoctl); NET(7, int, (DWORD, SOCKET, int, int, const char*, int), nOption); NET(12, int, (DWORD, SOCKET, const sockaddr*, int), nConnect); NET(15, int, (DWORD, int, fd_set*, fd_set*, fd_set*, const timeval*), nSelect);
NET(18, int, (DWORD, SOCKET, char*, int, int), nReceive); NET(22, int, (DWORD, SOCKET, const char*, int, int), nSend); NET(27, int, (), nError); NET(36, int, (DWORD, WORD, WSADATA*, DWORD), nStart); NET(51, int, (DWORD, const XNetStartupParams*), nNet); NET(67, int, (DWORD, const char*, HANDLE, XNDNS**), nLookup); NET(68, int, (DWORD, XNDNS*), nRelease); NET(463, DWORD, (), nTitle);
static bool imports()
{
    HANDLE xam; if (XexGetModuleHandle("xam.xex", &xam)) return false;
#define GET(ordinal, name) if (XexGetProcedureAddress(xam, ordinal, (void**)&name) || !name) return false
    GET(3, nSocket); GET(4, nClose); GET(6, nIoctl); GET(7, nOption); GET(12, nConnect); GET(15, nSelect); GET(18, nReceive); GET(22, nSend); GET(27, nError); GET(36, nStart); GET(51, nNet); GET(67, nLookup); GET(68, nRelease); GET(463, nTitle); return true;
}
static bool in(SOCKET s, const fd_set& f) { for (u_int i = 0; i < f.fd_count; i++) if (f.fd_array[i] == s) return true; return false; }
static void nap(int ms) { LARGE_INTEGER t; t.QuadPart = -10000i64 * ms; KeDelayExecutionThread(0, FALSE, &t); }
static char folder[200];                                                                 // "\Device\...\Jupiter", without a backslash at the end

namespace host
{
int open(const char* name, int port)
{
    XNDNS* d = NULL; if (nLookup(SYSTEM, name, NULL, &d) || !d) return -1; for (int i = 0; i < 100 && d->iStatus == WSAEINPROGRESS && !core::stop; i++) nap(100);
    sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = (USHORT)port; const bool found = !d->iStatus && d->cina; if (found) a.sin_addr = d->aina[0]; nRelease(SYSTEM, d); if (!found) return -1;
    const SOCKET s = nSocket(SYSTEM, AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return -1; BOOL on = TRUE; u_long yes = 1; nOption(SYSTEM, s, SOL_SOCKET, 0x5801, (const char*)&on, sizeof on);   // 0x5801: without the console's own encryption
    if (!nIoctl(SYSTEM, s, FIONBIO, &yes)) { nConnect(SYSTEM, s, (const sockaddr*)&a, sizeof a); fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e); timeval t = { 8, 0 }; if (nSelect(SYSTEM, 0, NULL, &w, &e, &t) > 0 && in(s, w)) return (int)s; }
    nClose(SYSTEM, s); return -1;
}
void close(int s) { nClose(SYSTEM, (SOCKET)s); }
int read(int s, void* to, int n) { const int k = nReceive(SYSTEM, (SOCKET)s, (char*)to, n, 0); return k > 0 ? k : k < 0 && nError() == WSAEWOULDBLOCK ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = nSend(SYSTEM, (SOCKET)s, (const char*)from, n, 0); return k > 0 ? k : k < 0 && nError() == WSAEWOULDBLOCK ? 0 : -1; }
void wait(int s, int ms) { if (s == -1) { nap(ms); return; } fd_set r; FD_ZERO(&r); FD_SET((SOCKET)s, &r); timeval t = { ms / 1000, ms % 1000 * 1000 }; if (nSelect(SYSTEM, 0, &r, NULL, NULL, &t) < 0) nap(ms); }
u32 ticks() { return GetTickCount(); }
void random(void* to, int n) { XeCryptRandom((BYTE*)to, n); }
static LONG slot(HANDLE& h, int i, bool make) { char p[240]; sprintf_s(p, "%s\\discord%d.bin", folder, i); AnsiName a = { (USHORT)strlen(p), (USHORT)(strlen(p) + 1), p }; LinkName l = { 0, &a, 64 }; IoStatus io; return NtCreateFile(&h, (make ? GENERIC_WRITE : GENERIC_READ) | SYNCHRONIZE, &l, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, make ? 5 : 1, 0x60); }   // 5: new or over the old one, 1: only an existing one; 0x60: a file, in turn
static BYTE sealed[sizeof(core::Account) + 64];                                          // encrypted and signed with this console's own key: of no use anywhere else
int load(int i, void* to, int size) { HANDLE h; IoStatus io = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; if (!folder[0] || slot(h, i, false) < 0) return 0; const LONG r = NtReadFile(h, NULL, NULL, NULL, &io, sealed, sizeof sealed, &at); NtClose(h); DWORD n = size; return r >= 0 && io.count == (DWORD)size + 24 && XeKeysUnObfuscate(FALSE, sealed, io.count, (BYTE*)to, &n) ? (int)n : 0; }
bool save(int i, const void* from, int size)
{
    DWORD n = sizeof sealed; if (!folder[0] || !XeKeysObfuscate(FALSE, (const BYTE*)from, size, sealed, &n)) return false; HANDLE h; IoStatus io = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; if (slot(h, i, true) < 0) return false;
    const LONG r = NtWriteFile(h, NULL, NULL, NULL, &io, sealed, n, &at); NtFlushBuffersFile(h, &io); NtClose(h); return r >= 0;
}
void title(u32& id, char* file, int size) { id = nTitle(); const char* n = ExLoadedImageName; core::copy(file, n ? n : "", size); }
static char lines[4096]; static volatile long at;                                        // the last messages, for tests. Nothing is written to the debug channel or to a file
void logf(const char* format, ...) { char s[256]; va_list a; va_start(a, format); const int n = _vsnprintf_s(s, sizeof s, _TRUNCATE, format, a); va_end(a); for (int i = 0; i < (n < 0 ? 255 : n); i++) { lines[at] = s[i]; at = (at + 1) % (sizeof lines - 1); } lines[at] = 0; }
}
static volatile LONG started;
static DWORD WINAPI thread(void*)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); XNetStartupParams p; memset(&p, 0, sizeof p); p.cfgSizeOfStruct = sizeof p; p.cfgFlags = XNET_STARTUP_BYPASS_SECURITY; WSADATA w;
    if (!imports()) { core::status(PRESENCE_OFF, "This system version is not supported"); return 0; } nNet(SYSTEM, &p); nStart(SYSTEM, MAKEWORD(2, 2), &w, 2); core::run(); return 0;
}
static PresenceShared* get(const char* where)                                                // where: Jupiter's folder as "\\Device\\...", counts the first time
{
    if (InterlockedExchange(&started, 1)) return &core::shared; core::copy(folder, where, sizeof folder); core::shared.version = PRESENCE_VERSION; core::shared.size = sizeof core::shared;
    HANDLE h; DWORD id; if (ExCreateThread(&h, 0x10000, &id, NULL, thread, NULL, 2 | 1 << 28) >= 0) NtClose(h); else started = 0; return &core::shared;   // 2: a thread of the system, it outlives the program; 1 << 28: on hardware thread 4
}
// A system module cannot export functions without a list made by Microsoft's own tools. So Jupiter calls the entry point itself, with a reason the system never uses.
BOOL WINAPI DllMain(HANDLE, DWORD reason, void* p)
{
    if (reason != PRESENCE_CALL) return TRUE; PresenceCall& c = *(PresenceCall*)p; if (c.version != PRESENCE_VERSION) return FALSE; c.shared = get(c.where); c.log = host::lines; return TRUE;
}
