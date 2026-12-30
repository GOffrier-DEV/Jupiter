/* Text subtitles as pictures, drawn by libass: between film_tail.c, engine.cpp and subs.c. Plain C types only. One track at a time. See the first lines of subs.c */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct SubsPiece { const void* px; int step, x, y, w, h; };                  /* ARGB, colours already multiplied with alpha; x and y from the corner of the film's picture, in units of SubsImage.w and h */
struct SubsImage { int id, n; struct SubsPiece p[4]; float w, h; char text[1024]; };      /* w, h: the size of the film's picture this was drawn for. n 0 and no text: nothing to show. text: when there is no memory for pictures, ASS events, each with its 0, and an empty one at the end */
struct SubsFont { const char* name; const void* data; int size; };           /* a font that came with the film; stays where it is until jx_subs_close */
struct SubsTrack { const char* header; int bytes, converted; const char* language; int w, h, sar_n, sar_d; const struct SubsFont* fonts; int nfonts; };      /* converted: it was not ASS in the film, FFmpeg made it so */
/* reader thread */
int jx_subs_open(const struct SubsTrack* t);                                 /* 0: no memory, the plain lines are used */
void jx_subs_close(void);
/* the subtitles' decoder thread. Times in ms; end <= start: until the next one, 5 s at most. 1 taken, 0 no room now: ask again, -1 it does not work any more: plain lines */
int jx_subs_event(const char* ass, long long start, long long end, int serial);
/* display thread */
void jx_subs_post(const double* t, int n, int pictures, int serial, int floor);      /* once per refresh. t: the time of the picture on the screen and those of the next ones (s); pictures, serial: the queues' numbers, another one = there was a jump; floor: so many MB must stay free */
const struct SubsImage* jx_subs_now(int hide);                               /* what belongs on the picture of the last jx_subs_post, or NULL. Once per refresh, also without a track */
void jx_subs_place(int vw, int vh, float x, float y, float w, float h);      /* where the picture is drawn */
void jx_subs_stop(void);                                                     /* the thread leaves soon: before a fault's end is waited for */
void jx_subs_end(void);                                                      /* the film is over, no thread runs and the GPU is done: the pictures' memory. Also after a fault */
void jx_subs_fault(void);                                                    /* the thread ended in a fault: from now on plain lines */
/* the console's side gives these (layer.cpp) */
void* jx_subs_page(unsigned bytes, int floor); void jx_subs_unpage(void* p); /* NULL: less than floor MB would stay free */
void* jx_subs_picture(unsigned bytes, int floor); void jx_subs_unpicture(void* p);      /* for the GPU, at a whole 4096 */
void* jx_subs_keep(unsigned bytes); void jx_subs_unkeep(void* p);
void* jx_subs_font(const char* name, unsigned* bytes); int jx_subs_read(void* f, unsigned at, void* to, int n); void jx_subs_shut(void* f);      /* a file in Jupiter's folder media\fonts */
void jx_subs_log(const char* text);
extern int jx_subs_exact;                                                    /* tests: margins as the film has them */
#ifdef __cplusplus
}
#endif
