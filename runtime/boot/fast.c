/* The game's hottest functions, rewritten for the PSP. The translated originals spend most of their time in calls of
 * the instruction helper (64-bit bit masks, vector unit). tools/analysis/prof.py shows what is worth being here. */
#include "boot.h"
#include <math.h>
#include <string.h>
#define G32(a) (*(u32 *)((a) + D))
#define GF(a) (*(float *)((a) + D))

u32 n_trees, n_nodes;                                            /* for the log: collision queries, scene graph nodes */
/* ---------- collision: bounding box tree over the land's triangles ---------- */
typedef struct { float lo[3], hi[3], r; u16 skip, leaves; } Node;      /* skip: nodes in this subtree, 1 = a leaf */
/* 1efa38(tree, radius): one bit per triangle near the current sphere or ray, into the array at tree+200 */
static void tree_mark(u32 t, float extra) {
    n_trees++;
    const Node *n = *(Node **)(t + 152), *e = *(Node **)(t + 156); u32 *out = *(u32 **)(t + 200);
    const float *P = &GF(0x987858), *V = &GF(0x987868), *Q = &GF(0x989490), *N = &GF(0x9895d0); float px = P[0], py = P[1], pz = P[2], R = GF(0x80627c) + extra;
    float nx = N[0], ny = N[1], nz = N[2]; int mode = (nx != 0 || ny != 0 || nz != 0) ? (0 < R ? 1 : 0) : 2;
    if (mode == 2) { nx = V[0]; ny = V[1]; nz = V[2]; if (nx == 0 && ny == 0 && nz == 0) { nx = Q[0]; ny = Q[1]; nz = Q[2]; }
        if (nx != 0 || ny != 0 || nz != 0) { float k = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz); nx *= k; ny *= k; nz *= k; } }
    u32 bit = 0, word = 0, acc = 0; float xa = px + R, xb = px - R, ya = py + R, yb = py - R, za = pz + R, zb = pz - R;
    while (n != e) {
        int in = n->lo[0] < xa && n->hi[0] > xb && n->lo[2] < za && n->hi[2] > zb && n->lo[1] < ya && n->hi[1] > yb;
        if (in && mode) { float x = (n->lo[0] + n->hi[0]) * 0.5f - px, y = (n->lo[1] + n->hi[1]) * 0.5f - py, z = (n->lo[2] + n->hi[2]) * 0.5f - pz, d = x * nx + y * ny + z * nz, r = n->r + extra;
            in = mode == 1 ? -r < d && d < r : x * x + y * y + z * z < d * d + r * r; }
        u32 step = 0;
        if (in) { if (n->skip == 1) { acc |= 1u << bit; step = 1; } n++; } else { step = n->leaves; n += n->skip; }
        if (step) { bit += step; if (bit > 31) { out[word++] = acc; acc = 0; for (bit -= 32; bit > 31; bit -= 32) out[word++] = 0; } }
    }
    out[word] = acc; if (!(word & 1)) out[word + 1] = 0;
}
u32 fast_tree(Frame *f, Ctx *c) { tree_mark(f->r[4], f->f[12]); return 0; }
#define LIST0 G32(0x9874a8)                                     /* the triangles: pointers from LIST0 to LIST1 */
#define LIST1 G32(0x9874ac)
#define NEAR(i) while (i < cnt && !(i & 31) && !(*(u32 **)(t + 200))[i >> 5]) i += 32; if (i >= cnt) break; if ((*(u32 **)(t + 200))[i >> 5] >> (i & 31) & 1)
static void normals(u32 t) {                                   /* the ray's direction turned into each near triangle's space */
    u32 *l = (u32 *)LIST0, cnt = (LIST1 - LIST0) / 4; float *o = *(float **)(t + 204); const float *v = &GF(0x987868); float x = v[0], y = v[1], z = v[2];
    for (u32 i = 0; i < cnt; i++) { NEAR(i) { const float *m = (float *)(*(u32 *)l[i] + 192); o[0] = x * m[0] + y * m[3] + z * m[6]; o[1] = x * m[1] + y * m[4] + z * m[7]; o[2] = x * m[2] + y * m[5] + z * m[8]; o += 3; } }
}
static void tests(Frame *f, u32 t, u32 fn, int with) {
    u32 *l = (u32 *)LIST0, cnt = (LIST1 - LIST0) / 4, o = *(u32 *)(t + 204);
    for (u32 i = 0; i < cnt; i++) { NEAR(i) { u32 a = l[i]; if (*(u32 *)(a + 20) >> 19 & 1) { u32 io[13] = {0}; io[0] = a; io[1] = with ? o : 0; io[12] = f->r[28]; game_call(fn + D, io); G32(0x805f14)++; } o += 12; } }
}
u32 fast_1f0478(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); normals(t); tests(f, t, 0x1e5690, 1); return 0; }
u32 fast_1f05f0(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); normals(t); tests(f, t, 0x1e5f68, 1); return 0; }
u32 fast_1f3e10(Frame *f, Ctx *c) { normals(f->r[4]); return 0; }
u32 fast_1f3ed8(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); tests(f, t, 0x1e4700, 0); return 0; }

/* ---------- scene graph: 4343c8(visitor, node), a node with its own 4x3 matrix ---------- */
u32 fast_node(Frame *f, Ctx *c) {
    n_nodes++;
    u32 vis = f->r[4], ob = f->r[5]; u32 s = vis ? vis - 4 : 0; float m[16] __attribute__((aligned(16))); const float *a = (float *)(ob + 20), *p = *(float **)(s + 56);
    for (int i = 0; i < 4; i++, a += 3) for (int k = 0; k < 4; k++) m[i * 4 + k] = a[0] * p[k] + a[1] * p[4 + k] + a[2] * p[8 + k] + (i == 3 ? p[12 + k] : 0);
    u32 io[13] = {0}; u32 cl = *(u32 *)ob; io[0] = ob; io[1] = cl; io[12] = f->r[28]; game_call(*(u32 *)(cl + 20), io);
    if (io[0] == 0x5b2bf0 + D) { const float *z = (float *)(ob + 72); m[0] = z[0]; m[1] = m[2] = 0; m[4] = 0; m[5] = z[1]; m[6] = 0; m[8] = m[9] = 0; m[10] = z[2]; }
    u32 old = *(u32 *)(s + 56), r = 0; *(u32 *)(s + 56) = (u32)m; ++*(u32 *)(s + 48);
    u32 list = *(u32 *)(*(u32 *)(s + 24) + 44); u32 *q = (u32 *)(list + 64), *e = q + *(u32 *)(list + 24);
    for (; q != e; q++) { u32 ch = *q; memset(io, 0, sizeof io); io[0] = vis; io[1] = ch; io[12] = f->r[28]; game_call((*(u32 **)(vis + 24))[*(u16 *)(ch + 6)], io); if ((s32)io[0] < 0) { r = io[0]; break; } }
    *(u32 *)(s + 56) = old; ++*(u32 *)(s + 48); return r;
}
