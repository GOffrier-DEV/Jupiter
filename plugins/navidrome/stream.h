// A song on its way from the server: a thread of its own loads ahead into memory, the player reads from there.
#pragma once
#include "server.h"
namespace nav
{
enum { RING = 4 << 20, BEHIND = 256 << 10, TAIL = 96 << 10, GOES_ON = 512 << 10 };         // kept ahead at most; kept behind the reader; the song's end, loaded first; a jump this far ahead just waits
enum { STREAM_ALL = -1, STREAM_NO_SONG = -2, STREAM_NO_SERVER = -3 };
struct Stream
{
    char id[208], how[48]; Account a; host::Lock l; int refs; volatile long gone; int fault;   // refs: the player and the thread; who leaves last tidies up
    u8* ring; int cap; s64 size, first, have, at, want; bool headed;                       // ring: bytes first to have. size: -1 = not known yet. at: the reader. want: load from here instead, -1 = go on
    u8* tail; int tailN; s64 tailAt; u32 good;                                            // good: when the last bytes came
    bool here(s64 p) const { return p >= first && p < have; } bool inTail(s64 p) const { return tailN && p >= tailAt && p < tailAt + tailN; } bool toEnd() const { return size >= 0 && have >= size; }
    int room() { if (here(at) || at == have) { const s64 keep = at - (BEHIND < cap / 4 ? BEHIND : cap / 4); if (keep > first) first = keep; } return cap - (int)(have - first); }   // makes room behind the reader
};
static host::Lock streamDoor;
static void leave(Stream* s) { { Held h(streamDoor); if (--s->refs) return; } free(s->ring); free(s->tail); host::toss(s); }
static bool stillWanted(void* p) { return !((Stream*)p)->gone; }
static bool newPlace(void* p) { Stream& s = *(Stream*)p; return !s.gone && s.want < 0; }
static void failed(Stream& s, int why) { Held h(s.l); if (!s.fault) s.fault = why; }
// The answer to one request, up to its end or a new wish. head: a request for the song's end only
static void load(Stream& s, Http& h, s64 from, bool head)
{
    char* path = (char*)malloc(1024); if (!path) return failed(s, STREAM_NO_SONG); Text t(path, 1024); where(s.a, "stream", "", t); t.raw("&id=").form(s.id).raw(s.how); const bool got = h.start(s.a.place, path, head ? -2 : from, head ? TAIL : -1, Tick(head ? stillWanted : newPlace, &s), 15000); free(path); if (!got) return;
    if (h.status == 416 && s.size >= 0 && from >= s.size) { h.end(); return; } if (h.status == 404 || h.status == 200 && h.json || h.status == 403) { failed(s, STREAM_NO_SONG); h.end(); return; } if (h.status != 200 && h.status != 206) { host::logf("song: answer %d", h.status); h.end(); if (h.status < 500) failed(s, STREAM_NO_SONG); return; }
    const bool part = h.status == 206; if (head && part)
    {
        if (h.total < 0 || h.length < 0 || h.length > TAIL) { h.end(); return; } u8* b = (u8*)malloc((size_t)h.length); int n = 0; u32 last = host::ticks(); while (b && n < h.length && !s.gone && !halt) { const int k = h.read(b + n, (int)h.length - n); if (k < 0) break; if (k) { n += k; last = host::ticks(); } else if (since(last, 10000)) break; else host::wait(h.l.s, 30); }
        h.end(); if (b && n == h.length) { Held k(s.l); s.tail = b; s.tailN = n; s.tailAt = h.from; s.size = h.total; s.good = host::ticks(); } else free(b); return;
    }
    s64 skip = part ? 0 : from < 0 ? 0 : from;                                            // a server that sends everything from the beginning instead
    { Held k(s.l); if (part && h.total >= 0) s.size = h.total; else if (!part && h.length >= 0) s.size = h.length; if (!s.ring) { s.cap = s.size >= 0 && s.size < RING ? (int)s.size + 1 : RING; while ((s.ring = (u8*)malloc(s.cap)) == NULL && s.cap > 512 << 10) s.cap /= 2; if (!s.ring) { s.fault = STREAM_NO_SONG; s.gone = 1; host::logf("song: no memory"); } } s.headed = true; if (head) s.first = s.have = 0; }
    char* waste = skip ? (char*)malloc(8192) : NULL; if (skip && !waste) { h.end(); return failed(s, STREAM_NO_SONG); } u32 last = host::ticks();
    while (!s.gone && !halt && s.want < 0)
    {
        int k; if (skip) { k = h.read(waste, skip < 8192 ? (int)skip : 8192); if (k > 0) skip -= k; }
        else
        {
            int off, n; { Held x(s.l); n = s.room(); off = (int)(s.have % s.cap); if (n > s.cap - off) n = s.cap - off; }
            if (!n) { host::sleep(40); last = host::ticks(); continue; } k = h.read(s.ring + off, n); if (k > 0) { Held x(s.l); s.have += k; s.good = host::ticks(); }   // nobody reads that part before "have" has moved
        }
        if (k > 0) last = host::ticks(); else if (k < 0) { if (h.whole) { Held x(s.l); if (!skip && s.want < 0) { if (s.size >= 0 && s.have > s.size || s.size < 0 || !h.chunked && h.length < 0) s.size = s.have; } } break; } else if (since(last, 10000)) break; else host::wait(h.l.s, 30);
    }
    free(waste); h.end();
}
static void loader(void* p)
{
    Stream& s = *(Stream*)p; Http* h = newHttp(); if (!h) failed(s, STREAM_NO_SONG); bool head = true; int tries = 0; s.good = host::ticks();
    while (h && !s.gone && !halt)
    {
        s64 from; { Held k(s.l); if (s.want >= 0) { s.first = s.have = s.want; s.want = -1; s.fault = 0; s.good = host::ticks(); tries = 0; } if (s.fault || s.headed && s.toEnd()) from = -1; else { from = s.have; if (s.headed && !s.room()) from = -1; } } if (from < 0) { host::sleep(40); s.good = host::ticks(); continue; }
        const s64 was = s.have; load(s, *h, from, head); const bool tail = head && s.tailN; if (tail) { head = false; tries = 0; continue; } head = false; if (s.want >= 0 || s.gone || s.headed && s.toEnd()) continue; if (s.have > was) tries = 0; else tries++;
        if (since(s.good, 20000)) { failed(s, STREAM_NO_SERVER); reach = -1; } for (int i = 0; i < 20 && tries && !s.gone && !halt && s.want < 0; i++) host::sleep(tries < 3 ? 15 : 50);
    }
    drop(h); leave(&s);
}
static Stream* openStream(const char* id, const char* how)
{
    Stream* s = (Stream*)host::big(sizeof(Stream)); if (!s) return NULL; copy(s->id, id, sizeof s->id); copy(s->how, how, sizeof s->how); s->a = who(); s->l.make(); s->size = s->want = -1; s->refs = 2; if (!s->a.on || s->a.refused) s->fault = STREAM_NO_SERVER; if (!host::thread(loader, s)) { host::toss(s); return NULL; } return s;
}
static void closeStream(Stream* s) { s->gone = 1; leave(s); }
static int readyStream(Stream* s, long long* size)                                       // never waits. The size is written when it is known
{
    Held h(s->l); if (size) *size = s->size; if (s->size >= 0 && s->at >= s->size) return STREAM_ALL; if (s->here(s->at)) { if (s->toEnd() || s->fault) return STREAM_ALL; return s->have - s->at > 0x7FFFFFFF ? 0x7FFFFFFF : (int)(s->have - s->at); } if (s->inTail(s->at)) return STREAM_ALL; return s->fault;
}
static int readStream(Stream* s, void* to, int n)                                        // waits up to 10 seconds. 0: the end, -1: nothing came
{
    if (n <= 0) return 0; const u32 t = host::ticks();
    for (;;)
    {
        {
            Held h(s->l); if (s->size >= 0 && s->at >= s->size) return 0;
            if (s->here(s->at)) { const int off = (int)(s->at % s->cap); int k = (int)(s->have - s->at < n ? s->have - s->at : n); if (k > s->cap - off) k = s->cap - off; memcpy(to, s->ring + off, k); s->at += k; return k; }
            if (s->inTail(s->at)) { const int off = (int)(s->at - s->tailAt); const int k = s->tailN - off < n ? s->tailN - off : n; memcpy(to, s->tail + off, k); s->at += k; return k; }
            if (s->fault) return -1; if (s->want < 0 && s->headed && (s->at < s->first || s->at > s->have + GOES_ON)) s->want = s->at;
        }
        if (halt || since(t, 10000)) return -1; host::sleep(5);
    }
}
static long long seekStream(Stream* s, long long to)
{
    Held h(s->l); if (to < 0 || s->size >= 0 && to > s->size) return -1; s->at = to; if (!s->here(to) && !s->inTail(to) && to != s->size && s->headed && (to < s->first || to > s->have + GOES_ON)) { s->want = to; } else if (s->here(to)) s->want = -1; return to;
}
static void beginStreams() { streamDoor.make(); }
}
