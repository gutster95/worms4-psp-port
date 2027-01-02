/* Stands in for the sound driver on the PS2's I/O processor (CODA_SAL_Driver): takes the library's lists of commands and answers with its status.
   Voices are played by the mixer (snd.c, on the Media Engine); a thread here loads banks and the pieces of streams. */
#include "boot.h"
#include <string.h>
#include <pspaudio.h>
#include <pspsuspend.h>
#include "snd.h"
#include "me.h"
extern u32 node_call(u32 a, u32 b, u32 fn); extern int disc_file(const char *name, u32 *lbn, u32 *size);
int snd_quiet; extern volatile int movie_on;
static u32 *out, msgs, cur, ticks;
static void begin(u32 id) { cur = 0; out[0] = id; msgs++; }
static void put(u32 v) { out[2 + cur++] = v; }
static void done(void) { out[1] = cur; out += 2 + cur; }
#define L(i) ((u32)(u16)p[i] << 16 | (u16)p[(i) + 1])
#define W(i) ((u32)(u16)p[i])

typedef struct { u32 used, lbn, size, start, len; } SFile;
typedef struct { volatile u32 active, state, mode; u32 spu, size, file, master, ch, ilv, valid, start; SFile src; volatile u32 loaded; volatile int loop, told; } SBuf;      /* master: number + 1 of the buffer whose stream this one is a channel of; state 0 filling, 1 playing, 2 finished */
typedef struct { u32 buf, addr, loopstart, loopend, len, offset, pitch, state, have, next[4]; } SVoice;       /* buf: number + 1; commands 9 and 10, sounds one after the other: have 1: one is set, 2: next[] follows it */
#define NFILE 256
static SFile file[NFILE]; static SBuf buf[NB]; static SVoice voice[NV]; static u32 nbuf = 8, spu_mem, iop_next = 0x100000; static SceUID wake;
#define SPU_SIZE 0x200000u
#define CTL(v) (&SND->ctl[v])
static u32 root(u32 b) { return buf[b].master ? buf[b].master - 1 : b; }
static void sync_out(void) { asm volatile("sync"); }

