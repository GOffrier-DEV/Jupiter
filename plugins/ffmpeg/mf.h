// The parts of Media Foundation that the console's film player is made of, as far as a reader and a decoder need them. Microsoft's public interfaces; the order of the functions and
// the numbers were checked against the player itself.
#pragma once
#include <xtl.h>
#include <audiodefs.h>
struct IMFMediaBuffer : IUnknown { virtual HRESULT WINAPI Lock(BYTE** b, DWORD* most, DWORD* now) = 0; virtual HRESULT WINAPI Unlock() = 0; virtual HRESULT WINAPI GetCurrentLength(DWORD* n) = 0; virtual HRESULT WINAPI SetCurrentLength(DWORD n) = 0; virtual HRESULT WINAPI GetMaxLength(DWORD* n) = 0; };
struct IMFAttributes : IUnknown
{
    virtual HRESULT WINAPI GetItem(const GUID&, void*) = 0; virtual HRESULT WINAPI GetItemType(const GUID&, int*) = 0; virtual HRESULT WINAPI CompareItem(const GUID&, const void*, BOOL*) = 0; virtual HRESULT WINAPI Compare(IMFAttributes*, int, BOOL*) = 0; virtual HRESULT WINAPI GetUINT32(const GUID&, UINT32*) = 0; virtual HRESULT WINAPI GetUINT64(const GUID&, UINT64*) = 0;
    virtual HRESULT WINAPI GetDouble(const GUID&, double*) = 0; virtual HRESULT WINAPI GetGUID(const GUID&, GUID*) = 0; virtual HRESULT WINAPI GetStringLength(const GUID&, UINT32*) = 0; virtual HRESULT WINAPI GetString(const GUID&, WCHAR*, UINT32, UINT32*) = 0; virtual HRESULT WINAPI GetAllocatedString(const GUID&, WCHAR**, UINT32*) = 0; virtual HRESULT WINAPI GetBlobSize(const GUID&, UINT32*) = 0;
    virtual HRESULT WINAPI GetBlob(const GUID&, UINT8*, UINT32, UINT32*) = 0; virtual HRESULT WINAPI GetAllocatedBlob(const GUID&, UINT8**, UINT32*) = 0; virtual HRESULT WINAPI GetUnknown(const GUID&, REFIID, void**) = 0; virtual HRESULT WINAPI SetItem(const GUID&, const void*) = 0; virtual HRESULT WINAPI DeleteItem(const GUID&) = 0; virtual HRESULT WINAPI DeleteAllItems() = 0;
    virtual HRESULT WINAPI SetUINT32(const GUID&, UINT32) = 0; virtual HRESULT WINAPI SetUINT64(const GUID&, UINT64) = 0; virtual HRESULT WINAPI SetDouble(const GUID&, double) = 0; virtual HRESULT WINAPI SetGUID(const GUID&, const GUID&) = 0; virtual HRESULT WINAPI SetString(const GUID&, const WCHAR*) = 0; virtual HRESULT WINAPI SetBlob(const GUID&, const UINT8*, UINT32) = 0;
    virtual HRESULT WINAPI SetUnknown(const GUID&, IUnknown*) = 0; virtual HRESULT WINAPI LockStore() = 0; virtual HRESULT WINAPI UnlockStore() = 0; virtual HRESULT WINAPI GetCount(UINT32*) = 0; virtual HRESULT WINAPI GetItemByIndex(UINT32, GUID*, void*) = 0; virtual HRESULT WINAPI CopyAllItems(IMFAttributes*) = 0;
};
struct IMFMediaType : IMFAttributes { virtual HRESULT WINAPI GetMajorType(GUID*) = 0; virtual HRESULT WINAPI IsCompressedFormat(BOOL*) = 0; virtual HRESULT WINAPI IsEqual(IMFMediaType*, DWORD*) = 0; };   // two more follow, not used here
struct IMFAudioMediaType : IMFMediaType {};
struct IMFSample : IMFAttributes
{
    virtual HRESULT WINAPI GetSampleFlags(DWORD*) = 0; virtual HRESULT WINAPI SetSampleFlags(DWORD) = 0; virtual HRESULT WINAPI GetSampleTime(LONGLONG*) = 0; virtual HRESULT WINAPI SetSampleTime(LONGLONG) = 0; virtual HRESULT WINAPI GetSampleDuration(LONGLONG*) = 0; virtual HRESULT WINAPI SetSampleDuration(LONGLONG) = 0; virtual HRESULT WINAPI GetBufferCount(DWORD*) = 0;
    virtual HRESULT WINAPI GetBufferByIndex(DWORD, IMFMediaBuffer**) = 0; virtual HRESULT WINAPI ConvertToContiguousBuffer(IMFMediaBuffer**) = 0; virtual HRESULT WINAPI AddBuffer(IMFMediaBuffer*) = 0; virtual HRESULT WINAPI RemoveBufferByIndex(DWORD) = 0; virtual HRESULT WINAPI RemoveAllBuffers() = 0; virtual HRESULT WINAPI GetTotalLength(DWORD*) = 0; virtual HRESULT WINAPI CopyToBuffer(IMFMediaBuffer*) = 0;
};
struct MftIn { LONGLONG latency; DWORD flags, size, ahead, align; }; struct MftOut { DWORD flags, size, align; }; struct MftData { DWORD stream; IMFSample* sample; DWORD status; IUnknown* events; };
struct IMFTransform : IUnknown
{
    virtual HRESULT WINAPI GetStreamLimits(DWORD*, DWORD*, DWORD*, DWORD*) = 0; virtual HRESULT WINAPI GetStreamCount(DWORD*, DWORD*) = 0; virtual HRESULT WINAPI GetStreamIDs(DWORD, DWORD*, DWORD, DWORD*) = 0; virtual HRESULT WINAPI GetInputStreamInfo(DWORD, MftIn*) = 0; virtual HRESULT WINAPI GetOutputStreamInfo(DWORD, MftOut*) = 0; virtual HRESULT WINAPI GetAttributes(IMFAttributes**) = 0;
    virtual HRESULT WINAPI GetInputStreamAttributes(DWORD, IMFAttributes**) = 0; virtual HRESULT WINAPI GetOutputStreamAttributes(DWORD, IMFAttributes**) = 0; virtual HRESULT WINAPI DeleteInputStream(DWORD) = 0; virtual HRESULT WINAPI AddInputStreams(DWORD, DWORD*) = 0; virtual HRESULT WINAPI GetInputAvailableType(DWORD, DWORD, IMFMediaType**) = 0; virtual HRESULT WINAPI GetOutputAvailableType(DWORD, DWORD, IMFMediaType**) = 0;
    virtual HRESULT WINAPI SetInputType(DWORD, IMFMediaType*, DWORD) = 0; virtual HRESULT WINAPI SetOutputType(DWORD, IMFMediaType*, DWORD) = 0; virtual HRESULT WINAPI GetInputCurrentType(DWORD, IMFMediaType**) = 0; virtual HRESULT WINAPI GetOutputCurrentType(DWORD, IMFMediaType**) = 0; virtual HRESULT WINAPI GetInputStatus(DWORD, DWORD*) = 0; virtual HRESULT WINAPI GetOutputStatus(DWORD*) = 0;
    virtual HRESULT WINAPI SetOutputBounds(LONGLONG, LONGLONG) = 0; virtual HRESULT WINAPI ProcessEvent(DWORD, IUnknown*) = 0; virtual HRESULT WINAPI ProcessMessage(DWORD, ULONG_PTR) = 0; virtual HRESULT WINAPI ProcessInput(DWORD, IMFSample*, DWORD) = 0; virtual HRESULT WINAPI ProcessOutput(DWORD, DWORD, MftData*, DWORD*) = 0;
};
struct IMFMediaTypeHandler : IUnknown { virtual HRESULT WINAPI IsMediaTypeSupported(IMFMediaType*, IMFMediaType**) = 0; virtual HRESULT WINAPI GetMediaTypeCount(DWORD*) = 0; virtual HRESULT WINAPI GetMediaTypeByIndex(DWORD, IMFMediaType**) = 0; virtual HRESULT WINAPI SetCurrentMediaType(IMFMediaType*) = 0; virtual HRESULT WINAPI GetCurrentMediaType(IMFMediaType**) = 0; virtual HRESULT WINAPI GetMajorType(GUID*) = 0; };
struct IMFStreamDescriptor : IMFAttributes { virtual HRESULT WINAPI GetStreamIdentifier(DWORD*) = 0; virtual HRESULT WINAPI GetMediaTypeHandler(IMFMediaTypeHandler**) = 0; };
struct IMFPresentationDescriptor : IMFAttributes { virtual HRESULT WINAPI GetStreamDescriptorCount(DWORD*) = 0; virtual HRESULT WINAPI GetStreamDescriptorByIndex(DWORD, BOOL*, IMFStreamDescriptor**) = 0; virtual HRESULT WINAPI SelectStream(DWORD) = 0; virtual HRESULT WINAPI DeselectStream(DWORD) = 0; virtual HRESULT WINAPI Clone(IMFPresentationDescriptor**) = 0; };
struct MfValue { WORD kind, a, b, c; union { LONGLONG q; DWORD u; void* p; }; };           // a PROPVARIANT: 0 empty, 20 a 64 bit number
struct IMFMediaEventGenerator : IUnknown { virtual HRESULT WINAPI GetEvent(DWORD, IUnknown**) = 0; virtual HRESULT WINAPI BeginGetEvent(IUnknown*, IUnknown*) = 0; virtual HRESULT WINAPI EndGetEvent(IUnknown*, IUnknown**) = 0; virtual HRESULT WINAPI QueueEvent(DWORD, REFGUID, HRESULT, const MfValue*) = 0; };
struct IMFMediaEventQueue : IUnknown { virtual HRESULT WINAPI GetEvent(DWORD, IUnknown**) = 0; virtual HRESULT WINAPI BeginGetEvent(IUnknown*, IUnknown*) = 0; virtual HRESULT WINAPI EndGetEvent(IUnknown*, IUnknown**) = 0; virtual HRESULT WINAPI QueueEvent(IUnknown*) = 0; virtual HRESULT WINAPI QueueEventParamVar(DWORD, REFGUID, HRESULT, const MfValue*) = 0; virtual HRESULT WINAPI QueueEventParamUnk(DWORD, REFGUID, HRESULT, IUnknown*) = 0; virtual HRESULT WINAPI Shutdown() = 0; };
struct IMFMediaSource : IMFMediaEventGenerator { virtual HRESULT WINAPI GetCharacteristics(DWORD*) = 0; virtual HRESULT WINAPI CreatePresentationDescriptor(IMFPresentationDescriptor**) = 0; virtual HRESULT WINAPI Start(IMFPresentationDescriptor*, const GUID*, const MfValue*) = 0; virtual HRESULT WINAPI Stop() = 0; virtual HRESULT WINAPI Pause() = 0; virtual HRESULT WINAPI Shutdown() = 0; };
struct IMFMediaStream : IMFMediaEventGenerator { virtual HRESULT WINAPI GetMediaSource(IMFMediaSource**) = 0; virtual HRESULT WINAPI GetStreamDescriptor(IMFStreamDescriptor**) = 0; virtual HRESULT WINAPI RequestSample(IUnknown*) = 0; };
struct IMFGetService : IUnknown { virtual HRESULT WINAPI GetService(REFGUID service, REFIID id, void** p) = 0; };
struct IMFRateSupport : IUnknown { virtual HRESULT WINAPI GetSlowestRate(int back, BOOL thin, float* r) = 0; virtual HRESULT WINAPI GetFastestRate(int back, BOOL thin, float* r) = 0; virtual HRESULT WINAPI IsRateSupported(BOOL thin, float r, float* near_) = 0; };
struct IMFRateControl : IUnknown { virtual HRESULT WINAPI SetRate(BOOL thin, float r) = 0; virtual HRESULT WINAPI GetRate(BOOL* thin, float* r) = 0; };
static const GUID IID_IMFTransform = { 0xBF94C121, 0x5B05, 0x4E6F, { 0x80, 0x00, 0xBA, 0x59, 0x89, 0x61, 0x41, 0x4D } };
static const GUID IID_IMFMediaSource = { 0x279A808D, 0xAEC7, 0x40C8, { 0x9C, 0x6B, 0xA6, 0xB4, 0x92, 0xC7, 0x8A, 0x66 } };
static const GUID IID_IMFMediaStream = { 0xD182108F, 0x4EC6, 0x443F, { 0xAA, 0x42, 0xA7, 0x11, 0x06, 0xEC, 0x82, 0x5F } };
static const GUID IID_IMFMediaEventGenerator = { 0x2CD0BD52, 0xBCD5, 0x4B89, { 0xB6, 0x2C, 0xEA, 0xDC, 0x0C, 0x03, 0x1E, 0x7D } };
static const GUID IID_IMFGetService = { 0xFA993888, 0x4383, 0x415A, { 0xA9, 0x30, 0xDD, 0x47, 0x2A, 0x8C, 0xF6, 0xF7 } };
static const GUID IID_IMFRateSupport = { 0x0A9CCDBC, 0xD797, 0x4563, { 0x96, 0x67, 0x94, 0xEC, 0x5D, 0x79, 0x29, 0x2D } };
static const GUID IID_IMFRateControl = { 0x88DDCD21, 0x03C3, 0x4275, { 0x91, 0xED, 0x55, 0xEE, 0x39, 0x29, 0x32, 0x8F } };
static const GUID MF_RATE_CONTROL_SERVICE = { 0x866FA297, 0xB802, 0x4BF8, { 0x9D, 0xC9, 0x5E, 0x3B, 0x6A, 0x9F, 0x53, 0xC9 } };
static const GUID MFMediaType_Audio = { 0x73647561, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
static const GUID MFMediaType_Video = { 0x73646976, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
static const GUID MF_MT_MAJOR_TYPE = { 0x48EBA18E, 0xF8C9, 0x4687, { 0xBF, 0x11, 0x0A, 0x74, 0xC9, 0xF9, 0x6A, 0x8F } };
static const GUID MF_MT_SUBTYPE = { 0xF7E34C9A, 0x42E8, 0x4714, { 0xB7, 0x4B, 0xCB, 0x29, 0xD7, 0x2C, 0x35, 0xE5 } };
static const GUID MF_MT_AUDIO_SAMPLES_PER_SECOND = { 0x5FAEEAE7, 0x0290, 0x4C31, { 0x9E, 0x8A, 0xC5, 0x34, 0xF6, 0x8D, 0x9D, 0xBA } };
static const GUID MF_MT_AUDIO_NUM_CHANNELS = { 0x37E48BF5, 0x645E, 0x4C5B, { 0x89, 0xDE, 0xAD, 0xA9, 0xE2, 0x9B, 0x69, 0x6A } };
static const GUID MF_MT_AUDIO_BITS_PER_SAMPLE = { 0xF2DEB57F, 0x40FA, 0x4764, { 0xAA, 0x33, 0xED, 0x4F, 0x2D, 0x1F, 0xF6, 0x69 } };
static const GUID MF_MT_AUDIO_BLOCK_ALIGNMENT = { 0x322DE230, 0x9EEB, 0x43BD, { 0xAB, 0x7A, 0xFF, 0x41, 0x22, 0x51, 0x54, 0x1D } };
static const GUID MF_MT_AUDIO_AVG_BYTES_PER_SECOND = { 0x1AAB75C8, 0xCFEF, 0x451C, { 0xAB, 0x95, 0xAC, 0x03, 0x4B, 0x8E, 0x17, 0x31 } };
static const GUID MF_MT_USER_DATA = { 0xB6BC765F, 0x4C3B, 0x40A4, { 0xBD, 0x51, 0x25, 0x35, 0xB6, 0x6F, 0xE0, 0x9D } };
static const GUID MF_MT_FRAME_SIZE = { 0x1652C33D, 0xD6B2, 0x4012, { 0xB8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xA3, 0x7D } };
static const GUID MF_MT_FRAME_RATE = { 0xC459A2E8, 0x3D2C, 0x4E44, { 0xB1, 0x32, 0xFE, 0xE5, 0x15, 0x6C, 0x7B, 0xB0 } };
static const GUID MF_MT_PIXEL_ASPECT_RATIO = { 0xC6376A1E, 0x8D0A, 0x4027, { 0xBE, 0x45, 0x6D, 0x9A, 0x0A, 0xD3, 0x9B, 0xB6 } };
static const GUID MF_MT_INTERLACE_MODE = { 0xE2724BB8, 0xE676, 0x4806, { 0xB4, 0xB2, 0xA8, 0xD6, 0xEF, 0xB4, 0x4C, 0xCD } };
static const GUID MF_MT_SAMPLE_SIZE = { 0xDAD3AB78, 0x1990, 0x408B, { 0xBC, 0xE2, 0xEB, 0xA6, 0x73, 0xDA, 0xCC, 0x10 } };
static const GUID MF_PD_DURATION = { 0x6C990D33, 0xBB8E, 0x477A, { 0x85, 0x98, 0x0D, 0x5D, 0x96, 0xFC, 0xD8, 0x8A } };
static const GUID MFSampleExtension_CleanPoint = { 0x9CDF01D8, 0xA0F0, 0x43BA, { 0xB0, 0x77, 0xEA, 0xA0, 0x6C, 0xBD, 0x72, 0x8A } };
static const GUID MFSampleExtension_Token = { 0x8294DA66, 0xF328, 0x4805, { 0xB5, 0x51, 0x00, 0xDE, 0xB4, 0xC5, 0x7A, 0x61 } };
