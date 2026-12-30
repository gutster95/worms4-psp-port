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

/* ---------- the scene graph's small, hot functions. They are entered directly by the game's calls (quick[] in hooks.c). ---------- */
extern u32 node_call(u32 a, u32 b, u32 fn);
#define W32(a, o) (*(u32 *)((a) + (o)))
#define B8(a, o) (*(u8 *)((a) + (o)))
#define VT(s, o) W32(W32(s, 0), o)
static inline u32 visit(u32 vis, u32 ch, const u32 *tbl) { return node_call(vis, ch, tbl[*(u16 *)(ch + 6)]); }
/* 4ce820(out, matrix, sphere): sphere through a 4x4 matrix, radius by the longest axis */
void n_sphere(float *o, const float *m, const float *s) {
    float k, r = s[3]; asm volatile("lv.q C000, 0(%1)\n lv.q C010, 16(%1)\n lv.q C020, 32(%1)\n lv.q C030, 48(%1)\n ulv.q C100, 0(%2)\n vone.s S103\n vtfm4.q C110, E000, C100\n vdot.t S120, C000, C000\n vdot.t S121, C010, C010\n vdot.t S122, C020, C020\n"
        " vmax.s S120, S120, S121\n vmax.s S120, S120, S122\n sv.s S110, 0(%3)\n sv.s S111, 4(%3)\n sv.s S112, 8(%3)\n mfv $8, S120\n mtc1 $8, %0" : "=f"(k) : "r"(m), "r"(s), "r"(o) : "$8", "memory");
    float d = k - 1; if (!(d < 0.01f && d > -0.01f)) r = sqrtf(k) * r; o[3] = r;
}
/* 4ce980(out, a, b): the sphere around two spheres; a negative radius means empty */
float *n_union(float *o, const float *a, const float *b) {
    float ra = a[3], rb = b[3]; const float *q = 0; if (ra < 0) q = b; else if (rb < 0) q = a;
    float ax = a[0], ay = a[1], az = a[2], dr = rb - ra, x = b[0] - ax, y = b[1] - ay, z = b[2] - az, d = x * x + y * y + z * z; if (!q && d <= dr * dr) q = 0 <= dr ? b : a;
    if (q) { const u32 *u = (const u32 *)q; u32 *v = (u32 *)o, u0 = u[0], u1 = u[1], u2 = u[2], u3 = u[3]; v[0] = u0; v[1] = u1; v[2] = u2; v[3] = u3; return o; }
    d = sqrtf(d); if (d > 1e-6f) { float t = (d + dr) / (d + d); ax += x * t; ay += y * t; az += z * t; } o[0] = ax; o[1] = ay; o[2] = az; o[3] = (d + ra + rb) * 0.5f; return o;
}
/* 4cf920(out, a, b): 3x3 product */
void n_mul33(float *o, const float *a, const float *b) {
    if (o == b || o == a) { for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) o[3 * i + k] = a[3 * i] * b[k] + a[3 * i + 1] * b[3 + k] + a[3 * i + 2] * b[6 + k]; return; }
    float b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3], b4 = b[4], b5 = b[5], b6 = b[6], b7 = b[7], b8 = b[8];
    for (int i = 0; i < 3; i++, a += 3, o += 3) { float x = a[0], y = a[1], z = a[2]; o[0] = x * b0 + y * b3 + z * b6; o[1] = x * b1 + y * b4 + z * b7; o[2] = x * b2 + y * b5 + z * b8; }
}
/* 433530(visitor, sphere): 0 outside the view, 1 cuts its border (+44 = 1), 2 inside (+44 = 0) */
u32 n_visible(u32 s, const float *sp) {
    if (sp[3] < 0) { W32(s, 44) = 0; return 2; }
    float c[4]; n_sphere(c, *(float **)(s + 56), sp); float x = c[0], y = c[1], z = c[2], r = c[3]; const float *p = (const float *)s; u32 in = 1;
#define SIDE(e) { float d = (e); if (fabsf(d) < r) in = 0; else if (d < 0) return 0; }
    if (B8(s, 64)) { SIDE(p[37] - z) B8(s, 66) = in ^ 1; SIDE(z + p[41]) float a = p[20] * z, b = p[18] * x; SIDE(a - b) SIDE(a + b) a = p[28] * z; b = p[27] * y; SIDE(a - b) SIDE(a + b) }
    else { z = -z; p += 18; for (int i = 0; i < 6; i++, p += 4) SIDE(x * p[0] + y * p[1] + z * p[2] + p[3]) }
    W32(s, 44) = in ^ 1; return in + 1;
}
static u32 visible(u32 s, u32 sphere) { u32 fn = VT(s, 116); return fn == 0x433530 + D ? n_visible(s, (float *)sphere) : node_call(s, sphere, fn); }
/* the list holds the children's number at +24, the children from +64 */
static u32 children(u32 vis, u32 list) { u32 *q = (u32 *)(list + 64), *e = q + W32(list, 24); for (; q != e; q++) { u32 r = visit(vis, *q, *(u32 **)(vis + 24)); if ((s32)r < 0) return r; } return 0; }
u32 n_group(u32 vis, u32 node) { return children(vis, W32(node, 20)); }                            /* 42caf8 */
u32 n_culled(u32 vis, u32 node) {                                                                  /* 434108 */
    u32 s = vis ? vis - 4 : 0, old = W32(s, 44); if (!old) return children(vis, W32(node, 44));
    if (!visible(s, node + 20)) return 0; u32 r = children(vis, W32(node, 44)); W32(s, 44) = old; return r;
}
u32 n_matrix(u32 vis, u32 node) {                                                                  /* 434690: world matrix (+48) = parent * own (+112) */
    u32 s = vis ? vis - 4 : 0; asm volatile("lv.q C000, 0(%0)\n lv.q C010, 16(%0)\n lv.q C020, 32(%0)\n lv.q C030, 48(%0)\n lv.q C100, 112(%1)\n lv.q C110, 128(%1)\n lv.q C120, 144(%1)\n lv.q C130, 160(%1)\n vzero.s S103\n vzero.s S113\n vzero.s S123\n vone.s S133\n"
        " vtfm4.q C200, E000, C100\n vtfm4.q C210, E000, C110\n vtfm4.q C220, E000, C120\n vtfm4.q C230, E000, C130\n sv.q C200, 48(%1)\n sv.q C210, 64(%1)\n sv.q C220, 80(%1)\n sv.q C230, 96(%1)" : : "r"(W32(s, 56)), "r"(node) : "memory");
    return n_culled(vis, node);
}
u32 n_switches(u32 vis, u32 node) {                                                                /* 434248: a node that can be hidden or can switch states off */
    u32 s = vis ? vis - 4 : 0; if (B8(node, 11) & 4) return 0; u32 old = W32(s, 44); if (old && !visible(s, node + 20)) return 0;
    u32 fl = B8(node, 11), a = B8(s, 67) != 0, b, one = W32(node, 48), r; if (fl & 32) B8(s, 67) = 0; b = B8(s, 68); if (fl & 64) B8(s, 68) = 0;
    if (one) { W32(s, 24) = node; r = visit(vis, one, *(u32 **)(vis + 24)); } else r = children(vis, W32(node, 44));
    B8(s, 68) = b; W32(s, 44) = old; B8(s, 67) = a; return r;
}
u32 n_bounds(u32 vis, u32 node) {                                                                  /* 42d850: sphere around all children */
    u32 s = vis ? vis - 4 : 0; if (!W32(node, 40)) { node_call(s, node + 20, VT(s, 68)); return 0; }
    float c[4]; u32 *w = (u32 *)c; const u32 *z = &G32(0x98dfc0); if (B8(s, 85)) z = (u32 *)node_call(s, 0, VT(s, 64)); for (int i = 0; i < 4; i++) w[i] = z[i];
    u32 list = W32(node, 44), *q = (u32 *)(list + 64), *e = q + W32(list, 24); const u32 *tbl = *(u32 **)(s + 28);
    for (; q != e; q++) { u32 r = visit(vis, *q, tbl); if ((s32)r < 0) return r; n_union(c, c, (float *)(s + 44)); }
    for (int i = 0; i < 4; i++) ((u32 *)(node + 20))[i] = w[i]; node_call(s, (u32)c, VT(s, 68)); if (W32(s, 88) & 8) W32(node, 40) = 0; return 0;
}

