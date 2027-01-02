/* The game's graphics driver layer (XSPS2) on the PSP's GE.
   The original functions keep collecting vertex sources and states; the draw call, the shader binding and the matrices are played here. */
#ifdef NOPIX                                                  /* experiment: vertices only, hardly any pixels */
#define NOPIXW 1
#define NOPIXH 1
#else
#define NOPIXW W
#define NOPIXH H
#endif
#include "boot.h"
#include "me.h"
#include <psppower.h>
#include <pspgu.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#define G32(a) (*(u32 *)((a) + D))
#define GF(a) (*(float *)((a) + D))
#define W 480
#define H 272
#define FB_SIZE 0x44000
#define NFB 5           /* pictures in the video memory; behind them the depth buffer */
#define LIST_BYTES (384 * 1024)
#define POOL_BYTES (1024 * 1024)
#ifdef TRACEC
#define CACHE_BYTES (4608 * 1024)
#else
#define CACHE_BYTES (6656 * 1024)          /* vertices kept; less when there is less memory (arena_open), then the volatile 4 MB help out */
#endif
#define SKIN_BYTES (768 * 1024)            /* packed skinned sets */
static u32 *lists[2]; static u8 *pools[2]; static u32 pool_n, frame_no; static int in_frame, started;
static float model[16], proj[16]; static u32 clear_colour = 0xff000000;
static const u32 *state; static int nlights; static float ldir[3][3], lcol[3][3], lamb[3]; 
static u32 st_ge, st_wait, st_draw, st_vert, st_new, st_skin; static u32 n_draw, n_vert, n_drop, n_tex, ge_start, t_frame, t_build; static volatile u32 ge_us, ge_max;
static struct { u32 cpu, ge, draws, verts, busy; } hist[64]; static u32 n_full; u32 idle_us;      /* idle_us: time the game waited for the screen */
static volatile u32 sent, drawn;
static void ge_done(int id) { drawn = sent; ge_us = sceKernelGetSystemTimeLow() - ge_start; if (ge_us > ge_max) ge_max = ge_us; }

/* ---------- memory behind the game's own ---------- */
extern int snd_has_memory(void);
#ifdef TRACEC                                                   /* the trace needs memory of its own */
#define ARENA (16 * 1024 * 1024)
#else
#define ARENA (17 * 1024 * 1024)      /* 0.6 MB of it stay free on every map; the 2 MB for the sound lie beside it (sal.c) */
#endif
typedef struct Blk { u32 size, used; struct Blk *next; u32 pad[13]; } Blk;       /* 64 bytes: blocks never share a cache line */
static Blk *arena; static u32 cache_bytes = CACHE_BYTES;
/* ARK gives a program 55 MB, or 51 when the PSP has its partition 11 (4 MB), which changes from start to start and which no setting changes. What is missing is taken from the kept
   vertices: they can be made again at any time and have a second place in the volatile memory (vol_take). */
#define CACHE_LEAST (1024 * 1024)
#define SPARE (256 * 1024)                                      /* stacks of the threads started later */
static void arena_open(void) {
    u32 most = ARENA, left = sceKernelMaxFreeMemSize(), keep = SPARE + (snd_has_memory() ? 0 : 0x200000 + 128); left = left > keep ? (left - keep) & ~0xffffu : 0; if (left < most) most = left;
    if (ARENA - most > CACHE_BYTES - CACHE_LEAST) most = ARENA - (CACHE_BYTES - CACHE_LEAST);
    SceUID m = sceKernelAllocPartitionMemory(2, "gfx", PSP_SMEM_Low, most + 64, 0); if (m < 0) { say("no graphics memory %08x\n", m); finish(); }
    cache_bytes = CACHE_BYTES - (ARENA - most); say("graphics memory: %u KB, %u KB of it for kept vertices\n", (unsigned)most >> 10, (unsigned)cache_bytes >> 10);
    arena = (Blk *)(((u32)sceKernelGetBlockHeadAddr(m) + 63) & ~63u); arena->size = most - 64; arena->used = 0; arena->next = 0;
}
static void *gx_alloc(u32 n) {
    if (!arena) arena_open();
    n = (n + 63) & ~63u;
    for (Blk *b = arena; b; b = b->next) { if (b->used) continue; while (b->next && !b->next->used) { b->size += b->next->size + 64; b->next = b->next->next; }
        if (b->size < n) continue; if (b->size >= n + 1024) { Blk *r = (Blk *)((u8 *)(b + 1) + n); r->size = b->size - n - 64; r->used = 0; r->next = b->next; b->next = r; b->size = n; } b->used = 1; return b + 1; }
    return 0;
}
void *gx_memory(u32 n) { return gx_alloc(n); }
static void gx_free(void *p); void gx_release(void *p) { gx_free(p); }
static void gx_free(void *p) { if (p) ((Blk *)p - 1)->used = 0; }

/* ---------- textures ---------- */
#ifdef FLASHLOG                                                /* what happened to textures lately, told when a picture differs from the one before and the one after it (gx_end) */
static struct { u32 pic, what, data, clut; } fl_ev[256]; static u32 fl_n;
#define FL(w, t) (fl_ev[fl_n & 255].pic = frame_no, fl_ev[fl_n & 255].what = w, fl_ev[fl_n & 255].data = (t)->data, fl_ev[fl_n++ & 255].clut = (t)->clut)
#define FLE(w, x) (fl_ev[fl_n & 255].pic = frame_no, fl_ev[fl_n & 255].what = w, fl_ev[fl_n & 255].data = (x), fl_ev[fl_n++ & 255].clut = 0)
#else
#define FL(w, t) ((void)0)
#define FLE(w, x) ((void)0)
#endif
typedef struct { u32 data, clut, t0, up; u32 sig, csig; void *pix, *own, *fast; u8 levels, tried; u16 seen; u32 *pal; u16 tw, th, tbw; u8 fmt; u32 used; } Tex;
#define NTEX 512
static Tex tex[NTEX];
static u32 sample(const void *p, u32 n) { const u32 *q = (const u32 *)((u32)p & ~3u); u32 k = n / 4, s = 0x9e3779b9; if (!k) return 0; for (u32 i = 0; i < 16; i++) s = (s ^ q[k * i / 16 + (i == 15 ? 0 : 0)]) * 0x01000193; return s ^ q[k - 1]; }
static void unswizzle8(u8 *out, const u8 *in, int w, int h) {  /* PSMT8 uploaded as PSMCT32 */
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int block = (y & ~15) * w + (x & ~15) * 2, sel = (((y + 2) >> 2) & 1) * 4, py = (((y & ~3) >> 1) + (y & 1)) & 7;
        out[y * w + x] = in[block + py * w * 2 + ((x + sel) & 7) * 4 + ((y >> 1) & 1) + ((x >> 2) & 2)]; }
}
static u32 dbl(u32 c) { u32 a = c >> 24; a = a >= 128 ? 255 : a * 2; return (c & 0xffffff) | a << 24; }
static void fast_free(Tex *t);
static void convert(Tex *t) {
    FL('c', t); fast_free(t);
    int w = 1 << (t->t0 >> 26 & 15), h = 1 << ((t->t0 >> 30) | 0), psm = t->t0 >> 20 & 63; h = t->th; t->tw = w; u8 *p = (u8 *)t->data; n_tex++;
    int bits = psm == 0x13 ? 8 : psm == 0x14 ? 4 : psm == 2 ? 16 : psm == 1 ? 24 : 32; t->fmt = psm == 0x13 ? GU_PSM_T8 : psm == 0x14 ? GU_PSM_T4 : psm == 2 ? GU_PSM_5551 : GU_PSM_8888;
    int row = bits == 24 ? w * 4 : w * bits / 8, need = row < 16 ? 16 : row; t->tbw = need * 8 / (bits == 24 ? 32 : bits);
    if (t->own) { gx_free(t->own); t->own = 0; }
    if (psm == 0x13 && t->up == 0) { u8 *b = gx_alloc(w * h); if (b) { memcpy(b, p, w * h); unswizzle8(p, b, w, h); gx_free(b); } }
    if (psm == 0) for (int i = 0; i < w * h; i++) ((u32 *)p)[i] = dbl(((u32 *)p)[i]);
    if (bits == 24 || need != row || ((u32)p & 15)) {
        u8 *o = t->own = gx_alloc(need * h); if (!o) { say("no memory for a texture %d x %d\n", w, h); t->pix = p; return; }
        for (int y = 0; y < h; y++) if (bits == 24) for (int x = 0; x < w; x++) { u8 *s = p + (y * w + x) * 3; ((u32 *)(o + need * y))[x] = 0xff000000 | s[0] | s[1] << 8 | s[2] << 16; } else memcpy(o + need * y, p + row * y, row);
        t->pix = o;
    } else t->pix = p;
    t->sig = sample(p, w * h * bits / 8);
}
static void palette(Tex *t) {
    FL('p', t); fast_free(t);
    int n = (t->t0 >> 20 & 63) == 0x14 ? 16 : 256; u32 *s = (u32 *)t->clut; if (!t->pal) t->pal = gx_alloc(n * 4); if (!t->pal) return;
    for (int i = 0; i < n; i++) t->pal[i] = dbl(s[n == 16 ? i : (i & ~0x18) | (i & 8) << 1 | (i & 16) >> 1]);
    t->csig = sample(s, n * 4);
}
static int tex_fast = 1; static u32 fast_budget; static void fast_make(Tex *t);
static Tex *texture(const u32 *s) {
    u32 data = s[16], clut = s[17], t0 = s[14], t1 = s[15]; if (data < BASE || data >= RAM_TOP + D) return 0;
    int psm = t0 >> 20 & 63, w = 1 << (t0 >> 26 & 15), h = 1 << ((t0 >> 30) | (t1 & 3) << 2); if (psm != 0x13 && psm != 0x14 && psm > 2) { static int k; if (k++ < 5) say("texture format %x unknown\n", psm); return 0; }
    u32 i = (data >> 4 ^ clut >> 9 ^ data >> 13) % NTEX, old = 0xffffffff, oi = i; Tex *t = 0;
    for (int k = 0; k < 8; k++) { Tex *q = &tex[(i + k) % NTEX]; if (q->data == data && q->clut == clut && q->t0 == (t0 & 0xfff00000) && q->th == h) { t = q; break; } if (q->used < old) { old = q->used; oi = (i + k) % NTEX; } }
    int bytes = w * h * (psm == 0x13 ? 2 : psm == 0x14 ? 1 : psm == 2 ? 4 : psm == 1 ? 6 : 8) / 2;
    if (!t) { t = &tex[oi]; if (t->data) FL(t->used + 2 > frame_no ? 'E' : 'e', t); void *own = t->own; if (t->pal) gx_free(t->pal); fast_free(t); memset(t, 0, sizeof *t); t->own = own; t->data = data; t->clut = clut; t->t0 = t0 & 0xfff00000; t->th = h; t->up = s[19] >> 24;
        /* another entry may have converted the same pixels already */
        t->sig = 0; for (int k = 0; k < NTEX; k++) if (&tex[k] != t && tex[k].data == data && tex[k].sig && tex[k].th == h && tex[k].sig == sample((void *)data, bytes) && !tex[k].own) { t->pix = tex[k].pix; t->sig = tex[k].sig; t->tw = tex[k].tw; t->tbw = tex[k].tbw; t->fmt = tex[k].fmt; break; }
        if (!t->sig) convert(t); if (psm >= 0x13 && clut >= BASE) palette(t);
    } else if (frame_no != t->used) { if (t->sig != sample((void *)data, bytes)) convert(t); if (t->pal && t->csig != sample((void *)clut, psm == 0x14 ? 64 : 1024)) palette(t); }
    if (t->used != frame_no && t->seen < 1000) t->seen++;
    if (tex_fast && !t->fast && !t->tried && t->seen > 1 && fast_budget < 3) fast_make(t);       /* at most three a picture */
    t->used = frame_no; return t;
}

/* A copy in the GE's fast order (swizzled: blocks of 16 bytes x 8 lines) with up to three halved levels. A large texture drawn small
   otherwise misses the GE's texture cache on nearly every pixel: 80 to 100 ms a picture on the real PSP. Made when a texture is used
   in a second picture; palette textures halve by taking the entry nearest to the average colour of four. */
static void swizzle(u8 *out, const u8 *in, u32 row, u32 h) {
    for (u32 y = 0; y < h; y += 8, in += row * 8) for (u32 x = 0; x < row; x += 16) { const u32 *q = (const u32 *)(in + x); for (int l = 0; l < 8; l++, q += row / 4, out += 16) { ((u32 *)out)[0] = q[0]; ((u32 *)out)[1] = q[1]; ((u32 *)out)[2] = q[2]; ((u32 *)out)[3] = q[3]; } }
}
static u32 tex_fast_bytes, n_fast;
#define TEX_FAST_MAX (5 * 1024 * 1024)
static int nearest(const u32 *pal, int n, int r, int g, int b, int a) { int best = 0, d = 1 << 30; for (int i = 0; i < n; i++) { u32 c = pal[i]; int x = (int)(c & 255) - r, y = (int)(c >> 8 & 255) - g, z = (int)(c >> 16 & 255) - b, w = (int)(c >> 24) - a, e = x * x + y * y + z * z + w * w; if (e < d) { d = e; best = i; if (!e) break; } } return best; }
static void fast_free(Tex *t) { if (t->fast) { tex_fast_bytes -= ((Blk *)t->fast - 1)->size; gx_free(t->fast); t->fast = 0; } t->tried = 0; t->seen = 0; }
static void fast_make(Tex *t) {
    int bits = t->fmt == GU_PSM_T4 ? 4 : t->fmt == GU_PSM_T8 ? 8 : t->fmt == GU_PSM_5551 ? 16 : 32, w = t->tw, h = t->th; u32 row = t->tbw * bits / 8, total = 0; t->tried = 1;
    FL('f', t); if (h < 8 || (row & 15)) return; int lv = 0; for (int i = 0; i < 4; i++) { int lw = w >> i, lh = h >> i; if (i && (bits == 16 || lw * bits / 8 < 16 || lh < 8)) break; total += (i ? lw * bits / 8 : row) * lh; lv++; }
    if (tex_fast_bytes + total > TEX_FAST_MAX) return; u8 *o = gx_alloc(total), *tmp = gx_alloc(row * h); if (!o || !tmp) { gx_free(o); gx_free(tmp); return; }
    tex_fast_bytes += ((Blk *)o - 1)->size; n_fast++; memcpy(tmp, t->pix, row * h); swizzle(o, tmp, row, h); u32 at = row * h; const u32 *pal = t->pal; int n = bits == 4 ? 16 : 256; if (bits <= 8 && !pal) lv = 1;
    static u16 memo[4096]; memset(memo, 0xff, sizeof memo);                         /* colour (4 bits a channel) -> palette entry */
    for (int i = 1; i < lv; i++) { int W0 = w >> (i - 1), W1 = w >> i, H1 = h >> i; u32 r0 = i == 1 ? row : W0 * bits / 8, r1 = W1 * bits / 8;
        for (int y = 0; y < H1; y++) { u8 *a = tmp + 2 * y * r0, *b = a + r0, *d = tmp + y * r1; for (int x = 0; x < W1; x++) {
            if (bits == 32) { u32 *p = (u32 *)a + 2 * x, *q = (u32 *)b + 2 * x; u32 lo = (p[0] & 0xff00ff) + (p[1] & 0xff00ff) + (q[0] & 0xff00ff) + (q[1] & 0xff00ff), hi = (p[0] >> 8 & 0xff00ff) + (p[1] >> 8 & 0xff00ff) + (q[0] >> 8 & 0xff00ff) + (q[1] >> 8 & 0xff00ff); ((u32 *)d)[x] = (lo >> 2 & 0xff00ff) | (hi >> 2 & 0xff00ff) << 8; continue; }
            int i0, i1, i2, i3; if (bits == 8) { i0 = a[2 * x]; i1 = a[2 * x + 1]; i2 = b[2 * x]; i3 = b[2 * x + 1]; } else { i0 = a[x] & 15; i1 = a[x] >> 4; i2 = b[x] & 15; i3 = b[x] >> 4; }
            int e = i0; if (i0 != i1 || i0 != i2 || i0 != i3) { u32 c0 = pal[i0], c1 = pal[i1], c2 = pal[i2], c3 = pal[i3], lo = (c0 & 0xff00ff) + (c1 & 0xff00ff) + (c2 & 0xff00ff) + (c3 & 0xff00ff), hi = (c0 >> 8 & 0xff00ff) + (c1 >> 8 & 0xff00ff) + (c2 >> 8 & 0xff00ff) + (c3 >> 8 & 0xff00ff);
                int R = lo >> 2 & 255, B = lo >> 18 & 255, G = hi >> 2 & 255, A = hi >> 18 & 255; u32 k = (R >> 5) << 9 | (G >> 4) << 5 | (B >> 5) << 2 | A >> 6; if (memo[k] == 0xffff) memo[k] = nearest(pal, n, R, G, B, A); e = memo[k]; }
            if (bits == 8) d[x] = e; else d[x / 2] = x & 1 ? (d[x / 2] & 15) | e << 4 : e; } }
        swizzle(o + at, tmp, r1, H1); at += r1 * H1; }
    gx_free(tmp); t->fast = o; t->levels = lv; fast_budget++;
}

/* ---------- states ---------- */
static u32 fix(u32 v) { v = v >= 128 ? 255 : v * 2; return v * 0x010101; }
static void blend(u32 lo, u32 f) {
    int a = lo & 3, b = lo >> 2 & 3, c = lo >> 4 & 3, d = lo >> 6 & 3; u32 k = c == 2 ? fix(f) : 0xffffff; int cs = c == 0 ? GU_SRC_ALPHA : GU_FIX;
    if (a == 0 && b == 1 && d == 1) sceGuBlendFunc(GU_ADD, cs, c == 0 ? GU_ONE_MINUS_SRC_ALPHA : GU_FIX, k, 0xffffff - k);
    else if (a == 0 && b == 2 && d == 1) sceGuBlendFunc(GU_ADD, cs, GU_FIX, k, 0xffffff);
    else if (a == 0 && d == 2) sceGuBlendFunc(GU_ADD, cs, GU_FIX, k, 0);
    else if (a == 2 && b == 0 && d == 1) sceGuBlendFunc(GU_REVERSE_SUBTRACT, cs, GU_FIX, k, 0xffffff);
    else if (a == 1 && b == 0 && d == 0) sceGuBlendFunc(GU_ADD, c == 0 ? GU_ONE_MINUS_SRC_ALPHA : GU_FIX, cs, 0xffffff - k, k);
    else if (a == 1 && b == 2 && d == 2) sceGuBlendFunc(GU_ADD, GU_FIX, cs, 0, k);
    else { static int n; if (n++ < 8) say("blend mode %02x fix %x\n", (unsigned)lo, (unsigned)f); sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0); }
}
/* All draws go as records to the Media Engine (me.c), which leaves out what is not in view and writes the GE commands. States and lights become
   short lists of their own, made once a picture and called. Everything here starts anew with every picture. */
