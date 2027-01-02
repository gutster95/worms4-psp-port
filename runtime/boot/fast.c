/* The game's hottest functions, rewritten for the PSP. The translated originals spend most of their time in calls of
 * the instruction helper (64-bit bit masks, vector unit). tools/analysis/prof.py shows what is worth being here. */
#include "boot.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <pspsuspend.h>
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
/* 1c94a0: both times at which a t^2 + b t + c = 0, -1 if there is none; the lower one is the result */
static void roots(float *o, float c, float b, float a) {
    if (fabsf(a) < 1.00000001e-7f) { o[0] = b == 0 ? -1.0f : -c / b; o[1] = -1.0f; return; }
    float d = b * b - a * c * 4.0f, e = a * 2.0f; if (d < 0) { o[0] = o[1] = -1.0f; return; }
    d = sqrtf(d); o[1] = (-b + d) / e; o[0] = (-b - d) / e;
}
/* ---------- a point, a flight and a ray against one piece of the land (1e3ec8, 1e4700, 1e5690) ----------
   A piece is a grid of nx * nz columns with ny layers, turned and bent. The order of the calculations is the original's, so are the results, bit for bit
   (EXTRA=-DCOLCHECK runs both and compares). */
#define P32(a) (*(u32 *)(a))
#define P8(a) (*(u8 *)(a))
#define PF(a) (*(float *)(a))
#define S8(a) (*(s8 *)((a) + D))
typedef struct { u32 b, flags, cells; const float *A, *B, *H; const u32 *solid; const u8 *grid, *kind; int ny, stride, plain; float sx, sz; } Piece;
static inline void piece_open(Piece *q, u32 ob, u32 b) {
    q->b = b; q->flags = P32(ob + 20); q->A = (float *)(G32(0x80abfc) = P32(b + 400) + 64); q->B = (float *)(G32(0x80ac00) = P32(b + 396) + 64); q->H = (float *)(G32(0x80ac04) = P32(b + 428) + 64);
    S8(0x80ac0c) = P8(b + 459); S8(0x80ac0d) = P8(b + 458); S8(0x80ac0e) = P8(b + 457); S8(0x80ac12) = P8(b + 453); S8(0x80ac13) = P8(b + 452);
    q->ny = S8(0x80ac0d); q->stride = S8(0x80ac12); GF(0x80ac14) = q->sx = (float)S8(0x80ac0c); GF(0x80ac18) = (float)q->ny; GF(0x80ac1c) = q->sz = (float)S8(0x80ac0e);
}
static inline void piece_grid(Piece *q) {                      /* the original does this after the box */
    u32 b = q->b, c = P32(b + 460); q->solid = (u32 *)(G32(0x8062c4) = P32(b + 440) + 64); G32(0x8062c8) = P32(c + 24); q->grid = (u8 *)(G32(0x8062c0) = c + 64); q->plain = !(P8(0x8062cc + D) = P8(b + 448)); q->kind = (u8 *)G32(0x806080);
}
static int point_in(const Piece *q, float *p) {                /* p is bent into the grid's space */
    int ny = q->ny, k = (int)p[1]; if (!(-1 < k)) k = 0; if (ny - 1 < k) k = ny - 1; float t = p[1] - (float)k, X, Z;
    if (q->flags >> 17 & 1) {
        const float *a = q->A + 2 * k, *b = q->B + 2 * k; float s = 1.0f - t, l, h;
        l = a[2] * t + a[0] * s; h = b[2] * t + b[0] * s; p[0] = (p[0] - l) / ((h - l) / q->sx + 1.0f);
        l = a[3] * t + a[1] * s; h = b[3] * t + b[1] * s; p[2] = (p[2] - l) / ((h - l) / q->sz + 1.0f);
    }
    X = p[0]; Z = p[2]; if (!(0 <= X) || !(0 <= Z) || !(X < q->sx) || !(Z < q->sz)) return 0;
    int x = (s8)(int)X, z = (s8)(int)Z; float fx = X - (float)x, fz = Z - (float)z; GF(0x80ac20) = fx; GF(0x80ac28) = fz;
    if (q->flags >> 18 & 1) {
        const float *c = q->H + x + z * q->stride, *n = c + q->stride; G32(0x80ac08) = (u32)c; float ux = 1.0f - fx, uz = 1.0f - fz;
        p[1] -= (c[0] * ux + c[1] * fx) * uz + (n[0] * ux + n[1] * fx) * fz;
    }
    int iy = (int)p[1]; float fy = p[1] - (float)iy; GF(0x80ac24) = fy; if (!(0 <= p[1]) || !(iy < ny)) return 0; int y = (s8)iy;
    const u32 *so = q->solid; if ((u32)x >= so[0] || (u32)z >= so[1] || (y & 0xe0) || !(so[3 + z * so[0] + x] >> y & 1)) return 0;
    int n1 = ny + 1, layer = q->stride * n1; const u8 *g = q->grid + (z * q->stride + x) * n1 + y + 1; u32 a, b, c, d; P8(0x80ac2c + D) = 0;      /* the four corners above the point */
    if (fx + fz < 0.5f) { if (!(g[0] & 0xee)) goto none; } else if (0.5f < fx - fz) { if (!(g[n1] & 0xdd)) goto none; }
    else if (0.5f < fz - fx) { if (!(g[layer] & 0xbb)) goto none; } else if (1.5f < fx + fz) { if (!(g[layer + n1] & 0x77)) goto none; }
    if (!q->plain) {
        const u8 *m = q->kind; a = m[g[0]]; b = m[g[n1]]; c = m[g[layer]]; d = m[g[layer + n1]]; const float *E = &GF(0x7396a0), *K = &GF(0x739640), *M = &GF(0x739760); u32 all = (a + b + c + d) >> 1; float g0, g1, g2, g3, ox = 0, oz = 0;
        if (fx < 0.5f) { if (fz < 0.5f) { g0 = K[a]; g1 = E[a + b]; g2 = E[a + c]; g3 = M[all]; } else { g0 = E[a + c]; g1 = M[all]; g2 = K[c]; g3 = E[c + d]; oz = 0.5f; } }
        else { ox = 0.5f; if (fz < 0.5f) { g0 = E[a + b]; g1 = K[b]; g2 = M[all]; g3 = E[b + d]; } else { g0 = M[all]; g1 = E[b + d]; g2 = E[c + d]; g3 = K[d]; oz = 0.5f; } }
        float u = fx - ox, w = fz - oz; u += u; w += w; g1 -= g0; g2 -= g0; g3 -= g1 + g2 + g0; float h = g0 + u * g1; h += w * g2; h += u * w * g3; GF(0x80ac40) = h; if (h < fy) return 0;
    }
    S8(0x80ac0f) = x; S8(0x80ac10) = y; S8(0x80ac11) = z; return 1;
none: P8(0x80ac2c + D) = 1; return 0;
}
static inline void turn(float *o, const float *m, const float *v) { for (int i = 0; i < 3; i++) o[i] = v[0] * m[i] + v[1] * m[3 + i] + v[2] * m[6 + i]; }
static inline void turn_point(float *o, u32 b, const float *v) { const float *m = (float *)(b + 192), *w = (float *)(b + 288); for (int i = 0; i < 3; i++) o[i] = v[0] * m[i] + v[1] * m[3 + i] + v[2] * m[6 + i] + m[9 + i] + w[i]; }
static inline int in_box(u32 b, const float *p) { const float *lo = (float *)(b + 360), *hi = (float *)(b + 348); return (lo[0] <= p[0]) | (lo[1] <= p[1]) << 5 | (lo[2] <= p[2]) << 2 | (p[0] <= hi[0]) << 1 | (p[1] <= hi[1]) << 4 | (p[2] <= hi[2]) << 3; }
static inline int as_int(float f) { union { float f; int i; } u = {f}; return u.i; }
/* on to the next crossing of a side of the box; sides crossed at the same time together */
#define NEXT(most) do { mask ^= bit[i]; now = t[i]; i++; } while (i < (most) && t[i] <= now)
static inline int no_piece(u32 ob) { return P8(0x5b7fb0 + D) && !(P32(ob + 20) >> 21 & 1); }
static inline void put3(u32 a, const float *v) { float *o = &GF(a); o[0] = v[0]; o[1] = v[1]; o[2] = v[2]; }
static void land_cell(u32 ob) { *(u16 *)(0x805dc8 + D) = *(u16 *)(ob + 18) + S8(0x80ac10) + (S8(0x80ac0f) + S8(0x80ac11) * S8(0x80ac0c)) * S8(0x80ac0d); }
/* 1e4700: P + V t + A t t / 2, up to the present end of the time */
/* Nine of ten rays and three of four flights miss the box of the piece: found out before its walls are put in order. With a margin, so that a close case goes the long way. */
#ifdef COLCHECK
#define GONE() { piece_grid(&q); return; }                     /* what the original leaves behind */
#else
#define GONE() return
#endif
static inline int path_misses(const float *p, const float *v, const float *a, float end, const float *lo, const float *hi) {      /* p + v t + a t t, 0 to end: the box around it */
    for (int k = 0; k < 3; k++) {
        float x = p[k], y = x + (v[k] + a[k] * end) * end, l = x < y ? x : y, h = x < y ? y : x, e = (hi[k] - lo[k]) * 0.01f + 0.01f, n = -v[k], d = 2 * a[k]; if (d < 0) { d = -d; n = -n; }
        if (n > 0 && n < d * end) { float z = x + v[k] * 0.5f * (n / d); if (z < l) l = z; if (z > h) h = z; }
        if (h < lo[k] - e || l > hi[k] + e) return 1;
    } return 0;
}
static inline int ray_misses(const float *p, const float *d, float end, const float *lo, const float *hi, const float *r) {      /* r: when it passes the walls, as the original works it out */
    float in = 0, out = end; for (int k = 0; k < 3; k++) { if (d[k] == 0) { if (p[k] < lo[k] || p[k] > hi[k]) return 1; continue; } float x = r[k], y = r[3 + k]; if (x > y) { float z = x; x = y; y = z; } if (x > in) in = x; if (y < out) out = y; }
    return in > out + 0.01f * (fabsf(out) + 1);
}
static void flight(u32 ob) {
    if (no_piece(ob) || !(P32(ob + 20) >> 19 & 1)) return;
    u32 b = P32(ob); Piece q; const float *P = &GF(0x987858), *V = &GF(0x987868), *A = &GF(0x989490); float p[3], v[3], a[3], t[14], o[3], hit[3], miss[3], unit = GF(0x806218), end = (float)G32(0x80621c) * unit, step = PF(b + 420) * 0.5f, all = end * 0.49000001f;
    turn_point(p, b, P); turn(v, (float *)(b + 192), V); turn(a, (float *)(b + 192), A); for (int k = 0; k < 3; k++) a[k] *= 0.5f; piece_open(&q, ob, b);
    u8 bit[14] = {0}; int mask, i = 0;
    if (all < step) { t[0] = end; t[1] = end + end; step = all; mask = 63; }
    else {
        const float *lo = (float *)(b + 360), *hi = (float *)(b + 348); if (path_misses(p, v, a, end, lo, hi)) GONE(); mask = in_box(b, p);
        for (int k = 0; k < 3; k++) { roots(t + 2 * k, p[k] - lo[k], v[k], a[k]); roots(t + 6 + 2 * k, p[k] - hi[k], v[k], a[k]); } t[12] = end; memcpy(bit, (u8 *)(0x5b7fc0 + D), 13);
        for (int k = 1; k < 13; k++) { float x = t[k]; u8 y = bit[k]; int j = k; while (j && as_int(x) < as_int(t[j - 1])) { t[j] = t[j - 1]; bit[j] = bit[j - 1]; j--; } t[j] = x; bit[j] = y; }
    }
    while (i < 13 && t[i] <= 0) i++;
    piece_grid(&q); float now = 0, at; if (i == 13) return;
#define AT(o, x) { float s = (x) * (x); for (int k = 0; k < 3; k++) o[k] = p[k] + v[k] * (x) + a[k] * s; }
    while (now < end && i < 13) {
        if (mask == 63) {
            float w = (t[i] - now) * 0.5f; if (step < w) w = step; now -= w * 0.05f; if (now < 0) now = 0; at = now;
            if (now < t[i]) { int last = 0; do {
                AT(o, now) if (point_in(&q, o)) {
                    memcpy(hit, o, 12);
                    if (0 < now && P8(0x806220 + D)) {         /* closer: five times the half */
                        float l = now - w, h = now; if (!(0 < l)) l = 0; AT(miss, l) point_in(&q, miss);
                        for (int k = 0; k < 5; k++) { float m = (l + h) * 0.5f; AT(o, m) if (point_in(&q, o)) { memcpy(hit, o, 12); h = m; } else { memcpy(miss, o, 12); l = m; } } at = l;
                    } else { P8(0x806221 + D) = 1; memcpy(miss, o, 12); }
                    if (at < 0) at = 0; float n = at / unit; if (!(n < GF(0x80605c))) return; int k = (int)n; GF(0x80605c) = n; G32(0x80621c) = k + 1; G32(0x805a34) = k;
                    float s = at * at * 0.5f, x[3]; for (int j = 0; j < 3; j++) x[j] = P[j] + V[j] * at + A[j] * s; put3(0x9874b8, x); put3(0x9894a0, hit); *(u16 *)(0x805a62 + D) = *(u16 *)(ob + 16);
                    for (int j = 0; j < 3; j++) x[j] = V[j] + A[j] * at; put3(0x9894b0, miss); put3(0x9894c0, x); land_cell(ob); S8(0x806224) = S8(0x80ac10); S8(0x806223) = S8(0x80ac0f); S8(0x806222) = S8(0x80ac11); return;
                }
                at = now; now += w; if (now == at || t[i] <= now) { if (last) last = 0; else { now = t[i]; last = 1; } }
            } while (now < t[i] || last); }
        }
        NEXT(13);
    }
}
/* 1e5690: P + V t, d = V in the piece's space */
static void straight(u32 ob, const float *d) {
    if (no_piece(ob)) return;
    u32 b = P32(ob); Piece q; const float *P = &GF(0x987858), *V = &GF(0x987868); float p[3], t[8], unit = GF(0x806218), end = (float)G32(0x805a34) * unit, step = PF(b + 420) * 0.5f, all = end * 0.49000001f;
    turn_point(p, b, P); piece_open(&q, ob, b); u8 bit[8] = {0}; int mask, i = 0;
    if (all < step) { t[0] = end; t[1] = end + end; step = all; mask = 63; }
    else {
        const float *lo = (float *)(b + 360), *hi = (float *)(b + 348); mask = in_box(b, p); const u8 *bits = (u8 *)(0x5b7fc0 + D); float r[7];
        for (int k = 0; k < 3; k++) { r[k] = d[k] == 0 ? -1.0f : -(p[k] - lo[k]) / d[k]; r[3 + k] = d[k] == 0 ? -1.0f : -(p[k] - hi[k]) / d[k]; } r[6] = end; if (ray_misses(p, d, end, lo, hi, r)) GONE();
        int left = 127; for (int n = 0; n < 7; n++) { int m = 0x7fffffff, w = 0; for (int k = 0; k < 7; k++) if (left >> k & 1 && as_int(r[k]) <= m) { m = as_int(r[k]); w = k; } left &= ~(1 << w); t[n] = r[w]; bit[n] = bits[2 * w]; }
    }
    while (i < 7 && t[i] < 0) i++;
    piece_grid(&q); float now = 0, at; if (i == 7) return;
    while (now < end && i < 7) {
        if (mask == 63 && now < t[i]) { at = now; do {
            float o[3]; for (int k = 0; k < 3; k++) o[k] = p[k] + d[k] * now;
            if (point_in(&q, o)) {
                int n = (int)(at / unit); if ((u32)n >= G32(0x805a34)) return; float x[3]; for (int k = 0; k < 3; k++) x[k] = P[k] + V[k] * at; put3(0x9874b8, x); GF(0x80605c) = (float)n; G32(0x805a34) = n; land_cell(ob); return;
            }
            at = now; now += step;
        } while (now < t[i]); }
        NEXT(7);
    }
}
#ifdef COLCHECK
static const u32 col_out[][2] = {{0x805a34, 4}, {0x805a60, 4}, {0x805dc8, 4}, {0x80605c, 4}, {0x806218, 16}, {0x8062c0, 16}, {0x80abfc, 52}, {0x9874b8, 12}, {0x9894a0, 48}}; static u32 col_n[2], col_hit[2], col_bad[2];
static void col_copy(u8 *s, int in) { for (int i = 0; i < 9; i++) { u8 *a = (u8 *)(col_out[i][0] + D); if (in) memcpy(a, s, col_out[i][1]); else memcpy(s, a, col_out[i][1]); s += col_out[i][1]; } }
static void col_check(int w, u32 fn, u32 ob, u32 dir, u32 gp) {
    u8 s0[160] __attribute__((aligned(8))), s1[160] __attribute__((aligned(8))), s2[160] __attribute__((aligned(8))); memset(s0, 0, 160); memset(s1, 0, 160); memset(s2, 0, 160); col_copy(s0, 0); u32 io[13] = {0}; io[0] = ob; io[1] = dir; io[12] = gp; game_call(fn + D, io); col_copy(s1, 0); col_copy(s0, 1);
    if (w) straight(ob, (float *)dir); else flight(ob); col_copy(s2, 0); col_n[w]++; col_hit[w] += memcmp(s0 + 12, s1 + 12, 4) != 0;
    if (memcmp(s1, s2, 160) && col_bad[w]++ < 12) { say("COL %d differs:", w); for (int i = 0; i < 40; i++) if (memcmp(s1 + 4 * i, s2 + 4 * i, 4)) say(" word %d %08x %08x (%08x)", i, (unsigned)((u32 *)s1)[i], (unsigned)((u32 *)s2)[i], (unsigned)((u32 *)s0)[i]); say("\n"); }
    if ((col_n[0] + col_n[1]) % 20000 == 0) say("COLCHECK flights %u, hits %u, different %u; rays %u, hits %u, different %u\n", (unsigned)col_n[0], (unsigned)col_hit[0], (unsigned)col_bad[0], (unsigned)col_n[1], (unsigned)col_hit[1], (unsigned)col_bad[1]);
}
#endif
static void tests(Frame *f, u32 t, u32 fn, int with) {
    u32 *l = (u32 *)LIST0, cnt = (LIST1 - LIST0) / 4, o = *(u32 *)(t + 204);
    for (u32 i = 0; i < cnt; i++) { NEAR(i) { u32 a = l[i]; if (*(u32 *)(a + 20) >> 19 & 1) {
#ifdef COLCHECK
        if (fn != 0x1e5f68) col_check(fn == 0x1e5690, fn, a, with ? o : 0, f->r[28]); else
#else
        if (fn == 0x1e4700) flight(a); else if (fn == 0x1e5690) straight(a, (float *)o); else
#endif
        { u32 io[13] = {0}; io[0] = a; io[1] = with ? o : 0; io[12] = f->r[28]; game_call(fn + D, io); } G32(0x805f14)++; } o += 12; } }
}
u32 fast_1f0478(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); normals(t); tests(f, t, 0x1e5690, 1); return 0; }
u32 fast_1f05f0(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); normals(t); tests(f, t, 0x1e5f68, 1); return 0; }
u32 fast_1f3e10(Frame *f, Ctx *c) { normals(f->r[4]); return 0; }
u32 fast_1f3ed8(Frame *f, Ctx *c) { u32 t = f->r[4]; tree_mark(t, 0); tests(f, t, 0x1e4700, 0); return 0; }

