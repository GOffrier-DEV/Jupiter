// PC test of src\text.h and src\letters.h: reads test lines (UTF-8), one a line, and writes them as a grey picture. letters.exe <font folder> <hud.bin> <lines.txt> <out.pgm>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define LETTERS_TEST
static const char* folder;
#define __lwsync() MemoryBarrier()
namespace sys { static void logf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }
struct D3DLOCKED_RECT { int Pitch; void* pBits; }; enum { D3DLOCK_NOOVERWRITE };
struct D3DTexture { BYTE px[1024 * 1024]; HRESULT LockRect(int, D3DLOCKED_RECT* r, void*, int) { r->pBits = px; r->Pitch = 1024; return 0; } void UnlockRect(int) {} };
#include "../src/text.h"
#define FONT_FOLDER
#define sprintf_s(p, format, name) sprintf_s(p, "%s\\%s", folder, name)
#include "../src/letters.h"
#undef sprintf_s
using namespace letters;
static DWORD swap(DWORD v) { return _byteswap_ulong(v); } static WORD swap(WORD v) { return _byteswap_ushort(v); } static float swap(float f) { DWORD v; memcpy(&v, &f, 4); v = swap(v); memcpy(&f, &v, 4); return f; }
static BYTE own_[2048 * 2048]; static BYTE out[1280 * 4000]; static int failed;
static void check(bool ok, const char* what) { if (!ok) { failed++; printf("WRONG: %s\n", what); } }
static float sample(const BYTE* t, int w, int h, float u, float v) { u = u * w - .5f; v = v * h - .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float a = u - x, b = v - y; float s = 0; for (int k = 0; k < 4; k++) { const int i = max(0, min(w - 1, x + (k & 1))), j = max(0, min(h - 1, y + (k >> 1))); s += t[j * w + i] * (k & 1 ? a : 1 - a) * (k >> 1 ? b : 1 - b); } return s / 255; }
static float draw(float size, float x, float y, const char* t)
{
    int n; const float w = lay(MEDIUM, t, n) * size; for (int i = 0; i < n; i++) { const Spot& s = spot[i]; const float x0 = x + s.x * size, y0 = y + s.y * size, x1 = x0 + s.w * size, y1 = y0 + s.h * size; const bool more = s.u0 > 1.5f;
        for (int py = max(0, (int)y0); py < y1; py++) for (int px = max(0, (int)x0); px < x1 && px < 1280; px++) { const float u = (px + .5f - x0) / (x1 - x0), v = (py + .5f - y0) / (y1 - y0); if (u < 0 || v < 0 || u > 1 || v > 1) continue; const float U = s.u0 + (s.u1 - s.u0) * u - (more ? 2 : 0), V = s.v0 + (s.v1 - s.v0) * v; const float d = more ? sample(signs->px, 1024, 1024, U, V) : sample(own_, (int)atlasW, (int)atlasH, U, V), a = max(0.0f, min(1.0f, (d - .5f) * s.gain * size + .5f)); BYTE& o = out[py * 1280 + px]; o = (BYTE)max((float)o, a * 255); } } return w;
}
int main(int c, char** v)
{
    folder = v[1]; FILE* f = fopen(v[2], "rb"); DWORD h[6]; fread(h, 4, 6, f); atlasW = (float)swap(h[1]); atlasH = (float)swap(h[2]); atlasEm = (float)swap(h[4]); atlasSpread = (float)swap(h[5]); fread(glyph, sizeof glyph, 1, f); for (int i = 0; i < CELLS; i++) { Glyph& g = glyph[i]; g.x = swap(g.x); g.y = swap(g.y); g.w = swap(g.w); g.h = swap(g.h); g.left = swap(g.left); g.top = swap(g.top); g.adv = swap(g.adv); } fread(kern, sizeof kern, 1, f); fread(own_, (int)(atlasW * atlasH), 1, f); fclose(f);
    // text in memory
    char s[8]; copy(s, sizeof s, "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"); check(!strcmp(s, "\xE6\x97\xA5\xE6\x9C\xAC"), "a cut copy ends with a whole sign"); check(fit("a\xE6\x97\xA5" "b", 3) == 1 && fit("a\xE6\x97\xA5" "b", 4) == 4, "fit");
    const WCHAR w[] = { 'C', 'a', 'f', 0xE9, ' ', 0x65E5, 0xD83D, 0xDE00, 0x2026, 0xC3, 0xA9, 0 }; char n[64]; WCHAR b[64]; fromWide(n, sizeof n, w); toWide(b, 64, n); check(!memcmp(b, w, sizeof w), "wide text comes back unchanged"); check((BYTE)n[3] == 0xE9, "Latin letters stay single bytes");
    const char* p = "\xE9t\xE9"; check(next(p) == 0xE9 && next(p) == 't' && next(p) == 0xE9 && !next(p), "single bytes"); p = "\xE6\x97"; next(p); next(p); check(!next(p), "half a sign ends"); p = "\x85"; check(next(p) == 0x2026, "Windows punctuation"); UINT o[64]; check(order("e\xCC\x81\xE3\x81\x8B\xE3\x82\x99", o, 64) == 2 && o[0] == 0xE9 && o[1] == 0x304C, "letters in two parts");
    check(order("\xD7\x90\xD7\x91 12 (x)", o, 64) == 9 && o[8] == 0x5D0 && o[7] == 0x5D1 && o[4] == '1' && o[0] == '(' && o[1] == 'x', "right to left"); check(rightToLeft("12 \xD7\x90") && !rightToLeft("a \xD7\x90"), "which way a line runs");
    signs = new D3DTexture; memset(signs->px, 0, sizeof signs->px); bell = CreateEvent(NULL, FALSE, FALSE, NULL); static char text[65536]; f = fopen(v[3], "rb"); text[fread(text, 1, 65535, f)] = 0; fclose(f); char* line[200]; int lines = 0; for (char* q = strtok(text, "\r\n"); q && lines < 200; q = strtok(NULL, "\r\n")) line[lines++] = q;
    LARGE_INTEGER a, z, hz; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&a); step(); for (int i = 0; i < lines; i++) { width(0, 24, line[i]); while (makeOne()) step(); step(); } int made = 0, boxes = 0; for (int i = 0; i < SIGNS; i++) { made += place_[i].state == READY; boxes += place_[i].missing; } QueryPerformanceCounter(&z); printf("%d signs, %d boxes, %.2f ms each, %u pieces of 64 KB\n", made, boxes, (z.QuadPart - a.QuadPart) * 1000.0 / hz.QuadPart / max(1, made), (unsigned)pieces);
    for (int i = 0; i < lines; i++) draw(28, 20, 40.0f + i * 42, line[i]); giveBack(0); check(!pieces, "all pieces given back"); const int H_ = lines * 42 + 30; f = fopen(v[4], "wb"); fprintf(f, "P5 1280 %d 255\n", H_); fwrite(out, 1280, H_, f); fclose(f);
    // more signs than there are places, and a damaged font
    for (int k = 0; k < 40; k++) { for (int i = 0; i < 50; i++) find(0x4E00 + k * 50 + i); for (int q = 0; q < 8; q++) { while (makeOne()) step(); step(); } } made = 0; for (int i = 0; i < 256; i++) { int g = 0; for (int q = chain[i]; q; q = place_[q - 1].next) { check((place_[q - 1].c & 255) == (UINT)i, "chain"); if (++g > SIGNS) { check(false, "a chain without an end"); break; } } made += g; } check(made == SIGNS, "every place is in one chain"); printf(failed ? "%d WRONG\n" : "all right\n", failed); return failed;
}