#define STREAM_BYTES (192 * 1024)
#define OUT_BYTES (320 * 1024)
#define STATE_BYTES (96 * 1024)
static u32 *streams[2], *outs[2], *state_mem[2], *sp, *sp_sent; static u32 out_n, state_n, n_check, n_differ, *check_mem; static u32 me_waits, me_wait_max, me_pics, n_words;
static int same_state, same_matrix, n_same; static u32 last_state[10], last_list, light_list[2]; static float last_scale[3], last_u, last_v; static const float *last_m; static u32 last_l;
static struct { u32 k[10], pic, list; } sl[256];
static void bind_all(const u32 *s);
static u32 *record(u32 kind, u32 len, u32 out) {                /* room for one; what was written before is complete and can be sent */
    if (me_on && sp - sp_sent >= 512) { u32 *e = (u32 *)((u32)sp & ~63u); sceKernelDcacheWritebackRange(sp_sent, (u32)e - (u32)sp_sent); me_publish(e); sp_sent = e; }
    if (kind != R_LAST && ((u32)(sp + len) > (u32)streams[frame_no & 1] + STREAM_BYTES - 256 || (out_n + out) * 4 > OUT_BYTES - 64)) { if (n_drop++ < 5) say("no room for draws\n"); return 0; }
    u32 *p = sp; sp += len; out_n += out; p[0] = kind | len << 8; return p;
}
static u32 state_open(void) { u32 *p = (u32 *)((u8 *)state_mem[frame_no & 1] + state_n); sceGuStart(GU_CALL, p); return (u32)p; }
static void state_close(void) { state_n += (sceGuFinish() + 15) & ~15u; }
static u32 state_of(const u32 *s) {
    const u32 k[10] = {s[0], s[2], s[4], s[5], s[11], s[12], s[14], s[15], s[16], s[17]}; u32 d = 0, h = 0; for (int i = 0; i < 10; i++) { d |= k[i] ^ last_state[i]; last_state[i] = k[i]; h = (h ^ k[i]) * 0x01000193; }
    if (same_state && !d) { n_same++; return last_list; } same_state = 1; h ^= h >> 15;
    for (int t = 0; t < 16; t++, h++) { h &= 255; if (sl[h].pic != frame_no + 1) break; if (!memcmp(sl[h].k, k, 40)) return last_list = sl[h].list; }
    if (state_n > STATE_BYTES - 1024) { if (n_drop++ < 5) say("no room for states\n"); return last_list; }
    h &= 255; u32 p = state_open(); bind_all(s); state_close(); memcpy(sl[h].k, k, 40); sl[h].pic = frame_no + 1; return last_list = sl[h].list = p;
}
static void bind_all(const u32 *s) {
    static const u8 af[8] = {GU_NEVER, GU_ALWAYS, GU_LESS, GU_LEQUAL, GU_EQUAL, GU_GEQUAL, GU_GREATER, GU_NOTEQUAL}, zf[4] = {GU_NEVER, GU_ALWAYS, GU_GEQUAL, GU_GREATER};
    if (s[2] & 1) { u32 r = (s[2] >> 4 & 255) * 2; sceGuEnable(GU_ALPHA_TEST); sceGuAlphaFunc(af[s[2] >> 1 & 7], r > 255 ? 255 : r, 255); } else sceGuDisable(GU_ALPHA_TEST);
    if (s[2] >> 16 & 1) { sceGuEnable(GU_DEPTH_TEST); sceGuDepthFunc(zf[s[2] >> 17 & 3]); } else sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(s[11] & 1 ? GU_TRUE : GU_FALSE); blend(s[4], s[5]);
    Tex *t = texture(s); if (!t) { sceGuDisable(GU_TEXTURE_2D); return; }
    sceGuEnable(GU_TEXTURE_2D); if (t->pal) { sceGuClutMode(GU_PSM_8888, 0, 0xff, 0); sceGuClutLoad((s[14] >> 20 & 63) == 0x14 ? 2 : 32, t->pal); }
    if (t->fast) { int bits = t->fmt == GU_PSM_T4 ? 4 : t->fmt == GU_PSM_T8 ? 8 : t->fmt == GU_PSM_5551 ? 16 : 32; u8 *p = t->fast; sceGuTexMode(t->fmt, t->levels - 1, 0, GU_TRUE); sceGuTexImage(0, t->tw, t->th, t->tbw, p); p += t->tbw * bits / 8 * t->th;
        for (int i = 1; i < t->levels; i++) { int w = t->tw >> i, h = t->th >> i; sceGuTexImage(i, w, h, w, p); p += w * bits / 8 * h; } sceGuTexLevelMode(GU_TEXTURE_AUTO, 0); }
    else { sceGuTexMode(t->fmt, 0, 0, GU_FALSE); sceGuTexImage(0, t->tw, t->th, t->tbw, t->pix); } sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(t->fast && t->levels > 1 ? GU_LINEAR_MIPMAP_NEAREST : (s[12] >> 6 & 7) ? GU_LINEAR : GU_NEAREST, s[12] >> 5 & 1 ? GU_LINEAR : GU_NEAREST); sceGuTexWrap(s[0] & 3 ? GU_CLAMP : GU_REPEAT, s[0] >> 2 & 3 ? GU_CLAMP : GU_REPEAT);
}
static void lights(int on) {
    if (!on) { sceGuDisable(GU_LIGHTING); return; }
    sceGuEnable(GU_LIGHTING); u32 c = 0xff000000; for (int i = 0; i < 3; i++) { int v = lamb[i] * 255; c |= (u32)(v < 0 ? 0 : v > 255 ? 255 : v) << i * 8; } sceGuAmbient(c);
    for (int l = 0; l < 3; l++) { if (l >= nlights) { sceGuDisable(GU_LIGHT0 + l); continue; } sceGuEnable(GU_LIGHT0 + l); ScePspFVector3 d = {ldir[l][0], ldir[l][1], ldir[l][2]}; sceGuLight(l, GU_DIRECTIONAL, GU_DIFFUSE, &d);
        c = 0; for (int i = 0; i < 3; i++) { int v = lcol[l][i] * 255; c |= (u32)(v < 0 ? 0 : v > 255 ? 255 : v) << i * 8; } sceGuLightColor(l, GU_DIFFUSE, c); }
}
static u32 light_of(int on) { on = on != 0; if (!light_list[on]) { if (state_n > STATE_BYTES - 1024) return light_list[on ^ 1]; light_list[on] = state_open(); lights(on); state_close(); } return light_list[on]; }
/* The dome of the sky (radius about 9500) and the clouds in front of it (9499, 9407 ...) fall on the same step of the PSP's 16 bit depth: pieces of the dome
   hid the clouds, others with every picture. Nothing lies behind the dome, so it does not write its depth. Flat things (water) keep theirs. */
#define DOME(x, y, z, s) ((x) > 5000 && (y) > 5000 && (z) > 5000 && !((s)[11] & 1))
static const u32 *dome_state(const u32 *s) { static u32 t[18]; memcpy(t, s, sizeof t); t[11] |= 1; return t; }
/* Everything a draw needs besides its vertices: state, lights, texture offset (scrolling), matrix with scale */
static int head(int lit, const float *m, float sx, float sy, float sz, u32 scroll) {
    u32 st = same_state ? last_list : 0, now = state_of(DOME(sx, sy, sz, state) ? dome_state(state) : state), l = light_of(lit); float u = 0, w = 0; if (scroll >= BASE && scroll < RAM_TOP + D) { u = ((float *)scroll)[12]; w = ((float *)scroll)[13]; }
    if (st == now && l == last_l && same_matrix && m == last_m && sx == last_scale[0] && sy == last_scale[1] && sz == last_scale[2] && u == last_u && w == last_v) return 1;
    u32 *p = record(R_HEAD, W_HEAD, O_HEAD); if (!p) return 0; float *f = (float *)p; same_matrix = 1; last_m = m; last_l = l;
    p[1] = now; p[2] = l; f[3] = last_u = u; f[4] = last_v = w; f[5] = last_scale[0] = sx; f[6] = last_scale[1] = sy; f[7] = last_scale[2] = sz; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) f[8 + i * 3 + k] = m[i * 4 + k]; return 1;
}
static void draw(u32 prim, u32 type, u32 n, const void *index, const void *v, const float *lo, const float *hi) {
    u32 *p = record(lo ? R_BOXDRAW : R_DRAW, lo ? W_BOXDRAW : W_DRAW, O_DRAW); if (!p) return; p[1] = (u32)v; p[2] = type; p[3] = prim << 16 | n; p[4] = (u32)index;
    if (lo) { float *f = (float *)p; for (int i = 0; i < 3; i++) { f[5 + i] = (lo[i] + hi[i]) * 0.5f; f[9 + i] = hi[i] - f[5 + i]; } f[8] = 1; f[12] = 0; }
}
static void projection(void) { u32 *p = record(R_PROJ, 17, O_PROJ); if (p) memcpy(p + 1, proj, 64); }

/* ---------- drawing ---------- */
int fixed_set; static int cur_prim; 
/* Vertices made anew in every picture (figures, particles, sprites): the first 160 KB lie in the video memory too.
   Figures are written by the Media Engine, which cannot reach it: the graphics chip fetches the first 128 KB of them in one go before it starts to draw. */
#define VPOOL (160 * 1024)
#define VSKIN (128 * 1024)
static u32 vskin, skin_top, *skin_size, *skin_kick;
static u32 vpool, vpool_n, video_memory(void);
static int for_me;                                          /* the piece asked for is written by the Media Engine, which cannot reach the video memory (another memory lies at that address there) */
static void *pool(u32 n) {
    n = (n + 15) & ~15u; if (vpool && !for_me && vpool_n + n <= VPOOL) { void *p = (void *)(vpool + (frame_no & 1) * VPOOL + vpool_n); vpool_n += n; return p; }
    if (pool_n + n > POOL_BYTES) { if (n_drop < 25) say("dropped %u bytes, pool %u, fixed %d prim %d\n", (unsigned)n, (unsigned)pool_n, fixed_set, cur_prim); n_drop++; return 0; } void *p = pools[frame_no & 1] + pool_n; pool_n += n; return p; }
static void pool_back(void *o, u32 given, u32 used) { u32 d = ((given + 15) & ~15u) - ((used + 15) & ~15u); if ((u32)o < 0x08000000) vpool_n -= d; else pool_n -= d; }      /* the end of the piece handed out last */
/* Cutting what the GE would leave out. It cuts triangles only at the near side of the view; a triangle with a corner more than 2048 pixels beside the middle after that is not
   drawn at all. Close to the camera that happened to everything with triangles larger than about 25 units (a worm is 20): land, houses, trees came and went for a few pictures while
   the camera passed them. Here such triangles are cut at the near side and just outside the picture; the rest of the strip stays as it is, in pieces. nocut.txt: off. */
