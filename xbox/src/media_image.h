// Reads JPEG (baseline and progressive), PNG and BMP straight into a small picture. The file is never unpacked at full size: a JPEG is
// decoded at 1/1, 1/2, 1/4 or 1/8 through a smaller transform, rows then go through an area average, so a 24 megapixel photo costs a few MB.
// No console calls beyond plain file reading; tests/media_image_test.cpp runs the same code on the PC.
#pragma once
namespace media_image
{
enum Fault { OK, UNREADABLE, DAMAGED, UNSUPPORTED, TOO_LARGE, CANCELLED };
static const char* const kFault[] = { "", "This picture cannot be read", "This picture is damaged", "This kind of picture is not supported", "This picture is too large", "" };
struct Picture { int w, h, fullW, fullH; DWORD* px; Fault fault; };                      // px = 0xffRRGGBB, w * h, from big(); free with release()

static void* big(size_t n) { return VirtualAlloc(NULL, n ? n : 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }   // NULL when memory is short, never an exception
static void toss(void* p) { if (p) VirtualFree(p, 0, MEM_RELEASE); }
static void release(Picture& p) { toss(p.px); p.px = NULL; }

static BYTE* (*fetch)(const char* url, DWORD& size);                                       // set by the program when it can read http:// addresses
struct Input                                                                             // buffered file, 64 KB at a time
{
    HANDLE file; BYTE* buf; DWORD at, have; bool end, whole; ULONGLONG base;             // whole: everything is in buf
    bool open(const char* path) { whole = fetch && !_strnicmp(path, "http://", 7); if (whole) { file = INVALID_HANDLE_VALUE; at = 0; have = 0; base = 0; end = false; buf = fetch(path, have); return buf != NULL; } file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL); at = have = 0; end = false; base = 0; buf = file == INVALID_HANDLE_VALUE ? NULL : (BYTE*)big(65536); return buf != NULL; }
    void close() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); toss(buf); buf = NULL; file = INVALID_HANDLE_VALUE; }
    bool fill() { if (end || whole) { end = true; return false; } base += have; at = 0; if (!ReadFile(file, buf, 65536, &have, NULL)) have = 0; if (!have) end = true; return !end; }
    int byte() { return at < have || fill() ? buf[at++] : 0; }                            // 0 past the end; check end
    int be16() { const int a = byte(); return a << 8 | byte(); }
    DWORD be32() { const DWORD a = be16(); return a << 16 | be16(); }
    DWORD le32() { DWORD a = byte(); a |= byte() << 8; a |= byte() << 16; return a | (DWORD)byte() << 24; }
    int le16() { const int a = byte(); return a | byte() << 8; }
    void read(BYTE* to, DWORD n) { while (n) { if (at >= have && !fill()) { memset(to, 0, n); return; } const DWORD k = min(n, have - at); memcpy(to, buf + at, k); to += k; at += k; n -= k; } }
    void skip(DWORD n) { while (n) { if (at >= have && !fill()) return; const DWORD k = min(n, have - at); at += k; n -= k; } }
    void seek(DWORD to) { if (whole) { at = min(to, have); end = false; return; } SetFilePointer(file, to, NULL, FILE_BEGIN); base = to; at = have = 0; end = false; }
};

// Area average: rows of RGB bytes in, a smaller picture out. Never enlarges.
struct Shrink
{
    int inW, inH, w, h, y; float *acc, *line, sy, filled; int* col; float* part; DWORD* px; float norm; int outY; bool flip;
    bool begin(int iw, int ih, int ow, int oh)
    {
        inW = iw; inH = ih; w = ow; h = oh; y = outY = 0; filled = 0; flip = false; sy = (float)oh / ih; const float sx = (float)ow / iw; norm = sx * sy;
        px = (DWORD*)big(w * h * 4); acc = (float*)big(w * 12 + 12); line = (float*)big(w * 12 + 24); col = (int*)big(iw * 4); part = (float*)big(iw * 4); if (!px || !acc || !line || !col || !part) return false;
        for (int x = 0; x < iw; x++) { const float a = x * sx, b = (x + 1) * sx; int c = (int)a; if (c >= w) c = w - 1; col[x] = c; part[x] = b > c + 1 ? (c + 1 - a) / sx : 1.0f; }   // share of the source pixel that stays left of the edge
        memset(acc, 0, w * 12); return true;
    }
    void finish() { if (outY >= h) return; DWORD* o = px + (flip ? h - 1 - outY : outY) * w; const float* a = acc; for (int x = 0; x < w; x++, a += 3) { int r = (int)(a[0] + .5f), g = (int)(a[1] + .5f), b = (int)(a[2] + .5f); if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255; o[x] = 0xff000000u | r << 16 | g << 8 | b; } outY++; memset(acc, 0, w * 12); }
    void add(const BYTE* s)                                                              // inW * 3 bytes, R first
    {
        if (y >= inH) return;
        if (w == inW && h == inH) { DWORD* o = px + (flip ? h - 1 - y : y) * w; for (int x = 0; x < w; x++, s += 3) o[x] = 0xff000000u | s[0] << 16 | s[1] << 8 | s[2]; y++; return; }
        memset(line, 0, w * 12 + 12);
        for (int x = 0; x < inW; x++, s += 3) { float* a = line + col[x] * 3; const float k = part[x], j = 1 - k, r = s[0], g = s[1], b = s[2]; a[0] += r * k; a[1] += g * k; a[2] += b * k; if (j > 0) { a[3] += r * j; a[4] += g * j; a[5] += b * j; } }
        const float edge = outY + 1.0f, a0 = y * sy, a1 = (y + 1) * sy; float k = a1 > edge ? (edge - a0) / sy : 1; if (k < 0) k = 0;
        { const float n = norm * k; for (int i = 0; i < w * 3; i++) acc[i] += line[i] * n; }
        y++; if (a1 >= edge - 1e-4f || y == inH) { finish(); if (k < 1) { const float n = norm * (1 - k); for (int i = 0; i < w * 3; i++) acc[i] += line[i] * n; } }
    }
    void end() { toss(acc); toss(line); toss(col); toss(part); acc = line = part = NULL; col = NULL; }
};
static void fit(int w, int h, int maxW, int maxH, int& ow, int& oh) { float k = min((float)maxW / w, (float)maxH / h); if (k > 1) k = 1; ow = max(1, (int)(w * k + .5f)); oh = max(1, (int)(h * k + .5f)); }

