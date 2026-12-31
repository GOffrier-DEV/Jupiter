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
- **Music player:** while a song plays, a small player with its cover floats at the top of the screen, and START opens the large one. The console's own guide shows every song too, with working buttons and the same volume
- **Navidrome:** your own music server, side by side with the songs on your drives
- **Profile:** achievements, friends, messages, party and recent players, through the console's own Xbox LIVE functions
- **Discord:** your profile shows the game, film or song that runs on the console. Off until you switch it on
- **System:** temperatures, fan, storage, network and power, and the console's own settings: resolution, sound, language, clock, startup, shutdown, screen saver, remote control and the wired network
- **Blades look:** Jupiter as the first Xbox 360 dashboard, if you have a copy of its files. [More below](#the-blades-look)

## A fast start with automatic sign-in

If Jupiter is Dashlaunch's default program and the console signs your profile in automatically, the console stays on its splash screen until Xbox LIVE has answered: about 30 seconds. Dashlaunch's helper waits for that sign-in before it starts anything. Let Jupiter do it instead:

1. In Jupiter, sign in and switch on **Profile > Sign in automatically**.
2. In the console's own profile settings, switch its automatic sign-in off.

The scene then appears right after the start-up animation, and your profile is signed in while you are already in it. Jupiter only does this within two minutes of switching the console on, so signing out and coming back from a game leaves you signed out. Other programs that the console starts by itself will find nobody signed in.

## Discord

Jupiter can show on your Discord profile what the console is doing: the game with its official name, maker and picture from the Xbox LIVE catalogue, the film, or the song with its artist and album. In the menus it shows the Xbox 360 orb, with the kind of console, its system version, your gamertag and whether it is Gold or Silver.

1. Open **System > Discord** and switch on **Show what I do**.
2. Choose **Link account**. Open discord.com/activate on a phone or PC and enter the code from the TV. The console never sees your password.

- **No PC and no server in between.** The console talks to Discord itself. Jupiter may only show an activity and see your account's name; it can't read messages.
- **It goes on during games.** `presence.xex` stays in memory until you switch the console off. It is loaded only when the setting is on, and `launch.ini` is not changed.
- **It ends with the console.** When you turn the console off, the activity goes from your profile.
- **You choose what shows.** Games, films and music each have their own switch. The names of your films are sent to Discord as they are on the drive.
- **Album covers** are off until you switch them on. The console then looks the cover up by the numbers in the song's tags: the recording's ISRC at Deezer and the MusicBrainz release number at the Cover Art Archive. When that gives nothing, it asks the public music searches of Apple and Deezer, which tells them the artist, the album and the title. A song it doesn't find keeps the green notes.
- **Unlinking** is on the same page, or in Discord under Settings > Authorized Apps.

## Navidrome

Jupiter plays the music of your own [Navidrome](https://www.navidrome.org) server. Its songs, artists and albums appear in **Media > Music** beside the ones on your drives. The plugin comes with Jupiter, and so does the FFmpeg plugin it needs to play them.

1. Open **Media > Network share > Navidrome**.
2. Enter the server's address, for example `192.168.1.20:4533` or `music.example.org`, your user name and your password, and choose **Sign in**.

The same page has search, play lists, favourites, ratings, recently added and most played albums, genres, and the sound quality. [More about it](plugins/navidrome/README.md), also how to sign in with a small file instead of the on-screen keyboard.

## The Blades look

Jupiter can look like the first Xbox 360 dashboard, the "Blades" of system version 6770: its blades, pages, music player, message pop-ups and sounds, and its old Guide. **None of its files are in this repository or in a release**, because they belong to Microsoft. Without them this look isn't offered, and Jupiter stays as it is.

Official Xbox 360 themes work in it: choose one in the old Guide, and its pictures lie behind the blades.

- [One command](guide/README.md#making-the-files) makes all of them from your own copy of 6770, in about a minute.
- [The old Guide](guide/README.md) works on system version 17559 only, and a restart brings the console's own Guide back.
- With the files in `media`, choose the look under **System > Dashboard settings > Look**.

## Plugins

Plugins add pages, buttons and tools to Jupiter. Copy a plugin's folder into `plugins` next to `jupiter.xex`, and switch it on or off under Homebrew > Plugins. A plugin that crashes
is switched off and Jupiter goes on. [Writing one](sdk/README.md) takes a few lines of C++.

## Install

You need a console that runs unsigned programs (RGH, JTAG or a devkit). Jupiter is developed on system version 17559.

1. Download the zip from the releases page.
2. Copy the `Jupiter` folder to the console, for example into `HDD:\Homebrew`. Keep `media`, `presence.xex` and `guide.xex` next to `jupiter.xex`. The FFmpeg and Navidrome plugins are already in its folder `plugins`; delete them there if you don't want them.
3. Start `jupiter.xex` from your current dashboard.

The FTP server is off until you turn it on. Jupiter makes up its password the first time, and shows it on the FTP page.

## Known limits

- The FFmpeg plugin plays H.264, MPEG-1, MPEG-2, WMV 7 to 9 and VC-1 films itself, with the subtitles inside the file and a choice of sound track. Interlaced films are made smooth automatically. Every other film, and every film from a media server, goes to the console's own player. Without the plugin that player does it all: WMV, MP4, M4V, MOV, AVI and MPG, with H.264, MPEG-4, MPEG-2 or VC-1 pictures.
- HEVC, VP9 and AV1 don't play. H.264 films larger than 1080p, such as 1440p and 4K, need the plugin and don't play smoothly. The plugin leaves out interlaced H.264 of the MBAFF kind above 720 x 576, which is too slow, and separate subtitle files. 10 bit H.264 needs the plugin. [Every format and limit](docs/CODECS.md).
- Without a plugin, music means MP3 and WMA. The [FFmpeg plugin](plugins/ffmpeg/README.md) adds over 200 decoders, from FLAC and AAC to Vorbis and Opus.
- Family settings and wireless networks open the stock dashboard.
- Not tested yet: setting the clock, changing the network settings to other values, signing out, sending messages, the avatar editor, USB drives, deleting games, and the power options.

## How fast the film engine is

The table shows how many frames per second the FFmpeg plugin can decode at 1920 x 1080. A film needs 24 to 60, so anything above that is reserve. For comparison it also shows [Digiex/FFmpeg-xenon](https://github.com/Digiex/FFmpeg-xenon), another version of FFmpeg for the Xbox 360.

| Video format | Jupiter (frames per second) | Digiex (frames per second) | Difference |
|---|---|---|---|
| H.264 | 94.9 | 29.8 | Jupiter 3.2 times faster |
| VC-1 | 122.6 | 48.9 | Jupiter 2.5 times faster |
| WMV 9 | 123.2 | 50.4 | Jupiter 2.4 times faster |
| WMV 8 | 38.6 | 21.1 | Jupiter 1.8 times faster |
| WMV 7 | 40.2 | 31.8 | Jupiter 1.3 times faster |
| MPEG-2 | 178.5 | 76.9 | Jupiter 2.3 times faster |
| MPEG-2, interlaced | 172.2 | 48.2 | Jupiter 3.6 times faster |
| MPEG-1 | 173.6 | 60.6 | Jupiter 2.9 times faster |
| H.264, interlaced (MBAFF) | not supported at this size | 24.3 | only Digiex |

Digiex also decodes HEVC, VP8, VP9, MPEG-4 (DivX, Xvid) and a few older formats. Jupiter's film engine doesn't have these yet.

- **The test is an easy one.** It decodes a short computer-made clip at about 6 Mbit/s and doesn't show it on screen. Real films are harder: an H.264 film clip at 33 Mbit/s decodes at 65.4 frames per second.
- **The comparison is not exact.** Digiex's numbers are the ones it publishes; we didn't measure them ourselves. Its clips were made the same way, but they aren't the same files.
- **Jupiter uses the graphics chip** for H.264, VC-1 and WMV 9. Digiex uses only the processor.

[All results and how they were measured](https://github.com/GOffrier-DEV/FFmpeg/blob/xenon/XENON.md#how-fast)

## Build

You need Windows, the Xbox 360 SDK (21256) with `XEDK` set, and nothing else for the program itself:

```powershell
cd xbox
.\build.ps1                          # build\jupiter.xex and build\media
.\release.ps1 -Version 1.6.3         # clean build and build\Jupiter-1.6.3.zip, with the Navidrome plugin, and the FFmpeg plugin if it has been built
..\presence\build.ps1               # build\presence.xex, the part that talks to Discord; needs Node.js and git the first time
.\deploy.ps1 -Console <address>      # copies it to a console running XBDM
```

The scripts also read the console's address from `xbox\console.txt`, which git ignores.

The files in `xbox/media` are already made. The Node.js scripts in `xbox/tools` make most of them again. The PC tests, `xbox/tests/run.cmd`, `file.cmd`, `collide.cmd` and `size.cmd`, need Visual Studio 2022; `run.cmd` and `file.cmd` also need Node.js.

| Folder | What is in it |
|---|---|
| `xbox` | The console version. [MODULES.md](xbox/MODULES.md) explains the parts and the hardware rules |
| `sdk` | Write your own plugins: the [guide](sdk/README.md), the interface, build tools and two examples |
| `plugins` | Plugins that belong to Jupiter: [FFmpeg](plugins/ffmpeg/README.md) and [Navidrome](plugins/navidrome/README.md) |
| `presence` | `presence.xex`, which talks to Discord, and its PC test `test.sh` |
| `guide` | `guide.xex`, which brings the Guide of the first dashboard back for the [Blades look](#the-blades-look) |
| `examples` | The browser prototypes it grew from. Open `examples/index.html` |

## Licence

GPL-2.0-or-later, see [LICENSE](LICENSE). Parts by others are listed in [COPYING.md](COPYING.md).
