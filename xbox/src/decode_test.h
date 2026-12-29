// Test builds only (TEST_DECODE): decodes the first seconds of every file in game:\testdata\sound with the plugins that are on, writes what comes out to testdata\pcm and prints how fast it went.
// tests/decode.ps1 sends the files and compares the sound with FFmpeg's on the PC.
#pragma once
namespace decode_test
{
static void run()
{
    using namespace homebrew; Listing l; CreateDirectoryA("game:\\testdata\\pcm", NULL); list("game:\\testdata\\sound", l); enum { FRAMES = 48000 * 4 }; short* b = (short*)XPhysicalAlloc(FRAMES * 12, MAXULONG_PTR, 0, PAGE_READWRITE); int good = 0; if (!b) return; static plugins::Sound s;
    for (int i = 0; i < l.n; i++)
    {
        char p[PATH], q[PATH]; if (l.v[i].folder || !join(p, "game:\\testdata\\sound", l.v[i].name)) continue; sys::logf("DECODE %s\n", l.v[i].name); DWORD t = GetTickCount(); if (!plugins::soundOpen(p, s, true)) { sys::logf("  REFUSED\n"); continue; } const DWORD open = GetTickCount() - t; t = GetTickCount(); int have = 0, n = 0; const int c = s.about.channels;
        while (have < FRAMES && (n = plugins::soundRead(s, b + have * c, min(4800, FRAMES - have))) > 0) have += n; const DWORD ms = GetTickCount() - t; char f[128]; strcpy_s(f, s.about.format); const int length = s.about.ms; plugins::soundClose(s);
        _snprintf_s(q, sizeof q, _TRUNCATE, "game:\\testdata\\pcm\\%d.pcm", i); HANDLE h = CreateFileA(q, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD g; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, b, have * c * 2, &g, NULL); CloseHandle(h); } good++;
        sys::logf("  RESULT %d|%s|%d frames|end %d|%d ms long|open %u|decode %u|%s\n", i, l.v[i].name, have, n, length, open, ms, f);
    }
    MEMORYSTATUS m; m.dwLength = sizeof m; GlobalMemoryStatus(&m); sys::logf("DECODE done, %d of %d, %u MB free\n", good, l.n, m.dwAvailPhys >> 20); XPhysicalFree(b);
}
}