/* ---------- the scene graph's small, hot functions. They are entered directly by the game's calls (quick[] in hooks.c). ---------- */
extern u32 node_call(u32 a, u32 b, u32 fn);
#define W32(a, o) (*(u32 *)((a) + (o)))
#define H16(a, o) (*(u16 *)((a) + (o)))
#define B8(a, o) (*(u8 *)((a) + (o)))
#define VT(s, o) W32(W32(s, 0), o)
#ifdef DRAWLOG
static u32 visit_in(u32 vis, u32 ch, u32 fn) { u32 up = vl_now; if (vl && vl_n < 6144) { vl[vl_n] = (Visit){vis, ch, fn - D, up, 0, sceKernelGetSystemTimeLow(), 0, 0}; vl_now = ++vl_n; } return up; }
static void visit_out(u32 up, u32 i) { if (i) { vl[i - 1].t1 = sceKernelGetSystemTimeLow(); vl[i - 1].end = vl_n; } vl_now = up; }
static u32 visit(u32 vis, u32 ch, const u32 *tbl) { u32 fn = tbl[*(u16 *)(ch + 6)], up = visit_in(vis, ch, fn), i = vl_now == up ? 0 : vl_now, r = node_call(vis, ch, fn); visit_out(up, i); return r; }
#else
static inline u32 visit(u32 vis, u32 ch, const u32 *tbl) { return node_call(vis, ch, tbl[*(u16 *)(ch + 6)]); }
#endif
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
/* What is smaller than a dot is left out (the original draws it): radius in pixels below tiny_px, only in the view with perspective; an empty sphere or a radius of 0
   (emitters) never counts as small. The limit must stay this low and must not depend on the load: with 10 pixels, growing to 38, blocks of the land, mines and whole worms
   came and went, and nobody could judge a shot. Only the parts of a figure (hands, eyes, hats: its body is still there) and what is smaller than a quarter of a worm
   (radius 4.6: splinters of an explosion; a mine has 6 to 8, a worm 20) go earlier, below part_px.
   tiny.txt: other limits "things parts", 0 = off. */
float tiny_px = 2, part_px = 5; static float fig_r;              /* fig_r: radius of the figure being visited, 0 outside */
u32 tiny_hist[8], tiny_n;
/* 433530(visitor, sphere): 0 outside the view, 1 cuts its border (+44 = 1), 2 inside (+44 = 0) */
u32 n_visible(u32 s, const float *sp) {
    if (sp[3] < 0) { W32(s, 44) = 0; return 2; }
    float c[4]; n_sphere(c, *(float **)(s + 56), sp); float x = c[0], y = c[1], z = c[2], r = c[3]; const float *p = (const float *)s; u32 in = 1;
#define SIDE(e) { float d = (e); if (fabsf(d) < r) in = 0; else if (d < 0) return 0; }
    if (B8(s, 64)) { SIDE(p[37] - z) B8(s, 66) = in ^ 1; SIDE(z + p[41]) float a = p[20] * z, b = p[18] * x; SIDE(a - b) SIDE(a + b) a = p[28] * z; b = p[27] * y; SIDE(a - b) SIDE(a + b)
        float w = tiny_px * p[20] * z; if (r > 0 && fabsf(z) > r && r * r * p[18] * p[18] * 57600.0f < w * w) { tiny_n++; return 0; } }
    else { z = -z; p += 18; for (int i = 0; i < 6; i++, p += 4) SIDE(x * p[0] + y * p[1] + z * p[2] + p[3]) }
    W32(s, 44) = in ^ 1; return in + 1;
}
static inline int tiny(u32 s, const float *sp) {
    float r = sp[3]; if (!(r > 0) || !B8(s, 64)) return 0;
    const float *m = *(float **)(s + 56), *p = (const float *)s; float z = fabsf(m[2] * sp[0] + m[6] * sp[1] + m[10] * sp[2] + m[14]); if (z <= r) return 0;
    float k = m[0] * m[0] + m[1] * m[1] + m[2] * m[2], lim = r * 2 < fig_r || r * r * k < 21 ? part_px : tiny_px, px2 = r * r * k * p[18] * p[18] * 57600.0f, d = p[20] * p[20] * z * z;       /* 240 pixels = the edge of the view */
#ifdef WHY
    { int i = 0; float l = 1; while (i < 7 && px2 > l * d) { i++; l *= 4; } tiny_hist[i]++; }
#endif
    if (px2 < lim * lim * d) { tiny_n++; return 1; } return 0;
}
static u32 visible(u32 s, u32 sphere) { u32 fn = VT(s, 116); return fn == 0x433530 + D ? n_visible(s, (float *)sphere) : node_call(s, sphere, fn); }
/* the list holds the children's number at +24, the children from +64 */
/* A group (table 7e2a20) with a place (table 7e5bb8) and an empty list of children: places kept for something that is not there. The map StormTheCastle has 300 of them in
   one list. Neither the view nor the spheres find anything in them; the place itself is worked out when something moves in. */
u32 n_empty; int empty_off;
static inline int empty_group(u32 k) { u32 one; return W32(k, 0) == 0x7e2a20 + D && !W32(W32(k, 44), 24) && (one = W32(k, 48)) && W32(one, 0) == 0x7e5bb8 + D && !empty_off; }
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
/* 4343c8: a node with its own 4x3 matrix (+20, only 4-byte aligned). One class of nodes (5b2bf0) always faces the view and has only a scale (+72); a table of virtual
   functions always belongs to the same class, so the class is asked for once. */
u32 n_node(u32 vis, u32 node) {
    static struct { u32 vt, flat; } known[16]; float m[16] __attribute__((aligned(16))); n_nodes++;
    u32 s = vis ? vis - 4 : 0, vt = W32(node, 0), old = W32(s, 56), r;
    asm volatile("lv.q C000, 0(%0)\n lv.q C010, 16(%0)\n lv.q C020, 32(%0)\n lv.q C030, 48(%0)\n lv.s S100, 20(%1)\n lv.s S101, 24(%1)\n lv.s S102, 28(%1)\n lv.s S110, 32(%1)\n lv.s S111, 36(%1)\n lv.s S112, 40(%1)\n"
        " lv.s S120, 44(%1)\n lv.s S121, 48(%1)\n lv.s S122, 52(%1)\n lv.s S130, 56(%1)\n lv.s S131, 60(%1)\n lv.s S132, 64(%1)\n vzero.s S103\n vzero.s S113\n vzero.s S123\n vone.s S133\n"
        " vtfm4.q C200, E000, C100\n vtfm4.q C210, E000, C110\n vtfm4.q C220, E000, C120\n vtfm4.q C230, E000, C130\n sv.q C200, 0(%2)\n sv.q C210, 16(%2)\n sv.q C220, 32(%2)\n sv.q C230, 48(%2)" : : "r"(old), "r"(node), "r"(m) : "memory");
    u32 h = vt >> 4 & 15; if (known[h].vt != vt) { known[h].flat = node_call(node, vt, W32(vt, 20)) == 0x5b2bf0 + D; known[h].vt = vt; }
    if (known[h].flat) { const float *z = (float *)(node + 72); m[0] = z[0]; m[1] = m[2] = 0; m[4] = 0; m[5] = z[1]; m[6] = 0; m[8] = m[9] = 0; m[10] = z[2]; }
    W32(s, 56) = (u32)m; ++W32(s, 48); r = children(vis, W32(W32(s, 24), 44)); W32(s, 56) = old; ++W32(s, 48); return r;
}
/* Which animated figures were drawn (or seen by any view) lately: written here, read by n_figure */
extern u32 pic_no; static struct { u32 node, pic, me, posed, part; } figs[256]; extern u32 part_now;
#define FIG(node) (figs + (((node) >> 4 ^ (node) >> 12) & 255))
u32 n_switches(u32 vis, u32 node) {                                                                /* 434248: a node that can be hidden or can switch states off */
    u32 s = vis ? vis - 4 : 0; if (B8(node, 11) & 4) return 0; if (empty_group(node)) { n_empty++; return 0; } u32 old = W32(s, 44); const float outer = fig_r; if (old && !visible(s, node + 20)) return 0; if (FIG(node)->node == node) { FIG(node)->pic = pic_no; FIG(node)->part = part_now; fig_r = *(float *)(node + 32); } u32 fl = B8(node, 11), a = B8(s, 67) != 0, b, one = W32(node, 48), r; if (fl & 32) B8(s, 67) = 0; b = B8(s, 68); if (fl & 64) B8(s, 68) = 0;
    if (one) { W32(s, 24) = node; r = visit(vis, one, *(u32 **)(vis + 24)); } else r = children(vis, W32(node, 44));
    B8(s, 68) = b; W32(s, 44) = old; B8(s, 67) = a; fig_r = outer; return r;
}
/* The game never marks a sphere as done (the visitor's flags at +88 are 0) and computes all of them again every picture. A child whose whole
   subtree came out the same 8 times is not visited any more, its sphere is remembered; it is looked at again when that is 4 pictures old (by age:
   when a parent is looked at, its children are due as well). What starts to move there is noticed at most 3 pictures late.
   Small changes (less than a quarter of the radius: parts of animated figures) are followed every second picture. norest.txt: off. */
#define NREST 4096
typedef struct { u32 node, last, same, slow; u32 c[4]; } Rest; static Rest *rest; static u32 n_changed, n_jumped; u32 pic_no, n_resting, n_spheres; int rest_off;
u32 n_bounds(u32 vis, u32 node) {                                                                  /* 42d850: sphere around all children */
    if (!rest) { extern void *gx_memory(u32); if ((rest = gx_memory(NREST * sizeof *rest))) memset(rest, 0, NREST * sizeof *rest); else { static Rest few[2]; rest = few; rest_off = 1; } }      /* not in the program: that has no room left */
    u32 s = vis ? vis - 4 : 0; if (!W32(node, 40)) { node_call(s, node + 20, VT(s, 68)); return 0; }
    float c[4]; u32 *w = (u32 *)c; const u32 *z = &G32(0x98dfc0); int plain = !B8(s, 85) && !rest_off; if (!plain) z = (u32 *)(B8(s, 85) ? node_call(s, 0, VT(s, 64)) : 0x98dfc0 + D); for (int i = 0; i < 4; i++) w[i] = z[i];
    u32 list = W32(node, 44), *q = (u32 *)(list + 64), *e = q + W32(list, 24); const u32 *tbl = *(u32 **)(s + 28);
    for (; q != e; q++) {
        u32 ch = *q; if (plain && *(float *)(ch + 32) < 0 && W32(ch, 40) == 1 && empty_group(ch)) { n_empty++; continue; } Rest *k = rest + (rest_off ? 0 : (ch >> 4 ^ ch >> 14) & (NREST - 1)), *k2 = (Rest *)((u32)k ^ sizeof *k); n_spheres++; if (k->node != ch && (k2->node == ch || k2->last < k->last)) k = k2;
        if (plain && k->node == ch) { u32 age = pic_no - k->last; if (age < 4 && (k->same >= 8 || (k->slow && age < 2))) { n_resting++; n_union(c, c, (float *)k->c); continue; } } else { k->node = ch; k->same = k->slow = 0; }
        u32 before = n_changed, jumped = n_jumped, r = visit(vis, ch, tbl); if ((s32)r < 0) return r; n_union(c, c, (float *)(s + 44));
        if (k->node == ch) {
            const u32 *n = (u32 *)(s + 44); u32 d = 0; const float *a = (float *)k->c, *b = (float *)n; float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2], t = a[3] - b[3]; int jump = !(16.0f * (x * x + y * y + z * z + t * t) <= b[3] * b[3]) && !(a[3] < 0 && b[3] < 0);
            for (int i = 0; i < 4; i++) { d |= k->c[i] ^ n[i]; k->c[i] = n[i]; } n_changed += d != 0; n_jumped += jump; k->same = before == n_changed ? k->same + 1 : 0; k->slow = jumped == n_jumped; k->last = k->same == 8 ? pic_no - (ch >> 5 & 3) : pic_no;
        } else { n_changed++; n_jumped++; }
    }
    for (int i = 0; i < 4; i++) ((u32 *)(node + 20))[i] = w[i]; node_call(s, (u32)c, VT(s, 68)); if (W32(s, 88) & 8) W32(node, 40) = 0; return 0;
}

extern u32 node_call(u32 a, u32 b, u32 fn), hot_addr(u32 a);
/* 58c3f0(queues, number, now): the scheduler of the game logic. A queue is {events, finished ids, table}; events {id, time} are sorted by time, then by the
   name of the task's class, then by the task's number. The earliest event that is due is taken out, its task runs and says when it wants to run
   again: 0 = finished, -1 = not at all. The original fetched both names through six calls for every comparison; a class keeps its name, so it is
   remembered by the table of virtual functions. EXTRA=-DSCHEDTEST compares every remembered name with a fetched one. */
