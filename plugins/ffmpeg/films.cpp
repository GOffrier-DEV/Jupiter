// Films for the console's own player, XAV. It is Media Foundation inside, so what it lacks can be handed to it: a reader (IMFMediaSource) for files it cannot open, and a decoder
// (IMFTransform) for sound it cannot decode. Jupiter asks for them through JupiterFilms, for the films the engine (engine.cpp) refuses. FFmpeg is behind wrap.h.
#include "jupiter_plugin.h"
#include <stdlib.h>
#include "mf.h"
#include "wrap.h"
#include "films.h"
#include "guard.h"

static const JupiterMf* mf; static volatile LONG inUse;                                  // the player's own functions for making its objects; readers and decoders alive
// FFmpeg's tables are made when they are first needed, without a lock: only one thing is opened or closed at a time
#ifdef FILM_LOG
#define LOGF jupiter::log
#else
#define LOGF __noop
#endif
CRITICAL_SECTION gate;
static JupiterFilmStats told;                                                            // for Jupiter's "Stats for nerds": numbers written by whoever knows them, read without waiting

// ---- sound
struct Sound { void* h; int rate, channels; char format[64]; };
static bool open(const JffPackets& k, Sound& s) { JffAbout a; int e = 0; ZeroMemory(&s, sizeof s); if (broken) { restNow(); return false; } EnterCriticalSection(&gate); if (!guarded("opening a sound", [&] { s.h = jff_packets(&k, &a, &e); })) s.h = NULL; LeaveCriticalSection(&gate); if (!s.h) { jupiter::log("no decoder for film sound %X (%d)", k.tag, e); return false; } s.rate = 48000; s.channels = a.channels; strcpy_s(s.format, a.format); return true; }
static void close(Sound& s) { if (broken) { s.h = NULL; return; } EnterCriticalSection(&gate); if (s.h) guarded("closing a sound", [&] { jff_close(s.h); }); s.h = NULL; LeaveCriticalSection(&gate); }
static int decode_(Sound& s, const void* packet, int bytes, short* to, int frames) { if (!s.h) return -1; int n = -1; if (!guarded("the sound of a film", [&] { n = jff_decode(s.h, packet, bytes, to, frames); })) { s.h = NULL; return -1; } return n; }
static void reset(Sound& s) { if (s.h && !guarded("the sound of a film", [&] { jff_reset(s.h); })) s.h = NULL; }
namespace media_supply
{
enum { TYPE_NOT_SET = 0xC00D6D60, NEED_MORE = 0xC00D6D72, NO_TYPE = 0xC00D36B4, NO_STREAM = 0xC00D36B3, NO_MORE = 0xC00D36B9, NOT_NOW = 0xC00D36B5, ROOM = 48000, PIECE = 4096 };   // ROOM: frames that can wait here, one second; PIECE: frames in one sample going out
struct Supply : IMFTransform
{
    volatile LONG refs; CRITICAL_SECTION door; DWORD tag; Sound s; bool ready, full; IMFMediaType *in, *out; short* room; int have, from; LONGLONG at; bool timed, draining; ULONGLONG made; DWORD spent;
    Supply(DWORD t) : refs(1), tag(t), ready(false), full(false), in(NULL), out(NULL), room(NULL), have(0), from(0), at(0), timed(false), draining(false), made(0), spent(0) { InitializeCriticalSection(&door); InterlockedIncrement(&inUse); }
    ~Supply() { shut(); if (in) in->Release(); if (out) out->Release(); free(room); DeleteCriticalSection(&door); InterlockedDecrement(&inUse); }
    void shut() { if (ready) { jupiter::log("film sound: %u s decoded in %u ms", (DWORD)(made / max(1, s.rate)), spent); ::close(s); ready = false; told.decodes = 0; } have = from = 0; timed = draining = full = false; }
    virtual HRESULT WINAPI QueryInterface(REFIID id, void** p) { if (id == IID_IMFTransform || id == __uuidof(IUnknown)) { *p = this; AddRef(); return S_OK; } *p = NULL; return E_NOINTERFACE; }
    virtual ULONG WINAPI AddRef() { return InterlockedIncrement(&refs); } virtual ULONG WINAPI Release() { const LONG n = InterlockedDecrement(&refs); if (!n) delete this; return n; }
    virtual HRESULT WINAPI GetStreamLimits(DWORD* a, DWORD* b, DWORD* c, DWORD* d) { *a = *b = *c = *d = 1; return S_OK; } virtual HRESULT WINAPI GetStreamCount(DWORD* a, DWORD* b) { *a = *b = 1; return S_OK; } virtual HRESULT WINAPI GetStreamIDs(DWORD, DWORD*, DWORD, DWORD*) { return E_NOTIMPL; }
    virtual HRESULT WINAPI GetInputStreamInfo(DWORD n, MftIn* i) { if (n) return NO_STREAM; ZeroMemory(i, sizeof *i); i->flags = 1; return S_OK; }                      // whole packets
    virtual HRESULT WINAPI GetOutputStreamInfo(DWORD n, MftOut* o) { if (n) return NO_STREAM; ZeroMemory(o, sizeof *o); o->flags = 1; o->size = PIECE * 2 * (ready ? s.channels : 6); o->align = 16; return S_OK; }
    virtual HRESULT WINAPI GetAttributes(IMFAttributes**) { return E_NOTIMPL; } virtual HRESULT WINAPI GetInputStreamAttributes(DWORD, IMFAttributes**) { return E_NOTIMPL; } virtual HRESULT WINAPI GetOutputStreamAttributes(DWORD, IMFAttributes**) { return E_NOTIMPL; } virtual HRESULT WINAPI DeleteInputStream(DWORD) { return E_NOTIMPL; } virtual HRESULT WINAPI AddInputStreams(DWORD, DWORD*) { return E_NOTIMPL; }
    virtual HRESULT WINAPI GetInputAvailableType(DWORD, DWORD, IMFMediaType**) { return E_NOTIMPL; }
    HRESULT offer(IMFMediaType** t)                                                       // what comes out: 16 bit PCM
    {
        WAVEFORMATEXTENSIBLE w; ZeroMemory(&w, sizeof w); WAVEFORMATEX& f = w.Format; f.nChannels = (WORD)s.channels; f.nSamplesPerSec = s.rate; f.wBitsPerSample = 16; f.nBlockAlign = (WORD)(f.nChannels * 2); f.nAvgBytesPerSec = f.nSamplesPerSec * f.nBlockAlign; f.wFormatTag = WAVE_FORMAT_PCM;
        if (f.nChannels > 2) { f.wFormatTag = WAVE_FORMAT_EXTENSIBLE; f.cbSize = sizeof w - sizeof f; w.Samples.wValidBitsPerSample = 16; w.dwChannelMask = 0x3F; static const GUID pcm = { 1, 0, 0x10, { 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 } }; w.SubFormat = pcm; }
        IUnknown* a = NULL; const HRESULT hr = mf->audioType(&f, &a); *t = (IMFMediaType*)a; return hr;
    }
    virtual HRESULT WINAPI GetOutputAvailableType(DWORD n, DWORD i, IMFMediaType** t) { if (n) return NO_STREAM; if (!ready) return TYPE_NOT_SET; return i ? NO_MORE : offer(t); }
    virtual HRESULT WINAPI SetInputType(DWORD n, IMFMediaType* t, DWORD flags)
    {
        if (n) return NO_STREAM; EnterCriticalSection(&door); HRESULT hr = S_OK; if (!t) { shut(); if (in) in->Release(); in = NULL; }
        else
        {
            GUID g; Sound now; JffPackets k; ZeroMemory(&k, sizeof k); UINT32 v = 0, size = 0; if (FAILED(t->GetGUID(MF_MT_SUBTYPE, &g)) || (tag && g.Data1 != tag)) hr = NO_TYPE;
            else
            {
                k.tag = g.Data1; if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &v))) k.rate = v; if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &v))) k.channels = v; if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &v))) k.bits = v; if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, &v))) k.block = v; if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &v))) k.bytesPerSecond = v;
                static BYTE setup[65536];                                   // one film at a time
                if (SUCCEEDED(t->GetBlobSize(MF_MT_USER_DATA, &size)) && size && size <= sizeof setup && SUCCEEDED(t->GetBlob(MF_MT_USER_DATA, setup, sizeof setup, &size))) { k.setup = setup; k.setupBytes = size; }
                k.speakers = jupiter::speakers(); bool ok = ::open(k, now); if (!ok && k.setupBytes) { k.setup = NULL; k.setupBytes = 0; ok = ::open(k, now); } if (!ok) hr = NO_TYPE; else if (flags & 1) ::close(now); else { shut(); s = now; ready = true; strcpy_s(told.sound, s.format); told.channels = s.channels; told.decodedMs = told.spentMs = told.soundWaitingMs = 0; made = 0; spent = 0; told.decodes = 1; if (in) in->Release(); in = t; t->AddRef(); if (!room) room = (short*)malloc(ROOM * 12); if (!room) hr = E_OUTOFMEMORY; jupiter::log("film sound: %s, played with %d channels", s.format, s.channels); }
            }
        }
        LeaveCriticalSection(&door); return hr;
    }
    virtual HRESULT WINAPI SetOutputType(DWORD n, IMFMediaType* t, DWORD flags)
    {
        if (n) return NO_STREAM; if (!t) { if (out) out->Release(); out = NULL; return S_OK; } if (!ready) return TYPE_NOT_SET; GUID g; UINT32 r = 0, c = 0, b = 0; if (FAILED(t->GetGUID(MF_MT_SUBTYPE, &g)) || g.Data1 != 1 || FAILED(t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &r)) || FAILED(t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &c)) || FAILED(t->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &b)) || (int)r != s.rate || (int)c != s.channels || b != 16) return NO_TYPE;
        if (!(flags & 1)) { t->AddRef(); if (out) out->Release(); out = t; } return S_OK;
    }
    virtual HRESULT WINAPI GetInputCurrentType(DWORD n, IMFMediaType** t) { if (n) return NO_STREAM; if (!in) return TYPE_NOT_SET; *t = in; in->AddRef(); return S_OK; } virtual HRESULT WINAPI GetOutputCurrentType(DWORD n, IMFMediaType** t) { if (n) return NO_STREAM; if (!out) return TYPE_NOT_SET; *t = out; out->AddRef(); return S_OK; }
    bool takes() const { return have < ROOM / 4 && !full; }
    virtual HRESULT WINAPI GetInputStatus(DWORD n, DWORD* f) { if (n) return NO_STREAM; *f = takes() ? 1 : 0; return S_OK; } virtual HRESULT WINAPI GetOutputStatus(DWORD* f) { *f = have ? 1 : 0; return S_OK; } virtual HRESULT WINAPI SetOutputBounds(LONGLONG, LONGLONG) { return E_NOTIMPL; } virtual HRESULT WINAPI ProcessEvent(DWORD, IUnknown*) { return E_NOTIMPL; }
    void decode(const void* packet, int bytes)
    {
        const int c = s.channels; if (from) { memmove(room, room + from * c, have * c * 2); from = 0; } const DWORD t = GetTickCount(); for (bool first = true; have < ROOM; first = false) { const int n = decode_(s, first ? packet : NULL, first ? bytes : 0, room + have * c, ROOM - have); if (n <= 0) break; have += n; made += n; } full = have >= ROOM; spent += GetTickCount() - t; told.decodedMs = (DWORD)(made * 1000 / max(1, s.rate)); told.spentMs = spent;
    }
    virtual HRESULT WINAPI ProcessMessage(DWORD m, ULONG_PTR)
    {
        EnterCriticalSection(&door); if (m == 0 && ready) { ::reset(s); have = from = 0; timed = draining = full = false; } if (m == 1 && ready && !draining) { draining = true; decode(NULL, -1); } if (m == 0x10000003) draining = false; LeaveCriticalSection(&door); return S_OK;   // 0 flush, 1 drain, the other: a new stretch begins
    }
    virtual HRESULT WINAPI ProcessInput(DWORD n, IMFSample* p, DWORD)
    {
        if (n) return NO_STREAM; if (!p) return E_INVALIDARG; EnterCriticalSection(&door); HRESULT hr = S_OK; IMFMediaBuffer* b = NULL; BYTE* d = NULL; DWORD size = 0; LONGLONG when = 0;
        if (!ready || !out) hr = TYPE_NOT_SET; else if (!takes()) hr = NOT_NOW; else if (SUCCEEDED(hr = p->ConvertToContiguousBuffer(&b)) && SUCCEEDED(hr = b->Lock(&d, NULL, &size)))
        {
            if (SUCCEEDED(p->GetSampleTime(&when))) { const LONGLONG due = at + have * 10000000ll / s.rate; if (!timed || when - due > 500000 || due - when > 500000) { if (timed) { have = from = 0; } at = when; timed = true; } }   // the film's clock leads; ours only counts on from it
            draining = false; decode(d, (int)size); b->Unlock();
        }
        if (b) b->Release(); LeaveCriticalSection(&door); return hr;
    }
    virtual HRESULT WINAPI ProcessOutput(DWORD, DWORD count, MftData* o, DWORD* status)
    {
        if (!o || count != 1) return E_INVALIDARG; if (status) *status = 0; EnterCriticalSection(&door); HRESULT hr = S_OK; IMFMediaBuffer* b = NULL; BYTE* d = NULL; DWORD most = 0; o->status = 0; if (ready && out && !have && full) decode(NULL, 0);
        if (!ready || !out) hr = TYPE_NOT_SET; else if (!have) hr = NEED_MORE; else if (!o->sample) hr = E_INVALIDARG; else if (SUCCEEDED(hr = o->sample->GetBufferByIndex(0, &b)) && SUCCEEDED(hr = b->Lock(&d, &most, NULL)))
        {
            const int c = s.channels, n = min(min(have, (int)PIECE), (int)(most / (c * 2))); memcpy(d, room + from * c, n * c * 2); b->Unlock(); b->SetCurrentLength(n * c * 2); const LONGLONG span = n * 10000000ll / s.rate; o->sample->SetSampleTime(at); o->sample->SetSampleDuration(span); at += span; from += n; have -= n; told.soundWaitingMs = have * 1000 / max(1, s.rate); if (!have) from = 0; else o->status = 0x01000000; if (!n) hr = E_OUTOFMEMORY;   // 0x01000000: there is more
        }
        if (b) b->Release(); LeaveCriticalSection(&door); return hr;
    }
};
}

