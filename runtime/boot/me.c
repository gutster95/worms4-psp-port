/* The part that runs on the Media Engine: no libc, no system calls, no VFPU. Without it (PPSSPP, nome.txt) the main CPU runs the same code. */
#include <pspkernel.h>
#include <psppower.h>
#include "me-core.h"
#include "me.h"
#include "snd.h"
static inline me_u32 fbits(float f) { union { float f; me_u32 u; } x; x.f = f; return x.u >> 8; }
static inline float part(float a) { float t = a - (float)(int)a; return t < 0 ? t + 1 : t; }
/* The four sides of the view and the plane behind the eye in the space of the model, by columns; [5..9] the absolute values */
static void planes_of(float q[10][4], const float *m, const float *p) {
    for (int i = 0; i < 4; i++) {
        float x = m[i * 3] * p[0] + m[i * 3 + 1] * p[4] + m[i * 3 + 2] * p[8], y = m[i * 3] * p[1] + m[i * 3 + 1] * p[5] + m[i * 3 + 2] * p[9], w = m[i * 3] * p[3] + m[i * 3 + 1] * p[7] + m[i * 3 + 2] * p[11];
        if (i == 3) { x += p[12]; y += p[13]; w += p[15]; }
        q[0][i] = w + x; q[1][i] = w - x; q[2][i] = w + y; q[3][i] = w - y; q[4][i] = w; for (int k = 0; k < 5; k++) q[5 + k][i] = __builtin_fabsf(q[k][i]);
    }
}
static inline int outside(float q[10][4], const float *c, const float *e) {
    for (int k = 0; k < 5; k++) { const float *a = q[k], *b = q[5 + k]; if (a[3] + a[0] * c[0] + a[1] * c[1] + a[2] * c[2] + b[0] * e[0] + b[1] * e[1] + b[2] * e[2] < 0) return 1; } return 0;
}
/* Skinned points, 24 bytes each for the GE: texture, colour, normal, place. The normal follows the heavier bone and is rounded down, as the vector unit of the main CPU does it. */
static inline me_u32 byte_of(float a) { int i = (int)(a + 128.0f); return (i < 0 ? 0 : i > 255 ? 255 : i) - 128 & 255; }
static void skin_points(me_u32 *o, const SkinV *v, me_u32 n, const float *bones, int engine) {
    for (me_u32 i = 0; i < n; i++, v++, o += 6) {
        if (engine && !(i & 63)) snd_poll();
        const float *b = bones + v->b * 16, *m = b; float x = v->x, y = v->y, z = v->z, w = v->w, X = b[0] * x + b[4] * y + b[8] * z + b[12], Y = b[1] * x + b[5] * y + b[9] * z + b[13], Z = b[2] * x + b[6] * y + b[10] * z + b[14];
        if (v->a != v->b || w != 1) { const float *a = bones + v->a * 16; float u = 1 - w; if (w < 0.5f) m = a;
            X = X * w + (a[0] * x + a[4] * y + a[8] * z + a[12]) * u; Y = Y * w + (a[1] * x + a[5] * y + a[9] * z + a[13]) * u; Z = Z * w + (a[2] * x + a[6] * y + a[10] * z + a[14]) * u; }
        me_u32 c = v->normal, k = 0x7f0000; if (!(c >> 24)) { float r = (int8_t)c, s = (int8_t)(c >> 8), t = (int8_t)(c >> 16); k = byte_of(m[0] * r + m[4] * s + m[8] * t) | byte_of(m[1] * r + m[5] * s + m[9] * t) << 8 | byte_of(m[2] * r + m[6] * s + m[10] * t) << 16; }
        o[0] = v->uv; o[1] = 0xffffffff; o[2] = k; ((float *)o)[3] = X; ((float *)o)[4] = Y; ((float *)o)[5] = Z;
    }
}
static void skin_check(const me_u32 *p, MeResult *r) {         /* mecheck.txt: the main CPU computes the points as well and looks at what is in the memory */
    me_u32 t[6]; const volatile me_u32 *q = (const volatile me_u32 *)(p[1] | 0x40000000);
    for (me_u32 i = 0; i < p[3]; i++, q += 6) { skin_points(t, (const SkinV *)p[2] + i, 1, (const float *)(p + W_SKIN), 0); int bad = q[0] != t[0] || q[1] != t[1];
        for (int k = 0; k < 24; k += 8) { int d = (int8_t)(q[2] >> k) - (int8_t)(t[2] >> k); bad |= d > 1 || d < -1; }      /* the last bit may differ, the two processors round differently */
        for (int k = 3; k < 6; k++) { union { me_u32 u; float f; } a, b; a.u = q[k]; b.u = t[k]; float d = __builtin_fabsf(a.f - b.f); if (!(d < 0.01f)) bad = 1; else if (d > r->skin_off) r->skin_off = d; }
        r->skinned++; r->skin_bad += bad; }
}
#define BASE_AND(cmd, a) { me_u32 x = (me_u32)(a); *o++ = 0x10000000 | (x >> 8 & 0x0f0000); *o++ = (me_u32)(cmd) << 24 | (x & 0xffffff); }
#ifdef VERTLOG
/* what the vertices of a picture are: sets with their size on the screen */
void say(const char *f, ...); extern unsigned vl_pic; static struct { me_u32 v, n, type, px, dist, times; } vl[1500]; static int vl_n;
static void vert_note(const Strip *b, const float *m, const float *p) {
    float x = m[0] * b->c[0] + m[3] * b->c[1] + m[6] * b->c[2] + m[9], y = m[1] * b->c[0] + m[4] * b->c[1] + m[7] * b->c[2] + m[10], z = m[2] * b->c[0] + m[5] * b->c[1] + m[8] * b->c[2] + m[11];
    float w = x * p[3] + y * p[7] + z * p[11] + p[15], r = __builtin_sqrtf(b->e[0] * b->e[0] + b->e[1] * b->e[1] + b->e[2] * b->e[2]) * __builtin_sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), px = w > 1 ? r * p[0] / w * 240 : 9999;
    if (vl_n < 1500) { vl[vl_n].v = (me_u32)b->v; vl[vl_n].n = b->n; vl[vl_n].type = b->type; vl[vl_n].px = px > 9999 ? 9999 : (me_u32)px; vl[vl_n].dist = w > 0 ? (me_u32)w : 0; vl_n++; }
}
static void vert_say(void) { if (vl_pic % 100 == 50) for (int i = 0; i < vl_n; i++) say("VL %u %x %u %u %x %u %u\n", vl_pic, (unsigned)vl[i].v, (unsigned)(vl[i].n >> 16), (unsigned)(vl[i].n & 0xffff), (unsigned)vl[i].type, (unsigned)vl[i].px, (unsigned)vl[i].dist); vl_n = 0; }
#define VN(b, m) vert_note(b, m, proj)
#else
#define VN(b, m)
#define vert_say()
#endif
/* Never read behind a record: the next line may not have been sent yet, and once in the cache its old content would stay.
   shift: added to every address written to (check run of the main CPU into other memory). engine: waits for records not yet there. */
