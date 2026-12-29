// Flies ten minutes of every world with the program's own code and counts overlaps, with and without collisions. Needs media/fleet.bin, ship_jets.bin, debris_place.bin and debris_mesh.bin.
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
using std::min; using std::max;
#include "../src/scene.h"
#include "../src/collide.h"
static unsigned char* file(const char* n) { FILE* f = fopen(n, "rb"); if (!f) { printf("no %s\n", n); exit(1); } fseek(f, 0, 2); long k = ftell(f); fseek(f, 0, 0); unsigned char* b = (unsigned char*)malloc(k); fread(b, 1, k, f); fclose(f); return b; }
static unsigned U(const unsigned char* p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; } static float F(const unsigned char* p) { unsigned u = U(p); float f; memcpy(&f, &u, 4); return f; } static V3 V(const unsigned char* p) { return v3(F(p), F(p + 4), F(p + 8)); }
struct S { unsigned w, mesh; float s; V3 p; float m[9]; }; struct J { int w; V3 c, A, F, ph; float s; };
int main()
{
    static S ship[32]; static J jet[64]; const unsigned char* b = file("../media/fleet.bin"); const int n = U(b); for (int i = 0; i < n; i++) { const unsigned char* q = b + 4 + i * 64; ship[i].w = U(q); ship[i].mesh = U(q + 4); ship[i].s = F(q + 12); ship[i].p = V(q + 16); for (int k = 0; k < 9; k++) ship[i].m[k] = F(q + 28 + k * 4); }
    b = file("../media/ship_jets.bin"); const int jn = U(b); for (int i = 0; i < jn; i++) { const unsigned char* q = b + 8 + i * 56; jet[i].w = (int)F(q); jet[i].c = V(q + 4); jet[i].A = V(q + 16); jet[i].F = V(q + 28); jet[i].ph = V(q + 40); jet[i].s = F(q + 52); }
    b = file("../media/debris_place.bin"); const int on = U(b); static float x[2048], y[2048], z[2048], r[2048]; static unsigned char w[2048]; for (int i = 0; i < on; i++) { const unsigned char* q = b + 8 + i * 60; w[i] = (unsigned char)U(q); x[i] = F(q + 16); y[i] = F(q + 20); z[i] = F(q + 24); r[i] = F(q + 8); } const Balls rocks = { x, y, z, r, w, on };
    int fail = 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (ship[i].w == ship[j].w) { const float g = gapHull(hullOf(ship[i].p, ship[i].m, ship[i].s, ship[i].mesh), hullOf(ship[j].p, ship[j].m, ship[j].s, ship[j].mesh)); if (g < 0) printf("at rest: ship %d and %d overlap by %.3f\n", i, j, -g); }
    for (int world = 0; world < WORLDS; world++) for (int mode = 0; mode < 2; mode++)
    {
        Hull h[32]; int nh = 0; for (int i = 0; i < n; i++) if ((int)ship[i].w == world) h[nh++] = hullOf(ship[i].p, ship[i].m, ship[i].s, ship[i].mesh);
        Pilot p[9]; memset(p, 0, sizeof p); const J* js[9]; int k = 0; for (int i = 0; i < jn && k < 9; i++) if (jet[i].w == world) js[k++] = &jet[i];
        const float dt = 1 / 60.0f; static V3 v[9]; int sharp = 0; int inHull = 0, inRock = 0, inJet = 0; float jerk = 0, far_ = 0; V3 n3;
        for (int f = 0; f < 36000; f++)
        {
            const float t = f * dt; for (int i = 0; i < k; i++) { const J& j = *js[i]; const V3 now = pathOf(j.c, j.A, j.F, j.ph, t), soon = pathOf(j.c, j.A, j.F, j.ph, t + .5f), was = p[i].pos; const float vv = len(sub(soon, now)) * 2; if (mode) { fly(p[i], now, soon, j.s * .5f, dt, h, nh, &rocks, world, p, k, i); if (f) jerk = max(jerk, len(sub(p[i].pos, was)) / max(vv * dt, 1e-4f)); far_ = max(far_, len(sub(p[i].pos, now)) / j.s); { const V3 d = p[i].pos; const float a = f > 2 ? len(sub(sub(d, was), v[i])) / max(vv * dt, 1e-4f) : 0; if (a > .5f) sharp++; v[i] = sub(d, was); } } else { p[i].pos = now; p[i].on = true; } }
            for (int i = 0; i < k; i++) { const float q = js[i]->s * .5f; for (int a = 0; a < nh; a++) if (gapBall(h[a], p[i].pos, q, n3) < -.1f * q) { inHull++; break; } if (f % 6 == 0) for (int a = 0; a < on; a++) if (w[a] == world && r[a] > q * .4f && len(sub(p[i].pos, v3(x[a], y[a], z[a]))) < (r[a] + q) * .97f) { inRock += 6; break; } for (int a = 0; a < i; a++) if (len(sub(p[i].pos, p[a].pos)) < 1.9f * q) { inJet++; break; } }
        }
        printf("world %d %s: %d fighters, seconds inside a hull %.1f, a rock %.1f, another fighter %.1f%s", world, mode ? "with collisions" : "before         ", k, inHull / 60.0f, inRock / 60.0f, inJet / 60.0f, mode ? "" : "\n"); if (mode) { printf(", fastest dodge %.1f x own speed, widest %.1f lengths, sharp jolts %d\n", jerk, far_, sharp); if (inHull + inRock + inJet > 60 || sharp > 12) fail++; }
    }
    for (int i = 0; i < n; i++) if (ship[i].mesh % 3 == 0)
    {
        const S& a = ship[i]; Hull o[32]; int k = 0; for (int j = 0; j < n; j++) if (j != i && ship[j].w == a.w) o[k++] = hullOf(ship[j].p, ship[j].m, ship[j].s, ship[j].mesh);
        const Exit e = planExit(a.p, a.m, a.s, a.mesh, v3(0, 0, 0), a.w, o, k); const Cam c = shotCam(kShots[a.w], a.w, 0); const V3 bow = v3(a.m[2], a.m[5], a.m[8]); float g = 1e9f, in = 1e9f, low = 1e9f;
        for (int q = 0; q < 2; q++) { for (int u = 1; u <= 28; u++) g = min(g, clearOf(hullOf(halfAt(a.p, bow, a.s, v3(0, 0, 0), e, q, u * .5f), a.m, a.s, a.mesh + 1 + q), o, k, kPlanets[a.w].C, kPlanets[a.w].R)); const Hull l = hullOf(halfAt(a.p, bow, a.s, v3(0, 0, 0), e, q, LEAVE_S), a.m, a.s, a.mesh + 1 + q); const V3 v1 = sub(l.a, c.pos), v2 = sub(l.b, c.pos); low = min(low, min((dot(v1, c.u) - l.r) / (dot(v1, c.f) * c.th), (dot(v2, c.u) - l.r) / (dot(v2, c.f) * c.th))); }
        for (int u = 1; u <= 40; u++) in = min(in, clearOf(hullOf(arriveAt(a.p, bow, kPlanets[a.w].R * .5f, e, u / 40.0f), a.m, a.s, a.mesh), o, k, kPlanets[a.w].C, kPlanets[a.w].R));
        printf("ship %2d world %d: leaving, smallest gap %+.3f, lowest point %.2f of the way to the top edge; arriving, smallest gap %+.3f\n", i, a.w, g, low, in); const float rest = clearOf(hullOf(a.p, a.m, a.s, a.mesh), o, k, kPlanets[a.w].C, kPlanets[a.w].R); if (rest < 0) printf("        (already %+.3f at rest)\n", rest); if (g < min(rest, 0.0f) - .008f || in < min(rest, 0.0f) - .008f || low < 1) fail++;
    }
    printf(fail ? "FAIL (%d)\n" : "PASS\n", fail); return fail != 0;
}