#define NCUT 224
static const float *cut_m = model;                        /* matrix of what is being looked at */
static float cut_least, cut_scale, cut_reach; static Strip *cuts; static int cut_state; static u32 cut_n, cut_pic, n_cut_tri, n_cut_pics, n_cut_full;
static int cut_on(void) {                                      /* is there a view with perspective, and room for the pieces? */
    if (cut_state < 0) return 0; if (!cut_state) { SceUID o = test_open("nocut.txt"); cut_state = 1; if (o >= 0) { sceIoClose(o); cut_state = -1; return 0; } if (!(cuts = gx_alloc(2 * NCUT * sizeof *cuts))) { cut_state = -1; say("no memory for cutting\n"); return 0; } sceKernelDcacheWritebackInvalidateRange(cuts, 2 * NCUT * sizeof *cuts); }
    if (cut_pic != frame_no + 1) cut_pic = frame_no + 1, cut_n = 0; if (proj[11] != -1) return 0;
    { static float a, b, c; if (a != proj[0] || b != proj[10] || c != proj[14]) { a = proj[0]; b = proj[10]; c = proj[14]; cut_least = 7.4f * c / (b - 1) / a; cut_reach = (a + 8.45f) * 0.135f; } }
    { static float a, b, c; if (a != cut_m[0] || b != cut_m[1] || c != cut_m[2]) { a = cut_m[0]; b = cut_m[1]; c = cut_m[2]; cut_scale = sqrtf(a * a + b * b + c * c); } } return 1;
}
/* The first question, for whole shapes: is the sphere so near that a triangle of this size can have one end in view and the other where the GE gives up? */
static inline int cut_near(const float *c, float edge) { const float *m = cut_m; return !(c[3] > 0) || -(m[2] * c[0] + m[6] * c[1] + m[10] * c[2] + m[14]) < (c[3] + edge * cut_reach) * cut_scale + 8; }
/* A box in view that reaches so near that the GE could leave triangles of it out? */
/* smaller triangles fit between the picture and the line where the GE gives up, even at the near side of the view */
static int cut_box(const float *c, const float *e) {
    if (e[3] * cut_scale < cut_least) return 0;
    if (e[0] < 1e8f && (e[1] * cut_scale > 1000 || (e[0] * cut_scale > 700 && e[2] * cut_scale > 700))) return 0;       /* sky and water: thousands of corners, and none of their triangles that are left out reaches into the picture (GUARDLOG) */
    const float *m = cut_m; float w = -(m[2] * c[0] + m[6] * c[1] + m[10] * c[2] + m[14]), r = fabsf(m[2]) * e[0] + fabsf(m[6]) * e[1] + fabsf(m[10]) * e[2], lo = (w - r) * 8.5f, hi = w + r; if (hi <= 0) return 0;
    float x = fabsf(m[0] * c[0] + m[4] * c[1] + m[8] * c[2] + m[12]) * proj[0], rx = (fabsf(m[0]) * e[0] + fabsf(m[4]) * e[1] + fabsf(m[8]) * e[2]) * proj[0]; if (x - rx > hi) return 0;
    float y = fabsf(m[1] * c[0] + m[5] * c[1] + m[9] * c[2] + m[13]) * proj[5], ry = (fabsf(m[1]) * e[0] + fabsf(m[5]) * e[1] + fabsf(m[9]) * e[2]) * proj[5]; if (y - ry > hi) return 0;
    return x + rx > lo || y + ry > lo;
}
typedef struct { u8 lo[3], hi[3], edge, pad; } Chunk;        /* chunks_of */
typedef struct { float p[4], k[4]; } __attribute__((aligned(16))) Corner;                   /* place in the view, parts of the three corners of the triangle */
static int cut_plane(Corner *o, const Corner *a, int n, int axis, float g) {     /* axis 0, 1: |x|, |y| <= g * w by the sign of g; 2: the near side */
    int k = 0; for (int i = 0; i < n; i++) {
        const Corner *u = a + i, *v = a + (i + 1 == n ? 0 : i + 1); float d = axis == 2 ? u->p[3] + u->p[2] : g > 0 ? g * u->p[3] - u->p[axis] : u->p[axis] - g * u->p[3], f = axis == 2 ? v->p[3] + v->p[2] : g > 0 ? g * v->p[3] - v->p[axis] : v->p[axis] - g * v->p[3];
        if (d >= 0) o[k++] = *u; if ((d >= 0) != (f >= 0)) { float t = d / (d - f); for (int z = 0; z < 7; z++) ((float *)(o + k))[z] = ((const float *)u)[z] + (((const float *)v)[z] - ((const float *)u)[z]) * t; k++; }
    } return k;
}
/* The pieces of a strip or a list of triangles; scale of its places. -1: nothing to do, else their number, *out the first of them */
#ifdef CUTLOG
static u32 cut_dbg[4];
static int cut_strip_(const Strip *b, const float *sc, Strip **out);
static __attribute__((noinline)) int cut_strip(const Strip *b, const float *sc, Strip **out) {
    static u32 pic, n, v, us, had; static struct { u32 v, n, t, us, k; float e[3]; } w[12]; static u32 nw; if (pic != frame_no) { pic = frame_no; if (frame_no % 64 == 0 && n) { say("CUTS in 64 pictures: %u sets (%u cut), %u corners, %u us;", (unsigned)n, (unsigned)had, (unsigned)v, (unsigned)us); for (u32 i = 0; i < nw; i++) say(" %x/%u %x %u us %d (%f %f %f)", (unsigned)w[i].v, (unsigned)w[i].n, (unsigned)w[i].t, (unsigned)w[i].us, (int)w[i].k, w[i].e[0], w[i].e[1], w[i].e[2]); say("\n"); n = v = us = had = 0; } nw = 0; }
    cut_dbg[0] = 0; u32 t = sceKernelGetSystemTimeLow(); int k = cut_strip_(b, sc, out); if (cut_dbg[0] > 7 && frame_no % 64 == 1) say("SCAN %x/%u: %u pieces, edge %f scale %f\n", (unsigned)(u32)b->v, (unsigned)b->n & 0xffff, (unsigned)cut_dbg[0], b->e[3], cut_scale); t = sceKernelGetSystemTimeLow() - t; n++; had += k >= 0; v += b->n & 0xffff; us += t; if (nw < 12) { w[nw].v = (u32)b->v; w[nw].n = b->n & 0xffff; w[nw].t = b->type; w[nw].us = t; w[nw].k = k; memcpy(w[nw++].e, b->e, 12); } return k;
}
static __attribute__((noinline)) int cut_strip_(const Strip *b, const float *sc, Strip **out) {
#else
static __attribute__((noinline)) int cut_strip(const Strip *b, const float *sc, Strip **out) {
#endif
    struct V { u16 u, v; u32 c; float x, y, z; } *to = 0, *w = 0; struct N { u16 u, v; u32 c, n; float x, y, z; }; enum { MOST = 40 * 18 };
    const u32 t = b->type, n = b->n & 0xffff, is_strip = b->n >> 16 == GU_TRIANGLE_STRIP, c8 = (t & GU_COLOR_8888) == GU_COLOR_8888, nrm = (t & GU_NORMAL_8BIT) != 0, sh = (t & GU_VERTEX_32BITF) != GU_VERTEX_32BITF, at = (c8 ? 8 : 6) + (nrm ? 4 : 0), al = c8 || nrm ? 3 : 1, size = sh ? (at + 6 + al) & ~al : at + 12, os = nrm ? 24 : 20;
    const u16 *ix = (const u16 *)b->index; const u8 *v = b->v; float q[4][4] __attribute__((aligned(16))); const float *m = cut_m; const float k0 = sh ? 1 / 32768.0f : 1;
    for (int i = 0; i < 4; i++) { float x = m[i * 4], y = m[i * 4 + 1], z = m[i * 4 + 2], k = i < 3 ? sc[i] * k0 : 1, a = i == 3; for (int j = 0; j < 4; j++) q[i][j] = (x * proj[j] + y * proj[4 + j] + z * proj[8 + j] + a * proj[12 + j]) * k; }
    { static const float far[4] __attribute__((aligned(16))) = {8.45f, 14.9f, 0, 0}; asm volatile("lv.q C000, 0(%0)\n lv.q C010, 16(%0)\n lv.q C020, 32(%0)\n lv.q C030, 48(%0)\n lv.q C200, 0(%1)\n" : : "r"(q), "r"(far) : "memory"); }
    Strip *first = cuts + (frame_no & 1) * NCUT + cut_n, *o = first, *last = cuts + (frame_no & 1) * NCUT + NCUT - 1; Corner c[3]; u32 code[3], from = 0, made = 0, step = is_strip ? 1 : 3; int any = 0;
#define PIECE(end) if ((end) > from && o < last) { *o = *b; o->c[3] = 1; if (is_strip) o->v = v + from * size, o->n = GU_TRIANGLE_STRIP << 16 | ((end) - from + 2); else { if (ix) o->index = (u32)(ix + from * 3); else o->v = v + from * 3 * size; o->n = GU_TRIANGLES << 16 | ((end) - from) * 3; } o++; }
    const u32 nt = is_strip ? (n > 2 ? n - 2 : 0) : n / 3, per = is_strip ? 32 : 16, nv = ix ? n / 6 * 4 : n; const Chunk *tab = b->c[3] == 2 ? (const Chunk *)(v + ((size * nv + 15) & ~15u)) : 0; int roll = 0; float nat[3], n0[3], n1[3];
    if (tab) {                                                 /* where the camera is in the steps of the table, and how far a triangle reaches: one with an end in view and the other out of reach is no longer than edge */
        const float reach = b->e[3] * cut_scale * (proj[0] + 8.45f) * (0.18f / 255), x[3] = {-m[12], -m[13], -m[14]}; float u[3][3], d = 0;
        for (int a = 0; a < 3; a++) { const float *y = m + (a + 1) % 3 * 4, *z = m + (a + 2) % 3 * 4; u[a][0] = y[1] * z[2] - y[2] * z[1]; u[a][1] = y[2] * z[0] - y[0] * z[2]; u[a][2] = y[0] * z[1] - y[1] * z[0]; } d = 1 / (m[0] * u[0][0] + m[1] * u[0][1] + m[2] * u[0][2]);
        for (int a = 0; a < 3; a++) { float at = (u[a][0] * x[0] + u[a][1] * x[1] + u[a][2] * x[2]) * d, r = sqrtf(u[a][0] * u[a][0] + u[a][1] * u[a][1] + u[a][2] * u[a][2]) * fabsf(d), f = b->e[a] > 0 ? 127.5f / b->e[a] : 0;
            nat[a] = f > 0 ? (at - b->c[a] + b->e[a]) * f * 2 : 255; n0[a] = f > 0 ? r * f * 16 + 2 : 1e9f; n1[a] = r * f * reach * 2; }      /* twice the steps: middle and width of a piece are lo + hi and hi - lo */
    }
    for (u32 i = 0; i < nt; i++) {
        if (tab && !(i & (per - 1))) {
            const Chunk *h = tab + i / per; int far = h->edge * b->e[3] * cut_scale < cut_least * 255; for (int k = 0; k < 3 && !far; k++) far = fabsf(h->lo[k] + h->hi[k] - nat[k]) > h->hi[k] - h->lo[k] + n0[k] + n1[k] * h->edge; if (far) { i += per - 1; roll = 0; continue; } float mid[4], half[4]; for (int k = 0; k < 3; k++) { mid[k] = b->c[k] + b->e[k] * ((h->lo[k] + h->hi[k]) * (1 / 255.0f) - 1); half[k] = b->e[k] * ((h->hi[k] - h->lo[k]) * (1 / 255.0f)) + 0.01f; } half[3] = b->e[3] * h->edge * (1 / 255.0f);
            if (!cut_box(mid, half)) { i += per - 1; roll = 0; continue; }
#ifdef CUTLOG
            cut_dbg[0]++;
#endif
        }
        for (int k = is_strip && roll ? 2 : 0; k < 3; k++) {
            if (is_strip && roll) { c[0] = c[1]; c[1] = c[2]; code[0] = code[1]; code[1] = code[2]; } u32 j = i * step + k; if (ix) j = ix[j]; const u8 *a = v + j * size + at; float x, y, z; if (sh) x = ((const s16 *)a)[0], y = ((const s16 *)a)[1], z = ((const s16 *)a)[2]; else x = ((const float *)a)[0], y = ((const float *)a)[1], z = ((const float *)a)[2];
            float t[4] __attribute__((aligned(16))) = {x, y, z, 1}; s32 out; asm volatile("lv.q C100, 0(%1)\n vtfm4.q C110, E000, C100\n sv.q C110, 0(%2)\n vabs.p C120, C110\n vscl.p C130, C200, S113\n vsub.p C120, C120, C130\n vadd.s S122, S112, S113\n vneg.s S122, S122\n vmax.s S120, S120, S121\n vmax.s S120, S120, S122\n mfv %0, S120\n" : "=r"(out) : "r"(t), "r"(c[k].p) : "memory");
            code[k] = out >= 0;                                /* |x| - 8.45 w, |y| - 14.9 w, -(z + w): one of them is not negative */
        } roll = 1;
        if (!(code[0] | code[1] | code[2])) continue;
        u32 side = 31; for (int k = 0; k < 3; k++) { const float *p = c[k].p; side &= (p[0] > p[3]) | (p[0] < -p[3]) << 1 | (p[1] > p[3]) << 2 | (p[1] < -p[3]) << 3 | (p[3] + p[2] < 0) << 4; } if (side) continue;        /* not in the picture: the GE may leave it out */
        Corner a[10], z[10]; for (int k = 0; k < 3; k++) { a[k] = c[k]; a[k].k[0] = k == 0; a[k].k[1] = k == 1; a[k].k[2] = k == 2; } int cn = cut_plane(z, a, 3, 2, 0);
        int far = 0; for (int k = 0; k < cn; k++) far |= fabsf(z[k].p[0]) >= z[k].p[3] * 8.45f || fabsf(z[k].p[1]) >= z[k].p[3] * 14.9f; if (!far) continue;      /* the GE can do this one by itself */
        if (cn > 2) cn = cut_plane(a, z, cn, 0, 1.06f); if (cn > 2) cn = cut_plane(z, a, cn, 0, -1.06f); if (cn > 2) cn = cut_plane(a, z, cn, 1, 1.06f); if (cn > 2) cn = cut_plane(z, a, cn, 1, -1.06f); if (cn < 3) continue;
        if (!any) { any = 1; if (o >= last) { n_cut_full++; return -1; } } PIECE(i) from = i + 1;
        if (made + (cn - 2) * 3 > MOST) { if (to) pool_back(to, MOST * os, made * os); if (o < last) { *o = *b; o->v = (u8 *)to; o->index = 0; o->type = GU_TEXTURE_16BIT | GU_COLOR_8888 | (t & GU_NORMAL_8BIT) | GU_VERTEX_32BITF | GU_TRANSFORM_3D; o->n = GU_TRIANGLES << 16 | made; o++; } to = 0; made = 0; }
        if (!to) { to = w = pool(MOST * os); made = 0; if (!to) continue; } n_cut_tri++;
        const u8 *src[3]; for (int k = 0; k < 3; k++) { u32 j = i * step + k; src[k] = v + (ix ? ix[j] : j) * size; }
        struct N g[10]; for (int k = 0; k < cn; k++) {
            const float *f = z[k].k; float u = 0, h = 0, col[4] = {0}, no[3] = {0}, xyz[3] = {0};
            for (int l = 0; l < 3; l++) { const u8 *a = src[l]; u += f[l] * ((const u16 *)a)[0]; h += f[l] * ((const u16 *)a)[1];
                if (c8) for (int y = 0; y < 4; y++) col[y] += f[l] * a[4 + y]; else { u32 x = ((const u16 *)a)[2]; col[0] += f[l] * (x & 31) * (255 / 31.0f); col[1] += f[l] * (x >> 5 & 63) * (255 / 63.0f); col[2] += f[l] * (x >> 11) * (255 / 31.0f); col[3] += f[l] * 255; }
                if (nrm) for (int y = 0; y < 3; y++) no[y] += f[l] * ((const signed char *)a)[at - 4 + y]; for (int y = 0; y < 3; y++) xyz[y] += f[l] * (sh ? ((const s16 *)(a + at))[y] * k0 : ((const float *)(a + at))[y]); }
#define BYTE(x) ((u32)((x) < 0 ? 0 : (x) > 255 ? 255 : (int)((x) + 0.5f)))
            g[k].u = (u32)(u < 0 ? 0 : u > 65535 ? 65535 : u); g[k].v = (u32)(h < 0 ? 0 : h > 65535 ? 65535 : h); g[k].c = BYTE(col[0]) | BYTE(col[1]) << 8 | BYTE(col[2]) << 16 | BYTE(col[3]) << 24; g[k].n = ((int)no[0] & 255) | ((int)no[1] & 255) << 8 | ((int)no[2] & 255) << 16; g[k].x = xyz[0]; g[k].y = xyz[1]; g[k].z = xyz[2]; }
        for (int k = 1; k + 1 < cn; k++) for (int l = 0; l < 3; l++) { const struct N *e = g + (l ? k + l - 1 : 0); if (nrm) { *(struct N *)w = *e; w = (struct V *)((struct N *)w + 1); } else *w++ = (struct V){e->u, e->v, e->c, e->x, e->y, e->z}; made++; }
    }
    if (!any) return -1; PIECE(nt) if (to) { pool_back(to, MOST * os, made * os); if (made && o < last) { *o = *b; o->v = (u8 *)to; o->index = 0; o->type = GU_TEXTURE_16BIT | GU_COLOR_8888 | (t & GU_NORMAL_8BIT) | GU_VERTEX_32BITF | GU_TRANSFORM_3D; o->n = GU_TRIANGLES << 16 | made; o++; } }
#ifdef GUARDLOG
    if (frame_no % 50 == 7) say("CUT %u: %x n %u type %x strip %u pieces %d made %u box %f %f %f / %f %f %f first %f %f %f %f\n", (unsigned)frame_no, (unsigned)(u32)v, (unsigned)n, (unsigned)t, (unsigned)is_strip, (int)(o - first), (unsigned)made, b->c[0], b->c[1], b->c[2], b->e[0], b->e[1], b->e[2], c[0].p[0], c[0].p[1], c[0].p[2], c[0].p[3]);
#endif
    if (o >= last) n_cut_full++; static u32 pic; if (pic != frame_no) pic = frame_no, n_cut_pics++; cut_n += o - first; sceKernelDcacheWritebackRange(first, (o - first) * sizeof *first); *out = first; return o - first;
}
static void put_strips(const Strip *b, int n) { if (!n) return; u32 *p = record(R_STRIPS, W_STRIPS, O_DRAW * n); if (p) { p[1] = (u32)b; p[2] = n; } }
/* One set of vertices written by the main CPU, with or without a box: 1 if it was drawn in pieces (after head()) */
static int cut_draw(u32 prim, u32 type, u32 n, const void *index, const void *v, const float *lo, const float *hi, float edge, int tab, float sx, float sy, float sz) {
    if (!cut_on()) return 0; Strip b = {{0, 0, 0, 1}, {1e9f, 1e9f, 1e9f, 1e9f}, v, prim << 16 | n, type, (u32)index}, *o; if (lo) { for (int i = 0; i < 3; i++) { b.c[i] = (lo[i] + hi[i]) * 0.5f; b.e[i] = hi[i] - b.c[i]; } b.e[3] = edge < 1e8f ? edge : 2 * sqrtf(b.e[0] * b.e[0] + b.e[1] * b.e[1] + b.e[2] * b.e[2]); if (tab) b.c[3] = 2; if (!cut_box(b.c, b.e)) return 0; }
    const float sc[3] = {sx, sy, sz}; int k = cut_strip(&b, sc, &o); if (k < 0) return 0; put_strips(o, k); return 1;
}
static u16 same[2048 * 6]; static int quads_made;
static void quads(int type, int size, int n, u8 *v, const float *lo, const float *hi, float edge, int tab, float sx, float sy, float sz) { /* four corners each, in strip order; the indices are always the same */
    if (n > 65535) n = 65532; u16 *ix = same; int fill = n; if (n <= 8192) fill = quads_made ? 0 : 8192; else if (!(ix = pool(n / 4 * 12))) return;
    for (int i = 0, k = 0; i + 3 < fill; i += 4) { ix[k++] = i; ix[k++] = i + 1; ix[k++] = i + 2; ix[k++] = i + 2; ix[k++] = i + 1; ix[k++] = i + 3; }
    if (ix == same && fill) { quads_made = 1; sceKernelDcacheWritebackRange(same, sizeof same); }
    if (!cut_draw(GU_TRIANGLES, type | GU_INDEX_16BIT, n / 4 * 6, ix, v, lo, hi, edge, tab, sx, sy, sz)) draw(GU_TRIANGLES, type | GU_INDEX_16BIT, n / 4 * 6, ix, v, lo, hi);
}
static void box_of(const float *v, int step, int n, float *lo, float *hi) {      /* by the vector unit: all corners of particles and sprites, in every picture */
    float l[4] __attribute__((aligned(16))), h[4] __attribute__((aligned(16))); const float *e = v + step * n; step *= 4;
    asm volatile(".set push\n.set noreorder\n lv.s S100, 0(%0)\n lv.s S101, 4(%0)\n lv.s S102, 8(%0)\n vmov.t C110, C100\n vmov.t C120, C100\n"
        "1: lv.s S100, 0(%0)\n lv.s S101, 4(%0)\n lv.s S102, 8(%0)\n addu %0, %0, %2\n vmin.t C110, C110, C100\n bne %0, %1, 1b\n vmax.t C120, C120, C100\n"
        "sv.q C110, 0(%3)\n sv.q C120, 0(%4)\n.set pop\n" : "+r"(v) : "r"(e), "r"(step), "r"(l), "r"(h) : "memory"); for (int a = 0; a < 3; a++) lo[a] = l[a], hi[a] = h[a];
}
/* Vertices in the GE's format are converted once and kept. More than 99 % of what the game does not mark as fixed never changes
   either: such sets are compared at a few places every picture and completely every 16th picture (craters); a set that keeps
   changing is converted every time. */
typedef struct { u32 pc, pt, pr, pn, fmt, first, n, sig, full; u8 *v; int changes; float lo[3], hi[3]; u32 used, born; float edge; u32 tab; } Kept;               /* edge: the longest side, -1 not yet known (kept_edge); tab: bytes for the table of chunks_of */
#define NKEPT 4096
static Kept *kept; static u8 *cache; static u32 n_nokeep, skin_n, cache_n, n_kept, n_hit, n_hidden, n_flush; static int cache_full;
/* checksum over everything */
/* The memory for kept vertices: blocks with a header (64 bytes) that names their set. The search goes on where the last one ended. Nothing
   free: sets not used for 120 pictures give their place away, then those not used for 40 (the GE may still read younger ones, and n_shape
   reports a use only every 32nd picture). One such search a picture is enough. */
#define SET pad[0]
#define LOST pad[1]                                            /* picture in which the block was found without a set */
typedef struct { Blk *first, *rover; u32 full_at, bytes; } Heap;
static Heap in_ram, in_vram, in_vol; static u32 n_sweeps, n_moved;
#define IS_VRAM(v) ((u32)(v) < 0x08000000)
static void sweep(Heap *p, u32 age) {
    n_sweeps++; p->bytes = 0; for (Blk *b = p->first; b; b = b->next) { if (!b->used) continue; Kept *k = kept + b->SET;
        if (k->v == (u8 *)(b + 1)) { if (frame_no - k->used > age) { k->v = 0; b->used = 0; } } else if (!b->LOST) b->LOST = frame_no; else if (frame_no - b->LOST > 2) b->used = 0; if (b->used) p->bytes += b->size + 64; }
}
static void heap_open(Heap *p, void *at, u32 size) { Blk *b = p->first = p->rover = (Blk *)at; b->size = size - 64; b->used = 0; b->next = 0; }
static u8 *place_in(Heap *p, u32 need, u32 set) {
    Blk *b = p->rover, *from = b; if (!b) return 0; do {
        if (!b->used) {
            while (b->next && !b->next->used) { Blk *o = b->next; if (o == from) from = b; b->size += o->size + 64; b->next = o->next; }
            if (b->size >= need) { if (b->size >= need + 256) { Blk *r = (Blk *)((u8 *)(b + 1) + need); r->size = b->size - need - 64; r->used = 0; r->next = b->next; b->next = r; b->size = need; } b->used = 1; b->SET = set; b->LOST = 0; p->rover = b->next ? b->next : p->first; p->bytes += b->size + 64; return (u8 *)(b + 1); }
        }
        b = b->next ? b->next : p->first;
    } while (b != from);
    p->rover = p->first; return 0;
}
/* The PSP-2000 and later have 4 MB of video memory, 2 of them are normally hidden. Vertices that lie there cost the CPU nothing: read from the main memory, the
   graphics chip's vertices (100,000 and more a picture) make every access of the CPU to the memory wait. Returns the bytes there are. */
extern int sceGeEdramSetSize(int size); extern u32 sctrlHENFindFunction(const char *, const char *, u32); extern int kuKernelCall(void *, void *);
static u32 video_memory(void) {
    static u32 size; if (size) return size; size = sceGeEdramGetSize(); u32 was = size; int r = sceGeEdramSetSize(0x400000), k = 0;
    if (sceGeEdramGetSize() < 0x400000) { u32 f = sctrlHENFindFunction("sceGE_Manager", "sceGe_driver", 0x5BAA5439), a[14] = {0x400000}; if (f) k = kuKernelCall((void *)f, a); say("video memory: driver function %08x, call %x, result %x\n", (unsigned)f, k, (unsigned)a[12]); }
    size = sceGeEdramGetSize(); volatile u32 *lo = (volatile u32 *)0x44180000, *hi = (volatile u32 *)0x44380000; int ok = 0;
    if (size >= 0x400000) { u32 o = *lo; *lo = 0x12345678; *hi = 0x9abcdef0; ok = *lo == 0x12345678 && *hi == 0x9abcdef0; *lo = o; }
    say("video memory: %x before, set %x, now %x, upper half %s\n", (unsigned)was, (unsigned)r, (unsigned)size, ok ? "usable" : "NOT usable"); if (!ok) size = 0x200000; return size;
}
#define VRAM_USED (6 * FB_SIZE)                                /* five pictures and the depth buffer */
static u8 *place_vram(u32 need, u32 set) {                     /* the video memory first; when it is full, sets not seen for 90 pictures leave it, looked for at most every 30th picture */
    need = (need + 63) & ~63u; Heap *p = &in_vram; if (!p->first) heap_open(p, (void *)(0x04000000 + VRAM_USED), (vpool ? vpool - 0x04000000 : video_memory()) - VRAM_USED);
    if (p->full_at && frame_no - p->full_at < 30) return 0;
    u8 *v = place_in(p, need, set); if (v) return v; sweep(p, 90); if ((v = place_in(p, need, set))) return v; p->full_at = frame_no; return 0;
}
/* The volatile 4 MB at 08400000: every program may have them, but the PSP's own dialogs (savegames) and our walk map need them too. So they are only taken when the other places are
   full, and given back when asked for: the sets in them are forgotten and made again. */
static volatile int vol_on, vol_wanted, unsent; static void *vol_at; static u32 n_vol_given;       /* unsent: a picture is being made, the graphics chip has not got it yet */
extern int sceKernelVolatileMemTryLock(int, void **, int *), sceKernelVolatileMemUnlock(int);
static int vol_take(void) {
    static u32 tried; if (vol_on) return 1; if (vol_wanted || (tried && frame_no - tried < 60)) return 0; tried = frame_no | 1; void *m = 0; int n = 0; if (sceKernelVolatileMemTryLock(0, &m, &n) < 0) return 0;
    if (!m || n < 0x100000) { sceKernelVolatileMemUnlock(0); return 0; } vol_at = m; heap_open(&in_vol, m, n); in_vol.full_at = 0; in_vol.bytes = 0; vol_on = 1; say("kept vertices: %u KB more at %08x, picture %u\n", (unsigned)n >> 10, (unsigned)(u32)m, (unsigned)frame_no); return 1;
}
static u8 *place(u32 need, u32 set) {
    u8 *v = place_vram(need, set); if (v) { cache_n += need; return v; }
    need = (need + 63) & ~63u; if (!in_ram.first) heap_open(&in_ram, cache, cache_bytes); if (in_ram.full_at == frame_no) return 0;
    for (int pass = 0; pass < 3; pass++) {
        if (pass) { sweep(&in_ram, pass == 1 ? 120 : 40); in_ram.rover = in_ram.first; } if ((v = place_in(&in_ram, need, set))) { cache_n += need; return v; }
        if (cache_bytes < CACHE_BYTES && vol_take()) { if (pass) { sweep(&in_vol, pass == 1 ? 120 : 40); in_vol.rover = in_vol.first; } if ((v = place_in(&in_vol, need, set))) { cache_n += need; return v; } }
    }
    in_ram.full_at = frame_no; return 0;
}
/* a set that lies in the main memory and is looked at the long way: move it if there is room by now. Its old block is freed three pictures later (LOST). */
static void move_up(Kept *k, u32 set, u32 bytes) { if (IS_VRAM(k->v)) return; u8 *to = place_vram(bytes, set); if (to) { memcpy(to, k->v, bytes); k->v = to; n_moved++; } }
static u32 whole(const u8 *p, u32 bytes) { u32 h = 0; if (!p) return 0; const u32 *q = (const u32 *)((u32)p & ~3u), *e = q + bytes / 4; for (; q + 3 < e; q += 4) h = (h ^ q[0] ^ q[1] << 7 ^ q[2] << 13 ^ q[3] << 19) * 0x01000193 + q[1]; for (; q < e; q++) h = (h ^ *q) * 0x01000193; return h; }
static u32 pick(const u8 *p, u32 bytes) { u32 h = 0; if (!p || !bytes) return 0; bytes &= ~3u; for (int k = 0; k < 4; k++) h = (h ^ *(u32 *)((((u32)p + (u32)((u64)bytes * k / 4)) & ~3u))) * 0x01000193; return h; }
typedef struct { const u8 *pc, *pt, *pr, *pn; int ct, cn, tt, tn, rt, rn, nt, nn, cs, ts, rs, ns, lit, sh, size, type; int small; } Src;
/* Alpha of the vertices matters only for the alpha test and for mixing by it. Without: 12 bytes instead of 16, colours in 16 bits. */
static inline int alpha_used(const u32 *s) { return (s[2] & 1) || (s[4] >> 4 & 3) == 0; }
static void build_small(const Src *q, u32 n, u16 *o) {
    const u8 *pr = q->pr; const u16 *pc = (u16 *)q->pc; const u8 *pt = q->pt; int cs = q->cs / 2;
    for (u32 i = 0; i < n; i++, o += 6, pc += cs, pt += q->ts, pr += q->rs) {
        if (q->tn && q->tt == 2) { o[0] = ((u16 *)pt)[0] ^ 0x8000; o[1] = ((u16 *)pt)[1] ^ 0x8000; } else if (q->tn && q->tt == 4) { o[0] = (int)(((float *)pt)[0] * 4096) ^ 0x8000; o[1] = (int)(((float *)pt)[1] * 4096) ^ 0x8000; } else o[0] = o[1] = 0x8000;
        o[2] = q->rn ? pr[0] >> 3 | pr[1] >> 2 << 5 | pr[2] >> 3 << 11 : 0xffff; o[3] = pc[0]; o[4] = pc[1]; o[5] = pc[2];
    }
}
static void build(const Src *q, u32 n, u8 *o) {
    if (q->small) { st_new += n; build_small(q, n, (u16 *)o); return; }
    st_new += n;
    const u8 *pc = q->pc, *pt = q->pt, *pr = q->pr, *pn = q->pn; int tt = q->tt, tn = q->tn, rt = q->rt, rn = q->rn, nt = q->nt, lit = q->lit, sh = q->sh;
    for (u32 i = 0; i < n; i++, o += q->size, pc += q->cs, pt += q->ts, pr += q->rs, pn += q->ns) {
        if (tn && tt == 2) { ((u16 *)o)[0] = ((u16 *)pt)[0] ^ 0x8000; ((u16 *)o)[1] = ((u16 *)pt)[1] ^ 0x8000; } else if (tn && tt == 4) { ((u16 *)o)[0] = (int)(((float *)pt)[0] * 4096) ^ 0x8000; ((u16 *)o)[1] = (int)(((float *)pt)[1] * 4096) ^ 0x8000; } else *(u32 *)o = 0x80008000;
        if (!rn) ((u32 *)o)[1] = 0xffffffff; else if (rt == 1 || rn == 1) ((u32 *)o)[1] = pr[0] | pr[1] << 8 | pr[2] << 16 | (u32)pr[3] << 24;
        else { u32 w = 0; for (int k = 0; k < 4; k++) { int z = ((float *)pr)[k] * 255; w |= (u32)(z < 0 ? 0 : z > 255 ? 255 : z) << k * 8; } ((u32 *)o)[1] = w; }
        u8 *p = o + 8; if (lit) { if (nt == 1) { p[0] = pn[0]; p[1] = pn[1]; p[2] = pn[2]; } else for (int k = 0; k < 3; k++) p[k] = (s8)(((float *)pn)[k] * 100); p[3] = 0; p += 4; }
        if (sh) { ((s16 *)p)[0] = ((s16 *)pc)[0]; ((s16 *)p)[1] = ((s16 *)pc)[1]; ((s16 *)p)[2] = ((s16 *)pc)[2]; } else { ((u32 *)p)[0] = ((u32 *)pc)[0]; ((u32 *)p)[1] = ((u32 *)pc)[1]; ((u32 *)p)[2] = ((u32 *)pc)[2]; }
    }
}
/* Two bones per point: result = B * weight + A * (1 - weight). A is the whole part of w, B its lowest bits (29 + 4 * slot), the weight
   the 4th texture value (VU1 program 1369). The vector unit holds bone B in M000, bone A in M100. */
#define BONE(m, p) asm volatile("ulv.q C" #m "00, 0(%0)\n ulv.q C" #m "10, 16(%0)\n ulv.q C" #m "20, 32(%0)\n ulv.q C" #m "30, 48(%0)" : : "r"(p) : "memory")
static void skin(const Src *q, u32 n, u8 *o, u32 ob, const u32 *list) {
    const u16 *slot = (u16 *)(list + 16); u32 **bone = *(u32 ***)(ob + 132), nb = list[6], la = ~0u, lb = ~0u; const u8 *pt = q->pt, *pn = q->pn; const float *pc = (float *)q->pc; st_skin += n;
    for (u32 i = 0; i < n; i++, o += 24, pc += 4, pt += q->ts, pn += q->ns) {
        u32 b = ((((u32 *)pc)[3] & 0x3ff) - 29) >> 2, a = (u32)((int)pc[3] - 29) >> 2; if (a >= nb) a = 0; if (b >= nb) b = 0;
        float w = q->tn == 4 ? (q->tt == 2 ? ((s16 *)pt)[3] * (1 / 4096.0f) : ((float *)pt)[3]) : 1;
        if (b != lb) { lb = b; BONE(0, bone[slot[b]] + 12); }
        asm volatile("ulv.q C200, 0(%0)\n vone.s S203\n vtfm4.q C210, E000, C200" : : "r"(pc) : "memory");
        if (w != 1) { if (a != la) { la = a; BONE(1, bone[slot[a]] + 12); }
            asm volatile("mtv %0, S220\n vocp.s S221, S220\n vtfm4.q C230, E100, C200\n vscl.t C210, C210, S220\n vscl.t C230, C230, S221\n vadd.t C210, C210, C230" : : "r"(w)); }
        asm volatile("sv.s S210, 12(%0)\n sv.s S211, 16(%0)\n sv.s S212, 20(%0)" : : "r"(o) : "memory");
        if (q->tt == 2) { ((u16 *)o)[0] = ((u16 *)pt)[0] ^ 0x8000; ((u16 *)o)[1] = ((u16 *)pt)[1] ^ 0x8000; } else { ((u16 *)o)[0] = (int)(((float *)pt)[0] * 4096) ^ 0x8000; ((u16 *)o)[1] = (int)(((float *)pt)[1] * 4096) ^ 0x8000; }
        ((u32 *)o)[1] = 0xffffffff;
        if (q->nn) { u32 v = pn[0] | pn[1] << 8 | pn[2] << 16; asm volatile("mtv %0, S200\n vc2i.s C220, S200\n vi2f.q C220, C220, 24" : : "r"(v));
            if (w >= 0.5f) asm volatile("vtfm3.t C230, E000, C220"); else asm volatile("vtfm3.t C230, E100, C220");
            asm volatile("vzero.s S233\n vf2in.q C230, C230, 24\n vi2c.q S200, C230\n sv.s S200, 8(%0)" : : "r"(o) : "memory"); }
        else ((u32 *)o)[2] = 0x7f0000;
    }
}
/* Skinned sets repeat a point for every triangle that uses it. Each different point is kept once, packed and sorted by its bones; an index
   list puts the triangles together again. */
typedef struct { u32 pc, pt, pn, n, sig, list, nu; SkinV *v; u16 *ix; } Skinned;
#define NSKIN 256
static Skinned *skins; static u32 n_skins;
static int by_bones(const void *p, const void *q) { const SkinV *a = p, *b = q; u32 x = a->b << 16 | a->a, y = b->b << 16 | b->a; return x < y ? -1 : x > y ? 1 : (int)a->pad - (int)b->pad; }
static Skinned *skin_set(const Src *q, u32 n, const u32 *list) {
    if (!skins || n > 16000) return 0; u32 sig = pick(q->pc, 16 * n) + pick(q->pt, q->ts * n) * 3 + pick(q->pn, q->ns * n) * 7, h = ((u32)q->pc >> 4 ^ (u32)q->pt >> 7 ^ n) % NSKIN; Skinned *k = 0;
    for (int t = 0; t < 8; t++, h = (h + 1) % NSKIN) { Skinned *e = skins + h; if (!e->v) { k = e; break; } if (e->pc == (u32)q->pc && e->pt == (u32)q->pt && e->pn == (u32)q->pn && e->n == n && e->list == (u32)list) { if (e->sig == sig) return e; k = e; break; } }
    if (!k) return 0;
    u32 room = n * sizeof(SkinV) + 16, nb = list[6]; SkinV *v = gx_alloc(room); u16 *hash = gx_alloc(4096 * 2 + n * 2 + n * 2 + n * 2), *next = hash + 4096, *of = next + n, *place = of + n; if (!v || !hash) { gx_free(v); gx_free(hash); return 0; }
    memset(hash, 0xff, 4096 * 2); u32 nu = 0; const u8 *pt = q->pt, *pn = q->pn; const float *pc = (float *)q->pc;
    for (u32 i = 0; i < n; i++, pc += 4, pt += q->ts, pn += q->ns) {
        SkinV z; memset(&z, 0, sizeof z); z.x = pc[0]; z.y = pc[1]; z.z = pc[2]; u32 b = ((((u32 *)pc)[3] & 0x3ff) - 29) >> 2, a = (u32)((int)pc[3] - 29) >> 2; if (a >= nb) a = 0; if (b >= nb) b = 0;
        z.w = q->tn == 4 ? (q->tt == 2 ? ((s16 *)pt)[3] * (1 / 4096.0f) : ((float *)pt)[3]) : 1; z.b = b; z.a = z.w == 1 ? b : a;
        if (q->tt == 2) z.uv = *(u32 *)pt ^ 0x80008000; else z.uv = (((int)(((float *)pt)[0] * 4096) & 0xffff) | (u32)(int)(((float *)pt)[1] * 4096) << 16) ^ 0x80008000;
        z.normal = q->nn ? pn[0] | pn[1] << 8 | pn[2] << 16 : 0x1000000;
        const u32 *w = (u32 *)&z; u32 g = 0; for (int j = 0; j < 7; j++) g = (g ^ w[j]) * 0x01000193; g = (g ^ g >> 15) & 4095; u32 e = hash[g]; while (e != 0xffff && memcmp(v + e, &z, 28)) e = next[e];
        if (e == 0xffff) { e = nu++; z.pad = e; v[e] = z; next[e] = hash[g]; hash[g] = e; } of[i] = e;
    }
    qsort(v, nu, sizeof *v, by_bones); for (u32 i = 0; i < nu; i++) place[v[i].pad] = i;
    u32 need = ((nu * sizeof(SkinV) + 15) & ~15u) + ((n * 2 + 15) & ~15u); if (skin_n + need > SKIN_BYTES) { cache_full = 1; gx_free(v); gx_free(hash); return 0; }
    *k = (Skinned){(u32)q->pc, (u32)q->pt, (u32)q->pn, n, sig, (u32)list, nu, (SkinV *)(cache + cache_bytes + skin_n), 0}; k->ix = (u16 *)((u8 *)k->v + ((nu * sizeof(SkinV) + 15) & ~15u)); skin_n += need;
    memcpy(k->v, v, nu * sizeof *v); for (u32 i = 0; i < n; i++) k->ix[i] = place[of[i]]; if (me_on) sceKernelDcacheWritebackRange((void *)((u32)k->v & ~63u), (need + 127) & ~63u); gx_free(v); gx_free(hash);
    if (n_skins++ < 6) say("skinned set: %u points, %u different, %u bones\n", (unsigned)n, (unsigned)nu, (unsigned)nb); return k;
}
/* The points of a skinned set are computed by the Media Engine (skin_points in me.c), the main CPU only copies the bones into the record: they change with the next pose.
   noskin.txt: the main CPU does it. */
static int skin_record(const Skinned *k, u8 *o, u32 ob, const u32 *list) {
    static int off = -1; if (off < 0) { SceUID f = test_open("noskin.txt"); off = f >= 0; if (f >= 0) sceIoClose(f); } if (off || ((u32)o & 63)) return 0;
    const u16 *slot = (u16 *)(list + 16); u32 **bone = *(u32 ***)(ob + 132), nb = list[6]; if (nb > 128) return 0; u32 *p = record(R_SKIN, W_SKIN + nb * 16, 0); if (!p) return 0;
    p[1] = (u32)o; p[2] = (u32)k->v; p[3] = k->nu; p += W_SKIN; for (u32 i = 0; i < nb; i++, p += 16) memcpy(p, bone[slot[i]] + 12, 64); st_skin += k->nu; return 1;
}
static void skin_packed(const Skinned *k, u8 *o, u32 ob, const u32 *list) {
    const u16 *slot = (u16 *)(list + 16); u32 **bone = *(u32 ***)(ob + 132), la = ~0u, lb = ~0u; const SkinV *v = k->v, *e = v + k->nu; st_skin += k->nu;
    for (; v != e; v++, o += 24) {
        if (v->b != lb) { lb = v->b; BONE(0, bone[slot[lb]] + 12); } u32 al = v->a; asm volatile("lv.q C200, 0(%0)\n vmov.s S220, S203\n vone.s S203\n vtfm4.q C210, E000, C200" : : "r"(v) : "memory");
        if (al != v->b || v->w != 1) { if (al != la) { la = al; BONE(1, bone[slot[al]] + 12); } asm volatile("vocp.s S221, S220\n vtfm4.q C230, E100, C200\n vscl.t C210, C210, S220\n vscl.t C230, C230, S221\n vadd.t C210, C210, C230"); }
        ((u32 *)o)[0] = v->uv; ((u32 *)o)[1] = 0xffffffff; asm volatile("sv.s S210, 12(%0)\n sv.s S211, 16(%0)\n sv.s S212, 20(%0)" : : "r"(o) : "memory");
        if (v->normal >> 24) { ((u32 *)o)[2] = 0x7f0000; continue; }
        asm volatile("mtv %0, S200\n vc2i.s C220, S200\n vi2f.q C220, C220, 24" : : "r"(v->normal)); if (v->w >= 0.5f) asm volatile("vtfm3.t C230, E000, C220"); else asm volatile("vtfm3.t C230, E100, C220");
        asm volatile("vzero.s S233\n vf2in.q C230, C230, 24\n vi2c.q S200, C230\n sv.s S200, 8(%0)" : : "r"(o) : "memory");
    }
}
#ifdef DRAWLOG                                                 /* make DRAWLOG=1: visits of nodes and draws -> tree.raw, tools/analysis/draws.py */
typedef struct { u32 pc, pr, n, prim, fixed, state, node, pad; float m[16]; } DrawLog; static DrawLog *dl; static u32 dl_n, dl_pic; Visit *vl; u32 vl_n, vl_now;
extern int sceKernelVolatileMemTryLock(int, void **, int *);
static void draw_log_room(void) { static int tried; int n = 0; void *p = 0; if (tried++ || sceKernelVolatileMemTryLock(0, &p, &n) < 0 || !p) return; vl = p; dl = (DrawLog *)(vl + 6144); }   /* the 4 MB beside the game's memory: there is no room elsewhere; only in a match, the dialog of the savegames needs it too */
static void draw_log(u32 pc, u32 pr, u32 n, u32 prim, u32 ra) { if (!dl || dl_n >= 2048) return; DrawLog *d = dl + dl_n++; u32 h = 0; for (int i = 0; i < 18; i++) h = (h ^ state[i]) * 0x01000193; *d = (DrawLog){pc, pr, n, prim, fixed_set, h, ra, vl_now}; memcpy(d->m, model, 64); }
/* tree.raw: two pictures one after the other out of 25, 12 in all: number of visits, visits, number of draws, draws */
extern u32 orig_addr(u32 a);
static void shape_kinds(void) {                                /* once: which kinds of materials and geometry do the shapes have? */
    static struct { u32 a, b, l, n; } k[96]; u32 nk = 0;
    for (u32 i = 0; i < vl_n; i++) { u32 a = orig_addr(vl[i].fn); if (a != 0x3cabc0 && a != 0x3cbf40) continue; const u32 *t = *(u32 **)(vl[i].vis + 24); u32 m = *(u32 *)(vl[i].node + 56), g = *(u32 *)(vl[i].node + 52);
        u32 x = m ? orig_addr(t[*(u16 *)(m + 6)] - D) : 0, y = g ? orig_addr(t[*(u16 *)(g + 6)] - D) : 0, l = (a != 0x3cabc0) << 4 | (y == 0x3cc9f0 && *(u32 *)(g + 48) != 0), j = 0; while (j < nk && !(k[j].a == x && k[j].b == y && k[j].l == l)) j++; if (j == 96) continue; if (j == nk) { k[nk].a = x; k[nk].b = y; k[nk].l = l; k[nk++].n = 0; } k[j].n++; }
    for (u32 j = 0; j < nk; j++) say("shape kind: material %06x geometry %06x list/bones %02x: %u\n", (unsigned)k[j].a, (unsigned)k[j].b, (unsigned)k[j].l, (unsigned)k[j].n);
}
static void draw_log_end(void) {
    if (!vl && n_draw > 300) draw_log_room();
    if (dl_n > 300 && dl_pic % 60 == 1) shape_kinds();
    if (dl_n > 300 && dl_pic < 300) { if (dl_pic % 25 < 2) { static SceUID o = -1; if (o < 0) { extern char home[]; char s[160]; snprintf(s, sizeof s, "%s/tree.raw", home); o = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); }
        sceIoWrite(o, &vl_n, 4); sceIoWrite(o, vl, vl_n * sizeof *vl); sceIoWrite(o, &dl_n, 4); sceIoWrite(o, dl, dl_n * sizeof *dl); if (dl_pic == 276) { sceIoClose(o); say("tree log written\n"); } } dl_pic++; }
    dl_n = vl_n = vl_now = 0;
}
#endif
/* The shapes nearly everything consists of: material 3cddb0 with geometry 3cd0d8, marked as fixed by the game. The way through the game's
   functions ends in the same vertices and the same state every time; it is taken once, its result kept (Geo, Strip) and looked at
   again every 32nd picture. Sets of quads (geometry 3ccf10) are the same thing with a list of indices (noquads.txt: the long way). */
