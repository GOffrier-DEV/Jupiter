// PC test of src\media_tracks.h: which tracks a film begins with after choices by hand
#include <windows.h>
#include <stdio.h>
#include <string.h>
typedef struct JupiterFilmTrack { DWORD size; int playable, chosen, standard, forced, picture, channels, rate; char language[16], title[256], format[64]; int comment, impaired; } JupiterFilmTrack;   // as in sdk\jupiter_plugin.h
#include "../src/media_tracks.h"
using namespace media_tracks;
static int failed; static void check(int got, int want, const char* what) { if (got != want) { failed++; printf("WRONG: %s: %d, not %d\n", what, got, want); } }
static JupiterFilmTrack track(const char* language, const char* title = "", int standard = 0, int forced = 0, int playable = 1) { JupiterFilmTrack t; memset(&t, 0, sizeof t); strcpy_s(t.language, language); strcpy_s(t.title, title); t.standard = standard; t.forced = forced; t.playable = playable; return t; }
static int ask(DWORD film, int kind, const JupiterFilmTrack* t, int n, int standard) { return first((void*)(ULONG_PTR)film, kind, t, n, standard); }
int main()
{
    InitializeCriticalSection(&lock);
    const JupiterFilmTrack a[] = { track("eng", "", 1), track("ger", "Kommentar des Regisseurs"), track("deu", "", 0, 0, 0), track("de", "Stereo"), track("jpn") }, s[] = { track("eng", "", 1), track("ger", "", 0, 1), track("ger"), track("jpn"), track("und") };
    check(ask(1, SOUND, a, 5, 0), 0, "nothing chosen yet"); check(ask(1, TEXT, s, 5, -1), -1, "nothing chosen yet, no subtitles");
    remember(1, SOUND, 3, &a[3]); check(ask(1, SOUND, a, 5, 0), 3, "the same film"); check(ask(2, SOUND, a, 5, 0), 3, "another film: no commentary, nothing that cannot be played"); check(ask(2, SOUND, s, 1, 0), 0, "no track in this language");
    remember(1, TEXT, 2, &s[2]); check(ask(2, TEXT, s, 5, -1), 2, "full subtitles, not the forced ones"); check(ask(2, TEXT, s, 2, 0), 1, "only forced ones there");
    remember(3, TEXT, 1, &s[1]); check(ask(2, TEXT, s, 5, 0), 1, "forced ones wanted"); const JupiterFilmTrack full[] = { track("eng"), track("ger") }; check(ask(2, TEXT, full, 2, -1), -1, "forced ones wanted, only full ones there"); check(ask(1, TEXT, s, 5, 0), 2, "the film from before keeps its own");
    remember(4, TEXT, -1, NULL); check(ask(2, TEXT, s, 5, 0), -1, "off is remembered"); check(ask(1, TEXT, s, 5, 0), 2, "but not for the film from before");
    remember(5, SOUND, 1, &a[1]); check(ask(5, SOUND, a, 5, 0), 1, "a commentary, in its own film"); check(ask(6, SOUND, a, 5, 0), 3, "and nowhere else"); remember(5, TEXT, 4, &s[4]); check(ask(6, TEXT, s, 5, 0), -1, "a track without a language changes nothing for others");
    char m[8192]; const int n = lines(m, sizeof m); check(n, (int)strlen(m), "length"); films = 0; language[0][0] = language[1][0] = 0; off = forced = false; for (char *next = NULL, *l = strtok_s(m, "\r\n", &next); l; l = strtok_s(NULL, "\r\n", &next)) check(line(l), 1, l);
    check(ask(1, TEXT, s, 5, 0), 2, "after reading it back: the film"); check(ask(9, SOUND, a, 5, 0), 3, "the language"); check(ask(9, TEXT, s, 5, 0), -1, "off");
    forget(); check(ask(9, TEXT, s, 5, 0), 0, "the setting was changed"); check(ask(1, TEXT, s, 5, 0), 2, "single films keep theirs"); for (DWORD i = 100; i < 400; i++) remember(i, SOUND, 4, &a[4]); check(films, FILMS, "the oldest films fall out"); check(ask(399, SOUND, a, 5, 0), 4, "the newest stays"); check(ask(1, SOUND, full, 2, 0), 0, "a forgotten film goes by the language"); check(ask(399, SOUND, a, 2, 0), 0, "a film with fewer tracks than before");
    printf(failed ? "%d failed\n" : "all right\n", failed); return failed;
}
