// Music that a plugin decodes, behind the same Music pages as the console's own player: media_music.h asks here when the plugin's formats are in the list. One thread
// decodes about three seconds ahead and hands songs over without a gap. The worker gives it orders and waits until they are carried out.
#pragma once
#include <xaudio2.h>
namespace media_decoded
{
using media_files::Song;
enum { BUFFERS = 6, FRAMES = 24000, WIDE = 6 }; enum Order { NOTHING, PLAY, STOP, NEXT, BEFORE, PAUSE, GO_ON, ARRANGE };
static IXAudio2* engine;                                                                // sound.h's, given by main() once it runs; the music has its own way to the loudspeakers, past the volume of the interface
static volatile LONG playing, paused, change; static Song now;                          // what is heard. "now" is written under door
static CRITICAL_SECTION door, turn; static HANDLE bell, answer; static volatile LONG order_; static DWORD result; static bool begun;
static Song* list; static int count, *way, at, heard; static int wantFirst; static bool wantShuffle; static volatile LONG repeat;   // way: the order of play, places in list; at: the place in way that is decoded now; heard: the song that is heard, its place in list
static IXAudio2SourceVoice* voice; static short* store; static int fill_; static DWORD rate, channels; static plugins::Sound current; static bool open_, end; static int misses;

static bool make(DWORD r, DWORD c)                                                       // the voice for this kind of sound
{
    if (voice && r == rate && c == channels) return true; if (voice) { voice->Stop(0); voice->FlushSourceBuffers(); voice->DestroyVoice(); voice = NULL; } if (!engine) return false;
    WAVEFORMATEX w; ZeroMemory(&w, sizeof w); w.wFormatTag = WAVE_FORMAT_PCM; w.nChannels = (WORD)c;   // six channels: left, right, centre, low, back left, back right, as XAudio2 takes them without being told
     w.nSamplesPerSec = r; w.wBitsPerSample = 16; w.nBlockAlign = (WORD)(c * 2); w.nAvgBytesPerSec = r * w.nBlockAlign; if (FAILED(engine->CreateSourceVoice(&voice, &w))) { voice = NULL; return false; } rate = r; channels = c; voice->Start(0); return true;
}
static void silence() { if (voice) { voice->Stop(0); voice->FlushSourceBuffers(); for (int i = 0; i < 200; i++) { XAUDIO2_VOICE_STATE s; voice->GetState(&s); if (!s.BuffersQueued) break; Sleep(1); } } }
static void shut() { if (open_) { plugins::soundClose(current); open_ = false; } }
static int placeOf(int song) { for (int i = 0; i < count; i++) if (way[i] == song) return i; return 0; }
static void show(int song) { heard = song; EnterCriticalSection(&door); now = list[song]; LeaveCriticalSection(&door); InterlockedIncrement(&change); }
static bool openAt()                                                                     // the song at "at", or the next one that can be played
{
    for (; misses < count; misses++) { if (plugins::soundOpen(list[way[at]].path, current)) { open_ = true; misses = 0; return true; } sys::logf("media: passed over %s\n", list[way[at]].path); if (++at >= count) { if (!repeat) return false; at = 0; } } return false;
}
static bool queued(DWORD& n, int& song) { XAUDIO2_VOICE_STATE s; if (!voice) { n = 0; return false; } voice->GetState(&s); n = s.BuffersQueued; song = (int)s.pCurrentBufferContext - 1; return n != 0; }
static void quiet() { silence(); shut(); end = true; if (playing || paused) { InterlockedExchange(&playing, 0); InterlockedExchange(&paused, 0); InterlockedIncrement(&change); } }
static bool begin()                                                                      // from "at" on, at once
{
    silence(); shut(); end = false; misses = 0; if (!openAt() || !make(current.about.rate, current.about.channels)) { quiet(); return false; } voice->Start(0); InterlockedExchange(&paused, 0); InterlockedExchange(&playing, 1); show(way[at]); return true;
}
static void feed()                                                                       // one more buffer
{
    if (end) return; if (!open_) { if (++at >= count) { if (!repeat) { at = count - 1; end = true; return; } at = 0; } if (!openAt()) { end = true; return; } }
    if (current.about.rate != rate || current.about.channels != channels) { DWORD n; int p; if (queued(n, p)) return; if (!make(current.about.rate, current.about.channels)) { end = true; return; } }   // another kind of sound: when the last one is over
    short* to = store + fill_ * FRAMES * WIDE; int have = 0; bool over = false; while (have < FRAMES) { const int n = plugins::soundRead(current, to + have * channels, FRAMES - have); if (n <= 0) { over = true; break; } have += n; }
    if (have) { XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.pAudioData = (BYTE*)to; b.AudioBytes = have * channels * 2; b.pContext = (void*)(way[at] + 1); if (SUCCEEDED(voice->SubmitSourceBuffer(&b))) fill_ = (fill_ + 1) % BUFFERS; } if (over) shut();
}
static void arrange(int first)                                                           // shuffled: the chosen song first, then the others in any order
{
    for (int i = 0; i < count; i++) way[i] = i; at = first; if (!wantShuffle) return; static DWORD x; x ^= GetTickCount() | 1; way[0] = first; way[first] = 0; for (int i = count - 1; i > 1; i--) { x = x * 1664525 + 1013904223; const int j = 1 + (x >> 8) % i; const int t = way[i]; way[i] = way[j]; way[j] = t; } at = 0;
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
            case PLAY: arrange(wantFirst); { const int want = way[at]; if (!begin()) result = ERROR_UNSUPPORTED_TYPE; else if (way[at] != want) result = ERROR_UNSUPPORTED_TYPE; } break;
            case ARRANGE: if (count && (playing || paused)) { const int ahead = way[min(at, count - 1)]; arrange(heard); if (ahead != heard) { at = placeOf(ahead); if (wantShuffle && at > 1) { way[at] = way[1]; way[1] = ahead; at = 1; } } } break;   // the next song may be decoded already: then it stays the next one
            case STOP: quiet(); break; case PAUSE: if (playing) { voice->Stop(0); InterlockedExchange(&playing, 0); InterlockedExchange(&paused, 1); InterlockedIncrement(&change); } break; case GO_ON: if (paused) { voice->Start(0); InterlockedExchange(&paused, 0); InterlockedExchange(&playing, 1); InterlockedIncrement(&change); } break;
            case NEXT: case BEFORE: if (count && (playing || paused)) { at = placeOf(heard) + (o == NEXT ? 1 : -1); if (at >= count) at = 0; if (at < 0) at = count - 1; begin(); } break;
            }
            InterlockedExchange(&order_, NOTHING); SetEvent(answer);
        }
        if (!playing) continue; DWORD n; int song = -1; queued(n, song); if (n && song >= 0 && song < count && song != heard) show(song); for (int i = 0; n < BUFFERS && i < 2 && !order_; i++) { feed(); queued(n, song); } if (n < BUFFERS && !end) SetEvent(bell);
        if (!n && end) quiet();
    }
}
static DWORD tell(Order o)                                                               // worker
{
    if (!begun) return ERROR_NOT_READY; EnterCriticalSection(&turn); ResetEvent(answer); InterlockedExchange(&order_, o); SetEvent(bell); WaitForSingleObject(answer, INFINITE); const DWORD e = result; LeaveCriticalSection(&turn); return e;
}
static DWORD play(const Song* const* s, int n, int first, bool shuffle)
{
    if (!begun || !engine || n < 1) return ERROR_NOT_READY; tell(STOP); media_image::toss(list); delete[] way; list = (Song*)media_image::big(n * sizeof(Song)); way = new int[n]; count = 0; if (!list) return ERROR_OUTOFMEMORY; for (int i = 0; i < n; i++) list[i] = *s[i]; count = n; wantFirst = first; wantShuffle = shuffle; return tell(PLAY);
}
static void behave(bool shuffle) { if (shuffle != wantShuffle) { wantShuffle = shuffle; tell(ARRANGE); } }
static bool active() { return playing || paused; }
static void dropped(int) { if (begun) tell(STOP); }                                      // the plugin goes: nothing of it may stay open
static void load()
{
    InitializeCriticalSection(&door); InitializeCriticalSection(&turn); bell = CreateEvent(NULL, FALSE, FALSE, NULL); answer = CreateEvent(NULL, FALSE, FALSE, NULL); store = (short*)media_image::big(BUFFERS * FRAMES * WIDE * 2); if (!store) return; plugins::dropped = dropped;
    HANDLE h = CreateThread(NULL, 512 * 1024, player, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 3); ResumeThread(h); CloseHandle(h); begun = true;
}
}