typedef struct { u32 key[8], lit; u16 count, first; float edge; u32 made; float scale[3]; u32 pad; } Geo;       /* 64 bytes; edge: the largest triangle */
#define NGEO 2048
#define NLOOK 8                                                 /* places a geometry can have in the table */
#define NSTRIP 3072
static Geo *geos; static Strip *strips; static u32 n_strips, n_fastdraw, n_slowgeo; int quads_off; static int rec_n = -1; static Strip rec[16]; static float rec_scale[3];
static void geo_clear(void) { if (geos) memset(geos, 0, NGEO * sizeof *geos); n_strips = 0; }
/* No room for more strips: records of this picture point at the ones there, so nothing may move before the next picture begins (before that was seen, land and sky had holes for
   one picture). Then what is still in use moves together, the rest is dropped. */
static int geo_full; static u32 n_packs;
static void land_moved(void);
static void geo_pack(void) {
    u16 *at = (u16 *)(strips + NSTRIP); memset(at, 0, NSTRIP * sizeof *at); u32 to = 0; geo_full = 0; n_packs++; FLE('G', n_strips);
    for (u32 i = 0; i < NGEO; i++) { Geo *k = geos + i; if (!k->key[0]) continue; if (!k->count || frame_no - k->made > 32) memset(k, 0, sizeof *k); else at[k->first] = i + 1; }
    for (u32 f = 0; f < NSTRIP; f++) if (at[f]) { Geo *k = geos + at[f] - 1; if (to != f) memmove(strips + to, strips + f, k->count * sizeof *strips); k->first = to; to += k->count; }
    n_strips = to; if (to > NSTRIP * 7 / 8) geo_clear(); land_moved(); sceKernelDcacheWritebackRange(strips, NSTRIP * sizeof *strips);
}
/* Somebody else needs the volatile memory: wait until no picture is being made or drawn, forget what lies there, unlock. Until vol_back() it is not taken again. */
void vol_give(void) {
    vol_wanted++; if (!vol_on) return; u32 t = sceKernelGetSystemTimeLow(); int late = 0;
    for (;;) {
        int k = sceKernelSuspendDispatchThread(); late = sceKernelGetSystemTimeLow() - t > 1000000;
        if ((!unsent && drawn == sent) || late) break; sceKernelResumeDispatchThread(k); sceKernelDelayThread(1000); continue;
    }
    u32 lo = (u32)in_vol.first, n = 0; for (u32 i = 0; i < NKEPT; i++) if ((u32)kept[i].v - lo < 0x400000) { kept[i].v = 0; n++; }
    geo_clear(); land_moved(); sceKernelDcacheWritebackRange(strips, NSTRIP * sizeof *strips); in_vol.first = in_vol.rover = 0; vol_on = 0; n_vol_given++; sceKernelResumeDispatchThread(1);
    sceKernelVolatileMemUnlock(0); say("volatile memory given back: %u sets forgotten, waited %u us%s\n", (unsigned)n, (unsigned)(sceKernelGetSystemTimeLow() - t), late ? ", in the middle of a picture" : "");
}
void vol_back(void) { if (vol_wanted > 0) vol_wanted--; }
static void rec_add(const Kept *k, u32 type, float sx, float sy, float sz, int quad) {
    if (rec_n >= 16 || k->changes > 3 || (quad && (!quads_made || k->n > 8192))) { rec_n = 17; return; } Strip *b = rec + rec_n++; b->v = k->v; b->n = quad ? GU_TRIANGLES << 16 | k->n / 4 * 6 : GU_TRIANGLE_STRIP << 16 | k->n; b->type = quad ? type | GU_INDEX_16BIT : type; b->index = quad ? (u32)same : 0; rec_scale[0] = sx; rec_scale[1] = sy; rec_scale[2] = sz;
    for (int i = 0; i < 3; i++) { b->c[i] = (k->lo[i] + k->hi[i]) * 0.5f; b->e[i] = k->hi[i] - b->c[i]; } b->c[3] = k->tab ? 2 : 1; b->e[3] = k->edge;
}
extern u32 node_call(u32 a, u32 b, u32 fn), node_call3(u32 a, u32 b, u32 c, u32 fn), hot_addr(u32 a);
#define W32(a, o) (*(u32 *)((a) + (o)))
#define B8(a, o) (*(u8 *)((a) + (o)))
u32 n_shape(u32 vis, u32 shape) {                              /* 3cabc0(visitor, shape) */
    static u32 h_mat, h_geo, h_quad; if (!h_mat) { h_mat = hot_addr(0x3cddb0); h_geo = hot_addr(0x3cd0d8); h_quad = hot_addr(0x3ccf10); }
    const u32 *tbl = *(u32 **)(vis + 24); u32 m = W32(shape, 56), g; G32(0x6f6d00) = 0;
    if ((B8(shape, 11) & 16) || *(u8 *)(0x806ecc + D)) B8(vis, 7) |= 16; else B8(vis, 7) &= ~16;       /* the original also switches it in the GS */
    if (m) {
        u32 h = tbl[*(u16 *)(m + 6)], tl = h == h_mat ? W32(m, 32) : 0, tx = tl && W32(tl, 24) ? W32(tl, 64) : 0;
        if (tl && *(s16 *)(m + 228) == *(u16 *)(W32(m, 28) + 28) && !(tx && W32(tx, 20))) { if (tx) W32(m, 220) = 147; state = (const u32 *)(m + 128); } else node_call(vis, m, h);
    }
    if (!(g = W32(shape, 52))) return 0; u32 h = tbl[*(u16 *)(g + 6)]; if ((h != h_geo && (h != h_quad || quads_off)) || !(B8(g, 11) & 1) || W32(vis - 4, 132) || !geos || !in_frame || !state) { node_call(vis, g, h); return 0; }
    u32 i = (g >> 4 ^ g >> 12) & (NGEO - 1), lit = (state[6] & 2) | alpha_used(state), *w = (u32 *)g; Geo *k = 0; for (int t = 0; t < NLOOK; t++, i = (i + 1) & (NGEO - 1)) { if (geos[i].key[0] == g && geos[i].lit == lit) { k = geos + i; break; } if (!k && !geos[i].key[0]) k = geos + i; }
    if (!k) k = geos + ((i - 1) & (NGEO - 1));
    const u32 key[8] = {g, w[16], w[17], w[18], w[19], w[20], w[21], h == h_geo ? w[23] : ~0u}; u32 d = k->lit ^ lit; for (int a = 0; a < 8; a++) d |= key[a] ^ k->key[a];
    if (d || !k->count || (!((frame_no + i) & 31) && k->made != frame_no) || frame_no - k->made > 32) {
        n_slowgeo++; rec_n = 0; node_call(vis, g, h); int n = rec_n; rec_n = -1; if (n != (h == h_geo ? (int)w[21] : 1) || !n || n > 16) { if (!d) k->count = 0; return 0; }
        u32 first = !d && k->count == n ? k->first : n_strips; if (first == n_strips) { if (n_strips + n > NSTRIP) { geo_full = 1; if (!d) k->count = 0; return 0; } n_strips = first + n; }
        memcpy(k->key, key, 32); k->lit = lit; k->count = n; k->first = first; k->made = frame_no; k->pad = (rec[0].type & GU_NORMAL_8BIT) != 0; memcpy(k->scale, rec_scale, 12); k->edge = 0; for (int a = 0; a < n; a++) if (rec[a].e[3] > k->edge) k->edge = rec[a].e[3];
        if (memcmp(strips + first, rec, n * sizeof *rec)) { memcpy(strips + first, rec, n * sizeof *rec); if (me_on) { sceKernelDcacheWritebackRange(strips + first, n * sizeof *rec); record(R_FORGET, 1, 0); } FLE('S', first); } return 0;
    }
    n_draw += k->count; n_hit += k->count; n_fastdraw += k->count; if (!head(k->pad, model, k->scale[0], k->scale[1], k->scale[2], G32(0x6f6d00))) return 0;
    const Strip *b = strips + k->first; int from = 0, n = k->count; if (cut_on() && cut_near((const float *)(shape + 20), k->edge)) for (int j = 0; j < n; j++) if (cut_box(b[j].c, b[j].e)) { Strip *o; int c = cut_strip(b + j, k->scale, &o); if (c < 0) continue; put_strips(b + from, j - from); put_strips(o, c); from = j + 1; }
    put_strips(b + from, n - from);
    return 0;
}
/* 3cba10(visitor, node): the lights of the scene, 145 in a map, each at the end of a chain of matrices. The original multiplies all the chains out in every
   picture and leaves the result in each light (+48). Only about 30 are ever asked for (3cd238 with the mark 189 of the visitor), so the camera and
   the map are noted here, and the chain is worked out when a light shines for the first time in a picture. nolights.txt: all at once, as in the original. */
