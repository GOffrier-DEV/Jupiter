// The socket for films. XAV, the console's film player, is linked into this program and gets its file readers and its decoders from two functions, XmfCreateMediaSource and XmfCreateDecoder.
// build.ps1 renames them in a copy of their object (the last letter becomes an X), so that XAV calls the two below: the original answers first, and what it cannot do is asked of the plugins.
#pragma once
extern "C" { HRESULT WINAPI MFCreateEventQueue(IUnknown**); HRESULT WINAPI MFCreateMediaType(IUnknown**); HRESULT WINAPI MFCreateAudioMediaType(const WAVEFORMATEX*, IUnknown**); HRESULT WINAPI MFCreateSample(IUnknown**); HRESULT WINAPI MFCreateMemoryBuffer(DWORD, IUnknown**); HRESULT WINAPI MFCreateStreamDescriptor(DWORD, DWORD, IUnknown**, IUnknown**); HRESULT WINAPI MFCreatePresentationDescriptor(DWORD, IUnknown**, IUnknown**); }
#include "../../plugins/ffmpeg/mf.h"
struct IMFByteStream; struct IPropertyStore; struct XmfPlayerCodecPackLoadFailureInfo; enum XmfDecoderType { XmfDecoder_ }; enum XmfMediaSourceType { XmfSource_ };
namespace media_supply
{
struct Made { volatile LONG kind, plugin; IMFTransform* volatile it; }; static Made made[2];   // the decoders of this film, picture and sound. "it" is held only until its formats were read
static volatile LONG listening;                                                          // a film is open: what XAV makes after it was closed is not kept
static void note(int i, DWORD kind, bool plugin, IMFTransform* t) { if (!listening) t = NULL; if (t) t->AddRef(); IMFTransform* was = (IMFTransform*)InterlockedExchangePointer((void* volatile*)&made[i].it, t); if (was) was->Release(); if (t && !listening) { t = (IMFTransform*)InterlockedExchangePointer((void* volatile*)&made[i].it, NULL); if (t) t->Release(); } made[i].kind = (LONG)kind; made[i].plugin = plugin; }
static volatile LONG reader;                                                             // 1: the plugin reads the file
static void clear() { note(0, 0, false, NULL); note(1, 0, false, NULL); reader = 0; }
static char path[500]; static volatile LONG always;                                      // the film that is being opened; always: XAV's own reader has failed with it
static const JupiterMf parts = { sizeof(JupiterMf), MFCreateEventQueue, MFCreateMediaType, MFCreateAudioMediaType, MFCreateSample, MFCreateMemoryBuffer, MFCreateStreamDescriptor, MFCreatePresentationDescriptor };
}
HRESULT XmfCreateDecodeX(const GUID& major, const GUID& kind, XmfMediaSourceType from, XmfPlayerCodecPackLoadFailureInfo* why, IMFTransform** out, bool* flag, XmfDecoderType* type);
HRESULT XmfCreateDecoder(const GUID& major, const GUID& kind, XmfMediaSourceType from, XmfPlayerCodecPackLoadFailureInfo* why, IMFTransform** out, bool* flag, XmfDecoderType* type)
{
    HRESULT hr = XmfCreateDecodeX(major, kind, from, why, out, flag, type); const bool sound = (major == MFMediaType_Audio) != 0; for (int k = 1; k <= 2 && !sound && hr == (HRESULT)0xC00DF242; k++) hr = XmfCreateDecodeX(major, kind, (XmfMediaSourceType)k, why, out, flag, type);   // it has the decoder, but does not allow it in this kind of file: ask as if it were an MP4 or an AVI
    if (SUCCEEDED(hr) && out && *out) media_supply::note(sound, kind.Data1, false, *out); else if (sound) if (void* p = plugins::filmPart(NULL, kind.Data1)) { *out = (IMFTransform*)p; if (flag) *flag = false; if (type) *type = (XmfDecoderType)5; hr = S_OK; media_supply::note(1, kind.Data1, true, *out); }   // 5: what it says for Dolby, a sound decoder like any other
    sys::logf("media: %s %08X, decoder %08X\n", sound ? "sound" : "picture", kind.Data1, hr); return hr;
}
HRESULT XmfCreateMediaSourcX(IMFByteStream* file, DWORD flags, IMFMediaSource** out, XmfPlayerCodecPackLoadFailureInfo* why, XmfMediaSourceType* type, IPropertyStore* wishes);
HRESULT XmfCreateMediaSource(IMFByteStream* file, DWORD flags, IMFMediaSource** out, XmfPlayerCodecPackLoadFailureInfo* why, XmfMediaSourceType* type, IPropertyStore* wishes)
{
    HRESULT hr = E_FAIL; if (!media_supply::always && SUCCEEDED(hr = XmfCreateMediaSourcX(file, flags, out, why, type, wishes))) return hr; void* p = _strnicmp(media_supply::path, "http", 4) ? plugins::filmPart(media_supply::path, 0) : NULL; sys::logf("media: XAV cannot open this (%08X), a plugin %s\n", hr, p ? "can" : "cannot either"); if (!p) return hr;
    *out = (IMFMediaSource*)p; if (type) *type = (XmfMediaSourceType)1; media_supply::reader = 1; return S_OK;     // 1: what it says for an MP4
}
