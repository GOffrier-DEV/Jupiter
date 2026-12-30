// The film engine between FFmpeg's side (film_tail.c, clang) and the console's side (engine.cpp, the SDK's compiler). Plain C types only. One film at a time
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { FILM_OPENING, FILM_PLAYING, FILM_PAUSED, FILM_BUFFERING, FILM_ENDED, FILM_REFUSED, FILM_FAILED };      // as in jupiter_plugin.h
struct FilmPicture                                                          // what the screen shows now
{
    int id, w, h, sar_n, sar_d; int gpu;                                    // gpu 1: a picture of the GPU decoder, drawn by jx_film_draw; else the samples below
    const uint8_t* y; int step, chroma, cw, ch, matrix, full;               // step: bytes per row; chroma: the row where Cb and Cr begin, side by side
    int lace, field, miss, left, top, mbw, mbh; const uint8_t *before, *after; void* tex[3][2];      // lace 1: interlaced, one field after the other. field: 0 the first one, 1 the second; miss: the lines that are not in it, 0 even, 1 odd. before, after: the pictures around this one, NULL = none that belongs to it; for the GPU's pictures tex[this, before, after][luma, chroma], cropping and size in macroblocks
    const struct SubsImage* subs;                                           // text subtitles as pictures of libass, see subs/subs.h; NULL: none now
    const char* text; const uint8_t* argb; int sx, sy, sw, sh, sid, vw, vh; // subtitle: lines of text, or a picture placed on a page of vw x vh
};
struct FilmFigures { char picture[64], sound[96]; double fps, ahead, av; int decoded, early, late, ready, queue, mbit, bytes, dry, channels, rate; float ms, worst; };
struct FilmState { int state; double at, length; int canSeek, picture; const char* why; };
struct FilmTrack { int playable, chosen, standard, forced, picture, channels, rate; char language[16], title[256], format[64]; int comment, impaired; };      // as JupiterFilmTrack in jupiter_plugin.h
extern int jx_film_vc1;                                                     // 1: progressive VC-1 and WMV3 on the GPU. Read when a film is opened
extern int (*jx_film_choose)(int kind, int n, int standard);                 // may be NULL: which track to begin with. Reader thread, before the first track is opened; jx_film_about() works there
int jx_film_open(void* d3d, void* file, long long size, const char* name, double from, int speakers, int subtitles, double refresh);      // display thread, returns at once. file goes to jx_file_read and jx_file_close. subtitles: 0 none, 1 those the film marks, 2 always. 0: no memory, the file stays the caller's
int jx_film_close(void);                                                    // display thread; 1: all is given back; 2: after a fault, every thread has ended, but memory is still taken; 0: the GPU hangs or a thread still runs, nothing may be freed or unloaded
void jx_film_refresh(double now);                                           // display thread, every refresh, before anything is drawn. now: s
void jx_film_state(struct FilmState* s); int jx_film_picture(struct FilmPicture* p, int fields); void jx_film_draw(float x, float y, float w, float h);
void jx_film_pause(int on); int jx_film_seek(double to); int jx_film_speed(float rate); void jx_film_figures(struct FilmFigures* f);
int jx_film_tracks(int kind, int n, char* name, int cap); int jx_film_track(int kind, int n); int jx_film_about(int kind, int n, struct FilmTrack* t);                    // kind 0 sound, 1 subtitles. tracks: how many, and the name of n; track: choose, -1 = none (subtitles)
/* ---- the console's side gives these. The first ones are the few SDL calls ffplay's core needs */
typedef struct SDL_mutex SDL_mutex; typedef struct SDL_cond SDL_cond; typedef struct SDL_Thread SDL_Thread; typedef uint8_t Uint8;
SDL_mutex* jx_mutex(void); void jx_mutex_free(SDL_mutex* m); void jx_p_lock(SDL_mutex* m); void jx_p_unlock(SDL_mutex* m);
SDL_cond* jx_cond(void); void jx_cond_free(SDL_cond* c); void jx_signal(SDL_cond* c); int jx_wait(SDL_cond* c, SDL_mutex* m, int ms);
SDL_Thread* jx_p_thread(int (*f)(void*), const char* name, void* p); void jx_p_join(SDL_Thread* t);
int jx_audio_open(int rate, int channels, int samples, void (*fill)(void*, Uint8*, int), void* p); int jx_audio_start(void); void jx_audio_close(void); int jx_audio_dry(void);
int jx_file_read(void* f, int64_t at, void* to, int n); void jx_file_close(void* f);
double jff_now(void); void jff_sleep(int us); int jx_free_mb(void); void jx_gpu_given(int n); int jx_gpu_left(void); /* display thread: n pictures were given to the GPU just now; how many has it not finished? */ extern double film_pump; /* the longest giving, ms; engine.cpp clears it */         // ms; also behind the clocks in wrap.c
#ifdef __cplusplus
}
#else
#define SDL_CreateMutex jx_mutex
#define SDL_DestroyMutex jx_mutex_free
#define SDL_LockMutex jx_p_lock
#define SDL_UnlockMutex jx_p_unlock
#define SDL_CreateCond jx_cond
#define SDL_DestroyCond jx_cond_free
#define SDL_CondSignal jx_signal
#define SDL_CondWait(c, m) jx_wait(c, m, -1)
#define SDL_CondWaitTimeout jx_wait
#define SDL_CreateThread jx_p_thread
#define SDL_WaitThread(t, r) jx_p_join(t)
#define SDL_GetError() "no memory"
#define SDL_MIX_MAXVOLUME 128
#endif
