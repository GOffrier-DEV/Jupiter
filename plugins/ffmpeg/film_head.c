/*
 * Film engine for the Xbox 360, made from ffplay (FFmpeg 9.0.2, fftools/ffplay.c)
 * Copyright (c) 2003 Fabrice Bellard. LGPL 2.1 or later, see FFmpeg's COPYING.LGPLv2.1
 * ffplay's queues, clocks, synchronisation and decoder loops are unchanged; film_core.py takes them from FFmpeg's source and puts them between film_head.c and film_tail.c.
 * New: reading through the console's own file calls, our decoders (libavutil/hwcontext_xenon.h), text subtitles, fast forward and back, the way to the screen (engine.cpp). Left out: filters, network, windows, wave display.
 */
#include "config.h"
#include <math.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "libavutil/avstring.h"
#include "libavutil/channel_layout.h"
#include "libavutil/downmix_info.h"
#include "libavutil/fifo.h"
#include "libavutil/hwcontext.h"
#include "libavutil/hwcontext_xenon.h"
#include "libavutil/imgutils.h"
#include "libavutil/mathematics.h"
#include "libavutil/mem.h"
#include "libavutil/opt.h"
#include "libavutil/pixdesc.h"
#include "libavutil/samplefmt.h"
#include "libavutil/time.h"
#include "libavformat/avformat.h"
#include "libavcodec/avcodec.h"
#include "libavcodec/jxh264.h"
#include "xenon/xenon.h"
#include "libswresample/swresample.h"
#include "film.h"
#define FILM_MOST 20                        /* finished pictures that may wait for the screen (ffplay: 3); how many really: stream_component_open */
void jxh_memories(int n);      /* how many lists H.264 may hold: before the decoder opens */
/* The reader and the sound's decoder share one hardware thread with a decoder's thread of lower priority, and that one may hold a lock which the display waits for: after 4 ms of work without a pause they leave it 1 ms */
static double busySince; static void breathe(double* since) { const double now = jff_now(); if (!*since) *since = now; else if (now - *since > 4) { jff_sleep(1000); *since = jff_now(); } }
static int ahead_ = 24; extern int film_starved, jx_os_short;      /* MB of packets read ahead; set when memory was asked for in vain (FFmpeg.cpp) */
#define MAX_QUEUE_SIZE (ahead_ << 20)       /* less when memory is short: stream_component_open */
#define READ_AHEAD 3.0                      /* s of packets that are enough (ffplay: 1) */
#define MIN_FRAMES 25
#define SDL_AUDIO_MIN_BUFFER_SIZE 512
#define SDL_AUDIO_MAX_CALLBACKS_PER_SEC 30
#define AV_SYNC_THRESHOLD_MIN 0.013         /* ffplay: 0.04. The picture is locked to the screen, so one refresh is worth correcting */
#define AV_SYNC_THRESHOLD_MAX 0.1
#define AV_SYNC_FRAMEDUP_THRESHOLD 0.1
#define AV_NOSYNC_THRESHOLD 10.0
#define SAMPLE_CORRECTION_PERCENT_MAX 10
#define AUDIO_DIFF_AVG_NB 20
#define SAMPLE_ARRAY_SIZE 2
