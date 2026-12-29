// What the full-screen film controls need from a player, and the one we have: the SDK's XAV player with the console's own decoder modules.
// A second player only has to fill in a Player and be named in pick(). All functions run on the render thread, which owns the Direct3D device.
#pragma once
#include <xav.h>
#include <xaudio2.h>
#include <xaudio2fx.h>
extern "C" HRESULT WINAPI D3DDevice_ResetLowPriorityQueues(D3DDevice* device, DWORD queues, DWORD entries, DWORD flags);
extern "C" HRESULT __cdecl ExtraAVCodecs_Init(void);
namespace media_player
{
static const D3DPRESENT_PARAMETERS* params;                                              // how the device was made; XAV wants to see it
enum State { OPENING, PLAYING, PAUSED, BUFFERING, ENDED, FAILED };
struct Info { State state; double at, length; bool canSeek; };                           // seconds; length 0 = not known
struct Picture { D3DTexture* tex; float u0, v0, u1, v1, w, h; };                         // RGB; w and h in square pixels. Valid until the next call
struct Sheet                                                                             // "Stats for nerds": two columns of names and values
{
    struct Line { char name[20], value[72]; } line[2][18]; int n[2];
    void add(int side, const char* name, const char* format, ...) { if (n[side] >= 18) return; Line& l = line[side][n[side]++]; strncpy_s(l.name, name, _TRUNCATE); va_list a; va_start(a, format); _vsnprintf_s(l.value, sizeof l.value, _TRUNCATE, format, a); va_end(a); }
};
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
    void (*watch)(bool on); void (*stats)(Sheet& s);                                     // the statistics are wanted from now on; fill them in
    bool (*levels)(float* six);                                                          // the peaks of left, right, centre, bass, back left, back right now, 0..1. All three may be NULL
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
static Events events; static IXAVPlayer* player; static IXAVPlayerStatus* status; static IXAVPlayerGetTexture* frames; static bool ready, played, paused; static DWORD afterTick; static IXAudio2* engine; static IXAudio2MasteringVoice* master; static IXAudio2SubmixVoice* mix; static D3DTexture* shown; static float loud = 1; static IXAVPlayerStats* counts; static bool metered;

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
    if (SUCCEEDED(XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) && SUCCEEDED(engine->CreateMasteringVoice(&master))) { IUnknown* meter = NULL; if (SUCCEEDED(XAudio2CreateVolumeMeter(&meter)) && meter) { XAUDIO2_EFFECT_DESCRIPTOR d = { meter, FALSE, 6 }; XAUDIO2_EFFECT_CHAIN c = { 1, &d }; metered = SUCCEEDED(engine->CreateSubmixVoice(&mix, 6, 48000, 0, 0, NULL, &c)); meter->Release(); } if (!metered) engine->CreateSubmixVoice(&mix, 6, 48000); } modules("after the start"); restoreCurve("after XAVInitialize"); return true;
}
// The player goes, XAV and its sound engine stay for the life of the program: XAVShutdown unloads dash.ExtraAVCodecs.xex while one of its threads
// still sleeps up to 30 s inside it, and that thread then wakes in memory that is gone.
static void forget(); static void close() { forget(); if (shown) { shown->Release(); shown = NULL; } if (player) player->Stop(); if (frames) frames->Release(); if (status) status->Release(); if (player) { player->Shutdown(); player->Release(); } frames = NULL; status = NULL; player = NULL; restoreCurve("after a film"); }
// ---- "Stats for nerds". Everything here is measured or read from the player, its decoders and the sound engine; what one of them does not say is left out
static char pictureIs[2][72], soundIs[2][72]; static double typeRate;                      // the formats: how it is stored, what the decoder makes of it
static const char* nameOf(DWORD k, char* t, int cap)
{
    static const struct { DWORD k; const char* n; } known[] = { { 0x34363248, "H.264" }, { 0x31637661, "H.264" }, { 0x31435641, "H.264" }, { 0x33564D57, "WMV 9" }, { 0x32564D57, "WMV 8" }, { 0x31564D57, "WMV 7" }, { 0x31435657, "VC-1" }, { 0x41564D57, "WMV 9 Advanced" }, { 0xE06D8026, "MPEG-2" }, { 0x3253344D, "MPEG-4" }, { 0x5634504D, "MPEG-4" }, { 0x7634706D, "MPEG-4" }, { 0x44495658, "MPEG-4 (Xvid)" }, { 0x58564944, "MPEG-4 (DivX)" }, { 0x30355844, "MPEG-4 (DX50)" }, { 1, "PCM" }, { 3, "PCM, floating point" }, { 0x50, "MPEG layer 1/2" }, { 0x55, "MP3" }, { 0x160, "WMA 7" }, { 0x161, "WMA 9" }, { 0x162, "WMA 9 Professional" }, { 0x163, "WMA 9 Lossless" }, { 0xFF, "AAC" }, { 0x1601, "AAC" }, { 0x1610, "AAC" }, { 0x2000, "Dolby Digital" }, { 0xE06D802C, "Dolby Digital" }, { 0x2001, "DTS" } };
    if (!k) { strcpy_s(t, cap, "not known yet"); return t; } for (int i = 0; i < sizeof known / sizeof *known; i++) if (known[i].k == k) { strcpy_s(t, cap, known[i].n); return t; } bool letters = true; for (int i = 0; i < 4; i++) { const BYTE c = (BYTE)(k >> i * 8); if (c < 33 || c > 126) letters = false; } if (letters) sprintf_s(t, cap, "%c%c%c%c", k & 255, k >> 8 & 255, k >> 16 & 255, k >> 24); else sprintf_s(t, cap, "0x%04X", k); return t;
}
static void describe(IMFMediaType* m, bool sound, bool in, char* to, int cap)
{
    GUID g; UINT32 a = 0, b = 0, c = 0, e = 0; UINT64 size = 0, r = 0, p = 0; char k[24]; if (FAILED(m->GetGUID(MF_MT_SUBTYPE, &g))) return; nameOf(g.Data1, k, sizeof k);
    if (sound) { m->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &a); m->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &b); m->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &c); if (in) m->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &e); int n = sprintf_s(to, cap, "%s, %u Hz, %u ch", k, a, b); if (c && !in) n += sprintf_s(to + n, cap - n, ", %u bit", c); if (e > 1 && (g.Data1 == 1 || e != a * b * 2)) sprintf_s(to + n, cap - n, ", %u kbit/s", e / 125); return; }
    m->GetUINT64(MF_MT_FRAME_SIZE, &size); if (SUCCEEDED(m->GetUINT64(MF_MT_FRAME_RATE, &r)) && in && (DWORD)r) typeRate = (double)(DWORD)(r >> 32) / (DWORD)r; m->GetUINT64(MF_MT_PIXEL_ASPECT_RATIO, &p); m->GetUINT32(MF_MT_INTERLACE_MODE, &a); int n = sprintf_s(to, cap, "%s, %u x %u", k, (DWORD)(size >> 32), (DWORD)size); if (p && (DWORD)(p >> 32) != (DWORD)p) n += sprintf_s(to + n, cap - n, ", pixels %u:%u", (DWORD)(p >> 32), (DWORD)p); if (a > 2 && a < 7) sprintf_s(to + n, cap - n, ", interlaced");
}
static void learn()                                                                      // once, when the film runs: the decoders say what goes in and comes out, and are let go
{
    for (int i = 0; i < 2; i++) { IMFTransform* t = (IMFTransform*)InterlockedExchangePointer((void* volatile*)&media_supply::made[i].it, NULL); if (!t) continue; for (int k = 0; k < 2; k++) { IMFMediaType* m = NULL; if (SUCCEEDED(k ? t->GetOutputCurrentType(0, &m) : t->GetInputCurrentType(0, &m)) && m) { describe(m, i == 1, !k, i ? soundIs[k] : pictureIs[k], 72); m->Release(); } } t->Release(); }
}
static void forget() { media_supply::clear(); if (counts) counts->Release(); counts = NULL; pictureIs[0][0] = pictureIs[1][0] = soundIs[0][0] = soundIs[1][0] = 0; typeRate = 0; }
static bool count(DWORD key, double& v)
{
    XAVPropertyValue p; if (!counts || FAILED(counts->GetValue(key, &p))) return false; switch (p.m_Type) { case XAVPropertyValue::UINT32Property: v = p.m_Value.uInt32Value; return true; case XAVPropertyValue::INT32Property: v = p.m_Value.iInt32Value; return true; case XAVPropertyValue::UINT64Property: v = (double)p.m_Value.uInt64Value; return true; case XAVPropertyValue::DOUBLEProperty: v = p.m_Value.flValue; return true; } return false;
}
static void watch(bool on) { if (metered) { if (on) mix->EnableEffect(0); else mix->DisableEffect(0); } }
static void stats(Sheet& s)
{
    if (!player) return; if (!counts && FAILED(player->GetStats(&counts))) counts = NULL; if (counts) counts->Refresh(); double a = 0, b = 0, c = 0; char t[72]; JupiterFilmStats q; const char* who = NULL; const bool plugin = plugins::filmStats(q, who);
#ifdef TEST_MEDIA
    { static DWORD once; if (GetTickCount() - once > 4000) { once = GetTickCount(); for (DWORD k = XAVStatsQuality; k <= XAVStatsSessionID; k++) { a = 0; const bool ok = count(k, a); sys::logf("STAT %u %s %.3f\n", k - XAVStatsQuality, ok ? "=" : "-", a); } } }
#endif
    s.add(0, "Picture", "%s", pictureIs[0][0] ? pictureIs[0] : nameOf(media_supply::made[0].kind, t, sizeof t)); s.add(0, "Decoder", "Console, gives %s", pictureIs[1][0] ? pictureIs[1] : "?");
    if (count(XAVStatsFrameRate, a) && a > 0 || (a = typeRate) > 0) s.add(0, "Frame rate", "%.3f", a); if (count(XAVStatsActualFramesPerSecond, a)) s.add(0, "Decoded", "%.1f frames/s", a); if (count(XAVStatsTotalDroppedFrames, b)) { count(XAVStatsDroppedFramesPerSecond, c); s.add(0, "Dropped", "%.0f frames, %.1f/s now", b, c); }
    s.add(0, "Position", "%.2f s, last picture %.2f s", status->GetPosition() * 1e-7, status->GetLastFrame() * 1e-7);
    if (count(XAVStatsBitrate, a) && a > 0) { b = 0; count(XAVStatsMaxBitrate, b); if (b > 0) s.add(0, "Bit rate", "%.0f kbit/s, at most %.0f", a / 1000, b / 1000); else s.add(0, "Bit rate", "%.0f kbit/s", a / 1000); } if (count(XAVStatsBufferSec, a) && a > 0) { b = 0; count(XAVStatsMaxBufferSec, b); s.add(0, "Read ahead", "%.1f s of %.1f s", a, b); }
    s.add(0, "File reader", media_supply::reader ? "%s, %.1f MB waiting" : "Console", plugin ? who : "Plugin", plugin ? q.fileWaiting / 1048576.0 : 0.0);
    if (!media_supply::made[1].kind) s.add(1, "Sound", "none"); else
    {
        s.add(1, "Sound", "%s", soundIs[0][0] ? soundIs[0] : nameOf(media_supply::made[1].kind, t, sizeof t)); const bool his = media_supply::made[1].plugin && plugin && q.decodes; if (his) { s.add(1, "Decoder", "%s plugin", who); s.add(1, "Source", "%s", q.sound); if (q.decodedMs) s.add(1, "Decoder load", "%.1f%% of one thread", q.spentMs * 100.0 / q.decodedMs); s.add(1, "Decoded ahead", "%u ms", q.soundWaitingMs); } else s.add(1, "Decoder", media_supply::made[1].plugin ? "Plugin" : "Console");
        if (soundIs[1][0]) s.add(1, "Decoded to", "%s", soundIs[1]);
    }
    if (engine && master)
    {
        XAUDIO2_VOICE_DETAILS d; ZeroMemory(&d, sizeof d); master->GetVoiceDetails(&d); s.add(1, "Output", "%u Hz, %u ch", d.InputSampleRate, d.InputChannels); XAUDIO2_PERFORMANCE_DATA p; ZeroMemory(&p, sizeof p); engine->GetPerformanceData(&p);
        if (p.TotalCyclesSinceLastQuery) s.add(1, "Mixer load", "%.1f%%", p.AudioCyclesSinceLastQuery * 100.0 / p.TotalCyclesSinceLastQuery); if (d.InputSampleRate) s.add(1, "Delay", "%.0f ms", p.CurrentLatencyInSamples * 1000.0 / d.InputSampleRate); s.add(1, "Dropouts", "%u", p.GlitchesSinceEngineStarted);
    }
    s.add(1, "Console set to", plugins::speakers() >= 6 ? "Surround" : "Stereo");
}
static bool levels(float* to) { if (!metered) return false; float rms[6]; XAUDIO2FX_VOLUMEMETER_LEVELS l = { to, rms, 6 }; return SUCCEEDED(mix->GetEffectParameters(0, &l, sizeof l)); }
static char last[500]; static double lastFrom;                                              // for a second try with the plugin's reader
static bool begin(const char* path, double from)
{
    if (!start()) return false; strncpy_s(media_supply::path, path, _TRUNCATE); events.refs = 1; events.fatal = 0; played = paused = false; HRESULT hr = CreateXAVPlayer(&player, &events, mix ? engine : NULL); if (FAILED(hr)) { player = NULL; return false; } if (mix) { mix->SetVolume(loud); player->SetAudioVoice(mix); }
    if (FAILED(player->GetStatus(&status)) || FAILED(player->GetPlayerFrameInfo(&frames))) { close(); return false; } IXAVPropertyStore* ps = NULL; if (SUCCEEDED(player->GetPlayerPropertyStore(&ps)) && ps) { XAVPropertyValue v; v.m_Type = XAVPropertyValue::BOOLProperty; v.m_Value.fValue = FALSE; ps->SetValue(XAVOpenParamAutoDownloadCodecPack, &v);   // never fetch anything by itself
        XAVPropertyValue m; m.m_Type = XAVPropertyValue::UINT32Property; m.m_Value.uInt32Value = 1 << 1 | 1 << 2 | 1 << 5; const HRESULT k = ps->SetValue(XAVOpenParamDecoderWorkerThreadAffinityMask, &m); if (FAILED(k)) sys::logf("media: the decoder keeps its threads, %08x\n", k); ps->Release(); }   // its own choice is 0, 1 and 2, above our priority: on 0, where we draw, it made us miss refreshes
    hr = player->Open(path, from > 0 ? (ULONGLONG)(from * 1e7) : c_ullDefaultStartPosition); if (SUCCEEDED(hr)) hr = player->Play(); if (SUCCEEDED(hr)) return true; sys::logf("media: film not opened, %08x\n", hr); close(); return false;
}
// Before another program starts. A player that is only left behind makes the console wait more than 30 s for it. The decoder module gets one more user first, so that XAVShutdown leaves it in memory
static void quit() { if (!ready) return; const DWORD t = GetTickCount(); close(); ExtraAVCodecs_Init(); XAVShutdown(); ready = false; sys::logf("media: XAV shut down in %u ms\n", GetTickCount() - t); }
static bool open(const char* path, double from) { InterlockedExchange(&media_supply::always, 0); strncpy_s(last, path, _TRUNCATE); lastFrom = from; return begin(path, from); }
static void pause(bool on) { if (on) player->Pause(); else player->Play(); paused = on; }
static bool seek(double to) { return SUCCEEDED(player->SeekAbsolute((ULONGLONG)(to * 1e7))); }
static bool speed(float r) { return SUCCEEDED(player->SetRate(r, r > 4 || r < -4)); }
static void volume(float v) { loud = v; if (mix) mix->SetVolume(v); }
static void look(Info& i)
{
    if (!player) { ZeroMemory(&i, sizeof i); i.state = FAILED; return; } status->Refresh(); const XAVPlayerState st = player->GetPlayerState(); i.length = status->GetDuration() * 1e-7; i.at = status->GetPosition() * 1e-7; if (i.length <= 0 || i.at < 0 || i.at > i.length + 5) i.at = 0; i.canSeek = status->IsSeekAllowed() != 0; if (st == XAVPlayerStatePlaying && !played) { played = true; modules("while playing"); learn(); }
    if ((events.fatal || st == XAVPlayerStateError) && !played && !media_supply::always && plugins::filmReaders() && _strnicmp(last, "http", 4)) { sys::logf("media: once more, with the plugin's reader\n"); close(); InterlockedExchange(&media_supply::always, 1); if (begin(last, lastFrom)) { i.state = OPENING; return; } ZeroMemory(&i, sizeof i); i.state = FAILED; return; }
    i.state = events.fatal || st == XAVPlayerStateError ? FAILED : played && status->IsEndOfMedia() ? ENDED : !played ? OPENING : paused ? PAUSED : status->IsBuffering() || status->IsOperationPending() || st != XAVPlayerStatePlaying ? BUFFERING : PLAYING;
}
static bool picture(Picture& p)
{
    if (!player) return false; const XAVPlayerState st = player->GetPlayerState(); if (st != XAVPlayerStatePlaying && st != XAVPlayerStatePaused && st != XAVPlayerStateStarting) return false; IDirect3DTexture9* t = NULL; XAVRenderResultInfo r; ZeroMemory(&r, sizeof r); if (FAILED(frames->GetTexture(FALSE, &t, &r)) || !t) return false; if (shown) shown->Release(); shown = t;
    D3DSURFACE_DESC d; t->GetLevelDesc(0, &d); float w = (float)(r.resultRect.right - r.resultRect.left), h = (float)(r.resultRect.bottom - r.resultRect.top); if (w < 1 || h < 1) { w = (float)d.Width; h = (float)d.Height; r.resultRect.left = r.resultRect.top = 0; }
    p.tex = t; p.u0 = r.resultRect.left / (float)d.Width; p.v0 = r.resultRect.top / (float)d.Height; p.u1 = p.u0 + w / d.Width; p.v1 = p.v0 + h / d.Height; p.w = r.dwPixelAspectRatioNumerator && r.dwPixelAspectRatioDenominator ? w * r.dwPixelAspectRatioNumerator / r.dwPixelAspectRatioDenominator : w; p.h = h; return true;
}
static void before() { const DWORD t = GetTickCount() - afterTick; if (t < 8) Sleep(8 - t); XAVPreRender(); }                    // XAV works between after() and here and wants 8 ms for it
static void after() { afterTick = GetTickCount(); XAVPostRender(); }
}
static const Player xavPlayer = { xav::open, xav::close, xav::pause, xav::seek, xav::speed, xav::volume, xav::look, xav::picture, xav::watch, xav::stats, xav::levels, xav::before, xav::after };

// Which player takes this file (a path or an http:// address). The place to name another one.
static const Player* pick(const char*) { return &xavPlayer; }
}
