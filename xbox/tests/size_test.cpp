// Every video mode of the console: the picture must fit the screen, stay 16:9 where the pixels are square, and never exceed 1080p. Build and run: tests\size.cmd
#include <stdio.h>
#include <math.h>
#include "../src/size.h"
int main()
{
    static const struct { unsigned w, h; bool wide; int ow, oh; } k[] = { { 640, 480, 0, 640, 360 }, { 640, 480, 1, 640, 480 }, { 720, 480, 1, 720, 480 }, { 720, 576, 0, 720, 400 }, { 720, 576, 1, 720, 576 }, { 848, 480, 1, 848, 480 }, { 1024, 768, 0, 1024, 576 }, { 1280, 720, 1, 1280, 720 }, { 1280, 768, 1, 1280, 720 }, { 1280, 1024, 0, 1280, 720 }, { 1280, 1024, 1, 1280, 1024 }, { 1360, 768, 1, 1360, 768 }, { 1440, 900, 1, 1440, 808 }, { 1680, 1050, 1, 1680, 944 }, { 1920, 1080, 1, 1920, 1080 }, { 3840, 2160, 1, 1920, 1080 }, { 0, 0, 0, 1280, 720 } };
    int bad = 0; for (int i = 0; i < sizeof k / sizeof *k; i++)
    {
        int w, h; pictureSize(k[i].w, k[i].h, k[i].wide, w, h); const int post = ((w + 79) / 80) * ((h + 15) / 16), all = post + 16 * 23; const bool ok = w == k[i].ow && h == k[i].oh && !(w & 7) && !(h & 7) && all <= 2048;   // 2048: the GPU's own memory in tiles; behind the picture post.h keeps 640x360 with 64 bits
        printf("%s %4u x %4u %-4s -> %4d x %4d, %4d tiles\n", ok ? "ok   " : "WRONG", k[i].w, k[i].h, k[i].wide ? "wide" : "4:3", w, h, all); if (!ok) bad++;
    }
    printf("%d wrong\n", bad); return bad;
}
