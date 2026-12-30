/* Films made of pieces whose clock begins again (.vob of a DVD with several titles, recordings joined to one .ts). FFmpeg takes the length from the first and the last time in the file and looks for places by time: both are nonsense there.
 * scan_pieces reads the clock of the container (pack headers, PCR) at some places before anything is decoded. When it runs backwards somewhere, or far too fast, the places around it are looked at more closely, and a map comes out: place in the file -> time in the film.
 * Then the length comes from the map, jumps go to a place in the file, and every packet gets a time that keeps rising (one_line). All other films stay as FFmpeg has them, except that a clock found to begin again while playing does not take the film's time back with it. Included by film_tail.c */
enum { MARKS = 200, GRID = 16, LOOK = 65536 }; static const int64_t WRAP = 1LL << 33, FASTEST = 100000000 / 8;      /* clock: 90 kHz, 33 bits. bytes per s that no such file has */
struct Mark { int64_t pos, clock, at; int whole; };                         /* at: time in the film; whole: from the mark before to here the clock runs on */
static struct { int on, ts, pid, n, reads; int64_t lead, length, end; double rate /* bytes per tick */; uint8_t* b; struct Mark m[MARKS]; double limit; } map;
static struct { int set, was; int64_t off, before, ref, last[2]; int key; } line;      /* one_line. key: packets of pictures are left out until a key picture */
static int64_t ticks(int64_t from, int64_t to) { const int64_t d = (to - from) & (WRAP - 1); return d > WRAP / 2 ? d - WRAP : d; }
static int64_t pack_clock(const uint8_t* p, const uint8_t* end, int64_t* where, int64_t base, int last)
{
    int64_t t = -1; for (; p + 14 <= end; p++) if (!p[0] && !p[1] && p[2] == 1 && p[3] == 0xBA) {
        const uint8_t* q = p + 4; int64_t c; if ((q[0] & 0xC4) == 0x44 && q[2] & 4 && q[4] & 4) c = (int64_t)(q[0] >> 3 & 7) << 30 | (int64_t)(q[0] & 3) << 28 | q[1] << 20 | (q[2] >> 3) << 15 | (q[2] & 3) << 13 | q[3] << 5 | q[4] >> 3;
        else if ((q[0] & 0xF1) == 0x21 && q[2] & 1 && q[4] & 1) c = (int64_t)(q[0] >> 1 & 7) << 30 | q[1] << 22 | (q[2] >> 1) << 15 | q[3] << 7 | q[4] >> 1; else continue;
        t = c; *where = base + (p - map.b); if (!last) return t; p += 13; }
    return t;
}
static int64_t transport_clock(const uint8_t* p, const uint8_t* end, int64_t* where, int64_t base, int last)
{
    static const int sizes[] = { 188, 192, 204 }; int64_t t = -1; for (int k = 0; k < 3; k++) { const int s = sizes[k]; for (int o = 0; o < s; o++) { int i = 0; while (i < 8 && p + o + i * s < end && p[o + i * s] == 0x47) i++; if (i < 8) continue;
        for (const uint8_t* q = p + o; q + 188 <= end; q += s) { const int pid = (q[1] & 31) << 8 | q[2]; if (q[0] != 0x47) break; if (!(q[3] & 0x20) || q[4] < 7 || !(q[5] & 0x10) || (map.pid >= 0 && pid != map.pid)) continue; map.pid = pid; t = (int64_t)q[6] << 25 | q[7] << 17 | q[8] << 9 | q[9] << 1 | q[10] >> 7; *where = base + (q - map.b); if (!last) return t; }
        return t; } }
    return t;
}
/* the first clock at or behind pos; last: the last one before the end of the file */
static int clock_near(int64_t pos, int last, struct Mark* to)
{
    memset(to, 0, sizeof *to); if (last) pos = FFMAX(in.size - LOOK, 0); for (int i = 0; i < 16; i++) {
        int n; int64_t t; if (pos >= in.size || map.reads > 400) return 0; map.reads++; n = jx_file_read(in.file, pos, map.b, LOOK); if (n < 16) return 0;
        t = map.ts ? transport_clock(map.b, map.b + n, &to->pos, pos, last) : pack_clock(map.b, map.b + n, &to->pos, pos, last); if (t >= 0) { to->clock = t; return 1; }
        if (last) { if (!pos) return 0; pos = FFMAX(pos - LOOK + 256, 0); } else pos += LOOK - 256; }
    return 0;
}
static int too_fast(const struct Mark* a, const struct Mark* b) { const int64_t d = ticks(a->clock, b->clock); return d < 0 || (b->pos - a->pos > 262144 && (b->pos - a->pos) * 90000. > (double)d * FASTEST); }
static int runs_on(const struct Mark* a, const struct Mark* b)
{
    const int64_t d = ticks(a->clock, b->clock), n = b->pos - a->pos; if (too_fast(a, b)) return 0; return n <= 2 * LOOK || (d * map.rate > n / 3. && d * map.rate < n * 3.) || (n <= 1 << 20 && d < 60 * 90000);
}
static void add_mark(struct Mark m, int whole) { const struct Mark* a = &map.m[map.n - 1]; if (map.n == MARKS) return; m.whole = whole; m.at = a->at + (whole ? ticks(a->clock, m.clock) : (int64_t)((m.pos - a->pos) / map.rate)); map.m[map.n++] = m; }
static void closer(struct Mark a, struct Mark b, int deep)
{
    struct Mark c; const int more = MARKS - map.n > 40 + deep && jff_now() < map.limit && !(film && film->abort_request); if (runs_on(&a, &b)) { add_mark(b, 1); return; } if (!more || b.pos - a.pos <= FFMAX(3 * LOOK, in.size / 2000) || !clock_near((a.pos + b.pos) / 2, 0, &c) || c.pos >= b.pos || c.pos <= a.pos) { add_mark(b, 0); return; } closer(a, c, deep + 1); closer(c, b, deep + 1);
}
static int by_size(const void* a, const void* b) { const double x = *(const double*)a, y = *(const double*)b; return (x > y) - (x < y); }
static void scan_pieces(AVFormatContext* ic, int v)
{
    struct Mark g[GRID + 1]; double r[2 * GRID]; int n = 0, k = 0, bad = 0; const double begun = jff_now(); memset(&map, 0, sizeof map); memset(&line, 0, sizeof line); map.ts = !strcmp(ic->iformat->name, "mpegts"); map.limit = begun + 3000;      /* ms; a slow disk makes the map coarser, not the start longer */ if ((!map.ts && strcmp(ic->iformat->name, "mpeg")) || in.size < 1 << 20 || !(map.b = av_malloc(LOOK))) return;
    { const AVProgram* p = av_find_program_from_stream(ic, NULL, v); map.pid = p && p->pcr_pid > 0 && p->pcr_pid < 8191 ? p->pcr_pid : -1; }
    if (!clock_near(0, 0, &g[0]) || !clock_near(0, 1, &g[GRID]) || g[GRID].pos <= g[0].pos) goto done; for (int i = 1; i < GRID; i++) { if (!clock_near(g[0].pos + (g[GRID].pos - g[0].pos) * i / GRID, 0, &g[i]) || g[i].pos >= g[GRID].pos) goto done; }
    for (n = 1; n <= GRID; n++) { bad += too_fast(&g[n - 1], &g[n]); } if (!bad) goto done;
    for (int i = 0; i < GRID; i++) { struct Mark c; if (g[i + 1].pos - g[i].pos > 2 << 20 && clock_near(g[i].pos + (1 << 20), 0, &c) && c.pos > g[i].pos && !too_fast(&g[i], &c)) r[k++] = (c.pos - g[i].pos) / (double)ticks(g[i].clock, c.clock); else if (g[i + 1].pos > g[i].pos && !too_fast(&g[i], &g[i + 1])) r[k++] = (g[i + 1].pos - g[i].pos) / (double)ticks(g[i].clock, g[i + 1].clock); }
    if (k) qsort(r, k, sizeof *r, by_size); map.rate = k ? r[k / 2] : 6e6 / 8 / 90000; map.m[0] = g[0]; map.n = 1; for (int i = 1; i <= GRID; i++) closer(g[i - 1], g[i], 0);
    map.on = 1; map.lead = ic->start_time == AV_NOPTS_VALUE ? 0 : ticks(g[0].clock, av_rescale(ic->start_time, 9, 100)); if (map.lead < 0 || map.lead > 3 * 90000) map.lead = 27000;      /* the clock runs ahead of the pictures it brings */
    map.end = in.size; map.length = map.m[map.n - 1].at; if (map.length < 9000) { map.on = 0; goto done; } ic->start_time = 0; ic->duration = av_rescale(map.length, 100, 9); ic->bit_rate = (int64_t)(in.size * 8. * 90000 / map.length); { int joints = 0; for (int i = 1; i < map.n; i++) joints += !map.m[i].whole; av_log(NULL, AV_LOG_ERROR /* or it is not written */, "the film's clock begins again in %d places: %d s long, found with %d looks in %d ms\n", joints, (int)(map.length / 90000), map.reads, (int)(jff_now() - begun)); }
done:
    av_freep(&map.b);
}
static int64_t at_place(int64_t pos, int64_t clock)                          /* where in the film: by the clock where it runs on, else by the place alone */
{
    int i = 0; const struct Mark *a, *b; while (i < map.n - 2 && map.m[i + 1].pos <= pos) i++; a = &map.m[i]; b = a + 1; if (b->whole) { const int64_t t = a->at + ticks(a->clock, clock) - map.lead; if (t > a->at - 2 * 90000 && t < b->at + 3 * 90000) return t; }
    return a->at + (int64_t)((b->at - a->at) * av_clipd((pos - a->pos) / (double)FFMAX(b->pos - a->pos, 1), 0, 1));
}
static int64_t place_of(int64_t t)                                           /* the other way: a place a little before t */
{
    int i = 0; struct Mark lo, hi, c; t = av_clip64(t, 0, map.length); while (i < map.n - 2 && map.m[i + 1].at <= t) i++; lo = map.m[i]; hi = map.m[i + 1]; if (!hi.whole || !(map.b = av_malloc(LOOK))) return lo.pos + (int64_t)((hi.pos - lo.pos) * av_clipd((t - lo.at) / (double)FFMAX(hi.at - lo.at, 1), 0, 1));
    map.reads = 0; for (int k = 0; k < 10 && t - lo.at > 45000 && hi.pos - lo.pos > 2 * LOOK; k++) { const int64_t p = lo.pos + (int64_t)((hi.pos - lo.pos) * (k & 1 ? .5 : av_clipd((t - 22500 - lo.at) / (double)FFMAX(hi.at - lo.at, 1), .02, .98))); if (!clock_near(p, 0, &c) || c.pos >= hi.pos || c.pos <= lo.pos) { hi.pos = p; continue; } c.at = map.m[i].at + ticks(map.m[i].clock, c.clock); if (c.at <= t) lo = c; else hi = c; }
    av_freep(&map.b); return lo.pos;
}
static int go_to(AVFormatContext* ic, int64_t to, int64_t most, int flags)      /* avformat_seek_file for this film. to: AV_TIME_BASE */
{
    int e; if (!map.on) { e = avformat_seek_file(ic, -1, INT64_MIN, to, most, flags); if (e >= 0) memset(&line, 0, sizeof line); return e; }
    { const int64_t t = av_rescale(to, 9, 100); int64_t p; const int h264 = film && film->video_st && film->video_st->codecpar->codec_id == AV_CODEC_ID_H264; p = place_of(t - (scan ? 0 : h264 ? 3 * 90000 : 90000)); e = av_seek_frame(ic, -1, p, AVSEEK_FLAG_BYTE); }
    if (e >= 0) { memset(&line, 0, sizeof line); line.key = 300; } return e;
}
static int fits(int64_t x, int k) { return map.on ? (line.last[k] == AV_NOPTS_VALUE || x >= line.last[k]) && x > line.ref - 2 * 90000 && x < line.ref + 2 * 90000 : x > line.ref - 10 * 90000 && x < line.ref + 60 * 90000; }
static void one_line(AVFormatContext* ic, AVPacket* p, int k)                /* k: 0 picture, 1 sound, 2 subtitles, which only follow */
{
    int64_t raw, x, d = 0; const AVStream* s = ic->streams[p->stream_index]; if (!(ic->iformat->flags & AVFMT_TS_DISCONT) || s->time_base.num != 1 || s->time_base.den != 90000 || (p->dts == AV_NOPTS_VALUE && p->pts == AV_NOPTS_VALUE)) return;
    raw = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts; if (p->dts != AV_NOPTS_VALUE && p->pts != AV_NOPTS_VALUE) d = map.on ? ticks(p->dts, p->pts) : p->pts - p->dts; if (map.on) raw &= WRAP - 1;
    if (!line.set) { line.set = 1; line.last[0] = line.last[1] = AV_NOPTS_VALUE; line.off = map.on ? at_place(p->pos, raw) - raw : 0; line.ref = raw + line.off; } x = raw + line.off;
    if (k == 2) { if (!fits(x, 0) && line.was) x = raw + line.before; } else if (fits(x, k)) { line.last[k] = x; line.ref = FFMAX(line.ref, x); }
    else if (line.was && raw + line.before > line.ref - 3 * 90000 && raw + line.before < line.ref + 3 * 90000) x = raw + line.before;      /* the last packet from before the joint, which the parser gives only now */
    else {                                                                   /* the clock has begun again: this packet follows the last one of its kind */
        const int64_t to = line.last[k] != AV_NOPTS_VALUE ? line.last[k] + (k ? (p->duration > 0 ? p->duration : 2880) : (int64_t)(90000 / (fps > 0 ? fps : 25))) : line.ref; line.before = line.off; line.was = 1; line.off = to - raw; line.last[!k] = AV_NOPTS_VALUE; line.last[k] = line.ref = x = to; av_log(NULL, AV_LOG_ERROR, "the film's clock begins again at %d s\n", (int)(to / 90000)); }
    if (p->dts != AV_NOPTS_VALUE) p->dts = x; if (p->pts != AV_NOPTS_VALUE) p->pts = x + d;
}
