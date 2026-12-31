// The size of the finished picture for every mode the console can send. Jupiter is laid out for 16:9; on a 4:3 screen the console adds the bars above and below by itself.
//   wide: the picture has the pixels of the screen, also where they are not square (640x480 and 1280x1024 as a wide mode). 16:10 screens: a 16:9 part of them
//   4:3:  as wide as the screen and 16:9 high, so that the console only adds bars and scales nothing
#pragma once
static void pictureSize(unsigned w, unsigned h, bool wide, int& outW, int& outH)
{
    if (w < 640 || h < 480) { w = 1280; h = 720; wide = true; } if (w > 1920) w = 1920; if (h > 1080) h = 1080;   // unknown: 720p. Never above 1080p, the most the console can send
    const float r = (float)w / h; const bool bars = !wide || (r > 1.55f && r < 1.72f);
    outW = (int)w & ~7; outH = (int)(bars ? w * 9 / 16 : h) & ~7;                         // whole blocks of 8 pixels, as copying out of the GPU's own memory wants it
}
// How high that picture stands on a screen the user has just switched to. Until the mode is saved the console still answers "wide" for the one before, so its word only counts where the size leaves it open: 480 lines
static unsigned shownHeight(unsigned w, unsigned h, bool wide)
{
    const float r = (float)w / h; const bool full = r > 1.72f || (h <= 480 && wide); const unsigned part = w * 9 / 16; return full || part >= h ? h : part & ~1u;
}
