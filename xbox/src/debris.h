// Asteroids, floating wreckage, the dead crew and the grit in front of the lens.
// Placement is baked from the prototype (tools/debris.mjs). Everything only turns in place; update() culls, picks a detail level, sorts and fills one instance stream.
#pragma once
#include "debris_rock_vs.h"
#include "debris_part_vs.h"
#include "debris_card_vs.h"
#include "debris_rock_ps.h"
#include "debris_card_ps.h"
#include "debris_suit_ps.h"
#include "debris_hull_ps.h"
#include "debris_dust_vs.h"
#include "debris_dust_ps.h"
namespace debris
{
enum { MAX_OBJ = 1152, MAX_MESH = 24, MAX_LEVEL = 56, ROCKS = 6, WRECKS = 6, VIEWS = 16, GRAINS = 230, VSIZE = 28, ISIZE = 48, CARDS = MAX_LEVEL };
enum Kind { ROCK, WRECK, BODY };
struct Level { UINT firstVertex, vertices, firstIndex, indices, batch; float radius; };
struct Shape { UINT kind, first, levels; };
struct Inst { float x, y, z, size, q[4], lit, tint, cell, glow; };
struct Quat { float x, y, z, w; };

static D3DVertexBuffer *vb, *grainVB; static D3DIndexBuffer* ib; static D3DVertexDeclaration *decl, *grainDecl;
static D3DVertexShader *rockVS, *partVS, *cardVS, *dustVS; static D3DPixelShader *rockPS, *cardPS, *suitPS, *hullPS, *dustPS;
static D3DTexture *rockColor[ROCKS], *rockNormal[ROCKS], *suitColor, *suitNormal, *cardColor, *cardNormal;
static Level level[MAX_LEVEL]; static Shape shape[MAX_MESH]; static UINT shapes, levels, objects; static Quat view[VIEWS]; static V3 viewDir[VIEWS]; static V3 wound;
static Stream<Inst> stream; static float fill[WORLDS][12];

// objects, one array per property, padded to four
__declspec(align(16)) static float px[MAX_OBJ], py[MAX_OBJ], pz[MAX_OBJ], rad[MAX_OBJ], angle[MAX_OBJ], rate[MAX_OBJ];
static float size[MAX_OBJ], tint[MAX_OBJ]; static Quat base[MAX_OBJ]; static V3 axis[MAX_OBJ]; static BYTE world[MAX_OBJ], mesh[MAX_OBJ], lod[MAX_OBJ];
// this frame
static V3 home[MAX_OBJ], vel[MAX_OBJ];
// A wreck or an arriving ship pushes loose things aside. They keep drifting, slow down, and are back where they belong long before anyone looks again.
static void knock(const Frame& f)
{
    const Breakup& b = ships::breakup(); static bool busy; const bool on = b.ship >= 0 && (int)assets.ship[b.ship].world == f.world; if (!on && !busy) return;
    Hull h[3]; int n = 0; if (on) { for (int q = 0; q < 2; q++) if (b.half[q].s > 0) h[n++] = hullOf(b.half[q].pos, b.half[q].m, b.half[q].s, b.half[q].mesh); const ShipState& s = ships::ship(b.ship); if (s.s > 0 && b.t > 1.5f) h[n++] = hullOf(s.pos, s.m, s.s, s.mesh); }
    busy = on; const float slow = expf(-f.dt * .16f), pull = f.dt * .03f;
    for (UINT i = 0; i < objects; i++)
    {
        if (world[i] != f.world) continue; V3 p = v3(px[i], py[i], pz[i]), out; V3& v = vel[i];
        for (int k = 0; k < n; k++) { const float g = gapBall(h[k], p, rad[i] * .8f, out); if (g < 0) { p = add(p, mul(out, -g)); const float speed = h[k].r * (.10f + .10f * (i % 7) / 6.0f), in = dot(v, out); if (in < speed) v = add(v, mul(out, speed - in)); } }
        const V3 d = sub(home[i], p); if (dot(v, v) + dot(d, d) < 1e-10f) continue; busy = true; v = add(mul(v, slow), mul(d, pull)); p = add(p, mul(v, f.dt)); px[i] = p.x; py[i] = p.y; pz[i] = p.z;
    }
}
struct Seen { float z, px; WORD id; BYTE bucket; }; static Seen seen[MAX_OBJ]; static UINT start[MAX_LEVEL + 1], count[MAX_LEVEL + 1]; static BYTE order[MAX_LEVEL + 1]; static UINT buckets; static V3 lastPos;

static inline V3 turn(const Quat& q, V3 v) { const V3 a = v3(q.x, q.y, q.z), t = add(cross(a, v), mul(v, q.w)); return add(v, mul(cross(a, t), 2)); }
static inline Quat mulq(const Quat& a, const Quat& b) { const Quat r = { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z }; return r; }

static void load()
{
    DWORD bytes; BYTE* file = readFile("game:\\media\\debris_mesh.bin", bytes); const DWORD* h = (const DWORD*)file; shapes = h[0]; levels = h[1]; h += 2;
    if (shapes > MAX_MESH || levels > MAX_LEVEL) die("debris_mesh.bin");
    UINT n = 0, nv = 0, ni = 0; for (UINT i = 0; i < shapes; i++, h += 2) { shape[i].kind = h[0]; shape[i].levels = h[1]; shape[i].first = n; n += h[1]; }
    for (UINT i = 0; i < shapes; i++) for (UINT l = 0; l < shape[i].levels; l++, h += 3)
    {   // the index buffer repeats a mesh as many times as one draw may instance it; the shader takes the index apart again
        Level& m = level[shape[i].first + l]; m.vertices = h[0]; m.indices = h[1]; m.radius = *(const float*)&h[2]; m.firstVertex = nv; m.firstIndex = ni;
        const UINT want = shape[i].kind == BODY ? 1 : shape[i].kind == ROCK ? 8u << (l * 2) : l ? 8 : 2; m.batch = min(want, 65535 / m.vertices); nv += m.vertices; ni += m.indices * m.batch;
    }
    memcpy(view, h, sizeof view); h += VIEWS * 4; for (int i = 0; i < VIEWS; i++) viewDir[i] = turn(view[i], v3(0, 0, 1));
    CHECK(dev->CreateVertexBuffer(nv * VSIZE, 0, 0, 0, &vb, NULL)); CHECK(dev->CreateIndexBuffer(ni * 2, 0, D3DFMT_INDEX16, 0, &ib, NULL)); assets.bytes += nv * VSIZE + ni * 2;
    BYTE* v; WORD* ix; CHECK(vb->Lock(0, 0, (void**)&v, 0)); CHECK(ib->Lock(0, 0, (void**)&ix, 0)); const BYTE* p = (const BYTE*)h;
    for (UINT i = 0; i < levels; i++)
    {
        const Level& m = level[i]; XMemCpyStreaming_WriteCombined(v + m.firstVertex * VSIZE, p, m.vertices * VSIZE); p += m.vertices * VSIZE;
        const WORD* s = (const WORD*)p; WORD* d = ix + m.firstIndex; for (UINT b = 0; b < m.batch; b++) for (UINT k = 0; k < m.indices; k++) *d++ = (WORD)(s[k] + b * m.vertices); p += (m.indices * 2 + 3) & ~3;
    }
    vb->Unlock(); ib->Unlock(); XPhysicalFree(file);

    file = readFile("game:\\media\\debris_tex.bin", bytes); p = file + 4;
    for (int i = 0; i < ROCKS; i++) { rockColor[i] = loadTexture(p, assets); rockNormal[i] = loadTexture(p, assets); } suitColor = loadTexture(p, assets); suitNormal = loadTexture(p, assets); cardColor = loadTexture(p, assets); cardNormal = loadTexture(p, assets); XPhysicalFree(file);

    // planetshine keeps the shape and colour baked in env.bin, but is never dimmer than the prototype's bounce light at this distance
    for (int w = 0; w < WORLDS; w++)
    {
        const float *s = assets.sh[w], lum[3] = { .2126f, .7152f, .0722f }, b[3] = { kPlanets[w].bounce.x, kPlanets[w].bounce.y, kPlanets[w].bounce.z }; float have = 0, want = 0;
        for (int i = 0; i < 3; i++) { have += lum[i] * (sqrtf(s[i * 4] * s[i * 4] + s[i * 4 + 1] * s[i * 4 + 1] + s[i * 4 + 2] * s[i * 4 + 2]) + s[i * 4 + 3]); want += lum[i] * b[i] * .34f; }
        const float k = min(6.0f, max(1.0f, want / max(have, 1e-4f))); for (int i = 0; i < 12; i++) fill[w][i] = s[i] * k;
    }

    file = readFile("game:\\media\\debris_place.bin", bytes); objects = *(const DWORD*)file; if (objects > MAX_OBJ || bytes != 8 + objects * 60) die("debris_place.bin");
    const float a = ((const float*)file)[1]; wound = add(kPlanets[1].C, v3(cosf(a) * .6f, .25f, sinf(a) * .6f));
    for (UINT i = 0; i < objects; i++)
    {
        const DWORD* d = (const DWORD*)(file + 8 + i * 60); const float* f = (const float*)(d + 2); world[i] = (BYTE)d[0]; mesh[i] = (BYTE)d[1]; size[i] = f[0]; tint[i] = f[1]; px[i] = f[2]; py[i] = f[3]; pz[i] = f[4]; rate[i] = f[5];
        axis[i] = v3(f[6], f[7], f[8]); const Quat q = { f[9], f[10], f[11], f[12] }; base[i] = q; rad[i] = f[0] * level[shape[mesh[i]].first].radius; angle[i] = fmodf(20 * f[5], XM_2PI); lod[i] = 255;
    }
    for (UINT i = 0; i < objects; i++)                                                   // nothing starts inside a hull
    {
        Hull h[ships::MAX_SHIPS]; const int n = ships::hulls(world[i], h); V3 p = v3(px[i], py[i], pz[i]), out; for (int k = 0; k < 4; k++) for (int j = 0; j < n; j++) { const float g = gapBall(h[j], p, rad[i] * .8f, out); if (g < 0) p = add(p, mul(out, -g * 1.01f)); }
        px[i] = home[i].x = p.x; py[i] = home[i].y = p.y; pz[i] = home[i].z = p.z;
    }
    for (UINT i = objects; i < MAX_OBJ; i++) { px[i] = py[i] = pz[i] = 1e6f; rad[i] = 0; } XPhysicalFree(file);
    { const Balls b = { px, py, pz, rad, world, (int)objects }; ships::rocks = b; }

    stream.create(MAX_OBJ); assets.bytes += MAX_OBJ * ISIZE * 3; if (sizeof(Inst) != ISIZE) die("instance layout");
    XMFLOAT4* g; CHECK(dev->CreateVertexBuffer(GRAINS * 16, 0, 0, 0, &grainVB, NULL)); CHECK(grainVB->Lock(0, 0, (void**)&g, 0)); UINT s = 5; for (int i = 0; i < GRAINS; i++) { float r[4]; for (int k = 0; k < 4; k++) { s = s * 1664525u + 1013904223u; r[k] = (s >> 8) * (1.0f / 16777216.0f); } g[i].x = r[0]; g[i].y = r[1]; g[i].z = r[2]; g[i].w = r[3]; } grainVB->Unlock();

    const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_SHORT4N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, { 0, 8, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0 }, { 0, 12, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TANGENT, 0 },
        { 0, 16, D3DDECLTYPE_DEC3N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BINORMAL, 0 }, { 0, 20, D3DDECLTYPE_FLOAT16_2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 24, D3DDECLTYPE_UBYTE4N, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 },
        { 1, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 }, { 1, 16, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 2 }, { 1, 32, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 3 }, D3DDECL_END() };
    CHECK(dev->CreateVertexDeclaration(e, &decl)); const D3DVERTEXELEMENT9 ge[] = { { 0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() }; CHECK(dev->CreateVertexDeclaration(ge, &grainDecl));
    CHECK(dev->CreateVertexShader(g_debris_rock_vs, &rockVS)); CHECK(dev->CreateVertexShader(g_debris_part_vs, &partVS)); CHECK(dev->CreateVertexShader(g_debris_card_vs, &cardVS)); CHECK(dev->CreateVertexShader(g_debris_dust_vs, &dustVS));
    CHECK(dev->CreatePixelShader(g_debris_rock_ps, &rockPS)); CHECK(dev->CreatePixelShader(g_debris_card_ps, &cardPS)); CHECK(dev->CreatePixelShader(g_debris_suit_ps, &suitPS)); CHECK(dev->CreatePixelShader(g_debris_hull_ps, &hullPS)); CHECK(dev->CreatePixelShader(g_debris_dust_ps, &dustPS));
#ifdef DEBRIS_SHOW                                                                      // test builds: one object alone in front of the camera. 0-5 rocks, 6-11 wreck, 12-19 bodies; DEBRIS_TURN its angle in radians
#ifndef DEBRIS_TURN
#define DEBRIS_TURN 0
#endif
    objects = 1; mesh[0] = DEBRIS_SHOW; tint[0] = 1; rate[0] = 0; 
#endif
}

// How small a radius in pixels each level may be used for. The last one is followed by an impostor (rocks, wreck) or nothing (bodies).
static const float kSwitch[3][3] = { { 55, 17, 6.5f }, { 42, 9, 9 }, { 70, 24, 0 } };

static void update(const Frame& f)
{
    knock(f);
    const Cam& c = f.cam; const float tx = c.th * kAspect, ty = c.th, scale = H * .5f / c.th; UINT n = 0;
#ifdef DEBRIS_SHOW
    { const V3 o = add(c.pos, mul(c.f, 1.0f)); px[0] = o.x; py[0] = o.y; pz[0] = o.z; world[0] = (BYTE)f.world; const float fit = .40f * c.th / level[shape[mesh[0]].first].radius * (mesh[0] >= 12 ? 1.5f : 1.8f); size[0] = fit; rad[0] = fit * level[shape[mesh[0]].first].radius; angle[0] = DEBRIS_TURN; }
#endif
    // turn everything, and test four spheres at a time against the view
    const XMVECTOR dt = XMVectorReplicate(f.dt), two = XMVectorReplicate(XM_2PI), one = XMVectorReplicate(1 / XM_2PI), cx = XMVectorReplicate(c.pos.x), cy = XMVectorReplicate(c.pos.y), cz = XMVectorReplicate(c.pos.z);
    const XMVECTOR fx = XMVectorReplicate(c.f.x), fy = XMVectorReplicate(c.f.y), fz = XMVectorReplicate(c.f.z), rx = XMVectorReplicate(c.r.x), ry = XMVectorReplicate(c.r.y), rz = XMVectorReplicate(c.r.z), ux = XMVectorReplicate(c.u.x), uy = XMVectorReplicate(c.u.y), uz = XMVectorReplicate(c.u.z);
    const XMVECTOR vx = XMVectorReplicate(tx), vy = XMVectorReplicate(ty), kx = XMVectorReplicate(sqrtf(1 + tx * tx)), ky = XMVectorReplicate(sqrtf(1 + ty * ty)), tiny = XMVectorReplicate(.5f / scale);
    for (UINT i = 0; i < objects; i += 4)
    {
        XMVECTOR a = XMVectorMultiplyAdd(XMLoadFloat4A((XMFLOAT4A*)(rate + i)), dt, XMLoadFloat4A((XMFLOAT4A*)(angle + i))); a = XMVectorNegativeMultiplySubtract(two, XMVectorRound(XMVectorMultiply(a, one)), a); XMStoreFloat4A((XMFLOAT4A*)(angle + i), a);
        const XMVECTOR x = XMVectorSubtract(XMLoadFloat4A((XMFLOAT4A*)(px + i)), cx), y = XMVectorSubtract(XMLoadFloat4A((XMFLOAT4A*)(py + i)), cy), z = XMVectorSubtract(XMLoadFloat4A((XMFLOAT4A*)(pz + i)), cz), r = XMLoadFloat4A((XMFLOAT4A*)(rad + i));
        const XMVECTOR d = XMVectorMultiplyAdd(x, fx, XMVectorMultiplyAdd(y, fy, XMVectorMultiply(z, fz))), s = XMVectorAbs(XMVectorMultiplyAdd(x, rx, XMVectorMultiplyAdd(y, ry, XMVectorMultiply(z, rz)))), t = XMVectorAbs(XMVectorMultiplyAdd(x, ux, XMVectorMultiplyAdd(y, uy, XMVectorMultiply(z, uz))));
        XMVECTOR in = XMVectorAndInt(XMVectorGreater(d, XMVectorNegate(r)), XMVectorGreaterOrEqual(XMVectorMultiplyAdd(d, vx, XMVectorMultiply(r, kx)), s)); in = XMVectorAndInt(in, XMVectorAndInt(XMVectorGreaterOrEqual(XMVectorMultiplyAdd(d, vy, XMVectorMultiply(r, ky)), t), XMVectorGreater(r, XMVectorMultiply(d, tiny))));
        if (XMVector4EqualInt(in, XMVectorZero())) continue;
        __declspec(align(16)) UINT hit[4]; __declspec(align(16)) float depth[4]; XMStoreFloat4A((XMFLOAT4A*)hit, in); XMStoreFloat4A((XMFLOAT4A*)depth, d);
        for (UINT k = 0; k < 4; k++) if (hit[k] && i + k < objects)
        {
            const UINT id = i + k; const Shape& m = shape[mesh[id]]; const Planet& P = kPlanets[world[id]];
            {   // hidden behind its own world?
                const V3 v = v3(px[id] - c.pos.x, py[id] - c.pos.y, pz[id] - c.pos.z), o = sub(c.pos, P.C); const float D = len(v), b = dot(o, v) / D, e = P.R - rad[id], q = b * b - dot(o, o) + e * e; if (b < 0 && -b < D && q > 0) continue;
            }
            // a level is kept until the size has moved 12% past its limit, so the slow sway of the camera never flips it back and forth
            const float p = rad[id] * scale / max(depth[k], rad[id] * .3f), was = lod[id]; UINT l = 0; while (l < m.levels && p < kSwitch[m.kind][l] * (l < was ? .89f : 1.12f)) l++; if (m.kind == BODY && l == m.levels) l--; lod[id] = (BYTE)l;
#ifdef DEBRIS_LOD
            l = min((UINT)DEBRIS_LOD, m.kind == BODY ? m.levels - 1 : m.levels);        // test builds: one level for everything, 9 = impostors
#endif
            Seen& s = seen[n++]; s.z = depth[k]; s.px = p; s.id = (WORD)id; s.bucket = (BYTE)(l == m.levels ? CARDS : m.first + l);
        }
    }
    // near to far
    for (UINT gap = 121; gap; gap /= 3) for (UINT i = gap; i < n; i++) { const Seen s = seen[i]; UINT j = i; for (; j >= gap && seen[j - gap].z > s.z; j -= gap) seen[j] = seen[j - gap]; seen[j] = s; }
    memset(count, 0, sizeof count); buckets = 0; for (UINT i = 0; i < n; i++) if (!count[seen[i].bucket]++) order[buckets++] = seen[i].bucket;
    static WORD slot[MAX_OBJ]; UINT at = 0, next[MAX_LEVEL + 1]; for (UINT b = 0; b < buckets; b++) { start[order[b]] = next[order[b]] = at; at += count[order[b]]; } for (UINT i = 0; i < n; i++) slot[next[seen[i].bucket]++] = (WORD)i;

    Inst* out = stream.lock(); const V3 sun = f.sun;
    for (UINT i = 0; i < n; i++)
    {
        const Seen& s = seen[slot[i]]; const UINT id = s.id; const Planet& P = kPlanets[world[id]]; V3 rel = v3(px[id] - c.pos.x, py[id] - c.pos.y, pz[id] - c.pos.z), q = sub(P.C, v3(px[id], py[id], pz[id]));
        const float half = angle[id] * .5f, sh = sinf(half); const Quat spin = { axis[id].x * sh, axis[id].y * sh, axis[id].z * sh, cosf(half) }; Quat r = mulq(spin, base[id]);
        float lit = 1; const float b = dot(q, sun); if (b > 0) { const float e = sat((len(sub(q, mul(sun, b))) / P.R - .97f) / .06f); lit = e * e * (3 - 2 * e); }
        const float grow = sat((s.px - .5f) * 2); float k = grow * size[id] * level[s.bucket == CARDS ? shape[mesh[id]].first : s.bucket].radius, cell = 0;       // below one pixel things shrink away instead of vanishing
        if (s.bucket == CARDS)
        {   // the stored view nearest to where the camera sees it from
            const Quat inv = { -r.x, -r.y, -r.z, r.w }; const V3 e = turn(inv, rel); int best = 0; float bd = 1e9f; for (int j = 0; j < VIEWS; j++) { const float d = dot(e, viewDir[j]); if (d < bd) { bd = d; best = j; } }
            r = mulq(r, view[best]); cell = (float)(mesh[id] * VIEWS + best); k *= 1 / .94f;
            const float near_ = max(.2f, 1 - .6f * rad[id] / s.z); rel = mul(rel, near_); k *= near_;      // a flat card sits where the front of the solid would be, so ground and neighbours cut it alike
        }
        out->x = rel.x; out->y = rel.y; out->z = rel.z; out->size = k; out->q[0] = r.x; out->q[1] = r.y; out->q[2] = r.z; out->q[3] = r.w; out->lit = lit; out->tint = tint[id]; out->cell = cell; out->glow = world[id] == 1 ? 1.0f : 0.0f; out++;
    }
    stream.unlock();
#ifdef DEBRIS_STATS
    if (f.index % 10 == 5) { UINT v = 0, t = 0, d = 0; for (UINT i = 0; i < buckets; i++) { const UINT b = order[i], q = count[b]; if (b == CARDS) { v += q * 4; t += q * 2; d++; } else { v += q * level[b].vertices; t += q * level[b].indices / 3; d += (q + level[b].batch - 1) / level[b].batch; } } char s[128]; sprintf_s(s, "debris: %u objects, %u impostors, %u draws, %u vertices, %u triangles\n", n, count[CARDS], d, v, t); OutputDebugStringA(s); }
#endif
}

static void bindMaps(D3DTexture* a, D3DTexture* b) { dev->SetTexture(0, a); dev->SetTexture(1, b); }
static void draw(const Frame& f)
{
    if (!buckets) return;
    const Cam& c = f.cam; const V3 w = sub(wound, c.pos); const float vc[8] = { w.x, w.y, w.z, 0, f.sun.x, f.sun.y, f.sun.z, 0 }, glow[4] = { 1.25f, .34f, .085f, 0 };
    dev->SetVertexShaderConstantF(5, vc, 2); dev->SetPixelShaderConstantF(2, glow, 1); dev->SetPixelShaderConstantF(4, fill[f.world], 3);
    dev->SetVertexDeclaration(decl); dev->SetIndices(ib); dev->SetTexture(2, assets.gloss); dev->SetTexture(4, assets.env[f.world]);
    static const DWORD used[4] = { 0, 1, 2, 4 };
    for (int i = 0; i < 4; i++) { const DWORD s = used[i], addr = s == 4 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP; dev->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(s, D3DSAMP_ADDRESSU, addr); dev->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); }
    for (UINT i = 0; i < buckets; i++)
    {
        const UINT b = order[i]; const UINT total = count[b];
        if (b == CARDS)
        {
            const float batch[4] = { 4, .25f, 0, 0 }; dev->SetVertexShaderConstantF(4, batch, 1); dev->SetVertexShader(cardVS); dev->SetPixelShader(cardPS); bindMaps(cardColor, cardNormal); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
            dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            dev->SetStreamSource(0, vb, 0, VSIZE); dev->SetStreamSource(1, stream.vb[stream.cur], start[b] * ISIZE, ISIZE); dev->DrawVertices(D3DPT_QUADLIST, 0, total * 4); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW); continue;
        }
        UINT s = 0; while (s + 1 < shapes && shape[s + 1].first <= b) s++; const Level& m = level[b]; const UINT kind = shape[s].kind;
        const DWORD addr = kind == ROCK ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP; dev->SetSamplerState(0, D3DSAMP_ADDRESSU, addr); dev->SetSamplerState(1, D3DSAMP_ADDRESSU, addr);
        if (kind == ROCK) { bindMaps(rockColor[s], rockNormal[s]); dev->SetVertexShader(rockVS); dev->SetPixelShader(rockPS); }
        else if (kind == WRECK) { bindMaps(assets.albedo, assets.normal); dev->SetVertexShader(partVS); dev->SetPixelShader(hullPS); }
        else { bindMaps(suitColor, suitNormal); dev->SetVertexShader(partVS); dev->SetPixelShader(suitPS); }
        const float batch[4] = { (float)m.vertices, 1.0f / m.vertices, 0, 0 }; dev->SetVertexShaderConstantF(4, batch, 1); dev->SetStreamSource(0, vb, m.firstVertex * VSIZE, VSIZE);
        for (UINT done = 0; done < total; done += m.batch) { dev->SetStreamSource(1, stream.vb[stream.cur], (start[b] + done) * ISIZE, ISIZE); dev->DrawIndexedVertices(D3DPT_TRIANGLELIST, 0, m.firstIndex, m.indices * min(m.batch, total - done)); }
    }
}