static inline u32 map_after(u32 n) { u32 r = W32(n, 12), p; if (r) { while (W32(r, 8)) r = W32(r, 8); return r; } p = W32(n, 4); while (n == W32(p, 12)) { n = p; p = W32(p, 4); } return W32(n, 12) != p ? p : n; }
#define NLT 512
int lights_all; static u32 n_lights_in, n_lights_out, lt_node, lt_call; static float lt_view[16]; static struct { u32 light, key, call; } lt[NLT];
static u32 lt_slot(u32 l) { u32 h = (l >> 4 ^ l >> 13) & (NLT - 1); while (lt[h].light && lt[h].light != l) h = (h + 1) & (NLT - 1); return h; }
static void light_store(u32 l, u32 x) {                        /* matrix of the light (map entry x) into camera space */
    static u32 h_chain; if (!h_chain) h_chain = hot_addr(0x472508); u32 at = x; node_call(lt_node, (u32)&at, h_chain); const float *m = (const float *)(x + 36), *v = lt_view; float *o = (float *)(l + 48); n_lights_out++;
    for (int a = 0; a < 4; a++) for (int k = 0; k < 4; k++) o[a * 4 + k] = m[a * 3] * v[k] + m[a * 3 + 1] * v[4 + k] + m[a * 3 + 2] * v[8 + k] + (a == 3 ? v[12 + k] : 0);
}
u32 n_lights(u32 s, u32 node) {
    static u32 h_light, seen_node, seen_n, seen_head, seen_pic, plain; if (!h_light) h_light = hot_addr(0x3cd238);
    u32 n = W32(node, 28), head = W32(node, 24), x; if (!n) return 0; const u32 *tbl = *(u32 **)(s + 28); memcpy(lt_view, (void *)node_call(s, 0, W32(W32(s, 0), 60)), 64); lt_node = node; lt_call++; n_lights_in += n;
    if (node != seen_node || n != seen_n || head != seen_head || frame_no - seen_pic > 15) {
        seen_node = node; seen_n = n; seen_head = head; seen_pic = frame_no; plain = !lights_all && n < NLT * 3 / 4; if (plain) memset(lt, 0, sizeof lt); x = W32(head, 8);
        for (u32 i = 0; i < n && plain; i++) { u32 l = W32(x, 20); if (tbl[*(u16 *)(l + 6)] != h_light || !B8(l, 148)) plain = 0; else { u32 h = lt_slot(l); lt[h].light = l; lt[h].key = W32(x, 16); } if (i + 1 < n) x = map_after(x); }
        if (!plain) memset(lt, 0, sizeof lt);
    }
    if (!plain) {
        float v[16] __attribute__((aligned(16))), o[16] __attribute__((aligned(16))); memcpy(v, lt_view, 64); B8(s, 188) = 1; *(u16 *)(s + 186) = 0; B8(s, 189) = 0; x = W32(head, 8);
        for (u32 i = 0; i < n; i++) {
            u32 at = x, l = W32(x, 20); node_call(node, (u32)&at, hot_addr(0x472508)); const float *m = (const float *)(x + 36); n_lights_out++;
            for (int a = 0; a < 4; a++) for (int k = 0; k < 4; k++) o[a * 4 + k] = m[a * 3] * v[k] + m[a * 3 + 1] * v[4 + k] + m[a * 3 + 2] * v[8 + k] + (a == 3 ? v[12 + k] : 0);
            node_call(s, (u32)o, W32(W32(s, 0), 64)); node_call(s + 4, l, tbl[*(u16 *)(l + 6)]); if (i + 1 < n) x = map_after(x);
        }
        node_call(s, (u32)v, W32(W32(s, 0), 64));
    }
    B8(s, 189) = 0; B8(s, 188) = 0; return 0;
}
u32 n_light(u32 vis, u32 l) {                                  /* 3cd238: a light; with the mark 188 it notes its matrix, with 189 too it shines */
    static u32 h_set; if (!h_set) h_set = hot_addr(0x3d4890); u32 s = vis ? vis - 4 : 0; if (!B8(s, 188)) return 0; const float *d = (const float *)(l + 160), *m = (const float *)(l + 48); float o[4] __attribute__((aligned(16)));
    if (B8(l, 148)) {
        if (!B8(s, 189)) { memcpy((void *)(l + 48), (void *)node_call(s, 0, W32(W32(s, 0), 60)), 64); return 0; }
        u32 h = lt_slot(l); if (lt[h].light && lt[h].call != lt_call) {     /* not yet worked out: its entry in the map, ordered by key and light */
            u32 e = W32(lt_node, 24), t = W32(e, 4), key = lt[h].key; lt[h].call = lt_call; while (t) { u32 k = W32(t, 16), a = W32(t, 20); if (k == key && a == l) break; t = k < key || (k == key && a < l) ? W32(t, 12) : W32(t, 8); } if (t) light_store(l, t); }
        for (int k = 0; k < 3; k++) o[k] = d[0] * m[k] + d[1] * m[4 + k] + d[2] * m[8 + k];
    } else for (int k = 0; k < 3; k++) o[k] = d[k];
    float q = -1 / sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]); for (int k = 0; k < 3; k++) o[k] *= q; o[3] = 0; node_call3((u32)o, l + 124, l + 136, h_set); return 0;
}
/* 3cbeb0(visitor, group): the finished list of the picture: matrices, lights and shapes in the order they are drawn. Shapes that follow each other and
   whose geometry is known go to the Media Engine as one record (R_RUN), three words each; it culls them and writes the commands. The order stays as it
   was. Every shape still goes the long way each 32nd picture (n_shape), which looks for changes. norun.txt: off. */
#define NRUN 256
static u32 run[NRUN][3], run_n, run_strips, run_lit, n_runs, n_run_shapes, n_run_not; static float run_scale[3], run_edge; int run_off;       /* copies: the place in the table of a shape (Geo) can go to another one at any time */
static struct { u32 a, pic, list; const u32 *state; } mats[512];
static void run_end(void) {
    if (!run_n) return; u32 n = run_n, *p = record(R_RUN, W_RUN + n * 3, 24 + n * 2 + run_strips * O_DRAW); run_n = 0; if (!p) { run_strips = 0; return; }
    float *f = (float *)p; p[1] = light_of(run_lit); p[2] = n; for (int i = 0; i < 3; i++) f[3 + i] = run_scale[i]; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) f[6 + i * 3 + k] = model[i * 4 + k]; memcpy(p + W_RUN, run, n * 12);
    n_draw += run_strips; n_hit += run_strips; n_fastdraw += run_strips; n_runs++; n_run_shapes += n; run_strips = 0; same_matrix = 0;
}
static inline void run_one(u32 list, const Strip *b, int n) { if (!n) return; if (run_n == NRUN) run_end(); u32 *e = run[run_n++]; e[0] = list; e[1] = (u32)b; e[2] = n; run_strips += n; }
static void run_put(u32 list, const Strip *b, int n, const float *ball) {      /* run_scale, run_edge and run_lit are those of the shape */
    if (!cut_on() || !cut_near(ball, run_edge)) { run_one(list, b, n); return; } int from = 0;
    for (int i = 0; i < n; i++) if (cut_box(b[i].c, b[i].e)) { Strip *o; int k = cut_strip(b + i, run_scale, &o); if (k < 0) continue; run_one(list, b + from, i - from); run_one(list, o, k); from = i + 1; }
    run_one(list, b + from, n - from);
}
#ifdef DRAWTIME
static u32 slow_why[8];
#define SLOW(i) (slow_why[i]++, 0)
#else
#define SLOW(i) 0
#endif
static int run_add(u32 shape, const u32 *tbl, u32 h_mat, u32 h_geo, u32 h_quad) {
    u32 a = W32(shape, 56), g = W32(shape, 52); if (!a || !g) return 0;
    u32 h = (a >> 4 ^ a >> 13) & 511; if (mats[h].a != a || mats[h].pic != frame_no + 1) {      /* a material: looked at once a picture */
        if (tbl[*(u16 *)(a + 6)] != h_mat) return 0; u32 tl = W32(a, 32), tx = tl && W32(tl, 24) ? W32(tl, 64) : 0; if (!tl || *(s16 *)(a + 228) != *(u16 *)(W32(a, 28) + 28) || (tx && W32(tx, 20))) return 0;
        if (tx) W32(a, 220) = 147; mats[h].a = a; mats[h].pic = frame_no + 1; mats[h].state = (const u32 *)(a + 128); mats[h].list = state_of(mats[h].state); same_matrix = 0;
    }
    const u32 *st = mats[h].state, *w = (const u32 *)g; u32 i = (g >> 4 ^ g >> 12) & (NGEO - 1), lit = (st[6] & 2) | alpha_used(st); const Geo *k = 0; for (int t = 0; t < NLOOK; t++, i = (i + 1) & (NGEO - 1)) if (geos[i].key[0] == g && geos[i].lit == lit) { k = geos + i; break; }
    if (k && DOME(k->scale[0], k->scale[1], k->scale[2], st)) return SLOW(0);
    u32 hg = tbl[*(u16 *)(g + 6)]; if (hg != h_geo && (hg != h_quad || quads_off)) return SLOW(1); if (!(B8(g, 11) & 1)) return SLOW(2); if (!k || !k->count) return SLOW(3); if (!((frame_no + i) & 31)) return SLOW(4); if (frame_no - k->made > 32) return SLOW(5);
    if ((w[16] ^ k->key[1]) | (w[17] ^ k->key[2]) | (w[18] ^ k->key[3]) | (w[19] ^ k->key[4]) | (w[20] ^ k->key[5]) | (w[21] ^ k->key[6]) | ((hg == h_geo ? w[23] : ~0u) ^ k->key[7])) return SLOW(6);
    if (run_n && (run_n == NRUN || run_lit != k->pad || memcmp(run_scale, k->scale, 12))) run_end(); memcpy(run_scale, k->scale, 12); run_edge = k->edge; run_lit = k->pad;
    run_put(mats[h].list, strips + k->first, k->count, (const float *)(shape + 20)); state = st; return 1;
}
/* The land as a table. Its up to 1000 blocks have one matrix and hardly ever change, but each went the whole way in every picture: view, queue, shape, record, about 12 us.
   Now the queue gets one entry for each list of blocks (mark; a map has about three lists); n_direct writes the runs from the table, in the order of scale, light and material. The Media Engine does the rest.
   An 8th of the blocks is compared with the game in every picture, all of them after a crater (land_fresh). A block goes the long way (n_shape) when it is new or changed, and each
   32nd picture like every other shape. noland.txt: off. */
#define NLAND 1280
#define NLISTS 8
void *gx_memory(u32 n);
typedef struct { float c[4], edge; u32 b, strip, made, order; u16 n, gi, mat; u8 lit, ok; } LandItem;
typedef struct { u32 list, first, n, n_in, mark; int sort; } LandList;
static struct { u32 packs, nl, left, used; LandList l[NLISTS]; u16 nm, ns; u32 q[NLAND]; u16 ord[NLAND], in[NLAND]; LandItem it[NLAND]; struct { u32 a, lit, pic, list; } m[64]; float s[256][3]; } *land;
static u32 land_pic;                                    /* the last picture with land in it: a match */
#define FLAT (proj[5] > 3.7f && proj[5] < 3.8f && proj[11] == -1)      /* the camera of texts and displays */
u32 land_fresh, n_land_slow, n_land_pics;
static int land_same(const LandItem *k) {                      /* are the block, its material and its geometry still those of the table? */
    const u32 *w = (const u32 *)W32(k->b, 52); const Geo *g = geos + k->gi; if (!w || g->key[0] != (u32)w || W32(k->b, 56) != land->m[k->mat].a) return 0;
    return !((w[16] ^ g->key[1]) | (w[17] ^ g->key[2]) | (w[18] ^ g->key[3]) | (w[19] ^ g->key[4]) | (w[20] ^ g->key[5]) | (w[21] ^ g->key[6]) | (g->key[7] != ~0u && w[23] != g->key[7]) | !g->count | (g->lit ^ land->m[k->mat].lit));
}
/* The blocks for this picture were picked before it began, geo_pack comes after that: the table has to follow at once. Starting again with the next picture, as it was before, gave one
   picture with the land and the sky drawn from strips that had moved: a flash every 5 to 10 seconds. */
static void land_moved(void) {
    if (!land) return; for (u32 i = 0; i < land->used; i++) { LandItem *k = land->it + i; if (k->ok && !(k->ok = land_same(k))) continue; if (k->ok) k->strip = (u32)(strips + geos[k->gi].first); } land->packs = n_packs;
}
static void land_learn(LandList *l, LandItem *k, const u32 *tbl, u32 h_mat, u32 h_geo, u32 h_quad) {
    u32 a = W32(k->b, 56), g = W32(k->b, 52), i, m = 0, s = 0; k->ok = 0; if (!a || !g || tbl[*(u16 *)(a + 6)] != h_mat || !(B8(g, 11) & 1)) return;
    u32 hg = tbl[*(u16 *)(g + 6)]; if (hg != h_geo && (hg != h_quad || quads_off)) return; const u32 *st = (const u32 *)(a + 128); u32 lit = (st[6] & 2) | alpha_used(st);
    i = (g >> 4 ^ g >> 12) & (NGEO - 1); const Geo *e = 0; for (int t = 0; t < NLOOK; t++, i = (i + 1) & (NGEO - 1)) if (geos[i].key[0] == g && geos[i].lit == lit) { e = geos + i; break; }
    if (!e || !e->count || frame_no - e->made > 32 || DOME(e->scale[0], e->scale[1], e->scale[2], st)) return;
    while (m < land->nm && land->m[m].a != a) m++; if (m == 64) return; if (m == land->nm) land->nm++, land->m[m].a = a, land->m[m].pic = 0; land->m[m].lit = lit;
    while (s < land->ns && memcmp(land->s[s], e->scale, 12)) s++; if (s == 256) return; if (s == land->ns) memcpy(land->s[land->ns++], e->scale, 12);
    k->strip = (u32)(strips + e->first); k->n = e->count; k->gi = i; k->made = e->made; k->edge = e->edge; k->mat = m; k->lit = e->pad; k->ok = 1; u32 o = (u32)k->lit << 24 | s << 8 | m; if (o != k->order) k->order = o, l->sort = 1;
    k->ok = land_same(k);
}
/* visitor, list of blocks, their matrix as sphere and three axes: which are in view? 0: no table, the way without it. Else the block that stands for all (1: none in view) */
u32 land_pick(u32 s, u32 list, const float *m, float k) {
    static int state; if (!state) { SceUID o = test_open("noland.txt"); state = 1; if (o >= 0) { sceIoClose(o); state = -1; } }
    u32 n = W32(list, 24); const u32 *q = (const u32 *)(list + 64); if (state < 0 || run_off || !geos || n < 32 || n > NLAND) return 0;
    if (!land) { if (!(land = gx_memory(sizeof *land))) { state = -1; say("no memory for the table of the land\n"); return 0; } memset(land, 0, sizeof *land); say("table of the land: %u bytes, %u blocks\n", (unsigned)sizeof *land, (unsigned)n); }
    static u32 seen; land_pic = frame_no; if (seen != frame_no) { seen = frame_no; land->left = 0; for (u32 i = 0; i < land->nl; i++) land->l[i].n_in = 0; if (land_fresh) land_fresh--; }
    LandList *l = land->l, *le = l + land->nl; while (l < le && l->list != list) l++;
    if (land->packs != n_packs || land->nm > 60 || land->ns > 250 || (l < le && l->n != n) || (l == le && (land->nl == NLISTS || land->used + n > NLAND))) {        /* start again; what is already picked for this picture stays with the old way: only before the first list */
        if (land->left) return 0; FLE('L', land->packs); land->packs = n_packs; land->nl = land->nm = land->ns = land->used = 0; l = le = land->l; if (n > NLAND) return 0; }
    u32 *lq = land->q + l->first, f;
    if (l == le) { l->list = list; l->first = land->used; l->n = n; l->sort = 1; l->n_in = 0; land->used += n; land->nl++; lq = land->q + l->first; for (u32 i = 0; i < n; i++) lq[i] = 0, land->ord[l->first + i] = l->first + i; } f = l->first;
    if (memcmp(lq, q, n * 4)) for (u32 i = 0; i < n; i++) if (lq[i] != q[i]) { LandItem *e = land->it + f + i; memset(e, 0, sizeof *e); lq[i] = e->b = q[i]; memcpy(e->c, (void *)(q[i] + 20), 16); }
    int all = land_fresh != 0; for (u32 i = all ? 0 : frame_no & 7; i < n; i += all ? 1 : 8) { LandItem *e = land->it + f + i; memcpy(e->c, (void *)(e->b + 20), 16); if (e->ok && !land_same(e)) e->ok = 0; }
    if (l->sort) { l->sort = 0; u16 *ord = land->ord + f; for (u32 gap = n / 2; gap; gap /= 2) for (u32 i = gap; i < n; i++) { u16 x = ord[i]; u32 o = land->it[x].order, j = i; for (; j >= gap && land->it[ord[j - gap]].order > o; j -= gap) ord[j] = ord[j - gap]; ord[j] = x; } }
    const float *p = (const float *)s; const float m0 = m[0] * p[18], m4 = m[4] * p[18], m8 = m[8] * p[18], m12 = m[12] * p[18], m1 = m[1] * p[27], m5 = m[5] * p[27], m9 = m[9] * p[27], m13 = m[13] * p[27], m2 = m[2], m6 = m[6], m10 = m[10], m14 = m[14], p20 = p[20], p28 = p[28], p37 = p[37], p41 = p[41];
    u32 in = 0; for (u32 i = 0; i < n; i++) {
        u32 x = land->ord[f + i]; const LandItem *e = land->it + x; const float *c = e->c; float r = c[3] * k;
        if (r >= 0) { float z = c[0] * m2 + c[1] * m6 + c[2] * m10 + m14, a = p20 * z; if (p37 - z <= -r || z + p41 <= -r) continue; float h = c[0] * m0 + c[1] * m4 + c[2] * m8 + m12; if (a - h <= -r || a + h <= -r) continue;
            a = p28 * z; h = c[0] * m1 + c[1] * m5 + c[2] * m9 + m13; if (a - h <= -r || a + h <= -r) continue; }
        land->in[f + in++] = x | (r >= 0 && c[0] * m2 + c[1] * m6 + c[2] * m10 + m14 < 1.8f * r + 10) << 15;
    }
    l->n_in = in; FLE('n', in << 16 | n); n_land_pics++; if (!in) return 1; land->left++; return l->mark = land->it[land->in[f] & 0x7fff].b;
}
static u32 land_draw(LandList *l, u32 vis, const u32 *tbl, u32 h_mat, u32 h_geo, u32 h_quad) {
    static u16 slow[NLAND]; u32 ns = 0, last = ~0u, r = 0;
    for (u32 i = 0; i < l->n_in; i++) {
        u32 x = land->in[l->first + i], near = x >> 15; x &= 0x7fff; LandItem *k = land->it + x; if (!k->ok || frame_no - k->made > 32 || !((frame_no + k->gi) & 31)) { slow[ns++] = x; continue; }
        u32 m = k->mat; if (land->m[m].pic != frame_no + 1) {
            land->m[m].pic = frame_no + 1; land->m[m].list = 0; u32 a = land->m[m].a, tl = W32(a, 32), tx = tl && W32(tl, 24) ? W32(tl, 64) : 0; const u32 *st = (const u32 *)(a + 128);
            if (tbl[*(u16 *)(a + 6)] == h_mat && tl && *(s16 *)(a + 228) == *(u16 *)(W32(a, 28) + 28) && !(tx && W32(tx, 20)) && ((st[6] & 2) | alpha_used(st)) == land->m[m].lit) { if (tx) W32(a, 220) = 147; land->m[m].list = state_of(st); same_matrix = 0; }
        }
        if (!land->m[m].list) { slow[ns++] = x; continue; }
        if (k->order >> 8 != last || run_n == NRUN) { run_end(); memcpy(run_scale, land->s[k->order >> 8 & 255], 12); run_lit = k->lit; last = k->order >> 8; } run_edge = k->edge;
        if (near) run_put(land->m[m].list, (const Strip *)k->strip, k->n, k->c); else { u32 *e = run[run_n++]; e[0] = land->m[m].list; e[1] = k->strip; e[2] = k->n; run_strips += k->n; }
    }
    run_end(); FLE('d', ns << 16 | l->n_in); l->n_in = 0; land->left--; n_land_slow += ns;
    for (u32 i = 0; i < ns; i++) { LandItem *k = land->it + slow[i]; r = node_call(vis, k->b, tbl[*(u16 *)(k->b + 6)]); if ((s32)r < 0) { FLE('B', i); break; } land_learn(l, k, tbl, h_mat, h_geo, h_quad); }
    return r;
}
u32 n_direct(u32 vis, u32 node) {
    static u32 h_shape, h_mat, h_geo, h_quad; if (!h_geo) { h_shape = hot_addr(0x3cabc0); h_mat = hot_addr(0x3cddb0); h_quad = hot_addr(0x3ccf10); h_geo = hot_addr(0x3cd0d8); }
    u32 s = vis ? vis - 4 : 0, list = W32(node, 20), n = W32(list, 24), r = 0, use = !run_off && geos && in_frame && !W32(s, 132); const u32 *q = (const u32 *)(list + 64), *tbl = *(u32 **)(vis + 24); B8(s, 164) = 1;
    for (u32 i = 0; i < n; i++) {
        u32 c = q[i], h = tbl[*(u16 *)(c + 6)]; if (land && land->left) { LandList *l = land->l, *le = l + land->nl; while (l < le && !(l->n_in && l->mark == c)) l++; if (l < le) { run_end(); r = land_draw(l, vis, tbl, h_mat, h_geo, h_quad); if ((s32)r < 0) break; continue; } } if (h == h_shape && use && run_add(c, tbl, h_mat, h_geo, h_quad)) continue;
        n_run_not += h == h_shape; run_end();
#ifdef DRAWTIME
        u32 t0 = sceKernelGetSystemTimeLow(), d0 = n_draw, sm = B8(c, 7) || 1 ? W32(c, 56) : 0, sg = W32(c, 52), x = h == h_shape && sm ? tbl[*(u16 *)(sm + 6)] : 0, y = h == h_shape && sg ? tbl[*(u16 *)(sg + 6)] : 0;
#endif
        r = node_call(vis, c, h);
#ifdef DRAWTIME
        { extern u32 orig_addr(u32); static struct { u32 h, x, y, n, us, d; } k[48]; int j = 0; while (j < 47 && k[j].h && !(k[j].h == h && k[j].x == x && k[j].y == y)) j++; k[j].h = h; k[j].x = x; k[j].y = y; k[j].n++; k[j].us += sceKernelGetSystemTimeLow() - t0; k[j].d += n_draw - d0;
          static u32 pic; if (pic != frame_no) { pic = frame_no; if (frame_no % 200 == 0) { say("DRAWTIME %u:", (unsigned)frame_no); for (j = 0; j < 48; j++) if (k[j].us > 4000) say(" %06x/%06x/%06x %u.%u n %u.%02u ms %u draws;", (unsigned)orig_addr(k[j].h - D), (unsigned)(k[j].x ? orig_addr(k[j].x - D) : 0), (unsigned)(k[j].y ? orig_addr(k[j].y - D) : 0), (unsigned)k[j].n / 200, (unsigned)k[j].n / 20 % 10, (unsigned)k[j].us / 200000, (unsigned)k[j].us / 2000 % 100, (unsigned)k[j].d / 200); say("\n"); memset(k, 0, sizeof k); say("SLOW in 200 pictures: dome %u, other geometry %u, not fixed %u, unknown %u, its turn %u, old %u, changed %u\n", (unsigned)slow_why[0], (unsigned)slow_why[1], (unsigned)slow_why[2], (unsigned)slow_why[3], (unsigned)slow_why[4], (unsigned)slow_why[5], (unsigned)slow_why[6]); memset(slow_why, 0, sizeof slow_why); } } }
#endif
        if ((s32)r < 0) break; r = 0;
    }
    run_end(); B8(s, 164) = 0; return r;
}
extern u32 orig_addr(u32 a);
/* The longest side of a triangle in a set: only large ones can be lost beside the camera (cut_box) */
static float edge_of(const Src *q, u32 n, u32 prim, float sx, float sy, float sz) {
    float c[3][3] = {{0}}, most = 0; const u8 *a = q->pc; const float s[3] = {sx, sy, sz}; for (u32 i = 0; i < n; i++, a += q->cs) {
        float *o = c[i % 3]; for (int k = 0; k < 3; k++) o[k] = (q->sh ? ((const s16 *)a)[k] : ((const float *)a)[k]) * s[k]; if (i < 2 || (prim == 2 && i % 3 != 2) || (prim == 4 && (i & 3) < 2)) continue;
        const float *x = c[0], *y = c[1], *z = c[2]; if (!memcmp(x, y, 12) || !memcmp(y, z, 12) || !memcmp(x, z, 12)) continue;      /* two corners in one place: only joins pieces of a strip */
        float d = 0, e = 0, f = 0; for (int k = 0; k < 3; k++) { float u = x[k] - y[k], v = y[k] - z[k], w = z[k] - x[k]; d += u * u; e += v * v; f += w * w; } if (d > most) most = d; if (e > most) most = e; if (f > most) most = f;
    } return sqrtf(most);
}
/* Behind the vertices of a kept set of more than 64: for every 32 triangles of a strip, 16 of a list, the box (in 255ths of the whole one) and the largest triangle, so that cut_strip
   looks at the few pieces near the camera and not at thousands of corners */
