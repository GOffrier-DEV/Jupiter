// What the Profile tab reads from the console: users, settings, played games, achievements, friends, messages, party, recent players, pictures.
// Same calls as the stock dashboard. Worker thread only.
#pragma once
#include <xonline.h>
#include <xparty.h>
#pragma comment(lib, "xonline.lib")
struct XPROFILE_ON_DISK { XUID xuid; DWORD flags, pad; WCHAR gamertag[16]; XUID online; BYTE rest[332]; DWORD device; };   // XamProfileEnumerate, 392 bytes
struct XTITLE_PLAYED { DWORD title, possible, earned, credPossible, credEarned, avatar[3]; FILETIME last; WCHAR name[64]; };   // 168 bytes
typedef char checkProfile[sizeof(XPROFILE_ON_DISK) == 392 ? 1 : -1]; typedef char checkTitle[sizeof(XTITLE_PLAYED) == 168 ? 1 : -1]; typedef char checkFriend[sizeof(XONLINE_FRIEND) == 196 ? 1 : -1]; typedef char checkParty[sizeof(XPARTY_USER_INFO) == 120 ? 1 : -1];

// Inside xonline.lib, used by its own XFriendsCreateEnumerator. The stock dashboard carries the same code and lists messages with it (request 0x501, message 0x58024).
class CXLiveAsyncTask; long XLookupSchemaIndexFromOrdinal(DWORD ordinal, DWORD* index); long XOnlinepGetContextSize(DWORD index, DWORD, DWORD, DWORD, DWORD* size, DWORD*, DWORD*);
long XOnlineSetupUserBuffer(DWORD ordinal, DWORD index, DWORD, DWORD, BYTE* context, DWORD size, BYTE*, DWORD, XOVERLAPPED*, BYTE** out, DWORD* outSize, DWORD, CXLiveAsyncTask** task);

