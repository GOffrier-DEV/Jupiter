// Decoded songs in the guide. The console's own player (XMP) knows nothing of the music media_decoded.h plays, so it gets a companion: a playlist with the same songs,
// names and order in which every entry is one silent MP3. The guide and everything else that asks the console then see the song, and pause, next and previous there reach us. Worker only.
#pragma once
#include <xmp.h>
namespace media_guide
{
enum { FRAME = 96, SECONDS = 1200, BYTES_ = FRAME * SECONDS * 125 / 3, WAIT = 4000, SETTLE = 700 };   // 32 kbit/s, 48 kHz, one channel: 24 ms are 96 bytes
static const char* const kFile = "game:\\silence.mp3";
static XMP_HANDLE list, old, *song; static int count, at; static LONG seen = -1;              // old: a list to delete later, for that stops whatever plays; at: the place both players agree on, in the order of play
static bool sure, given; static XMP_STATE agreed; static DWORD asked, ran, last;         // sure: it was seen playing "at"; given: no companion for this list; ran: ms the silence has played

#ifdef TEST_GUIDE                                                                         // game:\\guide.log: what is asked of the console's player and what it answers
static void note(const char* format, ...)
{
    char s[400]; va_list a; va_start(a, format); int n = sprintf_s(s, 20, "%u ", GetTickCount()); _vsnprintf_s(s + n, sizeof s - n, _TRUNCATE, format, a); va_end(a); static bool begun; HANDLE h = CreateFileA("game:\\guide.log", GENERIC_WRITE, FILE_SHARE_READ, NULL, begun ? OPEN_ALWAYS : CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return; begun = true; SetFilePointer(h, 0, NULL, FILE_END); DWORD w; WriteFile(h, s, strlen(s), &w, NULL); CloseHandle(h);
}
#else
static void note(const char* format, ...) { char s[400]; va_list a; va_start(a, format); _vsnprintf_s(s, sizeof s, _TRUNCATE, format, a); va_end(a); sys::logf("%s", s); }
#endif
// ---- who is in charge. The guide shows a song, and lets its buttons work, only while the user controls the music and not the running program. So Jupiter hands control over as soon as
// something plays, and from then on speaks for the user: the console takes no orders from a program in that time. When the music ends the console gives control back by itself, so a game keeps its own music.
enum { USER = 1, CONTROL = 0x70068, STATE = 0x7001B, GO_ON_ = 0x70003, PAUSE_ = 0x70005, NEXT_ = 0x70006, PREVIOUS_ = 0x70007, BEHAVE = 0x70008, BEHAVES = 0x70029, LOUD = 0x7000B, SET_LOUD = 0x7000C };
#define XMP_APP ((HXAMAPP)0xFA)
static bool mine, refused; static DWORD before[3]; static bool saved; static XMP_PLAYBACKMODE mode = XMP_PLAYBACKMODE_INORDER; static XMP_REPEATMODE again = XMP_REPEATMODE_PLAYLIST;   // mine: control was handed over here; before: the user's own shuffle and repeat
static HRESULT send(DWORD m, DWORD a, DWORD b, DWORD c, DWORD bytes) { DWORD x[4] = { USER, a, b, c }; HRESULT r = XMsgStartIORequest(XMP_APP, m, NULL, x, bytes); if (r >= 0) r = XGetOverlappedExtendedError(NULL); return r; }
static HRESULT order(DWORD m) { DWORD x = USER; return XMsgSystemProcessCall(XMP_APP, m, &x, sizeof x); }
static bool held() { DWORD who = 0, lock = 0; DWORD x[3] = { USER, (DWORD)&who, (DWORD)&lock }; return XMsgInProcessCall(XMP_APP, STATE, (UINT_PTR)x, 0) >= 0 && who == 1; }
static float loud() { return settings::now.loud / 20.0f; }
static bool volume(float& v) { if (!held()) return XMPGetVolume(&v) == ERROR_SUCCESS; DWORD x[2] = { USER, (DWORD)&v }; return XMsgInProcessCall(XMP_APP, LOUD, (UINT_PTR)x, 0) >= 0; }
static DWORD setVolume(float v) { return held() ? send(SET_LOUD, *(DWORD*)&v, 0, 0, 8) : XMPSetVolume(v, NULL); }
static void behaviour(XMP_PLAYBACKMODE m, XMP_REPEATMODE r) { mode = m; again = r; if (held()) send(BEHAVE, m, r, 0, 16); else XMPSetPlaybackBehavior(m, r, XMP_PLAYBACKFLAG_NONE, NULL); }
static void behave() { behaviour(media_files::shuffle ? XMP_PLAYBACKMODE_SHUFFLE : XMP_PLAYBACKMODE_INORDER, media_files::repeat ? XMP_REPEATMODE_PLAYLIST : XMP_REPEATMODE_NOREPEAT); }
static void take()                                                                       // something of ours plays: the guide may show it
{
    if (refused || held()) return; if (!saved) { DWORD x[4] = { USER, (DWORD)&before[0], (DWORD)&before[1], (DWORD)&before[2] }; saved = XMsgInProcessCall(XMP_APP, BEHAVES, (UINT_PTR)x, 0) >= 0; }
    const float v = loud(); const HRESULT a = send(BEHAVE, mode, again, 0, 16), b = send(SET_LOUD, *(DWORD*)&v, 0, 0, 8), c = send(CONTROL, 1, 8, 0, 12); mine = held(); refused = !mine; note("media: the guide %s, %x %x %x\n", mine ? "has the music" : "does not get the music", a, b, c);
}
static void forget() { mine = false; if (saved) { saved = false; send(BEHAVE, before[0], before[1], before[2], 16); } }   // the user's own ways again
static void release(bool stop) { if (held()) send(CONTROL, 0, stop ? 9 : 8, 0, 12); else if (stop) XMPStop(NULL); forget(); XMPSetVolume(loud(), NULL); XMPSetPlaybackBehavior(mode, again, XMP_PLAYBACKFLAG_NONE, NULL); }   // the program is in charge again
static void pause() { if (held()) order(PAUSE_); else XMPPause(NULL); }
static void resume() { if (held()) order(GO_ON_); else XMPContinue(NULL); }
static void skip(bool next) { if (held()) order(next ? NEXT_ : PREVIOUS_); else if (next) XMPNext(NULL); else XMPPrevious(NULL); }

// ---- the companion
static bool silent()                                                                     // the file, made once
{
    static bool there; if (there) return true; WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExA(kFile, GetFileExInfoStandard, &d) && d.nFileSizeLow == BYTES_) return there = true;
    enum { PIECE = FRAME * 2500 }; BYTE* b = (BYTE*)media_image::big(PIECE); if (!b) return false; ZeroMemory(b, PIECE); for (int i = 0; i < PIECE; i += FRAME) { b[i] = 0xFF; b[i + 1] = 0xFB; b[i + 2] = 0x14; b[i + 3] = 0xC4; }
    HANDLE h = CreateFileA(kFile, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); bool ok = h != INVALID_HANDLE_VALUE; for (int i = 0; i < BYTES_ && ok; i += PIECE) { DWORD w; ok = WriteFile(h, b, PIECE, &w, NULL) && w == PIECE; }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h); media_image::toss(b); if (!ok) { note("media: no silence for the guide, %u\n", GetLastError()); DeleteFileA(kFile); } return there = ok;
}
static void letGo()                                                                      // our music is over, or something else is about to play
{
    seen = -1; given = false; if (!list) return; release(true); XMPDeleteTitlePlaylist(list); list = NULL; delete[] song; song = NULL; count = 0; behave();
}
static void give(const char* why, DWORD e) { note("media: the guide does not show this list: %s, %u\n", why, e); const LONG s = seen; letGo(); seen = s; given = true; }
static bool point(int k)
{
    XMP_STATE s = XMP_STATE_IDLE; DWORD e = 0; if (held() && k == (at + 1) % count && XMPGetStatus(&s) == ERROR_SUCCESS && s == XMP_STATE_PLAYING) skip(true); else { if (held()) release(false); refused = false; e = XMPPlayTitlePlaylist(list, song[k], NULL); } if (e) { give("refused", e); return false; } at = k; agreed = XMP_STATE_PLAYING; sure = false; asked = last = GetTickCount(); ran = 0; return true;
}
static void make(int k)
{
    using namespace media_decoded; const LONG s = lists; letGo(); seen = s; const int n = media_decoded::count; if (!silent()) { give("no file", 0); return; }
    struct Text { WCHAR title[40], artist[40], album[40]; }; Text* t = (Text*)media_image::big(n * sizeof(Text)); XMP_SONGDESCRIPTOR* d = (XMP_SONGDESCRIPTOR*)media_image::big(n * sizeof(XMP_SONGDESCRIPTOR)); song = new XMP_HANDLE[n]; WCHAR path[64]; sys::widen(path, 64, kFile); DWORD e = ERROR_OUTOFMEMORY; const DWORD began_ = GetTickCount();
    if (t && d)
    {
        for (int i = 0; i < n; i++) { const Song& o = media_decoded::list[way[i]]; sys::widen(t[i].title, 40, o.title); sys::widen(t[i].artist, 40, o.artist); sys::widen(t[i].album, 40, o.album); XMP_SONGDESCRIPTOR& x = d[i]; x.pwszFilePath = path; x.pwszTitle = t[i].title; x.pwszArtist = x.pwszAlbumArtist = t[i].artist; x.pwszAlbum = t[i].album; x.pwszGenre = L""; x.dwTrackNumber = o.track; x.dwDuration = o.ms; x.eSongFormat = XMP_SONGFORMAT_MP3; }
        e = XMPCreateTitlePlaylist(d, n, XMP_CREATETITLEPLAYLISTFLAG_NONE, L"Jupiter", song, &list);
    }
    media_image::toss(t); media_image::toss(d); if (e) { list = NULL; delete[] song; song = NULL; give("no playlist", e); return; }
    count = n; if (held()) release(true); if (old) { XMPDeleteTitlePlaylist(old); old = NULL; } behaviour(XMP_PLAYBACKMODE_INORDER, XMP_REPEATMODE_PLAYLIST); if (point(k)) note("media: %d songs for the guide, %u ms\n", n, GetTickCount() - began_);
}
static void follow()                                                                     // while media_decoded has a song: what changed here goes there, and the other way round
{
    using namespace media_decoded; const int k = placeOf(media_decoded::heard); if (seen != lists) { if (seen < 0 || !list || GetTickCount() - edited > 1500) make(k); return; } if (given || !list || k >= count) return;
    const DWORD n = GetTickCount(); if (agreed == XMP_STATE_PLAYING) ran += n - last; last = n; XMP_STATE s = XMP_STATE_IDLE; if (XMPGetStatus(&s) != ERROR_SUCCESS) s = XMP_STATE_IDLE;
    static XMP_SONGINFO i; int j = -1; ZeroMemory(&i, sizeof i); if (s != XMP_STATE_IDLE && XMPGetCurrentSong(&i, NULL) == ERROR_SUCCESS) { if (i.hSong == song[at]) j = at; else for (int q = 0; q < count; q++) if (song[q] == i.hSong) { j = q; break; } }
#ifdef TEST_GUIDE
    { static int was[5]; const int now_[5] = { s, j, k, playing, agreed }; if (memcmp(was, now_, sizeof was)) { memcpy(was, now_, sizeof was); note("  XMP state %d song %d handle %p, ours %d playing %d, agreed %d, sure %d\n", s, j, i.hSong, k, playing, agreed, sure); } }
#endif
    if (k != at) { if (j == k && s == XMP_STATE_PLAYING) { at = k; ran = 0; asked = n; } else point(k); return; }                                    // another song here
    if (!sure) { if (s == XMP_STATE_PLAYING && j == at) { sure = true; asked = n; note("media: the guide shows song %d of %d\n", at + 1, count); take(); } else if (n - asked > WAIT) give("it does not start", s); return; }
    const XMP_STATE here = playing ? XMP_STATE_PLAYING : XMP_STATE_PAUSED; if (here != agreed) { if (here == XMP_STATE_PAUSED) pause(); else resume(); agreed = here; asked = n; return; }   // paused or going on here
    if (s != XMP_STATE_IDLE && j == at && s == agreed) { asked = n - SETTLE; return; } if (n - asked < SETTLE) return;   // both agree; or not yet
    { static int state, place; static DWORD since; if (state != s || place != j || n - since > 5000) { state = s; place = j; since = n; return; } if (n - since < (s == XMP_STATE_IDLE ? 800u : 300u)) return; since = n - 6000; }   // between two songs the console says all sorts of things for a moment
    if (s == XMP_STATE_IDLE) { note("media: stopped from the guide\n"); tell(STOP); return; }
    if (j < 0) { note("media: other music was chosen in the guide\n"); forget(); old = list; list = NULL; delete[] song; song = NULL; count = 0; seen = -1; tell(STOP); return; }
    if (j != at)
    {
        if (ran > (SECONDS - 5) * 1000) { point(at); return; } EnterCriticalSection(&door); const DWORD ms = now.ms, t = n - began; LeaveCriticalSection(&door); if (ms && t + 1500 > ms && t < ms + 1500) return;   // the silence ran out; or our song is about to end anyway
        const bool back = count > 2 && j == (at + count - 1) % count; note("media: %s song, from the guide\n", back ? "previous" : "next"); tell(back ? BEFORE : NEXT); at = j; agreed = XMP_STATE_PLAYING; ran = 0; asked = n; return;
    }
    note("media: %s from the guide\n", s == XMP_STATE_PAUSED ? "paused" : "goes on"); tell(s == XMP_STATE_PAUSED ? PAUSE : GO_ON); agreed = s; asked = n;
}
}
