// PC check of src/media_cover.h: media_cover_test.exe song... says which picture it finds in or beside each one; the last argument may be -o out.bmp for the last picture.
#define NOMINMAX
#define COVER_TEST
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#include "../src/media_image.h"
#include "../src/media_cover.h"
int main(int n, char** v)
{
    static volatile LONG stop; for (int i = 1; i < n; i++)
    {
        const DWORD t = GetTickCount(); media_cover::Blob b = media_cover::inside(v[i]); media_image::Picture p; memset(&p, 0, sizeof p); bool ok = b.p && media_cover::draw(NULL, &b, p, &stop); const char* from = "inside"; char q[260];
        if (!ok && media_cover::beside(v[i], q)) { from = "beside"; ok = media_cover::draw(q, NULL, p, &stop); }
        if (ok) { const DWORD c = p.px[p.h / 2 * p.w + p.w / 2]; printf("%-28s %s, type %d, %u bytes, %d x %d of %d x %d, middle %06x, %u ms\n", strrchr(v[i], '\\') ? strrchr(v[i], '\\') + 1 : v[i], from, b.type, b.n, p.w, p.h, p.fullW, p.fullH, c & 0xffffff, GetTickCount() - t); }
        else printf("%-28s nothing (%u bytes inside, %s)\n", strrchr(v[i], '\\') ? strrchr(v[i], '\\') + 1 : v[i], b.n, media_image::kFault[p.fault]); media_image::toss(b.p); media_image::release(p);
    }
    return 0;
}
