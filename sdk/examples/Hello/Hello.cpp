// The smallest useful plugin: a page in the Homebrew tab, a row that does something, a page below it, and two settings.
#include "jupiter_plugin.h"
JUPITER_PLUGIN("Hello", "1.0", "GOffrier-DEV", "GPL-2.0-or-later", "An example: a page, a button and settings")

enum { GREET = 1, COUNT, NUMBERS };
static int presses;

static void detail(char* text, int cap, void*) { _snprintf_s(text, cap, _TRUNCATE, "Pressed %d times", presses); }

static void fill(JupiterView* v, void*)
{
    if (v->id == NUMBERS)                                               // the page behind the last row
    {
        const int n = jupiter::number("rows"); for (int i = 1; i <= n; i++) jupiter::add(v, i & 1 ? "Odd" : "Even", "Row %d", i);
        return;
    }
    strcpy_s(v->a, "Select"); strcpy_s(v->tip, "This page comes from a plugin. Its source is sdk\\examples\\Hello.");
    jupiter::add(v, "Say hello", "To %s", jupiter::text("who"))->id = GREET;
    jupiter::add(v, "Count", "%d", presses)->id = COUNT;
    jupiter::caption(v, "More");
    jupiter::opens(v, NUMBERS, "Some rows", "%d of them", jupiter::number("rows"));
}
static int act(const JupiterView*, const JupiterRow* row, WORD button, void*)
{
    if (!row || button != JUPITER_A) return JUPITER_STAY;
    if (row->id == GREET) { if (jupiter::number("loud")) jupiter::toast("HELLO, %s!", jupiter::text("who")); else jupiter::toast("Hello, %s", jupiter::text("who")); }
    if (row->id == COUNT) { presses++; return JUPITER_REFRESH; }
    return JUPITER_STAY;
}

static bool start()
{
    jupiter::textSetting("who", "Say hello to", "world"); jupiter::toggle("loud", "Loud", false); jupiter::range("rows", "Rows", 1, 40, 12);
    JupiterPage p = { sizeof p, JUPITER_HOMEBREW, "Hello" }; p.detail = detail; p.fill = fill; p.act = act; return jupiter::page(p);
}
static void stop() {}
