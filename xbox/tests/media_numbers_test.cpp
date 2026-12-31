// media_numbers.h on the PC: numbers in the tags of all formats, cut everywhere. Built and run by numbers.cmd. With a file as argument it only says whether numbers were found in it.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/media_numbers.h"
using namespace media_numbers;
static const char R[] = "76df3287-6cda-33eb-8e9a-044b5e15ffdd", I[] = "USIR20180500"; static int bad;
static void check(const char* what, const char* bytes, int n, const char* wantR, const char* wantI)
{
    bool ok = true; for (int cut = 1; cut <= n; cut++) { char r[40] = "", i[16] = ""; Look k; memset(&k, 0, sizeof k); k.release = r; k.isrc = i; for (int at = 0; at < n; at += cut) feed(k, (const unsigned char*)bytes + at, n - at < cut ? n - at : cut); if (strcmp(r, wantR) || strcmp(i, wantI)) ok = false; } printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok;
}
static int put(char* to, const char* s, int n = -1) { if (n < 0) n = (int)strlen(s); memcpy(to, s, n); return n; }
static int wide(char* to, const char* s) { int n = 0; for (; *s; s++) { to[n++] = *s; to[n++] = 0; } return n; }
int main(int argc, char** argv)
{
    if (argc > 1) { char r[40], i[16]; const DWORD t = GetTickCount(); find(argv[1], r, i); printf("release %s, ISRC %s, %u ms\n", r[0] ? "found" : "none", i[0] ? "found" : "none", GetTickCount() - t); return 0; }
    static char b[4000]; int n;
    n = put(b, "xxxx\x20\0\0\0", 8); n += put(b + n, "ISRC="); n += put(b + n, I); n += put(b + n, "\x38\0\0\0", 4); n += put(b + n, "MUSICBRAINZ_ALBUMID="); n += put(b + n, R); check("FLAC, Opus, Ogg", b, n, R, I);
    n = put(b, "TSRC\0\0\0\x0d\0\0\0", 11); n += put(b + n, I); n += put(b + n, "TXXX\0\0\0\x3b\0\0\0MusicBrainz Album Id\0", 32); n += put(b + n, R); check("MP3, Latin-1", b, n, R, I);
    n = put(b, "TSRC\0\0\0\x1b\0\0\1\xff\xfe", 13); n += wide(b + n, I); n += put(b + n, "TXXX\0\0\0\x7b\0\0\1\xff\xfe", 13); n += wide(b + n, "MusicBrainz Album Id"); n += put(b + n, "\0\0\xff\xfe", 4); n += wide(b + n, R); check("MP3, UTF-16", b, n, R, I);
    n = put(b, "\0\0\0\x1c""mean\0\0\0\0com.apple.iTunes\0\0\0\x20name\0\0\0\0MusicBrainz Album Id\0\0\0\x34""data\0\0\0\1\0\0\0\0", 76); n += put(b + n, R); n += put(b + n, "\0\0\0\x10name\0\0\0\0ISRC\0\0\0\x1c""data\0\0\0\1\0\0\0\0", 32); n += put(b + n, I); check("MP4", b, n, R, I);
    n = wide(b, "MusicBrainz/Album Id"); n += put(b + n, "\0\0\0\0\x4a\0", 6); n += wide(b + n, R); n += put(b + n, "\0\0", 2); n += wide(b + n, "WM/ISRC"); n += put(b + n, "\0\0\0\0\x1a\0", 6); n += wide(b + n, I); check("WMA", b, n, R, I);
    n = put(b, "MUSICBRAINZ_ALBUMARTISTID="); n += put(b + n, R); n += put(b + n, " ISRC=unknown and nothing more that looks like one, then US"); check("other fields", b, n, "", "");
    printf(bad ? "%d BAD\n" : "all good\n", bad); return bad;
}
