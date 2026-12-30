// Picture memory for all our decoders on the Xenon: large pages, rows on whole cache lines, fetching ahead. SDK compiler, needs xtl.h
#pragma once
#include <ppcintrinsics.h>
namespace picmem {
enum { LINE = 128, MOST = 32 };
struct Picture { unsigned char *base, *raw; volatile LONG used; };
static Picture pool[MOST]; static DWORD each; static DWORD pages = MEM_LARGE_PAGES, shift = 0;     // 64 KB pages; 0 = 4 KB
// shift: 43648 places the pictures so that output and both references use different lines of the L1 cache (measured). 0 = all alike
inline int pitch(int w) { return (w + LINE - 1) & -LINE; }
// memory for one picture of n bytes, or NULL. All pictures of one pool have the same size; a new size needs drop() first
static unsigned char* take(DWORD n)
{
    if (each && each != n) return NULL; each = n; for (int i = 0; i < MOST; i++) if (!InterlockedCompareExchange(&pool[i].used, 1, 0)) { if (!pool[i].base && !(pool[i].raw = (unsigned char*)XPhysicalAlloc(n + 2 * shift, MAXULONG_PTR, shift ? 131072 : 0, PAGE_READWRITE | pages))) { pool[i].used = 0; return NULL; } if (!pool[i].base) pool[i].base = pool[i].raw + i % 3 * shift; return pool[i].base; } return NULL;
}
static void give(unsigned char* p) { for (int i = 0; i < MOST; i++) if (pool[i].base == p) { InterlockedExchange(&pool[i].used, 0); return; } }
static bool drop() { for (int i = 0; i < MOST; i++) if (pool[i].used) return false; for (int i = 0; i < MOST; i++) if (pool[i].base) { XPhysicalFree(pool[i].raw); pool[i].base = pool[i].raw = NULL; } each = 0; return true; }
// n whole lines, one per row, that will be overwritten completely: spares reading them from memory. p and step must be multiples of 128
inline void blank(unsigned char* p, int step, int n) { while (n--) { __dcbz128(0, p); p += step; } }
}
