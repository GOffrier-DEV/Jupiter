// The music player. Two things can play: media_decoded.h, for lists with songs only a plugin can decode, and otherwise the console's own player (XMP), so it goes on while the user looks around. Our own songs become a title playlist; what the
// console's library, players on USB and Windows Media Connect computers offer is listed and played by the system itself. Worker thread only, except "sounding" and "line".
#pragma once
#include <xmp.h>
namespace media_music
{
using media_files::Song;
enum { MAX_LIST = 500, MAX_SOURCES = 8 };
static volatile LONG sounding, change;                                                   // sounding: music is playing now, for sound.h. change goes up when the song or the state is another one
static char title[128], artist[128], album[128]; static DWORD length; static XMP_STATE state; static bool loaded;   // what plays, as the console reports it
static XMP_HANDLE list; static bool pausedByFilm; static XMP_MEDIASOURCEINFO source[MAX_SOURCES]; static DWORD sources;

static const char* reason(DWORD e) { return e == ERROR_ACCESS_DENIED ? "The guide is in charge of the music. Stop it there first." : e == ERROR_UNSUPPORTED_TYPE ? "This song cannot be played. Most formats need the FFmpeg plugin" : e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "The song is no longer there" : "The console's player refused this music"; }
static void poll()
{
    if (media_decoded::active())
    {
        EnterCriticalSection(&media_decoded::door); const Song n = media_decoded::now; LeaveCriticalSection(&media_decoded::door); const XMP_STATE s = media_decoded::playing ? XMP_STATE_PLAYING : XMP_STATE_PAUSED;
        if (s != state || strcmp(n.title, title) || strcmp(n.artist, artist) || strcmp(n.album, album) || n.ms != length) { state = s; strcpy_s(title, n.title); strcpy_s(artist, n.artist); strcpy_s(album, n.album); length = n.ms; loaded = true; InterlockedIncrement(&change); sys::logf("media: decoded music state %d, %s, %u ms\n", s, title, length); } sounding = s == XMP_STATE_PLAYING; return;
    }
    XMP_STATE s = XMP_STATE_IDLE; if (XMPGetStatus(&s) != ERROR_SUCCESS) s = XMP_STATE_IDLE; static XMP_SONGINFO i; char t[128] = "", a[128] = "", b[128] = ""; DWORD ms = 0;
    if (s != XMP_STATE_IDLE) { ZeroMemory(&i, sizeof i); const DWORD e = XMPGetCurrentSong(&i, NULL); if (e == ERROR_SUCCESS) { sys::narrow(t, sizeof t, i.wszTitle); sys::narrow(a, sizeof a, i.wszArtist); sys::narrow(b, sizeof b, i.wszAlbum); ms = i.dwDuration; } }
    if (s != state || strcmp(t, title) || strcmp(a, artist) || strcmp(b, album) || ms != length) { state = s; strcpy_s(title, t); strcpy_s(artist, a); strcpy_s(album, b); length = ms; loaded = s != XMP_STATE_IDLE; InterlockedIncrement(&change); sys::logf("media: music state %d, song of %u ms\n", s, ms); }
    sounding = s == XMP_STATE_PLAYING;
}
static DWORD start(XMP_HANDLE next, XMP_HANDLE first)
{
    media_decoded::tell(media_decoded::STOP);
    XMPSetPlaybackBehavior(media_files::shuffle ? XMP_PLAYBACKMODE_SHUFFLE : XMP_PLAYBACKMODE_INORDER, media_files::repeat ? XMP_REPEATMODE_PLAYLIST : XMP_REPEATMODE_NOREPEAT, XMP_PLAYBACKFLAG_NONE, NULL);
    if (list) { XMPStop(NULL); XMPDeleteTitlePlaylist(list); list = NULL; }              // the old list goes first: deleting it later stops the new one too
    const DWORD e = XMPPlayTitlePlaylist(next, first, NULL); if (e) { XMPDeleteTitlePlaylist(next); return e; } list = next; pausedByFilm = false; Sleep(50); poll(); return 0;
}
// Our own list of MP3 and WMA files
static DWORD playFiles(const Song* const* s, int n, int first)
{
    if (n < 1) return ERROR_FILE_NOT_FOUND; int from = 0; if (n > MAX_LIST) { from = max(0, min(n - MAX_LIST, first - 20)); n = MAX_LIST; } s += from; first -= from;
    struct Text { WCHAR path[260], title[40], artist[40], album[40]; }; Text* t = (Text*)media_image::big(n * sizeof(Text)); XMP_SONGDESCRIPTOR* d = (XMP_SONGDESCRIPTOR*)media_image::big(n * sizeof(XMP_SONGDESCRIPTOR)); XMP_HANDLE *h = (XMP_HANDLE*)media_image::big(n * sizeof(XMP_HANDLE)), pl = NULL; DWORD e = ERROR_OUTOFMEMORY;
    if (t && d && h)
    {
        for (int i = 0; i < n; i++) { letters::bytesToWide(t[i].path, 260, s[i]->path); sys::widen(t[i].title, 40, s[i]->title); sys::widen(t[i].artist, 40, s[i]->artist); sys::widen(t[i].album, 40, s[i]->album); XMP_SONGDESCRIPTOR& k = d[i]; k.pwszFilePath = t[i].path; k.pwszTitle = t[i].title; k.pwszArtist = t[i].artist; k.pwszAlbum = t[i].album; k.pwszAlbumArtist = t[i].artist; k.pwszGenre = L""; k.dwTrackNumber = s[i]->track; k.dwDuration = s[i]->ms; k.eSongFormat = !_stricmp(media_files::dot(s[i]->path), "wma") ? XMP_SONGFORMAT_WMA : XMP_SONGFORMAT_MP3; }
        e = XMPCreateTitlePlaylist(d, n, XMP_CREATETITLEPLAYLISTFLAG_NONE, L"Jupiter", h, &pl); sys::logf("media: playlist of %d songs, result %u\n", n, e); if (!e) e = start(pl, first >= 0 ? h[first] : NULL);
    }
    media_image::toss(t); media_image::toss(d); media_image::toss(h); return e;
}
static bool plain(const Song& s) { const char* e = media_files::dot(s.path); return !_stricmp(e, "mp3") || !_stricmp(e, "wma"); }
static DWORD playDetails(XMP_SONGDETAILS* s, int n, int first) { XMP_HANDLE pl = NULL, *h = new XMP_HANDLE[n]; DWORD e = XMPCreateSongPlaylist((LPCXMP_SONGDETAILS)s, n, h, &pl); if (!e) e = start(pl, first >= 0 ? h[first] : NULL); delete[] h; return e; }
static DWORD playLibrary(const Song* const* s, int n, int first);
// Plays n songs from "first" on; more than the player takes in one list: a window around the chosen song. The player opens WAV, FLAC and Opus only
// as songs of the console's own library, and only with the NXEfix plugin: a list with such songs is looked up there. any = the user asked for the
// list, not for this song: songs that cannot play are passed over.
static DWORD play(const Song* const* s, int n, int first, bool any = false)
{
    if (n < 1) return ERROR_FILE_NOT_FOUND; if (first < 0 || first >= n) first = 0; int from = 0; if (n > MAX_LIST) { from = max(0, min(n - MAX_LIST, first - 20)); n = MAX_LIST; } s += from; first -= from; bool all = true; for (int i = 0; i < n; i++) if (!plain(*s[i])) all = false; if (all) return playFiles(s, n, first);
    bool dec = true; for (int i = 0; i < n && dec; i++) dec = plugins::decodes(s[i]->path) || any && i != first; if (dec) { XMPStop(NULL); media_decoded::repeat = media_files::repeat; const DWORD e = media_decoded::play(s, n, first, media_files::shuffle); Sleep(30); poll(); if (!e || any && media_decoded::active()) return 0; media_decoded::tell(media_decoded::STOP); }   // the whole list, so that MP3s in between follow without a gap
    if (!playLibrary(s, n, first)) return 0; if (any) for (int i = 0; i < n && !plain(*s[first]); i++) first = (first + 1) % n; if (!plain(*s[first])) return ERROR_UNSUPPORTED_TYPE; const Song** t = new const Song*[n]; int k = 0, at = 0; for (int i = 0; i < n; i++) if (plain(*s[i])) { if (i == first) at = k; t[k++] = s[i]; } const DWORD e = playFiles(t, k, at); delete[] t; return e;
}
static void makeRoom() { if (state != XMP_STATE_PLAYING) return; if (media_decoded::active()) media_decoded::tell(media_decoded::PAUSE); else XMPPause(NULL); pausedByFilm = true; }   // for a film
static void goOn() { pausedByFilm = false; if (media_decoded::active()) media_decoded::tell(media_decoded::GO_ON); else XMPContinue(NULL); poll(); }
static void toggle() { if (media_decoded::active()) { media_decoded::tell(media_decoded::playing ? media_decoded::PAUSE : media_decoded::GO_ON); poll(); return; } if (state == XMP_STATE_PLAYING) XMPPause(NULL); else XMPContinue(NULL); Sleep(50); poll(); }
static void skip(bool next) { if (media_decoded::active()) { media_decoded::tell(next ? media_decoded::NEXT : media_decoded::BEFORE); poll(); return; } if (next) XMPNext(NULL); else XMPPrevious(NULL); Sleep(80); poll(); }
static void stop() { if (media_decoded::active()) { media_decoded::tell(media_decoded::STOP); poll(); return; } XMPStop(NULL); Sleep(50); poll(); }
static void behave() { media_decoded::repeat = media_files::repeat; if (media_decoded::active()) media_decoded::behave(media_files::shuffle); XMPSetPlaybackBehavior(media_files::shuffle ? XMP_PLAYBACKMODE_SHUFFLE : XMP_PLAYBACKMODE_INORDER, media_files::repeat ? XMP_REPEATMODE_PLAYLIST : XMP_REPEATMODE_NOREPEAT, XMP_PLAYBACKFLAG_NONE, NULL); media_files::save(); }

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
    shell::progressEnd(); int k = 0, at = 0; const bool ok = have[first] != 0; for (int j = 0; j < n; j++) if (have[j]) { if (j == first) at = k; if (k != j) d[k] = d[j]; k++; } sys::logf("media: %d of %d songs are in the console's library, %u ms\n", k, n, GetTickCount() - t); const DWORD e = ok ? playDetails(d, k, at) : ERROR_FILE_NOT_FOUND; media_image::toss(d); delete[] have; return e;
}
static int playlists(XMP_USERPLAYLISTINFO* to, int cap) { DWORD bytes = 0; HANDLE h = NULL; if (XMPCreateUserPlaylistEnumerator(XMP_CREATEENUMERATORFLAG_NONE, 16, &bytes, &h)) return 0; return enumerate(h, bytes, to, cap, "Reading the playlists"); }
}
