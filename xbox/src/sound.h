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
static void play(int c, float volume, float pitch = 1, float pan = 0)
{
    if (!on) return;
    for (int i = 0; i < VOICES; i++)
    {
        XAUDIO2_VOICE_STATE st; voice[i]->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED); if (st.BuffersQueued) continue;
        float m[8] = { 0 }; if (speakers > 1) { const float a = (pan + 1) * .7853982f; m[0] = cosf(a); m[1] = sinf(a); } else m[0] = 1;
        XAUDIO2_BUFFER b; ZeroMemory(&b, sizeof b); b.Flags = XAUDIO2_END_OF_STREAM; b.pAudioData = data + clip[c].offset; b.AudioBytes = clip[c].bytes;
        voice[i]->SetOutputMatrix(NULL, 1, speakers, m); voice[i]->SetVolume(volume); voice[i]->SetFrequencyRatio(pitch < .5f ? .5f : pitch > 2 ? 2.0f : pitch);
        if (SUCCEEDED(voice[i]->SubmitSourceBuffer(&b))) voice[i]->Start(0); return;
    }
}
static float rnd() { static unsigned r = 0x51f0a3u; r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); }

static void update(const Frame& f)
{
    if (!on) return;
    { static float film; static bool stopped; film = sys::resting ? film + f.dt : 0; if (film > 1.5f != stopped) { stopped = !stopped; if (stopped) engine->StopEngine(); else engine->StartEngine(); } if (stopped) return; }   // the click that opened the film is heard to its end
    static int jumps, lastRadio, lastGroan; static float level, loud = 1, rush = -1, pitch = 1, wasT, radioIn = 14, groanIn = 24; const Flight& fl = f.dir->fl;
    { static float set = -1; const float to = settings::volume(); loud += (to - loud) * min(1.0f, f.dt * 4); if (fabsf(to - loud) < .002f) loud = to; if (loud != set) master->SetVolume(set = loud); }   // glides, so neither a step nor the user's music clicks
    { const float to = media::sounding() ? 0.0f : 1.0f; if (level != to) { level = level < to ? min(to, level + f.dt / 4) : max(to, level - f.dt); bed->SetVolume(.14f * level * level); } }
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
