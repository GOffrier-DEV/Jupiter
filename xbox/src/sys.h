// Access to system functions the public SDK does not declare. XAM exports are looked up by ordinal at run time, so a missing one is a null pointer, not a failed launch.
#pragma once
#define JUPITER_VERSION "1.2"
extern "C" { DWORD WINAPI XexGetModuleHandle(const char* name, HANDLE* module); DWORD WINAPI XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address); }
namespace sys
{
static void* proc(const char* module, DWORD ordinal) { HANDLE h = NULL; void* p = NULL; if (XexGetModuleHandle(module, &h) || XexGetProcedureAddress(h, ordinal, &p)) return NULL; return p; }
// XAM(2204, DWORD, (DWORD user, DWORD flags)) name = ...;  then test for NULL before calling.
#define XAM_PROC(ordinal, ret, args, name) typedef ret (WINAPI* name##_t) args; static name##_t name = (name##_t)sys::proc("xam.xex", ordinal)
#define KRNL_PROC(ordinal, ret, args, name) typedef ret (WINAPI* name##_t) args; static name##_t name = (name##_t)sys::proc("xboxkrnl.exe", ordinal)
static void logf(const char* format, ...) { char s[512]; va_list a; va_start(a, format); _vsnprintf_s(s, sizeof s, _TRUNCATE, format, a); va_end(a); OutputDebugStringA(s); }
// While a film runs everything else waits: the worker does only what the film needs, searches stand still where they are, the interface's sound engine stops. The FTP server goes on, it belongs to the user
static volatile LONG resting; static void rest() { while (resting) Sleep(100); }         // rest(): for threads with long work, at a place where they hold nothing others need
// Wide text to the interface's character set: Latin-1 with the Windows punctuation in 128..159 (curly quotes, dashes, ellipsis, trade mark), which the font has. What it lacks becomes '?'
static const WCHAR kHigh[32] = { 0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0, 0, 0x2C6, 0, 0, 0x2039, 0x152, 0, 0, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0, 0x203A, 0x153, 0, 0, 0 };
static char latin(WCHAR c) { if (c < 128 || (c > 159 && c < 256)) return (char)c; if (c == 0x2010 || c == 0x2011 || c == 0x2212) return '-'; for (int i = 0; i < 32; i++) if (c == kHigh[i] && c) return (char)(128 + i); return '?'; }
static void narrow(char* to, int cap, const WCHAR* from) { int n = 0; for (; from && *from && n + 1 < cap; from++) to[n++] = latin(*from); to[n] = 0; }
static void widen(WCHAR* to, int cap, const char* from) { int n = 0; for (; from && *from && n + 1 < cap; from++) { const BYTE b = (BYTE)*from; to[n++] = b >= 128 && b < 160 && kHigh[b - 128] ? kHigh[b - 128] : b; } to[n] = 0; }
}
