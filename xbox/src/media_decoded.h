// Music that a plugin decodes, behind the same Music pages as the console's own player: media_music.h asks here when the plugin's formats are in the list. One thread
// decodes about three seconds ahead and hands songs over without a gap. The worker gives it orders and waits until they are carried out.
#pragma once
#include <xaudio2.h>
// A song may also come from somewhere else (a plugin with a music server). Then opening it takes steps: ask, wait until enough has come, decode. The thread never waits inside a step, so pause, stop and next work at any moment.
namespace media_decoded
{
using media_files::Song;
enum { BUFFERS = 6, FRAMES = 24000, WIDE = 6 }; enum Order { NOTHING, PLAY, STOP, NEXT, BEFORE, PAUSE, GO_ON, ARRANGE, JUMP, MOVE, DROP };
static IXAudio2* engine;                                                                // sound.h's, given by main() once it runs; the music has its own way to the loudspeakers, past the volume of the interface
static volatile LONG playing, paused, change, lists; static Song now; static DWORD began;                          // what is heard; lists goes up with every new order of play. "now" is written under door
static CRITICAL_SECTION door, turn; static HANDLE bell, answer; static volatile LONG order_; static DWORD result; static bool begun;
static Song* list; static int whole, count, *way, at, heard; static int wantAt, wantTo; static DWORD edited; static int wantFirst; static bool wantShuffle; static volatile LONG repeat;   // whole: how many are in list; count: how many of them are still in way, the user can take some out; edited: when the user last did; way: the order of play, places in list; at: the place in way that is decoded now; heard: the song that is heard, its place in list
static IXAudio2SourceVoice* voice; static short* store; static int fill_; static DWORD rate, channels; static plugins::Sound current; static bool open_, end; static int misses; static bool asked, gone; static DWORD askedAt, dry, pausedAt; static volatile LONG lost;   // asked: the song at "at" is on its way; gone: the server does not answer; dry: since when nothing is heard because nothing came; lost: the worker tells the user
enum { ERROR_NO_SOURCE = 0xE0004A01, KEEP = 96 * 1024 };

static CRITICAL_SECTION ear; static struct { UINT64 from; int frames; const short* p; } laid[BUFFERS]; static UINT64 laidAll;   // for listen(): which samples of the voice lie in which buffer
static volatile float gain = 1; static float given;                                      // the volume wanted, and the one the voice has
static void level() { const float g = gain; if (voice && g != given) { voice->SetVolume(g); given = g; } }
static bool make(DWORD r, DWORD c)                                                       // the voice for this kind of sound
{
    if (voice && r == rate && c == channels) return true; struct Hold { Hold() { EnterCriticalSection(&ear); } ~Hold() { LeaveCriticalSection(&ear); } } hold; ZeroMemory(laid, sizeof laid); laidAll = 0; if (voice) { voice->Stop(0); voice->FlushSourceBuffers(); voice->DestroyVoice(); voice = NULL; } if (!engine) return false;
    WAVEFORMATEX w; ZeroMemory(&w, sizeof w); w.wFormatTag = WAVE_FORMAT_PCM; w.nChannels = (WORD)c;   // six channels: left, right, centre, low, back left, back right, as XAudio2 takes them without being told
     w.nSamplesPerSec = r; w.wBitsPerSample = 16; w.nBlockAlign = (WORD)(c * 2); w.nAvgBytesPerSec = r * w.nBlockAlign; if (FAILED(engine->CreateSourceVoice(&voice, &w))) { voice = NULL; return false; } rate = r; channels = c; given = -1; level(); voice->Start(0); return true;
}
static void silence() { if (voice) { voice->Stop(0); voice->FlushSourceBuffers(); for (int i = 0; i < 200; i++) { XAUDIO2_VOICE_STATE s; voice->GetState(&s); if (!s.BuffersQueued) { EnterCriticalSection(&ear); ZeroMemory(laid, sizeof laid); laidAll = s.SamplesPlayed; LeaveCriticalSection(&ear); break; } Sleep(1); } } }
static void shut() { if (open_ || asked) plugins::soundClose(current); open_ = asked = false; }
static int placeOf(int song) { for (int i = 0; i < count; i++) if (way[i] == song) return i; return 0; }
static void show(int song) { heard = song; EnterCriticalSection(&door); now = list[song]; began = GetTickCount(); LeaveCriticalSection(&door); InterlockedIncrement(&change); }
enum Got { NONE, COMING, OPENED };
static Got openAt()                                                                      // the song at "at", or the next one that can be played
{
    while (misses < count)
    {
        const char* path = list[way[at]].path; if (!asked && !(gone && plugins::remote(path))) { if (plugins::soundAsk(path, current)) { asked = true; askedAt = GetTickCount(); } else plugins::soundClose(current); }
        if (asked)
        {
            int r = plugins::soundReady(current); if (r >= 0 && r < plugins::FIRST) { if (GetTickCount() - askedAt < 20000) return COMING; r = JUPITER_NO_SERVER; } if (r == JUPITER_NO_SERVER) { gone = true; InterlockedExchange(&lost, 1); }
            asked = false; if (r != JUPITER_NO_SERVER && r != JUPITER_NO_SONG) { if (plugins::soundBegin(path, current)) { open_ = true; gone = false; misses = 0; return OPENED; } } else plugins::soundClose(current);
        }
        sys::logf("media: passed over %s\n", path); misses++; if (++at >= count) { if (!repeat) return NONE; at = 0; }
    }
    return NONE;
}
static bool queued(DWORD& n, int& song) { XAUDIO2_VOICE_STATE s; if (!voice) { n = 0; return false; } voice->GetState(&s); n = s.BuffersQueued; song = (int)s.pCurrentBufferContext - 1; return n != 0; }
static void later(DWORD ms) { EnterCriticalSection(&door); began += ms; LeaveCriticalSection(&door); }   // so long nothing was heard: the clock of the song
static void quiet() { silence(); shut(); end = true; dry = 0; if (playing || paused) { InterlockedExchange(&playing, 0); InterlockedExchange(&paused, 0); InterlockedIncrement(&change); } }
static bool begin()                                                                      // from "at" on, at once
{
    silence(); shut(); end = gone = false; misses = 0; dry = 0; InterlockedExchange(&lost, 0); Got g; for (const DWORD t = GetTickCount(); (g = openAt()) == COMING; Sleep(10)) if (GetTickCount() - t > 12000) { gone = true; g = NONE; break; }
    if (g != OPENED || !make(current.about.rate, current.about.channels)) { quiet(); return false; } voice->Start(0); InterlockedExchange(&paused, 0); InterlockedExchange(&playing, 1); show(way[at]); return true;
}
static bool feed()                                                                       // one more buffer. false: nothing to do just now
{
    if (end) return false; if (!open_) { if (!asked) { if (++at >= count) { if (!repeat) { at = count - 1; end = true; return false; } at = 0; } misses = 0; } const Got g = openAt(); if (g == COMING) return false; if (g == NONE) { end = true; return false; } }
    if (current.about.rate != rate || current.about.channels != channels) { DWORD n; int p; if (queued(n, p)) return false; if (!make(current.about.rate, current.about.channels)) { end = true; return false; } }   // another kind of sound: when the last one is over
    bool over = false; if (current.from >= 0) { const int r = plugins::soundReady(current); const Song& s = list[way[at]]; const int need = s.ms > 1000 && current.in.size > 0 ? max((int)KEEP, min(1 << 20, (int)(current.in.size / s.ms * 600))) : KEEP; if (r >= 0 && r < need) return false; if (r == JUPITER_NO_SERVER || r == JUPITER_NO_SONG) { over = true; gone = r == JUPITER_NO_SERVER; if (gone) InterlockedExchange(&lost, 1); } }   // half a second of it must be there, so that the decoder never waits for the network
    short* to = store + fill_ * FRAMES * WIDE; int have = 0; while (have < FRAMES && !over) { const int n = plugins::soundRead(current, to + have * channels, FRAMES - have); if (n <= 0) { over = true; break; } have += n; }
    if (have) { XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.pAudioData = (BYTE*)to; b.AudioBytes = have * channels * 2; b.pContext = (void*)(way[at] + 1); if (SUCCEEDED(voice->SubmitSourceBuffer(&b))) { EnterCriticalSection(&ear); laid[fill_].from = laidAll; laid[fill_].frames = have; laid[fill_].p = to; laidAll += have; LeaveCriticalSection(&ear); fill_ = (fill_ + 1) % BUFFERS; } if (dry) { later(GetTickCount() - dry); dry = 0; } } if (over) shut(); return true;
}
static int listen(short* stereo, int most, DWORD& hz)                                    // any thread: what came out of the loudspeakers since the last call
{
    if (!begun) return 0; static UINT64 last; int n = 0; EnterCriticalSection(&ear); if (voice && playing)
    {
        XAUDIO2_VOICE_STATE s; voice->GetState(&s); const UINT64 now_ = s.SamplesPlayed; if (last > now_ || now_ - last > (UINT64)most) last = now_ > (UINT64)most ? now_ - most : 0; hz = rate;
        for (int i = 0; i < BUFFERS && last < now_; i++) for (int k = 0; k < BUFFERS && last < now_; k++) if (laid[k].p && last >= laid[k].from && last < laid[k].from + laid[k].frames) { const int at_ = (int)(last - laid[k].from), take = (int)min((UINT64)(laid[k].frames - at_), now_ - last); const short* p = laid[k].p + at_ * channels; for (int j = 0; j < take; j++, p += channels) { stereo[n * 2] = p[0]; stereo[n * 2 + 1] = p[channels > 1]; n++; } last += take; }
        last = now_;
    }
    LeaveCriticalSection(&ear); return n;
}
static void arrange(int first)                                                           // shuffled: the chosen song first, then the others in any order
{
    lists++; { bool* in = new bool[whole]; ZeroMemory(in, whole); for (int i = 0; i < count; i++) in[way[i]] = true; int n = 0; for (int i = 0; i < whole; i++) if (in[i]) way[n++] = i; delete[] in; } const int f = placeOf(first); at = f; if (!wantShuffle) return; static DWORD x; x ^= GetTickCount() | 1; way[f] = way[0]; way[0] = first; for (int i = count - 1; i > 1; i--) { x = x * 1664525 + 1013904223; const int j = 1 + (x >> 8) % i; const int t = way[i]; way[i] = way[j]; way[j] = t; } at = 0;
}
static DWORD WINAPI player(void*)
{
    for (;;)
    {
        WaitForSingleObject(bell, playing ? 60 : INFINITE); const LONG o = order_;
        if (o)
        {
            result = 0; switch (o)
            {
            case PLAY: arrange(wantFirst); { const int want = way[at]; if (!begin() || way[at] != want) result = gone ? ERROR_NO_SOURCE : ERROR_UNSUPPORTED_TYPE; } break;
            case ARRANGE: if (count && (playing || paused)) { const int ahead = way[min(at, count - 1)]; arrange(heard); if (ahead != heard) { at = placeOf(ahead); if (wantShuffle && at > 1) { way[at] = way[1]; way[1] = ahead; at = 1; } } } break;   // the next song may be decoded already: then it stays the next one
            case JUMP: if (count && (playing || paused) && wantAt >= 0 && wantAt < count) { at = wantAt; begin(); } break;
            case MOVE: case DROP:                                                        // the song after this one may be decoded already: then it stays where it is until it is heard
            {
                const int h = placeOf(heard), k = wantAt; if (!(playing || paused) || k < 0 || k >= count || at != h && (k == at || o == MOVE && wantTo == at)) { result = ERROR_BUSY; break; }
                if (o == MOVE) { if (wantTo < 0 || wantTo >= count) break; const int t = way[k], next = way[at]; way[k] = way[wantTo]; way[wantTo] = t; at = placeOf(next); }
                else { const bool it = k == h, rest = paused != 0; memmove(way + k, way + k + 1, (count - k - 1) * sizeof(int)); count--; if (!count) { quiet(); break; } if (it) { at = k < count ? k : 0; if (begin() && rest) { voice->Stop(0); InterlockedExchange(&playing, 0); InterlockedExchange(&paused, 1); pausedAt = GetTickCount(); } } else if (at > k) at--; }
                edited = GetTickCount(); lists++; InterlockedIncrement(&change); break;
            }
            case STOP: quiet(); break; case PAUSE: if (playing) { voice->Stop(0); InterlockedExchange(&playing, 0); InterlockedExchange(&paused, 1); InterlockedIncrement(&change); pausedAt = GetTickCount(); } break; case GO_ON: if (paused) { later(GetTickCount() - pausedAt); if (dry) dry = GetTickCount(); voice->Start(0); InterlockedExchange(&paused, 0); InterlockedExchange(&playing, 1); InterlockedIncrement(&change); } break;
            case NEXT: case BEFORE: if (count && (playing || paused)) { at = placeOf(heard) + (o == NEXT ? 1 : -1); if (at >= count) at = 0; if (at < 0) at = count - 1; begin(); } break;
            }
            InterlockedExchange(&order_, NOTHING); SetEvent(answer);
        }
        if (!playing) continue; level(); DWORD n; int song = -1; queued(n, song); if (n && song >= 0 && song < whole && song != heard) show(song); bool more = true; for (int i = 0; n < BUFFERS && i < 2 && !order_ && more; i++) { more = feed(); queued(n, song); } if (n < BUFFERS && !end && more) SetEvent(bell);
        if (!n && end) quiet(); else if (!n && !more && !dry) dry = GetTickCount();
    }
}
static DWORD tell(Order o)                                                               // worker
{
    if (!begun) return ERROR_NOT_READY; EnterCriticalSection(&turn); ResetEvent(answer); InterlockedExchange(&order_, o); SetEvent(bell); WaitForSingleObject(answer, INFINITE); const DWORD e = result; LeaveCriticalSection(&turn); return e;
}
static DWORD play(const Song* const* s, int n, int first, bool shuffle)
{
    if (!begun || !engine || n < 1) return ERROR_NOT_READY; tell(STOP); media_image::toss(list); delete[] way; list = (Song*)media_image::big(n * sizeof(Song)); way = new int[n]; count = 0; if (!list) return ERROR_OUTOFMEMORY; for (int i = 0; i < n; i++) { list[i] = *s[i]; way[i] = i; } count = whole = n; wantFirst = first; wantShuffle = shuffle; return tell(PLAY);
}
static DWORD edit(Order o, int k, int to = 0) { wantAt = k; wantTo = to; return tell(o); }
static void behave(bool shuffle) { if (shuffle != wantShuffle) { wantShuffle = shuffle; tell(ARRANGE); } }
static bool active() { return playing || paused; }
static void dropped(int) { if (begun) tell(STOP); }                                      // the plugin goes: nothing of it may stay open
static void load()
{
    InitializeCriticalSection(&door); InitializeCriticalSection(&turn); InitializeCriticalSection(&ear); bell = CreateEvent(NULL, FALSE, FALSE, NULL); answer = CreateEvent(NULL, FALSE, FALSE, NULL); store = (short*)media_image::big(BUFFERS * FRAMES * WIDE * 2); if (!store) return; plugins::dropped = dropped;
    HANDLE h = CreateThread(NULL, 512 * 1024, player, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h); begun = true;
}
}
