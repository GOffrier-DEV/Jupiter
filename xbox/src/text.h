// Text in memory: single bytes as before (Latin-1 with the Windows punctuation in 128..159, what the interface's own font holds), and everything else as UTF-8 in between.
// A complete UTF-8 sequence is always read as one character, so names that come from a file as UTF-8 need no conversion. No Xbox parts: tests\letters.cpp runs it on a PC.
#pragma once
namespace letters
{
static const WCHAR kHigh[32] = { 0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0, 0, 0x2C6, 0, 0, 0x2039, 0x152, 0, 0, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0, 0x203A, 0x153, 0, 0, 0 };
static BYTE own(UINT c)                                                                  // the byte of a character the interface's own font has, 0 = it has not
{
    if (c < 128 || c > 159 && c < 256) return (BYTE)c; if (c == 0x2010 || c == 0x2011 || c == 0x2212) return '-'; for (int i = 0; i < 32; i++) if (kHigh[i] == c) return (BYTE)(128 + i); return 0;
}
static int follow(BYTE b) { return b >= 0xC2 && b < 0xE0 ? 1 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xF0 && b < 0xF5 ? 3 : 0; }   // bytes after the first one of a sequence
static UINT next(const char*& s)                                                         // 0 = the end
{
    const BYTE b = (BYTE)*s; if (!b) return 0; s++; if (b < 128) return b;
    if (const int more = follow(b))
    {
        UINT c = b & (0x3F >> more); int i = 0; for (; i < more && ((BYTE)s[i] & 0xC0) == 0x80; i++) c = c << 6 | (BYTE)s[i] & 63;
        if (i == more && c >= (UINT)(more == 1 ? 0x80 : more == 2 ? 0x800 : 0x10000) && c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF)) { s += more; return c; }
    }
    return b < 160 && kHigh[b - 128] ? kHigh[b - 128] : b;
}
static bool write(char* to, int& n, int cap, UINT c)                                     // as UTF-8
{
    if (c > 0x10FFFF || c >= 0xD800 && c < 0xE000 || !c) c = '?';
    const int more = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3; if (n + 1 + more >= cap) return false; to[n++] = (char)(more ? 0xFF00 >> (more + 1) & 0xFF | c >> 6 * more : c); for (int i = more; i--;) to[n++] = (char)(0x80 | c >> 6 * i & 63); return true;
}
static bool add(char* to, int& n, int cap, UINT c)                                       // false: no room for all of it, nothing is written
{
    const BYTE b = own(c); if (b && !(b >= 128 && b < 0xC0 && n && (BYTE)to[n - 1] >= 0xC2)) { if (n + 1 >= cap) return false; to[n++] = (char)b; return true; }   // after an accented letter a single byte could be taken for a part of a sequence
    return write(to, n, cap, c);
}
static bool dots(char* s, int n, int cap) { const bool ok = add(s, n, cap, 0x2026); s[n] = 0; return ok; }   // an ellipsis after n bytes
static int fit(const char* s, int n) { const char* p = s; for (const char* q = s; *q;) { next(q); if (q - s > n) break; p = q; } return (int)(p - s); }   // the most whole characters in n bytes
static void whole(char* s, int cap)                                                      // after a copy that was cut at the end of the buffer: takes away half a character
{
    const int n = (int)strlen(s); if (n < cap - 1) return; for (int k = 1; k <= 3 && k <= n; k++) { const BYTE b = (BYTE)s[n - k]; if ((b & 0xC0) == 0x80) continue; if (follow(b) >= k) s[n - k] = 0; return; }
}
static void copy(char* to, int cap, const char* from) { strncpy_s(to, cap, from, _TRUNCATE); whole(to, cap); }
static void fromWide(char* to, int cap, const WCHAR* s, int most = 0x7fffffff)
{
    int n = 0; for (; s && most > 0 && *s; s++, most--) { UINT c = *s; if (c >= 0xD800 && c < 0xDC00 && most > 1 && s[1] >= 0xDC00 && s[1] < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (s[1] - 0xDC00); s++; most--; } if (!add(to, n, cap, c)) break; } to[n] = 0;
}
static void toWide(WCHAR* to, int cap, const char* s) { int n = 0; while (UINT c = next(s)) { if (n + (c > 0xFFFF ? 2 : 1) >= cap) break; if (c > 0xFFFF) { c -= 0x10000; to[n++] = (WCHAR)(0xD800 + (c >> 10)); c = 0xDC00 + (c & 1023); } to[n++] = (WCHAR)c; } to[n] = 0; }
static void bytesOfWide(char* to, int cap, const WCHAR* s) { int n = 0; for (; *s && n + 1 < cap; s++) to[n++] = (char)*s; to[n] = 0; }
static void bytesToWide(WCHAR* to, int cap, const char* s) { int n = 0; for (; *s && n + 1 < cap; s++) to[n++] = (BYTE)*s; to[n] = 0; }   // for paths: the console takes them byte by byte

