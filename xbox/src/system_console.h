// What the console says about itself: sensors, versions, its own settings. Only reads.
#pragma once
namespace console
{
// ---- the system management controller. Message 7 answers with four sensors, each a little-endian 8.8 number in degrees Celsius (XAM decodes it the same way at 816B6570).
// No fan command is used by the stock dashboard or by XAM, so none is sent here.
KRNL_PROC(41, void, (void* command, void* reply), HalSendSMCMessage);
KRNL_PROC(16, LONG, (WORD category, WORD setting, void* buffer, WORD size, WORD* got), ExGetXConfigSetting);
XAM_PROC(642, DWORD, (), XamGetSystemVersion);

enum { CPU, GPU, MEMORY, CASE, SENSORS }; static const char* const kSensor[SENSORS] = { "Processor", "Graphics", "Memory", "Case" };
static float heat[SENSORS], top[SENSORS]; static bool heatKnown;
static void readHeat()
{
    if (!HalSendSMCMessage) return; __declspec(align(16)) BYTE ask[16] = { 7 }, got[16] = { 0 }; HalSendSMCMessage(ask, got); if (got[0] != 7) { heatKnown = false; return; }
    float t[SENSORS]; for (int i = 0; i < SENSORS; i++) { t[i] = got[2 + 2 * i] + got[1 + 2 * i] / 256.0f; if (t[i] < 1 || t[i] > 125) { heatKnown = false; return; } }   // not a temperature: say nothing rather than something wrong
    for (int i = 0; i < SENSORS; i++) { heat[i] = t[i]; if (t[i] > top[i]) top[i] = t[i]; } heatKnown = true;
}
static int degrees(float c) { return (int)(settings::now.fahrenheit ? c * 1.8f + 32.5f : c + .5f); }
static char unit() { return settings::now.fahrenheit ? 'F' : 'C'; }

static bool config(WORD category, WORD setting, void* to, WORD size) { WORD got = 0; return ExGetXConfigSetting && ExGetXConfigSetting(category, setting, to, size, &got) >= 0; }

struct Version { WORD major, minor, build; BYTE fix, approved; };
static const Version* kernel() { static const Version* v = (const Version*)sys::proc("xboxkrnl.exe", 344); return v; }
static const char* type()                                                                // XboxHardwareInfo, top four bits
{
    static const DWORD* flags = (const DWORD*)sys::proc("xboxkrnl.exe", 342); static const char* const name[] = { "Xenon", "Zephyr", "Falcon", "Jasper", "Trinity", "Corona", "Winchester" };
    const DWORD k = flags ? *flags >> 28 : 15; return k < 7 ? name[k] : NULL;
}
static const char* language()
{
    static const char* const n[] = { "", "English", "Japanese", "German", "French", "Spanish", "Italian", "Korean", "Traditional Chinese", "Portuguese", "Simplified Chinese", "Polish", "Russian", "Swedish", "Turkish", "Norwegian", "Dutch", "Simplified Chinese" };
    const DWORD k = XGetLanguage(); return k < sizeof n / sizeof *n ? n[k] : "";
}
static const char* place()
{
    static const char* const n[] = { "", "Australia", "Austria", "Belgium", "Brazil", "Canada", "Chile", "China", "Colombia", "Czech Republic", "Denmark", "Finland", "France", "Germany", "Greece", "Hong Kong", "Hungary", "India", "Ireland", "Italy", "Japan", "Korea", "Mexico", "Netherlands", "New Zealand",
        "Norway", "Poland", "Portugal", "Singapore", "Slovakia", "South Africa", "Spain", "Sweden", "Switzerland", "Taiwan", "United Kingdom", "United States", "Russia", "", "Turkey", "Argentina", "Saudi Arabia", "Israel", "United Arab Emirates" };
    const DWORD k = XGetLocale(); return k < sizeof n / sizeof *n ? n[k] : "";
}
}