// ---- JPEG
struct Huff { WORD fast[512]; int maxcode[18], delta[17]; BYTE values[256]; bool ok; };   // fast: length << 8 | value, 0 = longer than 9 bits
struct Comp { int id, h, v, tq, td, ta, n, bw, bh, w, fw, fh; int pred; short* coef; ULONGLONG* seen; BYTE* rows; int stride; };   // n = pixels per block side that we make; bw, bh = blocks stored
static const BYTE kZig[80] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63, 63,63,63,63,63,63,63,63,63,63,63,63,63,63,63,63 };

struct Jpeg
{
    Input& in; const volatile LONG* stop; Shrink sh; int w, h, comps, hmax, vmax, mw, mh, restart, eobrun, orient, adobe; bool progressive, started; WORD quant[4][64]; Huff dc[4], ac[4]; Comp c[3]; DWORD bits; int count; int marker; Fault fault; BYTE* rgb;
    Jpeg(Input& i, const volatile LONG* s) : in(i), stop(s) { w = h = comps = restart = 0; orient = 1; adobe = -1; progressive = started = false; fault = OK; rgb = NULL; memset(c, 0, sizeof c); memset(dc, 0, sizeof dc); memset(ac, 0, sizeof ac); memset(&sh, 0, sizeof sh); memset(quant, 0, sizeof quant); }
    ~Jpeg() { for (int i = 0; i < 3; i++) { toss(c[i].coef); toss(c[i].seen); toss(c[i].rows); } toss(rgb); sh.end(); }

    void build(Huff& t, const BYTE* n)
    {
        BYTE size[257]; WORD code[256]; int k = 0; for (int i = 0; i < 16; i++) for (int j = 0; j < n[i] && k < 256; j++) size[k++] = (BYTE)(i + 1); size[k] = 0;
        int cd = 0, p = 0; for (int l = 1; l <= 16; l++) { t.delta[l] = p - cd; while (size[p] == l) code[p++] = (WORD)cd++; t.maxcode[l] = cd << (16 - l); cd <<= 1; } t.maxcode[17] = 0x7fffffff;
        memset(t.fast, 0, sizeof t.fast); for (int i = 0; i < k; i++) if (size[i] <= 9) { const int s = 9 - size[i], a = code[i] << s; for (int j = 0; j < 1 << s && a + j < 512; j++) t.fast[a + j] = (WORD)(size[i] << 8 | t.values[i]); } t.ok = true;
    }
    void grow() { while (count <= 24) { int b = 0; if (marker < 0) { b = in.byte(); if (b == 0xff) { int m = in.byte(); while (m == 0xff) m = in.byte(); if (m) { marker = m; b = 0; } } else if (in.end) marker = 0xd9; } bits |= (DWORD)b << (24 - count); count += 8; } }
    void drop() { bits = 0; count = 0; marker = -1; }
    int symbol(const Huff& t)
    {
        if (count < 16) grow(); const int f = t.fast[bits >> 23]; if (f) { const int s = f >> 8; bits <<= s; count -= s; return f & 255; }
        const int v = (int)(bits >> 16); int l = 10; while (v >= t.maxcode[l]) l++; if (l > 16) { fault = DAMAGED; return 0; } const int i = (int)(bits >> (32 - l)) + t.delta[l]; bits <<= l; count -= l; return t.values[i & 255];
    }
    int get(int n) { if (!n) return 0; if (count < n) grow(); const int v = (int)(bits >> (32 - n)); bits <<= n; count -= n; return v; }
    int extend(int n) { const int v = get(n); return !n || v >= 1 << (n - 1) ? v : v - (1 << n) + 1; }

