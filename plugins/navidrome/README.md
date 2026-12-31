# Navidrome for Jupiter

Plays the music of your own [Navidrome](https://www.navidrome.org) server on the Xbox 360. It speaks the Subsonic API, so other servers with that API may work too, but only Navidrome has been tested.

The FFmpeg plugin has to be there as well: it turns the music into sound. Both come with Jupiter.

## Signing in

Open **Media > Network share > Navidrome** and enter the address, your user name and your password.

- **Address:** `192.168.1.20` is enough for a server at home with Navidrome's usual port. `192.168.1.20:4600`, `music.example.org` and `https://example.org/music` work too.
- **Your password is not kept.** The console keeps a token made from it, in a file only this console can read. **Sign out** deletes it.
- **A certificate you made yourself** is accepted after you say yes once. A server on the internet without https gets a warning first.

### Without the on-screen keyboard

Put a file `signin.ini` into `plugins\Navidrome`, for example by FTP, and start Jupiter:

```ini
server=192.168.1.20:4533
user=your name
password=your password
```

The plugin deletes the file once the sign-in has worked.

## What it does

- **Songs, artists and albums in Media > Music,** beside the ones on your drives. A song you have on a drive as well is shown once and played from the drive. At most 16,000 songs of the server are shown there; the plugin's own pages reach all of them.
- **On its own page:** search, shuffle everything, favourites, play lists, recently added, recently played, most played and top rated albums, artists, albums and genres
- **On a song:** A plays the list from there, X shuffles it, Y opens favourite, rating, play lists, the album and the artist
- **Play lists:** make, rename and delete them, add songs or whole albums, remove songs
- **Quality:** the original file, or MP3 with 320, 192 or 128 kbit/s made by the server, for a slow connection
- **Reports what you play,** so play counts and "recently played" are right and the server can scrobble. You can switch this off

Changes on the server are noticed within about five minutes, or at once with **Look for changes**.

It doesn't have internet radio or lyrics yet.

## Building

`build.ps1` builds it into `build\pack\Navidrome\build\Navidrome`. `test/test.sh` runs the part that talks to the server on a PC with Linux or WSL. With `read` it only reads from the server; `write` also makes a play list, stars and rates a song and reports a play, so use it only on a server for testing.

GPL-2.0-or-later. It contains [BearSSL](https://bearssl.org) (MIT) for https.