// Needs BLEND(debris) in main.cpp, after the planets.
static void blend(const Frame& f)
{
    const Cam& c = f.cam; const Planet& P = kPlanets[f.world]; const V3 r = mul(c.r, c.th * kAspect), u = mul(c.u, c.th), pc = sub(P.C, c.pos); const V3 m = mul(sub(c.pos, f.index ? lastPos : c.pos), 1.6f); lastPos = c.pos;
    const float streak = f.dir->fl.on ? sat(len(m) / (.01f * P.R)) : 0;                 // grains stretch with the speed, so nothing switches on or off
    const float vc[24] = { r.x, r.y, r.z, fmodf(f.time, 5000), u.x, u.y, u.z, P.R, c.f.x, c.f.y, c.f.z, c.th, m.x * streak, m.y * streak, m.z * streak, streak, pc.x, pc.y, pc.z, P.R, f.sun.x, f.sun.y, f.sun.z, 0 }, t[4] = { 1.35f, .98f, .74f, 0 };
    dev->SetVertexShaderConstantF(4, vc, 6); dev->SetPixelShaderConstantF(2, t, 1); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetVertexDeclaration(grainDecl); dev->SetStreamSource(0, grainVB, 0, 16); dev->SetVertexShader(dustVS); dev->SetPixelShader(dustPS); dev->DrawVertices(D3DPT_QUADLIST, 0, GRAINS * 4);
}
}
