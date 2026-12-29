// Who may be where. Hulls are capsules, everything else is a ball. Portable, so tests/collide_test.cpp can fly the same code for ten minutes on a PC.
#pragma once
struct Hull { V3 a, b; float r; };                                                       // the segment along the keel and the radius around it
struct Balls { const float *x, *y, *z, *r; const unsigned char* world; int n; };        // rocks and wreckage, one array per property

// mesh % 3: 0 whole ship, 1 bow half, 2 stern half; m rows, columns are right, up, bow
static inline Hull hullOf(V3 pos, const float* m, float s, unsigned mesh)
{
    const V3 z = v3(m[2], m[5], m[8]); const int k = mesh % 3; Hull h; h.a = add(pos, mul(z, (k == 1 ? .02f : -.85f) * s)); h.b = add(pos, mul(z, (k == 2 ? -.02f : .85f) * s)); h.r = .28f * s; return h;
}
static inline float gapBall(const Hull& h, V3 p, float r, V3& n)                         // distance between the surfaces, n = the way out
{
    const V3 d = sub(h.b, h.a), e = sub(p, h.a); const float t = sat(dot(d, e) / max(dot(d, d), 1e-12f)); V3 q = sub(e, mul(d, t)); float l = len(q);
    if (l < 1e-5f) { q = cross(d, fabsf(d.y) < .8f * len(d) ? v3(0, 1, 0) : v3(1, 0, 0)); l = 0; n = norm(q); } else n = mul(q, 1 / l); return l - h.r - r;
}
static inline float gapHull(const Hull& p, const Hull& q)
{
    const V3 u = sub(p.b, p.a), v = sub(q.b, q.a), w = sub(p.a, q.a); const float a = dot(u, u), b = dot(u, v), c = dot(v, v), d = dot(u, w), e = dot(v, w), D = a * c - b * b;
    float s = D > 1e-12f ? sat((b * e - c * d) / D) : 0, t = sat((b * s + e) / max(c, 1e-12f)); s = sat((b * t - d) / max(a, 1e-12f)); return len(sub(add(w, mul(u, s)), mul(v, t))) - p.r - q.r;
}

// ---- fighters: they fly the prototype's paths, look about half a second ahead and swing round whatever is in the way
struct Pilot { V3 off, pos, dir; bool on; };                                             // off = velocity, pos and dir = result of the last step
static V3 pathOf(V3 c, V3 A, V3 F, V3 ph, float t) { return add(c, v3(A.x * sinf(t * F.x + ph.x), A.y * sinf(t * F.y + ph.y), A.z * cosf(t * F.z + ph.z))); }
static bool shove(V3 p, float r, float room, const Hull* hulls, int nh, const Balls* rocks, const int* near_, int nr, const Pilot* others, int no, int self, V3& push)   // push = sum of the ways out of everything nearer than room
{
    push = v3(0, 0, 0); bool any = false; V3 n;
    for (int i = 0; i < nh; i++) { const float g = gapBall(hulls[i], p, r, n); if (g < room) { push = add(push, mul(n, room - g)); any = true; } }
    for (int k = 0; k < nr; k++) { const int i = near_[k]; const V3 d = sub(p, v3(rocks->x[i], rocks->y[i], rocks->z[i])); const float l = len(d), g = l - rocks->r[i] - r; if (g < room) { push = add(push, mul(d, (room - g) / max(l, 1e-5f))); any = true; } }
    for (int i = 0; i < no; i++) if (i != self && others[i].on) { const V3 d = sub(p, others[i].pos); const float l = len(d), g = l - 2 * r; if (g < room) { push = add(push, mul(d, (room - g) / max(l, 1e-5f))); any = true; } }
    return any;
}
static void fly(Pilot& q, V3 now, V3 soon, float r, float dt, const Hull* hulls, int nh, const Balls* rocks, int world, const Pilot* others, int no, int self)
{   // now and soon: the drawn path at this moment and .5 s later
    const V3 path = mul(sub(soon, now), 2); const float speed = len(path), room = r * 1.5f; int near_[24], nr = 0; V3 n, push;
    if (!q.on) { q.off = v3(0, 0, 0); q.pos = now; q.dir = norm(path); q.on = true; for (int k = 0; k < 40; k++) { if (!shove(q.pos, r, room, hulls, nh, NULL, NULL, 0, others, no, self, push)) break; q.pos = add(q.pos, push); } }
    if (rocks) for (int i = 0; i < rocks->n && nr < 24; i++) if (rocks->world[i] == world && rocks->r[i] > r * .4f) { const V3 d = sub(v3(rocks->x[i], rocks->y[i], rocks->z[i]), q.pos); const float k = rocks->r[i] + r * 3 + speed * .8f; if (dot(d, d) < k * k) near_[nr++] = i; }
    // Steering: towards the path, never faster than a good pilot could, and sideways round whatever the next moment would run into. The side is chosen from where the ship really is, so it never changes its mind halfway.
    V3 want = add(path, mul(sub(now, q.pos), 1.6f)); const float top = speed * 1.9f + r * 2; if (len(want) > top) want = mul(norm(want), top);
#define ROUND(gap) { const float g = gap, into = dot(want, n), t = room + speed * .55f; if (g < t && into < 0) want = sub(want, mul(n, into * sat((t - g) / (t - r * .25f)))); if (g < room) want = add(want, mul(n, (room - g) * 5)); }
    for (int pass = 0; pass < 2; pass++)
    {
        for (int i = 0; i < nh; i++) ROUND(gapBall(hulls[i], q.pos, r, n))
        for (int k = 0; k < nr; k++) { const int i = near_[k]; n = sub(q.pos, v3(rocks->x[i], rocks->y[i], rocks->z[i])); const float l = max(len(n), 1e-5f); n = mul(n, 1 / l); ROUND(l - rocks->r[i] - r) }
        for (int i = 0; i < no; i++) if (i != self && others[i].on) { n = sub(q.pos, others[i].pos); const float l = max(len(n), 1e-5f); n = mul(n, 1 / l); ROUND(l - 2 * r) }
    }
#undef ROUND
    if (len(want) < speed * .5f) want = add(want, mul(q.dir, speed * .5f));              // head on against a wall: keep sliding, do not hover
    const float ease_ = min(1.0f, dt * 5); q.off = add(mul(q.off, 1 - ease_), mul(want, ease_));   // off holds the velocity: a ship has weight
    q.pos = add(q.pos, mul(q.off, dt));
    for (int k = 0; k < 6; k++) { if (!shove(q.pos, r, 0, hulls, nh, rocks, near_, nr, others, no, self, push)) break; q.pos = add(q.pos, mul(push, 1.01f)); }   // never inside, whatever the steering did
    if (len(sub(q.pos, now)) > r * 90) q.on = false;                                     // lost, for example after a long pause: start again on the path
    if (len(q.off) > speed * .1f) q.dir = norm(add(q.dir, mul(norm(q.off), min(1.0f, dt * 7) * 1.5f)));
}