#define TAB_BYTES(n) ((n) > 64 ? ((n) / 32 + 2) * sizeof(Chunk) + 15 & ~15u : 0)
static void chunks_of(const Src *q, u32 n, u32 prim, const float *s, const Kept *k, Chunk *o) {
    Src r = *q; const u32 step = prim == 2 ? 48 : 32, len = step + (prim == 3 ? 2 : 0); for (u32 i = 0; i < n; i += step, o++) {
        u32 m = n - i < len ? n - i : len; r.pc = q->pc + i * q->cs; float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, e = k->edge > 0 ? edge_of(&r, m, prim, s[0], s[1], s[2]) / k->edge * 255 : 0; const u8 *a = r.pc;
        for (u32 j = 0; j < m; j++, a += q->cs) for (int x = 0; x < 3; x++) { float z = (q->sh ? ((const s16 *)a)[x] : ((const float *)a)[x]) * s[x]; if (z < lo[x]) lo[x] = z; if (z > hi[x]) hi[x] = z; }
        for (int x = 0; x < 3; x++) { float w = k->hi[x] - k->lo[x], f = w > 0 ? 255 / w : 0, h = (hi[x] - k->lo[x]) * f + 1; o->lo[x] = (int)((lo[x] - k->lo[x]) * f); o->hi[x] = h > 255 ? 255 : (int)h; } o->edge = e > 254 ? 255 : (int)e + 1;
    }
}
static __attribute__((noinline)) void kept_edge(Kept *k, const Src *q, u32 n, u32 prim, float sx, float sy, float sz) {       /* once for a set that is still the same after some pictures, or goes into strips */
    if (k->edge >= 0) return; float s[3] = {1, 1, 1}; if (q->sh) s[0] = sx / 32768, s[1] = sy / 32768, s[2] = sz / 32768;
    /* all of it is shorter than any side that could matter: its size will do, and the table stays empty (everything everywhere) */
    float x = k->hi[0] - k->lo[0], y = k->hi[1] - k->lo[1], z = k->hi[2] - k->lo[2], d = sqrtf(x * x + y * y + z * z); if (cut_least > 0 && d * cut_scale < cut_least * 0.8f) { k->edge = d; Chunk *t = (Chunk *)(k->v + ((q->size * n + 15) & ~15u)); if (k->tab) for (u32 i = 0; i <= n / 32; i++) t[i] = (Chunk){{0, 0, 0}, {255, 255, 255}, 255, 0}; return; }
    k->edge = edge_of(q, n, prim, s[0], s[1], s[2]); if (k->tab) chunks_of(q, n, prim, s, k, (Chunk *)(k->v + ((q->size * n + 15) & ~15u)));
}
static __attribute__((noinline)) int src_box(const Src *q, u32 n, float sx, float sy, float sz, float *o) {      /* box of a set that is new in every picture, from the game's data: otherwise cut_strip asks every corner */
    if (q->sh ? q->cn < 3 : q->ct != 4 || q->cn < 3) return 0; const float s[3] = {q->sh ? sx / 32768 : 1, q->sh ? sy / 32768 : 1, q->sh ? sz / 32768 : 1}; const u8 *a = q->pc; for (int x = 0; x < 3; x++) o[x] = 1e30f, o[3 + x] = -1e30f;
    if (!q->sh && !(q->cs & 3)) { box_of((const float *)a, q->cs / 4, n, o, o + 3); return 1; }
    for (u32 i = 0; i < n; i++, a += q->cs) for (int x = 0; x < 3; x++) { float z = (q->sh ? ((const s16 *)a)[x] : ((const float *)a)[x]) * s[x]; if (z < o[x]) o[x] = z; if (z > o[3 + x]) o[3 + x] = z; } return 1;
}
/* The first second after loading has hundreds of new sets: 2000 corners a picture, or one larger set. Until then a set counts as one with long edges, as in its first pictures. */
static int edge_due(const Kept *k, u32 n) { static u32 pic, sum; if (k->edge >= 0 || frame_no - k->born <= 3) return 0; if (pic != frame_no) { pic = frame_no; sum = 0; } if (sum && sum + n > 2000) return 0; sum += n; return 1; }
u32 gx_draw(Frame *f, Ctx *c) {                                /* 3d3298(primitive, first, count, saved list) */
    u32 prim = f->r[4], first = f->r[5], n = f->r[6], fmt = G32(0x6f6d10); const float *lo = 0, *hi = 0; Src q = {(u8 *)G32(0x6f6d14), (u8 *)G32(0x6f6d18), (u8 *)G32(0x6f6d1c), (u8 *)G32(0x6f6d20)};
    q.ct = fmt >> 24 & 15; q.cn = fmt >> 28 & 15; q.tt = fmt >> 16 & 15; q.tn = fmt >> 20 & 15; q.rt = fmt >> 8 & 15; q.rn = fmt >> 12 & 15; q.nt = fmt & 15; q.nn = fmt >> 4 & 15;
    G32(0x6f6d10) = 0; cur_prim = prim; if (!in_frame || !state || !n || !q.cn) return 0; n_draw++; n_vert += n;
#ifdef DRAWLOG
    draw_log((u32)q.pc + first * 65536, (u32)q.pr, n, prim, f->r[31] - D);
#endif
    q.lit = (state[6] & 2) && q.nn; q.sh = q.ct == 2; q.small = q.sh && !q.lit && prim < 4 && (!q.rn || q.rt == 1 || q.rn == 1) && !alpha_used(state); q.size = q.small ? 12 : (q.lit ? 12 : 8) + (q.sh ? 8 : 12); int type = GU_TEXTURE_16BIT | (q.small ? GU_COLOR_5650 : GU_COLOR_8888) | (q.lit ? GU_NORMAL_8BIT : 0) | (q.sh ? GU_VERTEX_16BIT : GU_VERTEX_32BITF) | GU_TRANSFORM_3D;
    q.cs = q.ct == 2 ? q.cn * 2 : q.ct == 4 ? q.cn * 4 : q.cn; q.ts = q.tt == 2 ? q.tn * 2 : q.tt == 4 ? q.tn * 4 : q.tn; q.rs = q.rt == 4 ? q.rn * 4 : q.rn; q.ns = q.nt == 4 ? q.nn * 4 : q.nn;
    q.pc += first * q.cs; q.pt += first * q.ts; q.pr += first * q.rs; q.pn += first * q.ns; if (q.rn == 1) q.rs = 0;
    static const u32 none[4]; if (!q.tn) q.pt = (const u8 *)none; if (!q.rn) q.pr = (const u8 *)none; if (!q.nn) q.pn = (const u8 *)none;      /* not set by the game: what the last set left there must not get into the key */
    const u16 *index = 0; u8 *v = 0; float sx = 1, sy = 1, sz = 1, edge = 1e9f; int tab = 0; if (q.sh) { sx = GF(0x6f7340); sy = GF(0x6f7344); sz = GF(0x6f7348); }
    if (prim >= 5) {
        u32 set = f->r[16], ob = f->r[17]; static u32 said; if (q.ct != 4 || q.cn != 4) return 0; if (said < 6 && ++said) say("skin prim %u n %u uv %d*%d normals %d*%d\n", (unsigned)prim, (unsigned)n, q.tt, q.tn, q.nt, q.nn);
        const u32 *bl = *(u32 **)(set + (prim == 6 ? 96 : 92)); Skinned *k = skin_set(&q, n, bl); for_me = me_on; v = pool(24 * (k ? k->nu : n) + 127); for_me = 0; if (!v) return 0; v = (u8 *)(((u32)v + 63) & ~63u);      /* whole cache lines */
        if (k) { if (!skin_record(k, v, ob, bl)) skin_packed(k, v, ob, bl); index = k->ix; } else skin(&q, n, v, ob, bl); { u32 at = v - pools[frame_no & 1]; if (skin_size && at + 24 * (k ? k->nu : n) <= VSKIN) { v = (u8 *)vskin + at; if (skin_top < at + 24 * (k ? k->nu : n)) skin_top = at + 24 * (k ? k->nu : n); } } type = GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_TRANSFORM_3D; prim = prim == 6 ? 3 : 2;
    } else if (kept && (prim == 4 ? fixed_set && (n > 12 || rec_n >= 0) : fixed_set || n > 12)) {      /* sets of quads only where the game marks them as fixed */
        u32 h = ((u32)q.pc * 0x9e3779b1 ^ (u32)q.pr * 0x85ebca6b ^ n * 0xc2b2ae35) >> 20; Kept *k = 0; int t = 0; u32 h0 = h, hole = NKEPT, old = h;
        for (; t < 8; t++, h = (h + 1) & (NKEPT - 1)) { Kept *e = kept + h; if (e->pc == (u32)q.pc && e->pt == (u32)q.pt && e->pr == (u32)q.pr && e->pn == (u32)q.pn && e->n == n && e->fmt == (fmt ^ q.lit ^ q.small << 2)) { k = e; break; } if (!e->v && hole == NKEPT) hole = h; if (e->used < kept[old].used) old = h; }
        if (!k) { if (hole == NKEPT && frame_no - kept[old].used > 40) hole = old; if (hole < NKEPT) { h = hole; k = kept + h; t = 0; k->v = 0; k->changes = 0; k->born = 0; } else { h = h0; k = kept + h; t = 8; } }
        if (t < 8) k->used = frame_no;
        n_nokeep += t == 8;
        if (t < 8 && k->v && rec_n >= 0) move_up(k, h, ((q.size * n + 15) & ~15u) + k->tab);
        if (fixed_set && t < 8 && k->v && k->changes <= 3 && rec_n < 0 && ((frame_no + h) & 7)) { n_hit++; v = k->v; lo = k->lo; hi = k->hi; if (edge_due(k, n)) kept_edge(k, &q, n, prim, sx, sy, sz); edge = k->edge < 0 ? 1e9f : k->edge; tab = k->tab != 0 && k->edge >= 0; goto live; }   /* marked as fixed by the game */
        u32 sig = pick(q.pc, q.cs * n) + pick(q.pt, q.ts * n) * 3 + pick(q.pr, q.rs ? q.rs * n : 4) * 5 + pick(q.pn, q.ns * n) * 7;
        u32 full = 0; int look = !fixed_set && t < 8 && (!k->v || ((frame_no + h) & 15) == 0 || k->sig != sig);
        if (look) { full = whole(q.pc, q.cs * n) + whole(q.pt, q.ts * n) * 3 + whole(q.pr, q.rs ? q.rs * n : 4) * 5 + whole(q.pn, q.ns * n) * 7; if (k->v && k->full != full) sig ^= 0x55555555 & -(k->sig == sig); }
        if (t < 8 && k->v && k->changes > 3) { if (k->sig != sig) k->changes = 4; else if (++k->changes > (n >= 500 ? 12 : 200)) k->changes = 0;       /* large ones (the ground after an explosion) count as at rest again after 8 pictures */ k->sig = sig; k->full = full; goto live; }
        if (t < 8 && !(k->v && k->sig == sig)) { int ch = k->v ? k->changes + 1 : 0; u32 tab = TAB_BYTES(n), need = ((q.size * n + 15) & ~15u) + tab; u8 *to;       /* new, or changed: then in a new place, the GE may still read the old one */
            to = place(need, h);
            
#ifdef WHY
            { static u32 c; if (n_draw > 900 && (frame_no % 50) < 2 && c < 700) { c++; say("NEW pic %u set %x %x %x %x n %u fmt %x fixed %d had %d changes %d born %d used %d place %d ra %x\n", (unsigned)frame_no, (unsigned)(u32)q.pc, (unsigned)(u32)q.pt, (unsigned)(u32)q.pr, (unsigned)(u32)q.pn, (unsigned)n, (unsigned)fmt, fixed_set, k->v != 0, k->changes, (int)(frame_no - k->born), 0, to != 0, (unsigned)f->r[31]); } }
#endif
            if (to) { build(&q, n, to); n_kept++; *k = (Kept){(u32)q.pc, (u32)q.pt, (u32)q.pr, (u32)q.pn, fmt ^ q.lit ^ q.small << 2, first, n, sig, full, to, ch, {0}, {0}, frame_no, frame_no}; for (int a = 0; a < 3; a++) { k->lo[a] = 1e30f; k->hi[a] = -1e30f; }
                const u8 *pc = q.pc; float sc[3] = {sx / 32768, sy / 32768, sz / 32768}; for (u32 i = 0; i < n; i++, pc += q.cs) for (int a = 0; a < 3; a++) { float z = q.sh ? ((s16 *)pc)[a] * sc[a] : ((float *)pc)[a]; if (z < k->lo[a]) k->lo[a] = z; if (z > k->hi[a]) k->hi[a] = z; }
    k->edge = -1; k->tab = tab; }
        } else n_hit++;
        if (t < 8 && k->v && k->sig == sig) { v = k->v; if (rec_n >= 0 && fixed_set) { kept_edge(k, &q, n, prim, sx, sy, sz); rec_add(k, type, sx, sy, sz, prim == 4); } else if (edge_due(k, n)) kept_edge(k, &q, n, prim, sx, sy, sz); lo = k->lo; hi = k->hi; if (edge_due(k, n)) kept_edge(k, &q, n, prim, sx, sy, sz); edge = k->edge < 0 ? 1e9f : k->edge; tab = k->tab != 0 && k->edge >= 0; }
    }
#ifdef WHY
    static u32 why_n; if (!v && n_draw > 900 && (frame_no % 50) < 2 && why_n < 700) { why_n++; say("WHY pic %u set %x %x %x %x n %u prim %u fmt %x fixed %d small %d rec %d room %d\n", (unsigned)frame_no, (unsigned)(u32)q.pc, (unsigned)(u32)q.pt, (unsigned)(u32)q.pr, (unsigned)(u32)q.pn, (unsigned)n, (unsigned)prim, (unsigned)fmt, fixed_set, q.small, rec_n, in_ram.full_at == frame_no); }
#endif
    live:;
#ifdef WHY
    { static u32 cnt[6], ver[6], pics, last, sets[64][3], ns; int w = prim >= 5 || index ? 5 : v ? 0 : prim == 4 ? 1 : !kept ? 2 : n <= 12 && !fixed_set ? 3 : 4; cnt[w]++; ver[w] += n;       /* what is converted anew, by caller and size */
      if (!v) { u32 i = 0; while (i < ns && (sets[i][0] != f->r[31] - D || sets[i][1] != n)) i++; if (i < 64) { if (i == ns) { ns++; sets[i][0] = f->r[31] - D; sets[i][1] = n; sets[i][2] = 0; } sets[i][2]++; } }
      if (last != frame_no) { last = frame_no; if (++pics == 50) { say("WHYSUM pic %u, in 50 pictures sets/vertices: kept %u/%u quads %u/%u nokeep %u/%u small %u/%u changing %u/%u skin %u/%u;", (unsigned)frame_no, (unsigned)cnt[0], (unsigned)ver[0], (unsigned)cnt[1], (unsigned)ver[1], (unsigned)cnt[2], (unsigned)ver[2], (unsigned)cnt[3], (unsigned)ver[3], (unsigned)cnt[4], (unsigned)ver[4], (unsigned)cnt[5], (unsigned)ver[5]);
        for (u32 i = 0; i < ns; i++) if (sets[i][2] > 40) say(" %x:%u*%u", (unsigned)sets[i][0], (unsigned)sets[i][1], (unsigned)sets[i][2]); say("\n"); pics = ns = 0; memset(cnt, 0, sizeof cnt); memset(ver, 0, sizeof ver); } } }
#endif
    if (!v) { v = pool(q.size * n); if (!v) return 0; build(&q, n, v); }
    int lit = type & GU_NORMAL_8BIT ? (state[6] & 2) : 0; const float *at = model; float wide[16];
    const int flat = FLAT; if (n <= (flat ? 64 : 24) && prim < 5 && proj[11] == -1 && fabsf(model[2]) + fabsf(model[6]) < 1e-3f && frame_no - land_pic <= 2 && (q.sh || q.ct == 4) && q.cn >= 3) {      /* the shade at the top when the turn changes lies in front of the camera as wide as the 4:3 picture: made as wide as this one.
           And displays that wait beside the 4:3 picture would show their last pixels at the edge: left out */
        const float k[3] = {q.sh ? sx / 32768 : 1, q.sh ? sy / 32768 : 1, q.sh ? sz / 32768 : 1}; float x0 = 1e9f, x1 = -1e9f; const u8 *a = q.pc;
        for (u32 i = 0; i < n; i++, a += q.cs) { float p[3]; for (int j = 0; j < 3; j++) p[j] = (q.sh ? ((const s16 *)a)[j] : ((const float *)a)[j]) * k[j];
            float w = -(model[2] * p[0] + model[6] * p[1] + model[10] * p[2] + model[14]), x = (model[0] * p[0] + model[4] * p[1] + model[8] * p[2] + model[12]) * proj[0]; if (w < 0.01f) { x1 = -1e9f; break; } x /= w; if (x < x0) x0 = x; if (x > x1) x1 = x; }
        if (flat && x1 > -1e8f && (x1 < -0.975f || x0 > 0.975f)) return 0;
        if (x1 > 0.7f && x1 < 1.02f && fabsf(x0 + x1) < 0.01f) { memcpy(wide, model, 64); for (int i = 0; i < 16; i += 4) wide[i] *= 1.04f / x1; at = wide; same_matrix = 0; } }
    if (!head(lit, at, sx, sy, sz, G32(0x6f6d00))) return 0;
    if (at == wide) same_matrix = 0;
    float box[6]; if (!lo && !index && n > 16 && n < 1000 && proj[11] == -1 && cut_state > 0) { if (src_box(&q, n, sx, sy, sz, box)) lo = box, hi = box + 3; }      /* not for figures: they are not cut, and their points here are those of the pose at rest */
    if (prim == 4) quads(type, q.size, n, v, lo, hi, edge, tab, sx, sy, sz); else if (!index && cut_draw(prim == 2 ? GU_TRIANGLES : GU_TRIANGLE_STRIP, type, n, 0, v, lo, hi, edge, tab, sx, sy, sz)) ; else draw(prim == 2 ? GU_TRIANGLES : GU_TRIANGLE_STRIP, type | (index ? GU_INDEX_16BIT : 0), n, index, v, lo, hi);
    return 0;
}
u32 gx_model(Frame *f, Ctx *c) { memcpy(model, (void *)f->r[4], 64); same_matrix = 0; return 0; }
u32 gx_shader(Frame *f, Ctx *c) { state = (const u32 *)(f->r[31] - D == 0x3ce40c ? 0x816200 + D : f->r[4] + 128); return 0; }
u32 gx_nolist(Frame *f, Ctx *c) { fixed_set = 1; return 0; }
/* 16:9: the picture is 32% wider than the game's texts and displays were made for (tools/recomp/patches.py). The menus were drawn for televisions that cut off the edges and reach nearly to the
   sides; the last 6% are stretched. Not in a match (there the land is drawn), where the displays have moved to the sides (converter, wide_displays). */
u32 gx_proj(Frame *f, Ctx *c) { memcpy(proj, (void *)f->r[5], 64); if (FLAT && frame_no - land_pic > 2) proj[0] *= 1.06f; memcpy((void *)(f->r[4] + 8256), proj, 64); if (in_frame) projection(); return 0; }
void gx_light0(Frame *f, Ctx *c) { light_list[0] = light_list[1] = 0; nlights = 0; lamb[0] = lamb[1] = lamb[2] = 0; }
void gx_light(Frame *f, Ctx *c) { const float *d = (float *)f->r[4], *k = (float *)f->r[5], *a = (float *)f->r[6]; if (nlights > 2) return; light_list[0] = light_list[1] = 0; for (int i = 0; i < 3; i++) { ldir[nlights][i] = d[i]; lcol[nlights][i] = k[i]; lamb[i] += a[i]; } nlights++; }
void gx_clear(Frame *f, Ctx *c) { clear_colour = *(u8 *)(f->r[5]) | ((u8 *)f->r[5])[1] << 8 | ((u8 *)f->r[5])[2] << 16 | 0xff000000; }
/* Particles have no sphere, so the game draws all of them, seen or not: nearly half of the 48 sets of a picture were outside. A set that was far enough outside is
   not looked at for the next three pictures (fast.c, n_collect). */
