// The Media tab: films, music, pictures, USB drives and media servers on the network. The parts: media_files.h finds things, media_music.h plays
// songs through the console's player, media_view.h shows films and pictures full screen, media_net.h talks to servers.
#pragma once
#include "media_image.h"
#include "media_tags.h"
#include "media_tracks.h"
#include "media_files.h"
#include "media_supply.h"
#include "media_cover.h"
#include "media_decoded.h"
#include "media_music.h"
#include "media_player.h"
#include "media_view.h"
#include "media_net.h"
#ifdef TEST_MEDIA_NET
#include "media_test.h"
#endif
#include "media_lists.h"
namespace tab_media
{
using namespace media_files; using shell::Page; using shell::Row;
enum { ROOT, FILMS, MUSIC, PICTURES_, USB, NET, BROWSE, ARTISTS, ALBUMS, SONGS, LISTS, SOURCE, FOLDERS, DRIVE_LIST, SERVER, CHUNK = 500, PLAYING = shell::PLAYER };
enum { ID_SONG = 100, ID_SHUFFLE, ID_AGAIN, ID_FILE, ID_FOLDER, ID_PAUSE, ID_NEXT, ID_PREVIOUS, ID_MODE, ID_REPEAT, ID_STOP, ID_LIST, ID_DETAIL, ID_NET, ID_SAVED, ID_KEEP, ID_CLEAR, ID_DONE };
static volatile LONG bump;

// ---- little pictures. A thread makes the ones near the chosen row; stamp() hands them to the shell and has the page filled again.
struct Want { ULONGLONG key; char path[260]; int row; LONG state; };                      // state 0 wanted, 1 made or given up
struct Thumb { ULONGLONG key; BYTE* png; DWORD size; }; enum { THUMB = 96, READY = 8 };
static Want* wants; static int wantCount, wantPage; static Thumb thumb[READY]; static volatile LONG thumbs, noStop; static CRITICAL_SECTION desk;
static ULONGLONG keyOf(const char* path) { return 0x4d45000000000000ull | (ULONGLONG)hash(path) << 16 | (strlen(path) & 0xffff); }
static struct { ULONGLONG key; DWORD at; } failed[64]; static int failedAt; static ULONGLONG flying[4];   // under desk. failed: no picture, asked again after a while; flying: being made, by which thread
static bool small(const char* path, media_image::Picture& p)                              // of a picture file or of a song's cover
{
    if (kindOf(path) == PICTURE) return media_image::load(path, 192, 192, p, &noStop); char q[260]; media_cover::Blob b = media_cover::inside(path); if (!b.p) return media_cover::beside(path, q) && media_image::load(q, 192, 192, p, &noStop);
    Input in; in.file = INVALID_HANDLE_VALUE; in.buf = b.p; in.at = 0; in.have = b.n; in.end = false; in.whole = true; in.base = 0; const bool ok = media_image::loadFrom(in, 192, 192, p, &noStop); media_image::toss(b.p); return ok;
}
static bool nextWant(Want& w, int who, bool far_)                                         // the nearest one to the chosen row
{
    int best = -1, d = 15; EnterCriticalSection(&desk); const int at = shell::depth[2] == wantPage ? shell::chosen[2][wantPage] : 0; const DWORD t = GetTickCount();
    for (int i = 0; i < wantCount && thumbs < READY; i++)
    {
        const int k = abs(wants[i].row - at); if (wants[i].state || k >= d || plugins::remote(wants[i].path) != far_) continue; bool no = false; for (int j = 0; j < 4; j++) no |= flying[j] == wants[i].key; for (int j = 0; j < thumbs; j++) no |= thumb[j].key == wants[i].key; for (int j = 0; j < 64; j++) no |= failed[j].key == wants[i].key && t - failed[j].at < 30000; if (!no) { d = k; best = i; }
    }
    if (best >= 0) { wants[best].state = 1; w = wants[best]; flying[who] = w.key; } LeaveCriticalSection(&desk); return best >= 0;
}
static void made(const Want& w, int who, BYTE* b, DWORD size)                             // b from new, NULL = there is none
{
    for (;; Sleep(10)) { EnterCriticalSection(&desk); if (!b || thumbs < READY) break; LeaveCriticalSection(&desk); }
    if (b) { thumb[thumbs].key = w.key; thumb[thumbs].png = b; thumb[thumbs].size = size; InterlockedIncrement(&thumbs); } else { failed[failedAt].key = w.key; failed[failedAt].at = GetTickCount(); failedAt = (failedAt + 1) & 63; } flying[who] = 0; LeaveCriticalSection(&desk); if (b) shell::ring();
}
static DWORD WINAPI thumbMaker(void*)
{
    for (;;)
    {
        Sleep(media_view::fullscreen() ? 250 : 30); if (media_view::fullscreen()) continue; media_cover::work(&noStop); Want w; if (!nextWant(w, 0, false)) continue;
        media_image::Picture p; const DWORD t = GetTickCount(); if (!small(w.path, p)) { made(w, 0, NULL, 0); continue; } const int n = min(min(p.w, p.h), 128), x0 = (p.w - n) / 2, y0 = (p.h - n) / 2; for (int y = 0; y < n; y++) memmove(p.px + y * n, p.px + (y + y0) * p.w + x0, n * 4); p.w = p.h = n;
        BYTE* b = new BYTE[n * n * 3 + n + 128]; const DWORD size = media_image::toPng(p, b); media_image::release(p); made(w, 0, b, size); sys::logf("media: little picture %u bytes in %u ms\n", size, GetTickCount() - t);
    }
}
static DWORD WINAPI thumbFetcher(void* who)                                               // three of them: a server answers several at once, and makes them as small as they are shown
{
    for (;;) { Sleep(media_view::fullscreen() ? 250 : 15); Want w; if (media_view::fullscreen() || !nextWant(w, (int)who, true)) continue; DWORD n = 0; void* p = plugins::remoteCover(w.path, shell::PIC, n); BYTE* b = NULL; if (p) { b = new BYTE[n]; memcpy(b, p, n); media_image::toss(p); } made(w, (int)who, b, n); }
}
static void wantClear(int depth) { EnterCriticalSection(&desk); wantCount = 0; wantPage = depth; LeaveCriticalSection(&desk); }
static void picture(Page& p, Row* r, const char* path)
{
    const int row = p.count - 1; const ULONGLONG k = keyOf(path); if (abs(row - shell::chosen[2][p.depth]) > 14) return; r->image = shell::findImage(k); if (r->image >= 0) return;
    EnterCriticalSection(&desk); if (wantCount < 64) { Want& w = wants[wantCount++]; w.key = k; strcpy_s(w.path, path); w.row = row; w.state = 0; } LeaveCriticalSection(&desk);
}
static bool takeThumbs() { if (!thumbs) return false; EnterCriticalSection(&desk); for (int i = 0; i < thumbs; i++) { shell::image(thumb[i].key, thumb[i].png, thumb[i].size); delete[] thumb[i].png; } thumbs = 0; LeaveCriticalSection(&desk); return true; }

// ---- folders
struct Entry { char name[256]; ULONGLONG size; int kind; }; struct Listing { char path[260]; List<Entry> e; bool ok; }; static Listing listing[shell::MAX_DEPTH];   // kind 0 = folder
static int __cdecl byEntry(const void* a, const void* b) { const Entry *x = (Entry*)a, *y = (Entry*)b; return !x->kind != !y->kind ? (x->kind ? 1 : -1) : _stricmp(x->name, y->name); }
static Listing& list(int depth, const char* path)
{
    Listing& l = listing[depth]; l.e.clear(); strcpy_s(l.path, path); char p[260]; WIN32_FIND_DATAA d; HANDLE h = join(p, path, "*") ? FindFirstFileA(p, &d) : INVALID_HANDLE_VALUE; l.ok = h != INVALID_HANDLE_VALUE || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_NO_MORE_FILES;
    if (h != INVALID_HANDLE_VALUE) { do { if (d.cFileName[0] == '.' || d.cFileName[0] == '$') continue; const bool dir = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0; const int k = dir ? 0 : kindOf(d.cFileName); if (!dir && !k) continue; if (dir && !_stricmp(d.cFileName, "System Volume Information")) continue; Entry* e = l.e.add(); if (!e) break; strncpy_s(e->name, d.cFileName, _TRUNCATE); e->size = (ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow; e->kind = k; } while (FindNextFileA(h, &d)); FindClose(h); }
    if (l.e.n) qsort(l.e.at, l.e.n, sizeof(Entry), byEntry); return l;
}
static void folderRow(const char* path, char* t, int cap, const Drive*& d) { d = NULL; for (int i = 0; i < DRIVES; i++) if (!_strnicmp(path, drive[i].link, strlen(drive[i].link))) d = &drive[i]; shown(t, cap, path); }
static void more(Page& p, int from, int n) { if (n - from > CHUNK) { Row* r = p.add("More", "%d to %d of %d", from + CHUNK + 1, min(n, from + 2 * CHUNK), n); r->flags = shell::PAGE; r->id = p.kind; r->data = from + CHUNK; } }
static void browse(Page& p, const char* path)
{
    const Listing& l = list(p.depth, path); if (!l.ok) { p.state = shell::FAILED; strcpy_s(p.note, "This folder cannot be read. Was the drive removed?"); return; }
    const int from = p.kind == BROWSE ? (int)p.data : 0; int files = 0; for (int i = 0; i < l.e.n; i++) files += l.e.at[i].kind != 0;
    for (int i = from; i < min(l.e.n, from + CHUNK); i++)
    {
        const Entry& e = l.e.at[i]; char s[24], q[260]; sizeText(s, sizeof s, e.size); Row* r; if (!e.kind) { r = p.add(e.name, "Folder"); r->flags = shell::PAGE; r->id = BROWSE; r->data = 0; continue; }
        join(q, path, e.name); r = p.add(e.name, "%s, %s", e.kind == FILM ? "Film" : e.kind == SONG ? "Music" : "Picture", s); r->id = ID_FILE; r->data = i; if (e.kind == PICTURE) picture(p, r, q);
    }
    more(p, from, l.e.n); if (!l.e.n) strcpy_s(p.note, "No films, music or pictures in this folder"); strcpy_s(p.a, "Open"); if (files) strcpy_s(p.x, "Play all"); strcpy_s(p.y, "Remember folder");
}

// ---- pages
static const char* musicLine(char* s, int cap) { using namespace media_music; if (!loaded) return ""; if (artist[0]) _snprintf_s(s, cap, _TRUNCATE, "%s, %s", title, artist); else strncpy_s(s, cap, title, _TRUNCATE); return s; }
static bool searching() { return looking || wanted || !now->done; }
static bool scanNote(Page& p, const char* none) { if (searching()) p.add("Looking for media", "")->flags = shell::HEADER; if (p.count) return false; strcpy_s(p.note, none); return true; }
static bool match(const Song& s, const char* arg, bool album) { const char* sep = strchr(arg, '\n'); const int n = sep ? (int)(sep - arg) : (int)strlen(arg); const char* w = by(s); if (n && (_strnicmp(w, arg, n) || strlen(w) != (size_t)n)) return arg[0] == 1 && !w[0] && (!sep || !_stricmp(s.album, sep + 1)); if (!album || !sep) return true; return !_stricmp(s.album, sep + 1); }   // arg = artist, or artist \n album; "\1" stands for no artist
static int pick(const char* arg, const Song** to, int cap) { int n = 0; for (int i = 0; i < now->songs.n && n < cap; i++) if (match(now->songs.at[i], arg, true)) to[n++] = &now->songs.at[i]; return n; }
static const Song* picked[MOST_SONGS]; static XMP_SONGDETAILS* sys_; static int sysCount; static XMP_USERPLAYLISTINFO* lists_; static int listCount;

static void fill(Page& p)
{
    char s[132], t[256]; wantClear(p.depth); strcpy_s(p.a, "Open");
    switch (p.kind)
    {
    case ROOT:
    {
        strcpy_s(p.title, "Media"); Row* r; const bool known = now->done || now->films.n + now->songs.n + now->albums.n; if (searching()) strcpy_s(p.note, "Looking for media"); r = p.add("Films", known ? now->films.n == 1 ? "1 film" : "%d films" : "", now->films.n); r->flags = shell::PAGE; r->id = FILMS;
        r = p.add("Music", "%s", musicLine(s, sizeof s)); if (!media_music::loaded && known) _snprintf_s(r->detail, sizeof r->detail, _TRUNCATE, now->songs.n == 1 ? "1 song" : "%d songs", now->songs.n); r->flags = shell::PAGE; r->id = MUSIC;
        int k = 0; for (int i = 0; i < now->albums.n; i++) k += now->albums.at[i].count; r = p.add("Pictures", known ? k == 1 ? "1 picture" : "%d pictures" : "", k); r->flags = shell::PAGE; r->id = PICTURES_;
        const Drive* d = NULL; int n = 0; for (int i = 1; i < DRIVES; i++) if (drive[i].here) { if (!d) d = &drive[i]; n++; } if (d) sizeText(t, sizeof t, d->free); r = p.add("USB drive", n > 1 ? "%d drives" : "", n); if (!n) strcpy_s(r->detail, "Not plugged in"); else if (n == 1) _snprintf_s(r->detail, sizeof r->detail, _TRUNCATE, "%s free", t); r->flags = shell::PAGE; r->id = USB;
        r = p.add("Network share", "%s", media_net::summary()); r->flags = shell::PAGE; r->id = NET; break;
    }
    case FILMS:
        for (int i = (int)p.data; i < min(now->films.n, (int)p.data + CHUNK); i++)
        {
            const Film& f = now->films.at[i]; stem(t, sizeof t, f.path); sizeText(s, 24, f.size); const DWORD at = leftAt(f.path); char u[24], e[8]; strncpy_s(e, dot(f.path), _TRUNCATE); _strupr_s(e); Row* r = p.add(t, "%s, %s", e, s); if (at) { timeText(u, sizeof u, at); _snprintf_s(r->detail, sizeof r->detail, _TRUNCATE, "Resume at %s", u); } r->id = ID_FILE; r->data = i;
        }
        strcpy_s(p.a, "Play"); strcpy_s(p.x, "From the start"); strcpy_s(p.y, "Look again"); more(p, (int)p.data, now->films.n); scanNote(p, ""); if (!now->films.n && !searching()) p.add("No films found", "Use a folder named Films, or remember one")->flags = shell::DIM;
        if (!p.data) { Row* r = p.add("Folders", "Where to look"); r->flags = shell::PAGE; r->id = FOLDERS; } break;
    case MUSIC:
    {
        media_music::poll(); Row* r; if (media_music::loaded) { r = p.add("Now playing", "%s", musicLine(s, sizeof s)); r->flags = shell::PAGE; r->id = PLAYING; strcpy_s(p.x, media_music::state == XMP_STATE_PLAYING ? "Pause" : "Play"); strcpy_s(p.y, "Next song"); p.add("Stop the music")->id = ID_STOP; strcpy_s(p.a, "Choose"); }
        const int n = now->songs.n; if (n) { r = p.add("Shuffle all", "%d songs", n); r->id = ID_SHUFFLE; int artists = 0, albums = 0; for (int i = 0; i < n; i++) { const Song &a = now->songs.at[i], &b = now->songs.at[i ? i - 1 : 0]; const bool na = !i || _stricmp(by(a), by(b)); artists += na; albums += na || _stricmp(a.album, b.album); } r = p.add("Artists", "%d", artists); r->flags = shell::PAGE; r->id = ARTISTS; r = p.add("Albums", "%d", albums); r->flags = shell::PAGE; r->id = ALBUMS; r = p.add("Songs", "%d", n); r->flags = shell::PAGE; r->id = SONGS; }
        else if (!searching()) p.add("No songs found", "Use a folder named Music, or remember one")->flags = shell::DIM; if (searching()) p.add("Looking for media", "")->flags = shell::HEADER;
        r = p.add("Playlists", "Made on this console"); r->flags = shell::PAGE; r->id = LISTS; media_music::findSources(); for (DWORD i = 0; i < media_music::sources; i++) { sys::narrow(t, sizeof t, media_music::source[i].wszTitle); const char* k = media_music::sourceKind(media_music::source[i].eType); const bool own = media_music::source[i].eType == XMP_MEDIASOURCETYPE_LOCAL; r = p.add(own || !t[0] ? own ? "Music library" : k : t, "%s", k); r->flags = shell::PAGE; r->id = SOURCE; r->data = i; }
        r = p.add("Folders", "Where to look"); r->flags = shell::PAGE; r->id = FOLDERS; break;
    }
    case ARTISTS: case ALBUMS:
    {
        int n = 0, from = (int)p.data, first = 0; const Song* last = NULL; const bool albums = p.kind == ALBUMS;
        for (int i = 0; i <= now->songs.n; i++)
        {
            const Song* a = i < now->songs.n ? &now->songs.at[i] : NULL; if (a && albums && !match(*a, p.arg, false)) continue; const bool cut = last && (!a || _stricmp(by(*a), by(*last)) || (albums && _stricmp(a->album, last->album)));
            if (cut) { if (n >= from && n < from + CHUNK) { int c = 0; for (int k = first; k < i; k++) c++; Row* r = albums ? p.add(last->album[0] ? last->album : "No album", "%s, %d song%s", by(*last)[0] ? by(*last) : "Unknown artist", c, c == 1 ? "" : "s") : p.add(by(*last)[0] ? by(*last) : "Unknown artist", "%d song%s", c, c == 1 ? "" : "s"); r->flags = shell::PAGE; r->id = albums ? SONGS : ALBUMS; r->data = 0; if (albums) picture(p, r, now->songs.at[first].path); } n++; first = i; }
            if (!last) first = i; last = a;
        }
        more(p, from, n); strcpy_s(p.x, "Play"); scanNote(p, "No songs found"); break;
    }
    case SONGS:
    {
        const int n = pick(p.arg, picked, MOST_SONGS), from = (int)p.data; for (int i = from; i < min(n, from + CHUNK); i++) { const Song& g = *picked[i]; timeText(s, 24, g.ms / 1000); Row* r = p.add(g.title, g.ms ? "%s, %s" : "%s", g.artist[0] ? g.artist : "Unknown artist", s); r->id = ID_SONG; r->data = i; }
        more(p, from, n); strcpy_s(p.a, "Play"); strcpy_s(p.x, "Shuffle"); scanNote(p, "No songs found"); break;
    }
    case PLAYING:
    {
        media_music::poll(); if (!media_music::loaded) { strcpy_s(p.note, "No music is playing"); p.a[0] = 0; break; } p.add(media_music::title)->id = ID_PAUSE; strcpy_s(p.a, "Pause"); strcpy_s(p.x, "Shuffle"); strcpy_s(p.y, "Repeat"); break;   // hud.h draws it by itself, from media_music::face
    }
    case shell::QUEUE: p.add("Save Playlist")->id = ID_KEEP; p.add("Clear All")->id = ID_CLEAR; p.add("Done")->id = ID_DONE; strcpy_s(p.a, "Select"); break;   // blades.h draws it, with the songs beside these
    case LISTS:
        media_lists::look(); for (int i = 0; i < media_lists::n; i++) { Row* r = p.add(media_lists::name[i], "Saved in Jupiter"); r->id = ID_SAVED; r->data = i; } if (media_lists::n) strcpy_s(p.x, "Delete");
        if (!lists_) lists_ = (XMP_USERPLAYLISTINFO*)media_image::big(200 * sizeof(XMP_USERPLAYLISTINFO)); listCount = lists_ ? media_music::playlists(lists_, 200) : 0; for (int i = 0; i < listCount; i++) { sys::narrow(t, sizeof t, lists_[i].wszTitle); Row* r = p.add(t[0] ? t : "Playlist"); r->id = ID_LIST; r->data = i; } strcpy_s(p.a, "Play"); if (!listCount && !media_lists::n) { p.a[0] = 0; strcpy_s(p.note, "No playlists have been made on this console"); } break;
    case SOURCE:
    {
        if (!sys_) sys_ = (XMP_SONGDETAILS*)media_image::big(1000 * sizeof(XMP_SONGDETAILS)); DWORD e = 0; sysCount = sys_ && p.data < media_music::sources ? media_music::songs((int)p.data, NULL, sys_, 1000, e) : 0; for (int i = 0; i < min(sysCount, (int)CHUNK); i++) { sys::narrow(t, sizeof t, sys_[i].wszTitle); sys::narrow(s, sizeof s, sys_[i].wszArtist); char u[24]; timeText(u, sizeof u, sys_[i].dwDuration / 1000); Row* r = p.add(t, "%s%s%s", s, s[0] ? ", " : "", u); r->id = ID_DETAIL; r->data = i; }
        strcpy_s(p.a, "Play"); if (!sysCount) { p.a[0] = 0; if (e && e != ERROR_NO_MORE_FILES) { p.state = shell::FAILED; sprintf_s(p.note, "The music library did not answer (%u)", e); } else strcpy_s(p.note, "No music here"); } break;
    }
    case PICTURES_:
        for (int i = (int)p.data; i < min(now->albums.n, (int)p.data + CHUNK); i++) { const Album& a = now->albums.at[i]; char q[260]; const char* l = leaf(a.path); Row* r = p.add(strchr(l, ':') ? driveName(a.path) : l, "%d picture%s, %s", a.count, a.count == 1 ? "" : "s", driveName(a.path)[0] ? driveName(a.path) : "Hard drive"); r->flags = shell::PAGE; r->id = BROWSE; r->data = 0; join(q, a.path, a.first); picture(p, r, q); }
        strcpy_s(p.x, "Slideshow"); strcpy_s(p.y, "Look again"); more(p, (int)p.data, now->albums.n); scanNote(p, ""); if (!now->albums.n && !searching()) p.add("No pictures found", "Use a folder named Pictures, or remember one")->flags = shell::DIM; if (!p.data) { Row* r = p.add("Folders", "Where to look"); r->flags = shell::PAGE; r->id = FOLDERS; } break;
    case USB:
    {
        int n = 0, one = 0; for (int i = 1; i < DRIVES; i++) if (drive[i].here) { n++; one = i; } if (!n) { p.a[0] = 0; strcpy_s(p.note, "No USB drive is plugged in. A stick or disk formatted as FAT32 shows up here by itself."); break; }
        char a[24], b[24]; if (n == 1) { sizeText(a, sizeof a, drive[one].free); sizeText(b, sizeof b, drive[one].total); p.add("USB drive", "%s free of %s", a, b)->flags = shell::HEADER; browse(p, drive[one].link); break; }
        for (int i = 1; i < DRIVES; i++) if (drive[i].here) { sizeText(a, sizeof a, drive[i].free); sizeText(b, sizeof b, drive[i].total); Row* r = p.add(drive[i].name, "%s free of %s", a, b); r->flags = shell::PAGE; r->id = BROWSE; } break;
    }
    case BROWSE: browse(p, p.arg); break;
    case FOLDERS:
        p.add("Always looked at")->flags = shell::HEADER; if (drive[0].here) for (int i = 0; i < sizeof kUsual / sizeof *kUsual; i++) { join(s, drive[0].link, kUsual[i].name); char q[132]; strcpy_s(q, s); if (GetFileAttributesA(q) == 0xffffffff) continue; Row* r = p.add(kUsual[i].name, "Hard drive"); r->flags = shell::PAGE; r->id = BROWSE; } p.add("USB drives", "Everything on them")->flags = shell::DIM;
        p.add("Added by you")->flags = shell::HEADER; for (int i = 0; i < folders; i++) { const Drive* d; folderRow(folder[i].path, s, sizeof s, d); Row* r = p.add(leaf(folder[i].path), "%s", s); r->id = ID_FOLDER; r->data = i; } { Row* r = p.add("Add a folder", "Choose Remember folder there"); r->flags = shell::PAGE; r->id = DRIVE_LIST; } strcpy_s(p.y, "Look again"); if (folders) strcpy_s(p.x, "Remove"); break;
    case DRIVE_LIST: for (int i = 0; i < DRIVES; i++) if (drive[i].here) { sizeText(s, 24, drive[i].free); Row* r = p.add(drive[i].name, "%s free", s); r->flags = shell::PAGE; r->id = BROWSE; } if (!p.count) strcpy_s(p.note, "No drive can be read"); break;
    case NET:
#ifdef TEST_MEDIA_NET
        media_test::start(); if (!media_net::searched) { media_net::find(); media_net::serverCount = 0; media_test::add(); }   // the real search runs, its count is logged, only ours is shown
#endif
        media_net::servers(p, SERVER); break;
    case SERVER: media_net::browse(p, SERVER, ID_NET); strcpy_s(p.x, "Slideshow"); break;
    }
}

static bool named(const Entry& e, const char* row) { const size_t n = strlen(row); return !strncmp(e.name, row, n) && (!e.name[n] || n + 4 >= sizeof((Row*)0)->name); }   // a row holds the first 127 bytes of a long name
static const char* entryOf(const Page& p, int row)                                       // the whole name of the file or folder of a row
{
    const Listing& l = listing[p.depth]; const char* name = p.rows[row].name; for (int i = 0; i < l.e.n; i++) if (named(l.e.at[i], name)) return l.e.at[i].name; return name;
}
static void open(const Page& p, int row, char* arg)
{
    const Row& r = p.rows[row]; const bool again = !strcmp(r.name, "More"); if (again) { strcpy_s(arg, 260, p.arg); return; }
    switch (p.kind)
    {
    case PICTURES_: if (r.id == BROWSE) { const int i = row + (int)p.data; if (i < now->albums.n) strcpy_s(arg, 260, now->albums.at[i].path); } break;
    case USB: if (p.count && p.rows[0].flags & shell::HEADER) join(arg, listing[p.depth].path, entryOf(p, row)); else for (int i = 1; i < DRIVES; i++) if (!strcmp(drive[i].name, r.name)) strcpy_s(arg, 260, drive[i].link); break;
    case DRIVE_LIST: for (int i = 0; i < DRIVES; i++) if (!strcmp(drive[i].name, r.name)) strcpy_s(arg, 260, drive[i].link); break;
    case BROWSE: join(arg, p.arg, entryOf(p, row)); break;
    case FOLDERS: if (r.id == BROWSE) join(arg, drive[0].link, r.name); break;
    case ARTISTS: strcpy_s(arg, 260, !strcmp(r.name, "Unknown artist") ? "\1" : r.name); break;
    case ALBUMS: { int n = -1; const Song* last = NULL; const int want = row + (int)p.data; for (int i = 0; i < now->songs.n; i++) { const Song& a = now->songs.at[i]; if (!match(a, p.arg, false)) continue; if (!last || _stricmp(by(a), by(*last)) || _stricmp(a.album, last->album)) n++; last = &a; if (n == want) { _snprintf_s(arg, 260, _TRUNCATE, "%s\n%s", by(a)[0] ? by(a) : "\1", a.album); break; } } } break;
    case NET: case SERVER: media_net::open(p, row, arg); break;
    }
}

static shell::Result played(DWORD e) { if (e) shell::toast("%s", media_music::reason(e)); return shell::REFRESH; }
static shell::Result showFilm(const char* path, bool begin) { char t[256]; stem(t, sizeof t, path); media_music::makeRoom(); media_view::openFilm(path, t, begin ? 0 : leftAt(path)); return shell::STAY; }
static shell::Result showFolder(const Listing& l, int entry, bool slides)                // pictures of one folder, starting with this entry
{
    int n = 0, first = 0; for (int i = 0; i < l.e.n; i++) if (l.e.at[i].kind == PICTURE) { if (i == entry) first = n; n++; } if (!n) return shell::STAY; char (*to)[260] = (char (*)[260])media_image::big(n * 260); if (!to) return shell::STAY; n = 0; for (int i = 0; i < l.e.n; i++) if (l.e.at[i].kind == PICTURE && join(to[n], l.path, l.e.at[i].name)) n++;
    if (!media_view::openPictures(to, n, first, slides)) shell::toast("Not enough memory to show pictures"); return shell::STAY;
}
static shell::Result playFolder(const Listing& l, int entry)
{
    List<Song> s; memset(&s, 0, sizeof s); int first = 0; for (int i = 0; i < l.e.n; i++) if (l.e.at[i].kind == SONG) { char q[260]; if (!join(q, l.path, l.e.at[i].name)) continue; if (i == entry) first = s.n; Song* g = s.add(); if (!g) break; strcpy_s(g->path, q); g->size = (DWORD)l.e.at[i].size; if (s.n < 100) readTags(*g); else stem(g->title, sizeof g->title, q); }
    for (int i = 0; i < s.n; i++) picked[i] = &s.at[i]; const shell::Result r = played(media_music::play(picked, min(s.n, (int)MOST_SONGS), first)); s.clear(); return r;
}
static shell::Result act(const Page& p, int row, WORD button)
{
    const bool a = button == XINPUT_GAMEPAD_A, x = button == XINPUT_GAMEPAD_X, y = button == XINPUT_GAMEPAD_Y; const Row none = { "", "" }; const Row& r = row >= 0 ? p.rows[row] : none; const int i = (int)r.data;
#ifdef TEST_MEDIA
    sys::logf("ACT page %d row %d button %x\n", p.kind, row, button);
#endif
    switch (p.kind)
    {
    case FILMS: if (y) { look(); InterlockedIncrement(&bump); return shell::REFRESH; } if (r.id != ID_FILE || i >= now->films.n) return shell::REFRESH; return showFilm(now->films.at[i].path, x);
    case MUSIC: if (x && media_music::loaded) { media_music::toggle(); return shell::REFRESH; } if (y && media_music::loaded) { media_music::skip(true); return shell::REFRESH; } if (a && r.id == ID_SHUFFLE) { const int n = pick("", picked, MOST_SONGS); if (!n) return shell::REFRESH; shuffle = true; save(); return played(media_music::play(picked, n, GetTickCount() % n, true)); } if (a && r.id == ID_STOP) { media_music::stop(); return shell::REFRESH; } return shell::STAY;
    case ARTISTS: case ALBUMS: if (x && row >= 0 && r.flags & shell::PAGE) { char g[260] = ""; open(p, row, g); const int n = pick(g, picked, MOST_SONGS); return played(media_music::play(picked, n, 0, true)); } return shell::STAY;
    case SONGS: { if (r.id != ID_SONG) return shell::STAY; const int n = pick(p.arg, picked, MOST_SONGS); if (i >= n) return shell::REFRESH; if (x) { shuffle = true; save(); } else if (!a) return shell::STAY; return played(media_music::play(picked, n, i)); }
    case PLAYING: if (button == XINPUT_GAMEPAD_BACK) { media_music::stop(); return shell::BACK; } if (a) media_music::toggle(); else if (button == XINPUT_GAMEPAD_DPAD_LEFT || button == XINPUT_GAMEPAD_DPAD_RIGHT) media_music::skip(button == XINPUT_GAMEPAD_DPAD_RIGHT); else { if (x) shuffle = !shuffle; else repeat = !repeat; media_music::behave(); } return shell::REFRESH;
    case shell::QUEUE: if (!a) return shell::STAY; if (r.id == ID_KEEP) return media_lists::keep() ? shell::BACK : shell::STAY; if (r.id == ID_CLEAR) media_music::stop(); return shell::BACK;
    case LISTS:
        if (r.id == ID_SAVED && x) { char q[200]; sprintf_s(q, "Delete the playlist \"%s\"? The songs stay where they are.", r.name); if (!shell::ask(q, "Delete")) return shell::STAY; if (!media_lists::remove(r.name)) shell::toast("The playlist could not be deleted"); return shell::REFRESH; }
        if (r.id == ID_SAVED && a) { DWORD e = 0; const int n = media_lists::open(r.name); if (!n) { shell::toast("None of its songs can be found"); return shell::STAY; } for (int k = 0; k < n; k++) picked[k] = &media_lists::song[k]; e = media_music::play(picked, n, 0); media_lists::shut(); return played(e); }
        if (a && r.id == ID_LIST && i < listCount) { media_decoded::tell(media_decoded::STOP); media_guide::letGo(); if (media_guide::held()) media_guide::release(true); media_guide::refused = false; const DWORD e = XMPPlayUserPlaylist(&lists_[i], NULL); Sleep(50); media_music::poll(); return played(e); } return shell::STAY;
    case SOURCE: if (a && r.id == ID_DETAIL && i < sysCount) return played(media_music::playDetails(sys_, sysCount, i)); return shell::STAY;
    case PICTURES_: if (y) { look(); InterlockedIncrement(&bump); return shell::REFRESH; } if (x && r.id == BROWSE && row + (int)p.data < now->albums.n) return showFolder(list(shell::MAX_DEPTH - 1, now->albums.at[row + (int)p.data].path), 0, true); return shell::STAY;
    case USB: case BROWSE:
    {
        const Listing& l = listing[p.depth];
        if (y) { if (row < 0 && !l.path[0]) return shell::STAY; if (!l.path[0] || !l.path[strlen(l.path) - 1]) return shell::STAY; for (int k = 0; k < folders; k++) if (!_stricmp(folder[k].path, l.path)) { shell::toast("This folder is already remembered"); return shell::STAY; } if (folders == MAX_FOLDERS) { shell::toast("No room for more folders"); return shell::STAY; } EnterCriticalSection(&lock); strcpy_s(folder[folders].path, l.path); folder[folders].kinds = ALL; folders++; LeaveCriticalSection(&lock); save(); look(); shell::toast("Folder remembered"); return shell::STAY; }
        if (x) { int e = r.id == ID_FILE ? i : -1; int kind = e >= 0 && e < l.e.n ? l.e.at[e].kind : 0; if (!kind) for (int k = 0; k < l.e.n && !kind; k++) if (l.e.at[k].kind) { kind = l.e.at[k].kind; e = k; } if (kind == SONG) return playFolder(l, e); if (kind == PICTURE) return showFolder(l, e, true); if (kind == FILM) { char q[260]; join(q, l.path, l.e.at[e].name); return showFilm(q, false); } return shell::STAY; }
        if (r.id != ID_FILE || i >= l.e.n || !named(l.e.at[i], r.name)) return shell::REFRESH; const int kind = l.e.at[i].kind; if (kind == SONG) return playFolder(l, i); if (kind == PICTURE) return showFolder(l, i, false); char q[260]; join(q, l.path, l.e.at[i].name); return showFilm(q, false);
    }
    case FOLDERS: if (y) { look(); return shell::REFRESH; } if (x && r.id == ID_FOLDER && i < folders) { if (!shell::ask("Stop looking in this folder? The files stay where they are.", "Remove")) return shell::STAY; EnterCriticalSection(&lock); memmove(folder + i, folder + i + 1, (folders - i - 1) * sizeof(Folder)); folders--; LeaveCriticalSection(&lock); save(); look(); return shell::REFRESH; } return shell::STAY;
    case SERVER: return media_net::act(p, row, a, x);
    case NET: if (y) media_net::again(); return a || y ? shell::REFRESH : shell::STAY;
    }
    return shell::STAY;
}

#ifdef TEST_MEDIA_PLAY                                                                   // plays every song (3 s each), then every film (TEST_MEDIA_PLAY seconds each), with pause, skip, speed and pictures
static void playAll()
{
#ifdef TEST_MEDIA_CYCLE                                                                // the same films opened and closed again and again, some at once, then long waits: the decoder modules must stay sound
    static int turn; static DWORD at, shutAt; static const DWORD hold[] = { 0, 300, 1000, 0, 4000, 100, 2000, 0, 600, 5000, 200, 3000 }, rest[] = { 1, 1, 1, 1, 1, 45, 1, 1, 1, 1, 1, 45 }; const DWORD n0 = GetTickCount(); if (!now->done || turn > 13) return;
    if (turn == 12 && n0 - shutAt > 45000) { sys::logf("CYCLE last film, left open\n"); for (int i = 0; i < now->films.n; i++) if (strstr(now->films.at[i].path, "F h264 ac3.mp4")) showFilm(now->films.at[i].path, true); turn = 13; at = n0; return; } if (turn == 12) return; if (turn == 13) { if (n0 - at > 12000) { { sys::logf("PLAY done\n"); shell::leave(); } turn = 14; } return; }
    if (!at && n0 - shutAt > 1000 * (turn ? rest[turn - 1] : 1)) { static const char* const w[] = { "F h264 ac3.mp4", "Clip main", "F h264 silent", "Clip mpeg2" }; for (int i = 0; i < now->films.n; i++) if (strstr(now->films.at[i].path, w[turn % 4])) { showFilm(now->films.at[i].path, true); break; } at = n0; const DWORD h = hold[turn]; Sleep(h); media_view::press = XINPUT_GAMEPAD_B; for (int k = 0; k < 500 && media_view::fullscreen(); k++) Sleep(10); MEMORYSTATUS m; GlobalMemoryStatus(&m); sys::logf("CYCLE %d, open %u ms, closed %d, memory %u MB\n", turn, h, !media_view::fullscreen(), (UINT)(m.dwAvailPhys >> 20)); turn++; at = 0; shutAt = GetTickCount(); }
    return;
#endif
    static int step, film; static DWORD t; const DWORD d = GetTickCount() - t; static DWORD began; if (!began) began = GetTickCount(); if (!now->done) { if (GetTickCount() - began > 30000) { sys::logf("PLAY gave up: still looking after 30 s, %d songs so far\nPLAY done\n", now->songs.n); began = GetTickCount() + 0x40000000; } return; }
#ifdef TEST_MEDIA_REAL                                                                   // the real folders and library: numbers only, never names
    static bool real; if (!real) { real = true; int k[6] = { 0 }; for (int i = 0; i < now->songs.n; i++) { const char* e = dot(now->songs.at[i].path); k[!_stricmp(e, "mp3") ? 0 : !_stricmp(e, "wma") ? 1 : !_stricmp(e, "flac") ? 2 : !_stricmp(e, "opus") ? 3 : 4]++; if (!now->songs.at[i].ms) k[5]++; } sys::logf("REAL mp3 %d wma %d flac %d opus %d wav %d, without length %d\n", k[0], k[1], k[2], k[3], k[4], k[5]);
        static XMP_SONGDETAILS big_[64]; media_music::findSources(); DWORD e = 0; const DWORD t0 = GetTickCount(); const int n = media_music::sources ? media_music::songs(0, NULL, big_, 64, e) : 0; sys::logf("REAL library: %d songs (64 asked), error %u, %u ms\n", n, e, GetTickCount() - t0); if (n) { sys::logf("REAL library play %u\n", media_music::playDetails(big_, n, 0)); Sleep(5000); media_music::poll(); sys::logf("REAL state %d\n", media_music::state); media_music::stop(); }
        for (int i = 0; i < now->songs.n; i++) if (!media_music::plain(now->songs.at[i])) { const Song* g = &now->songs.at[i]; sys::logf("REAL %s play %u\n", dot(g->path), media_music::play(&g, 1, 0)); Sleep(6000); media_music::poll(); sys::logf("REAL state %d\n", media_music::state); media_music::stop(); break; } { sys::logf("PLAY done\n"); shell::leave(); } step = 200; return; }
#endif
    if (step < 100) { if (step && d < 4000) return; t = GetTickCount(); if (step && step <= now->songs.n) sys::logf("PLAY song state after 4 s: %d\n", media_music::state); { DWORD n = 0; static XMP_MEDIASOURCEINFO q[20]; BOOL c = 0; const DWORD e1 = XMPGetConnectedMediaSources(q, 20, &n), e2 = XMPTitleHasPlaybackControl(&c); sys::logf("PLAY sources %u count %u, control %u %d, lists %d\n", e1, n, e2, c, lists_ ? 0 : (lists_ = (XMP_USERPLAYLISTINFO*)media_image::big(200 * sizeof(XMP_USERPLAYLISTINFO)), media_music::playlists(lists_, 200))); for (DWORD i = 0; i < n; i++) sys::logf("  source type %d\n", q[i].eType); } if (step < now->songs.n && !(TEST_MEDIA_SKIP & 1)) { const Song* s = &now->songs.at[step]; const DWORD e = media_music::play(&s, 1, 0); sys::logf("PLAY song %s: %u, %s\n", dot(s->path), e, e ? media_music::reason(e) : ""); step++; return; } if (step) { sys::logf("PLAY list: %u\n", (pick("", picked, MOST_SONGS), media_music::play(picked, now->songs.n, 1))); media_music::skip(true); media_music::toggle(); media_music::toggle(); } step = 100; return; }
    if (step == 100) { if (d < 3000 || media_view::fullscreen()) return; if (film >= now->films.n) { { sys::logf("PLAY done\n"); shell::leave(); } step = 200; return; } 
#ifdef TEST_MEDIA_ONLY                                                                  // only films with this in the name, all steps
        if (!strstr(now->films.at[film].path, TEST_MEDIA_ONLY)) { film++; return; }
#endif
#ifdef TEST_MEDIA_QUICK                                                                 // only films whose name starts with this, a look and out
        if (strncmp(leaf(now->films.at[film].path), TEST_MEDIA_QUICK, strlen(TEST_MEDIA_QUICK))) { film++; return; }
#endif
        sys::logf("PLAY film %s\n", leaf(now->films.at[film].path)); showFilm(now->films.at[film].path, false); t = GetTickCount(); step = 101; return; }
    if (step >= 101 && step < 200) { if (!media_view::fullscreen()) { step = 100; film++; return; } const DWORD k = d / 1000; const int part = step - 101; static const WORD key[] = { XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B }; static const DWORD at[] = { 4, 6, 10, 12, 16, 19, 23 }; if (part < 7 && k >= at[part]) {
#ifdef TEST_MEDIA_QUICK
        if (part == 1) { media_view::press = XINPUT_GAMEPAD_B; step = 108; return; }
#endif
        MEMORYSTATUS m; GlobalMemoryStatus(&m); sys::logf("PLAY step %d at %u of %u s, memory %u MB\n", part, media_view::placeNow, media_view::placeOf, (UINT)(m.dwAvailPhys >> 20)); media_view::snapNow = 1; Sleep(300); media_view::press = key[part]; step++; } }
}
#endif
#ifdef TEST_PLAYER
static void playerTest();
#endif
static void (*trial)();                                                                  // film_trial.h: opens films by itself
static DWORD stamp()
{
    if (trial) trial();
#ifdef TEST_MEDIA_PLAY
    playAll();
#endif
    static DWORD told; if (sys::resting) { media_music::poll(); media_view::checkpoint(); if (media_music::state == XMP_STATE_PLAYING) media_music::makeRoom(); return told; }   // a film: only its place, and a list that was still starting when it began
    static DWORD seen, beat; static LONG shutSeen; if (++beat % 2 == 1 && !media_view::fullscreen()) { const DWORD d = drives(); if (d != seen) { if (seen) look(); seen = d; InterlockedIncrement(&bump); } }
    { static LONG known; if (known != plugins::decSerial) { known = plugins::decSerial; look(); } }   // a plugin brought or took formats: look for songs again
    media_music::poll();
    if (take()) InterlockedIncrement(&bump); if (shutSeen != media_view::closed) { shutSeen = media_view::closed; if (media_music::pausedByFilm) { media_music::goOn(); } save(); InterlockedIncrement(&bump); }
#ifdef TEST_PLAYER
    playerTest();
#endif
    return told = (DWORD)bump + (DWORD)media_music::change + (looking ? 0x40000000 : 0);
}
static bool swift()                                                                      // little pictures show as soon as they are there, a few at a time
{
    media_music::grant(); static DWORD last; static LONG page, at; const bool again = plugins::swift(), turn = GetTickCount() - last >= 100, walked = shell::chosen[2][shell::depth[2]] != at || shell::depth[2] != page; if (!thumbs && !walked) return again; if (!turn) return true;
    bool show = takeThumbs(); if (walked) { page = shell::depth[2]; at = shell::chosen[2][page]; const DWORD k = shell::page(2)->kind; show |= k == PICTURES_ || k == BROWSE || k == USB || k == ALBUMS || k == SONGS; } if (show) { last = GetTickCount(); shell::refresh(2); } return again;   // the list moved: pictures for the rows around it
}
static void often() { if (sys::resting) return; media_music::loudness(); if (media_music::loaded) media_music::poll(); }   // five times a second: another song shows without delay
static void settled(const char* key) { if (!strcmp(key, "subtitles")) { media_tracks::forget(); InterlockedExchange(&media_tracks::unsaved, 0); media_files::save(); } }
static void load()
{
    InitializeCriticalSection(&media_net::startDoor); plugins::online = media_net::ready; plugins::playOf = media_music::playRemote; plugins::netKind = NET; plugins::musicKind = MUSIC; plugins::settled = settled; media_cover::load(); shell::often = often; shell::swift = swift; InitializeCriticalSection(&media_tracks::lock); InitializeCriticalSection(&desk); wants = new Want[64]; media_image::fetch = media_net::fetch; media_decoded::load(); media_files::load(); media_music::poll(); HANDLE h = CreateThread(NULL, 64 * 1024, thumbMaker, NULL, CREATE_SUSPENDED, NULL); XSetThreadProcessor(h, 3); SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(h); CloseHandle(h); for (int i = 1; i < 4; i++) { h = CreateThread(NULL, 64 * 1024, thumbFetcher, (void*)i, CREATE_SUSPENDED, NULL); if (h) { XSetThreadProcessor(h, 3); SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); ResumeThread(h); CloseHandle(h); } } drives();
#ifdef TEST_MEDIA
    { DWORD n = 0; const DWORD e = XMPGetConnectedMediaSources(media_music::source, 8, &n); sys::logf("MEDIA sources result %u, %u\n", e, n); media_music::findSources();  for (DWORD i = 0; i < media_music::sources; i++) sys::logf("  source type %d\n", media_music::source[i].eType); for (int i = 0; i < DRIVES; i++) sys::logf("  drive %s here %d, %u MB free of %u MB\n", drive[i].link, drive[i].here, (UINT)(drive[i].free >> 20), (UINT)(drive[i].total >> 20)); MEMORYSTATUS m; GlobalMemoryStatus(&m); sys::logf("  memory free %u MB\n", (UINT)(m.dwAvailPhys >> 20)); }
#endif
#ifdef TEST_DUMP
    for (int i = 0; i < 300 && !now->done; i++) { Sleep(100); take(); }                          // a dump wants the finished lists
#endif
}
static const shell::Tab tab = { load, fill, act, open, stamp };
}
// What main.cpp, hud.h and sound.h use.
namespace media
{
static bool fullscreen() { return media_view::fullscreen(); }                            // the scene and the interface rest, draw() makes the picture
static void load(const D3DPRESENT_PARAMETERS* pp) { media_view::load(pp); }              // once, after the device exists; pp must stay valid
static void update(const Frame& f) { media_view::update(f); }                            // every frame
static void draw(const Frame& f) { media_view::draw(f); }                                // instead of the scene, post and the interface
static void present() { media_view::present(); }                                         // after the picture was resolved, before Swap
static void leave() { media_view::leave(); media_decoded::tell(media_decoded::STOP); if (media_guide::mine) media_guide::release(true); }                                             // before the program ends or starts another one
static bool sounding() { return media_music::sounding != 0 || media_view::mode == media_view::FILM; }   // music or a film is heard: the scene's own sound steps back
}
#ifdef TEST_PLAYER
#include "player_test.h"
#endif