// ---- a broken ship leaves over the top edge of the picture, clear of everything else, and its replacement arrives the same way: clear
struct Exit { V3 up, side; float v, sideways; V3 in; };                                  // velocity up, sidestep reached after some seconds, sidestep of the arriving ship
enum { LEAVE_S = 14 };                                                                  // seconds from the split until both halves are out of sight
static V3 halfAt(V3 rest, V3 bow, float s, V3 drift, const Exit& x, int q, float u)
{
    const float g = q ? -.55f : 1.45f, e = 1 - expf(-u * .5f), k = sat(u / 7); return add(add(rest, mul(bow, g * s * (.045f * e + .016f * u))), add(mul(drift, min(u, 6.0f)), add(mul(x.up, x.v * (u - (1 - expf(-u)))), mul(x.side, x.sideways * k * k * (3 - 2 * k)))));
}
static V3 arriveAt(V3 rest, V3 bow, float r, const Exit& x, float u) { return add(rest, add(mul(bow, -14 * r * u * u * u * u), mul(x.in, u * u))); }   // u 1 far away .. 0 in place
static float clearOf(const Hull& h, const Hull* others, int n, V3 C, float R) { float g = min(len(sub(h.a, C)), len(sub(h.b, C))) - R - h.r; for (int i = 0; i < n; i++) g = min(g, gapHull(h, others[i])); return g; }
static Exit planExit(V3 rest, const float* m, float s, unsigned mesh, V3 drift, int world, const Hull* others, int n)
{
    const Cam c = shotCam(kShots[world], world, 0); const V3 o = sub(rest, c.pos), bow = v3(m[2], m[5], m[8]), C = kPlanets[world].C; const float z = dot(o, c.f), R = kPlanets[world].R, r = R * .5f; Exit x, best; float bestGap = -1e9f;
    x.up = c.u; x.v = max(z * c.th * 1.06f - dot(o, c.u) + s * 1.35f, .4f * s) / (LEAVE_S - 1.0f); x.in = v3(0, 0, 0); best = x;
    static const float step[9] = { 0, .5f, -.5f, 1, -1, 1.7f, -1.7f, 2.6f, -2.6f };
    for (int way = 0; way < 2 && bestGap < .04f * s; way++) for (int k = 0; k < 9 && bestGap < .04f * s; k++)
    {
        x.side = way ? c.r : c.f; x.sideways = step[k] * s; float g = 1e9f; for (int i = 1; i <= 28; i++) for (int q = 0; q < 2; q++) g = min(g, clearOf(hullOf(halfAt(rest, bow, s, drift, x, q, i * .5f), m, s, mesh + 1 + q), others, n, C, R)); if (g > bestGap) { bestGap = g; best = x; }
    }
    bestGap = -1e9f; const V3 right = v3(m[0], m[3], m[6]), up = v3(m[1], m[4], m[7]); V3 in = best.in;
    for (int way = 0; way < 2 && bestGap < .02f * s; way++) for (int k = 0; k < 9 && bestGap < .02f * s; k++)
    {
        x.in = mul(way ? right : up, step[k] * s * 1.5f); float g = 1e9f; for (int i = 1; i <= 40; i++) g = min(g, clearOf(hullOf(arriveAt(rest, bow, r, x, i / 40.0f), m, s, mesh), others, n, C, R)); if (g > bestGap) { bestGap = g; in = x.in; }
    }
    best.in = in; return best;
}
