/* The videos. The converter has made MPEG-1 with MP2 sound out of them (converter/movies.py); decoded here by pl_mpeg on the main CPU: the PSP's own decoder
   would need the Media Engine, which runs our code. The game's player (functions 2d56c8 to 2d5b70) is replaced as a whole: it opens and starts a video,
   and at the next place between two pictures, with the graphics chip at rest, the video runs from the first to the last picture (movie_between).
   The sound is the clock; a picture that comes too late is decoded but not shown. X, O or START skip. */
#include <pspctrl.h>
#include <pspaudio.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "boot.h"

/* ---------- memory: one block for the time of the video, from the game's own heap (its player took 3.6 MB there; the PSP's has only 0.4 MB left) ---------- */
#define ROOM (1500 * 1024)
static u8 *room; static u32 room_at, room_max;
static void *m_get(u32 n) { n = (n + 63) & ~63u; if (room_at + 64 + n > ROOM) { say("video: no room for %u bytes\n", (unsigned)n); return 0; } u32 *p = (u32 *)(room + room_at); p[0] = n; room_at += 64 + n; if (room_at > room_max) room_max = room_at; return p + 16; }
static void m_free(void *p) { u32 *q = (u32 *)p - 16; if (p && (u8 *)p + q[0] == room + room_at) room_at = (u8 *)q - room; }      /* only the last one comes back; the rest with the block */
static void *m_more(void *p, u32 n) { u32 old = ((u32 *)p)[-16]; if (n <= old) return p; void *q = m_get(n); if (q) memcpy(q, p, old); return q; }
#define PLM_MALLOC(n) m_get(n)
#define PLM_FREE(p) m_free(p)
#define PLM_REALLOC(p, n) m_more(p, n)
#define PLM_NO_STDIO
#define PL_MPEG_IMPLEMENTATION
#pragma push_macro("D")
#undef D
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../third_party/pl_mpeg/pl_mpeg.h"
#pragma GCC diagnostic pop
#pragma pop_macro("D")

extern int disc_open(const char *), disc_read(int, int, char *), disc_close(int); extern int testing; extern char home[];
extern volatile int exit_asked, wd_stop; volatile int movie_on;    /* movie_on: the game's own sound is silent (sal.c) */
static char name[96]; static int wanted, ended;
static char only[80];                                             /* movies.txt, tests: a video that is played in place of every other, or -PART: only those with PART in the name; behind a space: skip after so many pictures */
static u32 skip_at;

/* ---------- sound ---------- */
#define ALEN PLM_AUDIO_SAMPLES_PER_FRAME
#define ANUM 24                                                    /* pieces of 26 ms in stock */
static s16 (*ring)[ALEN * 2]; static volatile u32 a_in, a_out, a_late; static volatile int a_stop, a_go;
static int sound_thread(SceSize n, void *p) {
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, ALEN, PSP_AUDIO_FORMAT_STEREO); static s16 none[ALEN * 2] __attribute__((aligned(64)));
    if (ch < 0) { say("video: no sound channel %08x\n", ch); while (!a_stop) { sceKernelDelayThread(ALEN * 1000000ll / 44100); if (a_go && a_out != a_in) a_out++; } return 0; }
    while (!a_stop) { if (a_go && a_out != a_in) { sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, ring[a_out % ANUM]); a_out++; } else { a_late += a_go; sceAudioOutputPannedBlocking(ch, 0, 0, none); } }
    while (sceAudioGetChannelRestLen(ch) > 0) sceKernelDelayThread(2000); sceAudioChRelease(ch); return 0;
}

