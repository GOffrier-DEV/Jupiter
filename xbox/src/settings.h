// Jupiter's own settings, kept in settings.ini next to the program. Any module may read settings::now at any time; only the worker writes, apart from the volume of the music, which the dial of the player turns.
// The file is written as settings.tmp first and then put in place, so losing power leaves the old or the new one, never half of one.
#pragma once
namespace settings
{
struct Values
{
    int volume;                                                                         // 0..10
    int duck, horror, blur, fahrenheit, timing;                                         // 0 or 1: quieter under the user's music, the rare events, jump motion blur, degrees F, timing bar
    int shake, dust;                                                                    // 0 off, 1 low, 2 normal: camera shake, dust in the light and lens streaks
    int discord, discordMusic, discordFilms, discordGames, discordCovers;                          // 0 or 1: show on Discord at all, and what of it
    int tab;                                                                            // world shown at the start
    int loud;                                                                           // 0..20: the volume of the music, in steps of 5%
    int skin;                                                                           // 0 Jupiter, 1..3 the blades of the old dashboard, in its three colourings; counts only where their file is, see blades.h
    int style;                                                                          // the colouring last seen in the profile (0..2, chosen in the old Guide), 3: none seen yet; see theme.h
};
static const Values kDefault = { 10, 1, 1, 1, 0, 0, 2, 2, 0, 1, 1, 1, 0, 0, 20, 0, 3 };
static Values now = kDefault;
static const DWORD kNoFile = 0xffffffff;                                              // GetFileAttributes: not there
static volatile LONG music;                                                             // 1 while the user's own music plays (set about once a second by tab_system)

static const struct { const char* key; int Values::*at; int low, high; } kKeys[] = {
    { "volume", &Values::volume, 0, 10 }, { "duck", &Values::duck, 0, 1 }, { "horror", &Values::horror, 0, 1 }, { "blur", &Values::blur, 0, 1 }, { "fahrenheit", &Values::fahrenheit, 0, 1 },
    { "timing", &Values::timing, 0, 1 }, { "shake", &Values::shake, 0, 2 }, { "dust", &Values::dust, 0, 2 }, { "tab", &Values::tab, 0, 4 },
    { "discord", &Values::discord, 0, 1 }, { "discord_music", &Values::discordMusic, 0, 1 }, { "discord_films", &Values::discordFilms, 0, 1 }, { "discord_games", &Values::discordGames, 0, 1 }, { "discord_covers", &Values::discordCovers, 0, 1 }, { "music_volume", &Values::loud, 0, 20 }, { "skin", &Values::skin, 0, 3 }, { "guide_style", &Values::style, 0, 3 } };
enum { KEYS = sizeof kKeys / sizeof *kKeys };

// what the scene and the sound multiply with
static float shake() { return now.shake * .5f; }
static float dust() { return now.dust * .5f; }
static float volume() { const float v = now.volume * .1f; return v * v * (now.duck && music ? .35f : 1.0f); }   // squared: the steps sound even

#if defined(TEST_DUMP) || defined(TEST_PAD) || defined(TEST_SYSTEM)                      // test builds never touch the user's file
#define SETTINGS_DIR "game:\\testdata\\"
#else
#define SETTINGS_DIR "game:\\"
#endif

static bool read(const char* path, Values& v)                                            // true only for a whole file; valid lines count either way, the rest stays as it was
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false;
    char s[1024]; DWORD n = 0; const BOOL ok = ReadFile(h, s, sizeof s - 1, &n, NULL); CloseHandle(h); if (!ok) return false; s[n] = 0; bool whole = false;
    for (char* p = s; *p;)
    {
        char* line = p; while (*p && *p != '\n' && *p != '\r') p++; while (*p == '\n' || *p == '\r') *p++ = 0;
        char* e = strchr(line, '='); if (!e) continue; *e++ = 0; char* end; const long x = strtol(e, &end, 10); if (end == e || *end) continue;
        if (!strcmp(line, "end")) whole = true;
        for (int i = 0; i < KEYS; i++) if (!strcmp(line, kKeys[i].key) && x >= kKeys[i].low && x <= kKeys[i].high) v.*kKeys[i].at = (int)x;
    }
    return whole;
}
static void load()
{
    Values a = kDefault, b = kDefault; if (read(SETTINGS_DIR "settings.ini", a)) now = a; else if (read(SETTINGS_DIR "settings.tmp", b)) now = b; else now = a;
#ifdef TEST_SETTINGS                                                                     // one digit for each value in kKeys order, for example 50010000301110
    { __int64 d = TEST_SETTINGS; for (int i = KEYS; i-- > 0; d /= 10) now.*kKeys[i].at = (int)(d % 10); }
#endif
}
static bool save()
{
    char s[1024]; int n = sprintf_s(s, "Jupiter settings\r\n"); for (int i = 0; i < KEYS; i++) n += sprintf_s(s + n, sizeof s - n, "%s=%d\r\n", kKeys[i].key, now.*kKeys[i].at); n += sprintf_s(s + n, sizeof s - n, "end=1\r\n");
#if defined(TEST_DUMP) || defined(TEST_PAD) || defined(TEST_SYSTEM)
    CreateDirectoryA("game:\\testdata", NULL);
#endif
    HANDLE h = CreateFileA(SETTINGS_DIR "settings.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0; const bool ok = WriteFile(h, s, n, &put, NULL) && put == (DWORD)n && FlushFileBuffers(h); CloseHandle(h); if (!ok) return false;
    DeleteFileA(SETTINGS_DIR "settings.ini"); return MoveFileA(SETTINGS_DIR "settings.tmp", SETTINGS_DIR "settings.ini") != FALSE;      // if this fails load() still finds the .tmp
}
}
