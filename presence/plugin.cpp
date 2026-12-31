// presence.xex: a system module, loaded by Jupiter when the setting is on (never by launch.ini), that stays in memory over every change of program. One thread, one connection to Discord.
// Its memory is the system's, not the game's. It patches nothing and only reads which title is running. One thing it takes part in: the kernel asks before it turns the console off, see "going".
#include <xtl.h>
#include <stdlib.h>
#include "core.h"
typedef struct { USHORT length, capacity; const char* text; } AnsiName; typedef struct { LONG root; AnsiName* name; DWORD flags; } LinkName; typedef struct { LONG status; DWORD count; } IoStatus;
extern "C"
{
    DWORD WINAPI XexGetModuleHandle(const char* name, HANDLE* module); DWORD WINAPI XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG ExCreateThread(HANDLE* thread, DWORD stack, DWORD* id, void* startup, LPTHREAD_START_ROUTINE start, void* parameter, DWORD flags); LONG KeDelayExecutionThread(CHAR mode, BOOLEAN alertable, LARGE_INTEGER* interval);
    void XeCryptRandom(BYTE* to, DWORD n); LONG XeKeysObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size); BOOL XeKeysUnObfuscate(BOOL roaming, const BYTE* from, DWORD n, BYTE* to, DWORD* size);   // the first gives a status, 0 = done; the second TRUE = done and unchanged
    LONG NtCreateFile(HANDLE* file, DWORD access, LinkName* name, IoStatus* io, LARGE_INTEGER* size, DWORD attributes, DWORD share, DWORD disposition, DWORD options); LONG NtReadFile(HANDLE file, HANDLE event, void* apc, void* context, IoStatus* io, void* to, DWORD n, LARGE_INTEGER* at);
    LONG NtWriteFile(HANDLE file, HANDLE event, void* apc, void* context, IoStatus* io, const void* from, DWORD n, LARGE_INTEGER* at); LONG NtFlushBuffersFile(HANDLE file, IoStatus* io); LONG NtClose(HANDLE h);
    extern const char* ExLoadedImageName;
}
// xam's network functions with the caller in front: 2 = a part of the system. Looked up by number, so that a missing one is no failed launch
enum { SYSTEM = 2 };
#define NET(ordinal, ret, args, name) typedef ret (WINAPI* name##_t) args; static name##_t name
NET(3, SOCKET, (DWORD, int, int, int), nSocket); NET(4, int, (DWORD, SOCKET), nClose); NET(6, int, (DWORD, SOCKET, long, u_long*), nIoctl); NET(7, int, (DWORD, SOCKET, int, int, const char*, int), nOption); NET(12, int, (DWORD, SOCKET, const sockaddr*, int), nConnect); NET(15, int, (DWORD, int, fd_set*, fd_set*, fd_set*, const timeval*), nSelect);
NET(18, int, (DWORD, SOCKET, char*, int, int), nReceive); NET(22, int, (DWORD, SOCKET, const char*, int, int), nSend); NET(27, int, (), nError); NET(36, int, (DWORD, WORD, WSADATA*, DWORD), nStart); NET(51, int, (DWORD, const XNetStartupParams*), nNet); NET(67, int, (DWORD, const char*, HANDLE, XNDNS**), nLookup); NET(68, int, (DWORD, XNDNS*), nRelease); NET(463, DWORD, (), nTitle);
NET(657, HANDLE, (ULONGLONG, BOOL, DWORD), nListen); NET(651, BOOL, (HANDLE, DWORD, DWORD*, ULONG_PTR*), nNext);   // the console's notices
NET(73, DWORD, (DWORD, XNADDR*), nAddress); NET(105, int, (DWORD, void*), nStatus);        // these two may be missing
NET(526, DWORD, (DWORD, char*, DWORD), nName); NET(528, DWORD, (DWORD), nSigned); NET(539, DWORD, (DWORD), nMember); static const DWORD* hardware; static const WORD* kernelVersion;   // these may be missing too
static bool imports()
{
    HANDLE xam, kernel; if (XexGetModuleHandle("xam.xex", &xam)) return false; XexGetProcedureAddress(xam, 526, (void**)&nName); XexGetProcedureAddress(xam, 528, (void**)&nSigned); XexGetProcedureAddress(xam, 539, (void**)&nMember);
    if (!XexGetModuleHandle("xboxkrnl.exe", &kernel)) { XexGetProcedureAddress(kernel, 342, (void**)&hardware); XexGetProcedureAddress(kernel, 344, (void**)&kernelVersion); }   // XboxHardwareInfo, XboxKrnlVersion
#define GET(ordinal, name) if (XexGetProcedureAddress(xam, ordinal, (void**)&name) || !name) return false
    GET(3, nSocket); GET(4, nClose); GET(6, nIoctl); GET(7, nOption); GET(12, nConnect); GET(15, nSelect); GET(18, nReceive); GET(22, nSend); GET(27, nError); GET(36, nStart); GET(51, nNet); GET(67, nLookup); GET(68, nRelease); GET(463, nTitle); GET(657, nListen); GET(651, nNext); XexGetProcedureAddress(xam, 73, (void**)&nAddress); XexGetProcedureAddress(xam, 105, (void**)&nStatus); return true;
}
static bool in(SOCKET s, const fd_set& f) { for (u_int i = 0; i < f.fd_count; i++) if (f.fd_array[i] == s) return true; return false; }
static void nap(int ms) { LARGE_INTEGER t; t.QuadPart = -10000i64 * ms; KeDelayExecutionThread(0, FALSE, &t); }
// The C runtime is never set up in here (the entry point is DllMain), so nothing of it may be used that needs a thread's data or the heap. sprintf and its family do, for errno: that brought the console down. build.ps1 looks for it.
// Our own: %s %d %u %x %X with 0 and a width, and %%. Always ends the text; gives its length
static int print(char* to, int size, const char* f, va_list a)
{
    int n = 0; for (; *f; f++)
    {
        if (*f != '%') { if (n < size - 1) to[n++] = *f; continue; } f++; const char fill = *f == '0' ? '0' : ' '; int wide = 0; while (*f >= '0' && *f <= '9') wide = wide * 10 + *f++ - '0'; if (!*f) break;
        if (*f == 's') { const char* s = va_arg(a, const char*); if (!s) s = "(null)"; while (*s && n < size - 1) to[n++] = *s++; continue; } if (*f == '%') { if (n < size - 1) to[n++] = '%'; continue; }
        DWORD v = va_arg(a, DWORD); const bool minus = *f == 'd' && (LONG)v < 0; if (minus) v = 0 - v; const DWORD base = *f == 'x' || *f == 'X' ? 16 : 10; const char* digits = *f == 'x' ? "0123456789abcdef" : "0123456789ABCDEF"; char d[12]; int k = 0; do d[k++] = digits[v % base]; while (v /= base);
        if (minus && n < size - 1) to[n++] = '-'; for (int i = k + minus; i < wide; i++) if (n < size - 1) to[n++] = fill; while (k) { const char c = d[--k]; if (n < size - 1) to[n++] = c; }
    }
    to[n] = 0; return n;
}
static int print(char* to, int size, const char* f, ...) { va_list a; va_start(a, f); const int n = print(to, size, f, a); va_end(a); return n; }
static char folder[200];                                                                 // "\Device\...\Jupiter", without a backslash at the end

