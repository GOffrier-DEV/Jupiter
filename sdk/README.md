# Writing a plugin for Jupiter

A plugin adds things to Jupiter: pages in any of the five tabs, pages for kinds of files in the file manager, buttons, settings and work in the background. It's a
normal Xbox 360 module in C++, so it can use everything in the SDK. You need the Xbox 360 SDK (21256) with `XEDK` set.

## Your first plugin

```powershell
.\new-plugin.ps1 MyPlugin -Author "Your name" -Licence MIT
.\build-plugin.ps1 MyPlugin -Console 192.168.1.20
```

The second line builds it and copies it to a console running XBDM. Jupiter finds it within seconds, and loads it again every time you send a new build. You don't
have to restart anything. Without XBDM, copy the folder `MyPlugin\build\MyPlugin` into `plugins` next to `jupiter.xex`, for example by FTP.

This is a whole plugin:

```cpp
#include "jupiter_plugin.h"
JUPITER_PLUGIN("Dice", "1.0", "Your name", "MIT", "Rolls a die")

static void fill(JupiterView* v, void*) { strcpy_s(v->a, "Roll"); jupiter::add(v, "Roll the die"); }
static int act(const JupiterView*, const JupiterRow*, WORD, void*) { jupiter::toast("You rolled %d", GetTickCount() % 6 + 1); return JUPITER_STAY; }
static bool start() { return jupiter::page(JUPITER_HOMEBREW, "Dice", fill, act); }
static void stop() {}
```

## What it says about itself

`JUPITER_PLUGIN` takes a name, version, author, licence and one line about it. The first four are required: without them it doesn't compile, and Jupiter refuses it.
The build date comes from the compiler. Jupiter shows all of this under Homebrew > Plugins.

- **Version:** numbers and dots, like `1.2`
- **Licence:** its short name, like `MIT` or `GPL-2.0-or-later`. Put the full text into `LICENSE.txt` next to your source. It's copied along

## What it can do

| In `start()` | |
|---|---|
| `jupiter::page(place, name, fill, act)` | A page at the end of a tab: `JUPITER_GAMES`, `JUPITER_HOMEBREW`, `JUPITER_MEDIA`, `JUPITER_PROFILE`, `JUPITER_SYSTEM`. `JUPITER_NETWORK` puts it at the top of Media > Network share, `JUPITER_MUSIC` at the end of Media > Music while `detail()` writes something |
| `jupiter::filePage("txt;ini", name, fill, act)` | A page for those files. It's offered in the file manager, and `v->arg` is the file's path |
| `jupiter::button(place, name, act)` | A row that does something at once |
| `jupiter::toggle`, `choice`, `range`, `textSetting` | Settings. Jupiter shows, checks and saves them; read them with `jupiter::number(key)` and `jupiter::text(key)` |
| `jupiter::decoder(d)` | New formats for the music player. Their files appear under Media > Music and play like all others. See [plugins/ffmpeg](../plugins/ffmpeg/FFmpeg.cpp) |
| `jupiter::music(m)` | Songs from somewhere else, a server for example. `songs()` puts them into Media > Music, `play()` plays a list. Your plugin delivers the bytes, a decoder makes sound of them. See [plugins/navidrome](../plugins/navidrome/Navidrome.cpp) |
| `jupiter::films(f)` | Films the console's player cannot open, or whose sound it cannot decode. For those who know Media Foundation, see [films.cpp](../plugins/ffmpeg/films.cpp). `f.engine` can replace that player altogether, see `JupiterFilmEngine` in [jupiter_plugin.h](jupiter_plugin.h) and [engine.cpp](../plugins/ffmpeg/engine.cpp) |
| `jupiter::listen(fn)` | Events: once a second, another tab, a changed setting, Jupiter is closing |
| `jupiter::idle(fn)` | Longer work in slices of 100 ms at most, while nothing else is going on |

| Anywhere | |
|---|---|
| `add`, `opens`, `caption`, `fail`, `image` | Rows, rows that open another page, captions, an error, a picture for a row |
| `toast`, `ask`, `progress`, `keyboard` | Talk to the user |
| `read`, `write`, `folder` | Files. `folder()` is your plugin's own folder. What is in `data` next to your source is copied there |
| `launch`, `refresh`, `log`, `visibleTab` | Start a program, show changes, debug output |
| `network`, `songs`, `play` | Start the network for sockets of your own; hand over songs; play them |

[jupiter_plugin.h](jupiter_plugin.h) describes each one. For an icon, a changing line below the name, or `open()`, fill in a `JupiterPage` yourself.

- [examples/Hello](examples/Hello/Hello.cpp): a page, a page below it, a button and settings
- [examples/TextViewer](examples/TextViewer/TextViewer.cpp): a page for text files

## Rules

- Jupiter calls you on one thread that never draws. You may read files or wait for the user there. Own threads are fine for `log`, `toast`, `refresh`, `visibleTab`,
  `network` and `songs` only, and `stop()` has to end them.
- A plugin can have as many source files as you like. `JUPITER_PLUGIN` stands in one of them.
- `stop()` is also called when a new build arrives or the user switches the plugin off. Close what you opened.
- Files go through the console's own functions, `CreateFile`, `ReadFile` and `WriteFile`, or `jupiter::read` and `jupiter::write`, which use them. The build refuses a
  plugin that uses `fopen`, `open` or C++ file streams.
- Row ids are 1 to 65535. Text is Latin-1 or UTF-8.
- Memory you get from `read` goes back with `release`.

## When something goes wrong

- A plugin that faults is switched off, and Jupiter goes on. The debug output says where: `PLUGIN name fault C0000005 at 85901234`. Look the address up in
  `build\obj\name.map`. This covers Jupiter's calls into your plugin, not threads you start yourself.
- If Jupiter goes down while a plugin starts, that plugin is skipped the next time.
- Holding LB and RB while Jupiter starts switches all plugins off for that session.
- With a debugger connected, the console repeats a memory fault for ever instead of handing it to Jupiter.

## Addresses

The console loads a module only at the address it was linked for. `build-plugin.ps1` therefore builds every plugin twice, for two addresses made from its name:
`Name.xex` and `Name.alt.xex`. Jupiter uses the one that is free. Always copy both. For a plugin larger than a few megabytes, choose an address between 0x84000000 and 0x8BFF0000
yourself with `-Base`.

## Versions of the interface

`JUPITER_API` goes up when something is added. What exists doesn't change, so a plugin keeps working with newer versions of Jupiter. One built for a newer interface
than Jupiter has is refused with a message.