u32 n_events, n_names; static u32 sched_now; static u32 h_alloc, h_alloc2, h_free;
#define MANAGER G32(0x805b1c)
static u32 task_of(u32 id) { if (id == ~0u) return 0; u32 e = W32(W32(MANAGER, 28), 0) + (id & 0xfff) * 36; return W32(e, 20) == id ? W32(e, 12) : 0; }
static const char *name_fetch(u32 task) { u32 k = node_call(task, 0, VT(task, 20)); return *(const char **)node_call(k, 0, VT(k, 24)); }
static const char *name_of(u32 task) {
    static struct { u32 vt; const char *name; } known[256]; u32 vt = W32(task, 0), h = (vt >> 3 ^ vt >> 10) & 255; if (known[h].vt != vt) { n_names++; known[h].name = name_fetch(task); known[h].vt = vt; }
#ifdef SCHEDTEST
    { extern void say(const char *, ...); static u32 n, bad; const char *r = name_fetch(task); n++; if (r != known[h].name && bad++ < 10) say("SCHED: name %s, remembered %s\n", r, known[h].name); if (n % 20000 == 0) say("SCHED: %u names, %u wrong\n", (unsigned)n, (unsigned)bad); }
#endif
    return known[h].name;
}
static int event_before(u32 id, u32 time, const u32 *e) {
    if (time != e[1]) return time < e[1]; u32 a = task_of(id), b = task_of(e[0]); if (!a) return 0; if (!b) return 1;
    if (W32(a, 0) != W32(b, 0)) { const char *x = name_of(a), *y = name_of(b); int c = x == y ? 0 : strcmp(x, y); if (c) return c < 0; } return W32(a, 24) < W32(b, 24);
}
/* room for one more at the end of a vector {begin, end, ?, limit}: twice the size, as the original */
static void vec_grow(u32 *v, u32 size) {
    if (v[1] != v[3]) return; if (!h_free) { h_alloc = hot_addr(0x4f6430); h_alloc2 = hot_addr(0x563758); h_free = hot_addr(0x4f42b8); }
    u32 used = v[1] - v[0], bytes = used ? used * 2 : size, n = node_call(bytes, 0, h_alloc); if (!n) n = node_call(bytes, 0, h_alloc2); if (used) memcpy((void *)n, (void *)v[0], used); if (v[0]) node_call(v[0], 0, h_free); v[0] = n; v[1] = n + used; v[3] = n + bytes;
}
/* the call of a task; tasks.txt: timed, with the function called */
extern u32 task_watch; extern u32 task_timed(u32 task, u32 time, u32 fn);
static inline u32 node_callt(u32 task, u32 time, u32 fn) { return task_watch ? task_timed(task, time, fn) : node_call(task, time, fn); }
void n_schedule(u32 *queues, u32 number, u32 now) {
    B8(0x6fb4c8 + D, 0) = 1; sched_now = now;
    while (!B8(MANAGER, 56)) {
        u32 best = ~0u, *q = 0; for (u32 i = 0; i < number; i++) { const u32 *v = (u32 *)queues[3 * i]; if (v[0] == v[1]) continue; u32 t = W32(v[0], 4); if (t <= now && t < best) { best = t; q = queues + 3 * i; } }
        if (!q) return; u32 *v = (u32 *)q[0], id = W32(v[0], 0), time = W32(v[0], 4), rest = v[1] - v[0] - 8; if (rest) memmove((void *)v[0], (void *)(v[0] + 8), rest); v[1] -= 8;
        u32 tab = q[2], e = id == ~0u ? 0 : W32(tab, 0) + (id & 0xfff) * 36; if (!e || W32(e, 20) != id) continue;
        u32 task = W32(e, 12); W32(tab, 36) = time; W32(MANAGER, 52) = time; n_events++; u32 dt = node_callt(task, time, VT(task, 32));
        if (B8(MANAGER, 56)) { now = time; W32(q[2], 32) = time; W32(MANAGER, 48) = time; }
        if (!dt) { v = (u32 *)q[1]; vec_grow(v, 4); W32(v[1], 0) = id; v[1] += 4; continue; } if (dt == ~0u) continue;
        time += dt; u32 lo = 0, hi = (v[1] - v[0]) >> 3; const u32 *ev = (const u32 *)v[0]; while (lo < hi) { u32 mid = (lo + hi) >> 1; if (event_before(id, time, ev + 2 * mid)) hi = mid; else lo = mid + 1; }
        vec_grow(v, 8); u32 at = v[0] + 8 * lo; if (v[1] != at) memmove((void *)(at + 8), (void *)at, v[1] - at); W32(at, 0) = id; W32(at, 4) = time; v[1] += 8;
    }
}
/* 3f0430(figure, seconds): the figure's time goes on, then its animation puts every bone in place. About 43 figures in a match, most of them not in view
   (trees, crates, parts of the menus): those are posed every 4th picture only, their time goes on. The time is absolute, so nothing is lost.
   Never twice a picture. slow.txt with 3f0430: as in the original. */
int part_waits(u32 i);
extern u32 node_callf(u32 a, u32 b, u32 fn, float x); u32 n_poses, n_poses_saved;
u32 n_figure(u32 me, float dt) {
    static u32 h_bone; float t = *(float *)(me + 200) += dt; u32 node = W32(me, 120); n_poses++; if (!h_bone) h_bone = hot_addr(0x3e4878);
    if (FIG(node)->node == node && FIG(node)->me == me) { u32 age = pic_no - FIG(node)->posed, part = FIG(node)->part; if (part ? !age || part_waits(part - 1) : !age || (pic_no - FIG(node)->pic > 1 && age < 4)) { n_poses_saved++; return 0; } }
    else { FIG(node)->node = node; FIG(node)->me = me; FIG(node)->pic = pic_no; FIG(node)->part = 0; } FIG(node)->posed = pic_no;
    u32 a = W32(me, 196); node_callf(a, a, VT(a, 40), t); a = W32(me, 196); node_call(a, (B8(W32(me, 120), 11) >> 5 & 1) ^ 1, VT(a, 36));
    if (!(B8(W32(me, 120), 11) >> 5 & 1)) for (u32 i = 0; i < (u32)((s32)(W32(me, 108) - W32(me, 104)) >> 2); i++) node_call(me, i, h_bone);
    u32 out[16] __attribute__((aligned(16))); a = W32(me, 196); node_call(a, (u32)out, VT(a, 44)); return 0;
}

/* 1f0f90(land), once while a level loads: for every ball of the land the others that stand between it and the sun, or in the same direction from its lamp (112). The original compares
   each with each twice, first to count, then to store (5 s on StormTheCastle). Here the balls lie side by side and the first round keeps what it finds.
   Tables: 8062e0 first ball of each piece (16 bits), 8062e4 first entry of each ball, 8062e8 piece of each ball (16 bits), 8062ec the entries (16 bits). EXTRA=-DSHADECHECK compares. */
typedef struct { float x, y, z, r; u32 id, at; } Ball;
extern void *gx_memory(u32 n), gx_release(void *p); extern u32 node_call3(u32 a, u32 b, u32 c, u32 fn);
static int shades(const Ball *i, const Ball *j, const float *l, int same) {
    float x = i->x - j->x, y = i->y - j->y, z = i->z - j->z, R = j->r + i->r, d = x * l[0] + y * l[1] + z * l[2];
    if (d < 1000.0f + R && (same ? 0 < d : -R < d) && x * x + y * y + z * z < R * R + d * d) return 1;
    if (j->id != i->id || i->id == 255) return 0;
    const float *c = (float *)(W32(G32(0x5b8060), 32) + i->id * 48); float a[3] = {i->x - c[0], i->y - c[1], i->z - c[2]}, b[3] = {j->x - c[0], j->y - c[1], j->z - c[2]};
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]); if (la == 0) return 1; if (!(la < lb + R)) return 0;
    float s = lb / la, u = a[0] * s - b[0], v = a[1] * s - b[1], w = a[2] * s - b[2], q = j->r + i->r * lb / la; return u * u + v * v + w * w < q * q;
}
static u32 shade_all(u32 land, const Ball *ball, const u16 *own, const u32 *list, u32 total, const float *l, u32 *start, u16 *out, u32 room, u32 h) {
    u32 n = 0; for (u32 k = 0; k < total; k++) {
        if (start) start[k] = n; if (h) node_call3(land, ball[k].at, (u32)l, h);
        if (!(W32(list[own[k]], 20) >> 21 & 1)) continue; for (u32 m = 0; m < total; m++) if (m != k && shades(ball + k, ball + m, l, own[k] == own[m])) { if (n < room) out[n] = m; n++; }
    }
    return n;
}
#define ROOM 65536
static u32 shade(u32 land) {
    static u32 h_new, h_get, h_map; if (!h_new) { h_new = hot_addr(0x4f6540); h_get = hot_addr(0x251bc8); h_map = hot_addr(0x1f0b78); }
    float l[4] = {0}; u32 name = 0x73a2a0 + D; node_call((u32)&name, (u32)l, h_get); float k = 1.0f / sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]); l[2] *= k; l[0] *= k; l[1] *= k;
    const u32 *list = (u32 *)LIST0; u32 n = (LIST1 - LIST0) / 4, total = 0; u16 *first = (u16 *)(G32(0x8062e0) = node_call((n + 1) * 2, 0, h_new));
    for (u32 i = 0; i < n; i++) { first[i] = total; total += W32(W32(W32(list[i], 0), 44), 24); } first[n] = total;
    u32 *start = (u32 *)(G32(0x8062e4) = node_call((total + 1) * 4, 0, h_new)); u16 *own = (u16 *)(G32(0x8062e8) = node_call((total + 1) * 2, 0, h_new));
    Ball *ball = gx_memory(total * sizeof(Ball) + 16); u16 *found = gx_memory(ROOM * 2); u32 b = 0; if (!ball) { say("shades: no memory\n"); gx_release(found); memset(start, 0, (total + 1) * 4); G32(0x8062ec) = node_call(2, 0, h_new); return 0; }
    for (u32 i = 0; i < n; i++) { u32 c = W32(W32(list[i], 0), 44); for (u32 j = 0; j < W32(c, 24); j++, b++) { u32 s = W32(c, 64 + 4 * j); own[b] = i; memcpy(&ball[b], (void *)(s + 20), 16); ball[b].id = B8(s, 112); ball[b].at = s; } }
    u32 pairs = shade_all(land, ball, own, list, total, l, start, found, found ? ROOM : 0, h_map); u16 *out = (u16 *)(G32(0x8062ec) = node_call(pairs * 2, 0, h_new));
    if (found && pairs <= ROOM) memcpy(out, found, pairs * 2); else shade_all(land, ball, own, list, total, l, 0, out, pairs, 0);
    start[total] = pairs; gx_release(ball); gx_release(found); say("shades: %u pieces, %u balls, %u entries\n", (unsigned)n, (unsigned)total, (unsigned)pairs); return 0;
}
u32 shade_old[2];
u32 n_shade(u32 land) {
#ifdef SHADECHECK
    u32 *t = (u32 *)(0x1f0f90 + D), mine[2] = {t[0], t[1]}, a = sceKernelGetSystemTimeLow(); t[0] = shade_old[0]; t[1] = shade_old[1]; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
    node_call(land, 0, 0x1f0f90 + D); a = sceKernelGetSystemTimeLow() - a; t[0] = mine[0]; t[1] = mine[1]; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
    u32 old[4] = {G32(0x8062e0), G32(0x8062e4), G32(0x8062e8), G32(0x8062ec)}, n = (LIST1 - LIST0) / 4, total = ((u16 *)old[0])[n], pairs = ((u32 *)old[1])[total], b = sceKernelGetSystemTimeLow(); shade(land); b = sceKernelGetSystemTimeLow() - b;
    int d0 = memcmp((void *)old[0], (void *)G32(0x8062e0), n * 2 + 2), d1 = memcmp((void *)old[1], (void *)G32(0x8062e4), total * 4 + 4), d2 = memcmp((void *)old[2], (void *)G32(0x8062e8), total * 2);
    say("shades checked: %u entries before, different: %d %d %d %d; original %u ms, C %u ms\n", (unsigned)pairs, d0, d1, d2, d1 ? -1 : memcmp((void *)old[3], (void *)G32(0x8062ec), pairs * 2), (unsigned)a / 1000, (unsigned)b / 1000); return 0;
#else
    return shade(land);
#endif
}

/* 22ec10(emitter, time): moves all particles of an emitter, about 55 a picture on StormTheCastle. It works with the time since its last turn (+40), so emitters whose
   particles were drawn outside the view (gfx.c, particles_unseen) get a turn every 4th picture only. Entered through its table of functions (emitter_hook). */
extern int particles_unseen(u32 set); extern int gx_over; u32 n_emitters, n_emitters_saved; static u32 h_emitter;
static u32 n_emitter(u32 me, u32 time) {
    u32 ob = W32(me, 292), dt = time - W32(me, 40); n_emitters++;
    if (gx_over && W32(me, 36) && W32(me, 56) && dt < 50) { n_emitters_saved++; return 0; }          /* too much work: every 2nd picture */
    if (ob && W32(me, 36) && W32(me, 56) && dt < 140) { u32 mesh = W32(ob, 168), set = mesh ? W32(mesh, 52) : 0; if (set && particles_unseen(set)) { n_emitters_saved++; return 0; } }
    return node_call(me, time, h_emitter);
}
void emitter_hook(void) { u32 *t = (u32 *)(0x704fc0 + D); h_emitter = *t; if (h_emitter == hot_addr(0x22ec10) || h_emitter == 0x22ec10 + D) *t = (u32)n_emitter; else say("emitters: other table than expected, left as it is\n"); }
/* 2d36d8(task, time): the camera. The original moves it twice in every step of the logic, each time by 0.02 s, so four times in a picture. Here once by 0.04 s:
   the constant is changed in the code of 145110 (camera_step), whose smoothing takes it as a parameter. Of two steps due in one picture only the last one moves the
   camera, by the time of both: nobody sees the one between. cam2.txt: every step. */
static u32 h_camera; static float cam_dt; int cam_all; u32 n_cam, n_cam_saved;
u32 n_camera(u32 task, u32 time) {
    u32 cam = G32(0x5b6fc4), next = G32(0x71fec8); static float owed; n_cam++; if (!cam) { owed = 0; return next; }
    owed += 0.04f; if (!cam_all && owed < 0.15f && (s32)next > 0 && time + next <= sched_now) { n_cam_saved++; return next; }
    cam_dt = owed; owed = 0; node_call(cam, time, h_camera); return next;
}
int camera_step(void) {
    u32 *p = (u32 *)(0x145110 + D), at[2] = {0x48 / 4, 0x3a0 / 4}; h_camera = hot_addr(0x145110);
    for (int i = 0; i < 2; i++) if (p[at[i]] != 0x3c013ca3 || p[at[i] + 1] != 0x3421d70b) return 0;      /* lui at / ori at: 0.02f */
    u32 v = (u32)&cam_dt; for (int i = 0; i < 2; i++) { p[at[i]] = 0x3c010000 | ((v + 0x8000) >> 16); p[at[i] + 1] = 0x8c210000 | (v & 0xffff); } return 1;       /* lui at / lw at: cam_dt */
}

#define S16(a, o) (*(s16 *)((a) + (o)))
/* 108380(): the computer player plans its move. The original does steps (104730) until they add up to a budget of 100. One step can hold a complete search for a way
   and lasts up to 150 ms, so the steps run on a thread of their own, which takes turns with the caller: after PLAN_US it stops between two nodes of the search
   (n_search, below) until the next picture. The two never run at the same time. Who throws the plan away (104908) lets the step end first.
   Do not time functions that the planning calls: the watches keep one stack for both. */
#ifdef PLANCHECK        /* a sum over everything the search finds, to compare the C version with the original (slow.txt) */
#define PLAN_US 3000000
void o_reach(Frame *f, Ctx *c) {
    static u32 sum, n; u32 v[6] = {S16(f->r[5], 2), S16(f->r[5], 4), (s16)f->r[6], (s16)f->r[7], f->r[8], f->r[9]}; for (int i = 0; i < 6; i++) sum = (sum ^ v[i]) * 16777619u;
    if (!(++n % 2000)) say("search: %u found, sum %08x\n", (unsigned)n, (unsigned)sum);
}
#else
#define PLAN_US 7000
#endif
/* Runs with a fixed seed (tests) count nodes instead of the time: every run is the same then. */
#define PLAN_NODES 12
extern u32 seed; u32 n_plans, n_plans_cut, n_plans_drained, plan_most, n_plan_nodes, plan_us; static u32 plan_nodes; SceUID plan_thread = -1;
static SceUID plan_go, plan_back; static u32 plan_gp, plan_t0, plan_us_max = 3000; static int plan_busy, plan_on, plan_hurry;
static int plan_main(SceSize n, void *a) {
    static Ctx c __attribute__((aligned(16))); u32 io[13]; set_ctx(&c);
    for (;;) { sceKernelWaitSema(plan_go, 1, 0); memset(io, 0, sizeof io); io[12] = plan_gp; game_call(hot_addr(0x104730), io); plan_busy = 0; sceKernelSignalSema(plan_back, 1); }
    return 0;
}
static void plan_run(void) {        /* a new step or the rest of the last one */
    plan_busy = plan_on = 1; sceKernelSignalSema(plan_go, 1); sceKernelWaitSema(plan_back, 1, 0); plan_on = 0;
}
static void plan_pause(void) {
    if (!plan_on) return;
    n_plan_nodes++; plan_nodes++; if (plan_hurry || (seed ? plan_nodes <= PLAN_NODES : sceKernelGetSystemTimeLow() - plan_t0 < plan_us_max)) return;
    sceKernelSignalSema(plan_back, 1); sceKernelWaitSema(plan_go, 1, 0);
}
void o_plan_end(Frame *f, Ctx *c) { if (plan_on || !plan_busy) return; plan_hurry = 1; plan_run(); plan_hurry = 0; n_plans_drained++; }
u32 n_plan(void) {
    static u32 pic, spent; float *budget = (float *)(0x5b6104 + D); if (pic != pic_no) {
        extern u32 busy_us; u32 others = busy_us - (pic_no - pic == 1 && spent < busy_us ? spent : 0);        /* the work of the last picture without the planning */
        plan_us_max = others > 28000 ? 1000 : 29000 - others > PLAN_US ? PLAN_US : 29000 - others; pic = pic_no; spent = 0; plan_nodes = 0; }
    if (plan_thread < 0) {
        plan_go = sceKernelCreateSema("plan", 0, 0, 1, 0); plan_back = sceKernelCreateSema("planned", 0, 0, 1, 0);
        plan_thread = sceKernelCreateThread("plan", plan_main, sceKernelGetThreadCurrentPriority(), 0x10000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, 0); sceKernelStartThread(plan_thread, 0, 0);
    }
    asm volatile("move %0, $28" : "=r"(plan_gp));
    *budget -= 100; if (*budget > 100) *budget = 200; W32(0x5b6108 + D, 0)++;
    while (plan_busy || (W32(0x5b60fc + D, 0) != 7 && *budget < 100)) {
        if (seed ? plan_nodes >= PLAN_NODES || spent >= 1000000 : spent >= plan_us_max) { *budget = 100; n_plans_cut++; break; }
        if (!plan_busy) n_plans++, plan_nodes++;
        u32 t = sceKernelGetSystemTimeLow(); plan_t0 = t - spent; plan_run(); t = sceKernelGetSystemTimeLow() - t; spent += t; plan_us += t; if (t > plan_most) plan_most = t;
    }
    return 0;
}