/* ---------- height field of the land ---------- */
/* what the original keeps in globals: iterator into the heights, fractions and index of the cell, for the point just tested and the one before */
typedef struct { u32 it, base, count; float fx, fz; u32 idx; } Cell;
typedef struct { const float *h, *top, *bottom; int w, n, holes; float wx, wz; u32 base, count; Cell cur; int ix, iz; float height; } Land;
static void land_open(Land *l, u32 o) {
    l->base = *(u32 *)(o + 44); l->count = *(u32 *)(o + 48); l->h = (const float *)l->base; l->top = *(const float **)(o + 56); l->n = *(int *)(o + 60); l->bottom = *(const float **)(o + 68);
    l->w = G32(0x5b7e3c); l->wx = (float)(l->w - 1); l->wz = (float)((int)G32(0x5b7e40) - 1); l->holes = *(u8 *)(0x5b80c6 + D);
    l->cur = (Cell){G32(0x989470), G32(0x989474), G32(0x989478), GF(0x80a6d8), GF(0x80a6dc), G32(0x80a6e0)}; l->ix = G32(0x8061f8); l->iz = G32(0x8061fc); l->height = GF(0x806200);
}
static void land_close(const Land *l) {
    G32(0x989470) = l->cur.it; G32(0x989474) = l->cur.base; G32(0x989478) = l->cur.count; GF(0x80a6d8) = l->cur.fx; GF(0x80a6dc) = l->cur.fz; G32(0x80a6e0) = l->cur.idx; G32(0x8061f8) = l->ix; G32(0x8061fc) = l->iz; GF(0x806200) = l->height;
}
static inline int land_below(Land *l, float x, float y, float z) {      /* is the point (0..1 in x and z) below the surface? */
    if (1.0f <= x || 1.0f <= z) return 0;
    float gz = z * l->wz, gx = x * l->wx; int iz = (int)gz, ix = (int)gx, i = iz * l->w + ix; float fz = gz - (float)iz, fx = gx - (float)ix;
    l->cur = (Cell){l->base + i * 4, l->base, l->count, fx, fz, i}; l->ix = ix; l->iz = iz;
    if ((u32)i >= (u32)l->n) return 0;                                  /* the original only complains about it */
    if (l->top[i] == 0 && !l->holes) return 0;
    if (l->top[i] <= y) return 0;
    if (y < l->bottom[i]) return 1;
    const float *a = l->h + i, *b = a + l->w; float ux = 1.0f - fx, uz = 1.0f - fz; l->height = (a[0] * ux + a[1] * fx) * uz + (b[0] * ux + b[1] * fx) * fz;
    return y < l->height;
}
/* 1c6230(land, point) */
u32 n_height(u32 o, const float *p) { Land l; land_open(&l, o); u32 r = land_below(&l, p[0], p[1], p[2]); land_close(&l); return r; }
/* 1c94a0: both times at which a t^2 + b t + c = 0, -1 if there is none; the lower one is the result */
static void roots(float *o, float c, float b, float a) {
    if (fabsf(a) < 1.00000001e-7f) { o[0] = b == 0 ? -1.0f : -c / b; o[1] = -1.0f; return; }
    float d = b * b - a * c * 4.0f, e = a * 2.0f; if (d < 0) { o[0] = o[1] = -1.0f; return; }
    d = sqrtf(d); o[1] = (-b + d) / e; o[0] = (-b - d) / e;
}
/* 1c6800(land): the flying object at P with speed V and acceleration A against the height field, up to the present end of the time */
u32 n_parabola(u32 o) {
    static const u8 sides[13] = {1, 1, 0x20, 0x20, 4, 4, 2, 2, 0x10, 0x10, 8, 8, 0};
    if (*(u8 *)(o + 120) & 1) return 0;
    const float *P = &GF(0x987858), *V = &GF(0x987868), *G = &GF(0x989490), *lo = &GF(0x987538), *hi = &GF(0x989460), *size = (const float *)(o + 100); float tick = GF(0x806218), end = (float)(int)G32(0x80621c) * tick, step = size[3];
    float a[3], p[3], v[3], q[3], t[13]; u8 side[13]; int i, k, sorted; const float low = -5000.0f;
    for (i = 0; i < 3; i++) { a[i] = G[i] * 0.5f; p[i] = (P[i] - lo[i]) / size[i]; v[i] = V[i] / size[i]; q[i] = a[i] / size[i]; }
    u32 in = (lo[0] <= P[0]) | (low <= P[1]) << 5 | (lo[2] <= P[2]) << 2 | (P[0] <= hi[0]) << 1 | (P[1] <= hi[1]) << 4 | (P[2] <= hi[2]) << 3;
    roots(t, P[0] - lo[0], V[0], a[0]); roots(t + 2, P[1] - low, V[1], a[1]); roots(t + 4, P[2] - lo[2], V[2], a[2]);
    roots(t + 6, P[0] - hi[0], V[0], a[0]); roots(t + 8, P[1] - hi[1], V[1], a[1]); roots(t + 10, P[2] - hi[2], V[2], a[2]); t[12] = end; memcpy(side, sides, 13);
    do { sorted = 1; for (i = 0; i < 12; i++) { s32 x, y; memcpy(&x, t + i, 4); memcpy(&y, t + i + 1, 4); if (y < x) { float f = t[i]; t[i] = t[i + 1]; t[i + 1] = f; u8 s = side[i]; side[i] = side[i + 1]; side[i + 1] = s; sorted = 0; } } } while (!sorted);
    float now = 0, was = 0; for (k = 0; k < 13 && t[k] < 0; k++); if (!(now < end) || k == 13) return 0;
    Land l; land_open(&l, o); Cell old = {G32(0x989480), G32(0x989484), G32(0x989488), GF(0x80a6e4), GF(0x80a6e8), G32(0x80a6ec)}; float x[3], h[3], b[3]; u32 r = 0;
#define AT(z, s) do { float s2 = (s) * (s); z[0] = p[0] + v[0] * (s) + q[0] * s2; z[1] = p[1] + v[1] * (s) + q[1] * s2; z[2] = p[2] + v[2] * (s) + q[2] * s2; } while (0)
    while (now < end) {
        if (in == 63) { now -= step * 0.05f; if (now < 0) now = 0; was = now; int last = 0;
            if (now <= t[k]) do {
                AT(x, now); if (land_below(&l, x[0], x[1], x[2])) goto hit;
                old = l.cur; was = now; now += step; if (end <= now) { if (last) last = 0; else { now = end; last = 1; } }
            } while (now <= t[k] || last); }
        do { in ^= side[k]; now = t[k]; k++; } while (k < 13 && t[k] <= now);
        if (k == 13) break;
    }
    goto out;
hit:
    memcpy(h, x, 12);
    if (0 < now && *(u8 *)(0x806220 + D)) {
        was = now - step; if (was < 0) was = 0; AT(b, was); float late = now;
        for (i = 0; i < 5; i++) { now = (was + late) * 0.5f; AT(x, now); if (land_below(&l, x[0], x[1], x[2])) { memcpy(h, x, 12); late = now; } else { old = l.cur; was = now; memcpy(b, x, 12); } }
    } else { old = l.cur; *(u8 *)(0x806221 + D) = 1; memcpy(b, x, 12); }
    if (was < 0) was = 0;
    r = 1; float ticks = was / tick; u32 n = (int)ticks;
    if (n < G32(0x805a34)) {
        G32(0x805a34) = n; GF(0x80605c) = ticks; G32(0x80621c) = n; *(u16 *)(0x805a62 + D) = 0xffff; float s2 = was * was;
        for (i = 0; i < 3; i++) { (&GF(0x9894a0))[i] = h[i]; (&GF(0x9894b0))[i] = b[i]; float d = a[i] * was; (&GF(0x9874b8))[i] = P[i] + V[i] * was + a[i] * s2; (&GF(0x9894c0))[i] = V[i] + (d + d); }
        *(u8 *)(0x806222 + D) = l.iz; *(u8 *)(0x806223 + D) = l.ix; *(u8 *)(0x806224 + D) = 0;
    }
out:
    land_close(&l); G32(0x989480) = old.it; G32(0x989484) = old.base; G32(0x989488) = old.count; GF(0x80a6e4) = old.fx; GF(0x80a6e8) = old.fz; G32(0x80a6ec) = old.idx;
    return r;
}
