# The Guide of the old dashboard

`guide.xex` puts the Guide of Xbox 360 system version 6770 ("Blades") in the place of the console's own while the console runs. Jupiter loads it when a Blades look is chosen (System, Dashboard settings, Look). It stays while games run. Nothing on the console is changed for good: after a restart its own Guide is back.

**No file of the old system is in this repository or in a release.** Without them nothing happens. Whoever owns a copy [makes them](#making-the-files); they belong into `media\guide` beside Jupiter:

- `hud.xex`, `signin.xex`, `friends.xex`, `gamerprofile.xex`, `vk.xex`, `createprofile.xex`, `deviceselector.xex`, `feedback.xex`, `voicemail.xex`, `quickchat.xex`, `minimediaplayer.xex`: the programs, as they are
- the same names with `.xzp` (except hud): their pages, in the form that system version 17559 reads (package 3, page 8, text 2)
- `skin.xzp`, `hud.xzp`, `xam.xzp`, `card.xzp`, `shared.xzp`: the look, the Guide's pages, the frame, the gamer card and the shared pictures
- `font.xtt`: the old text font (its Latin one). Signs it lacks come from the console's own font. Without this file the Guide uses the console's font for everything

## Making the files

You need a Windows PC with [Node.js](https://nodejs.org), git, the [.NET SDK](https://dotnet.microsoft.com/download) 8 or later and XexTool by xorloser, and a folder with your copy of system version 6770:

- the base files `xam.xex`, `hud.xex`, `huduiskin.xex` and the other programs of that version, with `xenonclatin.xtt` and `xenonjklatin.xtt`, in the folder itself or in `fsdata`
- the system update `su20076000_00000000` of 6770

```powershell
node guide\convert\convert.mjs <folder of 6770> --xextool <path of xextool.exe>
```

This fills `xbox\media` with `blades.bin`, `blades_font.bin` and the folder `guide`. Copy these into `media` beside `jupiter.xex` and choose the look under System, Dashboard settings, Look. `--out <folder>` puts them somewhere else. Everything in between goes to `guide\convert\work`, which you can delete afterwards.

The script patches the programs, takes their pages apart and rewrites them for the newer system. Pictures, sounds and programs stay as they are. The pages go through [XUIHelper](https://github.com/SGCSam/XUIHelper) (GPL-3.0), which the script fetches and builds with the fixes in `xuihelper.patch`. A few pages of the old dashboard can't be read; the script lists them, and Jupiter doesn't need them.

It works with system version 17559 only and checks that before it touches anything. If the old look is refused, the console's own Guide stays.

Not there: the picture of the Xbox camera in video messages, and Messenger, whose service is gone.

Build: `.\build.ps1` (Xbox 360 SDK). `-Trace` writes every message to the old programs to the debug output.