static struct { u32 set, pic; } unseen[128]; u32 n_unseen;
int particles_unseen(u32 set) { u32 h = (set >> 4 ^ set >> 12) & 127; if (unseen[h].set != set || frame_no - unseen[h].pic > 3) return 0; n_unseen++; return 1; }
/* 3ce5f8: particles, corners built around each centre in view space */
u32 gx_particles(Frame *f, Ctx *c) {
    u32 ob = f->r[4]; const u32 *s = (u32 *)f->r[5]; const u32 *a = (u32 *)s[25]; u32 n = a[6]; if (!n || !in_frame || !state) return 0; const u8 *ix = (u8 *)(a + 16);
    const u32 *z = (u32 *)s[17], *co = (u32 *)s[21], *vi = (u32 *)s[24], *ro = (u32 *)s[22], *po = (u32 *)s[16]; static const float one[2] = {1, 1}; static const u32 white = 0xffffffff;
    int zs = z[6] >= 2 ? 2 : 0, cs = co[6] >= 2 ? 1 : 0; const float *sz = z[6] ? (float *)(z + 16) : one, *rot = ro[6] ? (float *)(ro + 16) : 0, *pos = (float *)(po + 16); const u32 *col = co[6] ? co + 16 : &white; const u8 *vis = vi[6] ? (u8 *)(vi + 16) : 0;
    u32 io[13] = {0}; io[0] = ob; io[12] = f->r[28]; game_call(((u32 *)*(u32 *)ob)[18], io); const u32 *sheet = (u32 *)io[0]; const float *us = (float *)(sheet[64] + 64), *uo = (float *)(sheet[65] + 64);
    struct V { u16 u, v; u32 c; float x, y, z; } *o = pool(n * 80), *v = o; if (!o) return 0; const float *m = model;
    for (u32 i = 0; i < n; i++, ix++, pos += 3, sz += zs, col += cs) {
        if (vis && !vis[i]) continue; float x = m[0] * pos[0] + m[4] * pos[1] + m[8] * pos[2] + m[12], y = m[1] * pos[0] + m[5] * pos[1] + m[9] * pos[2] + m[13], q = m[2] * pos[0] + m[6] * pos[1] + m[10] * pos[2] + m[14];
        const float *t = (float *)(0x7d9118 + D) + 2 * ((int)(rot ? rot[i] * 40.743664f : 0) & 255); float A = t[0], B = t[1], xx = B * sz[0], xy = -A * sz[0], yx = A * sz[1], yy = B * sz[1]; const float *p = uo + 2 * *ix, *d = us + 2 * *ix;
        u16 u0 = (int)(p[0] * 4096) ^ 0x8000, v0 = (int)(p[1] * 4096) ^ 0x8000, u1 = (int)((p[0] + d[0]) * 4096) ^ 0x8000, v1 = (int)((p[1] + d[1]) * 4096) ^ 0x8000;
        *v++ = (struct V){u0, v0, *col, x - xx - yx, y - xy - yy, q}; *v++ = (struct V){u1, v0, *col, x + xx - yx, y + xy - yy, q}; *v++ = (struct V){u0, v1, *col, x - xx + yx, y - xy + yy, q}; *v++ = (struct V){u1, v1, *col, x + xx + yx, y + xy + yy, q};
    }
    int k = v - o; { int in = 0; float X = 1.5f * proj[0], Y = 1.5f * proj[5]; for (int i = 0; i + 3 < k && !in; i += 4) { float z = -o[i].z, x = o[i].x, y = o[i].y, r = fabsf(o[i + 3].x - x) + fabsf(o[i + 3].y - y); in = z > -r * 4 - 20 && fabsf(x * proj[0]) < 1.5f * (fabsf(z) + 1) + r * X * 2 && fabsf(y * proj[5]) < 1.5f * (fabsf(z) + 1) + r * Y * 2; }
        if (!in && proj[11] == -1) { u32 h = (f->r[5] >> 4 ^ f->r[5] >> 12) & 127; unseen[h].set = f->r[5]; unseen[h].pic = frame_no; } if (!in) k = 0; }
#ifdef PARTS
    { static u32 calls, none, out, clear, small, pts, last, vis_n; calls++; pts += n; vis_n += k / 4; int in = 0, al = 0, big = 0; for (int i = 0; i + 3 < k; i += 4) { float z = -o[i].z, x = (o[i].x + o[i + 3].x) * 0.5f, y = (o[i].y + o[i + 3].y) * 0.5f, r = fabsf(o[i + 3].x - o[i].x) + fabsf(o[i + 3].y - o[i].y), px = x * proj[0], py = y * proj[5], w = proj[11] < 0 ? z : -z;
        if (w > -r && fabsf(px) < w + r * fabsf(proj[0]) && fabsf(py) < w + r * fabsf(proj[5])) { in = 1; if (o[i].c >> 24) al = 1; if (w > 0 && r * fabsf(proj[0]) * 120 > 2 * w) big = 1; } }
      if (!k) none++; else if (!in) out++; else if (!al) clear++; else if (!big) small++;
      if (frame_no != last && frame_no % 100 == 0) { last = frame_no; say("PARTICLES in 100 pictures: %u sets, %u points, %u of them shown; sets with none %u, outside %u, transparent %u, below 2 pixels %u; proj %f %f %f %f\n", (unsigned)calls, (unsigned)pts, (unsigned)vis_n, (unsigned)none, (unsigned)out, (unsigned)clear, (unsigned)small, proj[0], proj[5], proj[10], proj[11]); calls = none = out = clear = small = pts = vis_n = 0; } }
#endif
    if (!k) return 0; n_draw++; n_vert += k; static const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (head(0, id, 1, 1, 1, 0)) { float lo[3], hi[3]; box_of(&o->x, 5, k, lo, hi); cut_m = id; quads(GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 20, k, (u8 *)o, lo, hi, 1e9f, 0, 1, 1, 1); cut_m = model; } return 0;
}

/* 3cf848(driver, set, sheet, page): camera-facing or flat sprites of one texture page, corners in the set's own space */
u32 gx_sprites(Frame *f, Ctx *c) {
    const u32 *s = (u32 *)f->r[5], *sh = (u32 *)f->r[6]; const u32 *a = (u32 *)s[24]; u32 n = a[6], page = f->r[7] << 8; G32(0x6f6d10) = 0; if (!n || !in_frame || !state) return 0;
    const u32 *co = (u32 *)s[22], *ro = (u32 *)s[23], *vi = (u32 *)s[26], *z = (u32 *)s[17]; const u16 *ix = (u16 *)(a + 16); static const float one[2] = {1, 1}; const float *us = (float *)(sh[7] + 64), *uo = (float *)(sh[8] + 64), *pos = (float *)(s[16] + 64);
    const u8 *vis = vi[6] ? (u8 *)(vi + 16) : 0; const float *rot = ro[6] ? (float *)(ro + 16) : 0, *sz = z[6] ? (float *)(z + 16) : one; int zs = z[6] >= 2 ? 2 : 0; const u32 *col = co[6] ? co + 16 : 0; u32 many = co[6] >= 2 ? ~0u : 0, mode = s[21], lim = s[18], ca = s[19], cb = s[20];
    struct V { u16 u, v; u32 c; float x, y, z; } *o = pool(n * 80), *v = o; if (!o) return 0;
    for (u32 i = 0; i < n; i++, pos += 3, sz += zs) {
        if ((vis && !vis[i]) || (ix[i] & 0xff00) != page) continue;
        const float *p = uo + 2 * (ix[i] & 255), *d = us + 2 * (ix[i] & 255); u16 u0 = (int)(p[0] * 4096) ^ 0x8000, u1 = (int)((p[0] + d[0]) * 4096) ^ 0x8000, v0 = (int)((1 - (p[1] + d[1])) * 4096) ^ 0x8000, v1 = (int)((1 - p[1]) * 4096) ^ 0x8000;
        float xx = sz[0], xy = 0, yx = 0, yy = sz[1]; if (rot && rot[i] != 0) { const float *t = (float *)(0x7d9118 + D) + 2 * ((int)(rot[i] * 40.743664f) & 255); xx = t[1] * sz[0]; xy = -t[0] * sz[0]; yx = t[0] * sz[1]; yy = t[1] * sz[1]; }
        u32 c0 = ~0u, c1 = ~0u; if (col) { u32 k = col[i & many], m = i < lim ? 0 : mode; c0 = m == 2 || m == 3 ? ca : k; c1 = m == 1 || m == 3 ? cb : k; }
        float x = pos[0], y = pos[1], q = pos[2]; *v++ = (struct V){u0, v0, c0, x - xx - yx, y - xy - yy, q}; *v++ = (struct V){u1, v0, c0, x + xx - yx, y + xy - yy, q}; *v++ = (struct V){u0, v1, c1, x - xx + yx, y - xy + yy, q}; *v++ = (struct V){u1, v1, c1, x + xx + yx, y + xy + yy, q};
    }
    pool_back(o, n * 80, (u32)((u8 *)v - (u8 *)o)); int k = v - o; if (!k) return 0;
    if (proj[11] == -1 && frame_no - land_pic <= 2 && model[14] < -100) {      /* a text that waits beside the 4:3 picture: its last pixels would show at the edge */
        float x0 = 1e9f, x1 = -1e9f; for (int i = 0; i < k; i++) { float x = (model[0] * o[i].x + model[4] * o[i].y + model[8] * o[i].z + model[12]) * proj[0] / -(model[2] * o[i].x + model[6] * o[i].y + model[10] * o[i].z + model[14]); if (x < x0) x0 = x; if (x > x1) x1 = x; }
        if (x1 < -0.975f || x0 > 0.975f) return 0; }
    n_draw++; n_vert += k; if (head(0, model, 1, 1, 1, G32(0x6f6d00)))
    { float lo[3], hi[3]; box_of(&o->x, 5, k, lo, hi); quads(GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 20, k, (u8 *)o, lo, hi, 1e9f, 0, 1, 1, 1); } return 0;
}

/* ---------- pictures ---------- */
#ifdef BURST
static u32 gaps[256][2]; static volatile u32 n_gaps;      /* pictures that stood longer than two vblanks: when, how long, draws */
extern int sceKernelVolatileMemTryLock(int, void **, int *), sceKernelVolatileMemUnlock(int);
#endif
static void shot(int n) { extern int testing; if (!testing) return; extern char home[]; char s[160]; static int on = -1; if (on < 0) { SceUID q = test_open("noshots.txt"); on = q < 0; if (q >= 0) sceIoClose(q); } if (!on) return;   /* noshots.txt: not over USB, large writes beside others put usbhostfs out of step */
    snprintf(s, sizeof s, "%s/shot%d.raw", home, n); SceUID o = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); sceIoWrite(o, (void *)(0x44000000 + (frame_no - 1) % NFB * FB_SIZE), 512 * H * 2); sceIoClose(o); }
void shot_of(u32 a, int n) { extern char home[]; char s[160]; snprintf(s, sizeof s, "%s/noshots.txt", home); SceUID q = test_open(s); if (q >= 0) { sceIoClose(q); return; } snprintf(s, sizeof s, "%s/shot%d.raw", home, n); SceUID o = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); sceIoWrite(o, (void *)(a | 0x40000000), 512 * H * 2); sceIoClose(o); }
extern u32 *emu_prof; static u32 prof_from; static SceUID prof_block;
#define PROF_BYTES 0x490000
static void prof_start(void) {                                 /* only when profile.txt names the picture to start at */
    static int at = -1; if (at < 0) { char b[12] = {0}, s[160]; extern char home[]; snprintf(s, sizeof s, "%s/profile.txt", home); SceUID i = test_open(s); at = 0; if (i >= 0) { sceIoRead(i, b, 11); sceIoClose(i); sscanf(b, "%d", &at); } }
    if (!at || frame_no != (u32)at || emu_prof) return; prof_block = sceKernelAllocPartitionMemory(2, "prof", PSP_SMEM_Low, PROF_BYTES, 0); if (prof_block < 0) { say("no profile memory\n"); return; }
    u32 *p = sceKernelGetBlockHeadAddr(prof_block); memset(p, 0, PROF_BYTES); prof_from = frame_no; emu_prof = p;
}
static void prof_end(void) { if (!emu_prof) return; extern char home[]; char s[160]; snprintf(s, sizeof s, "%s/profile.raw", home); u32 *p = emu_prof; emu_prof = 0; SceUID o = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); u32 n = frame_no - prof_from; sceIoWrite(o, &n, 4); sceIoWrite(o, p, PROF_BYTES); sceIoClose(o); }
#ifdef DBLTEST
extern void dbl_test(void);
#endif
void gx_begin(Frame *f, Ctx *c) {
#ifdef DBLTEST
    { static int once; if (!once++) dbl_test(); }
#endif
    if (!started) { started = 1; if (video_memory() >= 0x400000) vpool = 0x04400000 - 2 * VPOOL - VSKIN, vskin = 0x04400000 - VSKIN; for (int i = 0; i < 2; i++) { lists[i] = gx_alloc(LIST_BYTES); pools[i] = gx_alloc(POOL_BYTES); if (!lists[i] || !pools[i]) { say("no memory for the lists\n"); finish(); } streams[i] = gx_alloc(STREAM_BYTES); outs[i] = gx_alloc(OUT_BYTES); state_mem[i] = gx_alloc(STATE_BYTES); if (!streams[i] || !outs[i] || !state_mem[i]) { say("no memory for the records\n"); finish(); } }
        if (me_check) { check_mem = gx_alloc(OUT_BYTES); say("check of the Media Engine: %s\n", check_mem ? "on" : "no memory"); } kept = gx_alloc(NKEPT * sizeof *kept); cache = gx_alloc(cache_bytes + SKIN_BYTES); skins = gx_alloc(NSKIN * sizeof *skins); if (skins) memset(skins, 0, NSKIN * sizeof *skins); geos = gx_alloc(NGEO * sizeof *geos); strips = gx_alloc(NSTRIP * (sizeof *strips + 2));       /* and behind them the table of geo_pack */
         if (!strips) geos = 0; geo_clear(); if (!kept || !cache) { say("no memory for kept vertices\n"); kept = 0; } else memset(kept, 0, NKEPT * sizeof *kept); sceKernelDcacheWritebackInvalidateAll();
        sceGuInit(); sceGuSetCallback(GU_CALLBACK_FINISH, ge_done); sceGuStart(GU_DIRECT, lists[0]); sceGuDispBuffer(W, H, 0, 512); sceGuFinish(); sceGuSync(0, 0); sceGuDisplay(GU_TRUE); }
    fast_budget = 0; prof_start(); t_build = sceKernelGetSystemTimeLow(); pool_n = vpool_n = 0; in_frame = unsent = 1; n_draw = n_vert = 0; state = 0; fixed_set = 0; same_state = same_matrix = 0; light_list[0] = light_list[1] = 0;
    if (geo_full) geo_pack();
    if (cache_full) { FLE('K', 0); sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT); if (skins) memset(skins, 0, NSKIN * sizeof *skins); skin_n = 0; cache_full = 0; n_flush++; }
    sceGuStart(GU_SEND, lists[frame_no & 1]); sceGuDrawBuffer(GU_PSM_5650, (void *)(frame_no % NFB * FB_SIZE), 512); sceGuDepthBuffer((void *)(NFB * FB_SIZE), 512);
    skin_size = skin_kick = 0; skin_top = 0; if (vskin && me_on) {      /* how much there is to fetch is only known at the end */
        u32 *a = lists[frame_no & 1], from = sceGuCheckList() / 4; sceGuCopyImage(GU_PSM_8888, 0, 0, 512, VSKIN / 2048, 512, pools[frame_no & 1], 0, 0, 512, (void *)vskin); sceGuTexSync();
        for (u32 i = from, e = sceGuCheckList() / 4; i < e; i++) { if (a[i] >> 24 == 0xee) skin_size = a + i; if (a[i] >> 24 == 0xea) skin_kick = a + i; } if (!skin_size || !skin_kick) skin_size = 0; }
    sceGuOffset(2048 - W / 2, 2048 - H / 2); sceGuViewport(2048, 2048, W, H); sceGuDepthRange(65535, 0); sceGuScissor(0, 0, NOPIXW, NOPIXH); sceGuEnable(GU_SCISSOR_TEST); sceGuEnable(GU_CLIP_PLANES); sceGuEnable(GU_BLEND); sceGuEnable(GU_DITHER); { static const ScePspIMatrix4 dm = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}}; sceGuSetDither(&dm); } sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE); sceGuDisable(GU_FOG); sceGuDisable(GU_LIGHTING); sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE); sceGuDepthMask(GU_FALSE); sceGuClearColor(clear_colour); sceGuClearDepth(0); sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    ScePspFMatrix4 id = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}; sceGuSetMatrix(GU_VIEW, &id);
    sp = sp_sent = streams[frame_no & 1]; out_n = state_n = 0; if (me_on) me_begin(sp); sceGuCallList(outs[frame_no & 1]); { u32 *p = record(R_START, W_START, 0); p[1] = (u32)outs[frame_no & 1]; } projection();
}
/* FPS counter, the same as in the other ports: 3x5 font at 2x, top right, drawn by the CPU into the finished picture.
   Counts pictures really drawn; the longest interval goes to the log. The file "nofps.txt" switches it off; in the release "fps.txt" switches it on. */
static u32 gate_us; static int fps_on = -1; static u32 fps_t0, fps_last, fps_n, fps_worst, fps_show;
static void fps_count(void) {
    u32 now = sceKernelGetSystemTimeLow(), d;
    if (fps_on < 0) {       /* with the whole path: this is a thread of the game, a bare name is not found from there in PPSSPP */
        extern char home[]; char h[160];
#ifdef RELEASE
        snprintf(h, sizeof h, "%s/fps.txt", home); SceUID o = sceIoOpen(h, PSP_O_RDONLY, 0); fps_on = o >= 0;
#else
        snprintf(h, sizeof h, "%s/nofps.txt", home); SceUID o = test_open(h); fps_on = o < 0;
#endif
        if (o >= 0) sceIoClose(o); fps_t0 = fps_last = now; }
    if (!n_draw) return;
    st_draw += n_draw; st_vert += n_vert; st_ge += ge_us; d = now - fps_last; fps_last = now; fps_n++; if (d > fps_worst) fps_worst = d; { extern void time_picture(u32, u32); time_picture(d, n_draw); }
    { static u32 all, most, over, n; u32 w = d - idle_us - gate_us; gate_us = 0; if ((s32)w < 0) w = 0; all += w; n++; if (w > most) most = w; over += w > 33366;       /* without the waiting for the screen: what the CPU really had to do */
      if (now - fps_t0 >= 1000000) { say("work %u us a picture, most %u, %u of %u over 33 ms\n", (unsigned)(all / n), (unsigned)most, (unsigned)over, (unsigned)n); all = most = over = n = 0; } }
    if (now - fps_t0 >= 1000000) { extern int ahead; extern u32 n_shown, n_gap[]; static u32 old[7]; u32 pace = (fps_n * 1000000ull + (now - fps_t0) / 2) / (now - fps_t0); if (ahead <= 0) fps_show = pace; else { say("shown %u, after 2 vblanks %u, 3: %u, 4: %u, more: %u\n", (unsigned)(n_shown - old[0]), (unsigned)(n_gap[2] - old[2]), (unsigned)(n_gap[3] - old[3]), (unsigned)(n_gap[4] - old[4]), (unsigned)(n_gap[5] - old[5])); old[0] = n_shown; for (int i = 2; i < 6; i++) old[i] = n_gap[i]; }
      say("fps %u, longest %u ms, per picture: GE %u us, waited for it %u us, draws %u, vertices %u, converted %u, skinned %u\n", (unsigned)pace, (unsigned)(fps_worst + 500) / 1000, (unsigned)(st_ge / fps_n), (unsigned)(st_wait / fps_n), (unsigned)(st_draw / fps_n), (unsigned)(st_vert / fps_n), (unsigned)(st_new / fps_n), (unsigned)(st_skin / fps_n));  { extern void time_report(u32); time_report(fps_n); extern u32 n_trees, n_nodes; static u32 vb0; extern volatile u32 hw_vblanks; extern u32 hw_wakes, hw_dmas; say("  cpu %d MHz, per picture: %u collision queries, %u nodes, %u/10 vblanks; %u wakeups and %u DMA ends in the last second\n", scePowerGetCpuClockFrequencyInt(), (unsigned)(n_trees / fps_n), (unsigned)(n_nodes / fps_n), (unsigned)((hw_vblanks - vb0) * 10 / fps_n), (unsigned)hw_wakes, (unsigned)hw_dmas); hw_wakes = hw_dmas = 0; { extern u32 sys_count[256], emu_n; static u32 was[256], en; say("  system calls per picture:"); for (int i = 0; i < 256; i++) { if (sys_count[i] - was[i] >= fps_n) say(" %d:%u", i, (unsigned)((sys_count[i] - was[i]) / fps_n)); was[i] = sys_count[i]; } say("; helper %u\n", (unsigned)((emu_n - en) / fps_n)); en = emu_n; } n_trees = n_nodes = 0; vb0 = hw_vblanks; } { extern void kernel_stacks(void); static int k; if (k++ % 4 == 0) kernel_stacks(); } st_ge = st_wait = st_draw = st_vert = st_new = st_skin = 0; fps_t0 = now; fps_n = fps_worst = 0; }
}
static void fps_draw(u32 offset) {
    static const u16 font[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};
    if (fps_on <= 0) return;
    volatile u16 *fb = (volatile u16 *)(0x44000000 + offset); int v = fps_show > 99 ? 99 : fps_show, x0 = 480 - 2 * 8 - 4, y0 = 4;
    for (int y = -1; y < 11; y++) for (int x = -1; x < 16; x++) fb[(y0 + y) * 512 + x0 + x] = 0;
    for (int d = 1; d >= 0; d--, v /= 10) { if (!d && !v) break; for (int i = 0; i < 60; i++) { int c = i % 6, r = i / 6; if (font[v % 10] >> (14 - (r / 2 * 3 + c / 2)) & 1) fb[(y0 + r) * 512 + x0 + d * 8 + c] = 0xffff; } }
}
/* The last record; waits until the Media Engine is through. mecheck.txt: every 16th picture the main CPU does the same work into other memory and compares */
static u32 n_skin_checked, n_skin_bad; static float skin_off;
#ifdef FLASHLOG
#define CHECK_ALL 1
#else
#define CHECK_ALL 0
#endif
static void records_end(void) {
    record(R_END, 1, O_END); record(R_LAST, 1, 0); MeResult r = {0, 0, 0}; const u32 *all = streams[frame_no & 1]; int ok = 0;
    if (me_on) {
        sceKernelDcacheWritebackRange(sp_sent, ((u32)sp - (u32)sp_sent + 63) & ~63u); me_publish(sp); u32 t = sceKernelGetSystemTimeLow(); ok = me_wait(&r); t = sceKernelGetSystemTimeLow() - t; me_waits += t; if (t > me_wait_max) me_wait_max = t; me_pics++;
        if (!ok) { say("the Media Engine does not answer any more\n"); me_stop(); }
        else if (check_mem && (!(frame_no & 15) || CHECK_ALL)) { MeResult q = {0, 0, 0}; me_work(all, 0, (u32)check_mem - (u32)outs[frame_no & 1], 0, &q); n_skin_checked += q.skinned; n_skin_bad += q.skin_bad; if (q.skin_off > skin_off) skin_off = q.skin_off; const u32 *a = (u32 *)((u32)outs[frame_no & 1] | 0x40000000), *b = (u32 *)((u32)check_mem | 0x40000000); u32 d = q.words != r.words; for (u32 i = 0; i < q.words && i < r.words; i++) if (a[i] != b[i]) { if (d++ == 0 && n_differ < 8) say("CHECK word %u: main CPU %08x, Media Engine %08x\n", (unsigned)i, (unsigned)b[i], (unsigned)a[i]); } n_check++; if (d) { if (n_differ++ < 8) say("CHECK picture %u: %u of %u words differ (%u)\n", (unsigned)frame_no, (unsigned)d, (unsigned)q.words, (unsigned)r.words); } }
    }
    if (!ok) me_work(all, 0, 0, 0, &r); FLE('H', r.hidden); FLE('V', r.verts); FLE('W', r.words); FLE('D', n_draw); n_hidden += r.hidden; n_vert += r.verts; n_words += r.words;
}
/* ---------- showing the pictures ----------
   Finished pictures wait in a row and a thread shows one every second vblank, so 30 a second at even distances. The game may be AHEAD pictures in front of the screen:
   a single long picture then only uses up the stock and nobody sees it. Price: that much more time from a button to the screen (33 ms each).
   ahead.txt: another number, 0 to 2; 0 shows every picture as soon as it is done, with nothing in stock, as it was before.
   Picture k is drawn into buffer k % NFB. After it has gone to the GE the game waits until the screen has reached picture k - 1 - ahead; the buffer of k + 1 is then no longer shown (NFB = ahead + 3). */