/* 101fe8(search, node): the neighbours of a node in the search for a way. The map consists of rectangles (28.. x0, y0, x1, y1; two layers: +36 blocked, +68 floor, +100 ceiling).
   First the eight fields around the node, the diagonal ones only between two free ones, then from the lower layer the jumps: a table for each of two kinds has the
   lowest and highest curve over every distance; the curve must stay below the ceiling on its way back to the node. */
#define FL(a, o) (*(float *)((a) + (o)))
extern u32 node_call6(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 fn);
static inline int map_in(u32 r, int x, int y) { return x >= S16(r, 28) && x < S16(r, 32) && y >= S16(r, 30) && y < S16(r, 34); }
static inline u32 map_at(u32 g, int x, int y) {      /* 117ca8 */
    u32 r = W32(g, 32); if (map_in(r, x, y)) return r;
    for (u32 *p = (u32 *)W32(g, 92), *e = (u32 *)W32(g, 96); p < e; p++) if (map_in(*p, x, y)) { W32(g, 32) = *p; return *p; }
    return 0;
}
static inline int map_index(u32 r, int x, int y) { return ((s16)y - S16(r, 30)) * (S16(r, 32) - S16(r, 28)) + (s16)x - S16(r, 28); }
static inline float map_height(u32 g, int x, int y, int layer, int o) { u32 r = map_at(g, x, y); return r ? ((float *)W32(r, layer * 16 + o))[map_index(r, x, y)] : FL(g, 112); }
static u32 h_reach;
static int step_to(u32 s, u32 node, u32 g, int x, int y, float floor, float ceiling) {
    u32 r = map_at(g, x, y); if (!r) return 0;      /* outside of the map counts as blocked */
    int i = map_index(r, x, y);
    for (int k = 0; k < 2; k++) {
        if (((u8 *)W32(r, k * 16 + 36))[i]) continue;
        if (FL(s, 0x8038) < ((float *)W32(r, k * 16 + 100))[i] - floor || FL(s, 0x803c) < ceiling - ((float *)W32(r, k * 16 + 68))[i]) continue;
        node_call6(s, node, (s16)x, (s16)y, k, 0, h_reach); return 1;
    }
    return 0;
}
u32 n_search(u32 s, u32 node) {
    plan_pause(); if (!h_reach) h_reach = hot_addr(0x102f68);
    u32 g = G32(0x805a1c); int x = S16(node, 2), y = S16(node, 4), layer = B8(node, 6); float floor = map_height(g, x, y, layer, 68), ceiling = map_height(g, x, y, layer, 100);
    int l = step_to(s, node, g, x - 1, y, floor, ceiling), r = step_to(s, node, g, x + 1, y, floor, ceiling), d = step_to(s, node, g, x, y - 1, floor, ceiling), u = step_to(s, node, g, x, y + 1, floor, ceiling);
    if (l && d) step_to(s, node, g, x - 1, y - 1, floor, ceiling);
    if (r && d) step_to(s, node, g, x + 1, y - 1, floor, ceiling);
    if (l && u) step_to(s, node, g, x - 1, y + 1, floor, ceiling);
    if (r && u) step_to(s, node, g, x + 1, y + 1, floor, ceiling);
    if (layer) return 0;
    for (int kind = 0; kind < 2; kind++) {
        if (!B8(s, 0x8044 + kind)) continue;
        int n = W32(g, 56 + kind * 4); u32 curves = W32(g, 64 + kind * 4);
        for (int dx = 1 - n; dx < n; dx++) for (int dy = 1 - n; dy < n; dy++) {
            int X = x + dx, Y = y + dy, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy; u32 m = map_at(g, X, Y), e = curves + (ay * n + ax) * 12; if (!m || !B8(e, 0)) continue;
            int i = map_index(m, X, Y); float high = FL(e, 4), low = FL(e, 8);
            for (int k = 0; k < 2; k++) {
                if (((u8 *)W32(m, k * 16 + 36))[i]) continue;
                float a = ((float *)W32(m, k * 16 + 68))[i] - ceiling, b = ((float *)W32(m, k * 16 + 100))[i] - floor;
                if (!(b < high && low < b && a < high && low < a)) continue;
                int sx = dx >= 1 ? -1 : 1, sy = dy >= 1 ? -1 : 1, cx = X, cy = Y, hit = 0; float slope = dy ? (float)ax / (float)ay : 0, w = low < high ? (high - (b + a) * 0.5f) / (high - low) : 0;
                while (k || cx != x || cy != y) {
                    int px = cx < x ? x - cx : cx - x, py = cy < y ? y - cy : cy - y;
                    if (cx != X || cy != Y) { u32 q = curves + (py * n + px) * 12; if (FL(q, 8) * w + (1.0f - w) * FL(q, 4) <= map_height(g, cx, cy, 0, 100) - floor) { hit = 1; break; } }
                    if (dy && py && !(slope < (float)px / (float)py)) cy += sy; else if (dx) cx += sx; else break;
                }
                if (!hit) node_call6(s, node, (s16)X, (s16)Y, k, 3 + kind, h_reach);
            }
        }
    }
    return 0;
}

/* 3d0db8(): the game waits for the next picture by reading a counter in a loop. The same here, but the time counts as idle. */
u32 n_wait(void) {
    static u32 before, after; extern u32 idle_us; if (!after) { before = hot_addr(0x3d4b10); after = hot_addr(0x3d36c8); } node_call(0, 0, before);
    volatile u32 *c = (u32 *)(0x6f7100 + D); u32 t = sceKernelGetSystemTimeLow(); while (c[0] == c[1]); idle_us += sceKernelGetSystemTimeLow() - t; c[1] = c[0]; return node_call(0, 0, after);
}

/* The visitor's own sphere (+44) and the box around it (+60): 42e350 returns the sphere, 42e358 sets both */
extern u32 node_call3(u32 a, u32 b, u32 c, u32 fn), hot_addr(u32 a);
static u32 h_get, h_put, h_angles, h_queue, h_record;
void fast_init(void) { { SceUID e = test_open("noempty.txt"); if (e >= 0) { sceIoClose(e); empty_off = 1; } } { extern int quads_off; SceUID e = test_open("noquads.txt"); if (e >= 0) { sceIoClose(e); quads_off = 1; } } { char t[16] = {0}; SceUID o = test_open("tiny.txt"); if (o >= 0) { int a = 0, b = 0; sceIoRead(o, t, 15); sceIoClose(o); sscanf(t, "%d %d", &a, &b); tiny_px = a; part_px = b; } } h_get = hot_addr(0x42e350); h_put = hot_addr(0x42e358); h_angles = hot_addr(0x42beb0); h_queue = hot_addr(0x4339b8); h_record = hot_addr(0x4e8c98); { extern int run_off; SceUID o = test_open("norun.txt"); if (o >= 0) { run_off = 1; sceIoClose(o); } } { extern int lights_all; SceUID o = test_open("nolights.txt"); if (o >= 0) { lights_all = 1; sceIoClose(o); } } { SceUID o = test_open("norest.txt"); if (o >= 0) { rest_off = 1; sceIoClose(o); } } }
static inline const u32 *sphere_get(u32 s) { u32 fn = VT(s, 64); return fn == h_get ? (const u32 *)(s + 44) : (const u32 *)node_call(s, 0, fn); }
static inline void copy4(u32 *a, const u32 *b) { u32 x = b[0], y = b[1], z = b[2], w = b[3]; a[0] = x; a[1] = y; a[2] = z; a[3] = w; }
static void sphere_put(u32 s, u32 from) {
    u32 fn = VT(s, 68); if (fn != h_put) { node_call(s, from, fn); return; }
    copy4((u32 *)(s + 44), (const u32 *)from); const float *c = (const float *)(s + 44); float *b = (float *)(s + 60), r = c[3];
    if (r < 0) { memcpy(b, (void *)(0x989c08 + D), 24); return; } float x = c[0], y = c[1], z = c[2]; b[0] = x - r; b[1] = y - r; b[2] = z - r; b[3] = x + r; b[4] = y + r; b[5] = z + r;
}
static inline u32 base_visit(u32 vis, u32 node, u32 cls) { return node_call(vis, node, (*(u32 **)(vis + 24))[W32(cls, 32) & 0x3ff]); }     /* as a node of the class cls */
u32 n_bshape(u32 vis, u32 node) {                                                                  /* 42d9f8: sphere of a node with a matrix */
    u32 s = vis - 4, st = W32(node, 40), one;
    if (!st || st == 2) {
        u8 old = B8(s, 85); sphere_put(s, node + 20); if (st) B8(s, 85) = 1; else if (!old) return 0;
        W32(node, 40) = 1; u32 r = base_visit(vis, node, W32(node_call(node, 0, VT(node, 20)), 20)); W32(node, 40) = 0; if (st) B8(s, 85) = old; return r;
    }
    if (!(one = W32(node, 48))) return n_bounds(vis, node);
    W32(s, 24) = node; visit(vis, one, *(u32 **)(vis + 24)); copy4((u32 *)(node + 20), sphere_get(s)); if (W32(s, 88) & 8) W32(node, 40) = 0; return 0;
}
u32 n_bone(u32 vis, u32 node) {                                                                    /* 42dba8: sphere of a node with one child */
    u32 s = vis - 4, one = W32(node, 52); if (!W32(node, 40)) { if (B8(s, 85)) copy4((u32 *)(node + 20), sphere_get(s)); sphere_put(s, node + 20); return 0; }
    sphere_put(s, 0x98dfc0 + D); if (one) visit(vis, one, *(u32 **)(vis + 24)); copy4((u32 *)(node + 20), sphere_get(s)); if (W32(s, 88) & 2) W32(node, 40) = 0; return 0;
}
/* Matrix nodes: the 3x3 part (+20) from angles (+84), order (+108) and scale (+72), the place (+56) from +96; bit 1 of +11: has changed */
static void pose_end(u32 node) {
    float *m = (float *)(node + 20); const float *k = (const float *)(node + 72); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[3 * i + j] *= k[i];
    u32 x = W32(node, 96), y = W32(node, 100), z = W32(node, 104); W32(node, 56) = x; W32(node, 60) = y; W32(node, 64) = z;
}
#define ANGLES(a, order, m) node_call3(a, order, (u32)(m), h_angles)
u32 n_pose(u32 vis, u32 node) {                                                                    /* 42ceb8 */
    if (B8(node, 11) & 2) { B8(node, 11) &= 0xfd; ANGLES(node + 84, W32(node, 108), node + 20); pose_end(node); }
    return base_visit(vis, node, G32(0x5b2b14));
}
u32 n_pose3(u32 vis, u32 node) {                                                                   /* 42c458: with two more rotations */
    if (B8(node, 11) & 2) { float a[9], b[9], c[9], t[9]; B8(node, 11) &= 0xfd; ANGLES(node + 84, W32(node, 108), a); ANGLES(node + 124, 0, b); ANGLES(node + 112, 0, c); n_mul33(t, b, a); n_mul33((float *)(node + 20), t, c); pose_end(node); }
    return base_visit(vis, node, G32(0x5b2b14));
}
u32 n_inner(u32 vis, u32 node) {                                                                   /* 436f10: children of the node being visited */
    u32 s = vis - 4, old = W32(s, 172), at = W32(vis, 20), r = 0; W32(s, 172) = node; if (at) r = children(vis, W32(at, 44)); W32(s, 172) = old; return r;
}
/* 4339b8(visitor, list, node): one entry (matrix, lights, material, depth) into a list of things to draw. The rare cases (a new set of lights, a
   vector or block that has to grow) stay with the original, before anything was changed. */
u32 n_queued, n_queue_slow;
/* room for an entry: blocks {next, begin, end, free} in a chain. The first one stays the first when it is full, so it must not be asked whether something was added: n_queued tells. */
static inline u32 entry_new(u32 s) { for (u32 b = W32(s, 244); b; b = W32(b, 0)) { u32 q = W32(b, 12); if (16 < W32(b, 8) - q) { W32(b, 12) = q + 16; return q; } } return node_call(s + 240, 16, h_record); }
static void enqueue(u32 s, u32 id, u32 node) {
    u32 l = W32(s, 292) + id * 16, mode = W32(l, 12); if (mode == 3) return; n_queued++;
    int fresh = W32(s, 48) != W32(s, 52), room = !fresh || (W32(s, 208) != 512 && W32(s, 252) != W32(s, 256));
    if (((u32 *)W32(s, 276))[*(u16 *)(s + 288)] != W32(s, 172) || !room || W32(l, 4) == W32(l, 8)) { n_queue_slow++; node_call3(s, id, node, h_queue); return; }
    u32 in = W32(s, 44) ? 63 : 0, m = W32(s, 60);
    if (fresh) {
        u32 i = W32(s, 208); m = *(u32 *)W32(s, 204) + i * 112; W32(s, 208) = i + 1; memcpy((void *)(m + 32), (void *)W32(s, 56), 64); *(u16 *)(m + 96) = in; W32(s, 60) = m;
        u32 e = W32(s, 252); *(u32 *)e = m; W32(s, 252) = e + 4; W32(s, 52) = W32(s, 48);
    } else if (m) *(u16 *)(m + 96) |= in;
    u32 r = entry_new(s);
    if (!mode) W32(r, 8) = 0; else if (mode < 3) { const float *a = (float *)W32(s, 56), *c = (float *)(node + 20); *(float *)(r + 8) = c[0] * a[2] + c[1] * a[6] + c[2] * a[10] + a[14]; }
    W32(r, 12) = ((W32(s, 252) - W32(s, 248)) / 4 - 1 & 0xffff) | (*(u16 *)(s + 288) & 0x1ff) << 16 | (W32(s, 272) & 63) << 25 | (W32(r, 12) & 0x80000000); W32(r, 4) = node; W32(r, 0) = W32(s, 236);
    u32 e = W32(l, 4); *(u32 *)e = r; W32(l, 4) = e + 4;
}
u32 n_enqueue(u32 vis, u32 node) { u32 s = vis ? vis - 4 : 0; enqueue(s, B8(s, 308), node); return 0; }       /* 436f58: a shape that is always opaque and in view */
/* 1ebd30: the land. All its blocks have the same matrix, so that is fetched once (as the place and scale of a unit sphere and three axes) and the test
   of n_visible is done here without a call for each block. A block has its material at +64, bit 4 of +11 says that the near side of the view cuts it. */
