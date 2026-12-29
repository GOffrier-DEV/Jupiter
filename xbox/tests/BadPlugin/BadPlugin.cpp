// For tests only: a plugin that does everything wrong, one row at a time. See src/plugins_test.h.
#include "jupiter_plugin.h"
JUPITER_PLUGIN("Bad plugin", "0.1", "Tests", "GPL-2.0-or-later", "Crashes on purpose")
static void fill(JupiterView* v, void*) { for (int i = 0; i < 600; i++) jupiter::add(v, "One of too many rows")->id = 0x12345; memset(v->title, 'x', sizeof v->title); }
static int act(const JupiterView*, const JupiterRow*, WORD button, void*) { if (button == JUPITER_X) return 77; *(volatile int*)4 = 1; return 0; }
static bool start()
{
    if (jupiter::toggle("a=b", "Bad key", true) || jupiter::range("n", "High below low", 5, 1, 3) || jupiter::page(99, "Nowhere", fill)) jupiter::log("WRONG: something bad was accepted");
    jupiter::toggle("on", "On", true); if (jupiter::toggle("on", "Twice", true)) jupiter::log("WRONG: the same key twice"); if (jupiter::setNumber("on", 9)) jupiter::log("WRONG: a value out of range"); return jupiter::page(JUPITER_HOMEBREW, "Bad page", fill, act);
}
static void stop() {}