// ---- files
struct Film : FilmFile { void* h; JffTrack track[2]; int count, ms; char name[64]; };
int readFile(void* p, void* to, int n) { FilmFile& f = *(FilmFile*)p; if (f.quit) return -1; DWORD g = 0; if (ReadFile(f.file, to, n, &g, NULL)) return (int)g; f.failed = 1; return -1; }   // quit: the film is being closed, long reads end at once
long long seekFile(void* p, long long to) { FilmFile& f = *(FilmFile*)p; if (f.quit) return -1; LARGE_INTEGER a, b; a.QuadPart = to; return SetFilePointerEx(f.file, a, &b, FILE_BEGIN) ? b.QuadPart : -1; }
bool openFile(const char* path, FilmFile& f) { ZeroMemory(&f, sizeof f); f.file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL); if (f.file == INVALID_HANDLE_VALUE) { f.file = NULL; return false; } LARGE_INTEGER z; f.size = GetFileSizeEx(f.file, &z) ? z.QuadPart : 0; return true; }
void closeFile(FilmFile& f) { if (f.file) CloseHandle(f.file); f.file = NULL; }
static void close(Film& f) { EnterCriticalSection(&gate); if (f.h && !broken) guarded("closing a film", [&] { jff_end(f.h); }); f.h = NULL; LeaveCriticalSection(&gate); closeFile(f); }
static bool open(const char* path, Film& f)
{
    ZeroMemory(&f, sizeof f); if (!openFile(path, f)) return false; const char* n = strrchr(path, '\\'); strncpy_s(f.name, n ? n + 1 : path, _TRUNCATE);
    JffIn i = { (FilmFile*)&f, readFile, seekFile, f.size, 2 }; int e = 0; if (broken) { restNow(); close(f); return false; } EnterCriticalSection(&gate); if (!guarded("opening a film", [&] { f.h = jff_film(&i, f.name, f.track, &f.count, &f.ms, &e); })) f.h = NULL; LeaveCriticalSection(&gate); if (!f.h) { jupiter::log("%s cannot be read as a film (%d)", f.name, e); close(f); return false; } return true;
}
static int next(Film& f, JffPiece& p) { if (!f.h) return -1; int n = -1; if (!guarded("reading a film", [&] { n = jff_next(f.h, &p); })) { f.h = NULL; return -1; } return n; }
static bool seek_(Film& f, int ms) { if (!f.h) return false; bool ok = false; if (!guarded("a jump in a film", [&] { ok = jff_jump(f.h, ms) > 0; })) { f.h = NULL; return false; } return ok; }
namespace media_reader
{
enum { UNKNOWN = 200, STARTED, STREAM_STARTED, SEEKED, STREAM_SEEKED, NEW_STREAM, UPDATED_STREAM, STOPPED, STREAM_STOPPED, PAUSED, STREAM_PAUSED, END_OF_FILE, END_OF_STREAM, SAMPLE, RATE_CHANGED = 217 }; enum { SHUT = 0xC00D3E85, WRONG_STATE = 0xC00D3E9B, MOST = 48 << 20 };   // MOST: bytes that may wait here
static const GUID none = { 0 };
struct Source; struct Piece { Piece* next; LONGLONG at, span; int key, bytes; BYTE data[4]; };
struct Stream : IMFMediaStream
{
    volatile LONG refs; Source& s; int track; IMFMediaEventQueue* events; IMFStreamDescriptor* about; Piece *first, *last; IUnknown* token[64]; bool wants[64]; int asked; bool chosen, told, ended;   // token, wants: samples asked for and not delivered yet
    Stream(Source& o) : refs(1), s(o), track(-1), events(NULL), about(NULL), first(NULL), last(NULL), asked(0), chosen(false), told(false), ended(false) {}
    virtual HRESULT WINAPI QueryInterface(REFIID id, void** p) { if (id == IID_IMFMediaStream || id == IID_IMFMediaEventGenerator || id == __uuidof(IUnknown)) { *p = this; AddRef(); return S_OK; } *p = NULL; return E_NOINTERFACE; } virtual ULONG WINAPI AddRef(); virtual ULONG WINAPI Release();
    virtual HRESULT WINAPI GetEvent(DWORD f, IUnknown** e) { return events ? events->GetEvent(f, e) : SHUT; } virtual HRESULT WINAPI BeginGetEvent(IUnknown* a, IUnknown* b) { return events ? events->BeginGetEvent(a, b) : SHUT; } virtual HRESULT WINAPI EndGetEvent(IUnknown* a, IUnknown** e) { return events ? events->EndGetEvent(a, e) : SHUT; } virtual HRESULT WINAPI QueueEvent(DWORD t, REFGUID g, HRESULT h, const MfValue* v) { return events ? events->QueueEventParamVar(t, g, h, v) : SHUT; }
    virtual HRESULT WINAPI GetMediaSource(IMFMediaSource** o); virtual HRESULT WINAPI GetStreamDescriptor(IMFStreamDescriptor** d) { if (!about) return SHUT; *d = about; about->AddRef(); return S_OK; } virtual HRESULT WINAPI RequestSample(IUnknown* t);
    void empty() { while (first) { Piece* p = first; first = p->next; free(p); } last = NULL; } void forget() { for (int i = 0; i < asked; i++) if (token[i]) token[i]->Release(); asked = 0; }
};
struct Source : IMFMediaSource, IMFGetService, IMFRateSupport, IMFRateControl
{
    volatile LONG refs; CRITICAL_SECTION door; HANDLE bell, thread; IMFMediaEventQueue* events; IMFPresentationDescriptor* about; Stream picture, sound; Film film; bool shut, playing, over, finished; int broken; int state; float rate; bool thin, turned; LONGLONG last, seekTo; DWORD waiting; DWORD began; int shown;   // state 0 stopped, 1 running, 2 paused; seekTo -1: nothing to do
#pragma warning(push)
#pragma warning(disable: 4355)
    Source() : refs(1), events(NULL), about(NULL), picture(*this), sound(*this), shut(false), playing(false), over(false), finished(false), broken(0), state(0), rate(1), thin(false), turned(false), last(0), seekTo(-1), waiting(0), thread(NULL), shown(0) { InitializeCriticalSection(&door); bell = CreateEvent(NULL, FALSE, FALSE, NULL); InterlockedIncrement(&inUse); }
#pragma warning(pop)
    ~Source() { told.reads = 0; Shutdown(); if (thread) { WaitForSingleObject(thread, INFINITE); CloseHandle(thread); } ::close(film); picture.empty(); sound.empty(); if (about) about->Release(); if (events) events->Release(); Stream* k[2] = { &picture, &sound }; for (int i = 0; i < 2; i++) { k[i]->forget(); if (k[i]->events) k[i]->events->Release(); if (k[i]->about) k[i]->about->Release(); } CloseHandle(bell); DeleteCriticalSection(&door); InterlockedDecrement(&inUse); }
    virtual HRESULT WINAPI QueryInterface(REFIID id, void** p) { if (id == IID_IMFMediaSource || id == IID_IMFMediaEventGenerator || id == __uuidof(IUnknown)) { *p = (IMFMediaSource*)this; AddRef(); return S_OK; } if (id == IID_IMFGetService) { *p = (IMFGetService*)this; AddRef(); return S_OK; } if (id == IID_IMFRateSupport) { *p = (IMFRateSupport*)this; AddRef(); return S_OK; } if (id == IID_IMFRateControl) { *p = (IMFRateControl*)this; AddRef(); return S_OK; } *p = NULL; return E_NOINTERFACE; } virtual ULONG WINAPI AddRef() { return InterlockedIncrement(&refs); } virtual ULONG WINAPI Release() { const LONG n = InterlockedDecrement(&refs); if (!n) delete this; return n; }
    virtual HRESULT WINAPI GetEvent(DWORD f, IUnknown** e) { return shut ? SHUT : events->GetEvent(f, e); } virtual HRESULT WINAPI BeginGetEvent(IUnknown* a, IUnknown* b) { return shut ? SHUT : events->BeginGetEvent(a, b); } virtual HRESULT WINAPI EndGetEvent(IUnknown* a, IUnknown** e) { return shut ? SHUT : events->EndGetEvent(a, e); } virtual HRESULT WINAPI QueueEvent(DWORD t, REFGUID g, HRESULT h, const MfValue* v) { return shut ? SHUT : events->QueueEventParamVar(t, g, h, v); }
    virtual HRESULT WINAPI GetCharacteristics(DWORD* c) { *c = 2 | 4; return S_OK; } virtual HRESULT WINAPI CreatePresentationDescriptor(IMFPresentationDescriptor** d) { return shut ? SHUT : about->Clone(d); }   // it can seek and pause
    virtual HRESULT WINAPI GetService(REFGUID g, REFIID id, void** p) { if (g != MF_RATE_CONTROL_SERVICE) { *p = NULL; return 0xC00D36BA; } return QueryInterface(id, p); }   // MF_E_UNSUPPORTED_SERVICE
    // faster: every picture up to 4 times, beyond that ("thin") only those that need no other. Not backwards
    virtual HRESULT WINAPI GetSlowestRate(int back, BOOL, float* r) { if (back) return 0xC00D36D1; *r = 0; return S_OK; } virtual HRESULT WINAPI GetFastestRate(int back, BOOL t, float* r) { if (back) return 0xC00D36D1; *r = t ? 32.0f : 4.0f; return S_OK; } virtual HRESULT WINAPI IsRateSupported(BOOL t, float r, float* n) { const float most = t ? 32.0f : 4.0f; if (n) *n = r < 0 ? 0 : min(r, most); return r >= 0 && r <= most ? S_OK : 0xC00D36D0; }
    virtual HRESULT WINAPI SetRate(BOOL t, float r) { LOGF("rate %d thin %d", (int)(r * 10), t); if (r < 0) return 0xC00D36D1; if (r > (t ? 32.0f : 4.0f)) return 0xC00D36D0; EnterCriticalSection(&door); if (shut) { LeaveCriticalSection(&door); return SHUT; } rate = r; thin = t != FALSE; turned = true; MfValue v; ZeroMemory(&v, sizeof v); v.kind = 4; *(float*)&v.u = r; events->QueueEventParamVar(RATE_CHANGED, none, S_OK, &v); LeaveCriticalSection(&door); return S_OK; } virtual HRESULT WINAPI GetRate(BOOL* t, float* r) { if (t) *t = thin; *r = rate; return S_OK; }
    static IMFMediaType* pictureType(const JffTrack& t)
    {
        IMFMediaType* m = NULL; if (FAILED(mf->mediaType((IUnknown**)&m))) return NULL; GUID g = { (DWORD)t.tag, 0, 0x10, { 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 } }; m->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); m->SetGUID(MF_MT_SUBTYPE, g); m->SetUINT64(MF_MT_FRAME_SIZE, (UINT64)t.width << 32 | t.height);
        m->SetUINT64(MF_MT_FRAME_RATE, (UINT64)max(1, t.rateNum) << 32 | max(1, t.rateDen)); m->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO, (UINT64)max(1, t.aspectNum) << 32 | max(1, t.aspectDen)); m->SetUINT32(MF_MT_INTERLACE_MODE, 2); m->SetUINT32(MF_MT_SAMPLE_SIZE, t.width * t.height * 3); return m;
    }
    static IMFMediaType* soundType(const JffTrack& t)
    {
        IMFMediaType* m = NULL; if (FAILED(mf->mediaType((IUnknown**)&m))) return NULL; GUID g = { (DWORD)t.tag, 0, 0x10, { 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 } }; m->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); m->SetGUID(MF_MT_SUBTYPE, g); m->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, t.rate); m->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, t.channels);
        m->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, t.bits); m->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, max(1, t.block)); m->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, max(1, t.bytesPerSecond)); if (t.setup && t.setupBytes > 0) m->SetBlob(MF_MT_USER_DATA, (const UINT8*)t.setup, t.setupBytes); return m;
    }
    HRESULT open(const char* path)
    {
        if (!::open(path, film)) return E_FAIL; IMFStreamDescriptor* d[2]; int n = 0; if (FAILED(mf->eventQueue((IUnknown**)&events))) return E_FAIL;
        for (int i = 0; i < film.count; i++)
        {
            const JffTrack& t = film.track[i]; Stream& s = !t.sound ? picture : sound; if (s.track >= 0) continue; IMFMediaType* m = !t.sound ? pictureType(t) : soundType(t); if (!m) return E_FAIL; HRESULT hr = mf->streamDescriptor(i + 1, 1, (IUnknown**)&m, (IUnknown**)&s.about); IMFMediaTypeHandler* h = NULL; if (SUCCEEDED(hr) && SUCCEEDED(hr = s.about->GetMediaTypeHandler(&h))) { hr = h->SetCurrentMediaType(m); h->Release(); } m->Release();
            if (FAILED(hr) || FAILED(mf->eventQueue((IUnknown**)&s.events))) return E_FAIL; s.track = i; d[n++] = s.about; 
        }
        if (picture.track < 0 || FAILED(mf->presentation(n, (IUnknown**)d, (IUnknown**)&about))) return E_FAIL; if (film.ms > 0) about->SetUINT64(MF_PD_DURATION, film.ms * 10000ull); for (int i = 0; i < n; i++) about->SelectStream(i);
        thread = CreateThread(NULL, 256 * 1024, reads, this, CREATE_SUSPENDED, NULL); if (!thread) return E_FAIL; told.reads = 1; told.fileWaiting = 0; XSetThreadProcessor(thread, 3); ResumeThread(thread); return S_OK;
    }
    virtual HRESULT WINAPI Start(IMFPresentationDescriptor* d, const GUID* format, const MfValue* from)
    {
        if (!d || !from || (format && *format != none)) return E_INVALIDARG; EnterCriticalSection(&door); if (shut) { LeaveCriticalSection(&door); return SHUT; } const bool jump = from->kind == 20 || state == 0, seek = jump && state != 0; const LONGLONG to = from->kind == 20 ? from->q : 0; DWORD n = 0; LOGF("start kind %d at %I64d, state %d, rate %d%s", from->kind, from->q, state, (int)(rate * 10), thin ? " thin" : ""); d->GetStreamDescriptorCount(&n);
        if (!jump && turned && last > 0) { seekTo = last; picture.empty(); sound.empty(); picture.ended = sound.ended = over = finished = false; broken = film.failed = 0; waiting = 0; }   // another speed: the decoders were emptied for it, so the pictures have to begin with a key picture again
        turned = false; if (jump) { last = to; seekTo = to; picture.empty(); sound.empty(); picture.forget(); sound.forget(); picture.ended = sound.ended = over = finished = false; broken = film.failed = 0; waiting = 0; } MfValue v; ZeroMemory(&v, sizeof v); if (jump) { v.kind = 20; v.q = to; }
        for (DWORD i = 0; i < n; i++)
        {
            BOOL on = FALSE; IMFStreamDescriptor* s = NULL; DWORD id = 0; if (FAILED(d->GetStreamDescriptorByIndex(i, &on, &s))) continue; s->GetStreamIdentifier(&id); s->Release(); Stream* k = (int)id - 1 == picture.track ? &picture : (int)id - 1 == sound.track ? &sound : NULL; if (!k) continue; k->chosen = on != FALSE;
            if (on) { events->QueueEventParamUnk(k->told ? UPDATED_STREAM : NEW_STREAM, none, S_OK, (IMFMediaStream*)k); k->told = true; } else { k->empty(); k->forget(); }
        }
        events->QueueEventParamVar(seek ? SEEKED : STARTED, none, S_OK, &v); if (picture.chosen) picture.events->QueueEventParamVar(seek ? STREAM_SEEKED : STREAM_STARTED, none, S_OK, &v); if (sound.track >= 0 && sound.chosen) sound.events->QueueEventParamVar(seek ? STREAM_SEEKED : STREAM_STARTED, none, S_OK, &v);
        state = 1; LeaveCriticalSection(&door); SetEvent(bell); return S_OK;
    }
    void both(DWORD event) { if (picture.chosen) picture.events->QueueEventParamVar(event, none, S_OK, NULL); if (sound.track >= 0 && sound.chosen) sound.events->QueueEventParamVar(event, none, S_OK, NULL); }
    virtual HRESULT WINAPI Stop() { LOGF("stop, state %d", state); EnterCriticalSection(&door); if (shut) { LeaveCriticalSection(&door); return SHUT; } state = 0; picture.empty(); sound.empty(); picture.forget(); sound.forget(); waiting = 0; events->QueueEventParamVar(STOPPED, none, S_OK, NULL); both(STREAM_STOPPED); LeaveCriticalSection(&door); return S_OK; }
    virtual HRESULT WINAPI Pause() { LOGF("pause, state %d", state); EnterCriticalSection(&door); if (shut) { LeaveCriticalSection(&door); return SHUT; } if (state != 1) { LeaveCriticalSection(&door); return WRONG_STATE; } state = 2; events->QueueEventParamVar(PAUSED, none, S_OK, NULL); both(STREAM_PAUSED); LeaveCriticalSection(&door); return S_OK; }
    virtual HRESULT WINAPI Shutdown() { EnterCriticalSection(&door); if (!shut) { shut = true; InterlockedExchange(&film.quit, 1); if (events) events->Shutdown(); if (picture.events) picture.events->Shutdown(); if (sound.events) sound.events->Shutdown(); SetEvent(bell); } LeaveCriticalSection(&door); return S_OK; }
    void hand(Stream& s)                                                                 // inside door: gives out what was asked for and is there
    {
        while (s.asked && (s.first || (over && !s.ended)))
        {
            if (!s.first && broken) { if (broken == 1) { broken = 2; events->QueueEventParamVar(1, none, E_FAIL, NULL); } break; }   // 1: MEError. A film that cannot be read any further has not come to its end
            if (!s.first) { s.ended = true; s.forget(); s.events->QueueEventParamVar(END_OF_STREAM, none, S_OK, NULL); break; }
            Piece* p = s.first; IMFSample* a = NULL; IMFMediaBuffer* b = NULL; BYTE* to = NULL;
            if (SUCCEEDED(mf->sample((IUnknown**)&a)) && SUCCEEDED(mf->buffer(p->bytes, (IUnknown**)&b)) && SUCCEEDED(b->Lock(&to, NULL, NULL)))
            {
                if (&s == &picture && p->at >= 0) last = p->at; s.first = p->next; if (!s.first) s.last = NULL; waiting -= p->bytes; memcpy(to, p->data, p->bytes); b->Unlock(); b->SetCurrentLength(p->bytes); a->AddBuffer(b); if (p->at >= 0) a->SetSampleTime(p->at); a->SetSampleDuration(p->span); if (p->key) a->SetUINT32(MFSampleExtension_CleanPoint, 1); if (s.token[0]) a->SetUnknown(MFSampleExtension_Token, s.token[0]); s.events->QueueEventParamUnk(SAMPLE, none, S_OK, a);
            }
            else { if (b) b->Release(); if (a) a->Release(); break; }                    // no memory: the piece and the request stay, the next round tries again
            if (b) b->Release(); if (a) a->Release(); free(p); if (s.token[0]) s.token[0]->Release(); s.asked--; memmove(s.token, s.token + 1, s.asked * sizeof *s.token);
        }
        if (over && !finished && picture.ended | !picture.chosen && (sound.track < 0 || !sound.chosen || sound.ended)) { finished = true; events->QueueEventParamVar(END_OF_FILE, none, S_OK, NULL); }
    }
    static DWORD WINAPI reads(void* p) { ((Source*)p)->run(); return 0; }
    void run()
    {
        for (;;)
        {
            EnterCriticalSection(&door); if (shut) { LeaveCriticalSection(&door); return; } const LONGLONG to = seekTo; seekTo = -1; hand(picture); if (sound.track >= 0) hand(sound); told.fileWaiting = waiting; const bool more = !over && waiting < MOST && ((picture.asked && !picture.first) || (sound.asked && !sound.first) || waiting < MOST / 32); LeaveCriticalSection(&door);
            if (to >= 0) { if (!seek_(film, (int)(to / 10000)) && to > 0) jupiter::log("cannot seek to %d ms", (int)(to / 10000)); } else if (!more) { WaitForSingleObject(bell, 100); continue; }
            JffPiece q; ZeroMemory(&q, sizeof q); const int n = next(film, q); if (to >= 0) shown = 4; if (shown > 0 && n > 0 && !(q.track)) { shown--; LOGF("piece at %I64d key %d, %d bytes: %02X %02X %02X %02X", q.time, q.key, q.bytes, ((BYTE*)q.data)[0], ((BYTE*)q.data)[1], ((BYTE*)q.data)[2], ((BYTE*)q.data)[3]); } Piece* k = NULL; if (n > 0 && q.bytes <= 0) continue; while (n > 0 && (k = (Piece*)malloc(sizeof(Piece) + q.bytes)) == NULL && !shut && seekTo < 0) Sleep(20); if (k) { k->next = NULL; k->at = q.time; k->span = q.span; k->key = q.key; k->bytes = q.bytes; memcpy(k->data, q.data, q.bytes); }
            EnterCriticalSection(&door); if (seekTo >= 0) { free(k); k = NULL; } else if (n <= 0) { over = true; if (film.failed && !shut) broken = 1; } if (k) { Stream& s = q.track == picture.track ? picture : sound; if ((q.track == picture.track || q.track == sound.track) && s.chosen && !(thin && q.track == picture.track && !k->key)) { if (s.last) s.last->next = k; else s.first = k; s.last = k; waiting += k->bytes; } else free(k); } LeaveCriticalSection(&door);
        }
    }
};
inline ULONG WINAPI Stream::AddRef() { return s.AddRef(); } inline ULONG WINAPI Stream::Release() { return s.Release(); } inline HRESULT WINAPI Stream::GetMediaSource(IMFMediaSource** o) { *o = &s; s.AddRef(); return S_OK; }   // the streams live and die with their source
inline HRESULT WINAPI Stream::RequestSample(IUnknown* t) { EnterCriticalSection(&s.door); HRESULT hr = S_OK; if (s.shut) hr = SHUT; else if (s.state == 0) hr = WRONG_STATE; else if (ended) hr = 0xC00D3E84; else if (asked == 64) hr = 0xC00D36B2; else { if (t) t->AddRef(); token[asked++] = t; } LeaveCriticalSection(&s.door); SetEvent(s.bell); return hr; }
}

// ---- what Jupiter asks for
static void* source(const char* path, void*) { media_reader::Source* s = new media_reader::Source; if (SUCCEEDED(s->open(path))) return (IMFMediaSource*)s; s->Release(); return NULL; }
static void* decoder(DWORD kind, void*) { return (IMFTransform*)new media_supply::Supply(kind); }
static int busy(void*) { return inUse + engineInUse; } static void stats(JupiterFilmStats* s, void*) { const DWORD n = s->size; *s = told; s->size = n; }
bool startFilms() { JupiterFilms f; memset(&f, 0, sizeof f); f.size = sizeof f; f.name = "FFmpeg"; f.source = source; f.decoder = decoder; f.busy = busy; f.stats = stats; f.engine = &filmEngine; mf = jupiter::filmParts(); return mf && jupiter::films(f); }
