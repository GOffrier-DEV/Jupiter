// The music player. Two things can play: media_decoded.h, for lists with songs only a plugin can decode, and otherwise the console's own player (XMP), so it goes on while the user looks around. Our own songs become a title playlist; what the
// console's library, players on USB and Windows Media Connect computers offer is listed and played by the system itself. Worker thread only, except "sounding" and "line".
#pragma once
#include <xmp.h>
#include "media_guide.h"
namespace media_music
{
using media_files::Song;
enum { MAX_LIST = 500, MAX_SOURCES = 8 };
static volatile LONG sounding, change;                                                   // sounding: music is playing now, for sound.h. change goes up when the song or the state is another one
static char title[128], artist[128], album[128]; static DWORD length; static XMP_STATE state; static bool loaded;   // what plays, as the console reports it
static XMP_HANDLE list; static bool pausedByFilm; 
// alone: one song only; meet: whatever plays now has just begun. The clock: ms heard until "since"; known: the song was heard from its start
static bool alone, meet; static int ownAt = -1; static DWORD base, since; static bool known;
static XMP_MEDIASOURCEINFO source[MAX_SOURCES]; static DWORD sources;

// What the interface draws, on any page: written by the worker, copied by the drawing thread when "serial" is another one
struct Face { char title[128], artist[128], album[128], next[128]; DWORD length, base, since; bool loaded, playing, known, shuffle, repeat, alone; ULONGLONG key; };   // key: the picture that belongs to it, see media_cover.h
static Face face; static volatile LONG serial; static CRITICAL_SECTION faceDoor; static bool faced;
static DWORD place(const Face& f) { DWORD t = f.base + (f.playing ? GetTickCount() - f.since : 0); return !f.length || t <= f.length ? t : f.alone && f.repeat ? t % f.length : f.length; }   // ms into the song
static struct { Song* at; XMP_HANDLE* h; int n; } own;                                   // the songs of the list that XMP plays, when they are ours: full titles and where the files are
static DWORD rebuild(int k); static void stop();
static bool dirty;                                                                     // the user has changed the order since XMP got the list: it learns of it when the next song is due, so that the one that plays is not cut off
static void disown() { media_image::toss(own.at); delete[] own.h; own.at = NULL; own.h = NULL; own.n = 0; ownAt = -1; dirty = false; }
static void remember(const Song* const* s, int n, const XMP_HANDLE* h) { disown(); own.at = (Song*)media_image::big(n * sizeof(Song)); if (!own.at) return; own.h = new XMP_HANDLE[n]; for (int i = 0; i < n; i++) { own.at[i] = *s[i]; own.h[i] = h[i]; } own.n = n; }
static bool begins(const char* all, const char* part) { const size_t n = strlen(part); return !strncmp(all, part, n) && (!all[n] || n > 30); }   // XMP keeps 39 letters
static int find(XMP_HANDLE h, const char* t, const char* a)                              // which of ours is playing: by its handle, else by what it is called, the nearest after the last one
{
    for (int i = 0; i < own.n && h; i++) if (own.h[i] == h) return i; for (int k = 0; k < own.n; k++) { const int i = (max(ownAt, 0) + k) % own.n; if (begins(own.at[i].title, t) && begins(own.at[i].artist, a)) return i; } return -1;
}
static struct { char path[260], title[128], artist[128], album[128]; } after;              // the song that comes next, title "" = not known; under faceDoor
static char where[260];                                                                 // the file of what is loaded, "" = not known; under faceDoor
static struct Queue { char title[MAX_LIST][64]; int n, at; } queue;                          // the list that plays, for a page that shows it; under faceDoor
static void lineUp()
{
    static Queue q; ZeroMemory(&q, sizeof q); const bool decoded = media_decoded::active(); if (decoded) EnterCriticalSection(&media_decoded::door);
    const int now = !loaded ? -1 : decoded ? media_decoded::placeOf(media_decoded::heard) : ownAt, all = now < 0 ? 0 : decoded ? media_decoded::count : own.n; if (now >= 0 && now < all) { q.at = now; q.n = min((int)MAX_LIST, all); for (int i = 0; i < q.n; i++) letters::copy(q.title[i], sizeof q.title[i], (decoded ? media_decoded::list[media_decoded::way[i]] : own.at[i]).title); }
    if (decoded) LeaveCriticalSection(&media_decoded::door); if (memcmp(&q, &queue, sizeof q)) { EnterCriticalSection(&faceDoor); queue = q; LeaveCriticalSection(&faceDoor); InterlockedIncrement(&serial); }
}
static void show(const Song* file, const XMP_SONGID* id, const Song* next, bool another, DWORD heard)   // the end of every poll. another: another song than last time, heard for so many ms
{
    static XMP_STATE was; static bool first = true; const DWORD n = GetTickCount(); const bool on = state == XMP_STATE_PLAYING; if (another) { base = heard; since = n; known = !first; } else if (on != (was == XMP_STATE_PLAYING)) { if (!on) base += n - since; since = n; } was = state; if (loaded || state == XMP_STATE_IDLE) first = false;
    if (!faced) { InitializeCriticalSection(&faceDoor); faced = true; } static Face f; ZeroMemory(&f, sizeof f); f.loaded = loaded; if (loaded) { strcpy_s(f.title, title[0] ? title : "Unknown song"); strcpy_s(f.artist, artist); strcpy_s(f.album, album); f.length = length; f.playing = on; f.known = known; f.base = base; f.since = on ? since : 0; f.alone = alone; if (next) strcpy_s(f.next, next->title); }
    if (strcmp(where, file && loaded ? file->path : "")) { EnterCriticalSection(&faceDoor); strcpy_s(where, file && loaded ? file->path : ""); LeaveCriticalSection(&faceDoor); }
    const char* n1 = loaded && next ? next->path : ""; if (strcmp(after.path, n1)) { EnterCriticalSection(&faceDoor); strcpy_s(after.path, n1); strcpy_s(after.title, n1[0] ? next->title : ""); strcpy_s(after.artist, n1[0] ? next->artist : ""); strcpy_s(after.album, n1[0] ? next->album : ""); LeaveCriticalSection(&faceDoor); InterlockedIncrement(&serial); }
    f.shuffle = media_files::shuffle; f.repeat = media_files::repeat; lineUp();
    if (loaded) { ULONGLONG k = 14695981039346656037ULL; const char* t[3] = { file ? file->path : title, file ? "" : artist, file ? "" : album }; for (int i = 0; i < 3; i++) for (const char* c = t[i]; *c; c++) k = (k ^ (BYTE)*c) * 1099511628211ULL; f.key = k | 1; media_cover::want(f.key, file ? file->path : NULL, id ? *id : NULL); }
    if (memcmp(&f, &face, sizeof f)) { EnterCriticalSection(&faceDoor); face = f; LeaveCriticalSection(&faceDoor); InterlockedIncrement(&serial); }
}
static const char* reason(DWORD e) { return e == media_decoded::ERROR_NO_SOURCE ? "The music server cannot be reached" : e == ERROR_ACCESS_DENIED ? "The guide is in charge of the music. Stop it there first." : e == ERROR_UNSUPPORTED_TYPE ? "This song cannot be played. Most formats need the FFmpeg plugin" : e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "The song is no longer there" : "The console's player refused this music"; }
#ifdef TEST_SONG                                                                          // the emulator has no player: the songs of the library, as if they played, for looking at the pages
static int fakeAt = TEST_SONG; static bool fakePaused;
static void poll()
{
    const media_files::Library* l = media_files::now; if (!l || !l->done || !l->songs.n) return; const int n = l->songs.n; const Song &s = l->songs.at[(fakeAt + n) % n], &next = l->songs.at[(fakeAt + 1) % n]; static int was = -1; const bool another = was != fakeAt; was = fakeAt;
    state = fakePaused ? XMP_STATE_PAUSED : XMP_STATE_PLAYING; loaded = true; strcpy_s(title, s.title); strcpy_s(artist, s.artist); strcpy_s(album, s.album); length = s.ms; show(&s, NULL, &next, another, 61000);
}
static void realPoll()
#else
static void poll()
#endif
{
    if (media_decoded::active())
    {
        EnterCriticalSection(&media_decoded::door); static Song n; n = media_decoded::now; const DWORD began = media_decoded::began; LeaveCriticalSection(&media_decoded::door); static DWORD beganSeen; const XMP_STATE s = media_decoded::playing ? XMP_STATE_PLAYING : XMP_STATE_PAUSED;
        if (s != state || strcmp(n.title, title) || strcmp(n.artist, artist) || strcmp(n.album, album) || n.ms != length) { state = s; strcpy_s(title, n.title); strcpy_s(artist, n.artist); strcpy_s(album, n.album); length = n.ms; loaded = true; InterlockedIncrement(&change); sys::logf("media: decoded music state %d, %s, %u ms\n", s, title, length); } sounding = s == XMP_STATE_PLAYING;
        const int k = media_decoded::placeOf(media_decoded::heard) + 1, m = media_decoded::count; alone = m == 1; const Song* next = m < 2 ? NULL : k < m ? &media_decoded::list[media_decoded::way[k]] : media_decoded::repeat ? &media_decoded::list[media_decoded::way[0]] : NULL; const bool another = began != beganSeen; beganSeen = began; show(&n, NULL, next, another, GetTickCount() - began); { static DWORD told; if (another || GetTickCount() - told > 900) { told = GetTickCount(); plugins::hearing(n.path, face.playing, place(face), n.ms); } } media_guide::follow(); return;
    }
    media_guide::letGo(); plugins::hearing(NULL, false, 0, 0); if (InterlockedExchange(&media_decoded::lost, 0)) shell::toast("%s", reason(media_decoded::ERROR_NO_SOURCE));
    XMP_STATE s = XMP_STATE_IDLE; if (XMPGetStatus(&s) != ERROR_SUCCESS) s = XMP_STATE_IDLE; static XMP_SONGINFO i; char t[128] = "", a[128] = "", b[128] = ""; DWORD ms = 0;
    if (s != XMP_STATE_IDLE) { ZeroMemory(&i, sizeof i); const DWORD e = XMPGetCurrentSong(&i, NULL); if (e == ERROR_SUCCESS) { sys::narrow(t, sizeof t, i.wszTitle); sys::narrow(a, sizeof a, i.wszArtist); sys::narrow(b, sizeof b, i.wszAlbum); ms = i.dwDuration; } }
    if (dirty && own.n) { if (s == XMP_STATE_IDLE) dirty = false; else if (t[0] && ownAt >= 0) { const int k = find(i.hSong, t, a); if (k != ownAt) { const int want = media_files::shuffle ? max(k, 0) : (ownAt + 1) % own.n; if (!want && !media_files::shuffle && !media_files::repeat) { stop(); return; } rebuild(want); return; } } }
    const Song* mine = NULL; bool another = false; if (s == XMP_STATE_IDLE) ownAt = -1; else if (own.n) { const int k = find(i.hSong, t, a); another = k != ownAt; ownAt = k; if (k >= 0) { mine = &own.at[k]; strcpy_s(t, mine->title); strcpy_s(a, mine->artist); strcpy_s(b, mine->album); if (!ms) ms = mine->ms; } }
    another = another || meet || strcmp(t, title) || strcmp(a, artist) || strcmp(b, album) || s != XMP_STATE_IDLE && !loaded; meet = false; alone = own.n == 1;
    if (s != state || strcmp(t, title) || strcmp(a, artist) || strcmp(b, album) || ms != length) { state = s; strcpy_s(title, t); strcpy_s(artist, a); strcpy_s(album, b); length = ms; loaded = s != XMP_STATE_IDLE; InterlockedIncrement(&change); sys::logf("media: music state %d, song of %u ms\n", s, ms); }
    if (s == XMP_STATE_PLAYING) media_guide::take(); else if (s == XMP_STATE_IDLE && media_guide::mine) media_guide::release(false);   // over, or stopped in the guide
    sounding = s == XMP_STATE_PLAYING; const Song* next = !mine || own.n < 2 || media_files::shuffle ? NULL : ownAt + 1 < own.n ? &own.at[ownAt + 1] : media_files::repeat ? &own.at[0] : NULL; show(mine, mine || s == XMP_STATE_IDLE ? NULL : &i.Details.Id, next, another, 0);   // shuffled, only the console knows what comes next
}
// The volume: settings::now.loud is what the dial and the System tab turn. The console's own player keeps one for itself that the guide can turn as well:
// then ours follows. The guide shows the plain level in per cent, so ours is not squared as the volume of the interface is: both show the same number.
static volatile LONG wantExact = -1;                                                     // per cent, from a slider
static volatile LONG exact = -1;                                                         // per cent in the guide, which also has the numbers between our steps
static int percent() { const int v = settings::now.loud * 5, e = exact; return e >= 0 && abs(e - v) < 3 ? e : v; }
static void loudness()                                                                   // worker, five times a second
{
    static int put = -1; static DWORD looked, turned; static bool unsaved; const DWORD n = GetTickCount(); int& v = settings::now.loud; float x = 1;
    { const LONG w = InterlockedExchange(&wantExact, -1); if (w >= 0) { const DWORD e = media_guide::setVolume(w / 100.0f); if (e) sys::logf("media: volume refused, %u\n", e); media_decoded::gain = w / 100.0f; exact = w; v = put = (int)(w + 2) / 5; looked = turned = n; unsaved = true; } }
    if (put < 0 || loaded && v == put && n - looked > 1000) { looked = n; if (media_guide::volume(x)) { exact = (LONG)(x * 100 + .01f); const int k = max(0, min(20, (int)(x * 20 + .5f))); if (put < 0 ? k > 0 && k < 20 : k != put) { if (v != k) { unsaved = true; turned = n; } v = put = k; media_decoded::gain = k / 20.0f; } } }
    if (v != put) { const int k = v; exact = k * 5; const DWORD e = media_guide::setVolume(k / 20.0f); if (e) sys::logf("media: volume refused, %u\n", e); media_decoded::gain = k / 20.0f; put = k; looked = turned = n; unsaved = true; }
    if (unsaved && n - turned > 1500) { unsaved = false; settings::save(); }
}
static DWORD start(XMP_HANDLE next, XMP_HANDLE first, const Song* const* s = NULL, int n = 0, const XMP_HANDLE* h = NULL)   // s, n, h: the songs when they are ours
{
    media_decoded::tell(media_decoded::STOP); media_guide::letGo(); if (media_guide::held()) media_guide::release(true); media_guide::refused = false;
    media_guide::behave();
    if (list) { XMPStop(NULL); XMPDeleteTitlePlaylist(list); list = NULL; }              // the old list goes first: deleting it later stops the new one too
    const DWORD e = XMPPlayTitlePlaylist(next, first, NULL); if (e) { XMPDeleteTitlePlaylist(next); return e; } list = next; pausedByFilm = false; if (s) remember(s, n, h); else disown(); meet = true; Sleep(50); poll(); return 0;
}
// Our own list of MP3 and WMA files
static DWORD playFiles(const Song* const* s, int n, int first)
{
    if (n < 1) return ERROR_FILE_NOT_FOUND; int from = 0; if (n > MAX_LIST) { from = max(0, min(n - MAX_LIST, first - 20)); n = MAX_LIST; } s += from; first -= from;
    struct Text { WCHAR path[260], title[40], artist[40], album[40]; }; Text* t = (Text*)media_image::big(n * sizeof(Text)); XMP_SONGDESCRIPTOR* d = (XMP_SONGDESCRIPTOR*)media_image::big(n * sizeof(XMP_SONGDESCRIPTOR)); XMP_HANDLE *h = (XMP_HANDLE*)media_image::big(n * sizeof(XMP_HANDLE)), pl = NULL; DWORD e = ERROR_OUTOFMEMORY;
    if (t && d && h)
    {
        for (int i = 0; i < n; i++) { letters::bytesToWide(t[i].path, 260, s[i]->path); sys::widen(t[i].title, 40, s[i]->title); sys::widen(t[i].artist, 40, s[i]->artist); sys::widen(t[i].album, 40, s[i]->album); XMP_SONGDESCRIPTOR& k = d[i]; k.pwszFilePath = t[i].path; k.pwszTitle = t[i].title; k.pwszArtist = t[i].artist; k.pwszAlbum = t[i].album; k.pwszAlbumArtist = t[i].artist; k.pwszGenre = L""; k.dwTrackNumber = s[i]->track; k.dwDuration = s[i]->ms; k.eSongFormat = !_stricmp(media_files::dot(s[i]->path), "wma") ? XMP_SONGFORMAT_WMA : XMP_SONGFORMAT_MP3; }
        e = XMPCreateTitlePlaylist(d, n, XMP_CREATETITLEPLAYLISTFLAG_NONE, L"Jupiter", h, &pl); sys::logf("media: playlist of %d songs, result %u\n", n, e); if (!e) e = start(pl, first >= 0 ? h[first] : NULL, s, n, h);
    }
    media_image::toss(t); media_image::toss(d); media_image::toss(h); return e;
}
static bool plain(const Song& s) { if (plugins::remote(s.path)) return false; const char* e = media_files::dot(s.path); return !_stricmp(e, "mp3") || !_stricmp(e, "wma"); }
static DWORD playDetails(XMP_SONGDETAILS* s, int n, int first, const Song* const* ours = NULL) { XMP_HANDLE pl = NULL, *h = new XMP_HANDLE[n]; DWORD e = XMPCreateSongPlaylist((LPCXMP_SONGDETAILS)s, n, h, &pl); if (!e) e = start(pl, first >= 0 ? h[first] : NULL, ours, n, h); delete[] h; return e; }
static DWORD playLibrary(const Song* const* s, int n, int first);
// Plays n songs from "first" on; more than the player takes in one list: a window around the chosen song. The player opens WAV, FLAC and Opus only
// as songs of the console's own library, and only with the NXEfix plugin: a list with such songs is looked up there. any = the user asked for the
// list, not for this song: songs that cannot play are passed over.
static DWORD playSome(const Song* const* s, int n, int first, bool any); static DWORD play(const Song* const* s, int n, int first, bool any = false)
{
    if (n < 1) return ERROR_FILE_NOT_FOUND; if (first < 0 || first >= n) first = 0; const Song** t = n > MAX_LIST && media_files::shuffle ? (const Song**)media_image::big(n * sizeof(Song*)) : NULL; if (!t) return playSome(s, n, first, any);
    memcpy(t, s, n * sizeof(Song*)); t[0] = s[first]; t[first] = s[0]; static DWORD x; x ^= GetTickCount() | 1; for (int i = 1; i < MAX_LIST; i++) { x = x * 1664525 + 1013904223; const int j = i + (x >> 8) % (n - i); const Song* k = t[i]; t[i] = t[j]; t[j] = k; } const DWORD e = playSome(t, MAX_LIST, 0, any); media_image::toss(t); return e;   // shuffled: any of them, not only the neighbours
}
static DWORD playSome(const Song* const* s, int n, int first, bool any)
{
    int from = 0; if (n > MAX_LIST) { from = max(0, min(n - MAX_LIST, first - 20)); n = MAX_LIST; } s += from; first -= from; bool all = true; for (int i = 0; i < n; i++) if (!plain(*s[i])) all = false; if (all) return playFiles(s, n, first);
    bool dec = true; for (int i = 0; i < n && dec; i++) dec = plugins::decodes(s[i]->path) || any && i != first; if (dec) { if (!media_guide::list) media_guide::release(true); media_decoded::repeat = media_files::repeat; const DWORD e = media_decoded::play(s, n, first, media_files::shuffle); Sleep(30); poll(); if (!e || any && media_decoded::active()) return 0; media_decoded::tell(media_decoded::STOP); if (e == media_decoded::ERROR_NO_SOURCE) { InterlockedExchange(&media_decoded::lost, 0); return e; } }   // the whole list, so that MP3s in between follow without a gap
    if (!plugins::remote(s[first]->path) && !playLibrary(s, n, first)) return 0; if (any) for (int i = 0; i < n && !plain(*s[first]); i++) first = (first + 1) % n; if (!plain(*s[first])) return ERROR_UNSUPPORTED_TYPE; const Song** t = new const Song*[n]; int k = 0, at = 0; for (int i = 0; i < n; i++) if (plain(*s[i])) { if (i == first) at = k; t[k++] = s[i]; } const DWORD e = playFiles(t, k, at); delete[] t; return e;
}
static bool playRemote(int source, const JupiterSong* s, int n, int first, bool shuffle)    // for a plugin, see plugins.h
{
    n = min(n, 5000); if (first >= n) return false; Song* t = (Song*)media_image::big(n * sizeof(Song)); const Song** p = (const Song**)media_image::big(n * sizeof(Song*)); DWORD e = ERROR_OUTOFMEMORY;
    if (t && p) { for (int i = 0; i < n; i++) { Song& o = t[i]; ZeroMemory(&o, sizeof o); plugins::remotePath(o.path, sizeof o.path, source, s[i]); letters::copy(o.title, sizeof o.title, s[i].title ? s[i].title : ""); letters::copy(o.artist, sizeof o.artist, s[i].artist ? s[i].artist : ""); letters::copy(o.album, sizeof o.album, s[i].album ? s[i].album : ""); o.track = max(0, s[i].track); o.ms = max(0, s[i].ms); p[i] = &o; } if (shuffle && !media_files::shuffle) { media_files::shuffle = true; media_files::save(); } e = play(p, n, first); }
    media_image::toss(t); media_image::toss(p); if (e) shell::toast("%s", reason(e)); return !e;
}
static void makeRoom() { if (state != XMP_STATE_PLAYING) return; if (media_decoded::active()) media_decoded::tell(media_decoded::PAUSE); else media_guide::pause(); pausedByFilm = true; }   // for a film
static void goOn() { pausedByFilm = false; if (media_decoded::active()) media_decoded::tell(media_decoded::GO_ON); else media_guide::resume(); poll(); }
static void toggle()
{
#ifdef TEST_SONG
    fakePaused = !fakePaused; poll(); return;
#endif
    if (media_decoded::active()) { media_decoded::tell(media_decoded::playing ? media_decoded::PAUSE : media_decoded::GO_ON); poll(); return; } if (state == XMP_STATE_PLAYING) media_guide::pause(); else media_guide::resume(); Sleep(50); poll(); }
static void skip(bool next)
{
#ifdef TEST_SONG
    fakeAt += next ? 1 : -1; poll(); return;
#endif
    if (media_decoded::active()) { media_decoded::tell(next ? media_decoded::NEXT : media_decoded::BEFORE); poll(); return; } if (dirty && own.n && ownAt >= 0) { rebuild((ownAt + (next ? 1 : own.n - 1)) % own.n); return; } media_guide::skip(next); Sleep(80); meet = true; poll(); }
static void stop() { dirty = false; if (media_decoded::active()) { media_decoded::tell(media_decoded::STOP); poll(); return; } media_guide::release(true); Sleep(50); poll(); }
static void behave() { media_decoded::repeat = media_files::repeat; if (media_decoded::active()) media_decoded::behave(media_files::shuffle); else media_guide::behave(); media_files::save(); poll(); }

// ---- the user changes the list that plays; k = places in "queue"
static DWORD rebuild(int k)                                                              // XMP cannot change a list: it gets a new one, from song k on
{
    const int n = own.n; Song* c = (Song*)media_image::big(n * sizeof(Song)); const Song** p = (const Song**)media_image::big(n * sizeof(Song*)); DWORD e = ERROR_OUTOFMEMORY; dirty = false;
    if (c && p) { memcpy(c, own.at, n * sizeof(Song)); for (int i = 0; i < n; i++) p[i] = c + i; e = playSome(p, n, k, true); } media_image::toss(p); media_image::toss(c); if (e) sys::logf("media: the changed list does not play, %u\n", e); return e;
}
static void jump(int k)
{
    if (media_decoded::active()) { media_decoded::edit(media_decoded::JUMP, k); poll(); return; } if (k < 0 || k >= own.n) return; if (dirty || !list) { rebuild(k); return; }
    if (media_guide::held()) media_guide::release(false); media_guide::refused = false; const DWORD e = XMPPlayTitlePlaylist(list, own.h[k], NULL); if (e) sys::logf("media: song %d of the list refused, %u\n", k, e); meet = true; Sleep(50); poll();
}
static void move(int k, int by)
{
    const int to = k + by; if (media_decoded::active()) { media_decoded::edit(media_decoded::MOVE, k, to); poll(); return; } if (k < 0 || to < 0 || k >= own.n || to >= own.n) return;
    static Song s; s = own.at[k]; own.at[k] = own.at[to]; own.at[to] = s; const XMP_HANDLE h = own.h[k]; own.h[k] = own.h[to]; own.h[to] = h; if (ownAt == k) ownAt = to; else if (ownAt == to) ownAt = k; dirty = true; poll();
}
static void drop(int k)
{
    if (media_decoded::active()) { media_decoded::edit(media_decoded::DROP, k); poll(); return; } if (k < 0 || k >= own.n) return; if (own.n == 1) { stop(); return; }
    memmove(own.at + k, own.at + k + 1, (own.n - k - 1) * sizeof(Song)); memmove(own.h + k, own.h + k + 1, (own.n - k - 1) * sizeof(XMP_HANDLE)); own.n--; if (k == ownAt) { rebuild(k < own.n ? k : 0); return; } if (ownAt > k) ownAt--; dirty = true; poll();
}
enum Wish { JUMP, MOVE, DROP }; static struct { int what, k, by; } wish[16]; static volatile LONG wished, granted;   // from the drawing thread, carried out by the worker in their order
static void want(Wish w, int k, int by = 0) { if (wished - granted >= 16) return; wish[wished & 15].what = w; wish[wished & 15].k = k; wish[wished & 15].by = by; __lwsync(); InterlockedIncrement(&wished); SetEvent(shell::bell); }
static void grant() { while (granted != wished) { __lwsync(); const int w = wish[granted & 15].what, k = wish[granted & 15].k, by = wish[granted & 15].by; InterlockedIncrement(&granted); if (w == JUMP) jump(k); else if (w == MOVE) move(k, by); else drop(k); } }
static int copyList(const Song** to, int cap) { const bool d = media_decoded::active(); const int n = min(cap, d ? media_decoded::count : loaded ? own.n : 0); for (int i = 0; i < n; i++) to[i] = d ? &media_decoded::list[media_decoded::way[i]] : &own.at[i]; return n; }   // worker

// ---- the console's own library
static void findSources() { sources = 0; const DWORD e = XMPGetConnectedMediaSources(source, MAX_SOURCES, &sources); if (e) sources = 0; }
static const char* sourceKind(int t) { return t == XMP_MEDIASOURCETYPE_LOCAL ? "On this console" : t == XMP_MEDIASOURCETYPE_IPOD ? "iPod" : t == XMP_MEDIASOURCETYPE_USB ? "USB device" : t == XMP_MEDIASOURCETYPE_MTP ? "Portable player" : "Computer on the network"; }
template <class T> static int enumerate(HANDLE h, DWORD bytes, T* to, int cap, const char* doing)   // fills "to" with whole records, honours cancel
{
    int n = 0; BYTE* b = new BYTE[bytes]; const DWORD t = GetTickCount(); for (;;) { DWORD got = 0; const DWORD e = XEnumerate(h, b, bytes, &got, NULL); if (e || !got) break; for (DWORD i = 0; i < got && n < cap; i++) to[n++] = ((T*)b)[i]; if (n >= cap || (GetTickCount() - t > 700 && !shell::progress(doing, -1))) break; } shell::progressEnd(); delete[] b; CloseHandle(h); return n;
}
static int songs(int src, XMP_FOLDERINFO* in, XMP_SONGDETAILS* to, int cap, DWORD& error) { DWORD bytes = 0; HANDLE h = NULL; if ((error = XMPCreateUserSongEnumerator(&source[src].Id, in ? &in->Id : NULL, TRUE, 16, &bytes, &h)) != 0) return 0; return enumerate(h, bytes, to, cap, "Reading the music library"); }
static bool sameFile(const Song& s, const XMP_SONGDETAILS& d)                            // a library song that is a file carries its path from byte 44 of its id on: from the drive or from the Music folder
{
    char p[264]; letters::bytesOfWide(p, 264, (const WCHAR*)(d.Id + 44)); const int n = strlen(p), m = strlen(s.path); return n > 4 && n <= m && !_stricmp(s.path + m - n, p);
}
static DWORD playLibrary(const Song* const* s, int n, int first)
{
    findSources(); const char* path = s[first]->path; const int type = !_strnicmp(path, "jmhdd:", 6) ? XMP_MEDIASOURCETYPE_LOCAL : XMP_MEDIASOURCETYPE_USB; XMP_SONGDETAILS* d = (XMP_SONGDETAILS*)media_image::big(n * sizeof(XMP_SONGDETAILS)); BYTE* have = new BYTE[n]; ZeroMemory(have, n); if (!d) { delete[] have; return ERROR_OUTOFMEMORY; } int left = n; const DWORD t = GetTickCount();
    for (DWORD i = 0; i < sources && left; i++)
    {
        if (source[i].eType != type) continue; DWORD bytes = 0; HANDLE h = NULL; if (XMPCreateUserSongEnumerator(&source[i].Id, NULL, TRUE, 16, &bytes, &h)) continue; BYTE* b = new BYTE[bytes]; bool go = true;
        while (go && left) { DWORD got = 0; if (XEnumerate(h, b, bytes, &got, NULL) || !got) break; for (DWORD k = 0; k < got; k++) { const XMP_SONGDETAILS& x = ((XMP_SONGDETAILS*)b)[k]; for (int j = 0; j < n; j++) if (!have[j] && sameFile(*s[j], x)) { d[j] = x; have[j] = 1; left--; break; } } if (GetTickCount() - t > 700) go = shell::progress("Finding the songs in the music library", -1); } delete[] b; CloseHandle(h);
    }
    shell::progressEnd(); int k = 0, at = 0; const bool ok = have[first] != 0; const Song** ours = new const Song*[n]; for (int j = 0; j < n; j++) if (have[j]) { if (j == first) at = k; if (k != j) d[k] = d[j]; ours[k++] = s[j]; } sys::logf("media: %d of %d songs are in the console's library, %u ms\n", k, n, GetTickCount() - t); const DWORD e = ok ? playDetails(d, k, at, ours) : ERROR_FILE_NOT_FOUND; delete[] ours; media_image::toss(d); delete[] have; return e;
}
static int playlists(XMP_USERPLAYLISTINFO* to, int cap) { DWORD bytes = 0; HANDLE h = NULL; if (XMPCreateUserPlaylistEnumerator(XMP_CREATEENUMERATORFLAG_NONE, 16, &bytes, &h)) return 0; return enumerate(h, bytes, to, cap, "Reading the playlists"); }
}