/* ---------- loading ---------- */
static u32 n_late, n_pieces, load_us, n_bad; static SceUID iso, rec = -1;          /* opened by the game's thread: relative names mean nothing to a new one */
static int load(const SFile *f, u32 at, u32 n, u32 spu) {
    if (spu >= SPU_SIZE) return 0; if (n > SPU_SIZE - spu) n = SPU_SIZE - spu;
    u32 t = sceKernelGetSystemTimeLow(); sceIoLseek32(iso, f->lbn * 2048 + f->start + at, PSP_SEEK_SET); int r = sceIoRead(iso, (void *)(spu_mem + spu), n); sceKernelDcacheWritebackInvalidateRange((void *)(spu_mem + spu), n); load_us += sceKernelGetSystemTimeLow() - t; if (r != (int)n && n_bad++ < 5) say("sound: loading %u bytes gave %x\n", (unsigned)n, (unsigned)r); return r;
}
static int refill(void) {                                     /* one piece for a stream that needs one */
    for (u32 b = 0; b < NB; b++) { SBuf *q = &buf[b]; volatile VStream *s = &SND->stream[b]; if (!q->active || q->mode == 4 || !s->total) continue;
        u32 least = ~0u, k = s->avail; for (int v = 0; v < NV; v++) if (CTL(v)->on && CTL(v)->buf == b + 1) { u32 a = SND->st[v].gen == CTL(v)->gen ? SND->st[v].k : CTL(v)->start; if (a < least) least = a; }
        if (least == ~0u) least = q->start; if (k >= least + 2 || (!q->loop && k >= s->total)) continue;
        if (k == least && k != q->start) n_late++;
        SFile f = q->src; u32 i = k % s->total, at = i * s->half, n = s->half, st = q->loaded; if (at + n > f.len) n = f.len - at;
        load(&f, at, n, q->spu + (k & 1) * s->half); n_pieces++; if (q->active && q->loaded == st) { s->avail = k + 1; if (!q->state) q->state = 1; }
        return 1; }
    return 0;
}
static int loader(SceSize n, void *a) {
    for (;;) { while (refill()); int busy = 0;
        for (u32 b = 0; b < NB; b++) { SBuf *q = &buf[b]; if (!q->active || q->mode != 4 || q->state) continue; busy = 1; SFile f = q->src; u32 at = q->loaded, k = f.len - at; if (k > 0x10000) k = 0x10000;
            if (k) load(&f, at, k, q->spu + at); if (q->active && q->mode == 4 && q->loaded == at) { q->loaded = at + k; if (at + k >= f.len) q->state = 2; } break; }
        if (!busy) sceKernelWaitSema(wake, 1, &(SceUInt){20000}); }
    return 0;
}
static int player(SceSize n, void *a) {
    /* the output that goes to the hardware as it is: the usual channels are mixed once more in the kernel, 7 % of the CPU */
    int ch = sceAudioSRCChReserve(SND_N, 44100, 2), plain = ch < 0; if (plain) ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, SND_N, PSP_AUDIO_FORMAT_STEREO); int engine = me_on; u32 at = 0; say("sound: output %x, mixed by the %s\n", ch, engine ? "Media Engine" : "main CPU");
    for (;;) { SND->want = at + SND_BLOCKS - 1; sync_out(); u32 t = sceKernelGetSystemTimeLow();
        while (SND->done == at) { if (!engine) { snd_poll(); continue; } if (!me_on) sceKernelExitDeleteThread(0); sceKernelDelayThread(500); if (sceKernelGetSystemTimeLow() - t > 2000000) { say("sound: no block from the Media Engine\n"); sceKernelExitDeleteThread(0); } }
        if (plain) sceAudioOutputBlocking(ch, movie_on ? 0 : PSP_AUDIO_VOLUME_MAX, (void *)SND->out[at % SND_BLOCKS]); else sceAudioSRCOutputBlocking(movie_on ? 0 : PSP_AUDIO_VOLUME_MAX, (void *)SND->out[at % SND_BLOCKS]); if (rec >= 0) sceIoWrite(rec, (void *)SND->out[at % SND_BLOCKS], SND_N * 4); at++; }
    return 0;
}
int snd_has_memory(void) { return spu_mem != 0; }
void snd_start(void) {
    if (spu_mem) return; void *m = 0; int size = SPU_SIZE, r = sceKernelAllocPartitionMemory(2, "spu", PSP_SMEM_High, SPU_SIZE + 64, 0);      /* not the volatile 4 MB: the PSP's own dialogs (savegames, keyboard) hang without them */
    if (r >= 0) m = (void *)(((u32)sceKernelGetBlockHeadAddr(r) + 63) & ~63u);
#ifdef TRACEC                                                 /* no room beside the trace; PPSSPP only */
    if (!m) { extern int sceKernelVolatileMemTryLock(int, void **, int *); int z; if (sceKernelVolatileMemTryLock(0, &m, &z) < 0) m = 0; }
#endif
    say("sound memory: %x, %p, %x bytes\n", r, m, size); if (!m) { snd_quiet = 1; return; } memset(m, 0, SPU_SIZE); sceKernelDcacheWritebackInvalidateRange(m, SPU_SIZE); spu_mem = (u32)m;
    iso = sceIoOpen("disc/disc.iso", PSP_O_RDONLY, 0); rec = test_open("snddump.txt"); if (rec >= 0) { sceIoClose(rec); rec = sceIoOpen("sound.raw", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); }
    sceKernelDcacheWritebackInvalidateRange(&snd_shared, sizeof snd_shared); wake = sceKernelCreateSema("snd", 0, 0, 1, 0);
    SceUID t = sceKernelCreateThread("load", loader, 0x17, 0x2000, THREAD_ATTR_USER, 0); sceKernelStartThread(t, 0, 0); t = sceKernelCreateThread("sound", player, 0x10, 0x2000, THREAD_ATTR_USER, 0); sceKernelStartThread(t, 0, 0);
}
void snd_report(void) { say("sound: %u blocks, %u pieces of streams, %u too late, loading %u ms in all\n", (unsigned)SND->done, (unsigned)n_pieces, (unsigned)n_late, (unsigned)(load_us / 1000)); }

