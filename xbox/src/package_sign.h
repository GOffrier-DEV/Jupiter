// Who really made a content package: checks the header's signature against Microsoft's public keys, and says whether a demo or arcade package is homebrew.
//   if (homebrewPackage(path)) ...        path as "Hdd:\Content\0000000000000000\<title>\00080000\<file>"; answers are kept, asking again is free. One thread only.
// Only reads. A patched console says yes to every signature when asked (XeKeysVerifyRSASignature did here, even for a changed header), so the sum is done here: the public
// key constants come from XeKeysGetKey, the arithmetic from XeCrypt. No private key and nothing of the console's own is used.
// The walk through a package's file table follows NXEfix (homebrew.inl), Copyright 2026 GOffrier-DEV, GPL-2.0-or-later, no warranty; changed for Jupiter.
#pragma once
#define PACKAGE_SIGN                                                                     // tells games_library.h that homebrewPackage exists: include this file before tab_games.h
namespace package_sign
{
enum { UNREADABLE, MICROSOFT, CONSOLE, FORGED };                                         // who signed: nobody known, Microsoft, some console, or not whom it claims
enum { S_HEADER = 1, S_TITLE = 2, S_PROGRAM = 4, S_MEDIA = 8 };                           // signs of homebrew: header not signed by Microsoft; title ID no publisher's; the program inside is built like homebrew; no media ID
struct Report { DWORD magic, type, title, media; int signer, signs; bool programSeen, homebrew, unclear; };
static DWORD be(const BYTE* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static bool at(HANDLE h, DWORD from, void* to, DWORD n) { DWORD got = 0; return SetFilePointer(h, from, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(h, to, n, &got, NULL) && got == n; }

static const BYTE* publicKey(int which)                                                  // 0x39 PIRS, 0x3D LIVE: XECRYPT_RSAPUB_2048, 272 bytes. NULL if the console does not give it
{
    static __declspec(align(16)) BYTE key[2][272]; static char have[2]; const int i = which == 0x39 ? 0 : 1; KRNL_PROC(580, LONG, (WORD id, void* to, DWORD* size), XeKeysGetKey); if (!XeKeysGetKey) return NULL;
    if (!have[i]) { DWORD n = 272; have[i] = XeKeysGetKey((WORD)which, key[i], &n) >= 0 && n == 272 && be(key[i]) == 32 && be(key[i] + 4) ? 1 : 2; } return have[i] == 1 ? key[i] : NULL;
}
// 0 no, 1 yes, -1 cannot be checked here. b = the first 0x344 bytes: magic, signature (256 bytes, a little-endian number, PKCS#1 with SHA-1), the signed part from 0x22C on
static int headerSigned(const BYTE* b)
{
    KRNL_PROC(402, void, (const BYTE*, DWORD, const BYTE*, DWORD, const BYTE*, DWORD, BYTE*, DWORD), XeCryptSha); KRNL_PROC(365, BOOL, (const ULONGLONG* in, ULONGLONG* out, const void* key), XeCryptBnQwNeRsaPubCrypt);
    const BYTE* key = publicKey(!memcmp(b, "PIRS", 4) ? 0x39 : 0x3D); if (!key || !XeCryptSha || !XeCryptBnQwNeRsaPubCrypt) return -1; __declspec(align(16)) BYTE in[256], out[256]; BYTE hash[20], want[256], got[256];
    for (int i = 0; i < 256; i++) in[i] = b[4 + (i & ~7) + 7 - (i & 7)]; if (!XeCryptBnQwNeRsaPubCrypt((ULONGLONG*)in, (ULONGLONG*)out, key)) return 0; for (int i = 0; i < 256; i++) got[i] = out[(31 - i / 8) * 8 + i % 8];
    static const BYTE kSha1[15] = { 0x30, 0x21, 0x30, 9, 6, 5, 0x2B, 0x0E, 3, 2, 0x1A, 5, 0, 4, 0x14 }; XeCryptSha(b + 0x22C, 0x118, NULL, 0, NULL, 0, hash, 20);
    memset(want, 0xFF, 256); want[0] = 0; want[1] = 1; want[220] = 0; memcpy(want + 221, kSha1, 15); memcpy(want + 236, hash, 20); return !memcmp(got, want, 256);
}
// The signature of the program itself cannot be checked here: none of the public keys the console hands out decodes that of a genuine game. So its head has to tell, by the rule
// NXEfix uses: every pressed or sold title has a media ID; homebrew has none, and no resource named after a publisher's title ID.
static int programPlain(const BYTE* b, DWORD size)                                       // 1 = built like homebrew, 0 = not, -1 = cannot tell
{
    const DWORD n = be(b + 20); if (n > 200 || 24 + n * 8 > size) return -1; DWORD media = 0, title = 0, res = 0; bool seen = false;
    for (DWORD i = 0; i < n; i++) { const DWORD id = be(b + 24 + i * 8), v = be(b + 28 + i * 8); if (v > size - 0x20) continue; if (id == 0x40006) { media = be(b + v); title = be(b + v + 12); seen = true; } else if (id == 0x2FF) res = v; }
    if (media) return 0; bool own = false; char name[9]; sprintf_s(name, "%08X", title); for (DWORD i = 0, k = res ? (be(b + res) - 4) / 16 : 0; i < k && res + 4 + (i + 1) * 16 <= size; i++) own |= !memcmp(b + res + 4 + i * 16, name, 8); const BYTE x = (BYTE)(title >> 24), y = (BYTE)(title >> 16);
    return seen && own && x >= 'A' && x <= 'Z' && y >= 'A' && y <= 'Z' ? 0 : 1;
}

// ---- default.xex inside a package that holds files
struct Volume { HANDLE f; DWORD base, tables; };
static DWORD blockAt(const Volume& s, DWORD n) { DWORD c = (n / 0xAA + 1) * s.tables; if (n >= 0xAA) c += (n / 0x70E4 + 1) * s.tables; if (n >= 0x70E4) c += s.tables; return s.base + (n + c) * 0x1000; }
static DWORD nextBlock(const Volume& s, DWORD n) { BYTE e[24]; if (s.tables == 2 || !at(s.f, blockAt(s, n - n % 0xAA) - 0x1000 + n % 0xAA * 24, e, 24)) return n + 1; return e[21] << 16 | e[22] << 8 | e[23]; }
static DWORD program(HANDLE f, const BYTE* h, BYTE* b, DWORD room)                        // h = the first 0x400 bytes; how much of the XEX is in b
{
    Volume s = { f, (be(h + 0x340) + 0xFFF) & ~0xFFFu, h[0x37B] & 1 ? 1u : 2u }; const BYTE* v = h + 0x379; DWORD n = v[5] | v[6] << 8 | v[7] << 16, first = 0, size = 0;
    for (DWORD k = v[3] | v[4] << 8, i = 0; i < k && i < 16 && !size; i++, n = nextBlock(s, n)) { if (!at(f, blockAt(s, n), b, 0x1000)) return 0; for (const BYTE* e = b; e < b + 0x1000 && e[0x28] & 0x3F; e += 0x40) if ((e[0x28] & 0xBF) == 11 && be(e + 0x30) << 16 == 0xFFFF0000 && !_strnicmp((const char*)e, "default.xex", 11)) { first = e[0x2F] | e[0x30] << 8 | e[0x31] << 16; size = be(e + 0x34); break; } }
    DWORD got = 0; for (n = first; got + 0x1000 <= room && got < size && at(f, blockAt(s, n), b + got, 0x1000); got += 0x1000) n = nextBlock(s, n); return got;
}
static bool publisher(DWORD title) { const BYTE a = (BYTE)(title >> 24), b = (BYTE)(title >> 16); return a >= 'A' && a <= 'Z' && b >= 'A' && b <= 'Z'; }   // IDs begin with the publisher's two letters: 4D53 MS, 4541 EA, 4156 AV, 5841 XA for Arcade
static bool inspect(const char* path, Report& r)                                         // false: no package or not readable
{
    ZeroMemory(&r, sizeof r); HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return false; enum { ROOM = 0x10000 }; BYTE h[0x400]; bool ok = at(f, 0, h, sizeof h); r.magic = be(h);
    if (ok && (ok = r.magic == 'CON ' || r.magic == 'LIVE' || r.magic == 'PIRS'))
    {
        r.type = be(h + 0x344); r.media = be(h + 0x354); r.title = be(h + 0x360); const int own = r.magic == 'CON ' ? 0 : headerSigned(h); r.signer = r.magic == 'CON ' ? CONSOLE : own < 0 ? UNREADABLE : own ? MICROSOFT : FORGED; if (r.signer == CONSOLE || r.signer == FORGED) r.signs |= S_HEADER;
        if (!publisher(r.title)) r.signs |= S_TITLE; if (!r.media) r.signs |= S_MEDIA; const bool files = !be(h + 0x3A9); BYTE* b = r.signs & S_HEADER && files ? (BYTE*)malloc(ROOM) : NULL;
        if (b) { const DWORD n = program(f, h, b, ROOM); if (n >= 0x1000 && be(b) == 'XEX2') { const int p = programPlain(b, n); r.programSeen = p >= 0; if (p == 1) r.signs |= S_PROGRAM; } free(b); }
// The rule: a demo or arcade title that does not carry Microsoft's signature and whose title ID does not begin with a publisher's letters. A program with a media ID inside speaks against it,
        // since every sold title has one. With a publisher's code it may be a converted game: unclear, and left with the games
        if (r.signs & S_HEADER && (r.type == 0x80000 || r.type == 0xD0000)) { r.homebrew = r.signs & S_TITLE && !(r.programSeen && !(r.signs & S_PROGRAM)); r.unclear = !r.homebrew; }
    }
    CloseHandle(f); return ok;
}
}
static bool homebrewPackage(const char* path)
{
    const char* name = strrchr(path, '\\'); name = name ? name + 1 : path; if (!_strnicmp(name, "PRISM_", 6) || !_strnicmp(name, "PRSM", 4)) return false;   // another program's, never opened
    WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d) || d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    ULONGLONG key = 14695981039346656037ull; for (const char* s = strchr(path, ':'); s && *s; s++) key = (key ^ (BYTE)tolower((BYTE)*s)) * 1099511628211ull; key ^= (ULONGLONG)d.ftLastWriteTime.dwLowDateTime << 32 ^ d.nFileSizeLow;
    struct Known { ULONGLONG key; bool is; }; static Known known[1024]; static int count; for (int i = 0; i < count; i++) if (known[i].key == key) return known[i].is;
    package_sign::Report r; if (!package_sign::inspect(path, r)) return false; if (r.unclear) sys::logf("package %s: unclear (signs %x), left with the games\n", name, r.signs); Known& k = known[count < 1024 ? count++ : (int)(key % 1024)]; k.key = key; k.is = r.homebrew; return r.homebrew;
}