void me_work(const me_u32 *p, volatile MeShared *s, me_u32 shift, int engine, MeResult *r) {
    volatile me_u32 *o = 0, *from = 0; float proj[16], planes[10][4]; const me_u32 *head = 0; int planes_ok = 0, head_new = 0, scaled = 0; me_u32 l_state = 0, l_light = 0, hidden = 0, verts = 0, words = 0; float lu = 0, lv = 0; me_u32 end = engine ? s->end : 0;
    for (;;) {
        while (engine && ((me_u32)p >= end || (me_u32)(p + (*p >> 8)) > end)) { for (int i = 0; i < 30; i++) asm volatile("nop"); if (s->quit) return; snd_poll(); end = s->end; s->at = (me_u32)p; s->saw = (me_u32)p < end ? *p : 0; }
        if (engine) snd_poll();
        me_u32 kind = *p & 255; const float *f = (const float *)p;
        if (kind == R_LAST) break;
        switch (kind) {
        case R_START: o = from = (volatile me_u32 *)((p[1] | 0x40000000) + shift); l_state = l_light = 0; scaled = 0; head_new = head != 0; break;
        case R_END: if (o) { *o++ = 0x0b000000; words += o - from; } o = 0; break;
        case R_PROJ: for (int i = 0; i < 16; i++) proj[i] = f[1 + i]; planes_ok = 0; *o++ = 0x3e000000; for (int i = 0; i < 16; i++) *o++ = 0x3f000000 | fbits(proj[i]); break;
        case R_HEAD: head = p; planes_ok = 0; head_new = 1; break;
        case R_SKIN: if (shift) { skin_check(p, r); break; } skin_points((me_u32 *)p[1], (const SkinV *)p[2], p[3], (const float *)(p + W_SKIN), engine); if (engine) meLibDcacheWritebackInvalidateRange(p[1], (p[3] * 24 + 63) & ~63u); break;
        case R_FORGET: if (engine) meLibDcacheWritebackInvalidateAll(); break;
        case R_RUN: {                                          /* shapes that follow each other with the same matrix */
            const me_u32 *e = p + W_RUN; const float *sc = f + 3, *h = f + 6; float q[10][4]; int first = 1; planes_of(q, h, proj); if (head) head_new = 1;
            for (int n = p[2]; n > 0; n--, e += 3) {
                const Strip *b = (const Strip *)e[1];
                for (int c = e[2]; c > 0; c--, b++) {
                    if (outside(q, b->c, b->e)) { hidden++; continue; } verts += b->n & 0xffff; VN(b, h);
                    if (e[0] != l_state) { l_state = e[0]; BASE_AND(0x0a, l_state) }
                    if (first) {
                        first = 0; if (p[1] != l_light) { l_light = p[1]; BASE_AND(0x0a, l_light) }
                        if (!scaled) { *o++ = 0x48000000 | fbits(8); *o++ = 0x49000000 | fbits(8); } if (!scaled || lu != -8 || lv != -8) { *o++ = 0x4a000000 | fbits(-8); *o++ = 0x4b000000 | fbits(-8); lu = lv = -8; } scaled = 1;
                        *o++ = 0x3a000000; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) *o++ = 0x3b000000 | fbits(i < 3 ? h[i * 3 + k] * sc[i] : h[9 + k]);
                    }
                    *o++ = 0x12000000 | b->type; if (b->index) BASE_AND(0x02, b->index) BASE_AND(0x01, (me_u32)b->v) *o++ = 0x04000000 | b->n;
                }
            } } break;
        case R_STRIPS: case R_DRAW: case R_BOXDRAW: {
            const Strip *b = 0; int count = 1; me_u32 v = p[1], type = p[2], pn = 0, index = 0; if (kind == R_STRIPS) { b = (const Strip *)p[1]; count = p[2]; } else { pn = p[3]; index = p[4]; }
            if (!planes_ok && kind != R_DRAW) { planes_of(planes, (const float *)head + 8, proj); planes_ok = 1; }
            for (; count > 0; count--, b++) {
                if (kind == R_STRIPS) { v = (me_u32)b->v; type = b->type; pn = b->n; index = b->index; if (outside(planes, b->c, b->e)) { hidden++; continue; } verts += b->n & 0xffff; VN(b, (const float *)head + 8); }
                else if (kind == R_BOXDRAW && outside(planes, f + 5, f + 9)) { hidden++; continue; }
                if (head_new) {
                    head_new = 0; const float *h = (const float *)head;
                    if (head[1] != l_state) { l_state = head[1]; BASE_AND(0x0a, l_state) } if (head[2] != l_light) { l_light = head[2]; BASE_AND(0x0a, l_light) }
                    float u = part(h[3]) - 8, w = part(h[4]) - 8; if (!scaled) { *o++ = 0x48000000 | fbits(8); *o++ = 0x49000000 | fbits(8); } if (!scaled || u != lu || w != lv) { *o++ = 0x4a000000 | fbits(u); *o++ = 0x4b000000 | fbits(w); lu = u; lv = w; } scaled = 1;
                    *o++ = 0x3a000000; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) *o++ = 0x3b000000 | fbits(i < 3 ? h[8 + i * 3 + k] * h[5 + i] : h[17 + k]);
                }
                *o++ = 0x12000000 | type; if (index) BASE_AND(0x02, index) BASE_AND(0x01, v) *o++ = 0x04000000 | pn;
            }
        } }
        p += *p >> 8;
    }
    vert_say();     r->hidden = hidden; r->verts = verts; r->words = words;
}

