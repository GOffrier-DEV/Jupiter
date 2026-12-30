// The arithmetic of FFmpeg's bwdif deinterlacer (libavfilter/vf_bwdif.c and bwdifdsp.c, LGPL 2.1 or later; copyright 2016 Thomas Mundt <thomas.mundt@hr.de>, based on yadif by Michael Niedermayer and
// James Darnley, and on the BBC's PH-2071 and Weston 3 field filter), rewritten for shaders in 2026: four samples at once, in whole numbers 0 to 255. This file is under the same licence. It is also valid C++ for a test on the PC.
// ys: lines of the picture that are missing; h: its height. c, e: the lines above and below in this field (m3, p3: three away); pc, pe, nc, ne: the same two in the picture before and in the next one.
// a, b: the two fields around this one that have the missing lines, at the line itself, 2 and 4 above (m) and below (p). alone > 0: there is no neighbour, only this field counts
// INNER: for lines that are at least 4 away from the top and the bottom and have both neighbours. The same results without the tests for the edges
float4 bwdif(float4 ys, float h, float alone, float4 c, float4 e, float4 m3, float4 p3, float4 pc, float4 pe, float4 nc, float4 ne, float4 a0, float4 b0, float4 am2, float4 bm2, float4 ap2, float4 bp2, float4 am4, float4 bm4, float4 ap4, float4 bp4)
{
#if !INNER      // over the edge of the picture: the other neighbour
    float4 first = step(ys, 0), last = step(h - 1, ys), c1 = c, e1 = e; m3 = lerp(m3, e1, step(ys, 2)); p3 = lerp(p3, c1, step(h - 3, ys)); c = lerp(c1, e1, first); e = lerp(e1, c1, last);
    float4 t = pc; pc = lerp(pc, pe, first); pe = lerp(pe, t, last); t = nc; nc = lerp(nc, ne, first); ne = lerp(ne, t, last);
#endif
    float4 s = a0 + b0, d = floor(s * .5), t0 = abs(a0 - b0), diff = max(max(floor(t0 * .5), floor((abs(pc - c) + abs(pe - e)) * .5)), floor((abs(nc - c) + abs(ne - e)) * .5)), still = step(diff, 0);
    float4 s2 = am2 + bm2, u2 = ap2 + bp2, f = floor(s2 * .5) - c, g = floor(u2 * .5) - e, dc = d - c, de = d - e, more = max(diff, max(min(min(de, dc), max(f, g)), -max(max(de, dc), min(f, g))));
#if INNER
    diff = more;
#else
    diff = lerp(more, diff, max(step(ys, 1), step(h - 2, ys)));      // not in the two outermost lines
#endif
    float4 both = c + e, near_ = floor((both * 5077 - (m3 + p3) * 981) / 8192), full = floor((floor((s * 5570 - (s2 + u2) * 3801 + (am4 + bm4 + ap4 + bp4) * 1016) * .25) + both * 4309 - (m3 + p3) * 213) / 8192);
    float4 v = lerp(full, near_, step(abs(c - e), t0));
#if INNER
    return min(max(lerp(min(max(v, d - diff), d + diff), d, still), 0), 255);
#else
    v = lerp(v, floor(both * .5), max(step(ys, 3), step(h - 4, ys)));
    v = lerp(min(max(v, d - diff), d + diff), d, still); return min(max(lerp(v, near_, alone), 0), 255);
#endif
}