    static int slot(const Comp& k, int z) { const int u = z & 7, v = z >> 3; return u < k.n && v < k.n ? v * k.n + u : -1; }   // z in natural order
    void block(Comp& k, short* o)                                                         // baseline: coefficients, dequantised, only those we keep
    {
        memset(o, 0, k.n * k.n * 2); const WORD* q = quant[k.tq]; const int t = symbol(dc[k.td]); if (t > 15) { fault = DAMAGED; return; } k.pred += extend(t); o[0] = (short)(k.pred * q[0]); const Huff& a = ac[k.ta];
        for (int i = 1; i < 64;) { const int rs = symbol(a), r = rs >> 4, s = rs & 15; if (!s) { if (r < 15) break; i += 16; continue; } i += r; const int v = extend(s), z = kZig[i & 63], at = slot(k, z); if (at >= 0 && i < 64) o[at] = (short)(v * q[i]); i++; }
    }
    void refine(int bit, short* o, ULONGLONG& seen, Comp& k, int z) { const int at = slot(k, z); if (get(1) && at >= 0) { short& v = o[at]; if (!(v & bit)) v = (short)(v > 0 ? v + bit : v - bit); } seen |= 0; }
    void blockP(Comp& k, short* o, ULONGLONG& seen, int ss, int se, int ah, int al)       // progressive: one scan's share of a block. "seen" remembers which coefficients are non-zero even if we do not keep them
    {
        if (!ss) { if (!ah) { const int t = symbol(dc[k.td]); if (t > 15) { fault = DAMAGED; return; } k.pred += extend(t); o[0] = (short)(k.pred << al); } else if (get(1)) o[0] |= (short)(1 << al); return; }
        const Huff& a = ac[k.ta]; const int bit = 1 << al;
        if (!ah)
        {
            if (eobrun) { eobrun--; return; }
            for (int i = ss; i <= se;) { const int rs = symbol(a), r = rs >> 4, s = rs & 15; if (!s) { if (r < 15) { eobrun = (1 << r) - 1 + (r ? get(r) : 0); break; } i += 16; continue; } i += r; const int v = extend(s), z = kZig[i & 63], at = slot(k, z); seen |= 1ull << z; if (at >= 0) o[at] = (short)(v << al); i++; if (fault) return; }
            return;
        }
        int i = ss;
        if (!eobrun) for (; i <= se;)
        {
            const int rs = symbol(a); int r = rs >> 4, s = rs & 15, v = 0; if (fault) return;
            if (!s) { if (r < 15) { eobrun = (1 << r) + (r ? get(r) : 0); break; } } else v = get(1) ? bit : -bit;
            for (; i <= se; i++) { const int z = kZig[i]; if (seen >> z & 1) refine(bit, o, seen, k, z); else { if (!r) { if (v) { seen |= 1ull << z; const int at = slot(k, z); if (at >= 0) o[at] = (short)v; } i++; break; } r--; } }
        }
        if (eobrun) { for (; i <= se; i++) { const int z = kZig[i]; if (seen >> z & 1) refine(bit, o, seen, k, z); } eobrun--; }
    }

    // Transform of n x n low coefficients to n x n pixels, n = 8, 4, 2 or 1. The same 1/4 scale fits every n.
    static void line4(int a, int b, int c0, int d, int& x0, int& x1, int& x2, int& x3) { const int s = (a + c0) * 1448, t = (a - c0) * 1448, o = b * 1892 + d * 784, p = b * 784 - d * 1892; x0 = s + o; x1 = t + p; x2 = t - p; x3 = s - o; }
    static void line(int n, const int* f, int step, int* o)                              // result scaled by 2048 * 2
    {
        if (n == 8)
        {
            int e0, e1, e2, e3; line4(f[0], f[2 * step], f[4 * step], f[6 * step], e0, e1, e2, e3); const int a = f[step], b = f[3 * step], c = f[5 * step], d = f[7 * step];
            const int o0 = a * 2009 + b * 1703 + c * 1138 + d * 400, o1 = a * 1703 - b * 400 - c * 2009 - d * 1138, o2 = a * 1138 - b * 2009 + c * 400 + d * 1703, o3 = a * 400 - b * 1138 + c * 1703 - d * 2009;
            o[0] = e0 + o0; o[7] = e0 - o0; o[1] = e1 + o1; o[6] = e1 - o1; o[2] = e2 + o2; o[5] = e2 - o2; o[3] = e3 + o3; o[4] = e3 - o3;
        }
        else if (n == 4) line4(f[0], f[step], f[2 * step], f[3 * step], o[0], o[1], o[2], o[3]);
        else if (n == 2) { o[0] = (f[0] + f[step]) * 1448; o[1] = (f[0] - f[step]) * 1448; }
        else o[0] = f[0] * 1448;
    }
    static BYTE clamp(int v) { return (BYTE)(v < 0 ? 0 : v > 255 ? 255 : v); }
    static void transform(int n, const short* s, BYTE* to, int stride)
    {
        int f[64], t[64], o[8]; bool flat = true; for (int i = 0; i < n * n; i++) { f[i] = s[i]; if (i && s[i]) flat = false; }
        if (flat) { const BYTE v = clamp(((s[0] + 4) >> 3) + 128); for (int y = 0; y < n; y++) memset(to + y * stride, v, n); return; }
        for (int x = 0; x < n; x++) { line(n, f + x, n, o); for (int y = 0; y < n; y++) t[y * n + x] = (o[y] + 256) >> 9; }
        for (int y = 0; y < n; y++) { line(n, t + y * n, 1, o); BYTE* p = to + y * stride; for (int x = 0; x < n; x++) p[x] = clamp(((o[x] + (1 << 14)) >> 15) + 128); }
    }