// ---- the order on the screen
struct Range { WORD from, to; };
template <int N> static bool within(const Range (&r)[N], UINT c) { for (int i = 0; i < N; i++) if (c >= r[i].from && c <= r[i].to) return true; return false; }
static bool dropped(UINT c)                                                              // controls without a picture; vowel points of Hebrew and Arabic, which need placing by the font's rules and are left out in titles anyway
{
    static const Range k[] = { { 0x80, 0x9F }, { 0xAD, 0xAD }, { 0x591, 0x5BD }, { 0x5BF, 0x5BF }, { 0x5C1, 0x5C2 }, { 0x5C4, 0x5C5 }, { 0x5C7, 0x5C7 }, { 0x610, 0x61C }, { 0x64B, 0x65F }, { 0x670, 0x670 }, { 0x6D6, 0x6DC }, { 0x6DF, 0x6E4 }, { 0x6E7, 0x6E8 }, { 0x6EA, 0x6ED }, { 0x200B, 0x200F }, { 0x202A, 0x202E }, { 0x2060, 0x206F }, { 0xFE00, 0xFE0F }, { 0xFEFF, 0xFEFF } };
    return c >= 0x80 && (c >= 0xE0000 && c < 0xE1000 || c < 0x10000 && within(k, c));
}
static UINT joined(UINT base, UINT mark)                                                 // letter and accent in two characters, as a Mac writes file names; 0 = no single one known
{
    if (mark == 0x3099) return base == 0x3046 ? 0x3094 : base == 0x30A6 ? 0x30F4 : base >= 0x304B && base <= 0x307B || base >= 0x30AB && base <= 0x30DB ? base + 1 : 0;
    if (mark == 0x309A) return base >= 0x306F && base <= 0x307B || base >= 0x30CF && base <= 0x30DB ? base + 2 : 0; if (mark < 0x300 || mark > 0x327) return 0;
    static const struct { char from; WORD mark; BYTE to; } t[] = {
        { 'A',0x300,0xC0 },{ 'A',0x301,0xC1 },{ 'A',0x302,0xC2 },{ 'A',0x303,0xC3 },{ 'A',0x308,0xC4 },{ 'A',0x30A,0xC5 },{ 'C',0x327,0xC7 },{ 'E',0x300,0xC8 },{ 'E',0x301,0xC9 },{ 'E',0x302,0xCA },{ 'E',0x308,0xCB },{ 'I',0x300,0xCC },{ 'I',0x301,0xCD },{ 'I',0x302,0xCE },{ 'I',0x308,0xCF },{ 'N',0x303,0xD1 },
        { 'O',0x300,0xD2 },{ 'O',0x301,0xD3 },{ 'O',0x302,0xD4 },{ 'O',0x303,0xD5 },{ 'O',0x308,0xD6 },{ 'U',0x300,0xD9 },{ 'U',0x301,0xDA },{ 'U',0x302,0xDB },{ 'U',0x308,0xDC },{ 'Y',0x301,0xDD } };
    if (base > 127) return 0; const bool low = base >= 'a'; if (base == 'y' && mark == 0x308) return 0xFF; for (int i = 0; i < sizeof t / sizeof *t; i++) if ((UINT)t[i].from == (low ? base - 32 : base) && t[i].mark == mark) return t[i].to + (low ? 32 : 0); return 0;
}
struct Forms { WORD c, first; BYTE n; };                                                 // Arabic: where its joined forms are. n 4: alone, end, start, middle; 2: joins only to the one before it
static const Forms kForms[] = { { 0x621,0xFE80,1 },{ 0x622,0xFE81,2 },{ 0x623,0xFE83,2 },{ 0x624,0xFE85,2 },{ 0x625,0xFE87,2 },{ 0x626,0xFE89,4 },{ 0x627,0xFE8D,2 },{ 0x628,0xFE8F,4 },{ 0x629,0xFE93,2 },{ 0x62A,0xFE95,4 },{ 0x62B,0xFE99,4 },{ 0x62C,0xFE9D,4 },{ 0x62D,0xFEA1,4 },{ 0x62E,0xFEA5,4 },
    { 0x62F,0xFEA9,2 },{ 0x630,0xFEAB,2 },{ 0x631,0xFEAD,2 },{ 0x632,0xFEAF,2 },{ 0x633,0xFEB1,4 },{ 0x634,0xFEB5,4 },{ 0x635,0xFEB9,4 },{ 0x636,0xFEBD,4 },{ 0x637,0xFEC1,4 },{ 0x638,0xFEC5,4 },{ 0x639,0xFEC9,4 },{ 0x63A,0xFECD,4 },{ 0x641,0xFED1,4 },{ 0x642,0xFED5,4 },{ 0x643,0xFED9,4 },{ 0x644,0xFEDD,4 },
    { 0x645,0xFEE1,4 },{ 0x646,0xFEE5,4 },{ 0x647,0xFEE9,4 },{ 0x648,0xFEED,2 },{ 0x649,0xFEEF,2 },{ 0x64A,0xFEF1,4 },{ 0x679,0xFB66,4 },{ 0x67E,0xFB56,4 },{ 0x686,0xFB7A,4 },{ 0x688,0xFB88,2 },{ 0x691,0xFB8C,2 },{ 0x698,0xFB8A,2 },{ 0x6A9,0xFB8E,4 },{ 0x6AF,0xFB92,4 },{ 0x6BA,0xFB9E,2 },{ 0x6BE,0xFBAA,4 },{ 0x6C1,0xFBA6,4 },{ 0x6CC,0xFBFC,4 },{ 0x6D2,0xFBAE,2 } };