namespace prof
{
// Game texts use typographic marks the interface font lacks or shows small: write them plainly. The rest as in text.h
static void narrow(char* to, int cap, const WCHAR* from)
{
    WCHAR w[512]; int k = 0; for (; from && *from && k < 511; from++) { const WCHAR c = *from; if (c == 0x2122 || c == 0x200B || c == 0xFEFF) continue; w[k++] = c == 0x2018 || c == 0x2019 ? '\'' : c == 0x201C || c == 0x201D ? '"' : c == 0x2013 || c == 0x2014 ? '-' : c == 0x2026 ? '.' : c == 0xA0 || c == 0x202F || c < 32 ? ' ' : c == 0x153 ? 'o' : c; } w[k] = 0; letters::fromWide(to, cap, w);
}
enum { DASH = 0xFFFE07D1, NO_USER = 0xff };
static bool online(DWORD u) { return u < 4 && XUserGetSigninState(u) == eXUserSigninState_SignedInToLive; }
static bool in(DWORD u) { return u < 4 && XUserGetSigninState(u) != eXUserSigninState_NotSignedIn; }
static XUID xuidOf(DWORD u, DWORD kind) { XUID x = 0; XAM_PROC(522, DWORD, (DWORD, DWORD, XUID*), get); if (!get || get(u, kind, &x)) return 0; return x; }   // kind 1 offline, 2 online

// Whose page it is: the signed-in player whose pad was used last. For the sign-in screen, the pad itself.
static DWORD user = NO_USER, pad = NO_USER;
static void look()
{
    for (DWORD i = 0; i < 4; i++) { XINPUT_STATE s; if (XInputGetState(i, &s) != ERROR_SUCCESS) { if (pad == i) pad = NO_USER; continue; } if (s.Gamepad.wButtons || pad == NO_USER) { pad = i; if (s.Gamepad.wButtons && in(i)) user = i; } }
    if (!in(user)) { user = NO_USER; if (in(pad)) user = pad; else for (DWORD i = 4; i--;) if (in(i)) user = i; }
}
static DWORD hand() { return pad < 4 ? pad : 0; }

// Every call that may wait for LIVE goes through an overlapped, with a limit. items receives the number of things read.
static DWORD finish(XOVERLAPPED& o, DWORD limit, DWORD* items = NULL, const char* text = NULL)
{
    const DWORD t = GetTickCount(); bool shown = false, off = false;
    for (; !XHasOverlappedIoCompleted(&o); Sleep(5)) { const DWORD d = GetTickCount() - t; if (text && d > 700) { shown = true; if (!shell::progress(text, -1)) off = true; } if (off || d > limit) { XCancelOverlapped(&o); if (shown) shell::progressEnd(); return off ? ERROR_CANCELLED : ERROR_TIMEOUT; } }
    if (shown) shell::progressEnd(); DWORD n = 0; const DWORD e = XGetOverlappedResult(&o, &n, TRUE); if (items) *items = n; return e;
}
template <class T> static DWORD list(HANDLE h, DWORD bytes, T* to, int cap, int& count, DWORD limit, const char* text)   // reads an enumerator to its end; T has no pointers into the buffer
{
    BYTE* b = new BYTE[bytes]; DWORD e = ERROR_SUCCESS;
    while (count < cap) { XOVERLAPPED o; ZeroMemory(&o, sizeof o); DWORD n = 0; e = XEnumerate(h, b, bytes, NULL, &o); if (e == ERROR_IO_PENDING || e == ERROR_SUCCESS) e = finish(o, limit, &n, text); if (e || !n) break; n = min(n, (DWORD)(cap - count)); memcpy(to + count, b, n * sizeof(T)); count += n; }
    delete[] b; CloseHandle(h); return e == ERROR_NO_MORE_FILES || (e == ERROR_FUNCTION_FAILED && count) ? ERROR_SUCCESS : e;
}

// ---- LIVE
enum Reach { REACH_OK, REACH_LOCAL, REACH_CABLE, REACH_NO };                             // connected; the profile has no LIVE account; no network; LIVE does not answer
static HRESULT logon() { XAM_PROC(500, HRESULT, (DWORD, DWORD, DWORD, DWORD), call); return call ? call(0xFC, 0x58003, 0, 0) : E_FAIL; }
static bool hasLive(DWORD u) { XUSER_SIGNIN_INFO i; return u < 4 && !XUserGetSigninInfo(u, 0, &i) && i.dwInfoFlags & XUSER_INFO_FLAG_LIVE_ENABLED; }
static Reach reach(DWORD u) { return online(u) ? REACH_OK : !hasLive(u) ? REACH_LOCAL : XNetGetEthernetLinkStatus() ? REACH_NO : REACH_CABLE; }
static const char* why(Reach r)
{
    if (r != REACH_NO) return r == REACH_LOCAL ? "This profile has no Xbox LIVE account" : r == REACH_CABLE ? "No network connection" : "";
    switch (logon()) { case XONLINE_E_NO_SESSION: case XONLINE_S_LOGON_DISCONNECTED: return "Not connected to Xbox LIVE"; case XONLINE_E_LOGON_KICKED_BY_DUPLICATE_LOGON: return "Signed in on another console"; case XONLINE_E_LOGON_UPDATE_REQUIRED: case XONLINE_E_LOGON_UPDATE_NOT_DOWNLOADED: return "Xbox LIVE needs a system update"; case XONLINE_E_LOGON_NO_NETWORK_CONNECTION: return "No network connection"; }
    return "Xbox LIVE cannot be reached";
}
static const char* tier(DWORD u) { XAM_PROC(539, DWORD, (DWORD), get); const DWORD t = get ? get(u) & 0xff : 0; return t == 3 ? "Silver" : t == 6 || t == 9 ? "Gold" : ""; }

// ---- profile settings, read the way the dashboard does, for its own title ID
struct Setting { DWORD id; bool ok; LONG n; float f; char text[260]; };
static void settings(DWORD u, Setting* s, int n)
{
    DWORD ids[32], cb = 0; for (int i = 0; i < n; i++) { ids[i] = s[i].id; s[i].ok = false; s[i].n = 0; s[i].f = 0; s[i].text[0] = 0; }
    if (XUserReadProfileSettings(0, u, n, ids, &cb, NULL, NULL) != ERROR_INSUFFICIENT_BUFFER || !cb) return;
    XUSER_READ_PROFILE_SETTING_RESULT* r = (XUSER_READ_PROFILE_SETTING_RESULT*)new BYTE[cb]; XOVERLAPPED o; ZeroMemory(&o, sizeof o); DWORD e = XUserReadProfileSettings(0, u, n, ids, &cb, r, &o); if (e == ERROR_IO_PENDING) e = finish(o, 5000);
    if (!e) for (DWORD i = 0; i < r->dwSettingsLen; i++) for (int k = 0; k < n; k++)
    {
        const XUSER_PROFILE_SETTING& p = r->pSettings[i]; Setting& t = s[k]; if (p.dwSettingId != t.id || p.source == XSOURCE_NO_VALUE) continue; t.ok = true;
        if (p.data.type == XUSER_DATA_TYPE_INT32) t.n = p.data.nData; else if (p.data.type == XUSER_DATA_TYPE_FLOAT) t.f = p.data.fData; else if (p.data.type == XUSER_DATA_TYPE_UNICODE && p.data.string.cbData && p.data.string.pwszData) narrow(t.text, sizeof t.text, p.data.string.pwszData); else t.ok = false;
    }
    delete[] (BYTE*)r;
}

// ---- pictures: XamReadTile hands out the PNG itself. Local ones are quick; the rest come from LIVE, so a page fetches a few at a time and asks to be filled again.
enum { TILE_ACHIEVEMENT = 0, TILE_GAME = 1, TILE_FRIEND = 2, TILE_GAMER = 10, MAX_PAGE_IMAGES = 28 };
static DWORD more, spent; static int asked; static ULONGLONG broken[256]; static int brokenAt;
static DWORD brokenWhen; static int tries; static bool coming;
static void retryPictures() { ZeroMemory(broken, sizeof broken); brokenAt = 0; tries = 0; coming = false; }
static void tickPictures() { if (brokenAt && tries < 6 && GetTickCount() - brokenWhen > (coming ? 1500u : 15000u)) { const int k = tries + 1; retryPictures(); tries = k; more++; } }   // XAM answers 'pending' while it fetches a picture from LIVE: ask again shortly
static void beginPictures() { spent = 0; asked = 0; }
static ULONGLONG keyOf(DWORD type, DWORD title, ULONGLONG id, DWORD salt) { return (id * 0x9E3779B97F4A7C15ui64) ^ ((ULONGLONG)title << 24) ^ ((ULONGLONG)salt << 13) ^ (0x5052000000000000ui64 + type); }
static short picture(DWORD type, DWORD title, ULONGLONG id, DWORD u, DWORD salt = 0)
{
    if (asked >= MAX_PAGE_IMAGES) return -1; const ULONGLONG key = keyOf(type, title, id, salt); short k = shell::findImage(key); if (k >= 0) { asked++; return k; }
    for (int i = 0; i < 256; i++) if (broken[i] == key) return -1;
    if (spent > 600) { more++; spent = 601; return -1; }
    XAM_PROC(751, DWORD, (DWORD type, DWORD title, ULONGLONG id, DWORD user, BYTE* to, DWORD* size, XOVERLAPPED* o), read); if (!read) return -1;
    static BYTE png[0x10000]; DWORD size = sizeof png; XOVERLAPPED o; ZeroMemory(&o, sizeof o); const DWORD t = GetTickCount(); DWORD e = read(type, title, id, u, png, &size, &o); if (e == ERROR_IO_PENDING) e = finish(o, 1500); spent += GetTickCount() - t;
#ifdef TEST_PROFILE
    sys::logf("TILE type %u: result %u extended %08x, %u bytes, %u ms, starts %02x%02x%02x%02x, %ux%u\n", type, e, e ? XGetOverlappedExtendedError(&o) : 0, size, GetTickCount() - t, png[0], png[1], png[2], png[3], *(DWORD*)(png + 16), *(DWORD*)(png + 20));
#endif
    if (e || size < 24 || size > sizeof png || png[0] != 0x89 || png[1] != 'P') { if (e && XGetOverlappedExtendedError(&o) == HRESULT_FROM_WIN32(ERROR_IO_PENDING)) coming = true; broken[brokenAt++ % 256] = key; brokenWhen = GetTickCount(); return -1; }
    asked++; tries = 0; return shell::image(key, png, size);
}
static short gamerPicture(XUID x, DWORD salt = 0) { return x ? picture(TILE_GAMER, 0, x, 254, salt) : -1; }   // a profile on this console
static void prepare(DWORD u, const XUID* x, int n) { XAM_PROC(760, DWORD, (DWORD user, DWORD count, const XUID*), get); if (get && n) get(u, min(n, 100), x); }   // tells the console which pictures from LIVE come next
static short friendPicture(XUID x, DWORD u) { return x ? picture(TILE_FRIEND, 0, x, u) : -1; }   // somebody else's, asked for by a signed-in player

// ---- played games and their achievements
static DWORD titles(DWORD u, XTITLE_PLAYED* to, int cap, int& n)
{
    n = 0; XAM_PROC(755, DWORD, (DWORD title, DWORD user, XUID xuid, DWORD first, DWORD items, DWORD* bytes, HANDLE* h), make); HANDLE h; DWORD cb; if (!make) return ERROR_NOT_SUPPORTED;
    const DWORD e = make(0, u, 0, 0, 256, &cb, &h); return e ? e : list(h, cb, to, cap, n, 20000, "Reading your games");
}
struct Achievement { DWORD id, image, cred, flags; FILETIME when; char name[64], done[128], todo[128]; };
enum { MAX_ACHIEVEMENTS = 256 };
static DWORD achievements(DWORD u, DWORD title, Achievement* to, int& count)
{
    count = 0; HANDLE h; DWORD cb = 0; XAM_PROC(750, DWORD, (DWORD title, DWORD user, XUID xuid, DWORD details, DWORD first, DWORD items, DWORD* bytes, HANDLE* h), make); if (!make) return ERROR_NOT_SUPPORTED;   // the public wrapper only allows games of our own family
    DWORD e = make(title, u, 0, XACHIEVEMENT_DETAILS_ALL, 0, 50, &cb, &h); if (e) return e; BYTE* b = new BYTE[cb];
    while (count < MAX_ACHIEVEMENTS)
    {
        XOVERLAPPED o; ZeroMemory(&o, sizeof o); DWORD n = 0; e = XEnumerate(h, b, cb, NULL, &o); if (e == ERROR_IO_PENDING || e == ERROR_SUCCESS) e = finish(o, 15000, &n, "Reading achievements"); if (e || !n) break;
        const XACHIEVEMENT_DETAILS* d = (const XACHIEVEMENT_DETAILS*)b;
        for (DWORD i = 0; i < n && count < MAX_ACHIEVEMENTS; i++) { Achievement& a = to[count++]; a.id = d[i].dwId; a.image = d[i].dwImageId; a.cred = d[i].dwCred; a.flags = d[i].dwFlags; a.when = d[i].ftAchieved; narrow(a.name, 64, d[i].pwszLabel); narrow(a.done, 128, d[i].pwszDescription); narrow(a.todo, 128, d[i].pwszUnachieved); }
    }
    delete[] b; CloseHandle(h); return count ? ERROR_SUCCESS : e == ERROR_NO_MORE_FILES ? ERROR_SUCCESS : e;
}

// ---- LIVE lists
enum { REQUESTS = XONLINE_FRIENDSTATE_FLAG_SENTREQUEST | XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST };
static bool started() { static int s; if (!s) { const DWORD e = XOnlineStartup(); s = e ? 2 : 1; if (e) sys::logf("XOnlineStartup %u\n", e); } return s == 1; }
static DWORD friends(DWORD u, XONLINE_FRIEND* to, int& n, DWORD limit = 8000)            // 100 at most
{
    n = 0; if (!started()) return ERROR_NOT_READY; HANDLE h; DWORD cb, e = XFriendsCreateEnumerator(u, 0, 100, &cb, &h); return e ? e : list(h, cb, to, 100, n, limit, "Reading your friends");
}
struct Message { XUID from; ULONGLONG context; FILETIME sent; DWORD id, flags, more; WORD life, more2; BYTE type; char sender[15]; WCHAR subject[20]; bool read() const { return (flags & 0x10) != 0; } };   // 96 bytes, written by XAM 818E2190
typedef char checkMessage[sizeof(Message) == 96 ? 1 : -1];
enum { STILL_LOADING = 0x155A01 };                                                       // XAM answers this until LIVE has sent the list
static DWORD messages(DWORD u, Message* to, DWORD& n)                                    // 125 at most, from the list the console keeps
{
    struct Args { struct { DWORD type, pad; ULONGLONG at; } a[32]; DWORD count; } args; ZeroMemory(&args, sizeof args); n = 0; if (!started()) return ERROR_NOT_READY; XUID x = xuidOf(u, 2); if (!x) return ERROR_NOT_LOGGED_ON;
    XAM_PROC(500, HRESULT, (DWORD, DWORD, DWORD, DWORD), call); DWORD index, size = 0, outSize, got = 125; BYTE* out; CXLiveAsyncTask* task = NULL; HRESULT r = XLookupSchemaIndexFromOrdinal(0x501, &index); if (r < 0 || !call) return r;
    if ((r = XOnlinepGetContextSize(index, 0, 0, 0, &size, NULL, NULL)) < 0) return r; BYTE* b = new BYTE[size];
    if ((r = XOnlineSetupUserBuffer(0x501, index, 0, 0, b, size, NULL, 0, NULL, &out, &outSize, 0, &task)) >= 0)
    {
        void* p[3] = { &x, &got, to }; for (int i = 0; i < 3; i++) { args.a[i].type = 4; args.a[i].at = (DWORD)p[i]; } args.count = 3; r = call(0xFC, 0x58024, (DWORD)task, (DWORD)&args);
    }
    delete[] b; if (r < 0 || r == STILL_LOADING) return r; n = min(got, 125u); return ERROR_SUCCESS;
}
static HRESULT party(XPARTY_USER_LIST& p) { XAM_PROC(2815, HRESULT, (DWORD, XPARTY_USER_LIST*), get); ZeroMemory(&p, sizeof p); return get ? get(1, &p) : E_NOTIMPL; }
struct Player { XUID xuid; DWORD users, title, when, more; char name[16]; BYTE rest[8]; };   // 48 bytes, written by XAM 818D1428, 50 at most
typedef char checkPlayer[sizeof(Player) == 48 ? 1 : -1];
static DWORD players(DWORD u, Player* to, int cap, int& n) { n = 0; XAM_PROC(777, DWORD, (DWORD user, DWORD first, DWORD items, DWORD* bytes, HANDLE* h), make); HANDLE h; DWORD cb; if (!make) return ERROR_NOT_SUPPORTED; const DWORD e = make(u, 0, cap, &cb, &h); return e ? e : list(h, cb, to, cap, n, 5000, NULL); }

static volatile int onDevices = -1;                                                       // how many profiles there are, from the last look; -1: not looked yet
static int profiles(XPROFILE_ON_DISK* to, int cap)                                       // every profile on every device, each once
{
    XAM_PROC(561, DWORD, (DWORD device, HANDLE* h), make); XAM_PROC(562, DWORD, (HANDLE, DWORD, XPROFILE_ON_DISK*, XOVERLAPPED*), next); HANDLE h; int n = 0; if (!make || !next || make(0, &h)) return -1;
    static XPROFILE_ON_DISK p; while (n < cap && !next(h, 0, &p, NULL)) { bool have = false; for (int i = 0; i < n; i++) if (to[i].xuid == p.xuid) have = true; if (!have) to[n++] = p; } CloseHandle(h); onDevices = n; return n;
}

static bool titleName(DWORD title, char* to, int cap) { WCHAR w[24] = { 0 }; DWORD n = 23; to[0] = 0; XAM_PROC(694, DWORD, (DWORD, WCHAR*, DWORD*), get); if (!title || !get || get(title, w, &n) || !w[0]) return false; w[23] = 0; narrow(to, cap, w); return true; }
static bool date(const FILETIME& f, char* to, int cap) { to[0] = 0; FILETIME l; SYSTEMTIME s; if (!(f.dwHighDateTime | f.dwLowDateTime) || !FileTimeToLocalFileTime(&f, &l) || !FileTimeToSystemTime(&l, &s)) return false; static const char m[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; sprintf_s(to, cap, "%u %.3s %u", s.wDay, m + 3 * (s.wMonth - 1), s.wYear); return true; }
static const char* number(DWORD n) { static char s[4][16]; static int k; char* t = s[k++ & 3]; if (n < 1000) sprintf_s(t, 16, "%u", n); else if (n < 1000000) sprintf_s(t, 16, "%u,%03u", n / 1000, n % 1000); else sprintf_s(t, 16, "%u,%03u,%03u", n / 1000000, n / 1000 % 1000, n % 1000); return t; }
}