    bool frame(int maxW, int maxH)                                                        // SOF read: choose the size and get memory
    {
        const int len = in.be16(); if (in.byte() != 8) { fault = UNSUPPORTED; return false; } h = in.be16(); w = in.be16(); comps = in.byte(); if (!w || !h || len != 8 + 3 * comps) { fault = DAMAGED; return false; } if (comps != 1 && comps != 3) { fault = UNSUPPORTED; return false; }
        hmax = vmax = 1; for (int i = 0; i < comps; i++) { Comp& k = c[i]; k.id = in.byte(); const int s = in.byte(); k.h = s >> 4; k.v = s & 15; k.tq = in.byte() & 3; if (comps == 1) k.h = k.v = 1; if (k.h < 1 || k.h > 4 || k.v < 1 || k.v > 4) { fault = DAMAGED; return false; } hmax = max(hmax, k.h); vmax = max(vmax, k.v); }
        for (int i = 0; i < comps; i++) if (hmax % c[i].h || vmax % c[i].v) { fault = UNSUPPORTED; return false; }
        const bool turned = orient >= 5; int ow, oh; fit(w, h, turned ? maxH : maxW, turned ? maxW : maxH, ow, oh); int n = 1; while (n < 8 && ((w * n + 7) / 8 < ow || (h * n + 7) / 8 < oh)) n *= 2;
        mw = (w + hmax * 8 - 1) / (hmax * 8); mh = (h + vmax * 8 - 1) / (vmax * 8); ULONGLONG need = 0;
        for (int i = 0; i < comps; i++)
        {
            Comp& k = c[i]; k.n = n; k.fw = hmax / k.h; k.fh = vmax / k.v; while (k.n < 8 && k.fw % 2 == 0 && k.fh % 2 == 0) { k.n *= 2; k.fw /= 2; k.fh /= 2; }   // colour at half size: make its pixels with a larger transform instead of stretching them
            k.bw = mw * k.h; k.bh = mh * k.v; k.w = (w * k.h + hmax * 8 - 1) / (hmax * 8); k.stride = k.bw * k.n; k.rows = (BYTE*)big(k.stride * k.v * k.n); if (!k.rows) { fault = TOO_LARGE; return false; }
            if (progressive) { const ULONGLONG blocks = (ULONGLONG)k.bw * k.bh; need += blocks * (k.n * k.n * 2 + 8); if (need > 120u << 20) { fault = TOO_LARGE; return false; } k.coef = (short*)big((size_t)(blocks * k.n * k.n * 2)); k.seen = (ULONGLONG*)big((size_t)(blocks * 8)); if (!k.coef || !k.seen) { fault = TOO_LARGE; return false; } }
        }
        const int dw = (w * n + 7) / 8, dh = (h * n + 7) / 8; rgb = (BYTE*)big(mw * hmax * n * 3 + 64); if (!rgb || !sh.begin(dw, dh, min(ow, dw), min(oh, dh))) { fault = TOO_LARGE; return false; } started = true; return true;
    }
    void emit(int)                                                                        // one row of MCUs is in the component rows: colour, then average
    {
        const int n = c[0].n * c[0].fh / 1, rows = c[0].v * c[0].n * c[0].fh, dw = sh.inW; (void)n;
        for (int y = 0; y < rows; y++)
        {
            const BYTE* a = c[0].rows + y / c[0].fh * c[0].stride; BYTE* o = rgb;
            if (comps == 1) for (int x = 0; x < dw; x++, o += 3) o[0] = o[1] = o[2] = a[x / c[0].fw];
            else
            {
                const BYTE *b = c[1].rows + y / c[1].fh * c[1].stride, *r = c[2].rows + y / c[2].fh * c[2].stride; const int f0 = c[0].fw, f1 = c[1].fw, f2 = c[2].fw; const bool plain = adobe == 0;
                for (int x = 0; x < dw; x++, o += 3)
                {
                    const int Y = a[f0 == 1 ? x : x / f0], u = b[f1 == 1 ? x : f1 == 2 ? x >> 1 : x / f1], v = r[f2 == 1 ? x : f2 == 2 ? x >> 1 : x / f2];
                    if (plain) { o[0] = (BYTE)Y; o[1] = (BYTE)u; o[2] = (BYTE)v; } else { const int U = u - 128, V = v - 128, l = (Y << 12) + 2048; o[0] = clamp((l + V * 5743) >> 12); o[1] = clamp((l - U * 1410 - V * 2925) >> 12); o[2] = clamp((l + U * 7258) >> 12); }
                }
            }
            sh.add(rgb);
        }
    }
    bool resync(int& todo) { if (!restart || --todo) return true; todo = restart; if (marker < 0) { int b = in.byte(); while (!in.end && !(b == 0xff && in.at < in.have && in.buf[in.at] >= 0xd0 && in.buf[in.at] <= 0xd9)) b = in.byte(); marker = in.byte(); } if (marker < 0xd0 || marker > 0xd7) return false; drop(); for (int i = 0; i < comps; i++) c[i].pred = 0; eobrun = 0; return true; }
    bool scan()
    {
        in.be16(); const int n = in.byte(); int order[3]; if (n < 1 || n > comps) { fault = DAMAGED; return false; }
        for (int i = 0; i < n; i++) { const int id = in.byte(), t = in.byte(); int k = 0; while (k < comps && c[k].id != id) k++; if (k == comps) { fault = DAMAGED; return false; } order[i] = k; c[k].td = t >> 4 & 3; c[k].ta = t & 3; }
        const int ss = in.byte(), se = in.byte(), a = in.byte(), ah = a >> 4, al = a & 15; drop(); eobrun = 0; for (int i = 0; i < comps; i++) c[i].pred = 0; int todo = restart; if (progressive && (ss > se || se > 63 || (ss && n > 1))) { fault = DAMAGED; return false; }
        if (!progressive && n != comps) { fault = UNSUPPORTED; return false; }            // separate colour scans in a plain file: rare enough to say no
        if (n == 1 && progressive)
        {
            Comp& k = c[order[0]]; const int bw = k.w, bh = (h * k.v + vmax * 8 - 1) / (vmax * 8), nn = k.n * k.n;
            for (int y = 0; y < bh; y++) { if (*stop) { fault = CANCELLED; return false; } for (int x = 0; x < bw; x++) { const int b = y * k.bw + x; blockP(k, k.coef + b * nn, k.seen[b], ss, se, ah, al); if (fault) return false; if (!resync(todo)) return true; } }
            return true;
        }
        for (int y = 0; y < mh; y++)
        {
            if (*stop) { fault = CANCELLED; return false; } bool cut = false;
            for (int x = 0; x < mw && !cut; x++)
            {
                for (int i = 0; i < n; i++) { Comp& k = c[order[i]]; const int nn = k.n * k.n; for (int v = 0; v < k.v; v++) for (int u = 0; u < k.h; u++) if (progressive) { const int b = (y * k.v + v) * k.bw + x * k.h + u; blockP(k, k.coef + b * nn, k.seen[b], ss, se, ah, al); } else { short co[64]; block(k, co); transform(k.n, co, k.rows + v * k.n * k.stride + (x * k.h + u) * k.n, k.stride); } }
                if (fault) { if (!progressive && y > 0) { fault = OK; return true; } return false; } if (!resync(todo)) cut = true;
            }
            if (!progressive) emit(y); if (cut) return true;
        }
        return true;
    }
    void picture()                                                                        // progressive: everything has been read, now make the rows
    {
        for (int y = 0; y < mh; y++)
        {
            if (*stop) { fault = CANCELLED; return; }
            for (int i = 0; i < comps; i++) { Comp& k = c[i]; const int nn = k.n * k.n; const WORD* q = quant[k.tq]; WORD ql[64]; for (int z = 0; z < 64; z++) { const int at = slot(k, kZig[z]); if (at >= 0) ql[at] = q[z]; }
                for (int v = 0; v < k.v; v++) for (int x = 0; x < k.bw; x++) { short co[64]; const short* s = k.coef + ((y * k.v + v) * k.bw + x) * nn; for (int j = 0; j < nn; j++) co[j] = (short)(s[j] * ql[j]); transform(k.n, co, k.rows + v * k.n * k.stride + x * k.n, k.stride); } }
            emit(y);
        }
    }
    void exif(int len)                                                                    // only the direction the camera was held in
    {
        BYTE* b = (BYTE*)big(len); if (!b) { in.skip(len); return; } in.read(b, len);
        if (len > 20 && !memcmp(b, "Exif\0\0", 6)) { const BYTE* t = b + 6; const int m = len - 6; const bool le = t[0] == 'I';
#define E16(o) (le ? t[o] | t[(o) + 1] << 8 : t[o] << 8 | t[(o) + 1])
            const int d = le ? t[4] | t[5] << 8 | t[6] << 16 : t[5] << 16 | t[6] << 8 | t[7]; if (d > 0 && d + 2 <= m) { const int k = E16(d); for (int i = 0; i < k && d + 14 + i * 12 <= m; i++) if (E16(d + 2 + i * 12) == 0x112) { const int o = E16(d + 10 + i * 12); if (o >= 1 && o <= 8) orient = o; } }
#undef E16
        }
        toss(b);
    }
    void run(int maxW, int maxH)
    {
        int m = -1; in.skip(2);
        for (;;)
        {
            if (m < 0) { int b = in.byte(); while (b != 0xff && !in.end) b = in.byte(); while (b == 0xff && !in.end) b = in.byte(); m = b; } if (in.end || m == 0xd9) break;
            if (m == 0 || m == 1 || (m >= 0xd0 && m <= 0xd8)) { m = -1; continue; }
            if (m == 0xc0 || m == 0xc1 || m == 0xc2) { if (started) { fault = DAMAGED; return; } progressive = m == 0xc2; if (!frame(maxW, maxH)) return; m = -1; continue; }
            if (m == 0xda) { if (!started) { fault = DAMAGED; return; } if (!scan()) return; if (!progressive) return; m = marker; drop(); continue; }
            if (m > 0xc0 && m < 0xd0 && m != 0xc4 && m != 0xc8 && m != 0xcc) { fault = UNSUPPORTED; return; }
            int len = in.be16() - 2; if (len < 0) { fault = DAMAGED; return; }
            if (m == 0xc4) while (len > 16) { const int t = in.byte(); BYTE n[16]; int s = 0; for (int i = 0; i < 16; i++) s += n[i] = (BYTE)in.byte(); if (s > 256) { fault = DAMAGED; return; } Huff& k = (t >> 4 ? ac : dc)[t & 3]; memset(k.values, 0, 256); for (int i = 0; i < s; i++) k.values[i] = (BYTE)in.byte(); build(k, n); len -= 17 + s; }
            else if (m == 0xdb) while (len > 64) { const int t = in.byte(); for (int i = 0; i < 64; i++) quant[t & 3][i] = (WORD)(t >> 4 ? in.be16() : in.byte()); len -= t >> 4 ? 129 : 65; }
            else if (m == 0xdd) { restart = in.be16(); len -= 2; }
            else if (m == 0xe1 && !started) { exif(len); len = 0; }
            else if (m == 0xee && len >= 12) { BYTE b[12]; in.read(b, 12); len -= 12; if (!memcmp(b, "Adobe", 5)) adobe = b[11]; }
            if (len > 0) in.skip(len); m = -1;
        }
        if (!started) fault = DAMAGED;
    }
};

