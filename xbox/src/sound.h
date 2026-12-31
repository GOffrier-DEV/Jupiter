// Faint sound: a deep-space bed, now and then a lost transmission or a hull giving way far off, soft interface knocks, a muffled jump.
// Clips come from tools/sound.mjs. If audio cannot start, the program runs on in silence.
#pragma once
#include <xaudio2.h>
namespace sound
{
enum { BED, MOVE, TAB, SELECT, BACK, WHOOSH, LAND, RADIO, GROAN = RADIO + 3, CLIPS = GROAN + 3, VOICES = 8 };
static const float kPeak = .60f;                                                         // the rush in WHOOSH is loudest this many seconds in
struct Clip { DWORD offset, bytes, channels, samples; };
static bool on; static const BYTE* data; static Clip clip[CLIPS]; static UINT speakers;
static IXAudio2* engine; static IXAudio2MasteringVoice* out; static IXAudio2SubmixVoice* master;   // master: all sounds of the interface and the scene together, with the volume from the settings. The music of media_decoded.h goes to "out" directly
static IXAudio2SourceVoice *bed, *voice[VOICES];

static WAVEFORMATEX format(DWORD channels, DWORD rate)
{
    WAVEFORMATEX w; ZeroMemory(&w, sizeof w); w.wFormatTag = WAVE_FORMAT_PCM; w.nChannels = (WORD)channels; w.nSamplesPerSec = rate; w.wBitsPerSample = 16;
    w.nBlockAlign = (WORD)(channels * 2); w.nAvgBytesPerSec = rate * w.nBlockAlign; return w;
}
static bool start()                                                                      // hardware threads 4 and 5 do the mixing, the game loop stays on 0
{
    if (FAILED(XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) || !engine) { engine = NULL; return false; }
    if (FAILED(engine->CreateMasteringVoice(&out))) return false;
    XAUDIO2_VOICE_DETAILS vd; ZeroMemory(&vd, sizeof vd); out->GetVoiceDetails(&vd); speakers = vd.InputChannels; if (!speakers || speakers > 8) return false; if (FAILED(engine->CreateSubmixVoice(&master, speakers, vd.InputSampleRate))) return false; XAUDIO2_SEND_DESCRIPTOR sd = { 0, master }; XAUDIO2_VOICE_SENDS to = { 1, &sd };
    DWORD size; const BYTE* file = readFile("game:\\media\\sound.bin", size); const DWORD* h = (const DWORD*)file; if (h[0] != 0x534e4431 || h[1] != CLIPS) die("sound.bin layout");
    data = file; memcpy(clip, file + 16, sizeof clip); if (clip[CLIPS - 1].offset + clip[CLIPS - 1].bytes != size) die("sound.bin size");
    const WAVEFORMATEX stereo = format(2, h[2]), mono = format(1, h[2]);
    if (FAILED(engine->CreateSourceVoice(&bed, &stereo, 0, 2.0f, NULL, &to))) return false;
    for (int i = 0; i < VOICES; i++) if (FAILED(engine->CreateSourceVoice(&voice[i], &mono, 0, 2.0f, NULL, &to))) return false;   // all made here, none during play
    XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.pAudioData = data + clip[BED].offset; b.AudioBytes = clip[BED].bytes; b.LoopCount = XAUDIO2_LOOP_INFINITE;
    bed->SetVolume(0); return SUCCEEDED(bed->SubmitSourceBuffer(&b)) && SUCCEEDED(bed->Start(0));
}
static void load()
{
    on = start();                                                                        // on failure the idle engine is left alone: releasing it while its threads are still starting ends in a pure virtual call
    OutputDebugStringA(on ? "sound: running\n" : "sound: no audio, running silent\n");
}
// pan -1 left .. 1 right. A clip is never cut off: with every voice busy the new one is dropped.
static void sample(const BYTE* from, DWORD bytes, float volume, float pitch = 1, float pan = 0)
{
    if (!on) return;
    for (int i = 0; i < VOICES; i++)
    {
        XAUDIO2_VOICE_STATE st; voice[i]->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED); if (st.BuffersQueued) continue;
        float m[8] = { 0 }; if (speakers > 1) { const float a = (pan + 1) * .7853982f; m[0] = cosf(a); m[1] = sinf(a); } else m[0] = 1;
        XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.pAudioData = from; b.AudioBytes = bytes;
        voice[i]->SetOutputMatrix(NULL, 1, speakers, m); voice[i]->SetVolume(volume); voice[i]->SetFrequencyRatio(pitch < .5f ? .5f : pitch > 2 ? 2.0f : pitch);
        if (SUCCEEDED(voice[i]->SubmitSourceBuffer(&b))) voice[i]->Start(0); return;
    }
}
// The sounds of the Blades look are the old dashboard's own files, XMA of the first kind. XAudio2 takes the second kind: the sound in them is the same, only the four bytes at the head of each packet say other things.
struct Old { XMA2WAVEFORMATEX w; const BYTE* at; DWORD bytes; }; static Old old_[blades::CUES]; static IXAudio2SourceVoice* oldVoice[2][4]; static int oldState;   // oldVoice: for one and for two channels
static DWORD small32(const BYTE* p) { return p[0] | p[1] << 8 | p[2] << 16 | p[3] << 24; }
static bool readOld(Old& o, const BYTE* f, DWORD size, BYTE*& room)                      // room: memory the decoder can reach, whole packets
{
    if (size < 60 || memcmp(f, "RIFF", 4) || memcmp(f + 8, "WAVEfmt ", 8) || small32(f + 16) != 32 || f[20] != 0x65 || f[21] != 1 || memcmp(f + 52, "data", 4)) return false; const DWORD n = small32(f + 56), packs = n / 2048, bits = 2044 * 8, all = packs * bits; const BYTE* d = f + 60; if (!packs || n % 2048 || 60 + n > size || packs > 32) return false;
    #define BIT(p) (d[(p) / bits * 2048 + 4 + (p) % bits / 8] >> (7 - (p) % 8) & 1)
    DWORD count[32] = { 0 }, frames = 0; for (DWORD p = (d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3]) >> 11 & 0x7fff; p + 15 <= all;) { DWORD l = 0; for (int i = 0; i < 15; i++) l = l << 1 | BIT(p + i); if (l < 15 || l == 0x7fff || p + l > all) break; count[p / bits]++; frames++; p += l; }
    #undef BIT
    DWORD* to = (DWORD*)room; o.at = room; o.bytes = n; room += n; for (DWORD i = 0; i < n; i += 4) { DWORD v = d[i] << 24 | d[i + 1] << 16 | d[i + 2] << 8 | d[i + 3]; if (i % 2048 == 0) v = count[i / 2048] << 26 | (v & 0x03fff800) | 1 << 8; to[i / 4] = v; }
    XMA2WAVEFORMATEX& w = o.w; ZeroMemory(&w, sizeof w); w.wfx = format(f[49], small32(f + 36)); w.wfx.wFormatTag = WAVE_FORMAT_XMA2; w.wfx.cbSize = sizeof w - sizeof(WAVEFORMATEX); w.NumStreams = 1; w.ChannelMask = f[49] == 2 ? 3 : 4; w.SamplesEncoded = w.PlayLength = frames * 512; w.BytesPerBlock = 65536; w.EncoderVersion = 4; w.BlockCount = 1; return frames && (f[49] == 1 || f[49] == 2);
}
static bool getOld()
{
    DWORD all = 0; for (int i = 0; i < blades::CUES; i++) all += blades::sound[i].bytes; BYTE* room = (BYTE*)XPhysicalAlloc(all, MAXULONG_PTR, 2048, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!room) return false; XAUDIO2_SEND_DESCRIPTOR sd = { 0, master }; XAUDIO2_VOICE_SENDS to = { 1, &sd };
    for (int i = 0; i < blades::CUES; i++) if (!readOld(old_[i], blades::sound[i].at, blades::sound[i].bytes, room)) return false; __sync();
    for (int c = 0; c < 2; c++) { const Old* o = NULL; for (int i = 0; i < blades::CUES && !o; i++) if (old_[i].w.wfx.nChannels == c + 1) o = &old_[i]; for (int k = 0; k < 4 && o; k++) if (FAILED(engine->CreateSourceVoice(&oldVoice[c][k], &o->w.wfx, 0, 2.0f, NULL, &to))) return false; } return true;
}
static void playOld(int c)
{
    if (!on || !oldState && ((oldState = getOld() ? 1 : -1) < 0 ? (sys::logf("sound: the old dashboard's files cannot be played\n"), true) : false) || oldState < 0) return; const Old& o = old_[c]; const int two = o.w.wfx.nChannels == 2;
    for (int k = 0; k < 4; k++)
    {
        IXAudio2SourceVoice* v = oldVoice[two][k]; XAUDIO2_VOICE_STATE st; v->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED); if (st.BuffersQueued) continue; float m[16] = { 0 }; if (speakers == 1) m[0] = m[1] = two ? .5f : 1; else if (two) { m[0] = 1; m[3] = 1; } else m[0] = m[1] = 1;   // for every loudspeaker: how much of each channel
        XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.pAudioData = o.at; b.AudioBytes = o.bytes; b.PlayLength = o.w.PlayLength; v->SetOutputMatrix(NULL, two + 1, speakers, m); v->SetVolume(blades::loudness(c)); if (SUCCEEDED(v->SubmitSourceBuffer(&b))) v->Start(0); return;
    }
}
static void play(int c, float volume, float pitch = 1, float pan = 0) { sample(data + clip[c].offset, clip[c].bytes, volume, pitch, pan); }
static float rnd() { static unsigned r = 0x51f0a3u; r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); }

