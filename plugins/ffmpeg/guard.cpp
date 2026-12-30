// Faults inside FFmpeg. The console looks for a handler by walking up the stack, and it cannot read the frames of clang's functions: without this a damaged film would stop the whole console.
// So no walk is needed: elf2coff.py names jx_fault_handler as the handler of EVERY function of clang's, the first one the console asks already is ours, and it goes on where guarded() has saved the registers, as longjmp does.
// What the thread held at that moment is lost, except the locks threads.cpp knows of. A thread nobody guards, a helper of a decoder, ends: the film is given up, Jupiter goes on
#include "jupiter_plugin.h"
#include "guard.h"
struct Saved { DWORD lr, sp, cr, none; ULONGLONG r[18]; double f[18]; __vector4 v[82]; }; struct Guard { Saved s; Guard* before; DWORD code, at, address; };
extern "C" void jx_film_fault(void); static DWORD slot = TLS_OUT_OF_INDEXES; void guardStart() { if (slot == TLS_OUT_OF_INDEXES) slot = TlsAlloc(); } void guardStop() { if (slot != TLS_OUT_OF_INDEXES) TlsFree(slot); slot = TLS_OUT_OF_INDEXES; }
extern "C" __declspec(naked) int jx_save(Saved*)                             // 0; and a second time 1, after a fault. The registers a function must keep
{
    __asm {
        mflr r0
        stw r0, 0(r3)
        stw r1, 4(r3)
        mfcr r0
        stw r0, 8(r3)
        std r14, 16(r3)
        std r15, 24(r3)
        std r16, 32(r3)
        std r17, 40(r3)
        std r18, 48(r3)
        std r19, 56(r3)
        std r20, 64(r3)
        std r21, 72(r3)
        std r22, 80(r3)
        std r23, 88(r3)
        std r24, 96(r3)
        std r25, 104(r3)
        std r26, 112(r3)
        std r27, 120(r3)
        std r28, 128(r3)
        std r29, 136(r3)
        std r30, 144(r3)
        std r31, 152(r3)
        stfd fr14, 160(r3)
        stfd fr15, 168(r3)
        stfd fr16, 176(r3)
        stfd fr17, 184(r3)
        stfd fr18, 192(r3)
        stfd fr19, 200(r3)
        stfd fr20, 208(r3)
        stfd fr21, 216(r3)
        stfd fr22, 224(r3)
        stfd fr23, 232(r3)
        stfd fr24, 240(r3)
        stfd fr25, 248(r3)
        stfd fr26, 256(r3)
        stfd fr27, 264(r3)
        stfd fr28, 272(r3)
        stfd fr29, 280(r3)
        stfd fr30, 288(r3)
        stfd fr31, 296(r3)
        addi r4, r3, 304
        stvx vr14, r0, r4
        addi r4, r4, 16
        stvx vr15, r0, r4
        addi r4, r4, 16
        stvx vr16, r0, r4
        addi r4, r4, 16
        stvx vr17, r0, r4
        addi r4, r4, 16
        stvx vr18, r0, r4
        addi r4, r4, 16
        stvx vr19, r0, r4
        addi r4, r4, 16
        stvx vr20, r0, r4
        addi r4, r4, 16
        stvx vr21, r0, r4
        addi r4, r4, 16
        stvx vr22, r0, r4
        addi r4, r4, 16
        stvx vr23, r0, r4
        addi r4, r4, 16
        stvx vr24, r0, r4
        addi r4, r4, 16
        stvx vr25, r0, r4
        addi r4, r4, 16
        stvx vr26, r0, r4
        addi r4, r4, 16
        stvx vr27, r0, r4
        addi r4, r4, 16
        stvx vr28, r0, r4
        addi r4, r4, 16
        stvx vr29, r0, r4
        addi r4, r4, 16
        stvx vr30, r0, r4
        addi r4, r4, 16
        stvx vr31, r0, r4
        addi r4, r4, 16
        stvx128 vr64, r0, r4
        addi r4, r4, 16
        stvx128 vr65, r0, r4
        addi r4, r4, 16
        stvx128 vr66, r0, r4
        addi r4, r4, 16
        stvx128 vr67, r0, r4
        addi r4, r4, 16
        stvx128 vr68, r0, r4
        addi r4, r4, 16
        stvx128 vr69, r0, r4
        addi r4, r4, 16
        stvx128 vr70, r0, r4
        addi r4, r4, 16
        stvx128 vr71, r0, r4
        addi r4, r4, 16
        stvx128 vr72, r0, r4
        addi r4, r4, 16
        stvx128 vr73, r0, r4
        addi r4, r4, 16
        stvx128 vr74, r0, r4
        addi r4, r4, 16
        stvx128 vr75, r0, r4
        addi r4, r4, 16
        stvx128 vr76, r0, r4
        addi r4, r4, 16
        stvx128 vr77, r0, r4
        addi r4, r4, 16
        stvx128 vr78, r0, r4
        addi r4, r4, 16
        stvx128 vr79, r0, r4
        addi r4, r4, 16
        stvx128 vr80, r0, r4
        addi r4, r4, 16
        stvx128 vr81, r0, r4
        addi r4, r4, 16
        stvx128 vr82, r0, r4
        addi r4, r4, 16
        stvx128 vr83, r0, r4
        addi r4, r4, 16
        stvx128 vr84, r0, r4
        addi r4, r4, 16
        stvx128 vr85, r0, r4
        addi r4, r4, 16
        stvx128 vr86, r0, r4
        addi r4, r4, 16
        stvx128 vr87, r0, r4
        addi r4, r4, 16
        stvx128 vr88, r0, r4
        addi r4, r4, 16
        stvx128 vr89, r0, r4
        addi r4, r4, 16
        stvx128 vr90, r0, r4
        addi r4, r4, 16
        stvx128 vr91, r0, r4
        addi r4, r4, 16
        stvx128 vr92, r0, r4
        addi r4, r4, 16
        stvx128 vr93, r0, r4
        addi r4, r4, 16
        stvx128 vr94, r0, r4
        addi r4, r4, 16
        stvx128 vr95, r0, r4
        addi r4, r4, 16
        stvx128 vr96, r0, r4
        addi r4, r4, 16
        stvx128 vr97, r0, r4
        addi r4, r4, 16
        stvx128 vr98, r0, r4
        addi r4, r4, 16
        stvx128 vr99, r0, r4
        addi r4, r4, 16
        stvx128 vr100, r0, r4
        addi r4, r4, 16
        stvx128 vr101, r0, r4
        addi r4, r4, 16
        stvx128 vr102, r0, r4
        addi r4, r4, 16
        stvx128 vr103, r0, r4
        addi r4, r4, 16
        stvx128 vr104, r0, r4
        addi r4, r4, 16
        stvx128 vr105, r0, r4
        addi r4, r4, 16
        stvx128 vr106, r0, r4
        addi r4, r4, 16
        stvx128 vr107, r0, r4
        addi r4, r4, 16
        stvx128 vr108, r0, r4
        addi r4, r4, 16
        stvx128 vr109, r0, r4
        addi r4, r4, 16
        stvx128 vr110, r0, r4
        addi r4, r4, 16
        stvx128 vr111, r0, r4
        addi r4, r4, 16
        stvx128 vr112, r0, r4
        addi r4, r4, 16
        stvx128 vr113, r0, r4
        addi r4, r4, 16
        stvx128 vr114, r0, r4
        addi r4, r4, 16
        stvx128 vr115, r0, r4
        addi r4, r4, 16
        stvx128 vr116, r0, r4
        addi r4, r4, 16
        stvx128 vr117, r0, r4
        addi r4, r4, 16
        stvx128 vr118, r0, r4
        addi r4, r4, 16
        stvx128 vr119, r0, r4
        addi r4, r4, 16
        stvx128 vr120, r0, r4
        addi r4, r4, 16
        stvx128 vr121, r0, r4
        addi r4, r4, 16
        stvx128 vr122, r0, r4
        addi r4, r4, 16
        stvx128 vr123, r0, r4
        addi r4, r4, 16
        stvx128 vr124, r0, r4
        addi r4, r4, 16
        stvx128 vr125, r0, r4
        addi r4, r4, 16
        stvx128 vr126, r0, r4
        addi r4, r4, 16
        stvx128 vr127, r0, r4
        addi r4, r4, 16
        li r3, 0
        blr
    }
}
// Where a thread goes on after a fault, r3 = its Saved: the vector registers a function must keep, v14 to v31 and v64 to v127, then back to where jx_save was called. The rest is already in place
extern "C" __declspec(naked) void jx_back(void)
{
    __asm {
        addi r4, r3, 304
        lvx vr14, r0, r4
        addi r4, r4, 16
        lvx vr15, r0, r4
        addi r4, r4, 16
        lvx vr16, r0, r4
        addi r4, r4, 16
        lvx vr17, r0, r4
        addi r4, r4, 16
        lvx vr18, r0, r4
        addi r4, r4, 16
        lvx vr19, r0, r4
        addi r4, r4, 16
        lvx vr20, r0, r4
        addi r4, r4, 16
        lvx vr21, r0, r4
        addi r4, r4, 16
        lvx vr22, r0, r4
        addi r4, r4, 16
        lvx vr23, r0, r4
        addi r4, r4, 16
        lvx vr24, r0, r4
        addi r4, r4, 16
        lvx vr25, r0, r4
        addi r4, r4, 16
        lvx vr26, r0, r4
        addi r4, r4, 16
        lvx vr27, r0, r4
        addi r4, r4, 16
        lvx vr28, r0, r4
        addi r4, r4, 16
        lvx vr29, r0, r4
        addi r4, r4, 16
        lvx vr30, r0, r4
        addi r4, r4, 16
        lvx vr31, r0, r4
        addi r4, r4, 16
        lvx128 vr64, r0, r4
        addi r4, r4, 16
        lvx128 vr65, r0, r4
        addi r4, r4, 16
        lvx128 vr66, r0, r4
        addi r4, r4, 16
        lvx128 vr67, r0, r4
        addi r4, r4, 16
        lvx128 vr68, r0, r4
        addi r4, r4, 16
        lvx128 vr69, r0, r4
        addi r4, r4, 16
        lvx128 vr70, r0, r4
        addi r4, r4, 16
        lvx128 vr71, r0, r4
        addi r4, r4, 16
        lvx128 vr72, r0, r4
        addi r4, r4, 16
        lvx128 vr73, r0, r4
        addi r4, r4, 16
        lvx128 vr74, r0, r4
        addi r4, r4, 16
        lvx128 vr75, r0, r4
        addi r4, r4, 16
        lvx128 vr76, r0, r4
        addi r4, r4, 16
        lvx128 vr77, r0, r4
        addi r4, r4, 16
        lvx128 vr78, r0, r4
        addi r4, r4, 16
        lvx128 vr79, r0, r4
        addi r4, r4, 16
        lvx128 vr80, r0, r4
        addi r4, r4, 16
        lvx128 vr81, r0, r4
        addi r4, r4, 16
        lvx128 vr82, r0, r4
        addi r4, r4, 16
        lvx128 vr83, r0, r4
        addi r4, r4, 16
        lvx128 vr84, r0, r4
        addi r4, r4, 16
        lvx128 vr85, r0, r4
        addi r4, r4, 16
        lvx128 vr86, r0, r4
        addi r4, r4, 16
        lvx128 vr87, r0, r4
        addi r4, r4, 16
        lvx128 vr88, r0, r4
        addi r4, r4, 16
        lvx128 vr89, r0, r4
        addi r4, r4, 16
        lvx128 vr90, r0, r4
        addi r4, r4, 16
        lvx128 vr91, r0, r4
        addi r4, r4, 16
        lvx128 vr92, r0, r4
        addi r4, r4, 16
        lvx128 vr93, r0, r4
        addi r4, r4, 16
        lvx128 vr94, r0, r4
        addi r4, r4, 16
        lvx128 vr95, r0, r4
        addi r4, r4, 16
        lvx128 vr96, r0, r4
        addi r4, r4, 16
        lvx128 vr97, r0, r4
        addi r4, r4, 16
        lvx128 vr98, r0, r4
        addi r4, r4, 16
        lvx128 vr99, r0, r4
        addi r4, r4, 16
        lvx128 vr100, r0, r4
        addi r4, r4, 16
        lvx128 vr101, r0, r4
        addi r4, r4, 16
        lvx128 vr102, r0, r4
        addi r4, r4, 16
        lvx128 vr103, r0, r4
        addi r4, r4, 16
        lvx128 vr104, r0, r4
        addi r4, r4, 16
        lvx128 vr105, r0, r4
        addi r4, r4, 16
        lvx128 vr106, r0, r4
        addi r4, r4, 16
        lvx128 vr107, r0, r4
        addi r4, r4, 16
        lvx128 vr108, r0, r4
        addi r4, r4, 16
        lvx128 vr109, r0, r4
        addi r4, r4, 16
        lvx128 vr110, r0, r4
        addi r4, r4, 16
        lvx128 vr111, r0, r4
        addi r4, r4, 16
        lvx128 vr112, r0, r4
        addi r4, r4, 16
        lvx128 vr113, r0, r4
        addi r4, r4, 16
        lvx128 vr114, r0, r4
        addi r4, r4, 16
        lvx128 vr115, r0, r4
        addi r4, r4, 16
        lvx128 vr116, r0, r4
        addi r4, r4, 16
        lvx128 vr117, r0, r4
        addi r4, r4, 16
        lvx128 vr118, r0, r4
        addi r4, r4, 16
        lvx128 vr119, r0, r4
        addi r4, r4, 16
        lvx128 vr120, r0, r4
        addi r4, r4, 16
        lvx128 vr121, r0, r4
        addi r4, r4, 16
        lvx128 vr122, r0, r4
        addi r4, r4, 16
        lvx128 vr123, r0, r4
        addi r4, r4, 16
        lvx128 vr124, r0, r4
        addi r4, r4, 16
        lvx128 vr125, r0, r4
        addi r4, r4, 16
        lvx128 vr126, r0, r4
        addi r4, r4, 16
        lvx128 vr127, r0, r4
        addi r4, r4, 16
        li r3, 1
        blr
    }
}
volatile long broken; void restNow() { static volatile LONG told; if (!InterlockedExchange(&told, 1)) jupiter::toast("FFmpeg rests after a fault. Start Jupiter again to use it"); }
// For the log: where it happened and who called, six calls back. A frame lies above the one before it and keeps the return address 8 bytes below its caller's
static struct { DWORD code, at, address, lr, r[12], back[6]; } first_; static volatile LONG kept_;
static void keep(const EXCEPTION_RECORD* e, const CONTEXT* c)
{
    if (InterlockedExchange(&kept_, 1)) return; first_.code = e->ExceptionCode; first_.at = (DWORD)e->ExceptionAddress; first_.address = e->NumberParameters > 1 ? (DWORD)e->ExceptionInformation[1] : 0; first_.lr = (DWORD)c->Lr; const ULONGLONG* r = &c->Gpr3; for (int i = 0; i < 8; i++) first_.r[i] = (DWORD)r[i]; r = &c->Gpr28; for (int i = 0; i < 4; i++) first_.r[8 + i] = (DWORD)r[i];
    if (e->ExceptionCode == 0xC00000FD) return; DWORD sp = (DWORD)c->Gpr1; for (int i = 0; i < 6; i++) { if (sp & 7) return; const DWORD up = *(const DWORD*)sp; if (up <= sp || up - sp > 65536) return; first_.back[i] = *(const DWORD*)(up - 8); sp = up; }
}
static void tellFault()
{
    static volatile LONG told; if (!kept_ || InterlockedExchange(&told, 1)) return; const DWORD* r = first_.r; const DWORD* b = first_.back;
    jupiter::log("first fault: %08X at %08X, address %08X, called from %08X, then %08X %08X %08X %08X %08X %08X", first_.code, first_.at, first_.address, first_.lr, b[0], b[1], b[2], b[3], b[4], b[5]);
    jupiter::log("r3-r10 %08X %08X %08X %08X %08X %08X %08X %08X, r28-r31 %08X %08X %08X %08X", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11]);
}
extern "C" void jx_th_gone(); static void lost() { broken = 1; jupiter::log("a helper of the decoder stopped after a fault"); tellFault(); jx_film_fault(); jx_th_gone(); }
extern "C" int jx_fault_handler(EXCEPTION_RECORD* e, void*, CONTEXT* c, void*)
{
    if (e->ExceptionFlags & 6) return ExceptionContinueSearch;               // somebody else's handler was found and the stack is being cleared: nothing to do here
    keep(e, c); Guard* g = slot == TLS_OUT_OF_INDEXES ? NULL : (Guard*)TlsGetValue(slot); if (!g) { const DWORD sp = ((DWORD)c->Gpr1 - 512) & ~127; *(DWORD*)sp = 0; c->Gpr1 = sp; c->Iar = c->Lr = (DWORD)(void*)lost; return ExceptionContinueExecution; }
    g->code = e->ExceptionCode; g->at = (DWORD)e->ExceptionAddress; g->address = e->NumberParameters > 1 ? (DWORD)e->ExceptionInformation[1] : 0; c->Iar = (DWORD)(void*)jx_back; c->Lr = g->s.lr; c->Gpr1 = g->s.sp; c->Gpr3 = (DWORD)&g->s; c->Cr = g->s.cr; memcpy(&c->Gpr14, g->s.r, sizeof g->s.r); memcpy(&c->Fpr14, g->s.f, sizeof g->s.f); return ExceptionContinueExecution;
}
__declspec(noinline) static bool enter(Guard* volatile g, void (*f)(void*), void* a) { if (jx_save(&g->s)) return false; f(a); return true; }
bool guarded_(void (*f)(void*), void* a, const char* what, bool soft)
{
    Guard g; g.before = (Guard*)TlsGetValue(slot); g.code = 0; TlsSetValue(slot, &g); const bool ok = enter(&g, f, a); TlsSetValue(slot, g.before); if (!ok && !soft) broken = 1; if (!ok) jupiter::log("fault %08X at %08X, address %08X, %s", g.code, g.at, g.address, what); if (!ok) tellFault(); return ok;
}
