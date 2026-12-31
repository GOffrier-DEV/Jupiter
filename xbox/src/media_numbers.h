// The numbers that programs like Picard write into a song's tags: MusicBrainz' number of the release and the recording's ISRC. With them the cover for Discord is found without guessing. All formats keep them
// as the name of the field with the value close behind it, so this looks for that instead of reading each format: at the start of the file, where the tags are, and at its end, where MP4 may have them.
// tests/media_numbers_test.cpp runs it on the PC.
#pragma once
namespace media_numbers
{
struct Look { char last[96]; int n; char* release; char* isrc; int wantRelease, wantIsrc; };   // last: the newest letters, without the zeros of UTF-16. want...: how many letters behind the field's name the value may still end
static bool hex(char c) { return c >= '0' && c <= '9' || (c | 32) >= 'a' && (c | 32) <= 'f'; }
static bool isRelease(const char* p) { for (int i = 0; i < 36; i++) if (i == 8 || i == 13 || i == 18 || i == 23 ? p[i] != '-' : !hex(p[i])) return false; return true; }
static bool isIsrc(const char* p) { for (int i = 0; i < 12; i++) { const bool digit = p[i] >= '0' && p[i] <= '9', big = p[i] >= 'A' && p[i] <= 'Z'; if (i < 2 ? !big : i < 5 ? !big && !digit : !digit) return false; } return true; }
static bool named(const Look& k, const char* name) { const int n = (int)strlen(name); return k.n >= n && !_strnicmp(k.last + k.n - n, name, n); }
static void feed(Look& k, const unsigned char* p, int n)
{
    for (int i = 0; i < n; i++)
    {
        if (!p[i]) continue; if (k.n == sizeof k.last) { memmove(k.last, k.last + 48, 48); k.n = 48; } const char c = k.last[k.n++] = (char)p[i];
        if (k.wantRelease && k.wantRelease-- && k.n >= 36 && hex(c) && isRelease(k.last + k.n - 36)) { memcpy(k.release, k.last + k.n - 36, 36); k.release[36] = 0; k.wantRelease = 0; }
        if (k.wantIsrc && k.wantIsrc-- && k.n >= 12 && c >= '0' && c <= '9' && isIsrc(k.last + k.n - 12)) { memcpy(k.isrc, k.last + k.n - 12, 12); k.isrc[12] = 0; k.wantIsrc = 0; }
        if ((c == 'd' || c == 'D') && !k.release[0] && (named(k, "MusicBrainz Album Id") || named(k, "MUSICBRAINZ_ALBUMID") || named(k, "MusicBrainz/Album Id"))) k.wantRelease = 60; else if (c == 'C' && !k.isrc[0] && (named(k, "ISRC") || named(k, "TSRC"))) k.wantIsrc = 36;
    }
}
static bool find(const char* path, char* release, char* isrc)                            // 40 and 16 bytes
{
    release[0] = isrc[0] = 0; HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL); if (f == INVALID_HANDLE_VALUE) return false; enum { PIECE = 65536, PART = 1 << 20 }; unsigned char* b = (unsigned char*)malloc(PIECE); Look k; memset(&k, 0, sizeof k); k.release = release; k.isrc = isrc;
    const DWORD size = GetFileSize(f, NULL); DWORD at = 0, end = PART, n = 0;
    while (b && at < end && !(release[0] && isrc[0]) && ReadFile(f, b, PIECE, &n, NULL) && n)
    {
        if (!at && n > 10 && !memcmp(b, "ID3", 3)) { const DWORD tag = b[6] << 21 | b[7] << 14 | b[8] << 7 | b[9]; end = tag < 12 * PART ? tag + 10 : 12 * PART; }   // the cover may come before them
        feed(k, b, (int)n); at += n;
    }
    if (b && size != INVALID_FILE_SIZE && size > at && !(release[0] && isrc[0])) { DWORD from = size - at > PART ? size - PART : at; k.n = k.wantRelease = k.wantIsrc = 0; if (SetFilePointer(f, from, NULL, FILE_BEGIN) == from) while (!(release[0] && isrc[0]) && ReadFile(f, b, PIECE, &n, NULL) && n) feed(k, b, (int)n); }
    free(b); CloseHandle(f); return release[0] || isrc[0];
}
}
