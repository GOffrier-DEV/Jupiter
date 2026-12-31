// Access to system functions the public SDK does not declare. XAM exports are looked up by ordinal at run time, so a missing one is a null pointer, not a failed launch.
#pragma once
#include "text.h"
#define JUPITER_VERSION "1.6.1"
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
// Wide text to the interface's text and back, see text.h
static void narrow(char* to, int cap, const WCHAR* from) { letters::fromWide(to, cap, from); }
static void widen(WCHAR* to, int cap, const char* from) { letters::toWide(to, cap, from ? from : ""); }
}
