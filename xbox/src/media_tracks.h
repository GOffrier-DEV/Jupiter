// Which sound track and which subtitles a film begins with. What the user chooses by hand is kept in media.txt: for this film the very tracks, and for all others the language.
// The newest word of the user counts: a choice by hand goes above the plugin's setting "subtitles", and changing that setting forgets the language of the subtitles, but not what was chosen in single films.
// A commentary, or a track without a language, is kept for its own film only. Nothing kept, or nothing that fits: the film's own first tracks, as the plugin proposes them.
#pragma once
namespace media_tracks
{
enum { SOUND, TEXT, FILMS = 256, UNTOUCHED = -2, NONE = -1 };
struct Chosen { DWORD film; int track[2]; };                                             // the newest last, the oldest falls out
static Chosen chosen[FILMS]; static int films; static char language[2][16]; static bool forced, off; static CRITICAL_SECTION lock; static volatile LONG unsaved;   // off: no subtitles. The lock is held for a few instructions only
static const char* languageOf(const char* c)                                             // the codes of ISO 639, both kinds; what is not here is shown as it is
{
    static const char* const k[] = { "eng en English", "ger de German", "deu de German", "fre fr French", "fra fr French", "spa es Spanish", "ita it Italian", "por pt Portuguese", "dut nl Dutch", "nld nl Dutch", "swe sv Swedish", "nor no Norwegian", "nob nb Norwegian", "dan da Danish", "fin fi Finnish", "ice is Icelandic", "isl is Icelandic", "pol pl Polish", "cze cs Czech", "ces cs Czech", "slo sk Slovak", "slk sk Slovak", "slv sl Slovenian", "hrv hr Croatian", "srp sr Serbian", "bos bs Bosnian", "mac mk Macedonian", "mkd mk Macedonian", "bul bg Bulgarian", "rum ro Romanian", "ron ro Romanian", "hun hu Hungarian", "gre el Greek", "ell el Greek", "tur tr Turkish", "rus ru Russian", "ukr uk Ukrainian", "est et Estonian", "lav lv Latvian", "lit lt Lithuanian", "alb sq Albanian", "sqi sq Albanian", "ara ar Arabic", "heb he Hebrew", "per fa Persian", "fas fa Persian", "hin hi Hindi", "ben bn Bengali", "tam ta Tamil", "tel te Telugu", "urd ur Urdu", "chi zh Chinese", "zho zh Chinese", "jpn ja Japanese", "kor ko Korean", "tha th Thai", "vie vi Vietnamese", "ind id Indonesian", "may ms Malay", "msa ms Malay", "cat ca Catalan", "baq eu Basque", "eus eu Basque", "glg gl Galician", "gle ga Irish", "wel cy Welsh", "cym cy Welsh", "lat la Latin", "mul -- Several languages", "zxx -- No language" };
    if (!c[0] || !_stricmp(c, "und")) return "Unknown language"; const size_t n = strcspn(c, "-_"); for (int i = 0; i < sizeof k / sizeof *k; i++) if (n == 3 && !_strnicmp(c, k[i], 3) || n == 2 && !_strnicmp(c, k[i] + 4, 2)) return k[i] + 7; return c;
}
static const char* known(const char* c) { return c[0] && _stricmp(c, "und") && _stricmp(c, "mul") && _stricmp(c, "zxx") ? languageOf(c) : NULL; }
static bool talk(const JupiterFilmTrack& t) { if (t.comment) return true; char s[sizeof t.title]; strcpy_s(s, t.title); _strlwr_s(s); return strstr(s, "comment") || strstr(s, "kommentar"); }   // people who talk about the film
static void remember(DWORD film, int kind, int n, const JupiterFilmTrack* t)             // drawing thread. n -1: no subtitles
{
    EnterCriticalSection(&lock); Chosen c = { film, { UNTOUCHED, UNTOUCHED } }; int m = 0; for (int i = 0; i < films; i++) if (chosen[i].film == film) c = chosen[i]; else chosen[m++] = chosen[i]; films = m;
    if (films == FILMS) { memmove(chosen, chosen + 1, (FILMS - 1) * sizeof(Chosen)); films--; } c.track[kind] = n; chosen[films++] = c;
    if (n < 0) off = true; else if (known(t->language) && !talk(*t)) { strcpy_s(language[kind], t->language); if (kind == TEXT) { off = false; forced = t->forced != 0; } } LeaveCriticalSection(&lock); InterlockedExchange(&unsaved, 1);
}
static void forget() { EnterCriticalSection(&lock); language[TEXT][0] = 0; off = forced = false; LeaveCriticalSection(&lock); InterlockedExchange(&unsaved, 1); }   // the setting was changed
static int __cdecl first(void* film, int kind, const JupiterFilmTrack* t, int n, int standard)   // a thread of the plugin asks, once for each kind, before the film begins
{
    if (kind < 0 || kind > 1) return standard; int own = UNTOUCHED; char want[16]; EnterCriticalSection(&lock); for (int i = 0; i < films; i++) if (chosen[i].film == (DWORD)film) own = chosen[i].track[kind]; strcpy_s(want, language[kind]); const bool f = forced, o = off; LeaveCriticalSection(&lock);
    if (own >= 0 && own < n && t[own].playable) return own; if (kind == TEXT && (own == NONE || own == UNTOUCHED && o)) return NONE; const char* const name = known(want); if (!name) return standard;
    int best = -1, most = -100; for (int i = 0; i < n; i++)
    {
        const char* const l = known(t[i].language); if (!t[i].playable || !l || _stricmp(l, name) || talk(t[i])) continue; if (kind == TEXT && f && !t[i].forced) continue;
        const int v = (i == standard ? 2 : 0) + (t[i].standard ? 1 : 0) - (t[i].impaired ? 4 : 0) - (kind == TEXT && !f && t[i].forced ? 8 : 0); if (v > most) { most = v; best = i; }
    }
    return best < 0 ? standard : best;
}
// ---- the lines in media.txt
static int lines(char* to, int cap)
{
    EnterCriticalSection(&lock); int n = 0; to[0] = 0; if (language[SOUND][0]) n += sprintf_s(to + n, cap - n, "sound %s\r\n", language[SOUND]); if (off) n += sprintf_s(to + n, cap - n, "subtitles off\r\n"); else if (language[TEXT][0]) n += sprintf_s(to + n, cap - n, "subtitles %s%s\r\n", language[TEXT], forced ? " forced" : "");
    for (int i = 0; i < films && cap - n > 48; i++) n += sprintf_s(to + n, cap - n, "tracks %u %d %d\r\n", chosen[i].film, chosen[i].track[0], chosen[i].track[1]); LeaveCriticalSection(&lock); return n;
}
static bool line(const char* s)                                                          // at the start, before anything else runs. The numbers are the plugin's, from 0; -1 = none, -2 = not chosen
{
    unsigned k; int a, b; char l[16], w[16] = ""; if (sscanf_s(s, "tracks %u %d %d", &k, &a, &b) == 3) { if (films < FILMS) { chosen[films].film = k; chosen[films].track[0] = a; chosen[films++].track[1] = b; } return true; }
    if (sscanf_s(s, "sound %15s", l, (unsigned)sizeof l) == 1) { strcpy_s(language[SOUND], l); return true; } const int n = sscanf_s(s, "subtitles %15s %15s", l, (unsigned)sizeof l, w, (unsigned)sizeof w); if (n < 1) return false; if (!strcmp(l, "off")) off = true; else { strcpy_s(language[TEXT], l); forced = !strcmp(w, "forced"); } return true;
}
}
