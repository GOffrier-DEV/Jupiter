// "Neon", the console's own music visualizer, full screen: the original code, taken by the user out of the dashboard (tools\neon.mjs, Prism's lifting tool). It is only linked where that file lies; without it, and in every
// release, this file is empty. In the player: press the right stick, in the Blades look also Y. Up and down or the shoulder buttons change the effect, every other button goes back.
#pragma once
namespace neon_visual
{
static bool shown; static DWORD slotSeen; static IDirect3DTexture9* small_; static bool smallReady; enum { SMALL_W = 640, SMALL_H = 480 };   // 4:3 like the 320x240 of the original, which stretches it into its field   // slotSeen: when the player last wanted the small one, small_: its picture
#ifdef JUPITER_NEON
extern "C"
{
    HRESULT neon_92891BC8(void** neon, const void* modules, unsigned size, int textures, IDirect3DTexture9** texture); void neon_92891CC0(void* neon);                       // make, free
    HRESULT neon_92892490(void* neon, IDirect3DDevice9* device, int width, int height, float aspect, IDirect3DSurface9* target, int fullscreen); void neon_928928C0(int width, int height, int fullscreen);   // start, size
    void neon_92892AE8(void* neon); void neon_92891B10(void* pads); void neon_92891B38(const float* audio); void neon_92891B78(unsigned frame); void neon_92892860(IDirect3DTexture9* picture); int neon_9288FE30(); int neon_9288FEE0();   // end, pads, sound, picture number, draw (NULL: into the target), next effect, the one before
}
#include "..\neon\spectrum.h"                                                           // Prism's own analysis of the sound, for songs that do not go through the console's player
static CSkinSpectrum heard_; static IDirect3DTexture9* big_;
static void* neon; static IDirect3DTexture9* yak; static BYTE* modules; static unsigned number; static bool failed; static BYTE pads[656 + 164]; static float sound_[24];
static BYTE* file(const char* path, DWORD& n) { HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); n = 0; if (h == INVALID_HANDLE_VALUE) return NULL; const DWORD size = GetFileSize(h, NULL); BYTE* b = size && size < 4 << 20 ? (BYTE*)media_image::big(size) : NULL; if (b && (!ReadFile(h, b, size, &n, NULL) || n != size)) { media_image::toss(b); b = NULL; } CloseHandle(h); return b; }
static bool can() { return !failed; }
static bool start()
{
    if (neon) return true; if (failed) return false; failed = true; DWORD n, m; modules = file("game:\\media\\neon_modules.ox", n); BYTE* j = file("game:\\media\\neon_yak1.jpg", m); HRESULT e = modules && j ? D3DXCreateTextureFromFileInMemory(dev, j, m, &yak) : E_FAIL; media_image::toss(j);
    if (SUCCEEDED(e)) { IDirect3DTexture9* t[2] = { yak, NULL }; e = neon_92891BC8(&neon, modules, n, 2, t); } if (SUCCEEDED(e)) { dev->SetDepthStencilSurface(NULL); dev->SetRenderTarget(0, postRT); e = neon_92892490(neon, dev, outW, outH, (float)outW / outH, postRT, 1); } if (SUCCEEDED(e)) neon_928928C0(outW, outH, 1);
    sys::logf("NEON start %08X at %d x %d\n", e, outW, outH); if (FAILED(e)) { neon = NULL; return false; } failed = false; return true;
}
static void open() { if (!shown && start()) shown = true; }
static void change(int by) { if (by > 0) neon_9288FE30(); else neon_9288FEE0(); }
static void input(WORD hit)
{
    if (hit & (XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_DPAD_UP)) neon_9288FE30(); else if (hit & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_DPAD_DOWN)) neon_9288FEE0(); else if (hit) shown = false;
}
static void picture(IDirect3DTexture9* into, int w, int h)                               // one picture into a texture; what the render target had is lost
{
    static int wasW; if (wasW != w) { wasW = w; neon_928928C0(w, h, 0); }
    static short s[4096 * 2]; DWORD hz = 48000, e = 0; const bool ours = media_decoded::playing != 0; if (ours) { const int n = media_decoded::listen(s, 4096, hz); heard_.Hear(s, n, hz); memcpy(sound_, heard_.Values(), sizeof sound_); }   // 24 levels: of our own decoder, or of the console's player
    else { struct { DWORD zero; float* to; } ask = { 0, sound_ }; e = XMsgInProcessCall((HXAMAPP)0xFA, 0x70033, (UINT_PTR)&ask, 0); if (FAILED(e)) ZeroMemory(sound_, sizeof sound_); }
#ifdef TEST_NEON
    if (number % 120 == 0) sys::logf("NEON frame %u, %s %08X: %.2f %.2f %.2f %.2f, %.2f %.2f %.2f\n", number, ours ? "ours" : "console", e, sound_[4], sound_[5], sound_[6], sound_[7], sound_[16], sound_[17], sound_[18]);
#endif
    dev->SetDepthStencilSurface(NULL); dev->SetRenderTarget(0, postRT); const D3DVIEWPORT9 all = { 0, 0, outW, outH, 0, 1 }; dev->SetViewport(&all); neon_92891B10(pads); neon_92891B78(++number); neon_92891B38(sound_);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALL); dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE); dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD); dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE); dev->SetRenderState(D3DRS_STENCILENABLE, FALSE); dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_HALFPIXELOFFSET, FALSE); dev->SetRenderState(D3DRS_HIGHPRECISIONBLENDENABLE, FALSE);
    neon_92892860(into); dev->SetRenderTarget(0, postRT); dev->SetViewport(&all); dev->SetRenderState(D3DRS_VIEWPORTENABLE, TRUE); dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetStreamSource(0, NULL, 0, 0); for (DWORD i = 0; i < 4; i++) dev->SetTexture(i, NULL);
}
static void frame()                                                                      // before anything is drawn: the small one in the player of the Blades look
{
    if (shown || !slotSeen || GetTickCount() - slotSeen > 250 || !start()) return; if (!small_ && FAILED(dev->CreateTexture(SMALL_W, SMALL_H, 1, 0, D3DFMT_A8R8G8B8, 0, &small_, NULL))) { small_ = NULL; return; } picture(small_, SMALL_W, SMALL_H); smallReady = true;
}
static void draw()                                                                       // full screen, instead of the scene and the interface: made at 1280x720 like the original, so that its working space fits, then scaled
{
    if (!big_ && FAILED(dev->CreateTexture(W, H, 1, 0, D3DFMT_A8R8G8B8, 0, &big_, NULL))) { big_ = NULL; shown = false; return; } picture(big_, W, H); if (!post::psSize && FAILED(dev->CreatePixelShader(g_post_size_ps, &post::psSize))) return;
    dev->SetVertexShader(post::vs); post::bind(0, big_, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP); post::pass(post::psSize, outW, outH, NULL); dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetTexture(0, NULL);
}
#else
static bool can() { return false; } static void open() {} static void change(int) {} static void input(WORD) {} static void draw() {} static void frame() {}
#endif
}
