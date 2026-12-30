// Half-sample prediction, four rows at a time: the rows fill each other's waiting time (cl does not unroll loops itself). Same results as mc() in idct_vmx.h. h: a multiple of 4
#define LD_(o) const V l##o = __lvlx(s, k##o), r##o = __lvrx(s, k##o + 16)
INL void out8(u8* d, int o, V p) { p = __vpermwi(p, 0x11); __stvewx(p, d, o); __stvewx(p, d, o + 4); }
INL void mc4(u8* d, const u8* s, int ds, int ss, int h, const int w16, const int hx, const int vy, const int avg)
{
    const int k0 = 0, k1 = ss, k2 = 2 * ss, k3 = 3 * ss, k4 = 4 * ss, d1 = ds, d2 = 2 * ds, d3 = 3 * ds; const V one = __vspltisb(1); V pa, pe;       // the last row of the step before: its average, its rounding
    if (vy) { const V a = __lvlx(s, 0), b = __lvrx(s, 16); pa = __vor(a, b); if (hx) { const V c = __lvlx(s, 1), e = __lvrx(s, 17), f = __vor(c, e); pe = __vxor(pa, f); pa = __vavgub(pa, f); } }
    do
    {
        V t0, t1, t2, t3;
        if (!vy)
        {
            const V l0 = __lvlx(s, k0), l1 = __lvlx(s, k1), l2 = __lvlx(s, k2), l3 = __lvlx(s, k3), r0 = __lvrx(s, k0 + 16), r1 = __lvrx(s, k1 + 16), r2 = __lvrx(s, k2 + 16), r3 = __lvrx(s, k3 + 16);
            t0 = __vor(l0, r0); t1 = __vor(l1, r1); t2 = __vor(l2, r2); t3 = __vor(l3, r3);
            if (hx) { const V m0 = __lvlx(s, k0 + 1), m1 = __lvlx(s, k1 + 1), m2 = __lvlx(s, k2 + 1), m3 = __lvlx(s, k3 + 1), n0 = __lvrx(s, k0 + 17), n1 = __lvrx(s, k1 + 17), n2 = __lvrx(s, k2 + 17), n3 = __lvrx(s, k3 + 17); const V u0 = __vor(m0, n0), u1 = __vor(m1, n1), u2 = __vor(m2, n2), u3 = __vor(m3, n3); t0 = __vavgub(t0, u0); t1 = __vavgub(t1, u1); t2 = __vavgub(t2, u2); t3 = __vavgub(t3, u3); }
        }
        else
        {
            const V l1 = __lvlx(s, k1), l2 = __lvlx(s, k2), l3 = __lvlx(s, k3), l4 = __lvlx(s, k4), r1 = __lvrx(s, k1 + 16), r2 = __lvrx(s, k2 + 16), r3 = __lvrx(s, k3 + 16), r4 = __lvrx(s, k4 + 16);
            const V a1 = __vor(l1, r1), a2 = __vor(l2, r2), a3 = __vor(l3, r3), a4 = __vor(l4, r4);
            if (!hx) { t0 = __vavgub(pa, a1); t1 = __vavgub(a1, a2); t2 = __vavgub(a2, a3); t3 = __vavgub(a3, a4); pa = a4; }
            else
            {
                const V m1 = __lvlx(s, k1 + 1), m2 = __lvlx(s, k2 + 1), m3 = __lvlx(s, k3 + 1), m4 = __lvlx(s, k4 + 1), n1 = __lvrx(s, k1 + 17), n2 = __lvrx(s, k2 + 17), n3 = __lvrx(s, k3 + 17), n4 = __lvrx(s, k4 + 17);
                const V b1 = __vor(m1, n1), b2 = __vor(m2, n2), b3 = __vor(m3, n3), b4 = __vor(m4, n4), p1 = __vavgub(a1, b1), p2 = __vavgub(a2, b2), p3 = __vavgub(a3, b3), p4 = __vavgub(a4, b4), e1 = __vxor(a1, b1), e2 = __vxor(a2, b2), e3 = __vxor(a3, b3), e4 = __vxor(a4, b4);
                const V g0 = __vavgub(pa, p1), g1 = __vavgub(p1, p2), g2 = __vavgub(p2, p3), g3 = __vavgub(p3, p4), x0 = __vxor(pa, p1), x1 = __vxor(p1, p2), x2 = __vxor(p2, p3), x3 = __vxor(p3, p4), o0 = __vor(pe, e1), o1 = __vor(e1, e2), o2 = __vor(e2, e3), o3 = __vor(e3, e4);
                const V y0 = __vand(x0, o0), y1 = __vand(x1, o1), y2 = __vand(x2, o2), y3 = __vand(x3, o3), z0 = __vand(y0, one), z1 = __vand(y1, one), z2 = __vand(y2, one), z3 = __vand(y3, one); t0 = __vsububm(g0, z0); t1 = __vsububm(g1, z1); t2 = __vsububm(g2, z2); t3 = __vsububm(g3, z3); pa = p4; pe = e4;
            }
        }
        if (w16) { if (avg) { const V q0 = __lvx(d, 0), q1 = __lvx(d, d1), q2 = __lvx(d, d2), q3 = __lvx(d, d3); t0 = __vavgub(t0, q0); t1 = __vavgub(t1, q1); t2 = __vavgub(t2, q2); t3 = __vavgub(t3, q3); } __stvx(t0, d, 0); __stvx(t1, d, d1); __stvx(t2, d, d2); __stvx(t3, d, d3); }
        else { if (avg) { const V q0 = __lvlx(d, 0), q1 = __lvlx(d, d1), q2 = __lvlx(d, d2), q3 = __lvlx(d, d3); t0 = __vavgub(t0, q0); t1 = __vavgub(t1, q1); t2 = __vavgub(t2, q2); t3 = __vavgub(t3, q3); } out8(d, 0, t0); out8(d, d1, t1); out8(d, d2, t2); out8(d, d3, t3); }
        s += k4; d += 4 * ds; h -= 4;
    } while (h > 0);
}
#define F_(n, w, x, y, g) static void n(u8* d, const u8* s, int t, int h) { mc4(d, s, t, t, h, w, x, y, g); }
F_(fp16_0, 1, 0, 0, 0) F_(fp16_h, 1, 1, 0, 0) F_(fp16_v, 1, 0, 1, 0) F_(fp16_hv, 1, 1, 1, 0) F_(fa16_0, 1, 0, 0, 1) F_(fa16_h, 1, 1, 0, 1) F_(fa16_v, 1, 0, 1, 1) F_(fa16_hv, 1, 1, 1, 1)
F_(fp8_0, 0, 0, 0, 0) F_(fp8_h, 0, 1, 0, 0) F_(fp8_v, 0, 0, 1, 0) F_(fp8_hv, 0, 1, 1, 0) F_(fa8_0, 0, 0, 0, 1) F_(fa8_h, 0, 1, 0, 1) F_(fa8_v, 0, 0, 1, 1) F_(fa8_hv, 0, 1, 1, 1)