/* ---------- buffers and voices ---------- */
static void buf_stop(u32 b) { b = root(b); buf[b].active = 0; buf[b].state = 0; SND->stream[b].total = 0; }
static void buf_start(u32 b, int loop, u32 offset) {
    b = root(b); SBuf *q = &buf[b]; if (q->active) return; volatile VStream *s = &SND->stream[b]; u32 half = q->size / 2, ilv = q->ilv ? q->ilv : half; if (!half) return;
    q->src = file[q->file % NFILE]; if (!q->src.used || !q->src.len) return; u32 total = (q->src.len + half - 1) / half;
    s->total = 0; sync_out(); s->base = spu_mem + q->spu; s->half = half; s->ilv = ilv; s->last = q->valid > 1 ? q->valid : q->ilv ? ilv : q->src.len - (total - 1) * half;
    q->start = offset / half % total; s->avail = q->start; q->loop = loop; q->mode = 0; q->state = 0; q->loaded++; sync_out(); s->total = total; sync_out(); q->active = 1; sceKernelSignalSema(wake, 1);
}
static void set_step(u32 v) { u32 p = voice[v].pitch; if (p > 0x3fff) p = 0x3fff; CTL(v)->step = p * 17 + (p * 27198 >> 16); }      /* 0x1000 is 48 kHz, the output has 44.1 */
static void v_start(u32 v, int loop) {
    SVoice *q = &voice[v]; volatile VCtl *c = CTL(v); if (c->on && c->paused) { c->paused = 0; c->loop = loop; return; }
    c->on = 0; sync_out(); c->loop = loop; c->paused = 0; set_step(v);
    if (q->buf) { u32 b = q->buf - 1, r = root(b); buf_start(b, loop, q->offset); c->buf = r + 1; c->ch = buf[b].ch; c->start = buf[r].start; }
    else { u32 a = q->addr & (SPU_SIZE - 1), e = a + (loop && q->loopend ? q->loopend : q->len); if (e > SPU_SIZE || !q->len) e = q->len ? SPU_SIZE : a + SPU_SIZE / 4 > SPU_SIZE ? SPU_SIZE : a + SPU_SIZE / 4; c->buf = 0; c->start = spu_mem + a + (q->offset & ~15u); c->loopstart = spu_mem + a + (q->loopstart & ~15u); c->end = spu_mem + e; }
    c->gen++; sync_out(); c->on = 1; q->state = 1;
}
static void v_stop(u32 v) { CTL(v)->on = 0; voice[v].state = 0; }
static void v_sound(SVoice *q, const s16 *p) { q->buf = 0; q->addr = L(1); q->loopstart = L(3); q->loopend = L(5); q->len = L(7); q->offset = 0; }
static u32 v_state(u32 v) {
    SVoice *q = &voice[v]; volatile VCtl *c = CTL(v); if (!q->state) return 0; volatile VSt *s = &SND->st[v];
    if (s->gen == c->gen && s->ended && q->have == 2) { q->have = 1; q->addr = q->next[0]; q->loopstart = q->next[1]; q->loopend = q->next[2]; q->len = q->next[3]; q->offset = 0; v_start(v, c->loop); return 1; }
    if (s->gen == c->gen && s->ended) { if (q->buf) buf[root(q->buf - 1)].state = 2; v_stop(v); return 0; }
    return q->buf && buf[root(q->buf - 1)].active && !buf[root(q->buf - 1)].state ? 2 : 1;
}
static u32 b_pos(u32 b) { b = root(b); volatile VStream *s = &SND->stream[b]; return s->total ? s->avail % s->total * s->half : 0; }
static void status(void) {
    u32 vs[NV], n = 0; for (u32 v = 0; v < NV; v++) vs[v] = v_state(v);
    /* a bank counts as loaded for the library when its buffer, reported as active once, is no longer in the list (4a1458, 4a21e0): only then are its sounds played */
    for (u32 b = 0; b < nbuf; b++) { SBuf *q = &buf[b]; if (!q->active || q->mode != 4) continue; if (q->state == 2 && q->told) q->active = 0; q->told = 1; }
    for (u32 b = 0; b < nbuf; b++) n += buf[root(b)].active != 0 && (b == root(b) || buf[b].master); begin(0); put(n);
    for (u32 b = 0; b < nbuf; b++) { SBuf *q = &buf[root(b)]; if (!q->active) continue; put(b << 4); put(q->mode | (q->state == 2 ? 0x80000000u : 0)); put(buf[b].spu); put((u32)-1); put(q->mode == 4 ? q->loaded : b_pos(b)); put(0); }
    for (u32 b = 0; b < nbuf; b++) put(0);
    put(++ticks); put(0); put(0x100000); put((u32)-1); put(0); put(0); for (int i = 0; i < 3; i++) { u32 w = 0; for (int k = 0; k < 16; k++) w = w << 2 | vs[i * 16 + k]; put(w); }
    for (int i = 0; i < 21; i++) put(0);
    for (u32 v = 0; v < NV; v++) { put(!vs[v] ? 0 : voice[v].buf ? b_pos(voice[v].buf - 1) : SND->st[v].pos); put(0); } done();
}
static void one(u32 id, const s16 *p, u32 k) {
    u32 v = W(0) % NV, b = W(0) % NB, f = W(0) % NFILE; SVoice *q = &voice[v]; SBuf *s = &buf[b]; volatile VCtl *c = CTL(v);
    switch (id) {
    case 0: status(); break;
    case 2: c->vl = (s16)(p[1] << 1) >> 1; c->vr = (s16)(p[2] << 1) >> 1; break;
    case 3: q->pitch = W(1); set_step(v); break;
    case 5: c->loop = W(1) != 0; if (q->buf) buf[root(q->buf - 1)].loop = W(1) != 0; break;
    case 6: q->offset = L(1); break;
    case 7: q->have = 0; v_sound(q, p); break;
    case 9: v_stop(v); q->have = 0; q->buf = 0; q->len = 0; break;
    case 10: if (!q->have) { q->have = 1; v_sound(q, p); } else { q->have = 2; for (int i = 0; i < 4; i++) q->next[i] = L(1 + 2 * i); } break;
    case 8: q->have = 0; q->buf = W(1) % NB + 1; q->offset = 0; break;
    case 12: v_start(v, W(1) != 0); break;
    case 13: c->paused = 1; break;
    case 14: v_stop(v); break;
    case 15: if (q->buf) buf_stop(q->buf - 1); v_stop(v); q->buf = 0; q->have = 0; q->offset = 0; break;
    case 23: { u32 l, z; if (disc_file((const char *)(p + 3), &l, &z)) file[f] = (SFile){1, l, z, L(1), z}; else file[f].used = 0; } break;
    case 24: file[W(1) % NFILE] = file[f]; break;
    case 26: if (file[f].used) { begin(26); put(f); put(file[f].lbn); put(file[f].size); put(1); done(); } break;
    case 27: file[f].start = L(1); file[f].len = L(3); break;
    case 29: file[f].used = 0; break;
    case 30: if (s->active) buf_stop(b); { u32 l = s->loaded; memset(s, 0, sizeof *s); s->loaded = l; } break;
    case 31: s->spu = L(1); s->size = L(3); break;
    case 32: s->spu = L(3); s->size = L(5); break;
    case 33: case 40: if (s->active || s->master) buf_stop(b); break;
    case 36: s->spu = L(1); break;
    case 38: s->file = W(1); break;
    case 39: if (W(1) == 4) { s->src = file[s->file % NFILE]; s->loaded = 0; s->state = s->src.used && s->src.len ? 0 : 2; s->mode = 4; s->told = 0; sync_out(); s->active = 1; sceKernelSignalSema(wake, 1); } else buf_start(b, W(1) != 1, 0); break;
    case 41: s->ilv = L(2); s->ch = W(1); break;
    case 42: { u32 m = W(1) % NB; s->master = m + 1; s->ch = W(2); s->spu = L(3); } break;
    case 43: buf[root(b)].valid = L(1); break;
    case 50: begin(50); put(2); put(24); put(4); done(); break;
    case 56: nbuf = W(0) > NB ? NB : W(0); break;
    case 58: case 63: { u32 n = id == 58 ? L(0) << 4 : L(0), a = iop_next; iop_next += (n + 63) & ~63u; begin(id); put(a); if (id == 63) put(0x100000); done(); } break;     /* memory of the I/O processor: nobody here looks into it */
    case 64: begin(64); put(0x100000); done(); break;
    }
}
void sal_call(const s16 *p, u32 size, u32 *recv, u32 rsize) {
    int n = *p++; static u8 seen[88]; out = recv + 1; msgs = 0; snd_start(); if (snd_quiet) { recv[0] = 0; return; }
    for (; n > 0; n--) { u32 id = (u16)p[0], k = (u16)p[1]; p += 2; if (id < 88 && !seen[id]) { seen[id] = 1; say("sound command %u:", (unsigned)id); for (u32 i = 0; i < k && i < 12; i++) say(" %x", (u16)p[i]); say("\n"); } one(id, p, k); p += k; }
    recv[0] = msgs;
}
/* 47c758, the lock every call of the audio manager begins with: the answer to the last list that was not waited for arrives here.
   An answer at once would keep the library's update in its loop for ever. */
u32 sal_end;
void sal_deliver(void) { u32 e = sal_end; if (e) { sal_end = 0; node_call(0, 0, e); } }
