<img src="assets/icon.svg" width="64" height="64" alt="">

# Jupiter

A dashboard for modded Xbox 360 consoles, set in the middle of a space war. Its five tabs are five planets, and moving between tabs flies you there.

![The Homebrew tab](docs/homebrew.jpg)
![Above the Media planet](docs/media.jpg)

Everything is drawn live on the console with vertical sync at 60 Hz. The interface, films and pictures have the resolution your console is set to, from 480p to 1080p; the battle itself is drawn in 720p. The interface stays small so you can see the battle.

## What it does

- **Games:** recently played, the disc, all games, and one list per type (Xbox 360, Arcade, Indie, Devkit, original Xbox, Kinect, demos). Types you have no games for stay hidden.
- **Homebrew:** a file manager, your homebrews and emulators, an FTP server, title updates, and starting any XEX
- **Media:** films, music and pictures from the hard drive, USB drives and media servers on your network. During a film, Y shows "Stats for nerds" and BACK lists the sound tracks and subtitles to choose from. Jupiter remembers the language you chose for the next film. Titles are shown in Latin, Cyrillic, Greek, Chinese, Japanese, Korean, Hebrew, Arabic, Thai and Hindi letters
- **Profile:** achievements, friends, messages, party and recent players, through the console's own Xbox LIVE functions
- **System:** temperatures, fan, storage, network, settings and power

## A fast start with automatic sign-in

If Jupiter is Dashlaunch's default program and the console signs your profile in automatically, the console stays on its splash screen until Xbox LIVE has answered: about 30 seconds. Dashlaunch's helper waits for that sign-in before it starts anything. Let Jupiter do it instead:

1. In Jupiter, sign in and switch on **Profile > Sign in automatically**.
2. In the console's own profile settings, switch its automatic sign-in off.

The scene then appears right after the start-up animation, and your profile is signed in while you are already in it. Jupiter only does this within two minutes of switching the console on, so signing out and coming back from a game leaves you signed out. Other programs that the console starts by itself will find nobody signed in.

## Plugins

Plugins add pages, buttons and tools to Jupiter. Copy a plugin's folder into `plugins` next to `jupiter.xex`, and switch it on or off under Homebrew > Plugins. A plugin that crashes
is switched off and Jupiter goes on. [Writing one](sdk/README.md) takes a few lines of C++.

## Install

You need a console that runs unsigned programs (RGH, JTAG or a devkit). Jupiter is developed on system version 17559.

1. Download the zip from the releases page.
2. Copy the `Jupiter` folder to the console, for example into `HDD:\Homebrew`. Keep `media` next to `jupiter.xex`. The FFmpeg plugin is already in its folder `plugins`; delete it there if you don't want it.
3. Start `jupiter.xex` from your current dashboard.

The FTP server is off until you turn it on. Jupiter makes up its password the first time, and shows it on the FTP page.

## Known limits

- The FFmpeg plugin plays H.264, MPEG-1, MPEG-2, WMV 7 to 9 and VC-1 films itself, with the subtitles inside the file and a choice of sound track. Interlaced films are made smooth automatically. Every other film, and every film from a media server, goes to the console's own player. Without the plugin that player does it all: WMV, MP4, M4V, MOV, AVI and MPG, with H.264, MPEG-4, MPEG-2 or VC-1 pictures.
- Pictures larger than 1920 x 1080, HEVC, VP9 and AV1 don't play. The plugin leaves out interlaced H.264 of the MBAFF kind above 720 x 576, which is too slow, and separate subtitle files. 10 bit H.264 needs the plugin. [Every format and limit](docs/CODECS.md).
- Without a plugin, music means MP3 and WMA. The [FFmpeg plugin](plugins/ffmpeg/README.md) adds over 200 decoders, from FLAC and AAC to Vorbis and Opus.
- Not tested yet: signing out, sending messages, the avatar editor, USB drives, deleting games, and the power options.

## Build

You need Windows, the Xbox 360 SDK (21256) with `XEDK` set, and nothing else for the program itself:

```powershell
cd xbox
.\build.ps1                          # build\jupiter.xex and build\media
.\release.ps1 -Version 1.3           # clean build and build\Jupiter-1.3.zip, with the FFmpeg plugin if it has been built
.\deploy.ps1 -Console <address>      # copies it to a console running XBDM
```

The scripts also read the console's address from `xbox\console.txt`, which git ignores.

The files in `xbox/media` are already made. The Node.js scripts in `xbox/tools` make most of them again. The PC tests, `xbox/tests/run.cmd`, `file.cmd`, `collide.cmd` and `size.cmd`, need Visual Studio 2022; `run.cmd` and `file.cmd` also need Node.js.

| Folder | What is in it |
|---|---|
| `xbox` | The console version. [MODULES.md](xbox/MODULES.md) explains the parts and the hardware rules |
| `sdk` | Write your own plugins: the [guide](sdk/README.md), the interface, build tools and two examples |
| `plugins` | Plugins that belong to Jupiter: [FFmpeg](plugins/ffmpeg/README.md) |
| `examples` | The browser prototypes it grew from. Open `examples/index.html` |

## Licence

GPL-2.0-or-later, see [LICENSE](LICENSE). Parts by others are listed in [COPYING.md](COPYING.md).
