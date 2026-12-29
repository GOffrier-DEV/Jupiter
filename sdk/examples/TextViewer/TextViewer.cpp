// Shows text files: choose one in the file manager, press A, then "Read as text". An example of a page for a kind of file.
#include "jupiter_plugin.h"
JUPITER_PLUGIN("Text viewer", "1.0", "GOffrier-DEV", "GPL-2.0-or-later", "Reads text files in the file manager")

enum { NEXT = 1, WIDTH = 34, LINES = 400 };                             // a row holds about 34 letters; data = where in the file a page begins

static void fill(JupiterView* v, void*)
{
    DWORD size = 0; char* t = (char*)jupiter::read(v->arg, &size, 4 << 20); if (!t) { jupiter::fail(v, "This file could not be read, or it is larger than 4 MB"); return; }
    if (memchr(t, 0, min(size, 4096ul))) { jupiter::release(t); jupiter::fail(v, "This is not a text file"); return; }
    DWORD at = v->id == NEXT ? (DWORD)v->data : size > 3 && !memcmp(t, "\xEF\xBB\xBF", 3) ? 3 : 0; if (at > size) at = size; strcpy_s(v->note, "The file is empty");
    for (int n = 0; at < size && n < LINES; n++)
    {
        DWORD e = at; while (e < size && t[e] != '\n' && t[e] != '\r') e++; DWORD cut = e;
        if (e - at > WIDTH) { cut = at + WIDTH; while (cut > at && t[cut] != ' ') cut--; if (cut == at) cut = at + WIDTH; }   // too long: goes on in the next row, at a space where there is one
        char line[64]; DWORD k = 0; for (DWORD i = at; i < cut && k < sizeof line - 1; i++) line[k++] = t[i] == '\t' ? ' ' : t[i]; line[k] = 0; jupiter::add(v, k ? line : " ");
        at = cut; if (cut < e) { if (t[at] == ' ') at++; } else if (at < size) at += t[at] == '\r' && at + 1 < size && t[at + 1] == '\n' ? 2 : 1;
    }
    if (at < size) jupiter::opens(v, NEXT, "Read on", "%u%% read", (DWORD)((ULONGLONG)at * 100 / size))->data = at;
    jupiter::release(t);
}
static void open(const JupiterView* v, const JupiterRow*, char* arg, void*) { strcpy_s(arg, 260, v->arg); }   // the next page shows the same file

static bool start() { JupiterPage p = { sizeof p, JUPITER_FILES, "Read as text", "txt;ini;log;nfo;md;xml;json;cfg;csv;diz" }; p.fill = fill; p.open = open; return jupiter::page(p); }
static void stop() {}