/* ---------- picture: YCbCr 4:2:0 -> 5650 with the pattern the graphics chip uses as well ---------- */
static u16 *tab[3]; static s16 *cr_r, *cr_g, *cb_g, *cb_b;
#define MID 384
static int colours(void) {
    u16 *t = m_get(3 * 2048); s16 *c = m_get(4 * 512); if (!t || !c) return 0; cr_r = c; cr_g = c + 256; cb_g = c + 512; cb_b = c + 768;
    for (int i = 0; i < 1024; i++) { int v = i - MID; v = (v - 16) * 298 / 256; v = v < 0 ? 0 : v > 255 ? 255 : v; t[i] = v >> 3; t[1024 + i] = (v >> 2) << 5; t[2048 + i] = (v >> 3) << 11; }
    for (int k = 0; k < 3; k++) tab[k] = t + 1024 * k + MID;
    for (int i = 0; i < 256; i++) { int d = i - 128; cr_r[i] = d * 351 / 256; cr_g[i] = -d * 179 / 256; cb_g[i] = -d * 86 / 256; cb_b[i] = d * 444 / 256; }      /* in steps of the luma, before its scale of 1.164 */
    return 1;
}
/* A row is made in the cache and goes to the video memory 16 bytes at a time: word by word takes longer, and through the cache far longer, since that reads the video memory first. */
static void picture(const plm_frame_t *f, u32 to, int w, int h) {
    static const s8 dither[4][4] = {{-3, 1, -2, 2}, {3, -1, 2, 0}, {-2, 2, -3, 1}, {2, 0, 3, -1}}; const u16 *R = tab[0], *G = tab[1], *B = tab[2]; static u32 row[256] __attribute__((aligned(64)));
    to += ((272 - h) / 2 * 512 + ((480 - w) / 2 & ~7)) * 2;
    for (int y = 0; y < h; y++) {
        const u8 *l = f->y.data + y * f->y.width, *cr = f->cr.data + (y >> 1) * f->cr.width, *cb = f->cb.data + (y >> 1) * f->cb.width; u32 *o = row; const s8 *d = dither[y & 3];
        for (int x = 0; x < w; x += 4) {
            for (int k = 0; k < 4; k += 2) { int r = cr_r[*cr], g = cr_g[*cr++] + cb_g[*cb], b = cb_b[*cb++], p = l[k] + d[k], q = l[k + 1] + d[k + 1]; *o++ = (R[p + r] | G[p + g] | B[p + b]) | (R[q + r] | G[q + g] | B[q + b]) << 16; }
            l += 4;
        }
        u8 *a = (u8 *)row, *z = (u8 *)(to + y * 1024);
        for (int x = 0; x < w * 2; x += 32, a += 32, z += 32) __asm__ volatile("lv.q C000, 0(%0)\n lv.q C010, 16(%0)\n sv.q C000, 0(%1)\n sv.q C010, 16(%1)\n" : : "r"(a), "r"(z) : "memory");
    }
}

/* ---------- showing: finished pictures wait here until the sound has come to them, so that a dear one does not hold up the screen ---------- */
#define STOCK 2                                                    /* four buffers: one on the screen, one on its way there */
static u32 fb[4], due[4]; static volatile u32 p_in, p_out; static volatile int p_stop;
static int show_thread(SceSize n, void *p) {
    while (!p_stop) { sceDisplayWaitVblankStart(); if (p_out != p_in && a_out * 64 + 32 >= due[p_out & 3]) { sceDisplaySetFrameBuf((void *)fb[p_out & 3], 512, PSP_DISPLAY_PIXEL_FORMAT_565, PSP_DISPLAY_SETBUF_NEXTFRAME); p_out++; } }
    return 0;
}