extern u32 land_pick(u32 s, u32 list, const float *m, float k), land_fresh; u32 n_blocks, n_blocks_in;
u32 n_land(u32 vis, u32 node) {
    u32 s = vis - 4, list = W32(node, 44), *q = (u32 *)(list + 64), *e = q + W32(list, 24), old = W32(s, 44), mat = W32(s, 236), id = node_call(s, 0, VT(s, 104)); if (q == e) return 0;
    const float *m = *(float **)(s + 56), *p = (const float *)s; float o[4]; static const float unit[4] = {0, 0, 0, 1}; n_sphere(o, (float *)m, unit); const float k = o[3];
    const float m0 = m[0], m1 = m[1], m2 = m[2], m4 = m[4], m5 = m[5], m6 = m[6], m8 = m[8], m9 = m[9], m10 = m[10], m12 = m[12], m13 = m[13], m14 = m[14];
    int same = VT(s, 116) == 0x433530 + D && B8(s, 64); const float p18 = p[18], p20 = p[20], p27 = p[27], p28 = p[28], p37 = p[37], p41 = p[41];
    n_blocks += e - q; if (same) { u32 one = land_pick(s, list, m, k); if (one > 1) { W32(s, 236) = W32(one, 64); enqueue(s, id, one); W32(s, 236) = mat; } if (one) return 0; }
    for (; q != e; q++) {
        u32 b = *q, cut; if (q + 2 < e) __builtin_allegrex_cache(0x1e, q[2] & ~63); const float *c = (const float *)(b + 20);
        if (!same) { W32(s, 44) = old; if (!visible(s, b + 20)) continue; cut = B8(s, 66); }
        else if (c[3] < 0) cut = 0;
        else {
            float r = c[3] * k, z = c[0] * m2 + c[1] * m6 + c[2] * m10 + m14, d; cut = 0;
#define CUT(x, y) d = (x); if (fabsf(d) < r) { y; } else if (d < 0) continue;
            CUT(p37 - z, cut = 1) CUT(z + p41,) float x = (c[0] * m0 + c[1] * m4 + c[2] * m8 + m12) * p18, a = p20 * z; CUT(a - x,) CUT(a + x,)
            float y = (c[0] * m1 + c[1] * m5 + c[2] * m9 + m13) * p27; a = p28 * z; CUT(a - y,) CUT(a + y,)
        }
        u8 *f = &B8(b, 11), g = cut ? *f | 0x10 : *f & 0xef; if (*f != g) *f = g; W32(s, 44) = old; W32(s, 236) = W32(b, 64); enqueue(s, id, b); n_blocks_in++;
    }
    W32(s, 44) = old; W32(s, 236) = mat; return 0;
}
extern int particles_unseen(u32 set);
u32 n_collect(u32 vis, u32 node) {                                                                 /* 434750: a shape in view goes to the list of things to draw */
    u32 s = vis - 4, old = W32(s, 44), one = W32(node, 52); if (one && particles_unseen(one)) return 0; if (tiny(s, (float *)(node + 20))) return 0;
    if (old) { if (!visible(s, node + 20)) return 0; W32(s, 44) = old; if (one && visit(vis, one, *(u32 **)(vis + 24))) return 0; } else if (!one) return 0;
    u32 id = (W32(node, 60) & 6) == 2 ? B8(s, 309) : B8(s, 308), mat = W32(node, 56); if (mat) visit(vis, mat, *(u32 **)(vis + 24)); else *(u16 *)(s + 236) = *(u16 *)(s + 238) = 0;
    enqueue(s, id, node); return 0;
}

/* 436ba0 and 42e180(visitor, root): a visitor goes through one of the 61 parts of a picture (world, sky, displays, menus that are not shown): the first
   looks what is in view, the second computes the spheres before that. nohud.txt with the number of a picture: from there on only the first 16 parts, to measure what the displays cost. */
/* What a part has put into the lists of things to draw is noted after a visit (Item, its matrices), so that it can be put there again without a visit. */
typedef struct { u32 list, state, shape, depth, top, view, m, vt, geo, mat, gvt, mvt, proj; } Item;
typedef struct { u32 n, nm, ok, still, seen, visits, moved, other, us, why[8]; Item it[48]; u32 mask[48], np; float m[48][16], proj[3][16]; } Part;
#define NPART 48
extern u32 n_part_rests, n_part_lost, n_part_first; static u32 ground_pic;
#define FIRST_PART 16
static Part *parts; static u32 part_len[160], len_pic, len_n;      /* length of the 141 lists; right as long as no entry has been made since */
static u32 lists_of(u32 s) { u32 n = (W32(s, 296) - W32(s, 292)) / 16; return n <= 160 ? n : 0; }
static void part_note(u32 s, Part *p) {
    static Item it[48]; static float m[48][16]; static u32 mask[48]; const u32 *pj = (u32 *)W32(s, 260); u32 n = 0, nm = 0, np = 0, pi[3], seen[48], lists = lists_of(s), same; if (!lists) { p->ok = p->still = 0; return; }
    for (u32 id = 0; id < lists; id++) {
        u32 l = W32(s, 292) + id * 16, e = W32(l, 4); for (u32 q = W32(l, 0) + part_len[id]; q < e; q += 4) {
            u32 r = *(u32 *)q, x = W32(r, 12), k = 0; if (n == 48) { p->ok = p->still = 0; len_pic = 0; return; } while (k < nm && seen[k] != (x & 0xffff)) k++;
            if (k == nm) { if (nm == 48) { p->ok = p->still = 0; return; } seen[nm++] = x & 0xffff; u32 a = ((u32 *)W32(s, 248))[x & 0xffff]; memcpy(m[k], (void *)(a + 32), 64); mask[k] = *(u16 *)(a + 96); }
            u32 shape = W32(r, 4), g = W32(shape, 52), a = W32(shape, 56), i = x >> 25 & 63, j = 0; while (j < np && pi[j] != i) j++;
            if (j == np) { if (np == 3 || i >= (W32(s, 264) - W32(s, 260)) / 4) { p->ok = p->still = 0; return; } pi[np++] = i; memcpy(p->proj[j], (void *)(pj[i] + 32), 64); }
            it[n++] = (Item){id, W32(r, 0), shape, W32(l, 12) ? W32(r, 8) : 0 /* lists that are not sorted leave it as it was */, x & 0x80000000, ((u32 *)W32(s, 276))[x >> 16 & 0x1ff], k, W32(shape, 0), g, a, g ? W32(g, 0) : 0, a ? W32(a, 0) : 0, j};
        } part_len[id] = e - W32(l, 0); }
    same = p->ok && n == p->n && nm == p->nm && !memcmp(it, p->it, n * sizeof *it); p->visits++; p->still++;
    if (!same) { u32 w = 0; if (n != p->n) w = 0; else for (u32 i = 0; i < n && !w; i++) { const Item *a = it + i, *b = p->it + i; w = a->list != b->list ? 1 : a->shape != b->shape ? 2 : a->state != b->state ? 3 : a->depth != b->depth ? 4 : a->geo != b->geo ? 5 : a->mat != b->mat ? 6 : a->m != b->m || a->view != b->view || a->top != b->top ? 7 : 0; } p->why[w]++; }
    if (!same) { p->other++; p->still = 0; } else if (memcmp(m, p->m, nm * 64)) { p->moved++; p->still = 0; }
    memcpy(p->it, it, n * sizeof *it); memcpy(p->m, m, nm * 64); memcpy(p->mask, mask, nm * 4); p->n = n; p->nm = nm; p->np = np; p->ok = 1;
}
extern u32 n_cubes, n_cubes_empty;
void parts_report(void) { say("empty groups: %u left out; land: %u blocks, %u in view; explosions: %u cubes, %u of them without a cell near\n", (unsigned)n_empty, (unsigned)n_blocks, (unsigned)n_blocks_in, (unsigned)n_cubes, (unsigned)n_cubes_empty);
    extern void say(const char *, ...); if (!parts) return; say("parts: %u rested, %u visited for the projection, %u changed meanwhile (shapes, matrices, us; of 100 visits: moved, other shapes):", (unsigned)n_part_rests, (unsigned)n_part_first, (unsigned)n_part_lost); n_part_first = n_part_rests = n_part_lost = 0;
    for (int i = 0, k = 0; i < NPART; i++) { Part *p = parts + i; if (p->visits && (p->n || !p->ok || p->other)) { say("%s %d:%u visits,%u,%u,%u;%u,%u%s", k++ % 3 ? "" : "\n  PART", i + FIRST_PART, (unsigned)p->visits, (unsigned)p->n, (unsigned)p->nm, (unsigned)(p->us / p->visits), (unsigned)(p->moved * 100 / p->visits), (unsigned)(p->other * 100 / p->visits), p->ok ? "" : "!");
        if (p->other) { say(" ("); for (int j = 0; j < 8; j++) say("%s%u", j ? " " : "", (unsigned)p->why[j]); say(")"); } } p->visits = p->moved = p->other = p->us = 0; memset(p->why, 0, sizeof p->why); } say("\n");
}
/* A part whose last visits all gave the same is visited in every 4th picture only; in between its entries are made from the notes. The shapes are looked at first:
   the game may have freed them (then their table of functions is another one). slow.txt with 436ba0: no rests.
   Too much work (gx_over): those that change are visited in every 2nd picture. */
u32 n_part_rests, n_part_lost, n_part_first, part_now; static u32 ground_pic;          /* the last picture with a landscape (part 4): only a match has rests, not the menus */
/* After a cut of the camera the notes hold the matrices of the old view: arrows and labels stood in the wrong place for one to three pictures. So nobody rests in that picture. */
static u32 cut_pic; static float cut_z[3];
static void look_for_cut(const float *m) {                    /* m: the matrix of the view of part 4, the landscape */
    float x = m[2], y = m[6], z = m[10]; if (x * cut_z[0] + y * cut_z[1] + z * cut_z[2] < 0.97f) cut_pic = pic_no; cut_z[0] = x; cut_z[1] = y; cut_z[2] = z;
}
static inline int part_rests(u32 i) { return parts && i < NPART && pic_no - ground_pic <= 1 && cut_pic != pic_no && parts[i].ok && (parts[i].still >= 2 ? (pic_no + i) & 3 : gx_over && parts[i].seen == pic_no - 1); }
int part_waits(u32 i) { return part_rests(i); }
/* The number of an entry's projection is given anew in every picture, in the order of the visits: the notes hold the matrix, its number is looked for. -1: it is not known in this
   picture yet, a visit makes it known (before that was seen, resting displays were drawn with a wrong projection and flickered). */
static int part_again(u32 s, Part *p) {
    if (!p->n) return 1; u32 pn[3]; { const u32 *q = (u32 *)W32(s, 260); u32 c = (W32(s, 264) - W32(s, 260)) / 4; for (u32 i = 0; i < p->np; i++) { u32 j = 0; while (j < c && memcmp((void *)(q[j] + 32), p->proj[i], 64)) j++; if (j == c || j > 63) return -1; pn[i] = j; } }
    u32 lists = lists_of(s), nv = (W32(s, 280) - W32(s, 276)) / 4, view[4], idx[4], k = 0;
    if (W32(s, 208) + p->nm > 512 || (W32(s, 256) - W32(s, 252)) / 4 < p->nm || !W32(s, 204)) return 0;
    for (u32 i = 0, run = 0; i < p->n; i++) {
        const Item *t = p->it + i; if (t->list >= lists || W32(t->shape, 0) != t->vt || W32(t->shape, 52) != t->geo || W32(t->shape, 56) != t->mat || (t->geo && W32(t->geo, 0) != t->gvt) || (t->mat && W32(t->mat, 0) != t->mvt)) return 0;
        run = i && t->list == t[-1].list ? run + 1 : 1; u32 l = W32(s, 292) + t->list * 16; if ((W32(l, 8) - W32(l, 4)) / 4 < run) return 0;
        u32 v = 0; while (v < k && view[v] != t->view) v++; if (v < k) continue; if (k == 4) return 0; const u32 *q = (u32 *)W32(s, 276); u32 j = 0; while (j < nv && q[j] != t->view) j++; if (j == nv) return 0; view[k] = t->view; idx[k++] = j;
    }
    u32 base = (W32(s, 252) - W32(s, 248)) / 4; for (u32 i = 0; i < p->nm; i++) {
        u32 c = W32(s, 208), m = *(u32 *)W32(s, 204) + c * 112, e = W32(s, 252); W32(s, 208) = c + 1; memcpy((void *)(m + 32), p->m[i], 64); *(u16 *)(m + 96) = p->mask[i]; *(u32 *)e = m; W32(s, 252) = e + 4;
    }
    W32(s, 52) = ~0u;                                          /* whoever comes next has to bring a matrix along */
    for (u32 i = 0; i < p->n; i++) {
        const Item *t = p->it + i; u32 q = entry_new(s), v = 0; while (view[v] != t->view) v++;
        W32(q, 0) = t->state; W32(q, 4) = t->shape; W32(q, 8) = t->depth; W32(q, 12) = t->top | pn[t->proj] << 25 | idx[v] << 16 | (base + t->m); u32 l = W32(s, 292) + t->list * 16, e = W32(l, 4); *(u32 *)e = q; W32(l, 4) = e + 4;
    }
    return 1;
}
int hud_off, hud_only; static u32 part_of(u32 root) { static u32 known[128], last; if (known[(last + 1) & 127] == root) return last = (last + 1) & 127; u32 i = 0; while (i < 127 && known[i] && known[i] != root) i++; known[i] = root; return last = i; }
u32 n_scene(u32 s, u32 root) {
    u32 part = part_of(root); if (part >= 16 && hud_off && (!hud_only || part == (u32)hud_only) && pic_no >= (u32)hud_off) return 0;
    W32(s, 20) = node_call(s, 0, VT(s, 20)); u32 k = node_call(s, 0, VT(s, 44)); W32(s, 28) = node_call(k, 0, VT(k, 40));
    u32 r = node_call(s, root, VT(s, 28)); if ((s32)r < 0) return r;
    if (part == 4 && VT(s, 116) == 0x433530 + D && W32(s, 56)) look_for_cut(*(const float **)(s + 56));
    r = visit(s + 4, root, *(u32 **)(s + 28)); node_call(s, root, VT(s, 32)); return r;
}
u32 n_balls(u32 s, u32 root) { if (part_rests(part_of(root) - FIRST_PART)) return 0; return n_scene(s, root); }                /* 42e180 */
u32 n_view(u32 s, u32 root) {                                  /* 436ba0 */
    u32 part = part_of(root);
    if (part == 4) { u32 at = n_queued, r = n_scene(s, root); if (n_queued != at) { static int first; if (!first++ && parts) for (int i = 0; i < NPART; i++) { Part *p = parts + i; p->visits = p->moved = p->other = p->us = 0; memset(p->why, 0, sizeof p->why); } ground_pic = pic_no; } return r; }
    if (part < FIRST_PART || part >= FIRST_PART + NPART) return n_scene(s, root);
    if (!parts) { extern void *gx_memory(u32); parts = gx_memory(NPART * sizeof *parts); if (!parts) return n_scene(s, root); memset(parts, 0, NPART * sizeof *parts); } Part *p = parts + part - FIRST_PART;
    if (part_rests(part - FIRST_PART)) { int k = part_again(s, p); if (k > 0) { n_part_rests++; len_pic = 0; return 0; } if (k < 0) n_part_first++; else { n_part_lost++; p->still = 0; } }
    u32 lists = lists_of(s), t = sceKernelGetSystemTimeLow(); if (len_pic != pic_no || len_n != n_queued) for (u32 i = 0; i < lists; i++) { u32 l = W32(s, 292) + i * 16; part_len[i] = W32(l, 4) - W32(l, 0); }
    u32 at = n_queued; p->seen = pic_no;
    part_now = part - FIRST_PART + 1; u32 r = n_scene(s, root); part_now = 0; p->us += sceKernelGetSystemTimeLow() - t; if (n_queued != at) part_note(s, p); else { if (p->n || !p->ok) p->still = 0; else p->still++; p->n = p->nm = 0; p->ok = 1; p->visits++; } len_pic = p->ok ? pic_no : 0; len_n = n_queued; return r;
}

/* 473dd0(owner, index, &value, &key): entry number index of a map. The original walks there from the first one every time and is asked for all
   145 in turn; here the walk goes on where the last call ended, as long as it is the same map with the same number of entries. */
