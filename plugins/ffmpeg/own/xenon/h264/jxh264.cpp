// jxh264.h on the console: opens and closes the GPU library on the display thread, submits there. Pictures, tickets and slots: slots.h
#include <xtl.h>
#include <stdlib.h>
#include <stdio.h>
#ifndef JX_PC
static IDirect3DDevice9* theDevice; static bool js_idle() { if (!theDevice) return true; const DWORD f = theDevice->InsertFence(), t = GetTickCount(); while (theDevice->IsFencePending(f)) { if (GetTickCount() - t > 1500) return false; Sleep(1); } return true; }
#else
struct IDirect3DDevice9; static IDirect3DDevice9* theDevice; static bool js_idle() { return true; }
#endif
#include "slots.h"
#include "jxh264.h"
void th_setup(const int* on, int n, int pooled);
static int stuck; int jxh_jobs = 16, jxh_lists = 4, jxh_cpus = 5; int jxh_on[5] = { 2, 4, 1, 3, 5 };
extern "C" {
// On the film's own thread: it takes most of a second. The drawing thread sees nothing or all of it, js_open sets `gpu` last. Closing the film ends it early (aborting)
int jxh_least = 1;      /* 1: films with field pictures (a slot is twice as big) get only as many slots as they need, 0: some more, as all others */
int jxh_want(const JxhInfo* i, int held)
{
    if (gpu) return -1; aborting = 0; while (!theDevice) { if (aborting) return -2; Sleep(5); } th_setup(jxh_on, jxh_cpus, 1);      /* the first refresh brings the device */
    // pictures: what the DPB can hold (references and pictures waiting for their turn may be the same ones, or not), the new one, and what the player holds
    // Too little memory for that: as many as the film's level needs at least (keep)
    int n = min(i->fields ? JXH_FIELD_SLOTS : 32, i->refs + i->reorder + 1 + held); const int least = i->keep ? min(n, i->keep + 1 + held) : n; if (i->fields && jxh_least) n = least; H264Open o = { i->mb_w, i->mb_h, n, jxh_jobs, i->depth, i->depth, 1, !i->fields, jxh_lists, (const volatile long*)&aborting }; int e = 0; H264Gpu* g = h264gpu_open(theDevice, &o, &e); if (!g && e == H264GPU_MEMORY && least < n && !aborting) { o.pictures = n = least; g = h264gpu_open(theDevice, &o, &e); } if (aborting) { if (g) { js_open(g, n, jxh_jobs, min(jxh_lists, jxh_jobs), i->mb_w, i->mb_h, i->depth, i->fields); aborting = 1; } return -2; }      /* with g: jxh_end closes it, on the drawing thread */
    if (g) js_open(g, n, jxh_jobs, min(jxh_lists, jxh_jobs), i->mb_w, i->mb_h, i->depth, i->fields); return e;
}
int jxh_refresh(void* device, int most) { theDevice = (IDirect3DDevice9*)device; int n = 0; double why; if (gpu && h264gpu_state(gpu) == H264GPU_HANG) return -1; if (gpu) while (js_old()) {} if (gpu) while (n < most && js_submit_one(&why)) n++; return n; }
H264Gpu* jxh_gpu(void) { return gpu; }
const char* jxh_trouble(void) { return !gpu || aborting ? NULL : h264gpu_state(gpu) == H264GPU_HANG ? "the graphics chip does not answer" : troubled == 2 ? "this kind of H.264 picture is not supported" : troubled ? "the H.264 decoder gives no pictures" : NULL; }
void jxh_abort(void) { js_abort(); }
int jxh_stuck(void) { return stuck; } int jxh_kind(void) { return troubled; } void jxh_size(int jobs) { jxh_jobs = jobs; } void jxh_memories(int n) { jxh_lists = n; }      /* kind: 2 = cannot be decoded here */
void jxh_stop(void) { if (wake && !gpu) { CloseHandle(wake); wake = NULL; DeleteCriticalSection(&desk); } }      /* no film is open any more */
void jxh_end(void) { js_abort(); H264Gpu* g = gpu; if (g) { js_close(); if (!js_idle() || h264gpu_close(g)) stuck = 1; /* also the last draw reads our memory. A GPU that hangs: nothing is given back, nobody waits */ } }
// After a fault. quit: only signs, no lock, because a thread that has stopped may hold it. wreck: when every thread of ours has ended: 1 = the GPU has finished and its memory is given back
void jxh_quit(void) { aborting = 1; if (gpu) h264gpu_stop(gpu); }
int jxh_wreck(void* device) { theDevice = (IDirect3DDevice9*)device; aborting = 1; H264Gpu* g = gpu; if (!js_idle()) { stuck = 1; return 0; } gpu = NULL; if (g && h264gpu_close(g)) { stuck = 1; return 0; } return 1; }
void jxh_given(JxHandle* h) { if (wake) { EnterCriticalSection(&desk); if (!h->turn) h->turn = ++turns; LeaveCriticalSection(&desk); } h->show = 2; }      /* the last pictures of a file come without a jxh_setup: without a turn of their own a new picture would wait for the newest of them first */
void jxh_flush(int on) { if (!wake) { flushing = on; return; } EnterCriticalSection(&desk); if (on == 2) stale = ALL_STALE; else if (on == 3) ended = set; else if (!on && stale == ALL_STALE) stale = set; flushing = on; LeaveCriticalSection(&desk); SetEvent(wake); }      /* 2: a jump, 3: after the end of the file (what the program still holds will be painted), 1: another wait for all picture threads, 0: over. During a jump nobody sets up new pictures */
// For the log when a film stands still: line 0, 1 ... of the state, 0 = no more. On the display thread, without the lock: only numbers are read
int jxh_tell(int line, char* to, int cap)
{
    if (!gpu || line < 0 || line > 9) return 0; to[0] = 0; char a[96]; static const char* const kState[] = { "free", "set up", "in work", "ready", "dropped" }; static const char* const kWaits[] = { "", ", waits for its turn", ", waits for a job", ", waits for list memory" };
    if (!line) { sprintf_s(to, cap, "H.264: tickets set up %d, next to begin %d, next to submit %d, old below %d, flushing %d, abort %d, dropped %d, without slot %d, error %d, GPU %d", (int)set, (int)beginNext, (int)submitNext, (int)stale, flushing, (int)aborting, (int)dropped, (int)noSlot, firstError, h264gpu_state(gpu)); return 1; }
    if (line <= 5) { for (int i = submitNext + (line - 1) * 4, n = 0; n < 4 && i < set; i++, n++) { const Ticket& t = ring[i % TICKETS]; const JxHandle* h = t.h; const JxHandle* b = h ? (const JxHandle*)h->before : NULL; sprintf_s(a, "%s%d %s slot %d%s", n ? " | " : "tickets: ", i, kState[t.state], h ? h->slot : -1, kWaits[t.waits & 3]); strcat_s(to, cap, a); if (b) { sprintf_s(a, " after picture %d show %d", b->seq, b->show); strcat_s(to, cap, a); } } return 1; }
    for (int i = (line - 6) * 8, n = 0; n < 8 && i < nSlots; i++, n++) { const JxHandle* h = owner[i]; if (h) sprintf_s(a, "%s%d: picture %d show %d turn %d done %d/%d%s", n ? " | " : "slots: ", i, h->seq, h->show, h->turn, h->done, h->tickets, h->live ? " ref" : ""); else sprintf_s(a, "%s%d: none", n ? " | " : "slots: ", i); strcat_s(to, cap, a); } return 1;
}
void jxh_state(JxhState* s) { s->set_up = set; s->submitted = submitNext; s->dropped = dropped; s->no_slot = noSlot; s->error = firstError; s->pictures = nSlots; s->jobs = jxh_jobs; s->submit_ms = msSubmit; s->submit_most_ms = msSubmitMost; }
}