static const Forms* formsOf(UINT c) { if (c >= 0x621 && c <= 0x6D2) for (int i = 0; i < sizeof kForms / sizeof *kForms; i++) if (kForms[i].c == c) return &kForms[i]; return NULL; }
static int join(UINT* c, int n)
{
    int m = 0; bool before = false; for (int i = 0; i < n; i++)                          // before: the last letter reaches out to this one
    {
        const UINT x = c[i]; const Forms* f = formsOf(x); if (!f) { before = x == 0x640; c[m++] = x; continue; }
        const UINT y = i + 1 < n ? c[i + 1] : 0; if (x == 0x644 && (y == 0x622 || y == 0x623 || y == 0x625 || y == 0x627)) { c[m++] = (y == 0x622 ? 0xFEF5 : y == 0x623 ? 0xFEF7 : y == 0x625 ? 0xFEF9 : 0xFEFB) + (before ? 1 : 0); i++; before = false; continue; }
        const Forms* g = formsOf(y); const bool after = f->n == 4 && (y == 0x640 || g && g->n >= 2); c[m++] = f->first + (before && f->n >= 2 ? 1 : 0) + (after ? 2 : 0); before = after;
    }
    return m;
}
static bool leftward(UINT c) { return c >= 0x590 && c < 0x900 && !(c >= 0x660 && c <= 0x669) && !(c >= 0x6F0 && c <= 0x6F9) || c >= 0xFB1D && c < 0xFE00 || c >= 0xFE70 && c < 0xFEFF; }
static bool digit(UINT c) { return c >= '0' && c <= '9' || c >= 0x660 && c <= 0x669 || c >= 0x6F0 && c <= 0x6F9; }
static bool strong(UINT c) { return c >= 'A' && c <= 'Z' || c >= 'a' && c <= 'z' || c >= 0xC0 && c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c < 0x2C00) && !(c >= 0x3000 && c < 0x3005) && !(c >= 0x3008 && c < 0x3021) && !(c >= 0xFF01 && c < 0xFF21); }
static UINT mirror(UINT c) { static const WORD k[] = { '(', ')', '[', ']', '{', '}', '<', '>', 0xAB, 0xBB, 0x2039, 0x203A }; for (int i = 0; i < sizeof k / sizeof *k; i++) if (k[i] == c) return k[i ^ 1]; return c; }
static void turn(UINT* c, int n)                                                         // from reading order to left to right: Unicode's rules without the marks that set them aside
{
    enum { MOST = 320 }; static BYTE lev[MOST]; n = min(n, (int)MOST); bool right = false; for (int i = 0; i < n; i++) if (leftward(c[i]) || strong(c[i])) { right = leftward(c[i]); break; }
    const BYTE base = right ? 1 : 0, L = right ? 2 : 0; bool last = right; int from = 0;  // last: direction of the text before
    for (int i = 0; i <= n; i++)
    {
        const UINT x = i < n ? c[i] : 0; const bool d = i < n && (digit(x) || i && i + 1 < n && (x == '.' || x == ',' || x == ':' || x == '/') && digit(c[i - 1]) && digit(c[i + 1])), r = i < n && leftward(x); if (i < n && !d && !r && !strong(x)) continue;
        const bool side = i == n ? right : r || d && last; for (int k = from; k < i; k++) lev[k] = last == side ? side ? 1 : L : base; from = i + 1; if (i == n) break;   // what stands between two of the same direction goes with them
        if (r) { lev[i] = 1; last = true; } else if (d) lev[i] = last || right ? 2 : 0; else { lev[i] = L; last = false; }
    }
    for (int i = 0; i < n; i++) if (lev[i] == 1) c[i] = mirror(c[i]);
    for (int l = 2; l > 0; l--) for (int i = 0; i < n;) { if (lev[i] < l) { i++; continue; } int j = i; while (j < n && lev[j] >= l) j++; for (int a = i, b = j - 1; a < b; a++, b--) { const UINT t = c[a]; c[a] = c[b]; c[b] = t; const BYTE u = lev[a]; lev[a] = lev[b]; lev[b] = u; } i = j; }
}
static int order(const char* t, UINT* c, int cap)                                        // the characters of a text as they stand on the screen, from left to right
{
    int n = 0; bool any = false; while (n < cap) { UINT x = next(t); if (!x) break; if (x < 128) { c[n++] = x; continue; } if (dropped(x)) continue;
        if (n) if (const UINT k = joined(c[n - 1], x)) { c[n - 1] = k; continue; }
        if (x == 0x93F && n && c[n - 1] >= 0x915 && c[n - 1] <= 0x939) { int k = n - 1; while (k > 1 && c[k - 1] == 0x94D && c[k - 2] >= 0x915 && c[k - 2] <= 0x939) k -= 2; memmove(c + k + 1, c + k, (n - k) * sizeof *c); c[k] = x; n++; continue; }   // Hindi's short i stands before its letter
        any = any || leftward(x); c[n++] = x; }
    if (any) { n = join(c, n); turn(c, n); } return n;
}
static bool rightToLeft(const char* t) { while (const UINT c = next(t)) { if (leftward(c)) return true; if (strong(c)) return false; } return false; }
}