static u32 map_next(u32 n) {                                                                       /* 42b0f8: the next node of the red-black tree */
    u32 r = W32(n, 12), p; if (r) { while (W32(r, 8)) r = W32(r, 8); return r; }
    p = W32(n, 4); while (n == W32(p, 12)) { n = p; p = W32(p, 4); } return W32(n, 12) != p ? p : n;
}
u32 n_mapat(u32 o, u32 index, u32 *value, u32 *key) {
    static u32 last_o, last_head, last_count, last_i, last_n; u32 head = W32(o, 24), count = W32(o, 28), n, i;
    if (index && o == last_o && head == last_head && count == last_count && index == last_i + 1) { n = last_n; i = last_i; } else { n = W32(head, 8); i = 0; }
    for (; i < index; i++) n = map_next(n);
#ifdef WHY
    { static u32 bad, all; u32 m = W32(head, 8); for (u32 k = 0; k < index; k++) m = map_next(m); if (m != n && bad++ < 5) say("MAP differs at %u of %u\n", (unsigned)index, (unsigned)count); if (++all % 20000 == 0) say("MAP %u calls, %u differ, count %u\n", (unsigned)all, (unsigned)bad, (unsigned)count); }
#endif
    last_o = o; last_head = head; last_count = count; last_i = index; last_n = n; *value = W32(n, 20); *key = W32(n, 16); return 0;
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

/* ---------- the computer player's map of where a worm can stand ----------
   While a level loads, 117650 looks at every cell of the land with nine rays straight down (1186d0), 1.7 s on StormTheCastle. For the same land the answers are the same, so they are kept in
   walk/<sum over the land>.bin next to the program and read the next time. Every entry holds its question too (point and direction); from the first one that does not fit, everything
   is computed as in the original. During the match (after explosions) 1186d0 is asked as ever. EXTRA=-DWALKCHECK computes all of them and compares. */
typedef struct { float p[3], dy, a, b; u32 r, kind; } Cellnote;
#define WALKS 16000
static Cellnote *walk; static u32 walk_n, walk_have, walk_at, walk_sum, walk_bad, walk_t; static int walk_on;
extern u32 node_call6(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 fn); extern char home[]; extern void *gx_memory(u32 n); extern void gx_release(void *p);
static void walk_name(char *s, int n) { snprintf(s, n, "%s/walk/%08x.bin", home, (unsigned)walk_sum); }
static u32 sum(u32 h, const void *p, u32 words) { const u32 *w = p; while (words--) h = (h ^ *w++) * 16777619u; return h; }
u32 n_cell(u32 me, const float *p, const float *dir, float *b, float *a, u8 *kind) {
    Cellnote *c = walk_on && walk && walk_at < WALKS ? walk + walk_at : 0;
    int known = c && walk_at < walk_have && !memcmp(c->p, p, 12) && c->dy == dir[1];
    if (c && !known) walk_have = 0;
#ifndef WALKCHECK
    if (known) { walk_at++; *a = c->a; *b = c->b; if (c->kind < 256) *kind = c->kind; return c->r; }
#endif
    u8 was = *kind; *kind = 0xee; float q[3] = {p[0], p[1], p[2]}, dy = dir[1]; u32 r = node_call6(me, (u32)p, (u32)dir, (u32)b, (u32)a, (u32)kind, 0x1186d0 + D); u32 k = *kind == 0xee ? 256 : *kind; if (k == 256) *kind = was;
#ifdef WALKCHECK
    if (known) { walk_at++; if (c->r != r || c->kind != k || memcmp(&c->a, a, 4) || memcmp(&c->b, b, 4)) walk_bad++; return r; }
#endif
    if (c) { memcpy(c->p, q, 12); c->dy = dy; c->a = *a; c->b = *b; c->r = r; c->kind = k; walk_n = ++walk_at; } return r;
}
static void walk_open(void) {
    char s[160]; const u32 *list = (u32 *)LIST0; u32 n = (LIST1 - LIST0) / 4, h = 2166136261u; walk_t = sceKernelGetSystemTimeLow();
    for (u32 i = 0; i < n; i++) { u32 c = W32(W32(list[i], 0), 44), m = W32(c, 24); h = sum(h, &m, 1); for (u32 j = 0; j < m; j++) h = sum(h, (void *)(W32(c, 64 + 4 * j) + 20), 4); }
    u32 o = G32(0x5b7e38); if (o) { Land l; land_open(&l, o); h = sum(h, l.h, l.n); land_close(&l); }
    walk_sum = h; walk_n = walk_have = walk_at = walk_bad = 0; { extern void vol_give(void), vol_back(void); void *m = 0; int size = 0; vol_give(); walk = sceKernelVolatileMemTryLock(0, &m, &size) < 0 ? 0 : m; vol_back(); } if (!walk) return;      /* the 4 MB that are only used by the PSP's own dialogs */
    walk_name(s, sizeof s); SceUID f = sceIoOpen(s, PSP_O_RDONLY, 0); if (f >= 0) { int k = sceIoRead(f, walk, WALKS * sizeof *walk); sceIoClose(f); if (k > 0) walk_have = k / sizeof *walk; }
}
static u32 walk_first;
u32 n_fill(u32 me) { if (!walk_on) { walk_open(); walk_first = walk_have; } walk_on = 1; return node_call(me, 0, 0x118a40 + D); }
u32 n_jumps(u32 me) {
    if (walk_on) {
        extern void say(const char *, ...); say("walk map %08x: %u cells, %u read, %u of them different, %u ms\n", (unsigned)walk_sum, (unsigned)walk_at, (unsigned)walk_first, (unsigned)walk_bad, (unsigned)(sceKernelGetSystemTimeLow() - walk_t) / 1000);
        if (walk && walk_n) { char s[160]; snprintf(s, sizeof s, "%s/walk", home); sceIoMkdir(s, 0777); walk_name(s, sizeof s); SceUID f = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (f >= 0) { sceIoWrite(f, walk, walk_at * sizeof *walk); sceIoClose(f); } }
        if (walk) sceKernelVolatileMemUnlock(0); walk = 0; walk_on = 0;
    }
#ifdef JUMPCHECK
    extern void say(const char *, ...); u32 t = sceKernelGetSystemTimeLow(), r = node_call(me, 0, 0x119a70 + D); t = sceKernelGetSystemTimeLow() - t;
    for (int i = 0; i < 2; i++) { u32 n = W32(me, 56 + 4 * i), e = W32(me, 64 + 4 * i), h = 2166136261u, set = 0; for (u32 k = 0; k < n * n; k++, e += 12) { u32 v[3] = {B8(e, 0), W32(e, 4), W32(e, 8)}; set += v[0]; h = sum(h, v, 3); } say("JUMPCHECK jump %d: %u x %u cells, %u reached, sum %08x, %u us for both\n", i, (unsigned)n, (unsigned)n, (unsigned)set, (unsigned)h, (unsigned)t); }
    return r;
#endif
    return node_call(me, 0, 0x119a70 + D);
}
/* Inside 119a70: which cells a jump crosses between two steps of time (c0 to c1 away from its start) and how high. The original took a root and a division for every cell in every step;
   here the distances are kept and only cells in the ring between c0 and c1 are looked at. (a - c0) / (c1 - c0) <= 1 is the same as a - c0 <= c1 - c0, also when rounded. */
#define JUMPN 64
void n_jump_step(u32 dim, u32 sp, int n, u32 kind, u32 me, u32 from, float y1, float h0, float low, float h1) {
    static float away[JUMPN * JUMPN], size; static int have; float cell = *(float *)(me + 108), c0 = *(float *)(from + dim), den = *(float *)(sp + 96 + dim) - c0; u32 tab = W32(W32(sp, 212), kind);
    if (n <= JUMPN && (have != n || size != cell)) { have = n; size = cell; for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) away[y * n + x] = __builtin_sqrtf((float)(x * x + y * y)) * cell; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float d = n <= JUMPN ? away[y * n + x] : __builtin_sqrtf((float)(x * x + y * y)) * cell, a = d - c0;
        if (den > 0) { if (!(a > 0)) continue; if (a > den) break; } else if (!(a < 0 && a >= den)) continue;
        float t = a / den, h = h0 * (1.0f - t) + h1 * t, top = d + d; if (!(t > 0)) continue; u32 e = tab + 12 * (x * n + y);
        if (y1 <= 0) B8(e, 0) = 1; if (top < h) h = top; if (h < low) h = low; if (*(float *)(e + 4) < h) *(float *)(e + 4) = h; if (h < *(float *)(e + 8)) *(float *)(e + 8) = h;
    }
}
asm(".set push\n.set noreorder\n.globl jump_site\njump_site:\n move $5, $sp\n addiu $sp, $sp, -32\n swc1 $f5, 0($sp)\n swc1 $f6, 4($sp)\n swc1 $f7, 8($sp)\n swc1 $f8, 12($sp)\n swc1 $f9, 16($sp)\n"
    " move $6, $18\n move $7, $22\n move $8, $23\n move $9, $30\n mov.s $f12, $f7\n mov.s $f13, $f8\n mov.s $f14, $f22\n jal n_jump_step\n mov.s $f15, $f23\n"
    " lwc1 $f5, 0($sp)\n lwc1 $f6, 4($sp)\n lwc1 $f7, 8($sp)\n lwc1 $f8, 12($sp)\n lwc1 $f9, 16($sp)\n lui $2, 0x0891\n ori $2, $2, 0xa194\n jr $2\n addiu $sp, $sp, 32\n.set pop\n");      /* 11a194 + D */
/* the three calls inside 117650 and 1181d8 are led here; 0 if the code is another one than expected */
int walk_hook(void) {
    static const struct { u32 at, to; } c[3] = {{0x118490, 0x1186d0}, {0x11796c, 0x118a40}, {0x117984, 0x119a70}}; const u32 fn[3] = {(u32)n_cell, (u32)n_fill, (u32)n_jumps};
    for (int i = 0; i < 3; i++) if (G32(c[i].at) != (3u << 26 | ((c[i].to + D) >> 2 & 0x3ffffff))) return 0;
    for (int i = 0; i < 3; i++) G32(c[i].at) = 3u << 26 | (fn[i] >> 2 & 0x3ffffff);
#ifndef OLDJUMPS
    extern void jump_site(void); if (G32(0x11a048) != 0x8fb100e4) return 0; G32(0x11a048) = 3u << 26 | ((u32)jump_site >> 2 & 0x3ffffff);
#endif
    return 1;
}

/* ---------- the land as a grid of cells (marching cubes) ----------
   A grid is {columns, layers, ?, words}: one word for each (x, z), a bit for each y. */
static inline u32 column(u32 g, u32 x, u32 z) { u32 nx = W32(g, 0); return x < nx && z < W32(g, 4) ? W32(g, 12 + 4 * (z * nx + x)) : 0; }
/* Which of the 8 cells around a corner are solid. The original asked for each of them with a call of its own (136c10); here the four columns around the corner are fetched once. */
static inline void corner_column(u32 g, u8 *o, u32 x, u32 z, u32 y0, u32 y1) {
    u32 a = column(g, x, z), b = column(g, x - 1, z), c = column(g, x, z - 1), d = column(g, x - 1, z - 1), y = y0, last = 0;
#define FOUR(y) ((y) < 32 ? (a >> (y) & 1) | (b >> (y) & 1) << 1 | (c >> (y) & 1) << 2 | (d >> (y) & 1) << 3 : 0)
    if (y0) last = FOUR(y0 - 1); for (; y <= y1; y++) { u32 f = FOUR(y); *o++ = f | last << 4; last = f; }
#ifdef CARVECHECK
    extern void say(const char *, ...); static u32 bad; o -= y1 - y0 + 1;
    for (y = y0; y <= y1; y++) { u32 r = 0; for (int k = 0; k < 8; k++) { u32 Y = y - (k >> 2), w = column(g, x - (k & 1), z - (k >> 1 & 1)); if (Y < 32 && (w >> Y & 1)) r |= 1 << k; } if (r != *o++ && bad++ < 20) say("CARVECHECK corner %u %u %u: %x\n", (unsigned)x, (unsigned)y, (unsigned)z, (unsigned)r); }
#endif
}
u32 n_corners(u32 g, u8 *o, u32 xn, u32 yn, u32 zn) { xn &= 255; yn &= 255; zn &= 255; for (u32 z = 0; z <= zn; z++) for (u32 x = 0; x <= xn; x++, o += yn + 1) corner_column(g, o, x, z, 0, yn); return 0; }       /* 1e2cf0: the whole block */
u32 n_corners_box(u32 g, u8 *o, const u8 *b) { if (b[7] >= b[4]) for (u32 z = b[5]; z <= b[8]; z++) for (u32 x = b[3]; x <= b[6]; x++) corner_column(g, o + (z * b[0] + x) * b[1] + b[4], x, z, b[4], b[7]); return 0; }     /* 1e2ed8: a part, from b[3..5] to b[6..8] */
/* 1dfab8 cuts an explosion out of a block. It goes through cubes of 7 x 7 x 7 cells, asks for each cell whether it is solid (136c10) and works out the place of its
   middle (1e30e0). This stands in place of that one question: at the first cell of a cube it finds the solid cells near the explosion (a little more than its size, the
   original decides), then rows, layers and cubes without any are left by setting the counters the original keeps on its stack: +496 y, +452 next x, +456 next z.
   At the beginning of each row the original works out its place anew, so nothing depends on the cells left out. */
u32 n_cubes, n_cubes_empty; static u8 cells[7][7];
static u32 cube_near(u32 g, u32 x0, u32 y0, u32 z0, u32 sp) {
    u32 v = W32(W32(sp, 284), 0), any = 0, wide = B8(v, 453), nx = B8(v, 459), nz = B8(v, 457); int top = B8(v, 458) - 1; const float *h = (float *)(W32(v, 428) + 64), *A = (float *)(W32(v, 400) + 64), *B = (float *)(W32(v, 396) + 64), *c = (float *)(sp + 16), *q = (float *)(sp + 128), *t = (float *)(v + 288);
    float ix = 1.0f / nx, iz = 1.0f / nz; n_cubes++;
    for (u32 k = 0; k < 7; k++) for (u32 i = 0; i < 7; i++) {
        u32 x = x0 + i, z = z0 + k, w = y0 < 32 ? column(g, x, z) >> y0 & 127 : 0, m = 0; float X = x + 0.5f, Z = z + 0.5f, up = 0; if (!w) { cells[k][i] = 0; continue; }
        if (x < nx && z < nz) { const float *p = h + z * wide + x; up = (p[0] + p[1] + p[wide] + p[wide + 1]) * 0.25f; }
        for (u32 j = 0; j < 7; j++) if (w >> j & 1) {
            float Y = y0 + j + 0.5f + up; int n = (int)Y; if (n < 0) n = 0; if (n > top) n = top; float f = Y - n, e = 1 - f; const float *a = A + 2 * n, *b = B + 2 * n;
            float a0 = a[2] * f + a[0] * e, b0 = b[2] * f + b[0] * e, a1 = a[3] * f + a[1] * e, b1 = b[3] * f + b[1] * e;
            float dx = (X + a0 + X * (b0 - a0) * ix - t[0] - c[0]) * q[0], dy = (Y - t[1] - c[1]) * q[1], dz = (Z + a1 + Z * (b1 - a1) * iz - t[2] - c[2]) * q[2]; if (dx * dx + dy * dy + dz * dz < 1.02f) m |= 1 << j;
        }
        cells[k][i] = m; any |= m;
    }
    if (!any) n_cubes_empty++; return any;
}
u32 n_cell_near(u32 g, u32 x, u32 y, u32 z, u32 sp) {
    u32 j = W32(sp, 496) & 255, i = W32(sp, 528) & 255, k = W32(sp, 544) & 255; if (j > 6 || i > 6 || k > 6) return y < 32 && (column(g, x, z) >> y & 1);
    if (!(j | i | k)) cube_near(g, x, y, z, sp);
#ifdef CARVECHECK
    return y < 32 && (column(g, x, z) >> y & 1);
#endif
    u32 m = cells[k][i]; if (m >> j) return m >> j & 1;
    W32(sp, 496) = 6; while (++i < 7 && !cells[k][i]); if (i < 7) return 0; W32(sp, 452) = 7;
    while (++k < 7) for (i = 0; i < 7; i++) if (cells[k][i]) return 0; W32(sp, 456) = 7; return 0;
}
#ifdef CARVECHECK
u32 n_cell_gone(u32 g, u32 x, u32 y, u32 z, u32 sp) {
    extern void say(const char *, ...); u32 j = W32(sp, 496) & 255, i = W32(sp, 528) & 255, k = W32(sp, 544) & 255; static u32 n, bad; n++; if (!(cells[k][i] >> j & 1)) bad++; if (n % 20 == 1 || bad) say("CARVECHECK %u cells cut out, %u of them not foreseen\n", (unsigned)n, (unsigned)bad);
    return node_call(g, x, 0x01f43c0 + D);
}
#endif
asm(".set push\n.set noreorder\n.globl cell_site\ncell_site:\n j n_cell_near\n move $8, $sp\n.globl gone_site\ngone_site:\n"
#ifdef CARVECHECK
    " j n_cell_gone\n move $8, $sp\n"
#endif
    ".set pop\n");
int carve_hook(void) {
    extern void cell_site(void), gone_site(void); u32 *a = (u32 *)(0x01e023c + D), *b = (u32 *)(0x01e0370 + D); if (*a != (3u << 26 | ((0x0136c10 + D) >> 2 & 0x3ffffff)) || a[1] != 0xafa30194) return 0; *a = 3u << 26 | ((u32)cell_site >> 2 & 0x3ffffff);
#ifdef CARVECHECK
    if (*b == (3u << 26 | ((0x01f43c0 + D) >> 2 & 0x3ffffff))) *b = 3u << 26 | ((u32)gone_site >> 2 & 0x3ffffff);
#endif
    (void)b; return 1;
}

/* The triangles of a piece are put into strips, one for each material, in two passes: the first (2649e8) only counts and keeps the last four points, the second (264520) writes.
   A triangle that shares the last two points adds one point, any other a few doubled ones. set: numbers of two materials, the lower byte the ground, the upper one what grows on it;
   the second byte of a point's colour word says how much of the upper one there is. The original needed four calls and a dozen checks of the bounds for each triangle. */