/* ---------- starting, stopping, handing over ---------- */
static MeShared shared __attribute__((aligned(64))); int me_on, me_check;
#define SH ((volatile MeShared *)(0x40000000 | (me_u32)&shared))
__attribute__((noinline, aligned(4))) void meLibOnProcess(void) {
    volatile MeShared *s = SH; me_u32 seen = 0; s->alive = 1; meLibSync();
    while (!s->quit) {
        if (s->seq == seen) { s->beat++; snd_poll(); for (int i = 0; i < 100; i++) asm volatile("nop"); continue; }
        seen = s->seq; meLibDcacheWritebackInvalidateAll(); MeResult r = {0, 0, 0}; me_work((const me_u32 *)s->start, s, 0, 1, &r); s->hidden = r.hidden; s->verts = r.verts; s->words = r.words; meLibSync(); s->done = seen; meLibSync();
    }
    s->halted = 1; meLibSync(); meLibHalt();
}
void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
void me_init(void) {
    { SceUID o = sceIoOpen("mecheck.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); me_check = 1; } }
    SceUID o = sceIoOpen("nome.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); say("Media Engine: switched off\n"); return; }
    if (sceIoDevctl("kemulator:", 3, 0, 0, 0, 0) == 0) { say("Media Engine: not in the emulator\n"); return; }
    sceKernelDcacheWritebackInvalidateAll(); int r = meLibDefaultInit(); if (r >= 0) for (int i = 0; i < 1000 && !SH->alive; i++) sceKernelDelayThread(1000);
    me_on = r >= 0 && SH->alive; say("Media Engine: start %d, %s\n", r, me_on ? "running" : "NO ANSWER"); if (me_on) scePowerLock(0);
}
void me_stop(void) { if (!me_on) return; me_on = 0; SH->quit = 1; int i = 0; for (; i < 100 && !SH->halted; i++) sceKernelDelayThread(1000); say("Media Engine: %s\n", SH->halted ? "halted" : "DOES NOT HALT"); }
void me_begin(const me_u32 *stream) { SH->start = SH->end = (me_u32)stream; asm volatile("sync"); SH->seq++; }
void me_publish(const me_u32 *end) { SH->end = (me_u32)end; }
int me_wait(MeResult *r) { me_u32 t = sceKernelGetSystemTimeLow(); while (SH->done != SH->seq) if (sceKernelGetSystemTimeLow() - t > 500000) { const me_u32 *w = (const me_u32 *)(SH->at | 0x40000000); say("Media Engine: stream %08x to %08x, waits at %08x and reads %08x; memory there %08x %08x %08x %08x, before %08x %08x %08x %08x\n", (unsigned)SH->start, (unsigned)SH->end, (unsigned)SH->at, (unsigned)SH->saw, (unsigned)w[0], (unsigned)w[1], (unsigned)w[2], (unsigned)w[3], (unsigned)w[-4], (unsigned)w[-3], (unsigned)w[-2], (unsigned)w[-1]); return 0; } r->hidden = SH->hidden; r->verts = SH->verts; r->words = SH->words; return 1; }