/* ---------- playing ---------- */
static int file;
static void more(plm_buffer_t *b, void *u) {                       /* 32 KB at a time, to where they are needed */
    static u8 *part; if (!b) { part = u; return; } int n = part ? disc_read(file, 32768, (char *)part) : 0; if (n > 0) plm_buffer_write(b, part, n); else plm_buffer_signal_end(b);
}
static u32 pressed(void) { SceCtrlData c; static u32 last = ~0u; sceCtrlPeekBufferPositive(&c, 1); u32 now = c.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE | PSP_CTRL_START), r = now & ~last; last = now; return r; }
static void play(int front) {                                      /* front: number of the picture buffer on the screen */
    static const char *lang[] = {"ENGLISH", "FRENCH", "GERMAN", "ITALIAN", "SPANISH"}; char any[96]; if (only[0] == '-' && !strstr(name, only + 1)) return;
    file = disc_open(name); const char *last = strrchr(name, '/');
    if (file < 0 && last && last - name > 4) for (int i = 0; i < 5 && file < 0; i++) { snprintf(any, sizeof any, "FMV/%s%s", lang[i], last); file = disc_open(any); }      /* the converter may have made another language only */
    if (file < 0) { say("video: no %s, left out\n", name); return; }
    room_at = room_max = 0; u32 t_begin = sceKernelGetSystemTimeLow(), n = 0, late = 0, t_dec = 0, t_max = 0, t_pic = 0; int skipped = 0;
    void *part = m_get(32768); more(0, part); ring = m_get(ANUM * sizeof *ring); plm_buffer_t *buf = plm_buffer_create_with_capacity(96 * 1024); plm_t *p = 0;
    if (part && ring && buf && colours()) { plm_buffer_set_load_callback(buf, more, 0); p = plm_create_with_buffer(buf, 1); }
    if (p && plm_get_width(p) > 0 && plm_get_width(p) <= 480 && plm_get_height(p) <= 272) {
        int w = plm_get_width(p) & ~15, h = plm_get_height(p), rate = plm_get_samplerate(p); a_in = a_out = a_late = 0; a_stop = a_go = 0; movie_on = 1;
        for (int k = 0, i = 0; k < 4; i++) if (i != front) fb[k++] = 0x04000000 + i * 0x44000;
        for (int k = 0; k < 4; k++) memset((void *)(fb[k] | 0x40000000), 0, 0x44000);
        p_in = p_out = 0; p_stop = 0; SceUID ts = sceKernelCreateThread("videoshow", show_thread, 0x0f, 0x1000, THREAD_ATTR_USER, 0); if (ts >= 0) sceKernelStartThread(ts, 0, 0);
        SceUID th = sceKernelCreateThread("videosound", sound_thread, 0x10, 0x1000, THREAD_ATTR_USER, 0); if (th >= 0) sceKernelStartThread(th, 0, 0);
        int sound = 1; u32 t_snd = 0, n_snd = 0; plm_frame_t *f = 0; pressed();
        for (;;) {
            for (int got = 0; sound && a_in - a_out < ANUM - 1 && (!f || got < 3); got++) { u32 t = sceKernelGetSystemTimeLow(); plm_samples_t *s = plm_decode_audio(p); if (!s) { sound = 0; break; }
                s16 *o = ring[a_in % ANUM]; for (int i = 0; i < ALEN * 2; i++) { int v = (int)(s->interleaved[i] * 32767); o[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v; } sceKernelDcacheWritebackRange(o, sizeof *ring); a_in++; n_snd++; t_snd += sceKernelGetSystemTimeLow() - t; }
            u32 t = sceKernelGetSystemTimeLow(); f = plm_decode_video(p); u32 d = sceKernelGetSystemTimeLow() - t; t_dec += d; if (d > t_max) t_max = d; if (!f) break;
            if (!a_go) { f->time = 0; a_go = 1; }
            u32 when = (u32)(f->time * 44100 / ALEN * 64);          /* 64 parts of a piece of sound */
            if (a_out * 64 > when + 2 * 64 && p_out == p_in) late++;
            else { while (p_in - p_out >= STOCK && !exit_asked && !wd_stop && a_out != a_in) sceDisplayWaitVblankStart();
                t = sceKernelGetSystemTimeLow(); picture(f, fb[p_in & 3] | 0x40000000, w, h); t_pic += sceKernelGetSystemTimeLow() - t; due[p_in & 3] = when; p_in++; }
            n++; if (!(n & 63)) scePowerTick(0);
            if (testing && n == 200) { extern void shot_of(u32, int); shot_of(fb[(p_in - 1) & 3], 90); }
            if (exit_asked || wd_stop) break; if (pressed() || (skip_at && n == skip_at)) { skipped = 1; break; }
        }
        if (skipped) { SceCtrlData c; for (int i = 0; i < 100; i++) { sceCtrlPeekBufferPositive(&c, 1); if (!(c.Buttons & (PSP_CTRL_CROSS | PSP_CTRL_CIRCLE | PSP_CTRL_START))) break; sceKernelDelayThread(10000); } }      /* the button is not meant for the menu behind it */
        else for (int i = 0; i < 100 && a_out != a_in && !exit_asked; i++) sceKernelDelayThread(10000);
        p_stop = 1; if (ts >= 0) { sceKernelWaitThreadEnd(ts, 0); sceKernelDeleteThread(ts); }
        a_stop = 1; if (th >= 0) { sceKernelWaitThreadEnd(th, 0); sceKernelDeleteThread(th); }
        for (int k = 0; k < 4; k++) memset((void *)(fb[k] | 0x40000000), 0, 0x44000); sceDisplaySetFrameBuf((void *)fb[0], 512, PSP_DISPLAY_PIXEL_FORMAT_565, PSP_DISPLAY_SETBUF_NEXTFRAME); sceDisplayWaitVblankStart(); movie_on = 0;
        u32 ms = (sceKernelGetSystemTimeLow() - t_begin) / 1000;
        say("video %s: %d x %d, %u pictures in %u ms%s, %u not shown, decoding %u us each, at most %u, colours %u us, sound %u us a piece, %d Hz, %u times empty, memory %u\n", name, w, h, (unsigned)n, (unsigned)ms, skipped ? " (skipped)" : "", (unsigned)late,
            (unsigned)(t_dec / (n + !n)), (unsigned)t_max, (unsigned)(t_pic / (n - late + (n == late))), (unsigned)(t_snd / (n_snd + !n_snd)), rate, (unsigned)a_late, (unsigned)room_max);
    } else say("video: %s cannot be read\n", name);
    disc_close(file);
}
int movie_wanted(void) { return wanted; }
void movie_between(int front) { if (!wanted) return; wanted = 0; play(front); ended = 1; }

/* ---------- in place of the game's player ---------- */
extern int movie_now(void);                                        /* gfx.c: plays at once when no picture is begun */
static int off(void) { static int v = -1; if (v < 0) { SceUID o = sceIoOpen("movies.txt", PSP_O_RDONLY, 0); v = testing && o < 0; if (o >= 0) { sceIoRead(o, only, sizeof only - 1); sceIoClose(o); char *e = only + strcspn(only, " \r\n"); if (*e) { *e = 0; skip_at = atoi(e + 1); } } } return v; }      /* test runs go without, unless there is a movies.txt */
u32 mv_init(Frame *f, Ctx *c) {                                    /* 0: "cannot open", the game goes on */
    if (off()) return 0; if (room) return 1; u32 io[13] = {0}; io[0] = ROOM; io[1] = 64; io[12] = f->r[28]; game_call(0x4f4080 + D, io); room = (u8 *)io[0]; if (!room) say("video: the game has no memory\n"); return room != 0;
}
u32 mv_quit(Frame *f, Ctx *c) { wanted = 0; if (room) { u32 io[13] = {0}; io[0] = (u32)room; io[12] = f->r[28]; game_call(0x4f42b8 + D, io); room = 0; } return 0; }
u32 mv_open(Frame *f, Ctx *c) {
    const char *s = (const char *)f->r[4]; int n = 0; say("video asked for: %.80s\n", s); for (const char *q = s; *q; q++) if (!strncasecmp(q, "FMV", 3)) { s = q; break; }
    for (; *s && *s != '.' && *s != ';' && n < 88; s++) name[n++] = *s == '\\' ? '/' : toupper((unsigned char)*s); strcpy(name + n, ".MPG"); if (only[0] && only[0] != '-') strcpy(name, only); ended = 0; return 1;
}
u32 mv_play(Frame *f, Ctx *c) { wanted = 1; ended = 0; return 1; }
u32 mv_update(Frame *f, Ctx *c) { if (wanted) movie_now(); return 0; }
u32 mv_ended(Frame *f, Ctx *c) { return ended; }
u32 mv_close(Frame *f, Ctx *c) { wanted = 0; return 0; }
