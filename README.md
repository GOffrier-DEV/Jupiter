<img src="assets/icon.svg" width="64" height="64" alt="">

# Jupiter

A dashboard for modded Xbox 360 consoles, set in the middle of a space war. Its five tabs are five planets, and moving between tabs flies you there.

![The Homebrew tab](docs/homebrew.jpg)
![Above the Media planet](docs/media.jpg)

Everything is drawn live on the console in 720p with vertical sync at 60 Hz. The interface stays small so you can see the battle.

## What it does

- **Games:** recently played, the disc, all games, and one list per type (Xbox 360, Arcade, Indie, Devkit, original Xbox, Kinect, demos). Types you have no games for stay hidden.
- **Homebrew:** a file manager, your homebrews and emulators, an FTP server, title updates, and starting any XEX
- **Media:** films, music and pictures from the hard drive, USB drives and media servers on your network
- **Profile:** achievements, friends, messages, party and recent players, through the console's own Xbox LIVE functions
- **System:** temperatures, fan, storage, network, settings and power

## Install

You need a console that runs unsigned programs (RGH, JTAG or a devkit). Jupiter is developed on system version 17559.

1. Download the zip from the releases page.
2. Copy the `Jupiter` folder to the console, for example into `HDD:\Homebrew`. Keep `media` next to `jupiter.xex`.
3. Start `jupiter.xex` from your current dashboard.

The FTP server is off until you turn it on. Jupiter makes up its password the first time, and shows it on the FTP page.

## Known limits

- Films play through the console's own decoders: WMV, MPEG-2 and what the system's extra codecs add. AAC sound, MP3 inside MP4, PCM AVI, TS and MKV don't play yet.
- WAV, FLAC and Opus music needs the [NXEfix](https://github.com/GOffrier-DEV/NXEFix) plugin.
- The Plugins page lists files from a `plugins` folder next to `jupiter.xex`, but nothing loads them yet.
- Not tested yet: signing in and out, sending messages, the avatar editor, USB drives, deleting games, and the power options.

## Build

You need Windows, the Xbox 360 SDK (21256) with `XEDK` set, and nothing else for the program itself:

```powershell
cd xbox
.\build.ps1                          # build\jupiter.xex and build\media
.\release.ps1 -Version 1.1           # clean build and build\Jupiter-1.1.zip
.\deploy.ps1 -Console <address>      # copies it to a console running XBDM
```

The scripts also read the console's address from `xbox\console.txt`, which git ignores.

The files in `xbox/media` are already made. The Node.js scripts in `xbox/tools` make most of them again. The PC tests, `xbox/tests/run.cmd`, `file.cmd` and `collide.cmd`, need Visual Studio 2022; `run.cmd` and `file.cmd` also need Node.js.

| Folder | What is in it |
|---|---|
| `xbox` | The console version. [MODULES.md](xbox/MODULES.md) explains the parts and the hardware rules |
| `examples` | The browser prototypes it grew from. Open `examples/index.html` |

## Licence

GPL-2.0-or-later, see [LICENSE](LICENSE). Parts by others are listed in [COPYING.md](COPYING.md).
