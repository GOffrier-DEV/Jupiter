// Leaving Jupiter: off, restart, the stock dashboard and its settings pages. The caller has asked the user first.
#pragma once
namespace power
{
KRNL_PROC(680, void, (), HalPowerDownToBackgroundMode);                                  // what the system's own "turn off" box calls (XAM 816F0410)
KRNL_PROC(40, void, (DWORD how), HalReturnToFirmware);                                   // 6 = HalRebootQuiesceRoutine, the stock dashboard's restart (dash 92281078)
XAM_PROC(422, LONG, (void* data, DWORD size), XamLoaderSetLaunchData);
XAM_PROC(421, LONG, (const char* path, const char* mount, const char* command, DWORD flags), XamLoaderLaunchTitleEx);
enum { MAIN_MENU = 0, NETWORK = 2, FAMILY = 20, SETTINGS = 47 };                         // launch commands of the stock dashboard (its switch at 9217E598)
struct DashLaunch { DWORD version, command, user; BYTE rest[1008]; };

#if defined(TEST_DUMP) || defined(TEST_PAD) || defined(TEST_SYSTEM)
#define POWER_REAL(what) sys::logf("POWER %s: not done in a test build\n", what); return false
#else
#define POWER_REAL(what)
#endif
static bool off() { POWER_REAL("off"); if (!HalPowerDownToBackgroundMode) return false; shell::leave(); shell::leaving = 1; if (shell::onEnd) shell::onEnd(); HalPowerDownToBackgroundMode(); return true; }
static bool restart() { POWER_REAL("restart"); if (!HalReturnToFirmware) return false; shell::leave(); shell::leaving = 1; if (shell::onEnd) shell::onEnd(); Sleep(300); HalReturnToFirmware(6); return true; }
// The path is given outright, because "no path" means whatever program is set as the default, which may be Jupiter. XamLoaderRebootToDash is no use either: with this title ID it takes us for the dashboard and only sends a notification.
static bool stock(DWORD command)
{
    POWER_REAL("stock dashboard"); if (!XamLoaderSetLaunchData || !XamLoaderLaunchTitleEx) return false; static DashLaunch d; ZeroMemory(&d, sizeof d); d.command = command; d.user = 255;
    shell::leave(); shell::leaving = 1; XamLoaderSetLaunchData(&d, sizeof d); XamLoaderLaunchTitleEx("\\SystemRoot\\dash.xex", NULL, NULL, 0); Sleep(5000); shell::leaving = 0; return false;     // still here: it did not start
}
// The file we were started from, from the loader's own record of this program (LDR_DATA_TABLE_ENTRY: base address at 28, base name at 44)
static bool self(char* path, int cap)
{
    BYTE** slot = (BYTE**)sys::proc("xboxkrnl.exe", 403); if (!slot || !*slot) return false; const BYTE* m = *slot; const WORD bytes = *(const WORD*)(m + 44); const WCHAR* name = *(const WCHAR* const*)(m + 48);
    if (!name || !bytes || bytes / 2 + 8 > cap) return false; strcpy_s(path, cap, "game:\\"); int n = 6; for (int i = 0; i < bytes / 2; i++) path[n++] = (char)name[i]; path[n] = 0;
    return GetFileAttributesA(path) != settings::kNoFile;
}
static bool again() { char p[160]; if (!self(p, sizeof p)) return false; shell::leave(); shell::leaving = 1; XLaunchNewImage(p, 0); return true; }
}