static void update(const Frame& f)
{
    if (!on) return;
    { static float film; static bool stopped; film = sys::resting ? film + f.dt : 0; if (film > 1.5f != stopped) { stopped = !stopped; if (stopped) engine->StopEngine(); else engine->StartEngine(); } if (stopped) return; }   // the click that opened the film is heard to its end
    static int jumps, lastRadio, lastGroan; static float level, loud = 1, rush = -1, pitch = 1, wasT, radioIn = 14, groanIn = 24; const Flight& fl = f.dir->fl;
    { static float set = -1; const float to = settings::volume(); loud += (to - loud) * min(1.0f, f.dt * 4); if (fabsf(to - loud) < .002f) loud = to; if (loud != set) master->SetVolume(set = loud); }   // glides, so neither a step nor the user's music clicks
    { const float to = media::sounding() || blades::on() ? 0.0f : 1.0f; if (level != to) { level = level < to ? min(to, level + f.dt / 4) : max(to, level - f.dt); bed->SetVolume(.14f * level * level); } }
    if (blades::on())                                                                    // that look has sounds of its own, and no space around it
    {
        if (hud::heard.move) blades::cue(blades::FOCUS); if (hud::heard.select || hud::heard.ask) blades::cue(blades::SELECT); if (hud::heard.back) blades::cue(blades::BACK); ZeroMemory(&hud::heard, sizeof hud::heard); jumps = f.dir->jumps; rush = -1; wasT = 0;
        for (int i = 0; i < blades::CUES; i++) if (blades::cues >> i & 1) playOld(i); blades::cues = 0; return;
    }
    if (hud::heard.move) play(MOVE, .30f, .97f + .06f * rnd()); if (hud::heard.select) play(SELECT, .26f); if (hud::heard.back) play(BACK, .26f); if (hud::heard.ask) play(SELECT, .20f, .80f);
    ZeroMemory(&hud::heard, sizeof hud::heard);                                          // each is heard once: during a film or a picture the interface rests and does not clear them itself

    const float land = fl.kind == JUMP_SNAP ? .42f : .65f;
    if (f.dir->jumps != jumps)                                                           // time the rush so that it peaks on arrival, whatever kind of jump this is
    {
        jumps = f.dir->jumps; play(TAB, .14f); const float per = (fl.kind == JUMP_SNAP ? .62f : kFlightSeconds) / fl.rate, left = max(.05f, (land - fl.t) * per + (fl.kind == JUMP_WRONG ? .06f * per * (1 / .055f - 1) : 0));
        pitch = kPeak / left; pitch = pitch < .7f ? .7f : pitch > 2 ? 2.0f : pitch; rush = max(0.0f, left - kPeak / pitch); wasT = fl.t;
    }
    if (rush >= 0 && (rush -= f.dt) <= 0) { rush = -1; play(WHOOSH, .10f / sqrtf(pitch), pitch); }
    if (fl.on && wasT < land && fl.t >= land) play(LAND, .30f, .94f + .1f * rnd()); wasT = fl.on ? fl.t : 0;

    if (!media::sounding() && (radioIn -= f.dt) <= 0) { radioIn = 18 + 30 * rnd(); lastRadio = (lastRadio + 1 + (int)(rnd() * 1.99f)) % 3; play(RADIO + lastRadio, .022f + .013f * rnd(), .92f + .14f * rnd(), 1.4f * rnd() - .7f); }
    if (!media::sounding() && (groanIn -= f.dt) <= 0) { groanIn = 30 + 45 * rnd(); lastGroan = (lastGroan + 1 + (int)(rnd() * 1.99f)) % 3; play(GROAN + lastGroan, .045f + .03f * rnd(), .80f + .3f * rnd(), 1.6f * rnd() - .8f); }
}
}
