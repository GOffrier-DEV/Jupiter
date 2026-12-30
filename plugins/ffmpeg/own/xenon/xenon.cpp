// The console's side of xenon.h. Compiled by the SDK's compiler, once per program; the pixel routines are m2/ and wmv/
#include <xtl.h>
#include <stdlib.h>
#include "xenon.h"
#include "h264/threads.h"
int jx_os_shift = 0; int jx_os_short = 0; int jx_m2_new = 1;
// ---- clock and picture memory
static double perMs; double jx_os_now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * perMs; } void jx_os_yield() { jx_th_check(); Sleep(1); }
static struct { unsigned char *base, *raw; unsigned size; bool used; } pool[40]; static CRITICAL_SECTION desk;      // pieces of any size: a film may change its size, or follow another one
unsigned char* jx_os_take(unsigned n)
{
    EnterCriticalSection(&desk); int k = -1; for (int i = 0; i < 40; i++) if (!pool[i].used && (pool[i].size == n + 2 * jx_os_shift || (k < 0 && !pool[i].raw))) { k = i; if (pool[i].raw) break; } if (k < 0 || !pool[k].raw) for (int i = 0; i < 40; i++) if (!pool[i].used && pool[i].raw) { XPhysicalFree(pool[i].raw); pool[i].raw = NULL; pool[i].size = 0; if (k < 0) k = i; }
    if (k >= 0 && !pool[k].raw && (pool[k].raw = (unsigned char*)XPhysicalAlloc(n + 2 * jx_os_shift, MAXULONG_PTR, jx_os_shift ? 131072 : 0, PAGE_READWRITE | MEM_LARGE_PAGES))) { pool[k].size = n + 2 * jx_os_shift; pool[k].base = pool[k].raw + k % 3 * jx_os_shift; }
    unsigned char* p = NULL; if (k >= 0 && pool[k].raw) { pool[k].used = true; p = pool[k].base; } else jx_os_short = 1; LeaveCriticalSection(&desk); return p;
}
void jx_os_give(unsigned char* p) { EnterCriticalSection(&desk); for (int i = 0; i < 40; i++) if (pool[i].used && pool[i].base == p) { pool[i].used = false; break; } LeaveCriticalSection(&desk); }
int jx_os_drop() { int left = 0; EnterCriticalSection(&desk); for (int i = 0; i < 40; i++) if (pool[i].used) left++; else if (pool[i].raw) { XPhysicalFree(pool[i].raw); pool[i].raw = NULL; pool[i].size = 0; } LeaveCriticalSection(&desk); return !left; }
void jx_os_wreck() { for (int i = 0; i < 40; i++) { if (pool[i].raw) XPhysicalFree(pool[i].raw); pool[i].raw = pool[i].base = NULL; pool[i].size = 0; pool[i].used = false; } }      // after a fault, when no thread and no GPU reads the pictures any more: all of them, whoever held them
void jx_os_flush(const unsigned char* p, int n) { const unsigned char* e = p + n; for (p = (const unsigned char*)((DWORD)p & ~127); p < e; p += 128) __dcbst(0, p); }
// ---- the pipeline's lock and workers
extern "C" void jx_os_places(int pooled); void th_end(); extern "C" void jxh_stop(); void th_setup(const int* on, int n, int pooled);                             // threads.cpp: FFmpeg's mutexes, conditions and threads, for all decoders
static CRITICAL_SECTION door; static HANDLE bell[16]; static bool asleep[16], taken[16]; static const char on[] = { 2, 4, 1, 5, 3 };
void jx_os_lock() { jx_th_in_cs(&door); } void jx_os_unlock() { jx_th_out_cs(&door); }
// A bell belongs to its sleeper until that one has the lock again, not only until it is rung: before, a thread woken but not yet at its bell could lose the ring to the next sleeper on the same bell, and slept for ever
void jx_os_sleep() { int i = 0; while (taken[i]) i++; taken[i] = asleep[i] = true; jx_th_out_cs(&door); jx_th_until(bell[i]); jx_th_in_cs(&door); taken[i] = false; }
void jx_os_wake() { for (int i = 0; i < 16; i++) if (asleep[i]) { asleep[i] = false; SetEvent(bell[i]); } }
struct Start { void (*f)(void*); void* a; }; static DWORD WINAPI begin(void* p) { const Start b = *(Start*)p; free(p); JX_MINE(m); jx_th_mine(m, 1); b.f(b.a); return 0; }
void* jx_os_thread(void (*f)(void*), void* a, int n) { Start* b = (Start*)malloc(sizeof *b); if (!b) return NULL; b->f = f; b->a = a; HANDLE t = CreateThread(NULL, 256 * 1024, begin, b, CREATE_SUSPENDED, NULL); if (!t) { free(b); return NULL; } jx_th_known(t); XSetThreadProcessor(t, on[n % 5]); ResumeThread(t); return t; }
void jx_os_join(void* t) { jx_th_until(t); jx_th_forget(t); CloseHandle(t); }
// ---- pieces of work for several hardware threads, taken one by one, so a slow one holds up only its own thread
typedef void (*Fn)(void*, int); static struct { Fn f; void* p; volatile LONG next, left; int n; HANDLE go, end; } job; static HANDLE helper[4]; static volatile bool over;
static void take() { int i; while ((i = InterlockedIncrement(&job.next) - 1) < job.n) job.f(job.p, i); }
static DWORD WINAPI help(void*) { JX_MINE(m); jx_th_mine(m, 1); for (;;) { jx_th_until(job.go); __lwsync(); if (over) return 0; take(); __lwsync(); if (!InterlockedDecrement(&job.left)) SetEvent(job.end); } }
void jx_os_spread(Fn f, void* p, int n, int threads) { const int h = min(min(threads, n), 5) - 1; if (h < 1) { for (int i = 0; i < n; i++) f(p, i); return; } job.f = f; job.p = p; job.n = n; job.next = 0; job.left = h; __lwsync(); ReleaseSemaphore(job.go, h, NULL); take(); jx_th_until(job.end); __lwsync(); }
void jx_os_start()
{
    if (perMs) return; LARGE_INTEGER f; QueryPerformanceFrequency(&f); perMs = 1000.0 / f.QuadPart; InitializeCriticalSection(&door); InitializeCriticalSection(&desk); jx_os_places(0); for (int i = 0; i < 16; i++) bell[i] = CreateEvent(NULL, FALSE, FALSE, NULL);
    job.go = CreateSemaphore(NULL, 0, 8, NULL); job.end = CreateEvent(NULL, FALSE, FALSE, NULL); static const int with[] = { 4, 1, 3, 5 };      // the caller is on 2
    for (int i = 0; i < 4; i++) { HANDLE t = CreateThread(NULL, 512 * 1024, help, NULL, CREATE_SUSPENDED, NULL); if (!t) continue; jx_th_known(t); XSetThreadProcessor(t, with[i]); helper[i] = t; ResumeThread(t); }
}
// everything that jx_os_start made goes away; start may be called again afterwards. No film may be open
void jx_os_stop()
{
    if (!perMs) return; over = true; __lwsync(); ReleaseSemaphore(job.go, 4, NULL); for (int i = 0; i < 4; i++) if (helper[i]) { WaitForSingleObject(helper[i], INFINITE); jx_th_forget(helper[i]); CloseHandle(helper[i]); helper[i] = NULL; } CloseHandle(job.go); CloseHandle(job.end);
    for (int i = 0; i < 16; i++) { CloseHandle(bell[i]); asleep[i] = taken[i] = false; } jx_os_drop(); DeleteCriticalSection(&desk); DeleteCriticalSection(&door); jxh_stop(); th_end(); over = false; perMs = 0;
}
// The hardware threads for FFmpeg's threads. pooled: more threads than places, and the oldest picture goes first (h264/threads.cpp)
extern "C" void jx_os_places(int pooled) { static const int all[] = { 2, 4, 1, 3, 5 }; th_setup(all, 5, pooled); }
