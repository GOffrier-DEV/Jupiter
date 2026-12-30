// What threads.cpp gives the other files on the console: see its first lines
#pragma once
#define JX_MINE(name) __int64 name[20]
extern "C" { void jx_th_gone(); /* gives back the locks and ends this thread */ void jx_th_check(); /* the same, but only after a fault and only for a thread of ours */ void jx_th_fault(); void jx_th_in_cs(CRITICAL_SECTION* c); void jx_th_out_cs(CRITICAL_SECTION* c); void jx_th_known(HANDLE h); void jx_th_forget(HANDLE h); int jx_th_alive(); void jx_th_mine(void* m, int leaves); void jx_th_until(HANDLE h); }