static inline void strip_add(u32 a, u32 b, u32 c, u16 *q, u16 *count, u32 keep_order, u32 mask) {
    u32 n = *count;
    if (n && q[(n - 2) & mask] == a && q[(n - 1) & mask] == b) { q[n & mask] = c; *count = n + 1; return; }
    if (n && q[(n - 1) & mask] != a) { u32 last = q[(n - 1) & mask]; q[n & mask] = last; q[(n + 1) & mask] = a; q[(n + 2) & mask] = a; n += 3; if (!keep_order) q[n++ & mask] = a; }
    else { q[n++ & mask] = a; if (!keep_order) q[n++ & mask] = a; }
    q[n++ & mask] = b; q[n++ & mask] = c; *count = n;
}
u32 n_strip_count(u32 a, u32 b, u32 c, u32 list, u32 count, u32 keep) { strip_add(a & 0xffff, b & 0xffff, c & 0xffff, (u16 *)W32(list, 0), (u16 *)count, keep, 3); return 0; }              /* 2649e8 */
u32 n_strip_write(u32 a, u32 b, u32 c, u32 list, u32 count, u32 keep) { strip_add(a & 0xffff, b & 0xffff, c & 0xffff, (u16 *)W32(list, 0), (u16 *)count, keep, ~0u); return 0; }          /* 264520 */
static inline void strip_tri(u32 s, u32 ground, u32 above, int a, int b, int c) {
    const u32 *col = (u32 *)W32(s, 820); u32 x = col[a] & 0xff00, y = col[b] & 0xff00, z = col[c] & 0xff00, mask = W32(s, 40) == 0x02649e8 + D ? 3 : ~0u;
    if (!(x > 0xfd00 && y > 0xfd00 && z > 0xfd00)) { u32 i = B8(s, ground); strip_add(a & 0xffff, b & 0xffff, c & 0xffff, (u16 *)W32(W32(s, 2452) + 12 * i, 0), (u16 *)(W32(s, 2512) + 2 * i), 1, mask); }
    if (x | y | z) { u32 i = B8(s, above); strip_add(a & 0xffff, b & 0xffff, c & 0xffff, (u16 *)W32(W32(s, 2524) + 12 * i, 0), (u16 *)(W32(s, 2584) + 2 * i), 1, mask); }
}
u32 n_tri(u32 s, u32 set, u32 a, u32 b, u32 c) { strip_tri(s, 916 + (set & 255), 1684 + (set >> 8 & 255), (s16)a, (s16)b, (s16)c); return 0; }          /* 265238 */
u32 n_tri2(u32 s, u32 set, u32 a, u32 b, u32 c) { strip_tri(s, 1428 + (set & 255), 2196 + (set >> 8 & 255), (s16)a, (s16)b, (s16)c); return 0; }        /* 265408 */
/* 264ee0: the triangles of one side of a cell from a table: {how many, ?}, then for each three points and a cell. The materials of the cells are kept as runs {length, set}; s + 24 is a place in them. */
u32 n_tris(u32 s, u32 points, u32 z, const s32 *t, u32 x, u32 y) {
    u32 base = points + 72 * x + 1296 * y; s32 at = x + 32 * y + (z << 10), n = *t; t += 2;
    for (; n > 0; n--, t += 4) {
        u32 a = H16(base + 4 * t[0], 2), b = H16(base + 4 * t[1], 2), c = H16(base + 4 * t[2], 2); s32 d = at + t[3] - (s32)W32(s, 36), rest = (s32)W32(s, 32) + d, i = W32(s, 28); const u16 *run = (u16 *)W32(s, 24);
        W32(s, 36) += d; if (rest < 0) do rest += run[2 * --i]; while (rest < 0); else while (rest >= run[2 * i]) rest -= run[2 * i++];
        W32(s, 28) = i; W32(s, 32) = rest; u32 set = run[2 * i + 1]; strip_tri(s, 1172 + (set & 255), 1940 + (set >> 8), a, b, c);
    }
    return 0;
}

/* 1a18e8: the points of one piece of the land's surface. The cells are the original's (1a12a8, one call for each slice), as are the triangles (267ff8); here is what lies between:
   every point is moved by the land's shape and turned into the piece's own space, the height rounded to eighths. Then the row of the strips' places. */
extern u32 node_call8(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h, u32 fn);
/* Points of one cell of the land (19a738, 1a0550) and a column of cells (1a0d08). The original is 24 KB of code, the same block 36 times: for each of two materials
   up to 18 points, a grid of 3 x 3 at the bottom of the cell and one at its top. Corner k: bit 0 = x, bit 1 = z. `codes`: eight cells around each corner, one bit each,
   0-3 for the bottom, 4-7 for the top. */
#define CODES ((u32 *)(0x806060 + D))                          /* corners in the order 0 2 1 3, from +16 the ones of the cell below */
#define MASK_A 0x80a0b8
#define MASK_B 0x80a0bc
static const struct { u8 i, j, kind, jit; u16 y, side; } grid[9] = {   /* kind 0 corner, 1 along x, 2 along z, 3 middle; side: how far along z or x a middle lies */
    {0, 0, 0, 0, 2688, 0}, {0, 1, 1, 8, 2704, 0xa094}, {1, 1, 0, 1, 2692, 0}, {0, 2, 2, 11, 2708, 0xa08c}, {0, 0, 3, 0, 2720, 0}, {1, 3, 2, 12, 2712, 0xa090}, {2, 2, 0, 2, 2696, 0}, {2, 3, 1, 10, 2716, 0xa098}, {3, 3, 0, 3, 2700, 0} };
static inline void cell_point(u32 s, u32 mat, u32 low, u32 g, float x, float y, float z, const float *n, u32 weight) {
    u32 k = H16(s, 2634), cell = W32(s, 700); float *o = (float *)W32(s, 808) + 3 * k, *uv = (float *)W32(s, 816) + 2 * k, *nn = (float *)W32(s, 812) + 3 * k; const float *M = (const float *)(s + 536 + 24 * mat), *T = (const float *)(s + 600 + 8 * mat);
    u32 at = (low ? 0 : 1) + 9 * (g % 3) + 162 * (g / 3), *no = (u32 *)W32(s, 832) + k; *no = (*no & ~0xfffu) | ((cell + at) & 0xfff);
    o[0] = x; o[1] = y; o[2] = z; uv[0] = x * M[0] + y * M[1] + z * M[2] + T[0]; uv[1] = x * M[3] + y * M[4] + z * M[5] + T[1];
    ((u32 *)W32(s, 820))[k] = weight; nn[0] = n[0]; nn[1] = n[1]; nn[2] = n[2]; H16(s, 2634) = k + 1; ((u16 *)(W32(s, 2644) + 4 * (cell + at)))[mat] = k;
}
u32 n_cell_points(u32 s, const float *p, u32 odd) {
    const u8 *full = (const u8 *)(0x80a004 + D); const float *hc = &GF(0x730c88), *he = &GF(0x730ce8), *hm = &GF(0x730da8); u32 mask[2] = { G32(MASK_A), G32(MASK_B) }, m = mask[0] | mask[1];
    for (u32 b = 0; m >> b; b++) {
        if (!(m >> b & 1)) continue; u32 low = b >= 9, g = low ? b - 9 : b, i = grid[g].i, j = grid[g].j, kind = grid[g].kind; const u8 *f = full + (low ? 4 : 0); u16 *seen = (u16 *)(W32(s, 2644) + 4 * (W32(s, 700) + (low ? 0 : 1) + 9 * (g % 3) + 162 * (g / 3)));
        u32 want = (mask[0] >> b & 1 && seen[0] == 0xffff) | (mask[1] >> b & 1 && seen[1] == 0xffff) << 1; if (!want) continue;
        float t = kind == 0 ? hc[f[i]] : kind == 3 ? hm[(f[0] + f[1] + f[2] + f[3]) >> 1] : he[f[i] + f[j]], y = *(const float *)(s + grid[g].y), side = kind == 1 || kind == 2 ? GF(0x800000 + grid[g].side + (low ? 16 : 0)) : 0; y = low ? (y + 1.0f) - t : t + y;
        float x = p[0] + (kind == 0 ? (float)(i & 1) : kind == 2 ? side : 0.5f), z = p[2] + (kind == 0 ? (float)(i >> 1) : kind == 1 ? side : 0.5f); y = p[1] + y;
        if (kind != 3) { const float *a = (const float *)(s + 2736 + 12 * ((odd + grid[g].jit + (low ? 4 : 0)) & 15)); x += a[0]; y += a[1]; z += a[2]; }
        for (u32 mat = 0; mat < 2; mat++) {
            if (!(want >> mat & 1)) continue; const u32 *w = &G32(0x80a00c) + 8 * mat + (low ? 4 : 0); const float *n = &GF(0x809f08) + 16 * mat + (low ? 32 : 0); float q[3]; u32 weight;
            if (kind == 0) { n += 4 * i; weight = w[i] * 2; } else if (kind == 3) { n = &GF(0x809ee8) + (low ? 4 : 0); weight = mat ? 0 : G32(low ? 0x80a0c8 : 0x80a0c0); } else { const float *a = n + 4 * i, *c = n + 4 * j; q[0] = a[0] + c[0]; q[1] = a[1] + c[1]; q[2] = a[2] + c[2]; n = q; weight = w[i] + w[j]; }
            cell_point(s, mat, low, g, x, y, z, n, weight);
        }
    }
    return 0;
}
u32 n_cell_normals(u32 s) {                                    /* 1a0550: normals and weights of the eight corners, sums in the middle */
    static const u8 of[4] = {0, 2, 1, 3}, bits[4] = {0, 8, 4, 12}; u32 *w = &G32(0x80a00c); float *n = &GF(0x809f08);
    for (int l = 0; l < 2; l++) {
        float *a = n + 32 * l, *mid = &GF(0x809ee8) + 4 * l; u32 *v = w + 4 * l;
        for (int k = 0; k < 4; k++) { u32 c = CODES[of[k] + 4 * l] * 3, on = W32(s, 792 + bits[k]) >> (1 - l) & 1 ? 32512 : 0; memcpy(a + 4 * k, &G32(0x988478) + c, 12); memcpy(a + 16 + 4 * k, &G32(0x987878) + c, 12); v[k] = v[k + 8] = on; }
        for (int k = 0; k < 3; k++) mid[k] = a[k] + a[4 + k] + a[8 + k] + a[12 + k];
        G32(l ? 0x80a0c8 : 0x80a0c0) = (((v[0] + v[1]) & 0xfefe) >> 1) + (((v[2] + v[3]) & 0xfefe) >> 1);
    }
    return 0;
}
#define CODE4(a, b, c, d) (((a) & 2) << 2 | ((b) & 2) << 1 | ((c) & 2) | ((d) & 2) >> 1)
#define CODE8(a, b, c, d) (((a) & 1) << 7 | ((b) & 1) << 6 | ((c) & 1) << 5 | ((d) & 1) << 4 | CODE4(a, b, c, d))
u32 n_cells(u32 s, u32 cell, float *p, u32 way, u8 *mark, u32 odd) {      /* 1a0d08: nine columns of 32 cells as bits (704), one cell after the other upwards */
    u32 *w = (u32 *)(s + 740), *v = (u32 *)(s + 792), *c = CODES; W32(s, 700) = cell; memcpy(w, (u32 *)(s + 704), 36); memcpy(v, (u32 *)(s + 776), 16); odd &= 255;
    c[0] = CODE8(w[0], w[3], w[1], w[4]); c[2] = CODE8(w[3], w[6], w[4], w[7]); c[1] = CODE8(w[1], w[4], w[2], w[5]); c[3] = CODE8(w[4], w[7], w[5], w[8]);
    for (s32 i = (s32)G32(0x806034); i > 0; i--, mark++) {
        memcpy(c + 4, c, 16); mark[9] = c[2]; mark[81] = c[1]; mark[90] = c[3]; mark[0] = c[0]; for (int k = 0; k < 9; k++) w[k] >>= 1;
        c[0] = (c[0] << 4 & 0xf0) | CODE4(w[0], w[3], w[1], w[4]); c[2] = (c[2] << 4 & 0xf0) | CODE4(w[3], w[6], w[4], w[7]); c[1] = (c[1] << 4 & 0xf0) | CODE4(w[1], w[4], w[2], w[5]); c[3] = (c[3] << 4 & 0xf0) | CODE4(w[4], w[7], w[5], w[8]);
        if (w[4] & 1) { float q[4] = {p[0], p[1], p[2]}; node_call3(s, (u32)q, odd, way ? 0x01a0c58 + D : 0x01a0bc0 + D); }
        odd = (odd - 4) & 255; for (int k = 0; k < 4; k++) v[k] >>= 1; p[1] += 1.0f; W32(s, 700)++;
    }
    mark[9] = c[2]; mark[81] = c[1]; mark[90] = c[3]; mark[0] = c[0]; return 0;
}
#ifdef MESHCHECK
static u32 n_by_c; static void mesh_sum(u32 s) {
    extern void say(const char *, ...); static u32 h = 2166136261u, n, points; u32 k = H16(s, 2634); h = sum(h, (void *)W32(s, 808), 3 * k); h = sum(h, (void *)W32(s, 816), 2 * k); h = sum(h, (void *)W32(s, 812), 3 * k); h = sum(h, (void *)W32(s, 820), k); h = sum(h, (void *)W32(s, 832), k); points += k; u32 m = (W32(s, 2516) - W32(s, 2512)) >> 1; for (u32 i = 0; i < m; i++) { u32 *a = (u32 *)(W32(s, 2452) + 12 * i), *b = (u32 *)(W32(s, 2524) + 12 * i), v[4] = {a[0] - W32(s, 48), a[1] - W32(s, 48), b[0] - W32(s, 48), a[2] + b[2]}; h = sum(h, v, 4); }
    if (++n % 50 == 0 || n < 5) say("MESHCHECK (%u by C) %u: %u points, %u strips, sum %08x\n", (unsigned)n_by_c, (unsigned)n, (unsigned)points, (unsigned)m, (unsigned)h);
}
u32 mesh_seen(u32 s, u32 a, u32 b) { mesh_sum(s); return node_call3(s, a, b, 0x0267ff8 + D); }
#endif
#ifdef STRIPCHECK
static void strip_sum(u32 s, int pass) {          /* the strips' lengths, after the second pass also what is in them */
    extern void say(const char *, ...); static u32 h = 2166136261u, k, points; u32 m = (s32)(W32(s, 2516) - W32(s, 2512)) >> 1; for (u32 i = 0; i < m; i++) for (int j = 0; j < 2; j++) {
        u32 n = H16(W32(s, j ? 2584 : 2512) + 2 * i, 0); h = (h ^ n) * 16777619u; if (pass == 2) { const u16 *q = (u16 *)W32(W32(s, j ? 2524 : 2452) + 12 * i, 0); points += n; while (n--) h = (h ^ *q++) * 16777619u; } }
    if (++k % 50 == 0 || k < 5 || k > 1440) { u32 g = sum(2166136261u, (void *)W32(s, 808), 3 * H16(s, 2634)); say("STRIPCHECK %u, pass %d: %u places, sum %08x; %u points, sum %08x\n", (unsigned)k, pass, (unsigned)points, (unsigned)h, (unsigned)H16(s, 2634), (unsigned)g); }
}
#endif
u32 n_surface(u32 s, u32 to, u32 way) { land_fresh = 3;
#ifdef STRIPCHECK
    { static int once; if (once++) strip_sum(s, 2); }
#endif
    if (B8(s, 672)) node_call(s, to, 0x01b11b8 + D);
    u32 m = (s32)(W32(s, 2516) - W32(s, 2512)) >> 1; memset((void *)W32(s, 2512), 0, 2 * m); memset((void *)W32(s, 2584), 0, 2 * m);
    u32 mark = W32(s, 868) + 91, cell = 343, row = W32(s, 632), odd = B8(s, 2928); H16(s, 2632) = 0; H16(s, 2634) = 0; memset((void *)W32(s, 2644), 255, 11664);
    float at[3] = {0, 0, 0}; for (s32 i = 1; i <= (s32)G32(0x80602c); i++) { float p[4] = {at[0], at[1], at[2]}; node_call8(s, W32(s, 644) + i - 1, cell, row, (u32)p, way, mark, odd, 0x01a12a8 + D); odd = (odd + 2) & 255; at[2] += 1; cell += 324; row += 4 * B8(s, 628); mark += 81; }
    u32 w = W32(s, 668); const float *M = (float *)(s + 324), *c = (float *)(w + 288), *A = (float *)W32(s, 648), *B = (float *)W32(s, 652), *o = (float *)(s + 656); float *v = (float *)W32(s, 808);
    float cx = c[0], cy = c[1], cz = c[2], ox = o[0], oy = o[1], oz = o[2], nx = B8(w, 459), nz = B8(w, 457); int top = B8(w, 458) - 1;
    for (u32 n = H16(s, 2634); n; n--, v += 3) {
        float x = v[0] + ox, y = v[1] + oy, z = v[2] + oz; int k = (int)y; if (k < 0) k = 0; if (k > top) k = top; float f = y - k, g = 1.0f - f; const float *a = A + 2 * k, *b = B + 2 * k;
        float a0 = a[2] * f + a[0] * g, a1 = a[3] * f + a[1] * g, b0 = b[2] * f + b[0] * g, b1 = b[3] * f + b[1] * g;
        x = x + (a0 + x * (b0 - a0) / nx) - cx; z = z + (a1 + z * (b1 - a1) / nz) - cz; y -= cy;
        v[0] = x * M[0] + y * M[3] + z * M[6] + M[9]; v[1] = (float)((int)((x * M[1] + y * M[4] + z * M[7] + M[10]) * 16.0f) & ~1) * 0.0625f; v[2] = x * M[2] + y * M[5] + z * M[8] + M[11];
    }
    u32 p = W32(s, 48), e = W32(s, 52), *a = (u32 *)W32(s, 2452), *b = (u32 *)W32(s, 2524); for (u32 i = 0; i < m; i++, a += 3, b += 3) { a[0] = p + 16 * i; b[0] = a[0] + 8; a[1] = b[1] = p; a[2] = b[2] = e; }
    W32(s, 40) = 0x02649e8 + D; W32(s, 44) = 0x0268210 + D;
#ifdef MESHCHECK
    n_by_c++; mesh_sum(s);
#endif
    node_call3(s, to, way, 0x0267ff8 + D);
#ifdef STRIPCHECK
    strip_sum(s, 1);
#endif
    return 0;
}

