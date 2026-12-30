/* The mixer. Runs on the Media Engine (no libc, no system calls, no VFPU), or in the audio thread of the main CPU where there is none.
   It reads the samples uncached: the main CPU loads new ones all the time. No envelopes: the game asks for flat ones only. */
#include "snd.h"
SndShared snd_shared __attribute__((aligned(64)));
typedef struct { uint32_t gen, addr, off, k, frac; int32_t h1, h2, a, b; uint32_t idx, over, played; int16_t d[28]; } Dec;
static Dec dec[NV] __attribute__((aligned(64))); static int32_t acc[SND_N * 2 + 16] __attribute__((aligned(64)));
static const int16_t K0[16] = {0, 60, 115, 98, 122}, K1[16] = {0, 0, -52, -55, -60};
static inline int32_t clip(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
/* 0: nothing there (end, or a stream whose next piece has not come yet) */
static int block(Dec *d, volatile VCtl *c) {
    uint32_t at;
    if (c->buf) {
        volatile VStream *s = &SND->stream[c->buf - 1]; uint32_t t = s->total, ilv = s->ilv; if (!t) { d->over = 1; return 0; }
        if (d->off >= (d->k % t == t - 1 ? s->last : ilv)) { d->off = 0; d->k++; if (!c->loop && d->k % t == 0) { d->over = 1; return 0; } }
        if (d->k >= s->avail) return 0;
        at = s->base + (d->k & 1) * s->half + c->ch * ilv + d->off; d->off += 16;
    } else { if (d->addr >= c->end) { if (!c->loop || c->loopstart >= c->end) { d->over = 1; return 0; } d->addr = c->loopstart; } at = d->addr; d->addr += 16; }
    const volatile uint32_t *p = (const volatile uint32_t *)(at | 0x40000000); uint32_t w[4]; for (int i = 0; i < 4; i++) w[i] = p[i];
    if (!c->buf && (w[0] >> 8 & 1)) { if (!c->loop) d->addr = c->end; else d->addr = c->loopstart; if ((w[0] >> 8 & 7) == 7 && !c->loop) { d->over = 1; return 0; } }
    int sh = w[0] & 15, f = w[0] >> 4 & 15; int32_t h1 = d->h1, h2 = d->h2, k0 = K0[f], k1 = K1[f]; uint32_t x = w[0] >> 16; int have = 4;
    for (int i = 0, q = 1; i < 28; i++) { if (!have) { x = w[q++]; have = 8; } int32_t v = ((int32_t)(x << 28) >> 16) >> sh; x >>= 4; have--; v = clip(v + ((h1 * k0 + h2 * k1 + 32) >> 6)); h2 = h1; h1 = v; d->d[i] = v; }
    d->h1 = h1; d->h2 = h2; d->idx = 0; d->played += 16; return 1;
}
static void voice(int v) {
    volatile VCtl *c = &SND->ctl[v]; volatile VSt *st = &SND->st[v]; Dec *d = &dec[v]; if (!c->on) return;
    uint32_t gen = c->gen; if (d->gen != gen) { d->gen = gen; d->addr = c->start; d->k = c->buf ? c->start : 0; d->off = d->frac = d->over = d->played = 0; d->h1 = d->h2 = d->a = d->b = 0; d->idx = 28; }
    uint32_t step = c->step; int32_t vl = c->vl, vr = c->vr;
    if (!c->paused && !d->over && step) {
        uint32_t frac = d->frac; int32_t a = d->a, b = d->b, *o = acc;
        for (int i = 0; i < SND_N; i++, o += 2) {
            while (frac >= 65536) { if (d->idx >= 28 && !block(d, c)) goto out; frac -= 65536; a = b; b = d->d[d->idx++]; }
            int32_t s = a + ((b - a) * (int32_t)(frac >> 2) >> 14); o[0] += s * vl >> 14; o[1] += s * vr >> 14; frac += step;
        }
    out: d->frac = frac; d->a = a; d->b = b;
    }
    st->k = d->k; st->pos = d->played; st->ended = d->over; st->gen = gen;
}
void snd_poll(void) {
    volatile SndShared *s = SND; uint32_t n = s->done; if (n == s->want) return;
    for (int i = 0; i < SND_N * 2; i++) acc[i] = 0;
    for (int v = 0; v < NV; v++) voice(v);
    volatile uint32_t *o = (volatile uint32_t *)s->out[n % SND_BLOCKS]; for (int i = 0; i < SND_N; i++) o[i] = (clip(acc[i * 2]) & 0xffff) | (uint32_t)clip(acc[i * 2 + 1]) << 16;
    asm volatile("sync"); s->done = n + 1;
}
