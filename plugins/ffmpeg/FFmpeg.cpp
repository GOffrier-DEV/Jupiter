// FFmpeg's audio decoders for Jupiter's music player. FFmpeg itself is behind wrap.h; configure.sh and build.ps1 build it.
#include "jupiter_plugin.h"
#include <stdlib.h>
#include "wrap.h"
#include "films.h"
JUPITER_PLUGIN("FFmpeg", "1.1", "GOffrier-DEV", "GPL-2.0-or-later", "Music and films in formats the console does not know, with FFmpeg 9.0.2")

extern "C"
{
void* jff_alloc(unsigned n) { return malloc(n ? n : 1); } void* jff_again(void* p, unsigned n) { return realloc(p, n ? n : 1); } void jff_free(void* p) { free(p); }
void jff_stop(const char* why) { jupiter::log("%s", why); RaiseException(0xE0FF0001, EXCEPTION_NONCONTINUABLE, 0, NULL); } void jff_log(const char* t) { char s[256]; strcpy_s(s, t); const size_t n = strlen(s); if (n && s[n - 1] == '\n') s[n - 1] = 0; jupiter::log("%s", s); }
}
static void latin(char* to, int cap, const char* s)                     // UTF-8 to Latin-1
{
    int n = 0; while (*s && n + 1 < cap) { BYTE c = (BYTE)*s++; if (c >= 0xC0) { DWORD v = c >= 0xF0 ? c & 7 : c >= 0xE0 ? c & 15 : c & 31; while ((*s & 0xC0) == 0x80) v = v << 6 | (*s++ & 63); c = v < 256 ? (BYTE)v : v == 0x2019 || v == 0x2018 ? '\'' : v == 0x201C || v == 0x201D ? '"' : v == 0x2013 || v == 0x2014 ? '-' : '?'; } to[n++] = (char)c; } to[n] = 0;
}
static void* open(const JupiterStream* in, JupiterSound* about, void*)
{
    JffIn i = { in->user, in->read, in->seek, in->size, in->speakers }; JffAbout a; int e = 0; EnterCriticalSection(&gate); void* h = jff_open(&i, in->name, &a, &e); LeaveCriticalSection(&gate); if (!h) { jupiter::log("%s cannot be played (%d)", in->name, e); return NULL; }
    about->rate = 48000; about->channels = a.channels; about->ms = a.ms; about->track = a.track; about->disc = a.disc; latin(about->title, sizeof about->title, a.title); latin(about->artist, sizeof about->artist, a.artist); latin(about->album, sizeof about->album, a.album); latin(about->format, sizeof about->format, a.format); return h;
}
static int read(void* h, short* to, int frames) { return jff_read(h, to, frames); }
static int seek(void* h, int ms) { return jff_seek(h, ms); }
static void close(void* h) { EnterCriticalSection(&gate); jff_close(h); LeaveCriticalSection(&gate); }

static bool start()
{
    static bool made; if (!made) { InitializeCriticalSection(&gate); made = true; }
    // names that mean sound; films and pictures are left out, and names other programs use for something else
    static const char* const kFiles = "aac;m4a;m4b;m4r;mp4a;mp1;mp2;mpa;mp3;mpga;ogg;oga;spx;opus;flac;fla;wav;wave;w64;rf64;aif;aiff;aifc;caf;au;snd;voc;8svx;ac3;eac3;ec3;dts;dtshd;dtsma;mlp;thd;truehd;mka;weba;ape;apl;mac;tak;tta;wv;ofr;shn;la;als;"
        "mpc;mp+;mpp;wma;ra;ram;amr;awb;3ga;evrc;qcp;gsm;sln;g722;g723_1;g729;g726;aa;aax;oma;omg;aa3;at3;at9;dsf;dff;wsd;dfpwm;osq;bonk;rka;wavarc;ac4;aptx;aptxhd;sbc;msbc;lc3;loas;latm;adts;nist;sph;ircam;sf;pvf;avr;act;vqf;vql;vqe;"
        "adx;ahx;hca;adp;dtk;ads;ss2;afc;apc;ast;bfstm;bcstm;brstm;bcwav;fsb;fwse;genh;idsp;iss;msf;mca;mtaf;musx;nsp;psxstr;rsd;rso;sdx2;svag;svs;vag;vpk;xvag;xwma;xma;xa;xmd;ea;sds;sdx;nut;cdata;fap;paf;aea;acm;hcom;qoa;boa;apac;ftr;al;ul;aix;binka;c2;302;daud;dss;722;tco;rco;g728;ivr;laf;m2a;son;way;wa;sdns;isma;bit";
    JupiterDecoder d; memset(&d, 0, sizeof d); d.size = sizeof d; d.name = "FFmpeg"; d.files = kFiles; d.open = open; d.read = read; d.seek = seek; d.close = close; jupiter::log("%d decoders", jff_decoders()); return jupiter::decoder(d) && startFilms();
}
static void stop() {}
