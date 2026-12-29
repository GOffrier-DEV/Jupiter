// What the full-screen film controls need from a player, and the one we have: the SDK's XAV player with the console's own decoder modules.
// A second player only has to fill in a Player and be named in pick(). All functions run on the render thread, which owns the Direct3D device.
#pragma once
#include <xav.h>
#include <xaudio2.h>
extern "C" HRESULT WINAPI D3DDevice_ResetLowPriorityQueues(D3DDevice* device, DWORD queues, DWORD entries, DWORD flags);
namespace media_player
{
static const D3DPRESENT_PARAMETERS* params;                                              // how the device was made; XAV wants to see it
enum State { OPENING, PLAYING, PAUSED, BUFFERING, ENDED, FAILED };
struct Info { State state; double at, length; bool canSeek; };                           // seconds; length 0 = not known
struct Picture { D3DTexture* tex; float u0, v0, u1, v1, w, h; };                         // RGB; w and h in square pixels. Valid until the next call
struct Player
{
    bool (*open)(const char* path, double from);                                         // starts to play; false = refused at once. A later refusal shows as FAILED
    void (*close)();
    void (*pause)(bool on);
    bool (*seek)(double to);
    bool (*speed)(float rate);                                                           // 1 = normal, 2..32 forward, -2..-32 back
    void (*volume)(float v);                                                             // 0..1
    void (*look)(Info& i);
    bool (*picture)(Picture& p);                                                         // false = none yet, or only sound
    void (*before)(); void (*after)();                                                   // each frame while open: before anything is drawn, and between the resolve and Swap. May be NULL
};

// ---- the display curve. XAV sets its own gamma ramp and leaves it: the whole screen is too bright and grainy from then on. The curve we started
// with is written down before the first film and put back whenever another one is found.
static D3DPWLGAMMA curve; static D3DGAMMARAMP ramp; static bool curveKnown;
static DWORD sum(const void* p, int n) { DWORD h = 2166136261u; for (const BYTE* b = (const BYTE*)p; n--; b++) h = (h ^ *b) * 16777619u; return h; }
static void sayCurve(const char* when) { D3DPWLGAMMA p; D3DGAMMARAMP g; dev->GetPWLGamma(&p); dev->GetGammaRamp(0, &g); sys::logf("CURVE %s: pwl %08x (1: %04x+%04x, 16: %04x+%04x, 64: %04x+%04x, 127: %04x+%04x) ramp %08x (1: %04x, 32: %04x, 128: %04x, 255: %04x)\n", when, sum(&p, sizeof p), p.red[1].Base, p.red[1].Delta, p.red[16].Base, p.red[16].Delta, p.red[64].Base, p.red[64].Delta, p.red[127].Base, p.red[127].Delta, sum(&g, sizeof g), g.red[1], g.red[32], g.red[128], g.red[255]); }
static void rememberCurve() { dev->GetPWLGamma(&curve); dev->GetGammaRamp(0, &ramp); curveKnown = true; sayCurve("at the start"); }
static bool curveKept() { D3DPWLGAMMA p; D3DGAMMARAMP g; dev->GetPWLGamma(&p); dev->GetGammaRamp(0, &g); return !memcmp(&p, &curve, sizeof p) && !memcmp(&g, &ramp, sizeof g); }
static void restoreCurve(const char* when)
{
    if (!curveKnown || curveKept()) return; sayCurve(when);
    D3DPWLGAMMA p; for (int i = 0; i < 128; i++) { const WORD v = (WORD)(i * 65535 / 127), e = (WORD)(min(i + 1, 127) * 65535 / 127); p.red[i].Base = p.green[i].Base = p.blue[i].Base = v; p.red[i].Delta = p.green[i].Delta = p.blue[i].Delta = (WORD)(e - v); }   // the straight curve a device starts with; the console adds the correction for the screen itself
    dev->SetPWLGamma(D3DSGR_IMMEDIATE, &p); sayCurve("put back"); sys::logf("CURVE %s\n", curveKept() ? "as at the start" : "STILL DIFFERENT");
}

// ---- XAV
namespace xav
{
struct Events : IXAVPlayerEvents
{
    volatile LONG refs, fatal;
    virtual HRESULT WINAPI QueryInterface(REFIID id, void** p) { if (id == __uuidof(IUnknown) || id == __uuidof(IXAVPlayerEvents)) { *p = this; AddRef(); return S_OK; } *p = NULL; return E_NOINTERFACE; }
    virtual ULONG WINAPI AddRef() { return InterlockedIncrement(&refs); } virtual ULONG WINAPI Release() { return InterlockedDecrement(&refs); }   // one static object
    virtual void StatusChanged(const IXAVPlayerStatus*) {} virtual void PositionUpdate(const IXAVPlayerStatus*) {}
    virtual void Alert(XAVPlayerAlert* a, const IXAVPlayerStatus*) { if (a->Level == XAVPlayerAlert::FatalError) { sys::logf("media: film refused by XAV, type %u detail %08x\n", a->dwType, a->hrAlert); InterlockedIncrement(&fatal); } }
};
static Events events; static IXAVPlayer* player; static IXAVPlayerStatus* status; static IXAVPlayerGetTexture* frames; static bool ready, played, paused; static DWORD afterTick; static IXAudio2* engine; static IXAudio2MasteringVoice* master; static IXAudio2SubmixVoice* mix; static D3DTexture* shown; static float loud = 1;

static void modules(const char* when)                                                    // which of the console's decoder modules are in memory now
{
    static const char* const k[] = { "dash.ExtraAVCodecs.xex", "dash.ExtraAVCodecs2.xex" }; char t[96] = ""; for (int i = 0; i < 2; i++) { HANDLE h = NULL; if (XexGetModuleHandle(k[i], &h) == 0 && h) { strcat_s(t, k[i]); strcat_s(t, " "); } } sys::logf("media: decoder modules %s: %s\n", when, t[0] ? t : "none");
}
static bool start()                                                                      // once; XAV asks XAM for dash.ExtraAVCodecs.xex here and for the second module when it needs it
{
    if (ready) return true; modules("before"); XAVInit init; ZeroMemory(&init, sizeof init); init.pDevice = dev; init.pPresentParam = params;
#ifdef TEST_MEDIA_GAME
    init.fGameMode = TRUE;
#endif
    DWORD on[XAVMaxThreadTypes]; for (int i = 0; i < XAVMaxThreadTypes; i++) on[i] = c_dwUseDefaultAffinity; const HRESULT hr = XAVInitialize(&init, on); if (FAILED(hr)) { sys::logf("media: XAV did not start, %08x\n", hr); return false; } ready = true;
    const HRESULT q = D3DDevice_ResetLowPriorityQueues(dev, 1, 1024, 0); if (FAILED(q)) sys::logf("media: no low priority queue, %08x\n", q);   // the H.264 decoder does its drawing there; a device has none until asked. Found by the user's project Xbox360-GPU-Video-Decoding
    if (SUCCEEDED(XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) && SUCCEEDED(engine->CreateMasteringVoice(&master))) engine->CreateSubmixVoice(&mix, 6, 48000); modules("after the start"); restoreCurve("after XAVInitialize"); return true;
}
// The player goes, XAV and its sound engine stay for the life of the program: XAVShutdown unloads dash.ExtraAVCodecs.xex while one of its threads
// still sleeps up to 30 s inside it, and that thread then wakes in memory that is gone.
static void close() { if (shown) { shown->Release(); shown = NULL; } if (player) player->Stop(); if (frames) frames->Release(); if (status) status->Release(); if (player) { player->Shutdown(); player->Release(); } frames = NULL; status = NULL; player = NULL; restoreCurve("after a film"); }
static bool open(const char* path, double from)
{
    if (!start()) return false; events.refs = 1; events.fatal = 0; played = paused = false; HRESULT hr = CreateXAVPlayer(&player, &events, mix ? engine : NULL); if (FAILED(hr)) { player = NULL; return false; } if (mix) { mix->SetVolume(loud); player->SetAudioVoice(mix); }
    if (FAILED(player->GetStatus(&status)) || FAILED(player->GetPlayerFrameInfo(&frames))) { close(); return false; } IXAVPropertyStore* ps = NULL; if (SUCCEEDED(player->GetPlayerPropertyStore(&ps)) && ps) { XAVPropertyValue v; v.m_Type = XAVPropertyValue::BOOLProperty; v.m_Value.fValue = FALSE; ps->SetValue(XAVOpenParamAutoDownloadCodecPack, &v); ps->Release(); }   // never fetch anything by itself
    hr = player->Open(path, from > 0 ? (ULONGLONG)(from * 1e7) : c_ullDefaultStartPosition); if (SUCCEEDED(hr)) hr = player->Play(); if (SUCCEEDED(hr)) return true; sys::logf("media: film not opened, %08x\n", hr); close(); return false;
}
static void pause(bool on) { if (on) player->Pause(); else player->Play(); paused = on; }
static bool seek(double to) { return SUCCEEDED(player->SeekAbsolute((ULONGLONG)(to * 1e7))); }
static bool speed(float r) { return SUCCEEDED(player->SetRate(r, r > 4 || r < -4)); }
static void volume(float v) { loud = v; if (mix) mix->SetVolume(v); }
static void look(Info& i)
{
    status->Refresh(); const XAVPlayerState st = player->GetPlayerState(); i.length = status->GetDuration() * 1e-7; i.at = status->GetPosition() * 1e-7; if (i.length <= 0 || i.at < 0 || i.at > i.length + 5) i.at = 0; i.canSeek = status->IsSeekAllowed() != 0; if (st == XAVPlayerStatePlaying && !played) { played = true; modules("while playing"); }
    i.state = events.fatal || st == XAVPlayerStateError ? FAILED : played && status->IsEndOfMedia() ? ENDED : !played ? OPENING : paused ? PAUSED : status->IsBuffering() || status->IsOperationPending() || st != XAVPlayerStatePlaying ? BUFFERING : PLAYING;
}
static bool picture(Picture& p)
{
    const XAVPlayerState st = player->GetPlayerState(); if (st != XAVPlayerStatePlaying && st != XAVPlayerStatePaused && st != XAVPlayerStateStarting) return false; IDirect3DTexture9* t = NULL; XAVRenderResultInfo r; ZeroMemory(&r, sizeof r); if (FAILED(frames->GetTexture(FALSE, &t, &r)) || !t) return false; if (shown) shown->Release(); shown = t;
    D3DSURFACE_DESC d; t->GetLevelDesc(0, &d); float w = (float)(r.resultRect.right - r.resultRect.left), h = (float)(r.resultRect.bottom - r.resultRect.top); if (w < 1 || h < 1) { w = (float)d.Width; h = (float)d.Height; r.resultRect.left = r.resultRect.top = 0; }
    p.tex = t; p.u0 = r.resultRect.left / (float)d.Width; p.v0 = r.resultRect.top / (float)d.Height; p.u1 = p.u0 + w / d.Width; p.v1 = p.v0 + h / d.Height; p.w = r.dwPixelAspectRatioNumerator && r.dwPixelAspectRatioDenominator ? w * r.dwPixelAspectRatioNumerator / r.dwPixelAspectRatioDenominator : w; p.h = h; return true;
}
static void before() { const DWORD t = GetTickCount() - afterTick; if (t < 8) Sleep(8 - t); XAVPreRender(); }                    // XAV works between after() and here and wants 8 ms for it
static void after() { afterTick = GetTickCount(); XAVPostRender(); }
}
static const Player xavPlayer = { xav::open, xav::close, xav::pause, xav::seek, xav::speed, xav::volume, xav::look, xav::picture, xav::before, xav::after };

// Which player takes this file (a path or an http:// address). The place to name another one.
static const Player* pick(const char*) { return &xavPlayer; }
}