// ---- PNG
struct Unzip                                                                             // inflate over the chain of IDAT chunks
{
    Input& in; DWORD left; bool done, bad; DWORD bits; int count; BYTE* win; DWORD at; struct T { WORD count[16], sym[288]; } lit, dist;
    int mode; DWORD run, copyLen, copyDist; bool last;                                    // 0 = need a block, 1 = stored, 2 = codes
    Unzip(Input& i, DWORD first) : in(i), left(first), done(false), bad(false), bits(0), count(0), at(0), mode(0), run(0), copyLen(0), copyDist(0), last(false) { win = (BYTE*)big(32768); if (!win) bad = true; }
    ~Unzip() { toss(win); }
    int next() { while (!left) { in.be32(); const DWORD n = in.be32(), t = in.be32(); if (t != 0x49444154 || in.end) { bad = true; return 0; } left = n; } left--; if (in.end) bad = true; return in.byte(); }
    int get(int n) { while (count < n) { bits |= (DWORD)next() << count; count += 8; } const int v = bits & ((1u << n) - 1); bits >>= n; count -= n; return v; }
    static void make(T& t, const BYTE* len, int n) { memset(t.count, 0, sizeof t.count); for (int i = 0; i < n; i++) t.count[len[i]]++; t.count[0] = 0; WORD o[16]; o[1] = 0; for (int i = 1; i < 15; i++) o[i + 1] = o[i] + t.count[i]; for (int i = 0; i < n; i++) if (len[i]) t.sym[o[len[i]]++] = (WORD)i; }
    int code(const T& t) { int c = 0, first = 0, i = 0; for (int l = 1; l <= 15; l++) { if (!count) { bits = next(); count = 8; } c |= bits & 1; bits >>= 1; count--; const int n = t.count[l]; if (c - n < first) return t.sym[i + c - first]; i += n; first = (first + n) << 1; c <<= 1; } bad = true; return 0; }
    void block()
    {
        if (last) { bad = true; return; } last = get(1) != 0; const int k = get(2); if (k == 0) { bits = 0; count = 0; run = next(); run |= next() << 8; next(); next(); mode = 1; return; }   // stored blocks start on a byte
        if (k == 3) { bad = true; return; } mode = 2; BYTE len[320]; memset(len, 0, sizeof len);
        if (k == 1) { int i = 0; for (; i < 144; i++) len[i] = 8; for (; i < 256; i++) len[i] = 9; for (; i < 280; i++) len[i] = 7; for (; i < 288; i++) len[i] = 8; make(lit, len, 288); memset(len, 5, 30); make(dist, len, 30); return; }
        static const BYTE order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 }; const int nl = get(5) + 257, nd = get(5) + 1, nc = get(4) + 4; if (nl > 286 || nd > 30) { bad = true; return; } for (int i = 0; i < nc; i++) len[order[i]] = (BYTE)get(3); make(lit, len, 19); memset(len, 0, sizeof len);
        for (int i = 0; i < nl + nd && !bad;) { const int s = code(lit); if (s < 16) { len[i++] = (BYTE)s; continue; } int v = 0, r; if (s == 16) { v = i ? len[i - 1] : 0; r = 3 + get(2); } else r = s == 17 ? 3 + get(3) : 11 + get(7); while (r-- && i < nl + nd) len[i++] = (BYTE)v; }
        BYTE d[32]; memcpy(d, len + nl, nd); make(lit, len, nl); make(dist, d, nd);
    }
    void read(BYTE* to, DWORD n)
    {
        static const WORD lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
        static const BYTE le[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, de[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
        while (n && !bad)
        {
            if (copyLen) { const BYTE b = win[(at - copyDist) & 32767]; win[at++ & 32767] = b; *to++ = b; n--; copyLen--; continue; }
            if (!mode) { block(); continue; }
            if (mode == 1) { if (!run) { mode = 0; continue; } run--; const BYTE b = (BYTE)next(); win[at++ & 32767] = b; *to++ = b; n--; continue; }
            const int s = code(lit); if (s < 256) { win[at++ & 32767] = (BYTE)s; *to++ = (BYTE)s; n--; } else if (s == 256) mode = 0; else if (s > 285) bad = true; else { copyLen = lb[s - 257] + get(le[s - 257]); const int d = code(dist); if (d > 29) { bad = true; return; } copyDist = db[d] + get(de[d]); }
        }
        if (n) memset(to, 0, n);
    }
};
static void expand(const BYTE* s, int w, int type, int depth, const DWORD* pal, int trans, BYTE* o)   // one PNG row to RGB over black
{
    for (int x = 0; x < w; x++, o += 3)
    {
        int r, g, b, a = 255;
        if (depth < 8) { const int v = s[x * depth >> 3] >> (8 - depth - (x * depth & 7)) & ((1 << depth) - 1); if (type == 3) { const DWORD p = pal[v]; r = p >> 16 & 255; g = p >> 8 & 255; b = p & 255; a = p >> 24; } else { r = g = b = v * 255 / ((1 << depth) - 1); if (v == trans) a = 0; } }
        else { const int k = depth >> 3; switch (type) { case 0: r = g = b = s[x * k]; if (k == 1 && r == trans) a = 0; break; case 2: r = s[x * 3 * k]; g = s[(x * 3 + 1) * k]; b = s[(x * 3 + 2) * k]; break; case 3: { const DWORD p = pal[s[x]]; r = p >> 16 & 255; g = p >> 8 & 255; b = p & 255; a = p >> 24; } break; case 4: r = g = b = s[x * 2 * k]; a = s[(x * 2 + 1) * k]; break; default: r = s[x * 4 * k]; g = s[(x * 4 + 1) * k]; b = s[(x * 4 + 2) * k]; a = s[(x * 4 + 3) * k]; } }
        if (a < 255) { r = r * a / 255; g = g * a / 255; b = b * a / 255; } o[0] = (BYTE)r; o[1] = (BYTE)g; o[2] = (BYTE)b;
    }
}
static Fault png(Input& in, int maxW, int maxH, Shrink& sh, int& w, int& h, const volatile LONG* stop)
{
    in.skip(8); DWORD pal[256]; memset(pal, 0, sizeof pal); int depth = 0, type = 0, lace = 0, trans = -1; w = h = 0; DWORD len;
    for (;;)
    {
        len = in.be32(); const DWORD t = in.be32(); if (in.end) return DAMAGED; if (t == 0x49444154) break;
        if (t == 0x49484452) { w = in.be32(); h = in.be32(); depth = in.byte(); type = in.byte(); in.be16(); lace = in.byte(); len -= 13; }
        else if (t == 0x504c5445) { for (DWORD i = 0; i < 256 && len >= 3; i++, len -= 3) { const int r = in.byte(), g = in.byte(), b = in.byte(); pal[i] = 0xff000000u | r << 16 | g << 8 | b; } }
        else if (t == 0x74524e53) { if (type == 3) for (DWORD i = 0; i < 256 && len; i++, len--) pal[i] = (pal[i] & 0xffffff) | (DWORD)in.byte() << 24; else if (type == 0 && len >= 2) { trans = in.be16(); len -= 2; } }
        in.skip(len); in.skip(4);
    }
    const int chan = type == 0 || type == 3 ? 1 : type == 4 ? 2 : type == 2 ? 3 : type == 6 ? 4 : 0; if (w < 1 || h < 1 || !chan || (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16)) return DAMAGED; if (w > 32768 || h > 32768) return TOO_LARGE;
    int ow, oh; fit(w, h, maxW, maxH, ow, oh); const int bpp = max(1, chan * depth / 8), row = (w * chan * depth + 7) / 8; BYTE *cur = (BYTE*)big(row + 1), *was = (BYTE*)big(row + 1), *rgb = (BYTE*)big(w * 3), *whole = NULL; Fault f = OK;
    if (lace && (ULONGLONG)w * h > 16000000) f = TOO_LARGE; else if (lace) { whole = (BYTE*)big(w * h * 3); if (!whole) f = TOO_LARGE; } if (!cur || !was || !rgb || (!f && !sh.begin(w, h, ow, oh))) f = TOO_LARGE;
    if (!f)
    {
        Unzip z(in, len); z.next(); z.next(); static const BYTE x0[7] = { 0,4,0,2,0,1,0 }, y0[7] = { 0,0,4,0,2,0,1 }, dx[7] = { 8,8,4,4,2,2,1 }, dy[7] = { 8,8,8,4,4,2,2 };
        for (int p = lace ? 0 : 6; p < 7 && !f; p++)
        {
            const int X = lace ? x0[p] : 0, Y = lace ? y0[p] : 0, DX = lace ? dx[p] : 1, DY = lace ? dy[p] : 1, pw = (w - X + DX - 1) / DX, bytes = (pw * chan * depth + 7) / 8; if (pw < 1 || Y >= h) continue; memset(was, 0, row + 1);
            for (int y = Y; y < h; y += DY)
            {
                if (*stop) { f = CANCELLED; break; } z.read(cur, bytes + 1); if (z.bad) { if (y < h / 8) f = DAMAGED; goto cut; } BYTE* c = cur + 1; const BYTE* u = was + 1;   // a file cut short still shows what is there
                switch (cur[0]) { case 1: for (int i = bpp; i < bytes; i++) c[i] = (BYTE)(c[i] + c[i - bpp]); break; case 2: for (int i = 0; i < bytes; i++) c[i] = (BYTE)(c[i] + u[i]); break; case 3: for (int i = 0; i < bytes; i++) c[i] = (BYTE)(c[i] + ((i >= bpp ? c[i - bpp] : 0) + u[i]) / 2); break;
                    case 4: for (int i = 0; i < bytes; i++) { const int a = i >= bpp ? c[i - bpp] : 0, b = u[i], d = i >= bpp ? u[i - bpp] : 0, e = a + b - d, pa = abs(e - a), pb = abs(e - b), pc = abs(e - d); c[i] = (BYTE)(c[i] + (pa <= pb && pa <= pc ? a : pb <= pc ? b : d)); } }
                expand(c, pw, type, depth, pal, trans, rgb); if (!lace) sh.add(rgb); else for (int x = 0; x < pw; x++) memcpy(whole + (y * w + X + x * DX) * 3, rgb + x * 3, 3); BYTE* t = cur; cur = was; was = t;
            }
        }
        cut: if (lace && !f) for (int y = 0; y < h; y++) sh.add(whole + y * w * 3);
    }
    toss(cur); toss(was); toss(rgb); toss(whole); return f;
}
static Fault bmp(Input& in, int maxW, int maxH, Shrink& sh, int& w, int& h, const volatile LONG* stop)
{
    in.skip(10); const DWORD data = in.le32(), head = in.le32(); if (head < 40) return UNSUPPORTED; w = (int)in.le32(); h = (int)in.le32(); in.le16(); const int depth = in.le16(); const DWORD packing = in.le32(); in.skip(12); DWORD colours = in.le32(); in.le32(); const bool down = h < 0; if (down) h = -h;
    if (w < 1 || h < 1) return DAMAGED; if (w > 32768 || h > 32768) return TOO_LARGE; DWORD mask[3] = { 0xff0000, 0xff00, 0xff }; if (depth == 16) { mask[0] = 0x7c00; mask[1] = 0x3e0; mask[2] = 0x1f; }
    if ((packing != 0 && packing != 3) || (depth != 1 && depth != 4 && depth != 8 && depth != 16 && depth != 24 && depth != 32)) return UNSUPPORTED; if (packing == 3) for (int i = 0; i < 3; i++) mask[i] = in.le32(); DWORD pal[256]; memset(pal, 0, sizeof pal);
    if (depth <= 8) { in.seek(14 + head); if (!colours || colours > 256) colours = 1u << depth; for (DWORD i = 0; i < colours; i++) pal[i] = in.le32(); } in.seek(data); int shift[3]; for (int i = 0; i < 3; i++) { shift[i] = 0; while (shift[i] < 31 && !(mask[i] >> shift[i] & 1)) shift[i]++; }
    int ow, oh; fit(w, h, maxW, maxH, ow, oh); const int row = (w * depth + 31) / 32 * 4; BYTE *b = (BYTE*)big(row), *rgb = (BYTE*)big(w * 3); Fault f = OK; if (!b || !rgb || !sh.begin(w, h, ow, oh)) f = TOO_LARGE; sh.flip = !down;
    for (int y = 0; y < h && !f; y++)
    {
        if (*stop) { f = CANCELLED; break; } in.read(b, row); if (in.end && y < h / 8) { f = DAMAGED; break; } BYTE* o = rgb;
        for (int x = 0; x < w; x++, o += 3)
        {
            DWORD p; if (depth == 24) { o[0] = b[x * 3 + 2]; o[1] = b[x * 3 + 1]; o[2] = b[x * 3]; continue; } if (depth <= 8) { p = pal[b[x * depth >> 3] >> (8 - depth - (x * depth & 7)) & ((1 << depth) - 1)]; o[0] = (BYTE)(p >> 16); o[1] = (BYTE)(p >> 8); o[2] = (BYTE)p; continue; }
            p = depth == 16 ? b[x * 2] | b[x * 2 + 1] << 8 : b[x * 4] | b[x * 4 + 1] << 8 | b[x * 4 + 2] << 16 | (DWORD)b[x * 4 + 3] << 24; for (int i = 0; i < 3; i++) { const DWORD m = mask[i] >> shift[i]; o[i] = (BYTE)(m ? ((p & mask[i]) >> shift[i]) * 255 / m : 0); }
        }
        sh.add(rgb);
    }
    toss(b); toss(rgb); return f;
}

// Fits the picture into maxW x maxH, turned the way the camera was held. stop = set to non-zero from another thread to give up.
static bool loadFrom(Input& in, int maxW, int maxH, Picture& out, const volatile LONG* stop)   // "in" stands at its start and stays open
{
    memset(&out, 0, sizeof out); BYTE sig[8]; in.read(sig, 8); if (in.end) { out.fault = DAMAGED; return false; } in.at = 0;
    Shrink sh; memset(&sh, 0, sizeof sh); int orient = 1;
    if (sig[0] == 0xff && sig[1] == 0xd8) { Jpeg* j = new Jpeg(in, stop); j->run(maxW, maxH); if (!j->fault && j->progressive) j->picture(); out.fault = j->fault; out.fullW = j->w; out.fullH = j->h; sh = j->sh; j->sh.acc = j->sh.line = j->sh.part = NULL; j->sh.col = NULL; orient = j->orient; delete j; }
    else if (!memcmp(sig, "\x89PNG\r\n\x1a\n", 8)) out.fault = png(in, maxW, maxH, sh, out.fullW, out.fullH, stop);
    else if (sig[0] == 'B' && sig[1] == 'M') out.fault = bmp(in, maxW, maxH, sh, out.fullW, out.fullH, stop);
    else out.fault = UNSUPPORTED;
    sh.end(); if (out.fault) { toss(sh.px); return false; } out.px = sh.px; out.w = sh.w; out.h = sh.h;
    if (orient > 1)
    {
        const int w = sh.w, h = sh.h, tw = orient >= 5 ? h : w, th = orient >= 5 ? w : h; DWORD* t = (DWORD*)big(tw * th * 4); if (!t) return true;
        for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) { int sx, sy; switch (orient) { case 2: sx = w - 1 - x; sy = y; break; case 3: sx = w - 1 - x; sy = h - 1 - y; break; case 4: sx = x; sy = h - 1 - y; break; case 5: sx = y; sy = x; break; case 6: sx = y; sy = h - 1 - x; break; case 7: sx = w - 1 - y; sy = h - 1 - x; break; default: sx = w - 1 - y; sy = x; } t[y * tw + x] = sh.px[sy * w + sx]; }
        toss(sh.px); out.px = t; out.w = tw; out.h = th; if (orient >= 5) { const int f = out.fullW; out.fullW = out.fullH; out.fullH = f; }
    }
    return true;
}
static bool load(const char* path, int maxW, int maxH, Picture& out, const volatile LONG* stop) { Input in; if (!in.open(path)) { in.close(); memset(&out, 0, sizeof out); out.fault = UNREADABLE; return false; } const bool ok = loadFrom(in, maxW, maxH, out, stop); in.close(); return ok; }

