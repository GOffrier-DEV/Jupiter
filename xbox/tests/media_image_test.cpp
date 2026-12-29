// PC check of src/media_image.h: media_image_test.exe in maxW maxH out.bmp [out.png]
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#include "../src/media_image.h"
int main(int n, char** v)
{
    static volatile LONG stop; media_image::Picture p; const DWORD t = GetTickCount(); const bool ok = media_image::load(v[1], atoi(v[2]), atoi(v[3]), p, &stop);
    printf("%s %s %dx%d of %dx%d %u ms\n", v[1], ok ? "ok" : media_image::kFault[p.fault], p.w, p.h, p.fullW, p.fullH, GetTickCount() - t); if (!ok) return 1;
    FILE* f = fopen(v[4], "wb"); fwrite(&p.w, 4, 1, f); fwrite(&p.h, 4, 1, f); fwrite(p.px, 4, p.w * p.h, f); fclose(f);
    if (n > 5) { BYTE* b = new BYTE[p.w * p.h * 3 + p.h + 128]; const DWORD s = media_image::toPng(p, b); f = fopen(v[5], "wb"); fwrite(b, 1, s, f); fclose(f); } return 0;
}
