// Family Settings, kept where the console itself looks before it starts a game or a film: read out of the dashboard of 6770 (921BC028 writes, 921BE478 asks for the pass code). Not here: the
// family timer and what a child may do on Xbox LIVE, which is kept by the service.
#pragma once
namespace family
{
using shell::Page; using shell::Row; using change::put; using change::get; using change::USER;
enum Kind { GAME, MOVIE, TV, EXPLICIT, UNRATED, KINDS }; static const WORD kLimit[KINDS] = { 22, 24, 35, 37, 39 }, kSystem[KINDS] = { 25, 26, 36, 38, 40 }; enum { PC_FLAGS = 15, CODE = 23, QUESTION = 27, ANSWER, VERSION = 34, NONE = 63, NO_SYSTEM = 7, ALL = 255 };
enum { ON = 0x80, LIVE = 1, JOIN = 2, HIDE = 4 };
// which kind, which country's system, the value the console compares with, its name
static const struct Rate { BYTE kind, system, value; const char* name; } kRate[] = {
    { GAME, 0, 8, "Mature" }, { GAME, 0, 6, "Teen" }, { GAME, 0, 4, "Everyone 10+" }, { GAME, 0, 2, "Everyone" }, { GAME, 0, 0, "Early Childhood" }, { GAME, 1, 14, "PEGI 18+" },
    { GAME, 1, 13, "PEGI 16+" }, { GAME, 1, 9, "PEGI 12+" }, { GAME, 1, 4, "PEGI 7+" }, { GAME, 1, 0, "PEGI 3+" }, { GAME, 2, 14, "PEGI 18+" }, { GAME, 2, 12, "PEGI 16+" },
    { GAME, 2, 8, "PEGI 12+" }, { GAME, 2, 4, "PEGI 7+" }, { GAME, 2, 0, "PEGI 3+" }, { GAME, 3, 14, "PEGI 18+" }, { GAME, 3, 13, "PEGI 16+" }, { GAME, 3, 9, "PEGI 12+" },
    { GAME, 3, 3, "PEGI 6+" }, { GAME, 3, 1, "PEGI 4+" }, { GAME, 4, 14, "PEGI 18+ / BBFC 18" }, { GAME, 4, 13, "PEGI 16+" }, { GAME, 4, 12, "BBFC 15" }, { GAME, 4, 9, "PEGI 12+ / BBFC 12" },
    { GAME, 4, 5, "BBFC PG" }, { GAME, 4, 4, "PEGI 7+" }, { GAME, 4, 1, "BBFC U" }, { GAME, 4, 0, "PEGI 3+" }, { GAME, 5, 8, "CERO Z" }, { GAME, 5, 6, "CERO D / CERO 18" },
    { GAME, 5, 4, "CERO C / CERO 15" }, { GAME, 5, 2, "CERO B / CERO 12" }, { GAME, 5, 0, "CERO A / CERO All" }, { GAME, 6, 8, "USK No Youth" }, { GAME, 6, 6, "USK 16" }, { GAME, 6, 4, "USK 12" },
    { GAME, 6, 2, "USK 6" }, { GAME, 6, 0, "USK All" }, { GAME, 9, 6, "GRB 18+" }, { GAME, 9, 4, "GRB 15+" }, { GAME, 9, 2, "GRB 12+" }, { GAME, 9, 0, "GRB All" },
    { GAME, 7, 6, "Mature Restricted" }, { GAME, 7, 4, "Recommended for Mature Audiences" }, { GAME, 7, 2, "Parental Guidance Recommended" }, { GAME, 7, 0, "General" }, { GAME, 8, 6, "Mature Restricted" }, { GAME, 8, 4, "Recommended for Mature Audiences" },
    { GAME, 8, 2, "Parental Guidance Recommended" }, { GAME, 8, 0, "General" }, { GAME, 11, 14, "18" }, { GAME, 11, 13, "16" }, { GAME, 11, 10, "13" }, { GAME, 11, 7, "10" },
    { GAME, 11, 6, "PG" }, { GAME, 11, 0, "A" }, { MOVIE, 0, 6, "(R) Restricted" }, { MOVIE, 0, 4, "(PG-13) Parents Strongly Cautioned" }, { MOVIE, 0, 3, "(PG) Parental Guidance Suggested" }, { MOVIE, 0, 1, "(G) General Audiences" },
    { MOVIE, 1, 7, "8" }, { MOVIE, 1, 6, "7" }, { MOVIE, 1, 5, "6" }, { MOVIE, 1, 4, "5" }, { MOVIE, 1, 3, "4" }, { MOVIE, 1, 2, "3" },
    { MOVIE, 1, 1, "2" }, { MOVIE, 1, 0, "1" }, { MOVIE, 2, 60, "R18" }, { MOVIE, 2, 50, "18" }, { MOVIE, 2, 40, "15" }, { MOVIE, 2, 30, "12" },
    { MOVIE, 2, 20, "PG" }, { MOVIE, 2, 10, "U" }, { MOVIE, 2, 0, "Uc" }, { MOVIE, 3, 50, "18" }, { MOVIE, 3, 40, "16" }, { MOVIE, 3, 30, "15A" },
    { MOVIE, 3, 20, "12A" }, { MOVIE, 3, 10, "PG" }, { MOVIE, 3, 0, "G" }, { MOVIE, 4, 30, "18" }, { MOVIE, 4, 20, "16" }, { MOVIE, 4, 10, "12" },
    { MOVIE, 4, 0, "U" }, { MOVIE, 5, 40, "FSK 18" }, { MOVIE, 5, 30, "FSK 16" }, { MOVIE, 5, 20, "FSK 12" }, { MOVIE, 5, 10, "FSK 6" }, { MOVIE, 5, 0, "FSK 0" },
    { MOVIE, 6, 50, "E" }, { MOVIE, 6, 40, "R18+" }, { MOVIE, 6, 30, "MA15+" }, { MOVIE, 6, 20, "M" }, { MOVIE, 6, 10, "PG" }, { MOVIE, 6, 0, "G" },
    { MOVIE, 8, 40, "16" }, { MOVIE, 8, 30, "12" }, { MOVIE, 8, 20, "9" }, { MOVIE, 8, 10, "6" }, { MOVIE, 8, 0, "AL" }, { MOVIE, 9, 60, "18" },
    { MOVIE, 9, 50, "16" }, { MOVIE, 9, 40, "14" }, { MOVIE, 9, 30, "12" }, { MOVIE, 9, 20, "10" }, { MOVIE, 9, 10, "6" }, { MOVIE, 9, 0, "0" },
    { MOVIE, 10, 70, "R" }, { MOVIE, 10, 60, "R18" }, { MOVIE, 10, 50, "M" }, { MOVIE, 10, 40, "R16" }, { MOVIE, 10, 30, "R15" }, { MOVIE, 10, 20, "R13" },
    { MOVIE, 10, 10, "PG" }, { MOVIE, 10, 0, "G" }, { MOVIE, 11, 30, "15" }, { MOVIE, 11, 20, "11" }, { MOVIE, 11, 10, "7" }, { MOVIE, 11, 0, "Btl" },
    { MOVIE, 12, 40, "18" }, { MOVIE, 12, 30, "15" }, { MOVIE, 12, 20, "11" }, { MOVIE, 12, 10, "7" }, { MOVIE, 12, 0, "A" }, { MOVIE, 13, 30, "15" },
    { MOVIE, 13, 20, "11" }, { MOVIE, 13, 10, "7" }, { MOVIE, 13, 0, "A" }, { MOVIE, 14, 60, "K-18" }, { MOVIE, 14, 50, "K-15" }, { MOVIE, 14, 40, "K-13" },
    { MOVIE, 14, 30, "K-11" }, { MOVIE, 14, 20, "K-7" }, { MOVIE, 14, 10, "K-3" }, { MOVIE, 14, 0, "S" }, { MOVIE, 17, 50, "Exempt (E)" }, { MOVIE, 17, 40, "Restricted (R)" },
    { MOVIE, 17, 30, "18A" }, { MOVIE, 17, 20, "14A" }, { MOVIE, 17, 10, "Parental Guidance (PG)" }, { MOVIE, 17, 0, "General (G)" }, { MOVIE, 18, 40, "18" }, { MOVIE, 18, 30, "16" },
    { MOVIE, 18, 20, "13" }, { MOVIE, 18, 10, "7" }, { MOVIE, 18, 0, "All" }, { MOVIE, 19, 20, "VM18" }, { MOVIE, 19, 10, "VM14" }, { MOVIE, 19, 0, "T" },
    { TV, 0, 12, "(TV-MA) Mature Audience Only" }, { TV, 0, 10, "(TV-14) Parents Strongly Cautioned" }, { TV, 0, 8, "(TV-PG) Parental Guidance Suggested" }, { TV, 0, 6, "(TV-G) General Audiences" },
};
static const BYTE kOf[][6] = {                                                           // country, then the systems for games, films, television, explicit and unrated video; 63 and 7: none in that country
    { 6, 7, 6, 7, 7, 0 }, { 5, 1, 9, 7, 7, 0 }, { 8, 1, 7, 7, 7, 7 }, { 13, 63, 7, 7, 7, 7 }, { 16, 0, 17, 7, 7, 0 }, { 21, 0, 7, 7, 7, 7 }, { 25, 1, 13, 7, 7, 0 }, { 32, 2, 14, 7, 7, 0 },
    { 34, 1, 4, 7, 7, 0 }, { 39, 63, 7, 7, 7, 7 }, { 24, 6, 5, 7, 7, 0 }, { 37, 1, 7, 7, 7, 7 }, { 44, 4, 3, 7, 7, 0 }, { 50, 1, 19, 7, 7, 0 }, { 53, 5, 1, 7, 7, 0 }, { 56, 63, 7, 7, 7, 7 },
    { 62, 1, 7, 7, 7, 7 }, { 71, 0, 7, 7, 7, 7 }, { 74, 1, 8, 7, 7, 0 }, { 76, 8, 10, 7, 7, 0 }, { 75, 1, 12, 7, 7, 0 }, { 84, 3, 7, 7, 7, 7 }, { 91, 63, 7, 7, 7, 7 }, { 31, 1, 18, 7, 7, 0 },
    { 90, 1, 11, 7, 7, 0 }, { 18, 1, 7, 7, 7, 7 }, { 101, 63, 7, 7, 7, 7 }, { 35, 4, 2, 7, 7, 0 }, { 103, 0, 0, 0, 0, 0 }, { 19, 63, 7, 7, 7, 7 }, { 13, 63, 7, 7, 7, 7 }, { 46, 63, 7, 7, 7, 7 },
    { 109, 11, 7, 7, 7, 7 }, { 82, 1, 7, 7, 7, 7 }, { 42, 1, 7, 7, 7, 7 }, { 23, 1, 7, 7, 7, 7 }, { 93, 1, 7, 7, 7, 7 }, { 20, 63, 7, 7, 7, 7 }, { 88, 63, 7, 7, 7, 7 },
};
static const char* const kName[KINDS] = { "Game Ratings", "Movie Ratings", "TV Ratings", "Explicit Video", "Unrated Video" }; static const char* const kQuestion[] = { "Favorite fictional character?", "Favorite person from history?", "Favorite childhood book or story?", "Favorite movie?", "Favorite food?" };
static DWORD number(WORD s, DWORD none) { DWORD v; return get(USER, s, &v, 4) ? v : none; }
static bool set(WORD s, DWORD v) { return put(USER, s, &v, 4); }
static BYTE flags() { BYTE b = 0; get(USER, PC_FLAGS, &b, 1); return b; }
static bool on() { return (flags() & ON) != 0; }
static BYTE system(int kind) { if (on()) return (BYTE)number(kSystem[kind], NONE); BYTE c = 0; get(USER, change::COUNTRY, &c, 1); for (int i = 0; i < sizeof kOf / sizeof *kOf; i++) if (kOf[i][0] == c) return kOf[i][1 + kind]; return kind == GAME ? NONE : NO_SYSTEM; }
static bool rated(int kind) { return system(kind) != (kind == GAME ? NONE : NO_SYSTEM) && (kind >= EXPLICIT || kind != TV || !system(kind)); }
static DWORD limit(int kind) { return on() ? number(kLimit[kind], ALL) : ALL; }
static const char* value(int kind)
{
    if (kind < EXPLICIT && !rated(kind)) return "Not enforced in your locale"; const DWORD v = limit(kind); if (kind >= EXPLICIT) return v ? "Allowed" : "Blocked"; if (v == ALL) return kind == GAME ? "Allow All Games" : kind == MOVIE ? "Allow All Movies" : "Allow All Rated TV Shows";
    const BYTE s = system(kind); for (int i = 0; i < sizeof kRate / sizeof *kRate; i++) if (kRate[i].kind == kind && kRate[i].system == s && kRate[i].value == v) return kRate[i].name; return "";
}

// ---- the pass code: four buttons, asked for by the console's own box
static bool unlocked; static DWORD lastSeen;
static bool box(const char* title, const char* text, BYTE (&code)[4], bool twice)
{
    static WCHAR t[64], d[256]; sys::widen(t, 64, title); sys::widen(d, 256, text); MESSAGEBOX_RESULT r; ZeroMemory(&r, sizeof r); XOVERLAPPED o; ZeroMemory(&o, sizeof o); const DWORD e = XShowMessageBoxUI(XUSER_INDEX_ANY, t, d, 0, NULL, 0, twice ? XMB_VERIFYPASSCODEMODE : XMB_PASSCODEMODE, &r, &o);
    if (e != ERROR_IO_PENDING || !shell::wait(o, INFINITE)) { sys::logf("FAMILY pass code box: %u\n", e); return false; } static const struct { WORD key; BYTE is; } k[] = { { 0x5802, 1 }, { 0x5803, 2 }, { 0x5812, 3 }, { 0x5813, 4 }, { 0x5810, 5 }, { 0x5811, 6 }, { 0x5806, 9 }, { 0x5807, 10 }, { 0x5805, 11 }, { 0x5804, 12 } };   // X Y left right up down, triggers, shoulders
    for (int i = 0; i < 4; i++) { code[i] = 0; for (int n = 0; n < 10; n++) if (k[n].key == r.rgwPasscode[i]) code[i] = k[n].is; if (!code[i]) return false; } return true;
}
static bool unlock()
{
    DWORD code = number(CODE, 0); if (!on() || !code) return true; if (unlocked && GetTickCount() - lastSeen < 120000) { lastSeen = GetTickCount(); return true; } unlocked = false;
    for (int go = 0; go < 5; go++)
    {
        BYTE c[4]; if (!box("Enter Pass Code", "Use Y, X, triggers, bumpers, and directional pad to enter your 4-button pass code.", c, false)) return false; if (!memcmp(c, &code, 4)) { unlocked = true; lastSeen = GetTickCount(); return true; }
        WCHAR a[17] = { 0 }; BYTE q = 0; get(USER, ANSWER, a, 32); get(USER, QUESTION, &q, 1); if (!shell::ask(a[0] ? "The pass code is wrong. Try again, or answer your question to clear it?" : "The pass code is wrong.", "Try again", a[0] ? "My question" : "Cancel"))
        {
            if (!a[0] || q > 4) return false; char say[64], is[64]; if (!shell::keyboard(XUSER_INDEX_ANY, kQuestion[q], "", say, 17)) return false; sys::narrow(is, sizeof is, a); if (_stricmp(say, is)) { shell::toast("That is not the answer"); return false; } const DWORD none = 0; put(USER, CODE, &none, 4); unlocked = true; lastSeen = GetTickCount(); shell::toast("The pass code is cleared. Set a new one"); return true;
        }
    } return false;
}
static bool newCode()                                                                    // twice, then a question for the day it is forgotten
{
    BYTE a[4], b[4]; if (!box("Create Pass Code", "Create a 4-button pass code with Y, X, triggers, bumpers, and directional pad.", a, false) || !box("Verify Pass Code", "Please enter your pass code again.", b, false)) return false; if (memcmp(a, b, 4)) { shell::toast("The two pass codes are not the same"); return false; }
    if (!put(USER, CODE, a, 4)) return false; unlocked = true; lastSeen = GetTickCount(); return true;
}
static bool turnOn()                                                                     // before the first change: everything allowed, the systems of this country
{
    if (on()) return true; if (!shell::ask("Family Settings need a pass code. You are asked for it whenever something here is to be changed.", "Create Pass Code")) return false; BYTE s[KINDS]; for (int i = 0; i < KINDS; i++) s[i] = system(i); if (!newCode()) return false;
    bool ok = set(VERSION, 1); for (int i = 0; i < KINDS && ok; i++) ok = set(kLimit[i], ALL) && set(kSystem[i], s[i]); const BYTE f = (flags() & 0x78) | ON | LIVE | JOIN; return ok && put(USER, PC_FLAGS, &f, 1);
}
static bool turnOff()
{
    const DWORD none = 0; WCHAR a[16] = { 0 }; BYTE q = 0, f = (flags() & 0x78) | LIVE | JOIN; bool ok = put(USER, PC_FLAGS, &f, 1) && put(USER, CODE, &none, 4) && put(USER, ANSWER, a, 32) && put(USER, QUESTION, &q, 1); for (int i = 0; i < KINDS && ok; i++) ok = set(kLimit[i], ALL); unlocked = false; return ok;
}

// ---- pages
enum { MENU = 500, VIDEO, ASKING, ALIVE, JOINING, CONTENT, FIRST, LAST = FIRST + KINDS };
static Row* link(Page& p, const char* name, DWORD kind, const char* detail) { Row* r = p.add(name, "%s", detail); r->id = kind; r->flags = shell::PAGE; return r; }
static void option(Page& p, const char* name, DWORD id, bool now) { if (now) p.start = (short)p.count; Row* r = p.add(name, now ? "Current setting" : ""); r->id = id; r->data = now; }
static const char* now(DWORD kind) { const BYTE f = flags(); const bool is = on(); return kind >= FIRST && kind < LAST ? value(kind - FIRST) : kind == ALIVE ? !is || f & LIVE ? "Allowed" : "Blocked" : kind == JOINING ? !is || f & JOIN ? "Allowed" : "Blocked" : kind == CONTENT ? is && f & HIDE ? "Hide Restricted Content" : "Show All Content" : ""; }
static bool fill(Page& p)
{
    if (p.kind < MENU || p.kind >= LAST) return false; strcpy_s(p.a, "Select"); lastSeen = unlocked ? GetTickCount() : 0;
    switch (p.kind)
    {
    case MENU:
        strcpy_s(p.title, "Family Settings"); link(p, kName[GAME], FIRST + GAME, value(GAME)); link(p, "Video Ratings", VIDEO, value(MOVIE)); link(p, "Access to Xbox LIVE", ALIVE, now(ALIVE)); link(p, "Xbox LIVE Membership Creation", JOINING, now(JOINING)); link(p, "Marketplace and Inside Xbox", CONTENT, now(CONTENT));
        p.add("Set Pass Code", number(CODE, 0) ? "The pass code has been set" : "Not set")->id = 1; link(p, "Pass Code Reset Question", ASKING, ""); if (on()) p.add("Turn Off Family Settings", "Everything is allowed again")->id = 2; return true;
    case VIDEO: strcpy_s(p.title, "Video Ratings"); for (int i = MOVIE; i < KINDS; i++) link(p, kName[i], FIRST + i, value(i)); return true;
    case ASKING: { strcpy_s(p.title, "Pass Code Reset Question"); strcpy_s(p.tip, "The answer clears a pass code you have forgotten."); BYTE q = 0; get(USER, QUESTION, &q, 1); for (int i = 0; i < 5; i++) option(p, kQuestion[i], 100 + i, i == q); return true; }
    case ALIVE: case JOINING: { const bool yes = now(p.kind)[0] == 'A'; strcpy_s(p.title, p.kind == ALIVE ? "Access to Xbox LIVE" : "Xbox LIVE Membership Creation"); option(p, "Blocked", 100, !yes); option(p, "Allowed", 101, yes); return true; }
    case CONTENT: { const bool hide = now(CONTENT)[0] == 'H'; strcpy_s(p.title, "Marketplace and Inside Xbox"); option(p, "Hide Restricted Content", 101, hide); option(p, "Show All Content", 100, !hide); return true; }
    }
    const int k = p.kind - FIRST; strcpy_s(p.title, kName[k]); const DWORD v = limit(k); if (k >= EXPLICIT) { option(p, "Blocked", 1000, !v); option(p, "Allowed", 1000 + ALL, v != 0); return true; }
    if (!rated(k)) { strcpy_s(p.note, k == GAME ? "Game ratings are not enforced in your locale." : k == MOVIE ? "Movie ratings are not enforced in your locale." : "TV ratings are not enforced in your locale."); return true; }
    strcpy_s(p.tip, "Only what has the selected rating or a lower one can be played."); option(p, k == GAME ? "Allow All Games" : k == MOVIE ? "Allow All Movies" : "Allow All Rated TV Shows", 1000 + ALL, v == ALL); const BYTE s = system(k); for (int i = 0; i < sizeof kRate / sizeof *kRate; i++) if (kRate[i].kind == k && kRate[i].system == s) option(p, kRate[i].name, 1000 + kRate[i].value, v == kRate[i].value); return true;
}
static bool act(const Page& p, int row, WORD button, shell::Result& r)
{
    if (p.kind < MENU || p.kind >= LAST) return false; r = shell::STAY; if (row < 0 || button != XINPUT_GAMEPAD_A) return true; const DWORD id = p.rows[row].id; if (!unlock()) return true; bool ok = true;
    if (p.kind == MENU) { if (id == 1) { if (!on() ? !turnOn() : !newCode()) return true; shell::toast("The pass code is set"); } else if (id == 2) { if (!shell::ask("Turn off Family Settings? Everything is allowed again and the pass code is forgotten.", "Turn off")) return true; ok = turnOff(); } r = shell::REFRESH; if (!ok) shell::toast("The console did not take this setting"); return true; }
    if (p.rows[row].data && p.kind != ASKING) { r = shell::BACK; return true; } if (!turnOn()) return true;
    if (p.kind == ASKING) { char s[64]; if (!shell::keyboard(XUSER_INDEX_ANY, "Pass Code Answer", "", s, 16) || !s[0]) return true; WCHAR a[16] = { 0 }; sys::widen(a, 16, s); const BYTE q = (BYTE)(id - 100); ok = put(USER, QUESTION, &q, 1) && put(USER, ANSWER, a, 32); }
    else if (p.kind >= FIRST) ok = set(kLimit[p.kind - FIRST], id - 1000); else { const BYTE bit = p.kind == ALIVE ? LIVE : p.kind == JOINING ? JOIN : HIDE, f = flags() & ~bit | (id == 101 ? bit : 0); ok = put(USER, PC_FLAGS, &f, 1); }
    if (!ok) shell::toast("The console did not take this setting"); r = shell::BACK; return true;
}
}