// A small picture as an uncompressed PNG, for shell::image. Returns its size; "to" needs w * h * 3 + h + 128 bytes, h * (w * 3 + 1) below 65536.
static DWORD crc(DWORD c, const BYTE* p, DWORD n) { static DWORD t[256]; if (!t[1]) for (DWORD i = 0; i < 256; i++) { DWORD v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xedb88320u ^ v >> 1 : v >> 1; t[i] = v; } c = ~c; while (n--) c = t[(c ^ *p++) & 255] ^ c >> 8; return ~c; }
static BYTE* be(BYTE* p, DWORD v) { p[0] = (BYTE)(v >> 24); p[1] = (BYTE)(v >> 16); p[2] = (BYTE)(v >> 8); p[3] = (BYTE)v; return p + 4; }
static DWORD toPng(const Picture& s, BYTE* to)
{
    static const BYTE sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 }; BYTE* p = to; memcpy(p, sig, 8); p += 8; BYTE* c = p; p = be(p, 13); memcpy(p, "IHDR", 4); p = be(be(p + 4, s.w), s.h); *p++ = 8; *p++ = 2; *p++ = 0; *p++ = 0; *p++ = 0; p = be(p, crc(0, c + 4, 17));
    const DWORD raw = s.h * (s.w * 3 + 1); c = p; p = be(p, raw + 11); memcpy(p, "IDAT", 4); p += 4; *p++ = 0x78; *p++ = 1; *p++ = 1; *p++ = (BYTE)raw; *p++ = (BYTE)(raw >> 8); *p++ = (BYTE)~raw; *p++ = (BYTE)(~raw >> 8); DWORD a = 1, b = 0; BYTE* d = p;
    for (int y = 0; y < s.h; y++) { *p++ = 0; for (int x = 0; x < s.w; x++) { const DWORD v = s.px[y * s.w + x]; *p++ = (BYTE)(v >> 16); *p++ = (BYTE)(v >> 8); *p++ = (BYTE)v; } }
    for (; d < p; d++) { a = (a + *d) % 65521; b = (b + a) % 65521; } p = be(p, b << 16 | a); p = be(p, crc(0, c + 4, raw + 15)); c = p; p = be(p, 0); memcpy(p, "IEND", 4); p = be(p + 4, crc(0, c + 4, 4)); return (DWORD)(p - to);
}
}
