# The Guide of the old dashboard

`guide.xex` puts the Guide of Xbox 360 system version 6770 ("Blades") in the place of the console's own while the console runs. Jupiter loads it when a Blades look is chosen (System, Dashboard settings, Look). It stays while games run. Nothing on the console is changed for good: after a restart its own Guide is back.

**No file of the old system is in this repository or in a release.** Without them nothing happens. Whoever owns a copy makes them and puts them into `media\guide` beside Jupiter:

- `hud.xex`, `signin.xex`, `friends.xex`, `gamerprofile.xex`, `vk.xex`, `createprofile.xex`, `deviceselector.xex`, `feedback.xex`, `voicemail.xex`, `quickchat.xex`, `minimediaplayer.xex`: the programs, as they are
- the same names with `.xzp` (except hud): their pages, in the form that system version 17559 reads (package 3, page 8, text 2)
- `skin.xzp`, `hud.xzp`, `xam.xzp`, `card.xzp`, `shared.xzp`: the look, the Guide's pages, the frame, the gamer card and the shared pictures
- `font.xtt`: the old text font (its Latin one). Signs it lacks come from the console's own font. Without this file the Guide uses the console's font for everything

The converter for the pages is not part of the repository yet.

It works with system version 17559 only and checks that before it touches anything. If the old look is refused, the console's own Guide stays.

Not there: the picture of the Xbox camera in video messages, and Messenger, whose service is gone.

Build: `.\build.ps1` (Xbox 360 SDK). `-Trace` writes every message to the old programs to the debug output.
