// What a program file says about itself in its head: kind, title ID, version, original name. Name and picture come from games_files.h.
#pragma once
namespace homebrew
{
struct Xex { DWORD flags, titleId, mediaId, version; char program[64]; bool isDll() const { return (flags & 9) == 8 || (flags & 8) != 0; } };
static bool readAt(HANDLE h, ULONGLONG at, void* to, DWORD n) { LARGE_INTEGER p; p.QuadPart = at; DWORD got; return SetFilePointerEx(h, p, NULL, FILE_BEGIN) && ReadFile(h, to, n, &got, NULL) && got == n; }
static bool readXex(HANDLE h, Xex& x)
{
    ZeroMemory(&x, sizeof x); DWORD a[6]; if (!readAt(h, 0, a, sizeof a) || a[0] != 0x58455832 || a[5] > 200) return false;                            // 'XEX2'
    x.flags = a[1]; struct { DWORD id, value; } f[200]; if (!readAt(h, 24, f, a[5] * 8)) return false;
    for (DWORD i = 0; i < a[5]; i++)
    {
        const DWORD v = f[i].value; DWORD d[6];
        if (f[i].id == 0x40006 && readAt(h, v, d, 24)) { x.mediaId = d[0]; x.version = d[1]; x.titleId = d[3]; }                                       // XEX_EXECUTION_ID
        else if (f[i].id == 0x183FF && readAt(h, v, d, 4)) { const DWORD n = min(d[0] > 4 ? d[0] - 4 : 0, (DWORD)sizeof x.program - 1); if (n) readAt(h, v + 4, x.program, n); x.program[n] = 0; }
    }
    return true;
}
static bool readXex(const char* path, Xex& x) { HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return false; const bool ok = readXex(h, x); CloseHandle(h); return ok; }
}
