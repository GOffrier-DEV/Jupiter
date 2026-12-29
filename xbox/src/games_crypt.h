// From NXEfix by GOffrier-DEV, Copyright 2026 GOffrier-DEV. Free software under the GNU General Public License, version 2 or (at your option) any later version; no warranty.
// Changed for Jupiter: a class of its own, reads through games::File, and the pieces are kept so that nothing is decrypted twice in a row.
// The encrypted image of a XEX, readable at any place: AES-CBC, where the block before is the start value. In memory only; nothing decrypted is written or logged, and no key of this console is used.
#pragma once
extern "C" { VOID XeCryptAesKey(void* state, const BYTE* key); VOID XeCryptAesEcb(const void* state, const BYTE* in, BYTE* out, BOOL encrypt); VOID XeCryptAesCbc(const void* state, const BYTE* in, DWORD size, BYTE* out, BYTE* feedback, BOOL encrypt); }
namespace games
{
static const BYTE kDevKey[16] = { 0 };
static const BYTE kRetailKey[16] = { 0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3, 0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91 };
#ifdef TEST_UNPACK
static LONGLONG tRead, tAes, bytesIn; static LONGLONG clockNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
#define COUNT(to, what) { const LONGLONG t_ = clockNow(); what; to += clockNow() - t_; }
#else
#define COUNT(to, what) what
#endif
struct Decrypter
{
    enum { PIECE = 0x10000, ALL = 1024 + 128 + 2 * PIECE }; BYTE* room; File* f; DWORD start, at, have;    // room: AES state, start value, encrypted piece, plain piece, all aligned for the crypto routines
    BYTE* raw() { return room + 1024; } BYTE* plain() { return room + 1024 + 128 + PIECE; }
    void begin(File* file, DWORD imageStart, const BYTE* fileKey, bool development)
    {
        if (!room) room = (BYTE*)_aligned_malloc(ALL, 128); f = file; start = imageStart; at = have = 0; if (!room) return; BYTE *k = room + 512, *s = room + 544; memcpy(k, development ? kDevKey : kRetailKey, 16); XeCryptAesKey(room, k); memcpy(k, fileKey, 16); XeCryptAesEcb(room, k, s, FALSE); XeCryptAesKey(room, s); SecureZeroMemory(k, 48);
    }
    bool read(DWORD from, void* to, DWORD n)
    {
        if (!room || from < start) return false; BYTE* o = (BYTE*)to;
        while (n)
        {
            if (from < at || from - at >= have)
            {   // each block needs the encrypted block before it, so those 16 bytes come along in the same read
                const DWORD lead = ((from - start) & ~15u) ? 16 : 0, ahead = from == at + have ? PIECE : min((DWORD)PIECE, (n + 2 * 16 + 0x7ff) & ~0x7ffu); at = start + ((from - start) & ~15u); have = 0; BYTE* iv = room + 576; ZeroMemory(iv, 16);
                DWORD got = 0; BOOL ok; COUNT(tRead, ok = f->straight(at - lead, raw() + 16 - lead, ahead + lead, got)); if (!ok || got < lead) return false; if (lead) memcpy(iv, raw(), 16); got = (got - lead) & ~15u; if (from - at >= got) return false;
#ifdef TEST_UNPACK
                bytesIn += got;
#endif
                COUNT(tAes, XeCryptAesCbc(room, raw() + 16, got, plain(), iv, FALSE)); have = got;
            }
            const DWORD c = min(n, have - (from - at)); memcpy(o, plain() + (from - at), c); o += c; from += c; n -= c;
        }
        return true;
    }
    void finish() { if (room) { SecureZeroMemory(room, ALL); _aligned_free(room); room = NULL; } }
};
}
