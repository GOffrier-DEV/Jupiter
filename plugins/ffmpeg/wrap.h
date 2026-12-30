// Between FFmpeg (compiled by clang) and the plugin (compiled by the SDK's compiler). Plain C types only.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct JffIn { void* user; int (*read)(void* user, void* to, int bytes); long long (*seek)(void* user, long long to); long long size; int speakers; };
struct JffPackets { int tag, rate, channels, bits, block, bytesPerSecond; const void* setup; int setupBytes, speakers; };
struct JffAbout { int ms, track, disc, channels; char title[128], artist[128], album[128], format[64]; };   // text is UTF-8
void* jff_open(const struct JffIn* in, const char* name, struct JffAbout* about, int* error);      // name: the file's, a hint for the formats that are known by it alone
int jff_read(void* h, short* to, int frames);                                                      // 48000 Hz, stereo, 16 bit. 0 = the end
int jff_seek(void* h, int ms);
void jff_close(void* h);
void* jff_packets(const struct JffPackets* k, struct JffAbout* about, int* error);                 // sound in pieces, from a film
int jff_decode(void* h, const void* packet, int bytes, short* to, int frames);                     // packet NULL: only what is still there; bytes -1: that was the last one
void jff_reset(void* h);
int jff_decoders(void);
struct JffTrack { int sound, tag, width, height, rateNum, rateDen, aspectNum, aspectDen, rate, channels, bits, block, bytesPerSecond, setupBytes; const void* setup; }; struct JffPiece { int track, key, bytes; long long time, span; const void* data; };   // times in 100 ns
void* jff_film(const struct JffIn* in, const char* name, struct JffTrack* t, int* count, int* ms, int* error);   // t: room for two, the picture first
int jff_next(void* f, struct JffPiece* p); int jff_jump(void* f, int ms); void jff_end(void* f);
// the plugin gives these
double jff_now(void); void jff_sleep(int us);                                                      // ms; also what FFmpeg's clocks show
void* jff_alloc(unsigned size); void* jff_again(void* p, unsigned size); void jff_free(void* p); void jff_stop(const char* why); void jff_log(const char* text);
#ifdef __cplusplus
}
#endif
