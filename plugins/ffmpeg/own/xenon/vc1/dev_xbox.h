// The machine under vc1gpu.cpp: Direct3D on the console. dev_pc.h has the same names for the PC
#include <xtl.h>
#include <xgraphics.h>
#include <ppcintrinsics.h>
#include "build/vc1_shaders.h"
#include "build/nothing.h"
#include "build/vc1_show_v.h"
#include "build/vc1_show_p.h"
#include "build/vc1_show_f.h"
typedef D3DVertexBuffer VB; typedef D3DTexture Tex; typedef CRITICAL_SECTION Lock; typedef DWORD Fence;
static D3DDevice* dev; static D3DVertexShader* sh[NSH]; static D3DPixelShader *psNone, *psShow, *psShowF; static D3DVertexShader* vsShow; static D3DVertexDeclaration* declShow;
static double now() { static double k; LARGE_INTEGER t; if (!k) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1000.0 / f.QuadPart; } QueryPerformanceCounter(&t); return t.QuadPart * k; }
static void vbuf(VB* v, void* p, u32 n, bool = false) { XGSetVertexBufferHeader(n, 0, D3DPOOL_DEFAULT, 0, v); XGOffsetResourceAddress(v, p); }
static void flush(const void* p, u32 n) { const char *a = (const char*)((size_t)p & ~127), *e = (const char*)p + n; for (; a < e; a += 128) __dcbst(0, a); }
static void out(const void* p, u32 n) { const char *a = (const char*)((size_t)p & ~127), *e = (const char*)p + n; for (; a < e; a += 128) __dcbf(0, (void*)a); }
static u8* pages(u32 n) { return (u8*)XPhysicalAlloc(n, MAXULONG_PTR, 0, PAGE_READWRITE | MEM_LARGE_PAGES); } static void unpages(u8* p) { XPhysicalFree(p); }
// only after a refusal: free memory, and the biggest piece pages() would give, both in KB, by trying (15 tries)
static void space(u32* avail, u32* most) { MEMORYSTATUS m; GlobalMemoryStatus(&m); *avail = m.dwAvailPhys >> 10; u32 a = 0, b = 8192; /* x 64 KB = 512 MB */ while (b - a > 1) { const u32 c = (a + b) / 2; u8* p = pages(c << 16); if (p) { unpages(p); a = c; } else b = c; } *most = a << 6; }
static u32 tiled(u32 x, u32 y, u32 w) { return XGAddress2DTiledOffset(x, y, w, 4); }
static void texture(Tex* t, u8* p, int w, int h, u32 pitch, bool whole) { UINT b = 0; XGSetTextureHeader(w, h, 1, 0, (D3DFORMAT)(6 | 1 << 8 | (whole ? 1 : 0) << 17 | 0x688 << 18), 0, 0, 0, pitch * 4, t, &b, NULL); XGOffsetBaseTextureAddress(t, p, p); }
static void bytes(Tex* t, u8* p, int h) { UINT b = 0; XGSetTextureHeader(256, h, 1, 0, (D3DFORMAT)(2 | 1 << 17), 0, 0, 0, 256, t, &b, NULL); XGOffsetBaseTextureAddress(t, p, p); }
static int fail(HRESULT h) { return FAILED(h); }
static int devInit(void* device)
{
    dev = (D3DDevice*)device; for (int i = 0; i < ARRAYSIZE(vc1_shader_at); i++) if (fail(dev->CreateVertexShader((const DWORD*)vc1_shader_code + vc1_shader_at[i][1], &sh[vc1_shader_at[i][0]])) || !sh[vc1_shader_at[i][0]]) return 1;
    static const D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    return fail(dev->CreatePixelShader(g_nothing, &psNone)) || fail(dev->CreatePixelShader(vc1_show_p, &psShow)) || fail(dev->CreatePixelShader(vc1_show_f, &psShowF)) || fail(dev->CreateVertexShader(vc1_show_v, &vsShow)) || fail(dev->CreateVertexDeclaration(el, &declShow));
}
static void devExit() { if (!dev) return; dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); for (int i = 0; i < NSH; i++) if (sh[i]) sh[i]->Release(), sh[i] = NULL; if (psNone) psNone->Release(); if (psShow) psShow->Release(); if (psShowF) psShowF->Release(); if (vsShow) vsShow->Release(); if (declShow) declShow->Release(); psNone = psShow = psShowF = NULL; vsShow = NULL; declShow = NULL; dev = NULL; }
static int pending(Fence f) { return f && dev->IsFencePending(f); } static Fence fence() { return dev->InsertFence(); }
static void stale(void* p, u32 n) { dev->InvalidateGpuCache(p, n, 0); }        // the CPU has written there
static void stateOn() { dev->SetShaderGPRAllocation(0, 112, 16); dev->SetVertexDeclaration(NULL); dev->SetPixelShader(psNone); for (int i = 0; i < 3; i++) { dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(D3DVERTEXTEXTURESAMPLER0 + i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); } }
static void stateOff() { for (int i = 0; i < 3; i++) { dev->SetStreamSource(i, NULL, 0, 4); dev->SetTexture(D3DVERTEXTEXTURESAMPLER0 + i, NULL); } dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetShaderGPRAllocation(0, 0, 0); }
static void src(int s, VB* v) { dev->SetStreamSource(s, v, 0, 4); } static void tex(int s, Tex* t) { dev->SetTexture(D3DVERTEXTEXTURESAMPLER0 + s, t); }
static void cons(u32 r, const float* v, u32 n) { dev->SetVertexShaderConstantF(r, v, n); }
static void draw(int s, u32 first, u32 n) { dev->SetVertexShader(sh[s]); dev->DrawVertices(D3DPT_POINTLIST, first, n); }
// export target in constant r: kind 0 picture, 4 bytes per element; 1 picture, 8 bytes per element; 2 residual
static void target(int r, u8* p, u32 el, int kind) { GPU_MEMEXPORT_STREAM_CONSTANT c; GPU_SET_MEMEXPORT_STREAM_CONSTANT(&c, p, kind == 1 ? el / 2 : el, SURFACESWAP_LOW_RED, kind == 2 ? GPUSURFACENUMBER_SINTEGER : GPUSURFACENUMBER_UINTEGER, kind ? GPUCOLORFORMAT_16_16_16_16 : GPUCOLORFORMAT_8_8_8_8, kind == 2 ? GPUENDIAN128_8IN32 : GPUENDIAN128_NONE); dev->SetVertexShaderConstantF(r, (float*)&c, 1); }
static void open(int k, VB* v) { dev->BeginExport(k, v, D3DBEGINEXPORT_VERTEXSHADER); } static void openEmpty(int k, VB* v) { dev->BeginExport(k, v, 0); } static void shut(int k, VB* v, bool full) { dev->EndExport(k, v, full ? 0 : D3DENDEXPORT_NOT_DONE_EXPORTING); }
static void lockMake(Lock* l) { InitializeCriticalSection(l); } static void lockDrop(Lock* l) { DeleteCriticalSection(l); } static void nap() { Sleep(1); } static u32 ticks() { return GetTickCount(); }
static int claim(volatile LONG* v) { return !InterlockedCompareExchange(v, 1, 0); } static void unclaim(volatile LONG* v) { InterlockedExchange(v, 0); } static void order() { __lwsync(); } static void orderAll() { __sync(); }
#define AHEAD(n, p) __dcbt(n, p)
#define TEXEL(p) (*(const u32*)(p)) /* line 0 in the highest byte */