/* ---------- work an explosion leaves behind ----------
   Three jobs work off what it has changed, a little in each step. None of it has to be done at once, so with too much work (gx_over) they get less often a turn.
   1c8c60: the light on the ground (rays to the sun, ten a turn): every 40 ms instead of 20, under load every 200. 11aee8: the computer player's map of the places
   where a worm can stand: 40 instead of 10 ms under load. 1eb9a0: the shapes of the land around a crater, one piece at a time: every 2nd picture instead of each, under load every 4th. */
u32 n_shade_land(u32 me) { static u32 h; if (!h) h = hot_addr(0x1c3ba8); node_call(me, 0, h); return gx_over ? 200 : 40; }
u32 n_places(u32 me) {
    static u32 busy, h; if (!busy) { busy = hot_addr(0x18a300); h = hot_addr(0x118a40); }
    if (node_call(me, 0, busy) || W32(me, 76) == W32(me, 80)) return 10; node_call(me, 0, h); return gx_over ? 40 : 10;
}
u32 n_craters(void) { static u32 h; if (!h) h = hot_addr(0x1b21f8); if (pic_no % (gx_over == 2 ? 6 : gx_over ? 4 : 2)) return 0; node_call(1, 10, h); return 0; }

/* 1df4f0: a ray (start, step) through objects and landscape; result: how far (805a34, 1001: nothing hit) and where (9874b8).
   The camera (217478, 2188b8) sends 8 rays, 4 times a picture, all but the same ones: one that was free in this picture and has moved less than
   4 units still is, and one shorter than 0.01 hits nothing. Hits are always computed. rays.txt next to the program: all rays. */
extern u32 orig_addr(u32); int rays_all; u32 n_rays, n_rays_saved;
u32 n_ray(const u32 *from, const u32 *step, u32 a2, u32 a3) {
    static struct { u32 ra, cam, pic; float in[6]; } seen[64]; u32 ra = (u32)__builtin_return_address(0), i = ra >> 3 & 63; const float *f = (const float *)from, *d = (const float *)step; float in[6] = { f[0], f[1], f[2], d[0], d[1], d[2] };
    static u32 h_set, h_obj, h_land, h_more; if (!h_set) { h_set = hot_addr(0x1de418); h_obj = hot_addr(0x1f0478); h_land = hot_addr(0x1c8de8); h_more = hot_addr(0x1df0d8); }
    for (int k = 0; k < 8 && seen[i].ra != ra && seen[i].ra; k++) i = (i + 1) & 63;
    if (seen[i].ra != ra) { u32 o = orig_addr(ra - D); seen[i].ra = ra; seen[i].pic = 0; seen[i].cam = !rays_all && ((o >= 0x217478 && o < 0x218038) || (o >= 0x2188b8 && o < 0x218b18)); }
    int cam = seen[i].cam && !a2 && !a3; n_rays++;
    if (cam) {
        int freed = in[3] * in[3] + in[4] * in[4] + in[5] * in[5] < 1e-4f;
        if (!freed && seen[i].pic == pic_no) { freed = 1; for (int k = 0; k < 6; k++) if (!(fabsf(in[k] - seen[i].in[k]) < 4.0f)) freed = 0; }
        if (freed) { G32(0x805a34) = 1001; G32(0x80605c) = 0x447a4000; n_rays_saved++; return 0; }
    }
    node_call((u32)from, (u32)step, h_set); G32(0x806284) = a3; G32(0x806280) = a2;
    u32 o = G32(0x805e1c); if (o) node_call(o, 0, h_obj);
    o = G32(0x5b7e38); if (o) node_call(o, 0, h_land);
    if (G32(0x806280)) node_call(0, 0, h_more);
    u32 r = G32(0x805a34); if (cam) { seen[i].pic = r < 1001 ? 0 : pic_no; if (r >= 1001) memcpy(seen[i].in, in, sizeof in); }
    return r < 1001;
}

/* ---------- reading objects from files (the start, a map, back to the menu) ---------- */
/* 4c59a8: the class in the chain above (and with) cls that owns the attribute with this number. Asked once for every attribute of every object, always with the same answers: kept. */
u32 n_attr_class(u32 cls, u32 id) {
    static struct { u32 cls, id, res; } known[256]; const u32 end = 0x5b4a90 + D; u32 h = (cls >> 4 ^ cls >> 11 ^ id * 37) & 255; if (known[h].cls == cls && known[h].id == id) return known[h].res;
    for (u32 k = cls; k != end; k = W32(k, 20)) { s32 n = node_call(k, 0, VT(k, 32)); const u32 *a = (const u32 *)W32(k, 48); for (s32 i = 0; i < n; i++) if (B8(W32(a[i], 0), 6) == id) { known[h].cls = cls; known[h].id = id; return known[h].res = k; } }
    return 0;
}
/* 5a03b0: first entry (64 bytes, 16 bytes of name at +16) with the name of the class of key; the original asks for the name again at every entry */
u32 n_find_class(u32 at, u32 end, u32 key) {
    if ((s32)(end - at) < 64) return end; const u32 *g = (const u32 *)W32(node_call(key, 0, VT(key, 24)), 8);
    if (((u32)g | at) & 3) { for (; at != end; at += 64) if (!memcmp((void *)(at + 16), g, 16)) break; return at; }
    static u32 seen[256]; u32 *k = seen + ((g[0] ^ g[0] >> 9 ^ g[1] ^ g[3]) & 255);      /* where it was the last time; looked at again, the list may have moved */
#define SAME(a) (W32(a, 16) == g[0] && W32(a, 20) == g[1] && W32(a, 24) == g[2] && W32(a, 28) == g[3])
    if (*k >= at && *k < end && !((*k - at) & 63) && SAME(*k)) return *k; for (; at != end; at += 64) if (SAME(at)) { *k = at; break; } return at;
}

/* 4d65e8: read n bytes of a packed file. Fields of the stream: 24 the archive, 28 where the data begins in it, 32 packed and 36 real size, 40 place, 44 zlib's z_stream, 100 its 32 KB of input.
   The converter stores the files unpacked, as 5 bytes and then the data in one piece (inflate_all in convert.py): that is read straight to where it belongs. Packed ones go the old way. */
u32 n_zread(u32 o, u32 to, u32 n, u32 got) {
    u32 gp; asm volatile("move %0, $gp" : "=r"(gp)); extern u32 hot_addr(u32); const u32 src = W32(o, 24), size = W32(o, 36), packed = W32(o, 32); u32 done = 0;
    if (W32(o, 64) == size) { if (got) W32(got, 0) = 0; return 0x90000001; }
#define CALL(off, b, c, d) ({ u32 io[13] = {src, b, c, d}; io[12] = gp; game_call(VT(src, off), io); io[0]; })
    if (packed == size + 5) {
        u32 left = size - W32(o, 64); if (n > left) n = left;
        while (done < n) { u32 at = 0, want = W32(o, 28) + 5 + W32(o, 64), k = 0; CALL(28, 0, 1, (u32)&at); if (at != want && (s32)CALL(28, want, 0, 0) < 0) return 0x80004005; if (CALL(20, to + done, n - done, (u32)&k) || !k) return 0x80004005; done += k; W32(o, 64) += k; }
    } else {
        W32(o, 56) = to; W32(o, 60) = n; const u32 inflate = hot_addr(0x51c908);
        while (W32(o, 64) != size && node_call(o + 44, 1, inflate) != 1 && W32(o, 60)) {
            u32 used = W32(o, 52), at = 0, k = packed - used; if (used + 0x8000 < packed) k = 0x8000; CALL(28, 0, 1, (u32)&at);
            if ((at != W32(o, 28) + used && (s32)CALL(28, W32(o, 28) + used, 0, 0) < 0) || CALL(20, o + 100, k, (u32)&k)) { node_call(o + 44, 0, hot_addr(0x51cf78)); return 0x80004005; } W32(o, 44) = o + 100; W32(o, 48) = k; }
        done = n - W32(o, 60);
    }
    if (got) W32(got, 0) = done; W32(o, 40) += done; return 0;
}

/* 3e8d60: number of the resource with this name; 0 or "failed". The table (1920 places at +24, the next free one if a place is taken) is so full that a name took 25 steps on average and up to 1047,
   each with a division and two calls. Places found before are remembered by the hash of the name and looked at first; the name itself is compared every time. */
static inline const char *res_name(u32 e) { u32 fn = VT(e, 68); const u32 *p = (const u32 *)fn; return (const char *)(p[0] == 0x03e00008 && p[1] >> 16 == 0x8c82 ? W32(e, (s16)p[1]) : node_call(e, 0, fn)); }
static inline int is_named(u32 e, const char *name) { const char *n = res_name(e); return n == name || (*n == *name && !strcmp(n, name)); }
u32 n_resource(u32 t, const char *name, u16 *out) {
    enum { PLACES = 1920 }; static u16 front[1024]; u32 a = (u32)name, k = t + 7704 + 8 * ((a + (a >> 8) + (a >> 16) + (a >> 24)) & 255), at; const u32 *e = (const u32 *)(t + 24);
    if (W32(k, 0) == a && (at = H16(k, 4)) != 0xffff && is_named(e[at], name)) { *out = at; return 0; }
    u32 h = 0; for (const signed char *c = (const signed char *)name; *c; c++) { h = (h << 4) + *c; u32 g = h & 0xf0000000; if (g) h ^= g >> 24 ^ g; }
    u16 *f = front + ((h ^ h >> 10 ^ h >> 20) & 1023); at = h % PLACES;
    if (*f && e[*f - 1] && is_named(e[*f - 1], name)) at = *f - 1;
    else { u32 i = 0; for (;; i++) { if (i == PLACES || !e[at]) return 0x80004005; if (is_named(e[at], name)) break; if (++at == PLACES) at = 0; } *f = at + 1; }
    *out = at; W32(k, 0) = a; H16(k, 4) = at; return 0;
}

/* 4c1990, 4c2238: give a class and all below it a value (by class number: obj+20 and obj+52, how it was set: obj+52 and obj+64). For every class the original walks through the list of all classes
   (from 0x807938, next +4, parent +20, number +32) to find those right below it. Here once for each call from outside. */
static struct { u16 first[1024], next[1024], id[1024]; } below; u32 n_class_walks;
static void find_below(void) {
    memset(below.first, 0, sizeof below.first); const u32 *table = (const u32 *)G32(0x987708); u32 n = 0; static u16 last[1024]; n_class_walks++;
    for (u32 k = G32(0x807938); k && n < 1023; k = W32(k, 4)) { u32 up = W32(k, 20), i; if (!up || up == k || table[i = W32(up, 32) & 1023] != up) continue; n++; below.id[n] = W32(k, 32) & 1023; below.next[n] = 0; if (below.first[i]) below.next[last[i]] = n; else below.first[i] = n; last[i] = n; }
}
static void class_set(u32 ob, u32 id, u32 val, u32 how) {
    u32 h = how & 3, was = B8(W32(ob, 52), id); int set, down = h != 1 && h != 3;
    switch (was & 3) { case 0: set = (was & 0xc0) != 0; if (!set) down = 0; break; case 1: set = (was & 0xc0) != 0; break; default: set = h >= 2; }
    if (set) { ((u32 *)W32(ob, 20))[id] = val; B8(W32(ob, 52), id) = how; }
    if (down) for (u32 i = below.first[id]; i; i = below.next[i]) class_set(ob, below.id[i], val, 128);
}
static void class_set2(u32 ob, u32 id, u32 val, u32 how);
#ifdef CLASSCHECK                 /* the original (its calls of itself come back to the C version) and the C version one after the other on the same data */
static u32 orig[2][4] __attribute__((aligned(64))); static u32 n_class_ok, n_class_bad;
void class_orig(u32 a, u32 x, u32 y) { int k = a == 0x4c1990 ? 0 : a == 0x4c2238 ? 1 : -1; if (k < 0) return; orig[k][0] = x; orig[k][1] = y; orig[k][2] = 2u << 26 | ((a + 8 + D) >> 2 & 0x3ffffff); orig[k][3] = 0; sceKernelDcacheWritebackAll(); sceKernelIcacheInvalidateAll(); }
static int class_check(int k, u32 ob, u32 id, u32 val, u32 how) {
    static int deep; if (deep) return 0; static u8 v0[4096], h0[1024], v1[4096], h1[1024]; u8 *v = (u8 *)W32(ob, k ? 52 : 20), *h = (u8 *)W32(ob, k ? 64 : 52); u32 top = 0; for (u32 c = G32(0x807938); c; c = W32(c, 4)) if ((W32(c, 32) & 1023) > top) top = W32(c, 32) & 1023; top++;
    u32 gp; asm volatile("move %0, $gp" : "=r"(gp)); memcpy(v0, v, top * 4); memcpy(h0, h, top); find_below(); if (k) class_set2(ob, id, val, how); else class_set(ob, id, val, how); memcpy(v1, v, top * 4); memcpy(h1, h, top); memcpy(v, v0, top * 4); memcpy(h, h0, top);
    deep = 1; u32 io[13] = {ob, id, val, how}; io[12] = gp; game_call((u32)orig[k], io); deep = 0; if (memcmp(v, v1, top * 4) || memcmp(h, h1, top)) n_class_bad++; else n_class_ok++;
    if (((n_class_ok + n_class_bad) & 255) == 1) say("CLASSCHECK %u classes: %u equal, %u different, changed by this one: %s\n", (unsigned)top, (unsigned)n_class_ok, (unsigned)n_class_bad, memcmp(h1, h0, top) ? "yes" : "no"); return 1;
}
#else
#define class_check(...) 0
#endif
u32 n_class_set(u32 ob, u32 id, u32 val, u32 how) { if (class_check(0, ob, id, val, how)) return 0; find_below(); class_set(ob, id, val, how); return 0; }
static void class_set2(u32 ob, u32 id, u32 val, u32 how) {
    u8 *w = (u8 *)W32(ob, 64) + id; if (*w == 1 || (*w == 2 && !how)) return; ((u32 *)W32(ob, 52))[id] = val; *w = how;
    for (u32 i = below.first[id]; i; i = below.next[i]) if (!B8(W32(ob, 64), below.id[i])) class_set2(ob, below.id[i], val, 0);
}
u32 n_class_set2(u32 ob, u32 id, u32 val, u32 how) { if (class_check(1, ob, id, val, how)) return 0; find_below(); class_set2(ob, id, val, how); return 0; }

/* 4e5a00: read n bytes through a buffer: 20 the source, 24 size of the buffer, 28 the buffer, 32 place of its content, 36 how much is in it, 40 place to read at. Nearly all calls want a few bytes that are there.
   Whole buffers go from the source straight to where they belong. */
u32 n_bread(u32 o, u32 to, u32 n, u32 got) {
    u32 at = W32(o, 40) - W32(o, 32), have = W32(o, 36), all = 0; if (at < have && n <= have - at && W32(o, 28)) { memcpy((void *)to, (void *)(W32(o, 28) + at), n); W32(o, 40) += n; if (got) W32(got, 0) = n; return 0; }
    u32 gp; asm volatile("move %0, $gp" : "=r"(gp)); extern u32 hot_addr(u32); const u32 size = W32(o, 24), src = W32(o, 20); if (got) W32(got, 0) = 0;
    while (n) {
        u32 pos = W32(o, 40), base = pos & -size, k = 0;
        if (pos == base && n >= size && !(W32(o, 28) && W32(o, 32) == base && W32(o, 36))) {
            u32 is = ~0u; if ((s32)CALL(28, 0, 1, (u32)&is) >= 0 && is == pos) { if ((s32)CALL(20, to, n & -size, (u32)&k) < 0 || k > n) k = 0; }
            if (k) goto got_it;
        }
        if (!(W32(o, 28) && W32(o, 32) == base && W32(o, 36))) { u32 r = node_call(o, base, hot_addr(0x4e5640)); if ((s32)r < 0 && r != 0x90000001) return r; }
        at = pos - W32(o, 32); k = W32(o, 36) - at; if (n < k) k = n; memcpy((void *)to, (void *)(W32(o, 28) + at), k);
got_it: to += k; n -= k; W32(o, 40) += k; all += k; if (got) W32(got, 0) = all; if (!k) break;
#ifdef READLOG
        { static u32 c, b, last; c++; b += k; if (c - last > 2000) { last = c; say("READLOG %u pieces, %u bytes, buffer %u\n", (unsigned)c, (unsigned)b, (unsigned)size); } }
#endif
    }
    return 0;
}