namespace host
{
static bool up;                                                                          // the network is started
static int failed() { const int e = nError(); if (e == WSANOTINITIALISED) up = false; return e; }
// No select() that waits: when a program starts, the console takes its network down and up again, and a select() waiting at that moment never returns, whatever its time limit (seen on the console). So: look, sleep, look again.
static int reach(DWORD ip, int port, int ms)
{
    sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = (USHORT)port; a.sin_addr.s_addr = ip;
    const SOCKET s = nSocket(SYSTEM, AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) { failed(); return -1; } BOOL on = TRUE; u_long yes = 1; nOption(SYSTEM, s, SOL_SOCKET, 0x5801, (const char*)&on, sizeof on); nOption(SYSTEM, s, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);   // 0x5801: without the console's own encryption
    if (!nIoctl(SYSTEM, s, FIONBIO, &yes)) { nConnect(SYSTEM, s, (const sockaddr*)&a, sizeof a); const DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < (DWORD)ms && !core::stop && !core::closing) { fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e); timeval t = { 0, 0 }; const int k = nSelect(SYSTEM, 0, NULL, &w, &e, &t); if (k > 0 && in(s, w)) return (int)s; if (k) break; nap(core::nap()); } }
    nClose(SYSTEM, s); return -1;
}
int open(const char* name, int port, u32& ip)
{
    if (ip) { const int s = reach(ip, port, 500); if (s != -1) return s; ip = 0; }        // where it was last time. That it is really the right server is proven by TLS
    XNDNS* d = NULL; if (const int e = nLookup(SYSTEM, name, NULL, &d)) { if (e == WSANOTINITIALISED) up = false; return -1; } if (!d) return -1; for (const DWORD t0 = GetTickCount(); GetTickCount() - t0 < 10000 && d->iStatus == WSAEINPROGRESS && !core::stop && !core::closing;) nap(core::nap());
    const bool found = !d->iStatus && d->cina; const DWORD a = found ? d->aina[0].s_addr : 0; nRelease(SYSTEM, d); if (!found) return -1; const int s = reach(a, port, 8000); if (s != -1) ip = a; return s;
}
void close(int s) { nClose(SYSTEM, (SOCKET)s); }
int read(int s, void* to, int n) { const int k = nReceive(SYSTEM, (SOCKET)s, (char*)to, n, 0); return k > 0 ? k : k < 0 && failed() == WSAEWOULDBLOCK ? 0 : -1; }
int write(int s, const void* from, int n) { const int k = nSend(SYSTEM, (SOCKET)s, (const char*)from, n, 0); return k > 0 ? k : k < 0 && failed() == WSAEWOULDBLOCK ? 0 : -1; }
static void hear();
void wait(int s, int ms) { hear(); nap(s == -1 || ms < 30 ? ms : 30); }                    // with a socket: the caller looks itself, often enough
u32 ticks() { return GetTickCount(); }
void hurry(bool on) { static bool was; if (on != was) { was = on; SetThreadPriority(GetCurrentThread(), on ? THREAD_PRIORITY_NORMAL : THREAD_PRIORITY_BELOW_NORMAL); } }   // in Jupiter; a game always goes first
void random(void* to, int n) { XeCryptRandom((BYTE*)to, n); }
void logf(const char* format, ...);
static LONG file(HANDLE& h, const char* name, DWORD access, DWORD how) { char p[240]; print(p, sizeof p, "%s\\%s", folder, name); AnsiName a = { (USHORT)strlen(p), (USHORT)(strlen(p) + 1), p }; LinkName l = { 0, &a, 64 }; IoStatus io; return NtCreateFile(&h, access | SYNCHRONIZE, &l, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, how, 0x60); }   // how: 5 = new or over the old one, 3 = new or as it is, 1 = only an existing one; 0x60: a file, in turn
static LONG slot(HANDLE& h, int i, bool make) { char n[16]; print(n, sizeof n, "discord%d.bin", i); return file(h, n, make ? GENERIC_WRITE : GENERIC_READ, make ? 5 : 1); }
// presence.log: the steps of the start, each on the disk before the next one begins, so that after a crash the last line says where. Up to 8 KB of earlier starts stay in it. Never a token, a code or what is shown
static void put(const char* s, int n);
static bool hold; static char held[1024]; static int heldN; static DWORD heldAt;          // hold: a line on the disk takes 30 ms, too long on the way to the first activity; they wait until it is out
static void step(const char* format, ...)
{
    char s[160]; va_list a; va_start(a, format); int n = print(s, sizeof s - 2, format, a); va_end(a); logf("%s\n", s); s[n++] = '\r'; s[n++] = '\n';
    if (hold && heldN + n <= (int)sizeof held) { if (!heldN) heldAt = GetTickCount(); memcpy(held + heldN, s, n); heldN += n; return; } put(s, n);
}
static void put(const char* s, int n)
{
    if (!folder[0]) return; HANDLE h; IoStatus io = { 0, 0 }; LARGE_INTEGER at; static DWORD end; static bool begun;
    if (!begun) { begun = true; static BYTE old[8192]; at.QuadPart = 0; if (file(h, "presence.log", GENERIC_READ, 1) >= 0) { if (NtReadFile(h, NULL, NULL, NULL, &io, old, sizeof old, &at) >= 0 && io.count < sizeof old) end = io.count; NtClose(h); } }
    if (file(h, "presence.log", GENERIC_WRITE, end ? 3 : 5) < 0) return; at.QuadPart = end; if (NtWriteFile(h, NULL, NULL, NULL, &io, s, n, &at) >= 0) end += n; NtFlushBuffersFile(h, &io); NtClose(h);
}
// Before the console turns off, whoever asked for it (the button, a controller, the Guide, Jupiter), the kernel calls one function, which xam has registered (kernel 701): 0 = not yet. xam then fades the picture out, stores its settings and
// asks again. The network still works during that time, long enough for the goodbye to Discord. So we stand in front of xam's function and always give its own answer: nothing is held up. The kernel's list for power off (38) is no use, it comes when the other processors have already stopped.
typedef DWORD (*Going)(); static void (*nGoing)(Going f); static Going* place; static Going volatile before;
static DWORD going() { if (!core::closing) core::closing = GetTickCount() | 1; const Going f = before; return f ? f() : 1; }   // the kernel is in the middle of an interrupt here: no waiting, no calls
static void findPlace()                                                                  // where the kernel keeps it: read from its own three instructions, lis r11 / stw r3,x(r11) / blr. Anything else: leave it alone
{
    HANDLE kernel; const DWORD* c = NULL; if (XexGetModuleHandle("xboxkrnl.exe", &kernel) || XexGetProcedureAddress(kernel, 701, (void**)&c) || !c || c[0] >> 16 != 0x3D60 || c[1] >> 16 != 0x906B || c[2] != 0x4E800020) return;
    nGoing = (void (*)(Going))c; place = (Going*)((c[0] << 16) + (LONG)(SHORT)c[1]);
}
static void guard() { if (!place) return; const Going f = *place; if (f && f != going) { before = f; __lwsync(); nGoing(going); logf("power: in front of %x\n", (DWORD)f); } }   // xam registers its own again after it has woken up
void mark(const char* format, ...) { char s[120]; va_list a; va_start(a, format); print(s, sizeof s, format, a); va_end(a); step("%u ms: %s", GetTickCount(), s); }
// The network is used as soon as the console has an address, however far its own sign-in to LIVE is.
static void guard();
static HANDLE ear; static bool cut, live;                                                // cut: the cable is out
static void hear()
{
    guard(); if (heldN && (core::shared.status == PRESENCE_ONLINE || GetTickCount() - heldAt > 15000)) { hold = false; put(held, heldN); heldN = 0; } if (!ear) return; DWORD id; ULONG_PTR v; while (nNext(ear, 0, &id, &v))
    {
        if (id == XN_LIVE_LINK_STATE_CHANGED) { cut = !v; step("%u ms: cable %s", GetTickCount(), v ? "in" : "out"); if (v) core::fresh = true; }
        else if (id == XN_LIVE_CONNECTIONCHANGED) { step("%u ms: LIVE %08X", GetTickCount(), v); live = cut = false; if ((LONG)v >= 0 && v != XONLINE_S_LOGON_DISCONNECTED) { live = core::fresh = true; } }
    }
}
static bool real(DWORD ip) { return ip && ip >> 16 != 0xA9FE; }                          // 169.254: the console's own invention while no router has answered
static bool addressed()                                                                  // only reads. The log has what the console answered, not the address
{
    XNADDR a; memset(&a, 0, sizeof a); const DWORD how = nAddress ? nAddress(SYSTEM, &a) : 0; DWORD s[16]; memset(s, 0, sizeof s); const int e = nStatus ? nStatus(SYSTEM, s) : -1; const bool one = (how & ~XNET_GET_XNADDR_NONE) && real(a.ina.s_addr), two = !e && real(s[1]);   // s[1]: the address
    static DWORD was = ~0u; const DWORD now = how << 8 | (e != 0) << 2 | one << 1 | (int)two; if (now != was) { was = now; step("%u ms: address %d %d (%X, %d)", GetTickCount(), one, two, how, e); } return one || two;
}
bool online()
{
    hear(); if (cut) return false; if (up) return true; const DWORD t = GetTickCount();
    if (!addressed() && !live && t < 60000) return false;                                // a minute after power on: whatever it says
    XNetStartupParams p; memset(&p, 0, sizeof p); p.cfgSizeOfStruct = sizeof p; p.cfgFlags = XNET_STARTUP_BYPASS_SECURITY; WSADATA w;
    step("%u ms: XNetStartup", GetTickCount()); const int a = nNet(SYSTEM, &p); step("%u ms: %d, WSAStartup", GetTickCount(), a); const int b = nStart(SYSTEM, MAKEWORD(2, 2), &w, 2); step("%u ms: %d, network started", GetTickCount(), b); return up = true;
}
static BYTE sealed[sizeof(core::Account) + 64];                                          // the account is the largest of them. Encrypted and signed with this console's own key: of no use anywhere else
int load(int i, void* to, int size) { HANDLE h; IoStatus io = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; if (!folder[0] || slot(h, i, false) < 0) return 0; const LONG r = NtReadFile(h, NULL, NULL, NULL, &io, sealed, sizeof sealed, &at); NtClose(h); DWORD n = size; return r >= 0 && io.count == (DWORD)size + 24 && XeKeysUnObfuscate(FALSE, sealed, io.count, (BYTE*)to, &n) ? (int)n : 0; }
bool save(int i, const void* from, int size)
{
    DWORD n = sizeof sealed; if (!folder[0]) return false; const LONG x = XeKeysObfuscate(FALSE, (const BYTE*)from, size, sealed, &n); if (x < 0) { step("account: not encrypted, %08X", x); return false; } HANDLE h; IoStatus io = { 0, 0 }; LARGE_INTEGER at; at.QuadPart = 0; const LONG o = slot(h, i, true); if (o < 0) { step("account: place %d not opened, %08X", i, o); return false; }
    const LONG r = NtWriteFile(h, NULL, NULL, NULL, &io, sealed, n, &at); const DWORD wrote = io.count; const LONG f = NtFlushBuffersFile(h, &io); NtClose(h); step("account: place %d, %u bytes, %08X %08X", i, wrote, r, f); return r >= 0;
}
void title(u32& id, char* file, int size) { id = nTitle(); const char* n = ExLoadedImageName; core::copy(file, n ? n : "", size); }
void console(char* board, int boardSize, u32& kernel, char* tag, int tagSize, const char*& tier)
{
    static const char* const name[] = { "Xenon", "Zephyr", "Falcon", "Jasper", "Trinity", "Corona", "Winchester" }; const DWORD k = hardware ? *hardware >> 28 : 15; core::copy(board, k < 7 ? name[k] : "", boardSize); kernel = kernelVersion ? kernelVersion[2] : 0;   // major, minor, build
    tier = ""; tag[0] = 0; if (!nName || !nSigned) return; for (DWORD i = 0; i < 4; i++) if (nSigned(i)) { char n[XUSER_NAME_SIZE + 1]; memset(n, 0, sizeof n); if (!nName(i, n, XUSER_NAME_SIZE) && n[0]) { core::copy(tag, n, tagSize); const DWORD m = nMember ? nMember(i) & 0xFF : 0; tier = m == 3 ? "Silver" : m == 6 || m == 9 ? "Gold" : ""; return; } }
}
static char lines[4096]; static volatile long at;                                        // the last messages, for tests. Nothing is written to the debug channel or to a file
void logf(const char* format, ...) { char s[256]; va_list a; va_start(a, format); const int n = print(s, sizeof s, format, a); va_end(a); for (int i = 0; i < n; i++) { lines[at] = s[i]; at = (at + 1) % (sizeof lines - 1); } lines[at] = 0; }
}
static volatile LONG started;
static DWORD WINAPI thread(void*)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); host::step("---- %u ms: thread", GetTickCount());
    if (!imports()) { core::status(PRESENCE_OFF, "This system version is not supported"); return 0; } host::findPlace(); host::ear = nListen(XNOTIFY_LIVE, TRUE, 10); if (host::ear == INVALID_HANDLE_VALUE) host::ear = NULL; host::step("%u ms: ready%s", GetTickCount(), host::ear ? "" : ", deaf"); { char board[32], tag[32]; const char* tier; u32 kernel; host::console(board, sizeof board, kernel, tag, sizeof tag, tier); host::step("console: %s, %u, %s %s", board, kernel, tag[0] ? "somebody is signed in" : "nobody is signed in", tier); } host::hold = true; core::run(); return 0;
}
static PresenceShared* get(const char* where)                                                // where: Jupiter's folder as "\\Device\\...", counts the first time
{
    if (ExLoadedImageName) core::copy(core::mine, ExLoadedImageName, sizeof core::mine); if (InterlockedExchange(&started, 1)) return &core::shared; core::copy(folder, where, sizeof folder); core::shared.version = PRESENCE_VERSION; core::shared.size = sizeof core::shared;
    HANDLE h; DWORD id; if (ExCreateThread(&h, 0x10000, &id, NULL, thread, NULL, 2 | 1 << 28) >= 0) NtClose(h); else started = 0; return &core::shared;   // 2: a thread of the system, it outlives the program; 1 << 28: on hardware thread 4
}
// A system module cannot export functions without a list made by Microsoft's own tools. So Jupiter calls the entry point itself, with a reason the system never uses.
BOOL WINAPI DllMain(HANDLE, DWORD reason, void* p)
{
    if (reason != PRESENCE_CALL) return TRUE; PresenceCall& c = *(PresenceCall*)p; if (c.version != PRESENCE_VERSION) return FALSE; c.shared = get(c.where); c.log = host::lines; return TRUE;
}
