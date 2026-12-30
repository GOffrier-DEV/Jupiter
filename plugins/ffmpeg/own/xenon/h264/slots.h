#define JX_GPU_FIELDS 1                 // set by merge/patch.py: the GPU library does field pictures (8 bit) and 10 bit frames. No compiler switch needed
#define JX_GPU_MBAFF 1                  // and 8 bit MBAFF frames
// Between FFmpeg's picture threads and the GPU library: tickets in decoding order, slots, one submitting thread. Include once.
//   setup (decoding order, FFmpeg's setup part)  -> slot and ticket         begin (waits for its turn and for a free job) -> rows -> end, on the picture's own thread
//   js_submit_loop: the only place that calls Direct3D; submits in decoding order, a picture whose slot is still on the screen waits here
#include "h264gpu.h"      /* of the library that is linked: the build gives its folder */
#include "handle.h"
struct JxPic { void* ticket; int part, next; H264Head* head; H264Slice* slices; H264Mb* mbs; H264Fine* fines; void* field_weights; void* job; int fine_count, active, solo, failed, width, height, poc, deep, field, mbaff, total, started, wrote, refused; int ref_poc[16][2][JX_MAX_REFS]; };   // = jxrec.h
extern "C" { void jx_th_out(); void jx_th_in(); }
enum { TICKETS = 256, T_FREE = 0, T_SETUP, T_BEGUN, T_READY, T_DROPPED };
struct Ticket { int seq, chunks; volatile int waits; /* its thread waits for: 1 its turn, 2 a job, 3 memory for lists */ volatile LONG state; JxHandle* h; H264Job* job; };
static volatile int flushing; static volatile LONG ended; /* tickets with smaller numbers were set up before the end of the file */ static volatile LONG stale; /* tickets with smaller numbers were set up before a jump: nobody wants their pictures */ enum { ALL_STALE = 0x7fffffff }; static CRITICAL_SECTION desk; static HANDLE wake; static H264Gpu* gpu; static Ticket ring[TICKETS]; static JxHandle* owner[32]; static int nSlots, nLists, plenty; static int mbW, mbH, theDepth, fieldsToo; static volatile LONG chunksOut, aborting; static volatile LONG set, turns, beginNext, submitNext, ending; static LONG noSlot, dropped, handles; static int firstError, lostInRow; static volatile LONG troubled;
static double msNoRecords, msNoSlot, msSubmit, msSubmitMost, msTurn, msJob, msLists, msRows, msMerge; static double js_now() { static double k; LARGE_INTEGER t; if (!k) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1000.0 / f.QuadPart; } QueryPerformanceCounter(&t); return t.QuadPart * k; }
static void js_open(H264Gpu* g, int slots, int jobs, int lists, int w, int h, int depth = 8, int fields = 0)
{
    theDepth = depth; fieldsToo = fields; stale = ended = 0;
    if (!wake) { InitializeCriticalSection(&desk); wake = CreateEvent(NULL, FALSE, FALSE, NULL); } memset(ring, 0, sizeof ring); memset(owner, 0, sizeof owner); set = turns = beginNext = submitNext = ending = chunksOut = 0; noSlot = dropped = firstError = lostInRow = troubled = 0; msNoRecords = msNoSlot = msSubmit = msSubmitMost = msTurn = msJob = msLists = msRows = msMerge = 0;
    nSlots = slots; nLists = lists; mbW = w; mbH = h; plenty = jobs * (w * h * 8 / JX_CHUNK_CELLS + 1); /* see h264gpu_open: beyond this the pool of cells may become short */ __lwsync(); gpu = g;
}
extern "C" {
JxHandle* jxh_new() { JxHandle* h = (JxHandle*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *h); if (h) { h->slot = -1; h->refs = 1; h->seq = -1; InterlockedIncrement(&handles); } return h; }
void jxh_ref(JxHandle* h) { InterlockedIncrement((volatile LONG*)&h->refs); } void jxh_unref(JxHandle* h) { if (h && !InterlockedDecrement((volatile LONG*)&h->refs)) { InterlockedDecrement(&handles); HeapFree(GetProcessHeap(), 0, h); } }
void jxh_shown(JxHandle* h) { __lwsync(); h->show = 0; SetEvent(wake); }
int jxh_lost(int how) { if (aborting) return 0; if (how == 2) { troubled = 2; return 1; } EnterCriticalSection(&desk); lostInRow = how ? lostInRow + 1 : 0; const int bad = lostInRow >= JX_LOST; if (bad && !troubled) troubled = 1; LeaveCriticalSection(&desk); return bad; }
int jxh_fits(int w, int h, int depth, int field) { return gpu && w == mbW && h == mbH && depth == theDepth && (!field || fieldsToo); }
void* jxh_setup(JxHandle* cur, JxHandle* const* live, int n, JxHandle* out)
{
    int i, k, best = -1, score = 0; EnterCriticalSection(&desk); if (out) { out->show = 1; out->turn = ++turns; }
    const bool second = cur->slot >= 0; if (second) best = cur->slot; else for (i = 0; i < nSlots; i++) { JxHandle* o = owner[i]; int s = 0; if (o) { for (k = 0; k < n && live[k] != o; k++) {} o->live = k < n; if (o->live) continue; for (JxHandle* x = o; x; x = (JxHandle*)x->before) if (x->show && s < 1 + x->turn) s = 1 + x->turn; /* also an owner whose picture has not replaced it yet: after a jump that one may be on the screen */ } if (best < 0 || s < score) { best = i; score = s; } }
    if (best < 0) { noSlot++; LeaveCriticalSection(&desk); return NULL; }
    Ticket* t = &ring[set % TICKETS]; if (t->state) { firstError = 100; LeaveCriticalSection(&desk); return NULL; } if (!second) { cur->before = owner[best]; cur->slot = best; cur->live = 1; cur->seq = set; owner[best] = cur; jxh_ref(cur); } cur->tickets++; t->seq = set; t->h = cur; jxh_ref(cur); t->job = NULL; t->chunks = 0; t->state = T_SETUP; __lwsync(); set++; LeaveCriticalSection(&desk); return t;
}
void jxh_drop(void* v) { Ticket* t = (Ticket*)v; InterlockedIncrement(&dropped); __lwsync(); t->state = T_DROPPED; SetEvent(wake); }
int jxr_begin(JxPic* p)
{
    Ticket* t = (Ticket*)p->ticket; const double a = js_now(); t->waits = 1; jx_th_out(); for (;;) { EnterCriticalSection(&desk); if (beginNext < submitNext) beginNext = submitNext; /* dropped before it began, and the display thread was faster */ while (beginNext < set && ring[beginNext % TICKETS].seq == beginNext && ring[beginNext % TICKETS].state == T_DROPPED) beginNext++; const bool mine = beginNext >= t->seq; LeaveCriticalSection(&desk); if (mine || aborting) break; Sleep(1); } if (aborting) { jx_th_in(); return -1; }
    const double b = js_now(); H264Write w; t->waits = 2; H264Job* j = h264gpu_begin(gpu, &w); t->waits = 0; const double c = js_now(); EnterCriticalSection(&desk); msTurn += b - a; msJob += c - b; if (j && beginNext == t->seq) beginNext++; if (!j && !firstError) firstError = 400 + h264gpu_state(gpu); LeaveCriticalSection(&desk); jx_th_in(); if (!j) return -1; /* the GPU hangs, or the film ends */ t->job = j; t->state = T_BEGUN; p->job = j; p->head = w.head; p->slices = w.slices; p->mbs = w.mbs; p->fines = w.fines;
#ifdef JX_GPU_FIELDS
    p->field_weights = w.fields;
#else
    p->field_weights = NULL;
#endif
    return 0;
}
// The library lets later pictures wait when memory is short. A thread that waits must not keep its place (hardware thread) in the pool: the oldest picture may be waiting for exactly that place
H264Cell* jxr_chunk(JxPic* p, h264_u32* first) { Ticket* t = (Ticket*)p->ticket; const bool tight = chunksOut >= plenty; if (tight) jx_th_out(); H264Cell* c = h264gpu_chunk(t->job, first); if (tight) jx_th_in(); if (c) { t->chunks++; InterlockedIncrement(&chunksOut); } return c; }
static void js_lists(Ticket* t) { if (t->seq - submitNext < nLists) return; const double a = js_now(); t->waits = 3; jx_th_out(); while (t->seq - submitNext >= nLists && !aborting && h264gpu_state(gpu) == H264GPU_OK) Sleep(1); jx_th_in(); t->waits = 0; msLists += js_now() - a; }   // later waits inside the library are only for the GPU
static void js_rows(JxPic* p, int row) { int a, b; for (; p->part < h264gpu_parts(gpu); p->part++) {
#ifdef JX_GPU_FIELDS
        h264gpu_job_rows((H264Job*)p->job, p->part, &a, &b);
#else
        h264gpu_part_rows(gpu, p->part, &a, &b);
#endif
        if (b - 1 > row) break; h264gpu_rows((H264Job*)p->job, p->part); } }
void jxr_row(JxPic* p, int row) { if (((Ticket*)p->ticket)->seq - submitNext < nLists) js_rows(p, row); }      // no list memory for this picture yet: parse on, the lists follow at the end (waiting here cost a third of the speed with five threads)
void jxr_end(JxPic* p)
{
    Ticket* t = (Ticket*)p->ticket; H264Job* const j = t->job; p->ticket = NULL; if (!p->failed) { js_lists(t); if (!aborting) js_rows(p, 1 << 20); } int e = aborting ? 300 : p->failed ? 200 : h264gpu_prepare(j); if (e && !firstError) firstError = e;
    EnterCriticalSection(&desk); if (!e && !aborting) { __lwsync(); t->state = T_READY; } else e = 1; LeaveCriticalSection(&desk); if (e) { p->failed = 1; t->job = NULL; h264gpu_cancel(j); jxh_drop(t); } else SetEvent(wake);
}
}
// The end of a film: every wait for the display thread gives up, what lies ready is thrown away. On the display thread
static void js_abort() { aborting = 1; if (!wake) return; for (int i = 0; !TryEnterCriticalSection(&desk); i++) { if (i > 300) return; Sleep(1); }      /* a thread that a fault has stopped may hold it for ever */ if (gpu) h264gpu_stop(gpu); for (int i = 0; i < TICKETS; i++) if (ring[i].state == T_READY) { H264Job* j = ring[i].job; ring[i].job = NULL; ring[i].state = T_DROPPED; dropped++; h264gpu_cancel(j); } LeaveCriticalSection(&desk); }
// After a jump, on the display thread: the oldest ticket from before it goes away unseen, true if one did. It must not wait for its slot: the last picture may still be on the screen, until a new one
// comes, and the new one stands behind this ticket. The slot goes back to the picture before, so that nobody paints over what is on the screen
static bool js_old()
{
    if (!(stale | ended) || !TryEnterCriticalSection(&desk)) return false; bool did = false; Ticket* t = &ring[submitNext % TICKETS]; const JxHandle* last;
    if (submitNext < set && t->seq == submitNext && (t->state == T_READY || t->state == T_DROPPED) && (submitNext < stale || (submitNext < ended && !t->h->show && (last = (const JxHandle*)t->h->before) != NULL && last->show == 2)))      /* after the end of the file only one that the program gave back unseen and that waits for the picture on the screen */
    {
        JxHandle *const h = t->h, *const b = (JxHandle*)h->before; if (t->state == T_READY) { H264Job* j = t->job; h264gpu_cancel(j); InterlockedIncrement(&dropped); } t->job = NULL;
        if (b) { h->before = NULL; bool back = false; if (owner[h->slot] == h) { owner[h->slot] = b; back = true; } else for (int k = submitNext + 1; k < set && !back; k++) { JxHandle* x = ring[k % TICKETS].h; if (x && x->before == h) { x->before = b; back = true; } } jxh_unref(back ? h : b); }
        t->h = NULL; __lwsync(); h->done++; jxh_unref(h); __lwsync(); t->state = T_FREE; if (submitNext >= 4) InterlockedExchangeAdd(&chunksOut, -ring[(submitNext - 4) % TICKETS].chunks); __lwsync(); submitNext++; did = true;
    }
    LeaveCriticalSection(&desk); return did;
}
// On the thread that owns the Direct3D device. One step: true if a picture went to the GPU (or was dropped). The player calls it between its frames
static bool js_submit_one(double* why)
{
    Ticket* t = &ring[submitNext % TICKETS]; if (submitNext >= set || t->seq != submitNext || (t->state != T_READY && t->state != T_DROPPED)) { *why = 1; return false; } __lwsync(); JxHandle* b = (JxHandle*)t->h->before; if (b && (b->show == 2 || (b->show && !flushing && b->seq >= stale && b->seq >= ended))) { *why = 2; return false; }
    if (b) { if (!TryEnterCriticalSection(&desk)) { *why = 2; return false; } t->h->before = NULL; LeaveCriticalSection(&desk); jxh_unref(b); } int how = 0; /* jxh_setup may be looking along the owners */ if (t->state == T_READY) { const double a = js_now(); const int e = h264gpu_submit(t->job); if (e) { if (!firstError) firstError = 1000 + e; if (e == H264GPU_HANG || e == H264GPU_STOPPED || e == H264GPU_BUSY) h264gpu_cancel(t->job); /* after the other errors it is cancelled already */ InterlockedIncrement(&dropped); } else { how = 1; H264GpuCost k; h264gpu_cost(gpu, &k); msRows += k.rows; msMerge += k.merge; } const double m = js_now() - a; msSubmit += m; if (m > msSubmitMost) msSubmitMost = m; }
    t->h->good += how; __lwsync(); t->h->done++; jxh_unref(t->h); t->h = NULL; __lwsync(); t->state = T_FREE; if (submitNext >= 4) InterlockedExchangeAdd(&chunksOut, -ring[(submitNext - 4) % TICKETS].chunks); __lwsync(); submitNext++; return true;
}
static void js_submit_loop() { double last = js_now(); for (;;) { double why = 0; if (js_submit_one(&why)) { last = js_now(); continue; } if (ending && submitNext >= set) return; WaitForSingleObject(wake, 2); const double n = js_now(); if (why == 1) msNoRecords += n - last; else msNoSlot += n - last; last = n; } }
static void js_close() { gpu = NULL; for (int i = 0; i < TICKETS; i++) if (ring[i].state && ring[i].h) { jxh_unref((JxHandle*)ring[i].h->before); ring[i].h->before = NULL; jxh_unref(ring[i].h); ring[i].h = NULL; } for (int i = 0; i < nSlots; i++) if (owner[i]) { jxh_unref(owner[i]); owner[i] = NULL; } }
