// The film engine's side of the console: threads, files, sound and drawing for film_tail.c, and what Jupiter calls (JupiterFilmEngine). All Direct3D goes through Jupiter's own functions, see sdk/jupiter_d3d.h
#include "jupiter_plugin.h"
#include "jupiter_d3d.h"
#include <xgraphics.h>
#include <xaudio2.h>
#include <xdk.h>
#include <stdlib.h>
#include <math.h>
#include "wrap.h"
#include "film.h"
#include "films.h"
#include "guard.h"
#include "lace.h"
#include "threads.h"
#include "subs.h"
#include "layer.h"
#include "film_vs.h"
#include "film_ps.h"
#include "film_wide.h"
#include "film_pic.h"
extern "C" const void* jupiterD3d[]; extern "C" void jx_film_fault(void); extern "C" int jx_film_begun(void); extern "C" void jx_film_quiet(void); volatile LONG engineInUse;
// ---- time, memory, threads
extern "C" double jff_now(void) { static double k; LARGE_INTEGER t; if (!k) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1000.0 / f.QuadPart; } QueryPerformanceCounter(&t); return t.QuadPart * k; }
extern "C" void jff_sleep(int us) { jx_th_check(); Sleep(us < 1000 ? 1 : us / 1000); }
extern "C" int jx_free_mb(void) { MEMORYSTATUS m; GlobalMemoryStatus(&m); return (int)(m.dwAvailPhys >> 20); }
struct SDL_mutex { CRITICAL_SECTION c; }; struct SDL_cond { CRITICAL_SECTION c; HANDLE s; int waiting; }; struct SDL_Thread { HANDLE h; int (*f)(void*); void* p; bool letters; };
extern "C" SDL_mutex* jx_mutex(void) { SDL_mutex* m = new SDL_mutex; InitializeCriticalSection(&m->c); return m; } extern "C" void jx_mutex_free(SDL_mutex* m) { if (m) { DeleteCriticalSection(&m->c); delete m; } } extern "C" void jx_p_lock(SDL_mutex* m) { jx_th_in_cs(&m->c); } extern "C" void jx_p_unlock(SDL_mutex* m) { jx_th_out_cs(&m->c); }
extern "C" SDL_cond* jx_cond(void) { SDL_cond* c = new SDL_cond; InitializeCriticalSection(&c->c); c->s = CreateSemaphore(NULL, 0, 1000, NULL); c->waiting = 0; return c; } extern "C" void jx_cond_free(SDL_cond* c) { if (c) { CloseHandle(c->s); DeleteCriticalSection(&c->c); delete c; } }
extern "C" void jx_signal(SDL_cond* c) { EnterCriticalSection(&c->c); if (c->waiting > 0) { c->waiting--; ReleaseSemaphore(c->s, 1, NULL); } LeaveCriticalSection(&c->c); }
extern "C" int jx_wait(SDL_cond* c, SDL_mutex* m, int ms)
{
    EnterCriticalSection(&c->c); c->waiting++; LeaveCriticalSection(&c->c); jx_th_out_cs(&m->c); int r = 0; if (ms < 0) jx_th_until(c->s); else { r = WaitForSingleObject(c->s, ms) == WAIT_TIMEOUT; jx_th_check(); }
    if (r) { EnterCriticalSection(&c->c); if (c->waiting > 0) c->waiting--; else { WaitForSingleObject(c->s, 0); r = 0; } LeaveCriticalSection(&c->c); } jx_th_in_cs(&m->c); return r;      // a signal that came at the last moment is taken along
}
static DWORD WINAPI begin(void* p) { SDL_Thread* t = (SDL_Thread*)p; JX_MINE(m); jx_th_mine(m, 1); if (t->letters) { if (!guarded("the subtitles", [&] { t->f(t->p); }, true)) { jx_subs_fault(); jx_th_gone(); } return 0; } if (!guarded("a thread of the film", [&] { t->f(t->p); })) jx_film_fault(); return 0; }
// Hardware threads: 0 draws and nothing of ours may be there. The decoder is on 2 and its helpers on 1 to 5; reader, sound and the decoder of subtitles on 1, before the helpers. What draws text subtitles ("subtitles") is on 5, behind everything else; only when it is waited for it hurries. Jupiter's own threads (worker 2, scanner, covers and FTP 3) rest during a film
extern "C" SDL_Thread* jx_p_thread(int (*f)(void*), const char* name, void* p)
{
    SDL_Thread* t = new SDL_Thread; t->f = f; t->p = p; t->letters = !strcmp(name, "subtitles"); t->h = CreateThread(NULL, 512 * 1024, begin, t, CREATE_SUSPENDED, NULL); if (!t->h) { delete t; return NULL; } jx_th_known(t->h); const bool picture = !strcmp(name, "video_decoder"); XSetThreadProcessor(t->h, picture ? 2 : t->letters ? 5 : 1); if (!picture) SetThreadPriority(t->h, t->letters ? THREAD_PRIORITY_LOWEST : THREAD_PRIORITY_ABOVE_NORMAL); ResumeThread(t->h); return t;
}
extern "C" void jx_p_join(SDL_Thread* t) { if (!t) return; if (t->letters) SetThreadPriority(t->h, THREAD_PRIORITY_ABOVE_NORMAL); jx_th_until(t->h); jx_th_forget(t->h); CloseHandle(t->h); delete t; }
// ---- the file, through the same functions as the reader for the console's player
extern "C" int jx_file_read(void* f, int64_t at, void* to, int n) { FilmFile& q = *(FilmFile*)f; return seekFile(&q, at) == at ? readFile(&q, to, n) : -1; } extern "C" void jx_file_close(void* f) { FilmFile* q = (FilmFile*)f; closeFile(*q); delete q; }
// ---- sound: four buffers in turn, filled by ffplay's callback. Without a voice (tests) the same pace, and nothing is heard
static IXAudio2* audio; static IXAudio2Voice* target; static IXAudio2SourceVoice* voice; static HANDLE soundThread, freeOne; static volatile LONG soundOn; static BYTE* store; static int bytes, perSecond; static void (*pull)(void*, Uint8*, int); static void* pullFor; static int dry; enum { BUFS = 4 };        // dry: a filling came when the voice had already nothing left, which is heard
struct Ends : IXAudio2VoiceCallback { STDMETHODIMP_(void) OnVoiceProcessingPassStart(UINT32) {} STDMETHODIMP_(void) OnVoiceProcessingPassEnd() {} STDMETHODIMP_(void) OnStreamEnd() {} STDMETHODIMP_(void) OnBufferStart(void*) {} STDMETHODIMP_(void) OnBufferEnd(void*) { ReleaseSemaphore(freeOne, 1, NULL); } STDMETHODIMP_(void) OnLoopEnd(void*) {} STDMETHODIMP_(void) OnVoiceError(void*, HRESULT) {} }; static Ends ends;
static void fill(BYTE* b) { for (int i = 0; i < 8 && soundOn && !jx_film_begun(); i++) { jx_film_quiet(); Sleep(2); } if (jx_film_begun()) pull(pullFor, b, bytes); else memset(b, 0, bytes); }
static void feeding()
{
    double due = jff_now(); for (int k = 0; soundOn; k = (k + 1) % BUFS)
    {
        jx_th_check();         if (!voice) { due += bytes * 1000.0 / perSecond; const double left = due - jff_now(); if (left > 1) Sleep((DWORD)left); else if (left < -200) due = jff_now(); if (soundOn) fill(store); continue; }
        while (soundOn && WaitForSingleObject(freeOne, 100) == WAIT_TIMEOUT) jx_th_check(); if (!soundOn) break; BYTE* b = store + k * bytes; fill(b); XAUDIO2_VOICE_STATE v; voice->GetState(&v); if (!v.BuffersQueued && v.SamplesPlayed) dry++; XAUDIO2_BUFFER x; ZeroMemory(&x, sizeof x); x.AudioBytes = bytes; x.pAudioData = b; voice->SubmitSourceBuffer(&x);
    }
}
static DWORD WINAPI feed(void*) { JX_MINE(m); jx_th_mine(m, 1); if (!guarded("the sound of the film", [&] { feeding(); })) jx_film_fault(); return 0; }
extern "C" int jx_audio_open(int rate, int channels, int samples, void (*f)(void*, Uint8*, int), void* p)
{
    bytes = samples * channels * 2; perSecond = rate * channels * 2; voice = NULL; dry = 0; pull = f; pullFor = p; store = (BYTE*)XPhysicalAlloc(bytes * BUFS, MAXULONG_PTR, 0, PAGE_READWRITE); if (!store) return -1; freeOne = CreateSemaphore(NULL, BUFS, 8, NULL); if (!audio) return 0;
    WAVEFORMATEX w; ZeroMemory(&w, sizeof w); w.wFormatTag = WAVE_FORMAT_PCM; w.nChannels = (WORD)channels; w.nSamplesPerSec = rate; w.wBitsPerSample = 16; w.nBlockAlign = (WORD)(channels * 2); w.nAvgBytesPerSec = perSecond;
    XAUDIO2_SEND_DESCRIPTOR one = { 0, target }; XAUDIO2_VOICE_SENDS to = { 1, &one }; if (SUCCEEDED(audio->CreateSourceVoice(&voice, &w, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &ends, target ? &to : NULL))) return 0; voice = NULL; XPhysicalFree(store); store = NULL; CloseHandle(freeOne); freeOne = NULL; return -1;
}
extern "C" int jx_audio_start(void) { soundOn = 1; soundThread = CreateThread(NULL, 256 * 1024, feed, NULL, CREATE_SUSPENDED, NULL); if (!soundThread) { soundOn = 0; return -1; } jx_th_known(soundThread); XSetThreadProcessor(soundThread, 1); SetThreadPriority(soundThread, THREAD_PRIORITY_TIME_CRITICAL); ResumeThread(soundThread); if (voice) voice->Start(0); return 0; }
extern "C" void jx_audio_close(void) { soundOn = 0; if (soundThread) { jx_th_until(soundThread); jx_th_forget(soundThread); CloseHandle(soundThread); soundThread = NULL; } if (voice) { voice->Stop(0); voice->FlushSourceBuffers(); voice->DestroyVoice(); voice = NULL; } if (store) XPhysicalFree(store); store = NULL; if (freeOne) CloseHandle(freeOne); freeOne = NULL; }
extern "C" int jx_audio_dry(void) { return dry; }
// ---- drawing
enum { SHEET_W = 1920, SHEET_H = 1088 }; static D3DDevice* dev; static D3DVertexShader* vs; static D3DPixelShader *ps, *psWide, *psSub; static D3DVertexDeclaration* decl; static D3DTexture shown[4], sheet[2]; static BYTE* sheetAt[2]; static int turn, shownId, sheetId, sheetNow; static FilmPicture now_; static bool any, laced; static int laceTold, out, outId, outField;
static void shutScreen()                                                     // the GPU has finished with all of it: jx_film_close waited
{
    laceShut(); laced = false; if (dev) { dev->SetTexture(0, NULL); jx_subs_end(); dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetVertexDeclaration(NULL); } if (vs) vs->Release(); if (ps) ps->Release(); if (psWide) psWide->Release(); if (psSub) psSub->Release(); if (decl) decl->Release(); vs = NULL; ps = psWide = psSub = NULL; decl = NULL; for (int i = 0; i < 2; i++) { if (sheetAt[i]) XPhysicalFree(sheetAt[i]); sheetAt[i] = NULL; } dev = NULL;
}
double film_pump; static struct { DWORD fence; int n; } given[8]; static int givenAt; extern "C" void jx_gpu_given(int n) { if (!dev) return; givenAt = (givenAt + 1) & 7; given[givenAt].fence = dev->InsertFence(); given[givenAt].n = n; } extern "C" int jx_gpu_left(void) { int n = 0; if (dev) for (int i = 0; i < 8; i++) if (given[i].n) { if (dev->IsFencePending(given[i].fence)) n += given[i].n; else given[i].n = 0; } return n; }
static bool openScreen(D3DDevice* d)
{
    dev = d; givenAt = 0; ZeroMemory(given, sizeof given); any = false; shownId = sheetId = -1; turn = sheetNow = 0; const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    if (SUCCEEDED(dev->CreateVertexShader(g_film_vs, &vs)) && SUCCEEDED(dev->CreatePixelShader(g_film_ps, &ps)) && SUCCEEDED(dev->CreatePixelShader(g_film_wide, &psWide)) && SUCCEEDED(dev->CreatePixelShader(g_film_pic, &psSub)) && SUCCEEDED(dev->CreateVertexDeclaration(e, &decl))) { laceTold = out = 0; outId = -1; if (!laceOpen(dev)) jupiter::log("no memory for deinterlacing"); return true; } shutScreen(); return false;
}
// Cut to the screen first: with a corner outside it (fill mode) the GPU interpolates the place too inexactly, up to 1/100 of a sample and along the diagonal more than 1/32 (measured); with all corners inside at most 1/1000
static void quad(float x, float y, float w, float h, float u, float v)       // in pixels of the viewport
{
    D3DVIEWPORT9 p; dev->GetViewport(&p); const float x0 = max(x, 0.0f), y0 = max(y, 0.0f), x1 = min(x + w, (float)p.Width), y1 = min(y + h, (float)p.Height); if (x1 <= x0 || y1 <= y0) return;
    const float l = (x0 - .5f) / p.Width * 2 - 1, r = (x1 - .5f) / p.Width * 2 - 1, t = 1 - (y0 - .5f) / p.Height * 2, b = 1 - (y1 - .5f) / p.Height * 2, u0 = (x0 - x) * u / w, u1 = (x1 - x) * u / w, v0 = (y0 - y) * v / h, v1 = (y1 - y) * v / h, q[] = { l, t, u0, v0, r, t, u1, v0, r, b, u1, v1, l, b, u0, v1 }; dev->DrawPrimitiveUP(D3DPT_QUADLIST, 1, q, 16);
}
static void sampler(D3DTEXTUREFILTERTYPE f) { dev->SetSamplerState(0, D3DSAMP_MINFILTER, f); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, f); dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
static void samples(const FilmPicture& q, float x, float y, float w, float h)  // from the decoder's own memory: one linear texture whose row holds two rows of the picture
{
    const int rows = (q.chroma + q.ch + 1) / 2, wide = q.step * 2; const bool pair = wide > 8192; if (q.id != shownId) { shownId = q.id; turn = (turn + 1) & 3; ZeroMemory(&shown[turn], sizeof shown[0]); XGSetTextureHeaderEx(pair ? q.step : wide, rows, 1, 0, pair ? D3DFMT_LIN_A8L8 : D3DFMT_LIN_L8, 0, 0, 0, 0, wide, &shown[turn], NULL, NULL); XGOffsetResourceAddress(&shown[turn], (void*)q.y); dev->InvalidateGpuCache((void*)q.y, (wide * rows + 4095) & ~4095, 0); }
    float c[5][4] = { { 1.0f / (pair ? q.step : wide), 1.0f / rows, (float)q.step, (float)q.chroma }, { (float)q.w, (float)q.h, (float)q.cw, (float)q.ch } }; filmColours(q.matrix, q.full, &c[2]);
    dev->SetPixelShader(pair ? psWide : ps); dev->SetPixelShaderConstantF(0, c[0], 5); dev->SetTexture(0, &shown[turn]); sampler(D3DTEXF_POINT); quad(x, y, w, h, 1, 1);
}
static void subtitle(const FilmPicture& q, float x, float y, float w, float h)
{
    if (q.sid != sheetId)
    {
        const int k = sheetNow ^ 1; if (!sheetAt[k] && (sheetAt[k] = (BYTE*)XPhysicalAlloc(SHEET_W * SHEET_H * 4, MAXULONG_PTR, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE)) == NULL) return; XGSetTextureHeaderEx(SHEET_W, SHEET_H, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, 0, 0, 0, SHEET_W * 4, &sheet[k], NULL, NULL); XGOffsetResourceAddress(&sheet[k], sheetAt[k]);
        for (int r = 0; r < q.sh; r++) memcpy(sheetAt[k] + r * SHEET_W * 4, q.argb + r * q.sw * 4, q.sw * 4); dev->InvalidateGpuCache(sheetAt[k], SHEET_W * SHEET_H * 4, 0); sheetNow = k; sheetId = q.sid;
    }
    const float kx = w / q.vw, ky = h / q.vh; dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); dev->SetVertexDeclaration(decl); dev->SetVertexShader(vs); dev->SetPixelShader(psSub); dev->SetTexture(0, &sheet[sheetNow]); sampler(D3DTEXF_LINEAR); quad(x + q.sx * kx, y + q.sy * ky, q.sw * kx, q.sh * ky, (float)q.sw / SHEET_W, (float)q.sh / SHEET_H);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetTexture(0, NULL);
}
// ---- what Jupiter calls. One film at a time; the number it holds is only a sign that it has one
extern "C" int jxh_wreck(void* device); extern "C" int jx_vc1_wreck(void); extern "C" void jx_os_wreck(void); static JX_MINE(display); static bool stuck; static int one; static bool lame;                       // lame: a call from here ended in a fault; the film is only closed any more
template <class F> static void film_(F f) { if (!lame && !guarded("the film engine", f)) { lame = true; jx_film_fault(); } }
static struct { double from, last, pump, lace, draw, gap, sum[3]; int n, dropped, told; } costs;      // see costing()
static bool end(); static bool wreck();
static void track_(const FilmTrack& k, JupiterFilmTrack* t) { t->playable = k.playable; t->chosen = k.chosen; t->standard = k.standard; t->forced = k.forced; t->picture = k.picture; t->channels = k.channels; t->rate = k.rate; strcpy_s(t->language, k.language); strcpy_s(t->title, k.title); strcpy_s(t->format, k.format); t->comment = k.comment; t->impaired = k.impaired; }
static int about(void*, int kind, int n, JupiterFilmTrack* t) { static FilmTrack k; int r = 0; if (t && t->size != sizeof *t) t = NULL; film_([&] { r = jx_film_about(kind, n, t ? &k : NULL); }); if (t) track_(k, t); return r; }      // display thread; another size: another Jupiter
static int (*choose)(void*, int, const JupiterFilmTrack*, int, int); static void* chooseFor;
static int chosen(int kind, int n, int standard)                            // reader thread. Jupiter remembers what the user took last time
{
    JupiterFilmTrack* t = (JupiterFilmTrack*)calloc(n, sizeof *t); FilmTrack* k = (FilmTrack*)malloc(sizeof *k); int r = standard; if (t && k) { for (int i = 0; i < n; i++) { t[i].size = sizeof *t; jx_film_about(kind, i, k); track_(*k, &t[i]); } r = choose(chooseFor, kind, t, n, standard); jupiter::log("%s: track %d of %d to begin with, %d without a choice", kind ? "subtitles" : "sound", r + 1, n, standard + 1); } free(t); free(k); return r;
}
static void* begin(const char* path, double from, const JupiterFilmHost* h)
{
    if (broken) { restNow(); jupiter::log("there was a fault: this film goes to the console's player"); return NULL; } if (stuck || !jupiter::number("engine") || !_strnicmp(path, "http", 4)) return NULL; if (h->size < FIELD_OFFSET(JupiterFilmHost, choose) || h->d3dCount < JUPITER_D3D_COUNT) { jupiter::log("this Jupiter is too old for the film engine: films go to the console's player"); return NULL; } if (h->d3dVersion != _XDK_VER || h->deviceSize != sizeof(D3DDevice)) { jupiter::log("Jupiter was built with another SDK: films go to the console's player"); return NULL; }
    for (int i = 0; i < JUPITER_D3D_COUNT; i++) jupiterD3d[i] = h->d3d[i]; FilmFile* f = new FilmFile; if (!openFile(path, *f)) { delete f; return NULL; } if (!openScreen((D3DDevice*)h->device)) { closeFile(*f); delete f; return NULL; } audio = (IXAudio2*)h->audio; target = (IXAudio2Voice*)h->voice;
    const char* n = strrchr(path, '\\'); jupiter::log("film engine: %d MB free", jx_free_mb()); int ok = 0; lame = false; ZeroMemory(&costs, sizeof costs); jx_film_vc1 = jupiter::number("vc1"); choose = h->size >= sizeof *h ? h->choose : NULL; chooseFor = choose ? h->user : NULL; jx_film_choose = choose ? chosen : NULL; film_([&] { ok = jx_film_open(h->device, f, f->size, n ? n + 1 : path, from, h->speakers, jupiter::number("subtitles"), h->refresh); }); if (lame) { end(); restNow(); return NULL; } if (!ok) { jx_file_close(f); shutScreen(); return NULL; } jx_th_mine(display, 0); return &one;
}
// In use from the first step on: Jupiter must not unload the plugin while a film is opened, nor ever again when a film that could not be opened does not end (stuck)
static void* open(const char* path, double from, const JupiterFilmHost* h, void*) { if (InterlockedCompareExchange(&engineInUse, 1, 0)) return NULL; void* p = begin(path, from, h); if (!p && !stuck) InterlockedExchange(&engineInUse, 0); return p; }
static bool end()                                                           // true: nothing of the film is left that could touch memory
{
    const DWORD t = GetTickCount(); const int before = jx_free_mb(); int ok = 0; if (!guarded("closing the film", [&] { ok = jx_film_close(); })) { jx_film_fault(); ok = 0; guarded("closing the film", [&] { ok = jx_film_close(); }); } if (ok == 2 && !wreck()) ok = 0; jx_th_mine(NULL, 0); if (!ok) { stuck = true; jupiter::log("the film does not end (%d threads): its memory stays", jx_th_alive()); return false; }
    if (ok == 1) { shutScreen(); audio = NULL; target = NULL; } jupiter::log("film closed%s in %u ms, %d MB free, %d before", ok == 2 ? " after a fault" : "", GetTickCount() - t, jx_free_mb(), before); return true;
}
static void close(void*) { if (engineInUse && !stuck && end()) InterlockedDecrement(&engineInUse); }
// For films that lose pictures: every 2 s in which some were left out, what this side cost per refresh, the longest and the mean (ms), and what was ready
static void cost(int k, double from) { const double d = jff_now() - from; double& m = k == 0 ? costs.pump : k == 1 ? costs.lace : costs.draw; if (d > m) m = d; costs.sum[k] += d; }
static void costing()
{
    const double t = jff_now(); FilmFigures g; if (costs.last && t - costs.last > costs.gap) costs.gap = t - costs.last; costs.last = t; costs.n++; if (t - costs.from < 2000) return; ZeroMemory(&g, sizeof g); film_([&] { jx_film_figures(&g); }); const int d = g.early + g.late;
    if (d > costs.dropped && costs.from && costs.told < 40) { costs.told++; jupiter::log("%d pictures left out (%d in time, %d too late), %d refreshes, longest %.1f ms. Our turn %.1f, mean %.1f, giving to the GPU %.1f; bwdif %.1f, %.1f; drawing %.1f, %.1f. Decoding %.1f ms, worst %.1f; ready %d of %d, %.1f s read, sound - picture %.3f s", d - costs.dropped, g.early, g.late, costs.n, costs.gap, costs.pump, costs.sum[0] / costs.n, film_pump, costs.lace, costs.sum[1] / costs.n, costs.draw, costs.sum[2] / costs.n, g.ms, g.worst, g.ready, g.queue, g.ahead, g.av); }
    const int told = costs.told; ZeroMemory(&costs, sizeof costs); costs.told = told; film_pump = 0; costs.dropped = d; costs.from = costs.last = t;
}
static void refresh(void*)                                                   // "deinterlace" 0 automatic, 1 off; 2 is bob, which only the test asks for
{
    int p = 0; costing(); double t0 = jff_now(); film_([&] { jx_film_refresh(t0 / 1000); }); cost(0, t0); const int way = jupiter::number("deinterlace"); film_([&] { p = jx_film_picture(&now_, way != 1); }); any = p != 0; const bool was = laced; laced = false; t0 = jff_now(); if (any) film_([&] { laced = lacePass(now_, way == 2); }); cost(1, t0); if (any && (now_.id != outId || now_.field != outField)) { outId = now_.id; outField = now_.field; out++; }
    if (laced != was && laceTold < 8) { laceTold++; jupiter::log(laced ? "interlaced: %s, %d x %d, %s field first, %d KB" : "not interlaced any more: %s, %d x %d", way == 2 ? "bob" : "bwdif", now_.w, now_.h, now_.miss != now_.field ? "top" : "bottom", laceBytes() / 1024); }
}
// After a fault, when every thread of the film has ended: what is big goes back (sound, pictures, GPU, subtitles), as soon as the GPU has finished with it. Small pieces and packets stay lost, the heap may be damaged. 0: something may still use it, all of it stays
static bool wreck() { bool ok = false; if (!guarded("giving back the film's memory", [&] { jx_audio_close(); dev->SetTexture(0, NULL); if (!jxh_wreck(dev) || !jx_vc1_wreck()) return; jx_os_wreck(); shutScreen(); ok = true; })) ok = false; any = false; audio = NULL; target = NULL; return ok; }
extern "C" int jxh_tell(int line, char* to, int cap);
static void still(bool waits) { static DWORD since; static bool told; if (!waits) { since = 0; told = false; return; } const DWORD t = GetTickCount(); if (!since) since = t | 1; if (told || t - since < 1000) return; told = true; static char s[1000]; for (int i = 0; i < 10 && jxh_tell(i, s, sizeof s); i++) if (s[0]) for (const char* p = s; *p; p += min(strlen(p), 200)) jupiter::log("%.200s", p); }      // once per standstill of more than a second
static void look(void*, JupiterFilmLook* l)
{
    FilmState s; ZeroMemory(&s, sizeof s); film_([&] { jx_film_state(&s); }); still(s.state == FILM_BUFFERING); if (lame) { s.state = FILM_REFUSED; s.why = "a fault"; any = false; } l->state = s.state; l->at = s.at; l->length = s.length; l->canSeek = s.canSeek; l->why = s.why; l->picture = any ? now_.id : 0; l->width = any ? (float)now_.w * now_.sar_n / now_.sar_d : 0; l->height = any ? (float)now_.h : 0; l->subtitle = any ? now_.text : NULL;
}
static void draw(void*, float x, float y, float w, float h)
{
    if (!any) return; const double t0 = jff_now(); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ZENABLE, FALSE); if (now_.gpu && !laced) film_([&] { jx_film_draw(x, y, w, h); }); else { dev->SetVertexDeclaration(decl); dev->SetVertexShader(vs); if (laced) laceDraw(now_, x, y, w, h, quad); else samples(now_, x, y, w, h); dev->SetTexture(0, NULL); } if (now_.argb) subtitle(now_, x, y, w, h);
    { D3DVIEWPORT9 p; dev->GetViewport(&p); film_([&] { jx_subs_place(p.Width, p.Height, x, y, w, h); }); } if (now_.subs && now_.subs->n) { dev->SetVertexDeclaration(decl); dev->SetVertexShader(vs); dev->SetPixelShader(psSub); sampler(D3DTEXF_LINEAR); subsDraw(dev, *now_.subs, x, y, w, h, quad); } dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); dev->SetVertexDeclaration(NULL); cost(2, t0);
}
static void pause(void*, int on) { film_([&] { jx_film_pause(on); }); } static int seek(void*, double to) { int r = 0; film_([&] { r = jx_film_seek(to); }); return r; } static int speed(void*, float r) { int k = 0; film_([&] { k = jx_film_speed(r); }); return k; } static int tracks(void*, int kind, int n, char* name, int cap) { int r = 0; film_([&] { r = jx_film_tracks(kind, n, name, cap); }); return r; } static int track(void*, int kind, int n) { int r = 0; film_([&] { r = jx_film_track(kind, n); }); return r; }
static void figures(void*, JupiterFilmFigures* f)
{
    FilmFigures g; ZeroMemory(&g, sizeof g); film_([&] { jx_film_figures(&g); }); strcpy_s(f->picture, g.picture); strcpy_s(f->sound, g.sound); f->fps = (float)g.fps; f->ms = g.ms; f->worst = g.worst; f->ahead = (float)g.ahead; f->soundMinusPicture = (float)g.av; f->decoded = g.decoded; f->dropped = g.early + g.late; f->ready = g.ready; f->queue = g.queue; f->kbits = g.mbit; f->waiting = g.bytes; f->dry = g.dry; f->channels = g.channels; f->rate = g.rate; if (f->size >= sizeof *f) f->shown = out;
}
extern const JupiterFilmEngine filmEngine = { sizeof(JupiterFilmEngine), open, close, refresh, look, draw, pause, seek, speed, tracks, track, figures, about };