int ahead = -1; static volatile u32 shown; static volatile int hold, held; static volatile u32 n_late; u32 n_shown, n_gap[6]; static u32 n_swaps, n_early;
static int show_thread(SceSize n, void *a) {
    u32 vc = sceDisplayGetVcount(), at = vc, t0 = vc, count = 0, next = shown;
    for (;;) {
        sceDisplayWaitVblankStart(); vc = sceDisplayGetVcount(); shown = next;                   /* the switch asked for at the last vblank is done now */
        if (hold) { held = 1; at = vc; continue; } held = 0; if (vc - at < 2) continue;
        if (vc - t0 >= 60) { fps_show = (count * 60 + (vc - t0) / 2) / (vc - t0); count = 0; t0 = vc; }
        if ((s32)(drawn - next) <= 0) { n_late++; continue; }
        next++; u32 gap = vc - at; at = vc; n_gap[gap > 5 ? 5 : gap]++; n_shown++; count++; fps_draw(next % NFB * FB_SIZE);
#ifdef BURST
        if (gap > 2) { gaps[n_gaps & 255][0] = vc; gaps[n_gaps++ & 255][1] = gap | hist[next & 63].draws << 8; }
#endif
        sceDisplaySetFrameBuf((void *)(0x04000000 + next % NFB * FB_SIZE), 512, PSP_DISPLAY_PIXEL_FORMAT_565, PSP_DISPLAY_SETBUF_NEXTFRAME);
    }
    return 0;
}
static void show_start(void) {
    extern char home[]; char h[160]; snprintf(h, sizeof h, "%s/ahead.txt", home); SceUID o = test_open(h); ahead = 2; if (o >= 0) { char t = 0; sceIoRead(o, &t, 1); sceIoClose(o); if (t >= '0' && t <= '2') ahead = t - '0'; }
    if (ahead) { SceUID t = sceKernelCreateThread("show", show_thread, 0x11, 0x1000, THREAD_ATTR_USER, 0); if (t < 0) ahead = 0; else sceKernelStartThread(t, 0, 0); }
}
static int swap_vc = -1;
/* before something else draws on the screen: show all there is, then stand still */
static void show_hold(int on) {
    if (ahead <= 0) return; if (on) while ((s32)(sent - shown) > 0) sceDisplayWaitVblankStart(); hold = on; while (on && !held) sceDisplayWaitVblankStart();
}
static void movie_run(void) {
    extern void movie_between(int); show_hold(1); u32 on = ahead > 0 ? shown : frame_no ? frame_no - 1 : 0; movie_between(on % NFB); swap_vc = -1; fps_last = fps_t0 = t_frame = sceKernelGetSystemTimeLow(); fps_n = 0; show_hold(0);
}
int movie_now(void) { if (in_frame || !started) return 0; sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT); movie_run(); return 1; }
/* the time the next picture stands for, in us: two vblanks, and what the screen had to wait for pictures that came too late (at most 50 ms in one go: down to 20 pictures a second the game keeps its speed) */
u32 show_time(void) {
    static u32 seen, debt; u32 l = n_late; debt += (l - seen) * 16683; seen = l; if (debt > 100000) debt = 100000; u32 more = debt > 16633 ? 16633 : debt; debt -= more; return 33367 + more;
}
/* The old way (ahead.txt 0). A switch takes effect with the next vblank. Two of them before it would leave the third buffer on screen, the one the GE gets next:
   so at most one switch per vblank. novsync.txt: only count, do not wait. */
static void present(void *fb) {
    static int wait = -1; if (wait < 0) { SceUID o = test_open("novsync.txt"); wait = o < 0; if (o >= 0) sceIoClose(o); }
    n_swaps++; if ((int)sceDisplayGetVcount() == swap_vc) { n_early++; if (wait) { u32 t = sceKernelGetSystemTimeLow(); sceDisplayWaitVblankStart(); idle_us += sceKernelGetSystemTimeLow() - t; } }
    sceDisplaySetFrameBuf(fb, 512, PSP_DISPLAY_PIXEL_FORMAT_565, PSP_DISPLAY_SETBUF_NEXTFRAME); swap_vc = sceDisplayGetVcount();
}
#if defined VERTLOG || defined GUARDLOG
unsigned vl_pic;
#endif
u32 n_over, busy_us; int gx_over;          /* gx_over: 1 too much work, 2 far too much (explosions) */
void gx_end(Frame *f, Ctx *c) {
    extern volatile int wd_stop; extern void report_hang(void);
    { extern volatile int exit_asked; if (exit_asked) { exit_asked = 2; sceGuFinish(); sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT); say("ending: PS button\n"); sceDisplayWaitVblankStart(); finish(); } }
    if (wd_stop == 1) { wd_stop = 2; sceGuFinish(); sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT); say("ending between two pictures\n"); report_hang(); sceDisplayWaitVblankStart(); finish(); }
    if (!in_frame) return;
    {   /* brake.txt: the work of every picture of a match takes that many percent longer; the emulator then behaves like the PSP (120) */
        static int brake = -1; if (brake < 0) { brake = 0; extern char home[]; char h[160] = {0}, b[8] = {0}; snprintf(h, sizeof h, "%s/brake.txt", home); SceUID o = test_open(h); if (o >= 0) { sceIoRead(o, b, 7); sceIoClose(o); sscanf(b, "%d", &brake); } }
        if (brake > 0 && n_draw > 300) { u32 t = sceKernelGetSystemTimeLow(), w = t - t_frame - idle_us; if (w < 200000) while (sceKernelGetSystemTimeLow() - t < w * brake / 100) ; } }
#if defined VERTLOG || defined GUARDLOG
    { extern unsigned vl_pic; vl_pic = frame_no; }
#endif
    if (skin_size) { if (skin_top) *skin_size = 0xee000000 | ((skin_top + 2047) / 2048 - 1) << 10 | 511; else *skin_kick = 0; }
    in_frame = 0; records_end(); fps_count(); sceGuFinish(); u32 now = sceKernelGetSystemTimeLow(); hist[frame_no & 63].cpu = now - t_frame; hist[frame_no & 63].busy = now - t_frame - idle_us; idle_us = 0; hist[frame_no & 63].draws = n_draw; hist[frame_no & 63].verts = n_vert;
    {   /* too much work for 30 pictures a second? Then particles and changing displays go at half rate (fast.c). load.txt: 0 never, 1 always */
        static int fix = -2; static u32 load; if (fix == -2) { fix = -1; extern char home[]; char h[160]; snprintf(h, sizeof h, "%s/load.txt", home); SceUID o = test_open(h); if (o >= 0) { char t = 0; sceIoRead(o, &t, 1); sceIoClose(o); fix = t == '1'; } }
        u32 w = hist[frame_no & 63].busy; if (w > 60000) w = 60000; busy_us = w; load += (s32)(w - load) / 8; if (load > 30500) gx_over = 1; else if (load < 26000) gx_over = 0; if (gx_over && load > 34000) gx_over = 2; else if (gx_over == 2 && load < 31500) gx_over = 1;
        if (hist[frame_no & 63].busy > 500000) load = 40000, gx_over = 2;       /* the picture a map was loaded in: the next ones are dear, everything is new */
        if (fix >= 0) gx_over = fix; n_over += !!gx_over; }
    { u32 w = sceKernelGetSystemTimeLow(); sceGuSync(GU_SYNC_FINISH, GU_SYNC_WAIT); st_wait += sceKernelGetSystemTimeLow() - w; } if (frame_no) { hist[(frame_no - 1) & 63].ge = ge_us; if (ahead < 0) show_start(); if (!ahead) { fps_draw((frame_no - 1) % NFB * FB_SIZE); present((void *)(0x04000000 + (frame_no - 1) % NFB * FB_SIZE)); } }
    { extern int movie_wanted(void); if (movie_wanted()) movie_run(); }
#ifdef DRAWLOG
    draw_log_end();
#endif
#ifdef EMUHIST
    { extern u32 emu_hist[4096][2]; static u32 was; u32 t = sceKernelGetSystemTimeLow(); if (n_draw > 15 && t - was > 1500000) { say("EMUHIST after %u ms:", (unsigned)(t - was) / 1000); for (int i = 0; i < 60; i++) { int m = 0; for (int j = 1; j < 4096; j++) if (emu_hist[j][1] > emu_hist[m][1]) m = j; if (!emu_hist[m][1]) break; say(" %x:%u", (unsigned)emu_hist[m][0], (unsigned)emu_hist[m][1]); emu_hist[m][1] = 0; } say("\n"); } if (n_draw > 15) { for (int j = 0; j < 4096; j++) emu_hist[j][1] = 0; was = t; } }
#endif
    if (n_draw) { extern void trace_picture(u32); trace_picture(n_draw); }
    { static u32 last; u32 full = n_full += n_draw != 0; if (last != full && full % 60 == 0 && full >= 480 && full <= 1140) { last = full; shot(full / 60 - 7); } }
#ifdef BURST
    { static u32 told, wait; if (n_gaps != told && ++wait == 30) { say("GAPS"); for (; told != n_gaps; told++) say(" %u:%u/%u", (unsigned)gaps[told & 255][0], (unsigned)(gaps[told & 255][1] & 255), (unsigned)(gaps[told & 255][1] >> 8)); say("\n"); wait = 0; } }
#endif
#ifdef FLASHLOG
    if (n_draw > 200 && frame_no) { static u16 pic[3][34 * 60]; static u32 no[3], k, n; static u16 *big; if (!big) big = gx_alloc(3 * 240 * 136 * 2); if (big) { u16 *z = big + k % 3 * (240 * 136); const volatile u16 *g = (const volatile u16 *)(0x44000000 + (frame_no - 1) % NFB * FB_SIZE); for (int y = 0; y < 136; y++, g += 1024) for (int x = 0; x < 240; x++) *z++ = g[x * 2]; } u16 *o = pic[k % 3]; const volatile u16 *f = (const volatile u16 *)(0x44000000 + (frame_no - 1) % NFB * FB_SIZE + 4 * 1024); for (int y = 0; y < 34; y++, f += 8 * 512) for (int x = 0; x < 60; x++) *o++ = f[x * 8 + 4]; no[k % 3] = frame_no - 1; k++;
      if (k > 2) { const u16 *a = pic[k % 3], *b = pic[(k + 1) % 3], *d = pic[(k + 2) % 3]; int bad = 0; for (int i = 0; i < 34 * 60; i++) { int ab = 0, bd = 0, ad = 0; for (int q = 0; q < 16; q += q ? 6 : 5) { int m = q == 5 ? 63 : 31, sh = q == 5 ? 1 : 0, A = (a[i] >> q & m) >> sh, B = (b[i] >> q & m) >> sh, C = (d[i] >> q & m) >> sh; if (abs(A - B) > ab) ab = abs(A - B); if (abs(B - C) > bd) bd = abs(B - C); if (abs(A - C) > ad) ad = abs(A - C); } bad += ab > 5 && bd > 5 && ad < 4; }
        if (bad > 220 && n++ < 60) { u32 at = no[(k + 1) % 3]; say("FLASH picture %u: %d of 2040;", (unsigned)at, bad); for (u32 i = fl_n > 256 ? fl_n - 256 : 0; i < fl_n; i++) if (fl_ev[i & 255].pic + 4 > at) if (fl_ev[i & 255].what != 'S' && fl_ev[i & 255].what != 'f') say(" %u%c%x/%x", (unsigned)fl_ev[i & 255].pic, (int)fl_ev[i & 255].what, (unsigned)fl_ev[i & 255].data, (unsigned)fl_ev[i & 255].clut); say("\n");
          if (big && n <= 12) { extern char home[]; char h[160]; snprintf(h, sizeof h, "%s/flash%u.raw", home, (unsigned)n); SceUID w = sceIoOpen(h, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); for (int i = 0; i < 3; i++) sceIoWrite(w, big + (k + i) % 3 * (240 * 136), 240 * 136 * 2); sceIoClose(w); } } } }
#endif
#ifdef BURST                                                   /* series of 60 pictures that follow each other, in half size, to look for things that come and go: burst<n>.raw */
    { static u32 match, no; static u16 *m; static int k = -1; if (n_draw > 200) match++; if (k < 0 && match % 260 == 150 && n_draw > 200) { void *q = 0; int z; if (sceKernelVolatileMemTryLock(0, &q, &z) >= 0 && q) { m = q; k = 0; say("BURST %u starts at picture %u\n", (unsigned)no, (unsigned)frame_no); } }
      if (k >= 0) { const volatile u16 *f = (const volatile u16 *)(0x44000000 + (frame_no - 1) % NFB * FB_SIZE); u16 *o = m + k * (240 * 136); for (int y = 0; y < 136; y++, f += 1024) for (int x = 0; x < 240; x++) *o++ = f[x * 2];
        if (++k == 60) { extern char home[]; char h[160]; snprintf(h, sizeof h, "%s/burst%u.raw", home, (unsigned)no++); SceUID o = sceIoOpen(h, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); for (int i = 0; i < 60; i++) sceIoWrite(o, m + i * (240 * 136), 240 * 136 * 2); sceIoClose(o); k = -1; match++; sceKernelVolatileMemUnlock(0); say("BURST written\n"); } } }
#endif

#ifdef NOGE
    if (n_draw > 300) { u32 *l = (u32 *)lists[frame_no & 1]; l[0] = 0x0f000000; l[1] = 0x0c000000; }      /* the graphics chip gets nothing to do: how much does it slow down the CPU? */
#endif
    sceKernelDcacheWritebackAll(); sent = frame_no; ge_start = sceKernelGetSystemTimeLow(); sceGuSendList(GU_TAIL, lists[frame_no & 1], 0); unsent = 0; u32 mine = frame_no++; { extern u32 pic_no; pic_no = frame_no; }
    /* far enough ahead? While loading a second thread draws too: everyone waits for his own picture, otherwise the more important one takes every free place */
    if (ahead > 0) { u32 w = sceKernelGetSystemTimeLow(); while ((s32)(mine - shown) > ahead + 1) sceDisplayWaitVblankStart(); gate_us = sceKernelGetSystemTimeLow() - w; }
    {   /* The loading screen (thread 3d25b8, more important than the one that loads) has four pictures and goes on to the next after drawing each of them four times.
           Every other one is left out: 30 a second are shown and the picture changes 15 times a second (12.5 on the PS2). */
        extern int kernel_in_main(void); volatile u32 *load = (u32 *)(0x6f7180 + 0x08800000);
        if (ahead > 0 && load[7] && !kernel_in_main()) { load[6] += 1; for (int i = 0; i < 2 && load[7]; i++) sceDisplayWaitVblankStart(); } }
    t_frame = sceKernelGetSystemTimeLow();
}
u32 gx_pictures(void) { return n_full; }
void gx_report(void) {
    say("Media Engine: %u pictures, waited for it %u us each, at most %u; %u words of commands in all; checked %u, different %u; skinned points checked %u, different %u, the others off by %f at most\n", (unsigned)me_pics, (unsigned)(me_pics ? me_waits / me_pics : 0), (unsigned)me_wait_max, (unsigned)n_words, (unsigned)n_check, (unsigned)n_differ, (unsigned)n_skin_checked, (unsigned)n_skin_bad, skin_off);
    prof_end();
#ifdef WHY
    if (kept) { u32 n = 0, by = 0, lit = 0, small = 0, twin = 0, twinb = 0, young = 0, youngb = 0;
        for (int i = 0; i < NKEPT; i++) { Kept *k = kept + i; if (!k->v || frame_no - k->used > 10) continue; u32 sh = (k->fmt >> 24 & 15) == 2, z = k->n * (sh ? 12 : 20); n++; by += z; lit += (k->fmt >> 4 & 15) != 0; small += sh; if (frame_no - k->born < 40) { young++; youngb += z; }
            for (int a = 0; a < i; a++) { Kept *o = kept + a; if (!o->v || frame_no - o->used > 10 || o->n != k->n) continue; if (o->pc == k->pc) { twin++; twinb += z; break; } } }
        say("kept in use: %u sets %u bytes; with normals %u, short places %u; same place twice %u (%u bytes), younger than 40 pictures %u (%u bytes)\n", (unsigned)n, (unsigned)by, (unsigned)lit, (unsigned)small, (unsigned)twin, (unsigned)twinb, (unsigned)young, (unsigned)youngb); }
#endif
    { extern void snd_report(void); snd_report(); } say("pictures %u, textures converted %u, dropped draws %u, longest GE time %u us, free heap %u\n", (unsigned)frame_no, (unsigned)n_tex, (unsigned)n_drop, (unsigned)ge_max, (unsigned)sceKernelTotalFreeMemSize());
    say("switches of the picture: %u, %u of them in the same vblank as the one before\n", (unsigned)n_swaps, (unsigned)n_early);
    say("land: %u pictures from the table, %u blocks the long way\n", (unsigned)n_land_pics, (unsigned)n_land_slow); say("runs: %u with %u shapes, %u shapes one by one\n", (unsigned)n_runs, (unsigned)n_run_shapes, (unsigned)n_run_not);
    say("cut near the camera: %u triangles in %u pictures, no room %u times\n", (unsigned)n_cut_tri, (unsigned)n_cut_pics, (unsigned)n_cut_full);
    say("lights: %u, %u of them worked out\n", (unsigned)n_lights_in, (unsigned)n_lights_out);
    { extern u32 n_emitters, n_emitters_saved; say("emitters: %u turns, %u left out\n", (unsigned)n_emitters, (unsigned)n_emitters_saved); } say("shapes on the short way: %u draws, %u geometries on the long way, %u strips, made room %u times\n", (unsigned)n_fastdraw, (unsigned)n_slowgeo, (unsigned)n_strips, (unsigned)n_packs); say("vertices of a picture: %u KB of the video memory, %u KB beside it\n", (unsigned)vpool_n / 1024, (unsigned)pool_n / 1024); say("vertices kept: %u KB in the video memory, %u moved there later, %u searches for old ones\n", (unsigned)in_vram.bytes / 1024, (unsigned)n_moved, (unsigned)n_sweeps); say("fast textures: %u made, %u bytes\n", (unsigned)n_fast, (unsigned)tex_fast_bytes); say("pool %u; kept: %u converted, %u reused, %u hidden, %u flushes, %u bytes, %u without a place, %u sweeps\n", (unsigned)pool_n, (unsigned)n_kept, (unsigned)n_hit, (unsigned)n_hidden, (unsigned)n_flush, (unsigned)cache_n, (unsigned)n_nokeep, (unsigned)n_sweeps);
    for (u32 i = frame_no > 20 ? frame_no - 20 : 0; i + 1 < frame_no; i++) say("  picture %u: %u us since the last one, busy %u us, GE %u us, %u draws, %u vertices\n", (unsigned)i, (unsigned)hist[i & 63].cpu, (unsigned)hist[i & 63].busy, (unsigned)hist[i & 63].ge, (unsigned)hist[i & 63].draws, (unsigned)hist[i & 63].verts);
}
