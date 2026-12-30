/* Text subtitles as pictures, drawn by libass (with FreeType, FriBidi, HarfBuzz and libunibreak).
 * One thread of its own draws, with the lowest priority: the display thread says each refresh which pictures come next (jx_subs_post) and takes what is finished (jx_subs_now); it never waits and takes no lock. When a subtitle
 * takes longer than a picture lasts, pictures in between keep the one before. After a jump and for another track everything has another number, and what was drawn before is not shown any more.
 * Memory: the libraries get theirs from an own pool with a limit (jx_subs_malloc). When it is empty the thread leaves the library with a jump, throws the whole pool away and begins again, first with half the resolution, then
 * with plain lines, and after a while as before. The film's own memory is never asked. Everything the pool holds belongs to the drawing thread. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include <math.h>
#include "ass.h"
#include "ass_library.h"
#include "ass_compat.h"
#include "ass_render.h"
#include "ass_fontselect.h"
#include "ass_fontconfig.h"
#include "ass_filesystem.h"
#include "jump.h"
#include "subs.h"
#include "../film.h"
#define fence() __atomic_thread_fence(__ATOMIC_SEQ_CST)
enum { MB = 1 << 20, POOL_MOST = (sizeof(void*) == 8 ? 20 : 16) * MB, PICTURES_MOST = 17 * MB, EVENTS_MOST = 20000, TEXT_MOST = 4 * MB, SLOTS = 8, AHEAD = 9, REST = 30000 };
int jx_subs_exact, jx_subs_errno;
static volatile int quit, sick, open_, run_, done_; static SDL_Thread* thread; static jx_jump_buf out; static char said[300]; static struct { unsigned pool, peak, pictures, picturesPeak; int drawn, skipped, starved; double ms, worst; } sum;
/* ---- the pool: regions of 1 MB and more, in each the blocks one behind the other; free ones in lists by size */
struct Block { unsigned before, size; };      /* 16 bytes in front of every piece. size: with this head; bit 0: in use. before: the size of the block before it, 0 = the region begins here */
struct Free { struct Block b; void* pad; struct Free *next, *last; }; struct Region { struct Region* next; unsigned size; };
static struct Free* list[96]; static unsigned filled[3]; static struct Region* regions; static int dropping, floor_, poolMost; static void (*atEnd[32])(void); static int nEnd;
static int sort_of(unsigned n) { const int k = 31 - __builtin_clz(n); return (k - 5) * 4 + (n >> (k - 2) & 3); }      /* 32 and more; four lists for each power of two */
static void put_in(struct Free* f) { const int k = sort_of(f->b.size); f->last = NULL; f->next = list[k]; if (f->next) f->next->last = f; list[k] = f; filled[k >> 5] |= 1u << (k & 31); }
static void take_out(struct Free* f) { const int k = sort_of(f->b.size & ~1u); if (f->next) f->next->last = f->last; if (f->last) f->last->next = f->next; else if (!(list[k] = f->next)) filled[k >> 5] &= ~(1u << (k & 31)); }
#define after(b, n) ((struct Block*)((char*)(b) + (n)))
enum { HEAD = 32, TAIL = 16 };                                               /* of a region */
static void leave(void) { jx_jump(out, 1); }
void jx_subs_free(void* p)
{
    struct Block *b, *n; unsigned size; if (!p || dropping) return; b = (struct Block*)((char*)p - 16); size = b->size & ~1u; sum.pool -= size; n = after(b, size); if (n->size && !(n->size & 1)) { take_out((struct Free*)n); size += n->size; }
    if (b->before && !(after(b, -(int)b->before)->size & 1)) { b = after(b, -(int)b->before); take_out((struct Free*)b); size += b->size; } b->size = size; after(b, size)->before = size;
    if (!b->before && !after(b, size)->size && regions->next) { struct Region *r = (struct Region*)((char*)b - HEAD), **q = &regions; while (*q != r) q = &(*q)->next; *q = r->next; jx_subs_unpage(r); return; } put_in((struct Free*)b);
}
static struct Free* larger(unsigned size)
{
    unsigned n = (size + HEAD + TAIL + MB - 1) & ~(MB - 1u), have = 0; struct Region* r; struct Block* b; for (r = regions; r; r = r->next) have += r->size; if (have + n > (unsigned)poolMost || !(r = jx_subs_page(n, floor_))) { sum.starved++; leave(); }
    r->next = regions; r->size = n; regions = r; if (have + n > sum.peak) sum.peak = have + n; b = after(r, HEAD); b->before = 0; b->size = n - HEAD - TAIL; after(b, b->size)->before = b->size; after(b, b->size)->size = 0; put_in((struct Free*)b); return (struct Free*)b;
}
void* jx_subs_malloc(size_t bytes)
{
    unsigned n, k; struct Free* f = NULL; if (quit) leave(); if (bytes > POOL_MOST) return NULL; n = ((unsigned)bytes + 16 + 15) & ~15u; if (n < 48) n = 48; k = sort_of(n); for (f = list[k]; f && f->b.size < n; f = f->next) {}
    if (!f) { unsigned w = ++k >> 5, m = filled[w] & ~0u << (k & 31); while (!m && ++w < 3) m = filled[w]; f = m ? list[w * 32 + __builtin_ctz(m)] : larger(n); }
    take_out(f); if (f->b.size - n >= 48) { struct Block* r = after(f, n); r->before = n; r->size = f->b.size - n; after(r, r->size)->before = r->size; put_in((struct Free*)r); f->b.size = n; } sum.pool += f->b.size; f->b.size |= 1; return (char*)f + 16;
}
void* jx_subs_calloc(size_t a, size_t b) { void* p; if (a && b > POOL_MOST / a) return NULL; p = jx_subs_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void* jx_subs_realloc(void* p, size_t n) { void* q; unsigned have; if (!p) return jx_subs_malloc(n); have = (((struct Block*)((char*)p - 16))->size & ~1u) - 16; if (n <= have && n * 2 + 256 > have) return p; q = jx_subs_malloc(n); if (q) { memcpy(q, p, have < n ? have : n); jx_subs_free(p); } return q; }
int jx_subs_atexit(void (*f)(void)) { if (nEnd == 32) return -1; atEnd[nEnd++] = f; return 0; }
/* ---- the events, as they come from the decoder. The decoder's thread adds, the drawing thread takes away */
struct Event { long long start, end; char* text; int serial, bytes, open, fed; }; static struct Event* ev; static int nEv, mostEv, textBytes; static volatile int version, kana, hangul; static SDL_mutex* door;
int jx_subs_event(const char* ass, long long start, long long end, int serial)
{
    const int n = (int)strlen(ass) + 1; const unsigned char* s = (const unsigned char*)ass; struct Event e = { start, end, NULL, serial, n, 0, 0 }; if (sick || !open_) return -1; if (textBytes + n > TEXT_MOST || nEv >= EVENTS_MOST) return 0;
    for (; *s; s++) if (*s == 0xE3 && (s[1] == 0x81 || s[1] == 0x82 || s[1] == 0x83) && s[2] >= 0x80) kana = 1; else if (*s >= 0xEA && *s <= 0xED && s[1] >= 0x80 && !(*s == 0xED && s[1] >= 0x9F) && (*s != 0xEA || s[1] >= 0xB0)) hangul = 1;      /* U+3040 to 30FF and U+AC00 to D7BF */
    if (end <= start || end - start > 86400000) e.open = 1, e.end = start + 5000; if (!(e.text = jx_subs_keep(n))) return 0; memcpy(e.text, ass, n); jx_p_lock(door);
    if (nEv == mostEv) { const int m = mostEv ? mostEv * 2 : 256; struct Event* q = jx_subs_keep(m * sizeof *q); if (!q) { jx_p_unlock(door); jx_subs_unkeep(e.text); return 0; } if (ev) memcpy(q, ev, nEv * sizeof *q); jx_subs_unkeep(ev); ev = q; mostEv = m; }
    ev[nEv++] = e; textBytes += n; version++; jx_p_unlock(door); return 1;
}
static void forget(int serial, long long before)                             /* those from before a jump and those that are over */
{
    int n = 0; jx_p_lock(door); for (int i = 0; i < nEv; i++) if (ev[i].serial == serial && ev[i].end >= before) ev[n++] = ev[i]; else { textBytes -= ev[i].bytes; jx_subs_unkeep(ev[i].text); } nEv = n; jx_p_unlock(door);
}
/* ---- what the display thread says. head is odd while it writes */
struct Post { int run, pictures, serial, n, vw, vh, geo, floor; double t[AHEAD]; float x, y, w, h; }; static struct Post post_, now_; static volatile unsigned head; static int still, changed; static struct Post want;
static int hear(struct Post* p) { for (int i = 0; i < 3; i++) { const unsigned a = head; fence(); *p = post_; fence(); if (!(a & 1) && a == head) return p->run == run_ && p->geo && p->n > 0; } return 0; }
static void say(void) { head++; fence(); post_ = now_; fence(); head++; }
void jx_subs_post(const double* t, int n, int pictures, int serial, int floor) { now_.run = run_; now_.pictures = pictures; now_.serial = serial; now_.floor = floor; if (n > AHEAD) n = AHEAD; now_.n = n; for (int i = 0; i < n; i++) now_.t[i] = t[i]; if (open_) say(); }
void jx_subs_place(int vw, int vh, float x, float y, float w, float h)       /* while Jupiter moves the picture the images move along, and new ones are drawn when it stands */
{
    if (vw <= 0 || vh <= 0 || !(w >= 16) || !(h >= 16)) return; if (vw != want.vw || vh != want.vh || x != want.x || y != want.y || w != want.w || h != want.h) { want.vw = vw; want.vh = vh; want.x = x; want.y = y; want.w = w; want.h = h; still = 0; changed = 1; } else still++;
    if (changed && (still >= 6 || !now_.geo)) { changed = 0; now_.vw = vw; now_.vh = vh; now_.x = x; now_.y = y; now_.w = w; now_.h = h; now_.geo++; }
}
/* ---- finished images. The drawing thread owns a free slot, the display thread a ready one */
struct Slot { volatile int ready; int run, pictures, serial, gone; double from; struct SubsImage i; void* mem; unsigned size; }; static struct Slot slot[SLOTS]; static int number;
const struct SubsImage* jx_subs_now(int hide)
{
    struct Slot* best = NULL; for (int i = 0; i < SLOTS; i++) { struct Slot* s = &slot[i]; if (!s->ready) continue; fence(); if (open_ && s->run == now_.run && s->run == run_ && s->pictures == now_.pictures && s->serial == now_.serial && now_.n > 0 && s->from <= now_.t[0] + 1e-6 && (!best || s->i.id - best->i.id > 0)) best = s; }
    for (int i = 0; i < SLOTS; i++) { struct Slot* s = &slot[i]; const int due = s->run == run_ && open_ && s->pictures == now_.pictures && s->serial == now_.serial && (!best || s->i.id - best->i.id > 0); if (!s->ready) { if (!open_ && s->mem) { jx_subs_unpicture(s->mem); s->mem = NULL; sum.pictures -= s->size; s->size = 0; } } else if (s == best || due) s->gone = 0; else if (++s->gone > 3) { fence(); s->ready = 0; } }      /* the GPU may still read what the last screens showed */
    return best && !hide && (best->i.n || best->i.text[0]) ? &best->i : NULL;
}
static int current(const struct Post* p) { struct Post q; return !quit && run_ == p->run && (!hear(&q) || (q.pictures == p->pictures && q.serial == p->serial && q.geo == p->geo)); }
/* a free slot with room for so many bytes; NULL: there is none before the screen has moved on, or, with *never, not at all */
static struct Slot* room(unsigned need, int* never)
{
    struct Slot* s = NULL; int busy = 0; *never = 0; for (int i = 0; i < SLOTS; i++) { struct Slot* q = &slot[i]; if (q->ready) { busy = 1; continue; } if (!s || (q->size >= need ? s->size < need || q->size < s->size : s->size < need && q->size > s->size)) s = q; } if (!s) return NULL; fence(); if (s->size >= need) return s;
    need = (need + 65535) & ~65535u; if (s->mem) { jx_subs_unpicture(s->mem); s->mem = NULL; sum.pictures -= s->size; s->size = 0; } for (int i = 0; i < SLOTS && sum.pictures + need > PICTURES_MOST; i++) if (!slot[i].ready && slot[i].mem) { jx_subs_unpicture(slot[i].mem); slot[i].mem = NULL; sum.pictures -= slot[i].size; slot[i].size = 0; }
    if (need > PICTURES_MOST / 2) { *never = 1; return NULL; } if (sum.pictures + need > PICTURES_MOST || !(s->mem = jx_subs_picture(need, floor_))) { *never = busy ? 2 : 1; return NULL; } s->size = need; sum.pictures += need; if (sum.pictures > sum.picturesPeak) sum.picturesPeak = sum.pictures; return s;
}
static void give(struct Slot* s, const struct Post* p, double from) { s->run = p->run; s->pictures = p->pictures; s->serial = p->serial; s->from = from; s->gone = 0; s->i.id = ++number; fence(); s->ready = 1; }
/* ---- libass's images into a few rectangles */
struct Box { int x0, y0, x1, y1; };
static struct Box both(struct Box a, struct Box b) { return (struct Box){ a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1 }; }
static long long area(struct Box a) { return (long long)(a.x1 - a.x0) * (a.y1 - a.y0); } static int meet(struct Box a, struct Box b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
static int boxes(const ASS_Image* i, int vw, int vh, struct Box* b)          /* at most four that do not touch each other: the order of what lies on what stays within one */
{
    int n = 0; for (; i; i = i->next) {
        struct Box a = { i->dst_x > 0 ? i->dst_x : 0, i->dst_y > 0 ? i->dst_y : 0, i->dst_x + i->w < vw ? i->dst_x + i->w : vw, i->dst_y + i->h < vh ? i->dst_y + i->h : vh }; int best = -1; long long least = 0; if (a.x1 <= a.x0 || a.y1 <= a.y0) continue; a.x0 &= ~1; a.y0 &= ~1; a.x1 = (a.x1 + 1) & ~1; a.y1 = (a.y1 + 1) & ~1;
        for (int k = 0; k < n; k++) { const long long more = area(both(b[k], a)) - area(b[k]) - (meet(a, b[k]) ? area(a) : 0); if (best < 0 || more < least) best = k, least = more; } if (best < 0 || (n < 12 && least > area(a) + 16384)) b[n++] = a; else b[best] = both(b[best], a);
    }
    for (;;) { int p = -1, q = 0; long long least = 0; for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) { const long long more = meet(b[i], b[k]) ? -1 : n > 4 ? area(both(b[i], b[k])) - area(b[i]) - area(b[k]) : 1; if (more <= 0 || n > 4) if (p < 0 || more < least) p = i, q = k, least = more; } if (p < 0) return n; b[p] = both(b[p], b[q]); b[q] = b[--n]; }
}
static uint32_t times(uint32_t c, unsigned k) { uint32_t a = (c & 0xFF00FF) * k + 0x800080, b = (c >> 8 & 0xFF00FF) * k + 0x800080; a = (a + (a >> 8 & 0xFF00FF)) >> 8 & 0xFF00FF; b = (b + (b >> 8 & 0xFF00FF)) & 0xFF00FF00; return a | b; }      /* each byte * k / 255, rounded */
static void lay(const ASS_Image* i, struct Box b, uint8_t* to, int step)
{
    static uint32_t tint[256]; static uint32_t was = 0x100; const uint32_t c = i->color; const int x0 = i->dst_x > b.x0 ? i->dst_x : b.x0, x1 = i->dst_x + i->w < b.x1 ? i->dst_x + i->w : b.x1, y0 = i->dst_y > b.y0 ? i->dst_y : b.y0, y1 = i->dst_y + i->h < b.y1 ? i->dst_y + i->h : b.y1, n = x1 - x0; if (n <= 0 || y1 <= y0) return;
    if (c != was || !tint[255]) { const uint32_t full = 0xFF000000 | c >> 8; for (unsigned k = 0; k < 256; k++) tint[k] = times(full, (k * (255 - (c & 255)) + 127) / 255); was = c; }
    for (int y = y0; y < y1; y++) { const uint8_t* s = i->bitmap + (y - i->dst_y) * i->stride + x0 - i->dst_x; uint32_t* d = (uint32_t*)(to + (y - b.y0) * step) + x0 - b.x0; for (int x = 0; x < n; ) { if (!s[x]) { x++; while (x < n && ((size_t)(s + x) & 3)) if (s[x]) goto one; else x++; while (x + 4 <= n && !*(const uint32_t*)(s + x)) x += 4; continue; } one: { const uint32_t t = tint[s[x]], u = d[x]; d[x] = !u || t >= 0xFF000000 ? t : t + times(u, 255 - (t >> 24)); x++; } } }
}
static void home(const void* p, unsigned n) { (void)p; (void)n;              /* out of the processor's cache, for the GPU */
#ifdef _CALL_ELF
    for (const char *a = p, *e = a + n; a < e; a += 128) __asm__ volatile("dcbst 0,%0" : : "b"(a)); __asm__ volatile("sync");
#endif
}
/* ---- fonts: files beside Jupiter, read piece by piece, and those of the film */
struct Font { const char *file, *family; int index, weight, style, group; const uint8_t* data; unsigned size; void* h; uint8_t* cover; FT_Face face; int gone; };
static const struct Font ours[] = { { "NotoSans-Regular.ttf", "Noto Sans", 0, 400, 0, 0 }, { "NotoSans-Bold.ttf", "Noto Sans", 0, 700, FT_STYLE_FLAG_BOLD, 0 }, { "NotoSans-Italic.ttf", "Noto Sans", 0, 400, FT_STYLE_FLAG_ITALIC, 0 }, { "NotoSans-BoldItalic.ttf", "Noto Sans", 0, 700, FT_STYLE_FLAG_ITALIC | FT_STYLE_FLAG_BOLD, 0 },
    { "NotoSansCJK-Regular.ttc", "Noto Sans CJK JP", 0, 400, 0, 1 }, { "NotoSansCJK-Regular.ttc", "Noto Sans CJK KR", 1, 400, 0, 1 }, { "NotoSansCJK-Regular.ttc", "Noto Sans CJK SC", 2, 400, 0, 1 }, { "NotoSansCJK-Regular.ttc", "Noto Sans CJK TC", 3, 400, 0, 1 }, { "NotoSansCJK-Regular.ttc", "Noto Sans CJK HK", 4, 400, 0, 1 },
    { "NotoSansArabic-Regular.ttf", "Noto Sans Arabic", 0, 400 }, { "NotoSansHebrew-Regular.ttf", "Noto Sans Hebrew", 0, 400 }, { "NotoSansThai-Regular.ttf", "Noto Sans Thai", 0, 400 }, { "NotoSansDevanagari-Regular.ttf", "Noto Sans Devanagari", 0, 400 } };
enum { OURS = sizeof ours / sizeof *ours, FONTS = 300, PIECE = 16384, PIECES = 16, COVER = 0x30000 }; static struct Font font[FONTS]; static int nFont; static FT_Library types; static struct SubsTrack track_; static struct SubsFont* came; static char language[16];
static struct { ASS_Library* lib; ASS_Renderer* r; ASS_Track* t; } a_; static uint8_t* pieces; static struct { void* h; unsigned at; int used; } piece[PIECES]; static int uses;
static int read_(struct Font* f, unsigned at, uint8_t* to, unsigned n)
{
    if (at >= f->size) return 0; if (n > f->size - at) n = f->size - at; if (f->data) { memcpy(to, f->data + at, n); return n; } if (n > PIECE * 2) return jx_subs_read(f->h, at, to, n) == (int)n ? n : 0;
    for (unsigned have = 0; have < n; ) { const unsigned p = (at + have) / PIECE, in = (at + have) % PIECE, k = PIECE - in < n - have ? PIECE - in : n - have; int i, old = 0; for (i = 0; i < PIECES && !(piece[i].h == f->h && piece[i].at == p); i++) if (piece[i].used < piece[old].used) old = i;
        if (i == PIECES) { const unsigned most = f->size - p * PIECE < PIECE ? f->size - p * PIECE : PIECE; i = old; piece[i].h = NULL; if (jx_subs_read(f->h, p * PIECE, pieces + i * PIECE, most) != (int)most) return 0; piece[i].h = f->h; piece[i].at = p; } piece[i].used = ++uses; memcpy(to + have, pieces + i * PIECE + in, k); have += k; }
    return n;
}
static int there(struct Font* f)                                             /* its file is open */
{
    if (f->data || f->h) return 1; if (f->gone) return 0; for (int i = 0; i < nFont; i++) if (font[i].h && !strcmp(font[i].file, f->file)) { f->h = font[i].h; f->size = font[i].size; return 1; } f->h = jx_subs_font(f->file, &f->size); if (!f->h) { f->gone = 1; snprintf(said, sizeof said, "the font %s is missing", f->file); jx_subs_log(said); } return f->h != NULL;
}
static size_t get_data(void* p, unsigned char* to, size_t at, size_t n) { struct Font* f = p; if (!there(f)) return 0; if (!to) return f->size; { const int k = read_(f, (unsigned)at, to, (unsigned)n); if (k < (int)n) memset(to + k, 0, n - k); return k; } }
static unsigned long flow(FT_Stream s, unsigned long at, unsigned char* to, unsigned long n) { return n ? read_(s->descriptor.pointer, (unsigned)at, to, (unsigned)n) : at > s->size; }
static bool check_glyph(void* p, uint32_t code)
{
    struct Font* f = p; if (!there(f)) return false; if (!code) return true; if (f->data) { if (!f->face) { if (f->gone) return false; if (FT_New_Memory_Face(types, f->data, f->size, f->index, &f->face)) { f->face = NULL; f->gone = 1; return false; } ass_charmap_magic(a_.lib, f->face); } return FT_Get_Char_Index(f->face, ass_font_index_magic(f->face, code)) != 0; }
    if (code >= COVER) return false; if (!f->cover && f->group) for (int i = 0; i < nFont; i++) if (font[i].group == f->group && font[i].cover) { f->cover = font[i].cover; break; }
    if (!f->cover) { FT_StreamRec s = { 0 }; FT_Open_Args a = { .flags = FT_OPEN_STREAM, .stream = &s }; FT_Face e; FT_UInt g; s.size = f->size; s.read = flow; s.descriptor.pointer = f; f->cover = jx_subs_calloc(1, COVER / 8); if (FT_Open_Face(types, &a, f->index, &e)) return false; for (FT_ULong c = FT_Get_First_Char(e, &g); g; c = FT_Get_Next_Char(e, c, &g)) if (c < COVER) f->cover[c >> 3] |= 1 << (c & 7); FT_Done_Face(e); }
    return f->cover[code >> 3] >> (code & 7) & 1;
}
static void destroy_font(void* p) { struct Font* f = p; if (f->face) FT_Done_Face(f->face); f->face = NULL; }
static bool is_cff(void* p) { struct Font* f = p; return f->group == 1 || (f->data && f->size > 4 && !memcmp(f->data, "OTTO", 4)); }
static int speaks(const char* a, const char* b, const char* c) { return !strncmp(language, a, 2) && (!language[2] || language[2] == '-' || language[2] == '_') ? 1 : !strncmp(language, b, 3) || (c && !strncmp(language, c, 3)); }
static char* get_fallback(void* p, ASS_Library* lib, const char* family, uint32_t c)
{
    const char* n = NULL; (void)p; (void)lib; (void)family;
    if (c >= 0x1100 && !(c >= 0x1E00 && c < 0x2000)) { static const char* const cjk[] = { "Noto Sans CJK JP", "Noto Sans CJK KR", "Noto Sans CJK SC", "Noto Sans CJK TC", "Noto Sans CJK HK" }; int k = speaks("ja", "jpn", NULL) ? 0 : speaks("ko", "kor", NULL) ? 1 : speaks("zh", "chi", "zho") ? 2 : speaks("yu", "yue", NULL) ? 4 : kana ? 0 : hangul ? 1 : 2; if (k == 2) { if (strstr(language, "HK") || strstr(language, "hk")) k = 4; else if (strstr(language, "TW") || strstr(language, "tw") || strstr(language, "Hant") || strstr(language, "hant")) k = 3; }
        if (c >= 0x3040 && c < 0x3100) k = 0; if ((c >= 0xAC00 && c < 0xD800) || (c >= 0x1100 && c < 0x1200) || (c >= 0x3130 && c < 0x3190)) k = 1; if (c < 0xFB00 || c >= 0xFE10) n = cjk[k]; }
    for (int i = OURS - 4; !n && i < OURS; i++) if (check_glyph(&font[i], c)) n = font[i].family; if (!n && c > 0x2FF) n = "Noto Sans CJK JP"; return n ? strdup(n) : NULL;
}
ASS_FontProvider* ass_fontconfig_add_provider(ASS_Library* lib, ASS_FontSelector* to, const char* config, FT_Library ft)      /* libass takes this one for fontconfig's: only its default provider is asked for a fallback */
{
    static ASS_FontProviderFuncs f = { .get_data = get_data, .check_postscript = is_cff, .check_glyph = check_glyph, .destroy_font = destroy_font, .get_fallback = get_fallback }; ASS_FontProvider* p = ass_font_provider_new(to, &f, NULL); (void)lib; (void)config; types = ft; if (!p) return NULL; memcpy(font, ours, sizeof ours); nFont = OURS;
    for (int i = 0; i < track_.nfonts; i++) { const struct SubsFont* s = &track_.fonts[i]; const uint8_t* d = s->data; int many = 1; if (s->size < 12) continue; if (!memcmp(d, "ttcf", 4)) many = d[8] << 24 | d[9] << 16 | d[10] << 8 | d[11]; else if (memcmp(d, "\0\1\0\0", 4) && memcmp(d, "OTTO", 4) && memcmp(d, "true", 4)) continue;
        for (int k = 0; k < many && k < 32 && nFont < FONTS; k++) { ASS_FontProviderMetaData m = { 0 }; struct Font* q = &font[nFont]; memset(q, 0, sizeof *q); q->file = s->name; q->data = d; q->size = s->size; q->index = k; if (ass_font_provider_add_font(p, &m, NULL, k, q)) nFont++; } }
    for (int i = 0; i < OURS; i++) { char* n[1] = { (char*)font[i].family }; ASS_FontProviderMetaData m = { .families = n, .n_family = 1, .extended_family = n[0], .weight = font[i].weight, .style_flags = font[i].style, .is_postscript = font[i].group == 1 }; ass_font_provider_add_font(p, &m, NULL, font[i].index, &font[i]); } return p;
}
FILE* ass_open_file(const char* n, FileNameSource h) { (void)n; (void)h; return NULL; } bool ass_open_dir(ASS_Dir* d, const char* p) { (void)d; (void)p; return false; } const char* ass_read_dir(ASS_Dir* d) { (void)d; return NULL; } const char* ass_current_file_path(ASS_Dir* d) { (void)d; return NULL; } void ass_close_dir(ASS_Dir* d) { (void)d; }
static void quiet(int level, const char* f, va_list a, void* p) { (void)level; (void)f; (void)a; (void)p; }
/* ---- the drawing thread */
static struct Post p_; static double done, slow; static int fedAt, div_, heavy, level, seenRun, seenPictures, seenSerial, seenGeo, shownAny; static double since, halfSince; static long long nextStart; static float sideX, sideY;
static void drop(void)                                                       /* the whole pool. The libraries' own things first, they keep pointers to it */
{
    dropping = 1; while (nEnd) atEnd[--nEnd](); dropping = 0; for (int i = 0; i < nFont; i++) if (font[i].h) { void* h = font[i].h; for (int k = i; k < nFont; k++) if (font[k].h == h) font[k].h = NULL; jx_subs_shut(h); } nFont = 0; pieces = NULL; memset(piece, 0, sizeof piece); memset(&a_, 0, sizeof a_);
    while (regions) { struct Region* r = regions; regions = r->next; jx_subs_unpage(r); } memset(list, 0, sizeof list); memset(filled, 0, sizeof filled); sum.pool = 0;
}
static int tied(const char* s)                                               /* the event has a place of its own, or draws */
{
    int in = 0; for (; *s; s++) if (*s == '{') in = 1; else if (*s == '}') in = 0; else if (in && *s == '\\') { const char* t = s + 1; if (!strncmp(t, "pos", 3) || !strncmp(t, "move", 4) || !strncmp(t, "org", 3) || !strncmp(t, "clip", 4) || !strncmp(t, "iclip", 5) || (*t == 'p' && t[1] >= '1' && t[1] <= '9')) return 1; } return 0;
}
static void feed(const struct Event* e)
{
    const int n = a_.t->n_events; ASS_Event* q; const ASS_Style* s; int k; ass_process_chunk(a_.t, e->text, e->bytes - 1, e->start, e->end - e->start); if (a_.t->n_events != n + 1 || jx_subs_exact) return; q = &a_.t->events[n]; if ((q->Effect && q->Effect[0]) || !q->Text || tied(q->Text)) return; s = &a_.t->styles[q->Style];
    if ((k = q->MarginV ? q->MarginV : s->MarginV) < sideY) q->MarginV = (int)ceilf(sideY); if ((k = q->MarginL ? q->MarginL : s->MarginL) < sideX) q->MarginL = (int)ceilf(sideX); if ((k = q->MarginR ? q->MarginR : s->MarginR) < sideX) q->MarginR = (int)ceilf(sideX);
}
static void start_(void)
{
    static const char* const two[][2] = { { "jpn", "ja" }, { "kor", "ko" }, { "chi", "zh" }, { "zho", "zh" }, { "srp", "sr" }, { "bul", "bg" }, { "mkd", "mk" }, { "mac", "mk" }, { "rum", "ro" }, { "ron", "ro" }, { "ara", "ar" }, { "per", "fa" }, { "fas", "fa" }, { "urd", "ur" }, { "mar", "mr" }, { "nep", "ne" }, { "vie", "vi" }, { "tur", "tr" } }; char* h;
    pieces = jx_subs_malloc(PIECE * PIECES); a_.lib = ass_library_init(); ass_set_message_cb(a_.lib, quiet, NULL); ass_set_extract_fonts(a_.lib, 1); a_.r = ass_renderer_init(a_.lib); a_.t = ass_new_track(a_.lib); if (!a_.r || !a_.t) leave(); h = jx_subs_malloc(track_.bytes + 1); memcpy(h, track_.header, track_.bytes); h[track_.bytes] = 0; ass_process_codec_private(a_.t, h, track_.bytes); jx_subs_free(h);
    if (track_.converted) { ass_track_set_feature(a_.t, ASS_FEATURE_WRAP_UNICODE, 1); for (int i = 0; i < a_.t->n_styles && !jx_subs_exact; i++) a_.t->styles[i].Encoding = -1; }      /* Japanese and Chinese have no spaces; Hebrew and Arabic lines run from the right, with their marks at the left. Real ASS stays as it is everywhere */
    ass_set_check_readorder(a_.t, 0); ass_configure_prune(a_.t, 2000); if (!a_.t->Language && language[0]) { const char* l = language; for (int i = 0; i < (int)(sizeof two / sizeof *two); i++) if (!strncmp(l, two[i][0], 3)) l = two[i][1]; a_.t->Language = strdup(l); } else if (a_.t->Language && !language[0]) snprintf(language, sizeof language, "%s", a_.t->Language);
    ass_set_fonts(a_.r, NULL, "Noto Sans", ASS_FONTPROVIDER_FONTCONFIG, NULL, 0); ass_set_cache_limits(a_.r, level ? 500 : 1500, level ? 2 : 5); seenGeo = seenRun = 0;
}
static void shape(void)                                                      /* where the picture is on the screen */
{
    const double sar = track_.sar_n > 0 && track_.sar_d > 0 ? (double)track_.sar_n / track_.sar_d : 1, k = div_; const int W = (int)(p_.vw / k + .5), H = (int)(p_.vh / k + .5), x = (int)floor(p_.x / k + .5), y = (int)floor(p_.y / k + .5), w = (int)(p_.w / k + .5), h = (int)(p_.h / k + .5); double fw = w, fh = h, px = .05 * W, py = .05 * H, par = ((double)w / h) / (track_.w * sar / track_.h);
    ass_set_frame_size(a_.r, W, H); ass_set_margins(a_.r, y, H - y - h, x, W - x - w); ass_set_storage_size(a_.r, track_.w, track_.h); ass_set_use_margins(a_.r, track_.converted); ass_set_pixel_aspect(a_.r, track_.converted ? par : 0);
    if (track_.converted) { if ((double)w * H >= (double)h * W) fw = W, fh = (double)h * W / w; else fh = H, fw = (double)w * H / h; if (!jx_subs_exact) { double s = H / fh; ass_set_font_scale(a_.r, (s > 1.35 ? 1.35 : s) * 1.15); } } else { px -= x; py -= y; par = 1; }      /* the size of the letters follows the screen, not the height of a wide film */
    sideX = px > 0 && a_.t->PlayResX > 0 ? (float)(px * a_.t->PlayResX * par / fw) : 0; sideY = py > 0 && a_.t->PlayResY > 0 ? (float)(py * a_.t->PlayResY / fh) : 0;
}
static void again(void) { ass_flush_events(a_.t); jx_p_lock(door); for (int i = 0; i < nEv; i++) ev[i].fed = 0; jx_p_unlock(door); nextStart = LLONG_MIN; done = -INFINITY; }
static void close_open(void)                                                 /* events without an end: until the next one begins */
{
    int back = 0; jx_p_lock(door); for (int i = 0; i < nEv; i++) if (ev[i].open) for (int k = i + 1; k < nEv; k++) if (ev[k].start > ev[i].start && ev[k].serial == ev[i].serial) { ev[i].open = 0; if (ev[k].start < ev[i].end) ev[i].end = ev[k].start, back |= ev[i].fed; break; } jx_p_unlock(door); if (back && a_.t) again();
}
static int compose(const ASS_Image* img, double from)                        /* 1 given away, 0 nobody wants it any more, -1 too large */
{
    struct Box b[13]; unsigned need = 0, at[4]; struct Slot* s; const int x = (int)floor(p_.x / div_ + .5), y = (int)floor(p_.y / div_ + .5), n = boxes(img, (int)(p_.vw / (double)div_ + .5), (int)(p_.vh / (double)div_ + .5), b); int never, tries = 0;
    for (int i = 0; i < n; i++) { at[i] = need; need += (((b[i].x1 - b[i].x0) * 4 + 255 & ~255) * (b[i].y1 - b[i].y0) + 4095) & ~4095; } while (!(s = room(need, &never))) { if (never == 1 || (never && ++tries > 80)) return -1; if (!current(&p_)) return 0; jff_sleep(4000); }
    s->i.n = n; s->i.text[0] = 0; s->i.w = p_.w / div_; s->i.h = p_.h / div_; for (int i = 0; i < n; i++) { struct SubsPiece* q = &s->i.p[i]; uint8_t* to = (uint8_t*)s->mem + at[i]; q->w = b[i].x1 - b[i].x0; q->h = b[i].y1 - b[i].y0; q->x = b[i].x0 - x; q->y = b[i].y0 - y; q->step = q->w * 4 + 255 & ~255; q->px = to; memset(to, 0, q->step * q->h); for (const ASS_Image* k = img; k; k = k->next) lay(k, b[i], to, q->step); home(to, q->step * q->h); }
    give(s, &p_, from); return 1;
}
static int lines(double from, long long ms)                                  /* no memory: the texts themselves */
{
    int never, n = 0, same = 1; static char was[1024]; char t[1024]; struct Slot* s = room(0, &never); if (!s) return 0; jx_p_lock(door); for (int i = 0; i < nEv; i++) if (ev[i].start <= ms && ev[i].end > ms && n + ev[i].bytes + 1 < (int)sizeof t) { memcpy(t + n, ev[i].text, ev[i].bytes); n += ev[i].bytes; } jx_p_unlock(door); t[n++] = 0;
    same = done > -INFINITY && !memcmp(t, was, n); if (!same) { memcpy(was, t, n); memcpy(s->i.text, t, n); s->i.n = 0; s->i.w = p_.w; s->i.h = p_.h; give(s, &p_, from); } return 1;
}
static int work(void)                                                        /* one picture ahead; 0: nothing to do */
{
    long long ms; int i, change, v; const ASS_Image* img; double t, t0; if (!hear(&p_)) return 0; floor_ = p_.floor; t0 = jff_now();
    if (p_.run != seenRun || p_.pictures != seenPictures || p_.serial != seenSerial) { seenRun = p_.run; seenPictures = p_.pictures; seenSerial = p_.serial; forget(p_.serial, LLONG_MIN); if (level > 1 && t0 - since > 1000) level = 0, leave(); if (a_.t) again(); done = -INFINITY; shownAny = 0; slow = 0; }
    if (level && t0 - since > REST) { level = 0; leave(); } if (div_ > 1 && !level && t0 - halfSince > REST) { div_ = 1; seenGeo = 0; } if (a_.t && p_.geo != seenGeo) { seenGeo = p_.geo; shape(); again(); shownAny = 1; }
    if ((v = version) != fedAt) { long long first = LLONG_MAX; close_open(); jx_p_lock(door); for (i = nEv; i-- && !ev[i].fed; ) if (ev[i].serial == p_.serial && ev[i].start < first) first = ev[i].start; jx_p_unlock(door); fedAt = v; nextStart = LLONG_MIN; if (first <= done * 1000 + 1) done = -INFINITY; }      /* it came late: the pictures on the way once more */
    { const double gap = p_.n > 1 ? p_.t[1] - p_.t[0] : .04; int behind = gap > 0 ? (int)(slow / 1000 / gap) : 0; for (i = 0; i < p_.n && p_.t[i] <= done; i++) {} if (i == p_.n) return 0; if (i == 0 && p_.n > 1 && done > -INFINITY && slow > 5) i = 1 + behind, sum.skipped++; if (i >= p_.n) i = p_.n - 1; }      /* late: not the one on the screen but the first that can still be in time */
    t = p_.t[i]; ms = (long long)floor(t * 1000 + 1e-4); forget(p_.serial, (long long)(p_.t[0] * 1000) - 1000); if (level > 1) { if (!lines(t, ms)) return 0; done = t; done_++; return 1; }
    if (nextStart <= ms + 1000) { nextStart = LLONG_MAX; for (int k = 0; k < nEv; k++) { struct Event e; jx_p_lock(door); e = ev[k]; if (!e.fed && e.start <= ms + 1000) ev[k].fed = 1; jx_p_unlock(door); if (e.fed || e.serial != p_.serial) continue; if (e.start <= ms + 1000) feed(&e); else if (e.start < nextStart) nextStart = e.start; } }
    img = ass_render_frame(a_.r, a_.t, ms, &change); if (done == -INFINITY || change) { if ((i = compose(img, t)) < 0) { if (div_ == 1) { jx_subs_log("subtitles in half the resolution: they fill too much of the screen"); div_ = 2; halfSince = t0; seenGeo = 0; return 1; } level = 2; since = t0; leave(); } if (!i) return 1; }
    done = t; done_++; sum.drawn++; t0 = jff_now() - t0; slow += ((t0 < 1000 ? t0 : 1000) - slow) * .3; sum.ms += t0; if (t0 > sum.worst) sum.worst = t0; if (t0 < 120 || div_ > 1) heavy = 0; else if (++heavy == 8) { jx_subs_log("subtitles in half the resolution: they take too long to draw"); div_ = 2; halfSince = jff_now(); seenGeo = 0; } return 1;
}
static int drawing(void* p)
{
    (void)p; if (jx_jump_set(out)) { drop(); if (!quit) { if (sum.starved) { sum.starved = 0; if (level < 2) level++; since = jff_now(); if (level == 1) div_ = 2, halfSince = since; snprintf(said, sizeof said, "no memory for subtitles (%d KB in use): %s", sum.peak >> 10, level == 1 ? "half the resolution" : "plain lines"); jx_subs_log(said); } else if (!level) div_ = 1; seenRun = 0; done = -INFINITY; } }
    if (!quit && level < 2) { const double t = jff_now(); start_(); for (int i = 0; i < nFont && level < 2; i++) if (there(&font[i])) break; else if (i == nFont - 1) level = 2, since = 1e18; if (jff_now() - t > 500) { snprintf(said, sizeof said, "subtitles: %d ms to begin", (int)(jff_now() - t)); jx_subs_log(said); } if (level > 1) drop(); }
    while (!quit) if (!work()) jff_sleep(6000); drop(); return 0;
}
/* ---- from the reader's thread */
static void let_go(void) { for (int i = 0; i < nEv; i++) jx_subs_unkeep(ev[i].text); jx_subs_unkeep(ev); ev = NULL; nEv = mostEv = textBytes = 0; jx_mutex_free(door); door = NULL; jx_subs_unkeep((void*)track_.header); jx_subs_unkeep(came); track_.header = NULL; came = NULL; }
int jx_subs_open(const struct SubsTrack* t)
{
    char* h; if (sick || open_ || thread || t->w <= 0 || t->h <= 0) return 0; track_ = *t; came = jx_subs_keep((t->nfonts + 1) * sizeof *came); h = jx_subs_keep(t->bytes + 1); track_.header = h; door = jx_mutex(); if (!came || !h || !door) { let_go(); return 0; } memcpy(h, t->header ? t->header : "", t->header ? t->bytes : 0); if (!t->header) track_.bytes = 0; if (t->nfonts) memcpy(came, t->fonts, t->nfonts * sizeof *came); track_.fonts = came; snprintf(language, sizeof language, "%s", t->language ? t->language : ""); if (!strcmp(language, "und")) language[0] = 0;
    quit = 0; kana = hangul = version = fedAt = 0; level = heavy = 0; div_ = 1; since = 0; slow = 0; seenRun = 0; poolMost = POOL_MOST; floor_ = 25; { const unsigned p = sum.pictures; memset(&sum, 0, sizeof sum); sum.pictures = sum.picturesPeak = p; } run_++; fence(); open_ = 1; if ((thread = jx_p_thread(drawing, "subtitles", NULL))) return 1; open_ = 0; let_go(); return 0;
}
void jx_subs_stop(void) { quit = 1; }
void jx_subs_close(void)
{
    if (!thread) return; quit = 1; jx_p_join(thread); thread = NULL; open_ = 0; run_++; if (sick) while (regions) { struct Region* r = regions; regions = r->next; jx_subs_unpage(r); } snprintf(said, sizeof said, "subtitles: %d pictures drawn, %.1f ms on average, %.1f at worst, %d late; most memory %d KB and %d KB of images", sum.drawn, sum.drawn ? sum.ms / sum.drawn : 0, sum.worst, sum.skipped, sum.peak >> 10, sum.picturesPeak >> 10); jx_subs_log(said); let_go();
}
void jx_subs_fault(void) { sick = 1; }
void jx_subs_end(void)
{
    open_ = 0; run_++; for (int i = 0; i < SLOTS; i++) { if (slot[i].mem) jx_subs_unpicture(slot[i].mem); memset(&slot[i], 0, sizeof slot[i]); } sum.pictures = 0; while (regions) { struct Region* r = regions; regions = r->next; jx_subs_unpage(r); } memset(list, 0, sizeof list); memset(filled, 0, sizeof filled); memset(&now_, 0, sizeof now_); memset(&want, 0, sizeof want); changed = 0; thread = NULL;
}
int jx_subs_test_done(void) { return done_; }
/* HarfBuzz leaves its old vertical kerning function out (HB_DISABLE_DEPRECATED); fonts bring none worth it, libass only asks for it once */
void hb_font_funcs_set_glyph_v_kerning_func(hb_font_funcs_t* f, hb_font_get_glyph_v_kerning_func_t g, void* p, hb_destroy_func_t gone) { }
