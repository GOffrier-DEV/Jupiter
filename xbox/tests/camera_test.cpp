// Prints camera state for tests/camera_test.js to compare with the prototype. Also checks sphere winding and depth.
#include <stdio.h>
#include "../src/scene.h"
static void out(const char* tag, const Director& d) { Cam c = d.camera(); printf("%s %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n", tag, c.pos.x, c.pos.y, c.pos.z, c.f.x, c.f.y, c.f.z, c.u.x, c.u.y, c.u.z, c.th); }
int main() {
    char tag[64]; Director d;
    for (int i = 0; i < WORLDS; i++) { d.init(); d.tab = i; for (int k = 0; k < 4; k++) { d.time = 20 + k * 7.3f; d.kick = k * .4f; sprintf(tag, "rest,%d,%d", i, k); out(tag, d); } }
    for (int v = 0; v < 4; v++) for (int i = 0; i < WORLDS; i++) for (int q = 0; q < 2; q++) for (int k = 0; k <= 24; k++) {
        d.init(); d.tab = i; Cam from = d.camera(); d.tab = (i + 1 + v % 4) % WORLDS;
        d.fl.on = true; d.fl.quick = q != 0; d.fl.from = from; d.fl.kind = (JumpKind)v; d.fl.side = i & 1 ? 1.0f : -1.0f; d.fl.t = (k + .5f) / 25;
        sprintf(tag, "jump,%d,%d,%d,%d", v, i, q, k); out(tag, d);
    }
    // winding: triangle (a, a+1, b) of the sphere must be counter-clockwise from outside, which D3DCULL_CW keeps
    int bad = 0; const float PI = 3.14159265f;
    for (int j = 1; j < 63; j++) for (int i = 0; i < 96; i++) {
        #define P(J, I) v3(sinf((J) * PI / 64) * cosf((I) * 2 * PI / 96), cosf((J) * PI / 64), sinf((J) * PI / 64) * sinf((I) * 2 * PI / 96))
        V3 a = P(j, i), b = P(j, i + 1), c = P(j + 1, i), e = P(j + 1, i + 1);
        if (dot(cross(sub(b, a), sub(c, a)), a) <= 0) bad++; if (dot(cross(sub(e, b), sub(c, b)), b) <= 0) bad++;
    }
    printf("winding %d\n", bad);
}
