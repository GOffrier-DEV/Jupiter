// The console's network state, through XAM with the title caller type (1). Nothing here changes a setting.
#pragma once
namespace net
{
struct Status { DWORD flags, address, mask, gateway[4], dns[4], pppoe; void* list; int upnp; WORD port, pad; };        // XNetConfigStatus, 58 bytes
XAM_PROC(105, int, (DWORD caller, Status* s), XnpGetConfigStatus);
XAM_PROC(73, DWORD, (DWORD caller, XNADDR* a), XNetGetTitleXnAddr);
XAM_PROC(75, DWORD, (DWORD caller), XNetGetEthernetLinkStatus);
XAM_PROC(51, int, (DWORD caller, const XNetStartupParams* p), XNetStartup);
XAM_PROC(67, int, (DWORD caller, const char* host, HANDLE event, XNDNS** out), XNetDnsLookup);
XAM_PROC(68, int, (DWORD caller, XNDNS* d), XNetDnsRelease);
XAM_PROC(313, void, (DWORD which, char* to, DWORD size), XNetLogonGetDnsString);
XAM_PROC(500, HRESULT, (DWORD app, DWORD message, DWORD a, DWORD b), XMsgInProcessCall);

static DWORD link() { return XNetGetEthernetLinkStatus ? XNetGetEthernetLinkStatus(1) : 0; }
static bool status(Status& s) { ZeroMemory(&s, sizeof s); return XnpGetConfigStatus && XnpGetConfigStatus(1, &s) == 0; }
static const char* dotted(DWORD a) { static char s[4][16]; static int k; char* t = s[k = (k + 1) & 3]; sprintf_s(t, 16, "%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); return t; }
static const char* linkText(DWORD l) { return !(l & XNET_ETHERNET_LINK_ACTIVE) ? "Not connected" : l & XNET_ETHERNET_LINK_WIRELESS ? "Wireless" : l & XNET_ETHERNET_LINK_100MBPS ? "Wired, 100 Mbps" : l & XNET_ETHERNET_LINK_10MBPS ? "Wired, 10 Mbps" : "Wired"; }
static HRESULT live() { return XMsgInProcessCall ? XMsgInProcessCall(0xFC, 0x58003, 0, 0) : E_NOTIMPL; }               // the logon state the stock dashboard asks for
static const char* liveText(HRESULT r)
{
    switch (r)
    {
    case XONLINE_S_LOGON_CONNECTION_ESTABLISHED: return "Connected"; case XONLINE_S_LOGON_DISCONNECTED: return "Not connected"; case XONLINE_E_LOGON_NO_NETWORK_CONNECTION: return "No network connection";
    case XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE: return "Cannot reach Xbox LIVE"; case XONLINE_E_LOGON_UPDATE_REQUIRED: case XONLINE_E_LOGON_FLASH_UPDATE_REQUIRED: return "An update is required";
    case XONLINE_E_LOGON_SERVERS_TOO_BUSY: return "The servers are busy"; case XONLINE_E_LOGON_CONNECTION_LOST: return "Connection lost"; case XONLINE_E_LOGON_DNS_LOOKUP_FAILED: case XONLINE_E_LOGON_DNS_LOOKUP_TIMEDOUT: return "Name lookup failed"; case XONLINE_E_LOGON_NOT_LOGGED_ON: return "Not signed in";
    } static char s[24]; sprintf_s(s, "Status %08X", r); return s;
}
// The same order as the stock test: cable or signal, address, names, LIVE. A step that fails ends it.
struct Step { const char *name; char result[64]; }; static Step step[4]; static int steps; static bool passed;
static void note(const char* name, const char* format, ...) { Step& s = step[steps++]; s.name = name; va_list a; va_start(a, format); _vsnprintf_s(s.result, sizeof s.result, _TRUNCATE, format, a); va_end(a); }
static void test()
{
    steps = 0; passed = false; shell::progress("Testing the connection", -1); const DWORD l = link(); note("Network", linkText(l)); if (!(l & XNET_ETHERNET_LINK_ACTIVE)) { shell::progressEnd(); return; }
    Status s; bool got = false; for (DWORD t = GetTickCount(); GetTickCount() - t < 10000 && shell::progress("Waiting for an address", -1); Sleep(100)) if (status(s) && s.address) { got = true; break; }
    note("IP address", got ? dotted(s.address) : "None received"); if (!got) { shell::progressEnd(); return; }
#ifdef TEST_DUMP
    note("Name lookup", "Left out of tests"); shell::progressEnd(); return;
#else
    char host[80] = ""; if (XNetLogonGetDnsString) XNetLogonGetDnsString(0, host, sizeof host); host[79] = 0; XNDNS* d = NULL; bool named = false; shell::progress("Looking up Xbox LIVE", -1);
    if (host[0] >= '0' && host[0] <= '9') named = true;                                  // already an address: there is nothing to look up
    else if (host[0] && XNetDnsLookup && XNetDnsRelease)
    {
        int e = XNetDnsLookup(1, host, NULL, &d); if (e == WSANOTINITIALISED && XNetStartup && !XNetStartup(1, NULL)) e = XNetDnsLookup(1, host, NULL, &d);
        if (!e && d) { for (DWORD t = GetTickCount(); d->iStatus == WSAEINPROGRESS && GetTickCount() - t < 15000 && shell::progress("Looking up Xbox LIVE", -1); Sleep(50)) {} named = d->iStatus == 0 && d->cina > 0; } if (d) XNetDnsRelease(1, d);
    }
    note("Name lookup", named ? "Works" : "No answer"); if (!named) { shell::progressEnd(); return; }
    const HRESULT r = live(); note("Xbox LIVE", liveText(r)); passed = r == XONLINE_S_LOGON_CONNECTION_ESTABLISHED; shell::progressEnd();
#endif
}
}
