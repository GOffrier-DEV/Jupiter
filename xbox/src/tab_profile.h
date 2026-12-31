// The Profile tab: the signed-in player, achievements, friends, messages, party, recent players, and every profile on the console.
// Reads through profile_xam.h; anything that changes something opens the console's own screen.
#pragma once
#include "profile_xam.h"
#include "profile_signin.h"
namespace tab_profile
{
using shell::Page; using shell::Row; using shell::Result; using shell::PAGE; using shell::HEADER; using shell::DIM;
static volatile float stars = -1; static volatile int zone;                               // of the one signed in, for the gamer card of the Blades look; -1 and 0: not known
enum Kind { TOP, CARD, GAMES, GAME, ACHIEVEMENT, FRIENDS, FRIEND, MESSAGES, PARTY, PLAYERS, PROFILES };
enum Act { GAMERCARD = 100, SIGN_IN, CREATE, JOIN_LIVE, CONNECT, AVATAR, EDIT, SIGN_OUT, OPTIONS, OPEN_MESSAGES, PARTY_SCREEN, PARTY_INVITE, PARTY_LEAVE, ADD_FRIEND, WRITE, INVITE_GAME, INVITE_PARTY, JOIN_GAME, COMPARE, ANSWER, AUTO };
static XTITLE_PLAYED* games; static int gameCount; static prof::Achievement* list; static int listCount; static DWORD listTitle; static XUID listOwner; static XONLINE_FRIEND* pals; static prof::Message* mail; static XPROFILE_ON_DISK* disk;
static HANDLE ear; static DWORD changes;

static void load()
{
    games = new XTITLE_PLAYED[shell::MAX_ROWS]; list = new prof::Achievement[prof::MAX_ACHIEVEMENTS]; pals = new XONLINE_FRIEND[100]; mail = new prof::Message[125]; disk = new XPROFILE_ON_DISK[64]; prof::started();
#ifdef TEST_PROFILE
    for (int i = 0; i < 90 && !prof::online(0) && !prof::online(1) && !prof::online(2) && !prof::online(3); i++) { if (i % 15 == 0) sys::logf("LOGON %08x\n", prof::logon()); Sleep(500); }
    for (DWORD i = 0; i < 4; i++) sys::logf("USER %u state %d live %d tier '%s' reach %d\n", i, XUserGetSigninState(i), prof::hasLive(i), prof::tier(i), prof::reach(i)); sys::logf("LOGON %08x cable %x\n", prof::logon(), XNetGetEthernetLinkStatus());
#endif
    // The stock dashboard also asks for the internal notices: new messages and friend requests only come that way.
    XAM_PROC(657, HANDLE, (ULONGLONG areas, BOOL internal, DWORD version), listen); const ULONGLONG areas = XNOTIFY_SYSTEM | XNOTIFY_LIVE | XNOTIFY_FRIENDS | XNOTIFY_PARTY;
    ear = listen ? listen(areas, TRUE, 10) : NULL; if (!ear || ear == INVALID_HANDLE_VALUE) ear = XNotifyCreateListener(areas); prof::look(); signin::begin();
}
static DWORD stamp()
{
    DWORD id; ULONG_PTR v; while (ear && ear != INVALID_HANDLE_VALUE && XNotifyGetNext(ear, 0, &id, &v))
    {
#ifdef TEST_PROFILE
        sys::logf("NOTICE %08x %08x\n", id, v);
#endif
        switch (id)
        {
        case XN_SYS_UI: if (v) break; changes++; break;                 // a system screen closed: whatever was done there shows
        case XN_SYS_SIGNINCHANGED: listTitle = 0; changes++; break;
        case XN_LIVE_CONNECTIONCHANGED: prof::retryPictures(); changes++; break;
        case XN_SYS_PROFILESETTINGCHANGED: case XN_LIVE_LINK_STATE_CHANGED: case XN_LIVE_MEMBERSHIP_PURCHASED: case XN_FRIENDS_PRESENCE_CHANGED: case XN_FRIENDS_FRIEND_ADDED: case XN_FRIENDS_FRIEND_REMOVED: case XN_PARTY_MEMBERS_CHANGED:
        case 0x82000006: case 0x8200000C: case 0x84000004: case 0x84000005: case 0x84000006: case 0x8e040004: changes++; break;   // message list, recent players, friend request, answer, result, party state
        }
    }
    prof::look(); prof::tickPictures(); DWORD s = 0; for (DWORD i = 0; i < 4; i++) s = s * 4 + XUserGetSigninState(i); static bool was; if (signin::underWay() != was) { was = !was; changes++; } return (changes + prof::more) * 4096 + s * 16 + (prof::user & 15);
}

static void failed(Page& p, const char* note) { p.state = shell::FAILED; strcpy_s(p.note, note); }
static bool live(Page& p)                                                               // LIVE pages: says plainly why there is nothing
{
    if (prof::user == prof::NO_USER) { failed(p, "Sign in to a profile first"); return false; } const prof::Reach r = prof::reach(prof::user); if (r == prof::REACH_OK) return true; failed(p, prof::why(r));
    if (r != prof::REACH_LOCAL) strcpy_s(p.y, "Connect"); return false;
}
static void failedLive(Page& p, DWORD e) { failed(p, e == ERROR_CANCELLED ? "Stopped" : e == ERROR_TIMEOUT ? "Xbox LIVE does not answer" : prof::online(prof::user) ? "The list could not be read" : "Xbox LIVE cannot be reached"); sys::logf("profile: list failed %08x\n", e); }
static Row* go(Page& p, const char* name, int kind, const char* detail, ULONGLONG data = 0) { Row* r = p.add(name, "%s", detail); r->flags = PAGE; r->id = kind; r->data = data; return r; }
static Row* act(Page& p, const char* name, int id, const char* detail = "", ULONGLONG data = 0) { Row* r = p.add(name, "%s", detail); r->id = id; r->data = data; return r; }

static DWORD pictureSalt;                                                                // changes with the picture chosen in the profile, so a new one is fetched
static void top(Page& p)
{
    strcpy_s(p.title, "Profile"); strcpy_s(p.a, "Open"); const DWORD u = prof::user;
    if (u == prof::NO_USER)
    {
        const int n = prof::profiles(disk, 64); char d[64] = ""; if (n >= 0) sprintf_s(d, n == 1 ? "%d profile on this console" : "%d profiles on this console", n);
        act(p, "Sign in", SIGN_IN, signin::underWay() ? "Your profile is being signed in" : d); act(p, "Create profile", CREATE); return;
    }
    XUSER_SIGNIN_INFO who; ZeroMemory(&who, sizeof who); XUserGetSigninInfo(u, 0, &who); const prof::Reach reach = prof::reach(u); const char* tier = prof::tier(u); const bool on = reach == prof::REACH_OK, guest = (who.dwInfoFlags & XUSER_INFO_FLAG_GUEST) != 0;
    prof::Setting s[6] = { { XPROFILE_GAMERCARD_CRED }, { XPROFILE_GAMERCARD_ACHIEVEMENTS_EARNED }, { XPROFILE_GAMERCARD_TITLES_PLAYED }, { XPROFILE_GAMERCARD_PICTURE_KEY }, { XPROFILE_GAMERCARD_REP }, { XPROFILE_GAMERCARD_ZONE } }; prof::settings(u, s, 6);
    stars = s[4].ok && s[4].f > 0 ? XUserGetReputationStars(s[4].f) : -1; zone = s[5].ok && s[5].n > 0 && s[5].n < 5 ? s[5].n : 0;
    pictureSalt = 0; for (const char* c = s[3].text; *c; c++) pictureSalt = pictureSalt * 33 + (BYTE)*c;
    char d[64] = ""; if (s[0].ok) sprintf_s(d, "%s G, ", prof::number(s[0].n)); strcat_s(d, on ? "online" : reach == prof::REACH_LOCAL ? "local profile" : "offline"); if (on && *tier) { strcat_s(d, ", "); strcat_s(d, tier); }
    go(p, who.szUserName, CARD, d)->image = prof::gamerPicture(prof::xuidOf(u, 1), pictureSalt);
    if (!on && !guest) { if (reach == prof::REACH_LOCAL) act(p, "Join Xbox LIVE", JOIN_LIVE); else act(p, "Connect to Xbox LIVE", CONNECT, prof::why(reach)); }
    d[0] = 0; if (s[1].ok && s[2].ok) sprintf_s(d, "%s unlocked, %s games played", prof::number(s[1].n), prof::number(s[2].n)); go(p, "Achievements", GAMES, d);

    d[0] = 0; char m[64] = "", g[64] = "";
    if (on)
    {
        int n = 0, there = 0, asks = 0; if (!prof::friends(u, pals, n, 4000)) { for (int i = 0; i < n; i++) { const DWORD f = pals[i].dwFriendState; if (f & XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST) asks++; else if (!(f & prof::REQUESTS) && f & XONLINE_FRIENDSTATE_FLAG_ONLINE) there++; } sprintf_s(d, there ? "%d online" : "Nobody online", there); if (asks) sprintf_s(d + strlen(d), sizeof d - strlen(d), asks == 1 ? ", %d request" : ", %d requests", asks); }
        DWORD c = 0, fresh = 0; const DWORD e = prof::messages(u, mail, c); if (!e) { for (DWORD i = 0; i < c; i++) if (!mail[i].read()) fresh++; if (fresh) sprintf_s(m, "%u new", fresh); else strcpy_s(m, "No new messages"); } else if (e != prof::STILL_LOADING) sys::logf("profile: messages %08x\n", e);
        static XPARTY_USER_LIST l; const HRESULT h = prof::party(l); if (h == XPARTY_E_NOT_IN_PARTY) strcpy_s(g, "Not in a party"); else if (h >= 0) sprintf_s(g, l.dwUserCount == 1 ? "%u player" : "%u players", l.dwUserCount);
    }
    else { strcpy_s(d, reach == prof::REACH_LOCAL ? "Needs Xbox LIVE" : prof::why(reach)); strcpy_s(m, d); strcpy_s(g, d); }
    go(p, "Friends", FRIENDS, d); go(p, "Messages", MESSAGES, m); go(p, "Party", PARTY, g); go(p, "Recent players", PLAYERS, "");
    if (!guest) { act(p, "Avatar", AVATAR, "Opens the avatar editor"); act(p, "Edit profile", EDIT);
        const bool mine = signin::who && signin::who == prof::xuidOf(u, 1); Row* r = act(p, "Sign in automatically", AUTO, !mine ? "Off" : signin::consoleOwn() ? "On. The console's own is on too and slows the start" : "On"); r->flags = (WORD)(shell::TOGGLE | (mine ? shell::ON : 0)); }
    go(p, "Switch profile", PROFILES, ""); act(p, "Sign out", SIGN_OUT, who.szUserName); if (!guest) act(p, "Account settings", OPTIONS);
}

static void line(Page& p, const char* name, const char* format, ...) { char s[300]; va_list v; va_start(v, format); _vsnprintf_s(s, sizeof s, _TRUNCATE, format, v); va_end(v); p.add(name, "%s", s); }
static void text(Page& p, const char* t)                                                 // long text over several rows, broken at spaces
{
    while (*t) { int n = (int)strlen(t); if (n > 46) { n = 46; while (n > 20 && t[n] != ' ') n--; } char s[64]; strncpy_s(s, t, n); p.add(s); t += n; while (*t == ' ') t++; }
}
static void card(Page& p)
{
    const DWORD u = prof::user; if (u == prof::NO_USER) { failed(p, "Nobody is signed in"); return; } strcpy_s(p.a, "Gamer card"); XUserGetName(u, p.title, 16);
    prof::Setting s[11] = { { XPROFILE_GAMERCARD_CRED }, { XPROFILE_GAMERCARD_REP }, { XPROFILE_GAMERCARD_ZONE }, { XPROFILE_GAMERCARD_MOTTO }, { XPROFILE_GAMERCARD_TITLES_PLAYED }, { XPROFILE_GAMERCARD_ACHIEVEMENTS_EARNED }, { 0x41040040 }, { 0x40520041 }, { 0x43e80043 }, { 0x10040047 }, { XPROFILE_GAMERCARD_PICTURE_KEY } }; prof::settings(u, s, 11);
    const prof::Reach reach = prof::reach(u); const char* tier = prof::tier(u); static const char* zones[] = { "", "Recreation", "Pro", "Family", "Underground" };
    if (s[0].ok) line(p, "Gamerscore", "%s G", prof::number(s[0].n)); line(p, "Xbox LIVE", reach == prof::REACH_OK ? "Online%s%s" : "%s", reach == prof::REACH_OK ? *tier ? ", " : "" : prof::why(reach), tier);
    if (s[1].ok && s[1].f > 0) line(p, "Reputation", "%.1f of 5 stars", XUserGetReputationStars(s[1].f)); if (s[2].ok && s[2].n > 0 && s[2].n < 5) line(p, "Gamer zone", "%s", zones[s[2].n]); if (*s[3].text) line(p, "Motto", "%s", s[3].text);
    if (s[4].ok) line(p, "Games played", "%s", prof::number(s[4].n)); if (s[5].ok) line(p, "Achievements unlocked", "%s", prof::number(s[5].n)); if (s[9].ok && s[9].n > 0) line(p, "Years on Xbox LIVE", "%d", s[9].n);
    if (*s[6].text) line(p, "Name", "%s", s[6].text); if (*s[7].text) line(p, "Location", "%s", s[7].text); if (*s[8].text) { p.add("Bio")->flags = HEADER; text(p, s[8].text); }
    for (int i = 0; i < p.count; i++) p.rows[i].id = GAMERCARD; if (p.count) p.rows[0].image = prof::gamerPicture(prof::xuidOf(u, 1), pictureSalt);
}

static int byLast(const void* a, const void* b) { return CompareFileTime(&((const XTITLE_PLAYED*)b)->last, &((const XTITLE_PLAYED*)a)->last); }
static void gameList(Page& p)
{
    strcpy_s(p.title, "Achievements"); strcpy_s(p.a, "Open"); strcpy_s(p.x, "Guide"); const DWORD u = prof::user; if (u == prof::NO_USER) { failed(p, "Sign in to a profile first"); return; }
    const DWORD e = prof::titles(u, games, shell::MAX_ROWS, gameCount); if (e) { failed(p, e == ERROR_CANCELLED ? "Stopped" : "The games in this profile could not be read"); sys::logf("profile: titles %08x\n", e); return; }
    qsort(games, gameCount, sizeof *games, byLast); strcpy_s(p.note, "No games with achievements yet");
#ifdef TEST_PROFILE
    { DWORD a = 0, g = 0; for (int i = 0; i < gameCount; i++) { a += games[i].earned; g += games[i].credEarned; } prof::Setting s[3] = { { XPROFILE_GAMERCARD_CRED }, { XPROFILE_GAMERCARD_ACHIEVEMENTS_EARNED }, { XPROFILE_GAMERCARD_TITLES_PLAYED } }; prof::settings(u, s, 3); sys::logf("CHECK %d games, sums %u unlocked %u G; profile says %d games %d unlocked %d G\n", gameCount, a, g, s[2].n, s[1].n, s[0].n); }
#endif
    for (int i = 0; i < gameCount; i++)
    {
        const XTITLE_PLAYED& t = games[i]; if (!t.possible) continue; char n[64], d[64]; prof::narrow(n, 64, t.name); if (!*n && !prof::titleName(t.title, n, 64)) sprintf_s(n, "Game %08X", t.title);
        sprintf_s(d, "%u of %u, %s of %s G", t.earned, t.possible, prof::number(t.credEarned), prof::number(t.credPossible)); go(p, n, GAME, d, t.title)->image = prof::picture(prof::TILE_GAME, t.title, 0x8000, u);
    }
}

static int rank(const prof::Achievement& a) { return a.flags & (XACHIEVEMENT_DETAILS_ACHIEVED | XACHIEVEMENT_DETAILS_ACHIEVED_ONLINE) ? 0 : a.flags & XACHIEVEMENT_DETAILS_SHOWUNACHIEVED ? 1 : 2; }
static int byGuide(const void* a, const void* b)                                          // the guide's order: newest first, then what is left, secret ones last
{
    const prof::Achievement &x = *(const prof::Achievement*)a, &y = *(const prof::Achievement*)b; const int r = rank(x), s = rank(y); if (r != s) return r - s; if (!r) { const int c = CompareFileTime(&y.when, &x.when); if (c) return c; } return x.id < y.id ? -1 : x.id > y.id;
}
static DWORD readGame(DWORD title)
{
    const DWORD u = prof::user; const XUID me = prof::xuidOf(u, 1); const DWORD e = prof::achievements(u, title, list, listCount); listTitle = e ? 0 : title; listOwner = me; qsort(list, listCount, sizeof *list, byGuide); return e;
}
static void unlocked(const prof::Achievement& a, char* d, int cap) { char t[24]; if (prof::date(a.when, t, sizeof t)) sprintf_s(d, cap, "Unlocked %s", t); else sprintf_s(d, cap, "Unlocked offline"); }
static void game(Page& p)
{
    const DWORD u = prof::user, title = (DWORD)p.data; if (u == prof::NO_USER) { failed(p, "Sign in to a profile first"); return; } strcpy_s(p.a, "Details"); strcpy_s(p.x, "Guide");
    const DWORD e = readGame(title); if (e) { failed(p, e == ERROR_CANCELLED ? "Stopped" : prof::online(u) ? "The achievements could not be read" : "These achievements are not on this console and Xbox LIVE cannot be reached"); sys::logf("profile: achievements %08x\n", e); return; } strcpy_s(p.note, "No achievements");
    for (int i = 0; i < listCount; i++)
    {
        const prof::Achievement& a = list[i]; const int r = rank(a); char d[160], w[40]; if (!r) { unlocked(a, w, sizeof w); sprintf_s(d, "%u G, %s", a.cred, w); } else if (r == 1) sprintf_s(d, "%u G, %s", a.cred, a.todo); else sprintf_s(d, "%u G", a.cred);
        go(p, r == 2 ? "Secret achievement" : a.name, ACHIEVEMENT, d, (ULONGLONG)title << 32 | a.id)->image = r ? -1 : prof::picture(prof::TILE_ACHIEVEMENT, title, a.image, u);
    }
    for (int i = 0; i < gameCount; i++) if (games[i].title == title && (int)games[i].possible > listCount) { char d[64]; sprintf_s(d, "%u more need Xbox LIVE", games[i].possible - listCount); p.add(d)->flags = DIM; }
}
static void achievement(Page& p)
{
    const DWORD title = (DWORD)(p.data >> 32), id = (DWORD)p.data; if (prof::user == prof::NO_USER) { failed(p, "Sign in to a profile first"); return; } if (listTitle != title || listOwner != prof::xuidOf(prof::user, 1)) readGame(title); strcpy_s(p.a, "Show in guide");
    for (int i = 0; i < listCount; i++) if (list[i].id == id)
    {
        const prof::Achievement& a = list[i]; const int r = rank(a); char d[40]; if (!r) unlocked(a, d, sizeof d); else strcpy_s(d, "Locked"); Row* h = p.add(r == 2 ? "Secret achievement" : a.name, "%u G, %s", a.cred, d); if (!r) h->image = prof::picture(prof::TILE_ACHIEVEMENT, title, a.image, prof::user);
        text(p, r == 2 ? "Keep playing to find out what it is." : r ? a.todo : a.done); return;
    }
    failed(p, "This achievement could not be read");
}

static const char* presence(const XONLINE_FRIEND& f, char* d, int cap)
{
    const DWORD s = f.dwFriendState; char t[64] = "", n[64]; if (s & XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST) strcpy_s(t, "Wants to be your friend"); else if (s & XONLINE_FRIENDSTATE_FLAG_SENTREQUEST) strcpy_s(t, "Request sent");
    else if (!(s & XONLINE_FRIENDSTATE_FLAG_ONLINE)) strcpy_s(t, "Offline");
    else { WCHAR w[MAX_RICHPRESENCE_SIZE + 1]; memcpy(w, f.wszRichPresence, sizeof f.wszRichPresence); w[MAX_RICHPRESENCE_SIZE] = 0; for (WCHAR* c = w; *c; c++) if (*c == '\n' || *c == '\r') *c = ' '; prof::narrow(t, 64, w); if (!*t) { if (prof::titleName(f.dwTitleID, n, 64)) strcpy_s(t, n); else strcpy_s(t, "Online"); } if (XOnlineIsUserAway(s)) sprintf_s(d, cap, "Away, %s", t); else if (XOnlineIsUserBusy(s)) sprintf_s(d, cap, "Busy, %s", t); else strcpy_s(d, cap, t); return d; }
    strcpy_s(d, cap, t); return d;
}
static int group(const XONLINE_FRIEND& f) { const DWORD s = f.dwFriendState; return s & XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST ? 0 : s & XONLINE_FRIENDSTATE_FLAG_SENTREQUEST ? 3 : s & XONLINE_FRIENDSTATE_FLAG_ONLINE ? 1 : 2; }
static int byFriend(const void* a, const void* b) { const XONLINE_FRIEND &x = *(const XONLINE_FRIEND*)a, &y = *(const XONLINE_FRIEND*)b; const int g = group(x) - group(y); return g ? g : _stricmp(x.szGamertag, y.szGamertag); }
static void friendList(Page& p)
{
    strcpy_s(p.title, "Friends"); if (!live(p)) return; strcpy_s(p.a, "Open"); strcpy_s(p.x, "Add friend"); strcpy_s(p.note, "No friends yet"); int n; const DWORD e = prof::friends(prof::user, pals, n); if (e) { failedLive(p, e); return; }
    qsort(pals, n, sizeof *pals, byFriend);
    { static XUID x[100]; for (int i = 0; i < n; i++) x[i] = pals[i].xuid; prof::prepare(prof::user, x, n); } static const char* heads[] = { "Requests", "Online", "Offline", "Waiting for an answer" }; int g = -1;
    for (int i = 0; i < n; i++) { const XONLINE_FRIEND& f = pals[i]; if (group(f) != g) { g = group(f); p.add(heads[g])->flags = HEADER; } char d[80]; go(p, f.szGamertag, FRIEND, presence(f, d, sizeof d), f.xuid)->image = prof::friendPicture(f.xuid, prof::user); }
}
static void friendPage(Page& p)
{
    if (!live(p)) return; strcpy_s(p.a, "Open"); int n; const DWORD e = prof::friends(prof::user, pals, n); if (e) { failedLive(p, e); return; }
    for (int i = 0; i < n; i++) if (pals[i].xuid == p.data)
    {
        const XONLINE_FRIEND& f = pals[i]; const DWORD s = f.dwFriendState; char d[80]; act(p, "Gamer card", GAMERCARD, presence(f, d, sizeof d), f.xuid)->image = prof::friendPicture(f.xuid, prof::user);
        if (s & XONLINE_FRIENDSTATE_FLAG_RECEIVEDREQUEST) { act(p, "Answer the request", ANSWER, "", f.xuid); return; } if (s & XONLINE_FRIENDSTATE_FLAG_SENTREQUEST) return;
        act(p, "Send a message", WRITE, "", f.xuid); if (s & XONLINE_FRIENDSTATE_FLAG_ONLINE) { if (s & (XONLINE_FRIENDSTATE_FLAG_JOINABLE | XONLINE_FRIENDSTATE_FLAG_JOINABLE_FRIENDS_ONLY)) act(p, "Join game", JOIN_GAME, "Can be joined now", f.xuid); act(p, "Invite to party", INVITE_PARTY, "", f.xuid); } act(p, "Compare games", COMPARE, "", f.xuid); return;
    }
    failed(p, "No longer on your friends list");
}

static void messageList(Page& p)
{
    strcpy_s(p.title, "Messages"); if (!live(p)) return; strcpy_s(p.a, "Open"); strcpy_s(p.x, "New message"); DWORD n; const DWORD e = prof::messages(prof::user, mail, n);
#ifdef TEST_PROFILE
    sys::logf("MESSAGES %08x %u\n", e, n);
#endif
    if (e) { act(p, "Open messages", OPEN_MESSAGES, e == prof::STILL_LOADING ? "The list is still loading" : "The list could not be read here"); return; } strcpy_s(p.note, "No messages");
    for (DWORD i = 0; i < n; i++) { const prof::Message& m = mail[i]; char who[16] = "", what[40], when[24], d[96]; memcpy(who, m.sender, 15); prof::narrow(what, 20, m.subject); prof::date(m.sent, when, sizeof when); sprintf_s(d, "%s%s%s%s", m.read() ? "" : "New, ", when, *what ? ", " : "", what); act(p, *who ? who : "Xbox LIVE", OPEN_MESSAGES, d)->image = prof::friendPicture(m.from, prof::user); }
}
static void partyPage(Page& p)
{
    strcpy_s(p.title, "Party"); if (!live(p)) return; strcpy_s(p.a, "Open"); static XPARTY_USER_LIST l; const HRESULT h = prof::party(l); if (h < 0 && h != XPARTY_E_NOT_IN_PARTY) { failedLive(p, h); return; }
    if (h == XPARTY_E_NOT_IN_PARTY || !l.dwUserCount) { act(p, "Start a party", PARTY_INVITE, "Not in a party"); return; }
    act(p, "Party screen", PARTY_SCREEN); act(p, "Invite players", PARTY_INVITE); act(p, "Leave party", PARTY_LEAVE); p.add("Players")->flags = HEADER;
    for (DWORD i = 0; i < min(l.dwUserCount, (DWORD)XPARTY_MAX_USERS); i++) { const XPARTY_USER_INFO& u = l.Users[i]; char n[64]; if (!prof::titleName(u.dwTitleId, n, 64)) n[0] = 0; if (u.dwFlags & XPARTY_USER_ISTALKING) strcpy_s(n, "Talking"); act(p, u.GamerTag, GAMERCARD, n, u.Xuid)->image = prof::friendPicture(u.Xuid, prof::user); }
}
static void playerList(Page& p)
{
    strcpy_s(p.title, "Recent players"); if (!live(p)) return; strcpy_s(p.a, "Gamer card"); strcpy_s(p.x, "Guide"); strcpy_s(p.note, "Nobody yet"); static prof::Player l[50]; int n; const DWORD e = prof::players(prof::user, l, 50, n); if (e) { failedLive(p, e); return; }
#ifdef TEST_PROFILE
    sys::logf("PLAYERS %d\n", n);
#endif
    for (int i = 0; i < n; i++) { char who[17] = "", g[64]; memcpy(who, l[i].name, 16); if (!prof::titleName(l[i].title, g, 64)) g[0] = 0; act(p, *who ? who : "Unknown player", GAMERCARD, g, l[i].xuid)->image = prof::friendPicture(l[i].xuid, prof::user); }
}
static void profileList(Page& p)
{
    strcpy_s(p.title, "Switch profile"); strcpy_s(p.a, "Sign in"); strcpy_s(p.x, "New profile"); strcpy_s(p.note, "No profiles on this console"); const int n = prof::profiles(disk, 64); if (n < 0) { failed(p, "The profiles could not be read"); return; }
    for (int i = 0; i < n; i++)
    {
        DWORD at = 4; for (DWORD u = 0; u < 4; u++) if (prof::in(u) && prof::xuidOf(u, 1) == disk[i].xuid) at = u; char t[32]; prof::narrow(t, 17, disk[i].gamertag); char d[64]; strcpy_s(d, disk[i].online ? "Xbox LIVE profile" : "Local profile"); if (at < 4) sprintf_s(d, "Signed in on controller %u", at + 1);
        Row* r = act(p, t, at < 4 ? SIGN_OUT : SIGN_IN, d, at); r->image = prof::gamerPicture(disk[i].xuid, at == prof::user ? pictureSalt : 0);
    }
}

#ifdef TEST_PROFILE                                                                     // the pages below the ones TEST_DUMP reaches: two games, one achievement each
static void fill(Page& p);
static void again()                                                                       // 20 s later: do refused pictures arrive, does the count of pictures grow
{
    static Page* q; q = shell::newPage(); for (int r = 0; r < 12; r++) { Sleep(2000); stamp(); Page k; ZeroMemory(&k, sizeof k); k.tab = 3; k.depth = 1; k.kind = r & 1 ? PLAYERS : FRIENDS; shell::fillPage(*q, k); int c = 0; for (int j = 0; j < q->count; j++) c += q->rows[j].image >= 0; sys::logf("AGAIN %s %d rows %d pictures\n", q->title, q->count, c); }
}
static void deeper()
{
    static Page* q; if (q) return; q = shell::newPage(); int left = 2;
    for (int i = 0; i < gameCount && left; i++) { if (!games[i].possible || !games[i].earned) continue; left--; Page k; ZeroMemory(&k, sizeof k); k.tab = 3; k.depth = 2; k.kind = GAME; k.data = games[i].title; DWORD t = GetTickCount(); shell::fillPage(*q, k); sys::logf("    GAME %08x: %d rows, state %d, %s (%u ms), title says %u\n", games[i].title, q->count, q->state, q->note, GetTickCount() - t, games[i].possible);
        for (int j = 0; j < q->count; j++) if (j < 4 || j > q->count - 4) sys::logf("      %s | %s | flags %x image %d\n", q->rows[j].name, q->rows[j].detail, q->rows[j].flags, q->rows[j].image);
        if (!q->count) continue; k.kind = ACHIEVEMENT; k.data = q->rows[0].data; shell::fillPage(*q, k); for (int j = 0; j < q->count; j++) sys::logf("        %s | %s | image %d\n", q->rows[j].name, q->rows[j].detail, q->rows[j].image); }
}
#endif
static void fill(Page& p)
{
    prof::look(); prof::beginPictures();
    switch (p.kind) { case TOP: top(p); break; case CARD: card(p); break; case GAMES: gameList(p); break; case GAME: game(p); break; case ACHIEVEMENT: achievement(p); break; case FRIENDS: friendList(p); break; case FRIEND: friendPage(p); break; case MESSAGES: messageList(p); break; case PARTY: partyPage(p); break; case PLAYERS: playerList(p); break; case PROFILES: profileList(p); break; }
#ifdef TEST_PROFILE
    if (p.kind == PROFILES) { deeper(); static bool once; if (!once) { once = true; again(); } }
#endif
}

// ---- actions. Screens belong to the console; the page fills again when they close (XN_SYS_UI).
static Result shown(DWORD e) { if (e) { sys::logf("profile: screen refused %08x\n", e); shell::toast(e == ERROR_ACCESS_DENIED || e == ERROR_NOT_LOGGED_ON ? "Not available right now. It may need Xbox LIVE." : "The console did not open that screen"); } return shell::STAY; }
static Result signIn(DWORD flags) { XAM_PROC(702, DWORD, (DWORD user, DWORD panes, DWORD flags), show); return shown(show ? show(prof::hand(), 1, flags) : XShowSigninUI(1, flags)); }
static Result signOut(DWORD u)                                                           // the dashboard's own way: the profiles to sign out, by controller, with flag 8
{
    char n[16] = "", t[96]; XUserGetName(u, n, 16); sprintf_s(t, "Sign out %s?", n); if (!shell::ask(t, "Sign out")) return shell::STAY; XAM_PROC(523, HRESULT, (XUID* users, DWORD flags, XOVERLAPPED* o), logon); if (!logon) return shown(ERROR_NOT_SUPPORTED);
    XUID x[4] = { 0, 0, 0, 0 }; x[u] = prof::xuidOf(u, 1); XOVERLAPPED o; ZeroMemory(&o, sizeof o); const HRESULT h = logon(x, 8, &o); if (h < 0 && h != E_PENDING) { shell::toast("Could not sign out"); return shell::STAY; } prof::finish(o, 15000, NULL, "Signing out"); return shell::REFRESH;
}
#define SCREEN(ordinal, args, values) { XAM_PROC(ordinal, DWORD, args, show); return shown(show ? show values : ERROR_NOT_SUPPORTED); }
static Result press(const Page& p, int row, WORD button)
{
    prof::look(); const DWORD u = prof::user; const Row* r = row >= 0 ? &p.rows[row] : NULL; const XUID x = r ? r->data : 0;
    if (button == XINPUT_GAMEPAD_Y) return *p.y ? signIn(0x20000) : shell::STAY;
    if (button == XINPUT_GAMEPAD_X)
    {
        if (!*p.x) return shell::STAY; if (p.kind == PROFILES) SCREEN(719, (DWORD, DWORD), (prof::hand(), 5)); if (u == prof::NO_USER) return shell::STAY;
        if (p.kind == GAMES) SCREEN(720, (DWORD, XUID), (u, 0)); if (p.kind == GAME) SCREEN(709, (DWORD, DWORD), (u, (DWORD)p.data)); if (p.kind == FRIENDS) SCREEN(718, (DWORD, XUID), (u, 0)); if (p.kind == PLAYERS) SCREEN(712, (DWORD), (u)); if (p.kind == MESSAGES) SCREEN(716, (DWORD, const XUID*, DWORD, const WCHAR*), (u, NULL, 0, NULL)); return shell::STAY;
    }
    if (p.kind == ACHIEVEMENT && u < 4) SCREEN(709, (DWORD, DWORD), (u, (DWORD)(p.data >> 32)));
    if (!r) return shell::STAY; if (r->id == SIGN_IN) return signIn(0); if (r->id == CREATE) SCREEN(719, (DWORD, DWORD), (prof::hand(), 5)); if (r->id == SIGN_OUT) { const DWORD k = p.kind == PROFILES ? (DWORD)r->data : u; return k < 4 && prof::in(k) ? signOut(k) : shell::REFRESH; }
    if (u == prof::NO_USER) return shell::REFRESH;
    switch (r->id)
    {
    case GAMERCARD: SCREEN(725, (DWORD, XUID, DWORD), (u, x ? x : prof::online(u) ? prof::xuidOf(u, 2) : prof::xuidOf(u, 1), 0));
    case JOIN_LIVE: SCREEN(719, (DWORD, DWORD), (u, 11));
    case CONNECT: return signIn(0x20000);
    case AVATAR: { XAM_PROC(2011, DWORD, (DWORD, DWORD, const WCHAR*), open); if (!open || open(u, 0, NULL)) { shell::toast("The avatar editor is not on this console"); return shell::STAY; } return shell::AWAY; }
    case EDIT: SCREEN(956, (DWORD), (u));
    case AUTO: { const XUID me = prof::xuidOf(u, 1); const bool on = signin::who != me; if (!me || !signin::choose(on ? me : 0)) shell::toast("That could not be saved"); else if (on && signin::consoleOwn()) shell::toast("Now switch off the console's own automatic sign-in, or the start stays slow"); return shell::REFRESH; }
    case OPTIONS: SCREEN(1261, (DWORD), (u));
    case OPEN_MESSAGES: SCREEN(704, (DWORD), (u));
    case PARTY_SCREEN: SCREEN(773, (DWORD), (u));
    case PARTY_INVITE: SCREEN(774, (DWORD), (u));
    case PARTY_LEAVE: { if (!shell::ask("Leave the party?", "Leave")) return shell::STAY; XAM_PROC(2813, HRESULT, (void), leave); if (!leave || leave() < 0) shell::toast("Could not leave the party"); return shell::REFRESH; }
    case WRITE: SCREEN(716, (DWORD, const XUID*, DWORD, const WCHAR*), (u, &x, 1, NULL));
    case COMPARE: SCREEN(720, (DWORD, XUID), (u, x));
    case JOIN_GAME: SCREEN(769, (DWORD, XUID), (u, x));
    case ANSWER: SCREEN(718, (DWORD, XUID), (u, x));
    case INVITE_PARTY: { char t[96]; sprintf_s(t, "Invite %s to your party?", p.title); if (!shell::ask(t, "Invite")) return shell::STAY; XAM_PROC(2837, HRESULT, (DWORD, XUID, const WCHAR*), send); if (!send || send(u, x, L"") < 0) shell::toast("The invitation was not sent"); else shell::toast("Invitation sent"); return shell::STAY; }
    }
    return shell::STAY;
}
static const shell::Tab tab = { load, fill, press, NULL, stamp };
}
