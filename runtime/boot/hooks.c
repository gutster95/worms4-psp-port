/* PS2 library functions replaced by PSP code: IOP remote calls (SIF RPC) and files. */
#include "boot.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>
#define HOOK_CODE (STUBS + 0x1f0000)
typedef u32 (*Hook)(Frame *, Ctx *);
static u32 stack_arg(Frame *f, int n) { return ((u32 *)f->r[29])[n]; }
static struct { u32 client, id; } bound[64]; static int nbound;
static u32 server_of(u32 client) { for (int i = nbound - 1; i >= 0; i--) if (bound[i].client == client) return bound[i].id; return 0; }
static u32 h_zero(Frame *f, Ctx *c) { return 0; }
static u32 h_one(Frame *f, Ctx *c) { return 1; }
static void o_luaset(Frame *f, Ctx *c) { static int n; if (f->r[21] && n++ < 60) say("object lua text '%.30s' type %x\n", (char *)f->r[21], (unsigned)*(u32 *)f->r[18] - D); }
static void o_tr(Frame *f, Ctx *c) { static u32 seen[16], n[16]; u32 ra = f->r[31] - D; for (int i = 0; i < 16; i++) { if (!seen[i]) seen[i] = ra; if (seen[i] == ra) { if (n[i]++ < 3) say("object lua entry ra %x a1 %x a2 %x\n", (unsigned)ra, (unsigned)f->r[5], (unsigned)f->r[6]); return; } } }
static u32 h_team(Frame *f, Ctx *c) { *(u8 *)(f->r[4] + 299) = f->r[5]; static int n; if (n++ < 40) { say("object team set %08x = %x ra %x stack", (unsigned)f->r[4], (unsigned)f->r[5], (unsigned)(f->r[31] - D)); u32 *s = (u32 *)f->r[29]; for (int i = 0, k = 0; i < 200 && k < 8; i++) if (s[i] >= 0x100000 + D && s[i] < 0x58d000 + D && !(s[i] & 3)) { say(" %x", (unsigned)(s[i] - D)); k++; } say("\n"); } return f->r[2]; }
static u32 h_two(Frame *f, Ctx *c) { return 2; }
static u32 h_module(Frame *f, Ctx *c) { static u32 id = 1; say("IOP module %.80s\n", (char *)f->r[4]); return id++; }
static u32 h_bind(Frame *f, Ctx *c) {                         /* sceSifBindRpc(client, id, mode) */
    u32 *cl = (u32 *)f->r[4]; int i; for (i = 0; i < nbound && bound[i].client != f->r[4]; i++); if (i < 64) { bound[i].client = f->r[4]; bound[i].id = f->r[5]; if (i == nbound) nbound++; }
    cl[9] = f->r[5] | 1; say("RPC bind %08x from ra %06x\n", (unsigned)f->r[5], (unsigned)(f->r[31] - D)); return 0;
}
/* CD/DVD: the sectors come from files of the user's disc */
static struct { const char *name; u32 lbn, size; } disc[] = { {"DATA.ZIP", 678355, 114437033}, {"DEFAULT.CFG", 734233, 17}, {"LOCAL.CFG", 734234, 67}, {"SYSTEM.CNF", 737839, 56} };
#define ND (int)(sizeof disc / sizeof *disc)
static SceUID image_fd;
static int iso_bytes(SceUID f, u32 at, u32 n, char *to) {     /* several threads read: place and read belong together */
    static SceUID one; if (!one) one = sceKernelCreateSema("image", 0, 1, 1, 0); image_fd = f; sceKernelWaitSema(one, 1, 0); sceIoLseek32(f, at, PSP_SEEK_SET); int r = sceIoRead(f, to, n); sceKernelSignalSema(one, 1); return r;
}
static int read_sectors(u32 lbn, u32 n, char *to) {
    static SceUID iso; if (!iso) iso = sceIoOpen("disc/disc.iso", PSP_O_RDONLY, 0);        /* the small image of the converter, or the whole disc */
    if (iso > 0) return iso_bytes(iso, lbn * 2048, n * 2048, to);
    for (int i = 0; i < ND; i++) { u32 cnt = (disc[i].size + 2047) / 2048; if (lbn < disc[i].lbn || lbn >= disc[i].lbn + cnt) continue;
        static SceUID fd[ND]; char p[64]; if (!fd[i]) { snprintf(p, sizeof p, "disc/%s", disc[i].name); fd[i] = sceIoOpen(p, PSP_O_RDONLY, 0); } if (fd[i] < 0) return -1;
        memset(to, 0, n * 2048); sceIoLseek32(fd[i], (lbn - disc[i].lbn) * 2048, PSP_SEEK_SET); return sceIoRead(fd[i], to, n * 2048); }
    return -1;
}
/* One sector or a part of it. The sound library reads in pieces of 16 to 64 bytes, a search for a file sector by sector: each took 1 to 8 ms on the PSP. So 32 KB are read at once and kept. */
static int read_part(u32 lbn, u32 from, u32 n, char *to) {
    enum { BLOCKS = 2 }; static struct { u32 first, used; char *d; } block[BLOCKS]; extern void *gx_memory(u32); static u32 clock; static SceUID one = -1; if (one < 0) one = sceKernelCreateSema("sectors", 0, 1, 1, 0);
    u32 first = lbn & ~15; int k = 0, r = 1; sceKernelWaitSema(one, 1, 0);
    if (!block[0].d) { char *m = gx_memory(BLOCKS * 32768 + 64); if (m) for (int i = 0; i < BLOCKS; i++) block[i].d = (char *)(((u32)m + 63) & ~63) + i * 32768; }
    while (k < BLOCKS && (!block[k].used || block[k].first != first)) k++;
    if (k == BLOCKS && block[0].d) { k = 0; for (int i = 1; i < BLOCKS; i++) if (block[i].used < block[k].used) k = i; block[k].used = 0; if (read_sectors(first, 16, block[k].d) == 16 * 2048) block[k].first = first; else k = BLOCKS; }
    if (k < BLOCKS) { block[k].used = ++clock; memcpy(to, block[k].d + (lbn - first) * 2048 + from, n); }
    else { static char sec[2048] __attribute__((aligned(64))); r = read_sectors(lbn, 1, sec); if (r > 0) memcpy(to, sec + from, n); }        /* no image, or its end */
    sceKernelSignalSema(one, 1); return r;
}
/* Files of the disc by name: "disc/<path>" if it lies there, else the directory of the image */
typedef struct { u32 lbn, size, pos; SceUID fd; } DFile; static DFile dfile[32];
static int iso_find(const char *path, u32 *lbn, u32 *size) {
    static char sec[2048] __attribute__((aligned(64))); if (read_part(16, 0, 2048, sec) <= 0) return 0; u32 l, n; memcpy(&l, sec + 158, 4); memcpy(&n, sec + 166, 4);
    for (;;) { while (*path == '/') path++; int k = strcspn(path, "/"), last = !path[k], hit = 0;
        for (u32 s = 0; s < (n + 2047) / 2048 && !hit; s++) { if (read_part(l + s, 0, 2048, sec) <= 0) return 0;
            for (int o = 0; o < 2048 && sec[o]; o += (u8)sec[o]) { int m = (u8)sec[o + 32]; char *nm = sec + o + 33; if (m < k || strncasecmp(nm, path, k) || (m > k && nm[k] != ';')) continue; memcpy(&l, sec + o + 2, 4); memcpy(&n, sec + o + 10, 4); hit = 1; break; } }
        if (!hit) return 0;
        if (last) { *lbn = l; *size = n; return 1; } path += k; }
}
static void disc_places(void) {                               /* where the files lie in this image; the table holds the places on the original disc */
    for (int i = 0; i < ND; i++) { u32 l, n; if (iso_find(disc[i].name, &l, &n)) disc[i].lbn = l, disc[i].size = n; say("disc: %s at %u, %u bytes\n", disc[i].name, (unsigned)disc[i].lbn, (unsigned)disc[i].size); }
}
static int d_close(int h);
static int d_open(const char *name) {
    char p[256]; const char *s = strchr(name, ':'); s = s ? s + 1 : name; while (*s == '\\' || *s == '/') s++; int n = sprintf(p, "disc/"); for (; *s && *s != ';' && n < 250; s++) p[n++] = *s == '\\' ? '/' : toupper((unsigned char)*s); p[n] = 0;
    int i = 0; while (i < 32 && dfile[i].size) i++; if (i == 32) { say("sound: too many files\n"); return -1; }
    DFile *f = &dfile[i]; f->pos = 0; f->fd = sceIoOpen(p, PSP_O_RDONLY, 0); if (f->fd >= 0) { f->size = sceIoLseek32(f->fd, 0, PSP_SEEK_END); f->lbn = 0; } else if (!iso_find(p + 5, &f->lbn, &f->size)) { say("sound: no file %s\n", p); return -1; }
    say("sound file %d: %s, sector %u, %u bytes\n", i, p, (unsigned)f->lbn, (unsigned)f->size); return i + 1;
}
int disc_file(const char *name, u32 *lbn, u32 *size) { int h = d_open(name); if (h < 0) return 0; *lbn = dfile[h - 1].lbn; *size = dfile[h - 1].size; d_close(h); return 1; }
static int d_close(int h) { DFile *f = &dfile[h - 1]; if (h < 1 || h > 32) return -1; if (f->fd >= 0) sceIoClose(f->fd); f->size = 0; return 0; }
static int d_seek(int h, int o, int w) { DFile *f = &dfile[h - 1]; if (h < 1 || h > 32) return -1; f->pos = w == 0 ? o : w == 1 ? f->pos + o : f->size + o; return f->pos; }
static int d_tell(int h) { return h < 1 || h > 32 ? -1 : (int)dfile[h - 1].pos; }
static int d_read(int h, int n, char *to) {
    DFile *f = &dfile[h - 1]; if (h < 1 || h > 32) return -1; if (n > (int)(f->size - f->pos)) n = f->size - f->pos; if (n <= 0) return 0;
    if (f->fd >= 0) { sceIoLseek32(f->fd, f->pos, PSP_SEEK_SET); n = sceIoRead(f->fd, to, n); f->pos += n; return n; }
    if (n >= 4096 && image_fd > 0) { int r = iso_bytes(image_fd, f->lbn * 2048 + f->pos, n, to); if (r > 0) f->pos += r; return r; }
    int left = n;
    while (left > 0) { u32 o = f->pos & 2047, l = f->lbn + f->pos / 2048; int k; if (o || left < 2048) { k = 2048 - o; if (k > left) k = left; if (read_part(l, o, k, to) < 0) return -1; } else { k = left & ~2047; if (read_sectors(l, k / 2048, to) < 0) return -1; }
        to += k; left -= k; f->pos += k; }
    return n;
}
static u32 cd_reads, cd_log[40][3], cd_logn;
static void cd_note(u32 lbn, u32 n) {                          /* joined runs of reads: start, sectors, time */
    static u32 next; cd_reads += n; if (lbn != next || !cd_logn) { u32 *r = cd_log[cd_logn++ % 40]; r[0] = lbn; r[1] = 0; r[2] = sceKernelGetSystemTimeLow() / 1000; } cd_log[(cd_logn - 1) % 40][1] += n; next = lbn + n;
}
void cd_report(void) { say("sectors read %u, last runs:", (unsigned)cd_reads); for (u32 i = cd_logn > 40 ? cd_logn - 40 : 0; i < cd_logn; i++) say(" %u+%u@%u", (unsigned)cd_log[i % 40][0], (unsigned)cd_log[i % 40][1], (unsigned)cd_log[i % 40][2]); say("\n"); }
static void cd_service(u32 id, u32 fn, u32 *send, u32 ss, u32 *recv, u32 rs) {
    static int n; u32 ans = 1;
    if (id == 0x8000059a) ans = 2;                              /* disc ready: complete */
    else if (id == 0x80000597) {                                /* search file: file record, path, destination */
        static int known; if (!known) { known = 1; disc_places(); }
        char *q = 0; for (u32 i = 0; i + 4 < ss; i++) if (((char *)send)[i] == '\\') { q = (char *)send + i + 1; break; }
        u32 to = send[ss / 4 - 1]; ans = 0; if (n++ < 20) say("  search %.80s, destination %08x, size %x\n", q ? q : "?", (unsigned)to, (unsigned)ss);
        for (int i = 0; q && i < ND; i++) { int l = strlen(disc[i].name); if (strncasecmp(q, disc[i].name, l) || (q[l] && q[l] != ';')) continue;
            u32 *r = (u32 *)((to & 0x0fffffff)); if ((u32)r < BASE) break; memset(r, 0, 32); r[0] = disc[i].lbn; r[1] = disc[i].size; strcpy((char *)(r + 2), disc[i].name); ans = 1; }
    } else if (id == 0x80000595 && fn == 1) { cd_note(send[0], send[1]); int k = read_sectors(send[0], send[1], (char *)(send[2] & 0x0fffffff)); if (n++ < 12 || 0) say("  sectors %u + %u -> %08x: %d\n", (unsigned)send[0], (unsigned)send[1], (unsigned)send[2], k); }
    if (recv && rs >= 4) recv[0] = ans;
}
void sal_call(const s16 *p, u32 size, u32 *recv, u32 rsize); void sal_deliver(void); extern u32 sal_end;
static u32 h_call(Frame *f, Ctx *c) {                         /* sceSifCallRpc(client, fn, mode, send, ssize, recv, rsize, endfunc, endarg) */
    u32 id = server_of(f->r[4]), fn = f->r[5], send = f->r[7], ss = f->r[8], recv = f->r[9], rs = f->r[10], end = f->r[11], arg = stack_arg(f, 0); static int n;
    if (id != 0x80000595 && id != 0x12347 && n++ < 90) { say("RPC %08x fn %x send %x recv %x from ra %06x:", (unsigned)id, (unsigned)fn, (unsigned)ss, (unsigned)rs, (unsigned)(f->r[31] - D));
        for (int i = 0; i < 4 && i * 4 < (int)ss; i++) { say(" %08x", (unsigned)((u32 *)send)[i]); } say("\n"); }
    if (recv && rs && rs < 0x100000) memset((void *)recv, 0, rs);
    if (id == 0x80000006 && recv && rs >= 4) { ((u32 *)recv)[0] = fn == 0xff ? *(u32 *)(0x6fe240 + D) : 1;    /* 0xff: version of the module loader, the one the library expects */ if (ss > 8) say("  module %.60s\n", (char *)send + 8); }     /* LOADFILE: module id */
    if (id == 0x80000400 && recv && rs >= 4) {                   /* memory card: versions for the library's check, otherwise "no card" */
        u32 *r = (u32 *)recv; if (fn == 0xfe && rs >= 12) { r[0] = 0; r[1] = 0x20a; r[2] = 0x20e; } else r[0] = (u32)-10; }
    if (id == 0x12347) { sal_call((const s16 *)send, ss, (u32 *)recv, rs); if (f->r[6] & 1) { sal_end = end; return 0; } }     /* not waited for: the answer arrives later (sal_deliver) */
    if (id >> 8 == 0x800005) cd_service(id, fn, (u32 *)send, ss, (u32 *)recv, rs);
    if (end) { u32 io[13] = {0}; io[0] = arg; io[12] = f->r[28]; game_call(end, io); }
    return 0;
}
static u32 h_rpcloop(Frame *f, Ctx *c) { say("RPC loop of a thread, ra %x\n", (unsigned)(f->r[31] - D)); for (;;) sceKernelSleepThread(); return 0; }     /* sceSifRpcLoop: the sound driver's requests to the library */
static void path(char *o, const char *s) {                     /* cdrom0:\DIR\FILE.EXT;1 -> disc/DIR/FILE.EXT */
    const char *p = strchr(s, ':'); p = p ? p + 1 : s; while (*p == '\\' || *p == '/') p++; int n = sprintf(o, "disc/"); while (*p && *p != ';' && n < 250) { o[n++] = *p == '\\' ? '/' : toupper((unsigned char)*p); p++; } o[n] = 0;
}
static u32 h_open(Frame *f, Ctx *c) { char p[256]; path(p, (char *)f->r[4]); SceUID u = sceIoOpen(p, PSP_O_RDONLY, 0); static int n; if (n++ < 40) say("open %.100s flags %x -> %s = %x\n", (char *)f->r[4], (unsigned)f->r[5], p, u); return u < 0 ? (u32)-2 : (u32)u; }
static u32 h_close(Frame *f, Ctx *c) { sceIoClose(f->r[4]); return 0; }
static u32 h_seek(Frame *f, Ctx *c) { return sceIoLseek32(f->r[4], f->r[5], f->r[6]); }
static u32 h_read(Frame *f, Ctx *c) { static int n; int k = sceIoRead(f->r[4], (void *)f->r[5], f->r[6]); if (n++ < 20) say("read %u -> %d\n", (unsigned)f->r[6], k); return k; }
static u32 h_print(Frame *f, Ctx *c) { static int n; if (n++ < 60) say("printf: %.200s\n", (char *)f->r[4]); return 0; }
static u32 h_write(Frame *f, Ctx *c) {                        /* write(fd, buffer, length) of the C library: text output of the game */
    static int n; int l = f->r[6]; if (l > 0 && n++ < 200) say("GAME: %.*s%s", l > 300 ? 300 : l, (char *)f->r[5], ((char *)f->r[5])[l - 1] == '\n' ? "" : "\n"); return l;
}
void report_hang(void);
/* call chain: every word on the stack that is a return address (the instruction before it is a call) */
static u32 original(u32 a);
void backtrace(u32 sp, u32 ra) {
    say("  chain: %06x", (unsigned)(ra - D)); int n = 0;
    for (u32 *p = (u32 *)(sp & ~3u); (u32)p < sp + 0x3000 && n < 30; p++) { u32 v = *p - D; if (((v < 0x100008 || v >= 0x5a5800) && !(v >= HOT - D && v < HOT - D + HOT_SIZE)) || (v & 3)) continue;
        u32 w = *(u32 *)(v + D - 8); if (w >> 26 == 3 || (w >> 26 == 0 && (w & 63) == 9) || w >> 26 == 2) { say(" %06x", (unsigned)original(v)); n++; } }
    say("\n");
}
__attribute__((unused)) static u32 h_probe_class(Frame *f, Ctx *c) {                   /* 4decd0: object->vtable[6](object) */
    u32 *o = (u32 *)f->r[4]; if (!o || !o[0]) { say("object %08x without class table\n", (unsigned)f->r[4]); for (int i = 0; o && i < 20; i++) say(" %08x", (unsigned)o[i]); say("\n"); u32 *h = (u32 *)(0x807940 + D); say("list head %08x, constructor count %x\n", (unsigned)*h, (unsigned)*(u32 *)(0x806c70 + D)); backtrace(f->r[29], f->r[31]); report_hang(); finish(); }
    u32 io[13] = {0}; io[0] = f->r[4]; io[12] = f->r[28]; game_call(((u32 *)o[0])[6], io); return io[0];
}
static u32 h_ctors(Frame *f, Ctx *c) {                        /* 54ee08: run all global constructors, last one first */
    u32 *t = (u32 *)(0x5b5020 + D); int n = 0; while (t[n + 1]) n++;
    for (int i = n; i > 0; i--) { u32 io[13] = {0}; io[12] = f->r[28]; game_call(t[i], io); }
    say("%d constructors done\n", n); return 0;
}
static u32 h_di(Frame *f, Ctx *c) { return hw_di(); }
static u32 h_ei(Frame *f, Ctx *c) { return hw_ei(); }
static u32 h_vsync(Frame *f, Ctx *c) { hw_wait_vblank(); return hw_vblanks & 1; }
u32 pad_read(Frame *, Ctx *), pad_state(Frame *, Ctx *), pad_mode(Frame *, Ctx *), pad_actuators(Frame *, Ctx *);
void gx_set(Frame *, Ctx *); u32 gx_sprites(Frame *, Ctx *); u32 gx_draw(Frame *, Ctx *), gx_model(Frame *, Ctx *), gx_shader(Frame *, Ctx *), gx_nolist(Frame *, Ctx *), gx_proj(Frame *, Ctx *), gx_particles(Frame *, Ctx *);
u32 mv_init(Frame *, Ctx *), mv_open(Frame *, Ctx *), mv_play(Frame *, Ctx *), mv_update(Frame *, Ctx *), mv_ended(Frame *, Ctx *), mv_quit(Frame *, Ctx *), mv_close(Frame *, Ctx *);
int disc_open(const char *n) { return d_open(n); }
int disc_read(int h, int n, char *to) { return d_read(h, n, to); }
int disc_close(int h) { return d_close(h); }
static const struct { u32 a; Hook h; } hooks[] = {
    {0x5380d0, pad_read}, {0x538150, pad_state}, {0x538238, h_zero}, {0x538290, pad_actuators}, {0x5383b8, pad_mode}, {0x5384f0, h_one}, {0x5385a8, h_one}, {0x538668, h_one}, {0x5388a8, h_one}, {0x538908, h_one},   /* pad library */
    {0x3d3298, gx_draw}, {0x3d4a58, gx_model}, {0x3d1c98, gx_shader}, {0x3ca338, gx_nolist}, {0x3ca118, gx_proj}, {0x3ce5f8, gx_particles},   /* the graphics driver (gfx.c) */
    {0x541cb8, h_di}, {0x541d00, h_ei}, {0x537290, h_vsync}, {0x53ab30, h_vsync}, {0x53abc0, h_vsync},
    {0x536c98, h_zero}, {0x536d38, h_zero}, {0x537388, h_zero}, {0x537640, h_zero}, {0x537b58, h_zero},                     /* GIF/VIF/DMA reset and waits */
    {0x54ee08, h_ctors},
    
    {0x2d56c8, mv_init}, {0x2d5ac8, mv_open}, {0x2d5b28, mv_play}, {0x2d5aa8, mv_update}, {0x2d5a88, mv_ended}, {0x2d5b48, mv_close}, {0x2d5b70, mv_quit},     /* videos (movie.c) */
    {0x53cdc0, h_zero}, {0x53cf60, h_zero}, {0x53c6f0, h_zero}, {0x53d430, h_bind}, {0x53d600, h_call}, {0x53d7f0, h_zero}, {0x53d830, h_zero}, {0x53d8c8, h_zero}, {0x53dce0, h_rpcloop}, {0x53cb68, h_one},
    {0x541ba8, h_one}, {0x541b70, h_one}, {0x5419e8, h_module}, {0x539758, h_one}, {0x539c30, h_one}, {0x539a38, h_two},     /* IOP reset, module loading, disc drive state */
    {0x53c9d8, h_zero}, {0x53ca08, h_zero}, {0x53c5e0, h_print},
    {0x53e618, h_open}, {0x53e8a0, h_close}, {0x53ea20, h_seek}, {0x53ec58, h_read}, {0x53ac68, h_zero}, {0x53ace8, h_write},
};
/* Plain C library functions: the calling convention is the same, so the game jumps straight to the PSP version. */
static void *n_memcpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
static void *n_memmove(void *d, const void *s, u32 n) { return memmove(d, s, n); }
static void *n_memset(void *d, int v, u32 n) { return memset(d, v, n); }
static int n_strcmp(const char *a, const char *b) { return strcmp(a, b); }
static int n_strncmp(const char *a, const char *b, u32 n) { return strncmp(a, b, n); }
static char *n_strcpy(char *d, const char *s) { return strcpy(d, s); }
static int n_memcmp(const void *a, const void *b, u32 n) { return memcmp(a, b, n); }
static void *n_memchr(const void *a, int v, u32 n) { return memchr(a, v, n); }
/* 550f70: the compiler's 64 bit multiplication, 600 times a picture. The upper halves of 64 bit registers live in the context, valid while the tag
   is the lower half (set_v0); $26 points to the pointer to it. */
static inline Ctx *ctx_now(void) { Ctx **k; asm volatile("move %0, $26" : "=r"(k)); return *k; }
static inline u64 arg64(Ctx *c, int r, u32 v) { return (u64)(c->tag[r] == v ? c->hi[r] : (u32)((s32)v >> 31)) << 32 | v; }
static inline u32 ret64(Ctx *c, u64 v) { c->hi[2] = v >> 32; return c->tag[2] = (u32)v; }
static u32 n_muldi3(u32 a, u32 b) { Ctx *c = ctx_now(); return ret64(c, arg64(c, 4, a) * arg64(c, 5, b)); }
/* The same for numbers of double precision, which the PS2 has no hardware for either: its library unpacks them into 64 bit registers, thousands of
   cycles for each. Here the PSP compiler's own library does it, in 32 bit registers. DBLTEST: compares both with random numbers. */
typedef union { u64 u; double d; } Dbl;
#define DBL2(name, op) static u32 name(u32 a, u32 b) { Ctx *c = ctx_now(); Dbl x = {.u = arg64(c, 4, a)}, y = {.u = arg64(c, 5, b)}, r; r.d = x.d op y.d; return ret64(c, r.u); }
DBL2(n_dadd, +) DBL2(n_dsub, -) DBL2(n_dmul, *) DBL2(n_ddiv, /)
static s32 n_dcmp(u32 a, u32 b) { Ctx *c = ctx_now(); Dbl x = {.u = arg64(c, 4, a)}, y = {.u = arg64(c, 5, b)}; return x.d == y.d ? 0 : x.d < y.d ? -1 : 1; }
static u32 n_dint(s32 a) { Ctx *c = ctx_now(); Dbl r = {.d = a}; return ret64(c, r.u); }
static s32 n_intd(u32 a) { Ctx *c = ctx_now(); Dbl x = {.u = arg64(c, 4, a)}; u32 e = x.u >> 52 & 2047; if (e >= 1054) return e == 2047 && (x.u << 12) ? 0 : x.u >> 63 ? (s32)0x80000000 : 0x7fffffff; return (s32)x.d; }
static float n_floatd(u32 a) { Ctx *c = ctx_now(); Dbl x = {.u = arg64(c, 4, a)}; return (float)x.d; }
static u32 n_dfloat(float f) { Ctx *c = ctx_now(); Dbl r = {.d = f}; return ret64(c, r.u); }
#ifdef DBLTEST
#define DOUBLES
extern u32 hot_addr(u32 a);
void dbl_test(void) {
    static const struct { u32 fn; void *to; const char *n; int one; } t[] = {{0x551ef8, n_dadd, "add", 0}, {0x551f50, n_dsub, "sub", 0}, {0x551fb8, n_dmul, "mul", 0}, {0x552260, n_ddiv, "div", 0}, {0x5524e0, n_dcmp, "cmp", 2}, {0x552530, n_dint, "from int", 1}, {0x5525e8, n_intd, "to int", 2}, {0x550f70, n_muldi3, "mul 64", 3}};
    extern u32 node_call(u32, u32, u32); u32 seed = 12345; Ctx *c = ctx_now();
#define RND() (seed = seed * 1664525 + 1013904223, seed >> 3 ^ seed << 11)
    for (int k = 0; k < 8; k++) { u32 bad = 0, last = 0; for (int i = 0; i < 4000; i++) {
        u64 v[2]; for (int j = 0; j < 2; j++) { u32 e = i < 2000 ? 1000 + RND() % 50 : 400 + RND() % 1200, lo = RND() % 4 ? RND() : 0; v[j] = t[k].one == 3 ? (u64)RND() << 32 | RND() : (u64)((RND() & 0x800fffff) | e << 20) << 32 | lo; } if (i % 50 == 0) v[1] = v[0]; if (i % 97 == 0) v[0] = 0; if (t[k].one == 1) v[0] = (u64)(s64)(s32)(RND() >> RND() % 31);
        u64 r[2]; for (int j = 0; j < 2; j++) { c->hi[4] = v[0] >> 32; c->tag[4] = v[0]; c->hi[5] = v[1] >> 32; c->tag[5] = v[1]; u32 x = node_call((u32)v[0], (u32)v[1], j ? (u32)t[k].to : hot_addr(t[k].fn)); r[j] = t[k].one == 2 ? x : (u64)(c->tag[2] == x ? c->hi[2] : (u32)((s32)x >> 31)) << 32 | x; }
        if (r[0] != r[1] && bad++ < 3) say("DBL %s %08x%08x %08x%08x: original %08x%08x, C %08x%08x\n", t[k].n, (unsigned)(v[0] >> 32), (unsigned)v[0], (unsigned)(v[1] >> 32), (unsigned)v[1], (unsigned)(r[0] >> 32), (unsigned)r[0], (unsigned)(r[1] >> 32), (unsigned)r[1]); last = i; }
        say("DBL %s: %u of %u differ\n", t[k].n, (unsigned)bad, (unsigned)last + 1); }
}
#else
#define DOUBLES {0x550f70, n_muldi3}, {0x551ef8, n_dadd}, {0x551f50, n_dsub}, {0x551fb8, n_dmul}, {0x552260, n_ddiv}, {0x5524e0, n_dcmp}, {0x552530, n_dint}, {0x5525e8, n_intd}, {0x552750, n_floatd}, {0x553198, n_dfloat},
#endif
static const struct { u32 a; void *to; } direct[] = { DOUBLES {0x55a570, n_strcmp}, {0x55b6b8, n_strncmp}, {0x55a6d4, n_strcpy}, {0x5584e0, n_memcmp}, {0x558400, n_memchr}, {0x558574, n_memcpy}, {0x558624, n_memmove}, {0x558728, n_memset},
    {0x47c758, sal_deliver}, {0x4bf5f0, d_open}, {0x4bf678, d_close}, {0x4beaa8, d_read}, {0x4bf6f0, d_seek}, {0x4bf7f0, d_tell} };   /* the sound library's file access */
/* fast.c, entered like the C library; "slow.txt" can leave them out */
extern void n_node(void), n_land(void), n_corners(void), n_corners_box(void), n_shade_land(void), n_places(void), n_craters(void), n_surface(void), n_cell_points(void), n_cell_normals(void), n_cells(void), n_strip_count(void), n_strip_write(void), n_tri(void), n_tri2(void), n_tris(void), n_ray(void), n_mapat(void), n_sphere(void), n_union(void), n_mul33(void), n_visible(void), n_group(void), n_figure(void), n_balls(void), n_view(void), n_schedule(void), n_plan(void), n_wait(void), n_search(u32, u32), n_sema_signal(u32), n_sema_wait(u32), n_sema_poll(u32), n_camera(void), n_culled(void), n_matrix(void), n_switches(void), n_bounds(void), n_height(void), n_parabola(void), n_shape(void), n_bshape(void), n_bone(void), n_pose(void), n_pose3(void), n_inner(void), n_collect(void), n_lights(void), n_light(void), n_direct(void), n_enqueue(void), n_attr_class(void), n_find_class(void), n_zread(void), n_resource(void), n_class_set(void), n_class_set2(void), n_bread(void);
static const struct { u32 a; void *to; } quick[] = { {0x4343c8, n_node}, {0x1df4f0, n_ray}, {0x473dd0, n_mapat}, {0x4ce820, n_sphere}, {0x4ce980, n_union}, {0x4cf920, n_mul33}, {0x433530, n_visible}, {0x42caf8, n_group}, {0x434108, n_culled}, {0x434690, n_matrix}, {0x434248, n_switches}, {0x42d850, n_bounds}, {0x1c6230, n_height}, {0x1c6800, n_parabola}, {0x3cabc0, n_shape},
    {0x42d9f8, n_bshape}, {0x42dba8, n_bone}, {0x42ceb8, n_pose}, {0x42c458, n_pose3}, {0x436f10, n_inner}, {0x434750, n_collect}, {0x3cba10, n_lights}, {0x3cd238, n_light}, {0x436f58, n_enqueue}, {0x1ebd30, n_land}, {0x1e2cf0, n_corners}, {0x1e2ed8, n_corners_box}, {0x1c8c60, n_shade_land}, {0x11aee8, n_places}, {0x1eb9a0, n_craters}, {0x1a18e8, n_surface}, {0x19a738, n_cell_points}, {0x1a0550, n_cell_normals}, {0x1a0d08, n_cells}, {0x2649e8, n_strip_count}, {0x264520, n_strip_write}, {0x265238, n_tri}, {0x265408, n_tri2}, {0x264ee0, n_tris}, {0x3cbeb0, n_direct}, {0x3f0430, n_figure}, {0x58c3f0, n_schedule}, {0x436ba0, n_view}, {0x42e180, n_balls}, {0x53a6c0, n_sema_signal}, {0x53a6d0, n_sema_signal}, {0x53a6e0, n_sema_wait}, {0x53a6f0, n_sema_poll}, {0x53a700, n_sema_poll}, {0x3d0db8, n_wait}, {0x108380, n_plan}, {0x101fe8, n_search}, {0x2d36d8, n_camera}, {0x4c59a8, n_attr_class}, {0x5a03b0, n_find_class}, {0x4d65e8, n_zread}, {0x3e8d60, n_resource}, {0x4c1990, n_class_set}, {0x4c2238, n_class_set2}, {0x4e5a00, n_bread} };   /* 0x145110 has to stay in place for n_camera */
/* Observers: run before the original function, which then continues normally (its first two instructions must not branch). */
static void o_alloc(Frame *f, Ctx *c) {                        /* 4f4080: allocate(size, alignment, ...) */
    if (f->r[5] > 0x10000 || f->r[4] > 0x1000000) { say("strange allocation: size %x alignment %x\n", (unsigned)f->r[4], (unsigned)f->r[5]); backtrace(f->r[29], f->r[31]); report_hang(); finish(); }
}
static u32 ring[16][4], ringn;
static void bad_block(const char *w, Frame *f) {
    say("%s: a0 %08x a1 %08x a2 %08x\n", w, (unsigned)f->r[4], (unsigned)f->r[5], (unsigned)f->r[6]);
    for (u32 i = ringn > 16 ? ringn - 16 : 0; i < ringn; i++) say("  heap call %06x(%08x, %08x) from %06x\n", (unsigned)ring[i & 15][0], (unsigned)ring[i & 15][1], (unsigned)ring[i & 15][2], (unsigned)ring[i & 15][3]);
    backtrace(f->r[29], f->r[31]); report_hang(); finish();
}
static void note(u32 fn, Frame *f) { static int once; if ((f->r[29] & 15) && !once++) { say("misaligned stack %08x\n", (unsigned)f->r[29]); backtrace(f->r[29], f->r[31]); } u32 *r = ring[ringn++ & 15]; r[0] = fn; r[1] = f->r[4]; r[2] = f->r[5]; r[3] = f->r[31] - D; }
static int outside(u32 a) { return a < 0x991000 + D || a >= RAM_TOP + D; }
static void o_insert(Frame *f, Ctx *c) { note(0x4f49b8, f); if (outside(f->r[4]) || f->r[5] > 0x2000000) bad_block("bad free block", f); }
static void o_find(Frame *f, Ctx *c) { note(0x4f4bf0, f); if (f->r[4] > 0x1800000) bad_block("bad request", f); }
static void o_free(Frame *f, Ctx *c) { note(0x4f42b8, f); if (f->r[4] && outside(f->r[4])) bad_block("bad free", f); }
static void o_found(Frame *f, Ctx *c) {                        /* 4f41b4: block a1 found for size s1, alignment s0 */
    note(0x4f41b4, f); u32 b = f->r[5], al = f->r[16]; if (!outside(b) && al && al <= 0x10000) return;
    say("found block %08x, alignment s0 %08x, s2 %08x s3 %08x sp %08x\n", (unsigned)b, (unsigned)al, (unsigned)f->r[18], (unsigned)f->r[19], (unsigned)f->r[29]); bad_block("after search", f);
}
static void o_class(Frame *f, Ctx *c) {                        /* 4f1798: initialise class a0; before 4f1460 has collected the classes this is too early */
    u32 *k = (u32 *)f->r[4]; static int n; if (!(k[8] & 0x800) && n++ < 4) { say("class %06x initialised early, flags %x, ra %06x\n", (unsigned)(f->r[4] - D), (unsigned)k[8], (unsigned)(f->r[31] - D)); backtrace(f->r[29], f->r[31]); }
}
static void o_merge(Frame *f, Ctx *c) { say("classes collected (4f1460), new list %06x pending %06x\n", (unsigned)*(u32 *)(0x807940 + D), (unsigned)*(u32 *)(0x80793c + D)); }
static void o_inflate(Frame *f, Ctx *c) {                      /* 4d6708: before each inflate call; z_stream at s0 + 44 */
    static int n; u32 *z = (u32 *)(f->r[16] + 44), *b = z[7] ? (u32 *)((u32 *)z[7])[5] : 0; if (n++ > 60) return;
    if (n < 12) { u32 *o = (u32 *)f->r[16]; u8 *q = (u8 *)(f->r[16] + 100); say("inflate object %08x base %u in %u out %u first bytes %02x %02x %02x %02x\n", (unsigned)o, (unsigned)o[7], (unsigned)o[8], (unsigned)o[9], q[0], q[1], q[2], q[3]); } else return;
    say("inflate in %u+%u out %u+%u msg %.40s state %d", (unsigned)z[2], (unsigned)z[1], (unsigned)z[5], (unsigned)z[4], z[6] ? (char *)z[6] : "-", z[7] ? (int)((u32 *)z[7])[0] : -1);
    if (b) say(" block mode %d last %d left %d bits %d buffer %08x\n", (int)b[0], (int)b[6], (int)b[1], (int)b[7], (unsigned)b[8]); else say("\n");
}
static void o_zseek(Frame *f, Ctx *c) {                        /* 4d66a0: position of the archive stream before the seek */
    static int n; if (1) return; u32 *o = (u32 *)f->r[16], *st = (u32 *)o[6], *vt = (u32 *)st[0];
    say("inflate source %08x reports position %u (want %u + %u), read %06x seek %06x fields", (unsigned)st, *(unsigned *)f->r[29], (unsigned)o[7], (unsigned)o[13], (unsigned)(vt[5] - D), (unsigned)(vt[7] - D)); for (int i = 1; i < 12; i++) say(" %x", (unsigned)st[i]); say("\n");
}
static int fsn;
static void o_fs(Frame *f, const char *w) { if (1) return; u32 h = f->r[4]; say("fs %s(%x, %u, %x) from %06x", w, (unsigned)h, (unsigned)f->r[5], (unsigned)f->r[6], (unsigned)(f->r[31] - D)); if (!outside(h)) { u32 *q = (u32 *)h; if (*w == 's') say(" stream pos %u handle %x", (unsigned)q[2], (unsigned)q[1]); else say(" pos %u left %u", (unsigned)q[20], (unsigned)q[21]); } say("\n"); }
static void o_fs1(Frame *f, Ctx *c) { o_fs(f, "low-seek"); }
static void o_fs2(Frame *f, Ctx *c) { o_fs(f, "low-read"); }
static void o_fs3(Frame *f, Ctx *c) { o_fs(f, "stream-seek"); }
static void xo(const char *w, int i, u32 o, u32 k) {
    static int n; if (o && !outside(o) && *(u32 *)o || n++ > 12) return; say("object xom %s %d: %08x", w, i, (unsigned)o);
    if (o && !outside(o)) for (int j = 0; j < 4; j++) say(" %08x", (unsigned)((u32 *)o)[j]);
    say(" (from %08x)\n", (unsigned)k);
}
static void o_x1(Frame *f, Ctx *c) { u32 *t = (u32 *)(*(u32 *)(f->r[17] + 124) + f->r[30]); say("object xom type %.32s count %u\n", (char *)(t + 8), (unsigned)t[2]); xo("new", f->r[23] - 1, f->r[4], 0); }
static void o_x2(Frame *f, Ctx *c) { xo("clone", f->r[18] - 1, f->r[2], f->r[20]); }
static void o_x3(Frame *f, Ctx *c) {                         /* reports which load destroys a later object */
    u32 *l = *(u32 **)(f->r[17] + 28), cnt = *(u32 *)(f->r[17] + 88), me = f->r[18]; static int hit; static u32 before[40];
    if (!hit) for (u32 i = me; i <= cnt && i < me + 40; i++) if (!*(u32 *)l[i]) { hit = 1;
        say("object xom %u at %08x destroyed before load %u of %u\n", (unsigned)i, (unsigned)l[i], (unsigned)me, (unsigned)cnt);
        for (u32 j = me - 3; j < i + 2; j++) { say("object xom   %u at %08x, before:", (unsigned)j, (unsigned)l[j]); say(" vtable %08x\n", (unsigned)*(u32 *)l[j]); }
        for (int j = 0; j < 40; j++) say("%s%08x%s", j % 8 ? " " : "object xom   prev was ", (unsigned)before[j], j % 8 == 7 ? "\n" : "");
        for (int j = -8; j < 72; j++) say("%s%08x%s", j & 7 ? " " : "object xom   prev now ", (unsigned)((u32 *)l[me - 1])[j], (j & 7) == 7 ? "\n" : ""); }
    memcpy(before, (void *)l[me], sizeof before);
 xo("load", f->r[18], *(u32 *)(*(u32 *)(f->r[17] + 28) + f->r[19]), *(u32 *)(f->r[17] + 88)); }
static u32 gfx_no;
void gx_begin(Frame *, Ctx *), gx_end(Frame *, Ctx *), gx_light0(Frame *, Ctx *), gx_light(Frame *, Ctx *), gx_clear(Frame *, Ctx *), gx_report(void);
/* calls of the graphics driver: how often, and the time of the last pictures */
static u32 gfx[8], kicks[16];
static void o_g0(Frame *f, Ctx *c) { gfx_no = ++gfx[0]; gx_begin(f, c); } static void o_g1(Frame *f, Ctx *c) { gfx[1]++; } static void o_g2(Frame *f, Ctx *c) { gfx[2]++; }
static void o_g3(Frame *f, Ctx *c) { kicks[gfx[3]++ & 15] = sceKernelGetSystemTimeLow(); } static void o_g4(Frame *f, Ctx *c) { gfx[4]++; } static void o_g5(Frame *f, Ctx *c) { gfx[5]++; if (0) say("object draw %u vertices of %.40s, ra %x\n", (unsigned)f->r[5], f->r[4] > BASE && !outside(f->r[4]) ? (char *)f->r[4] : "?", (unsigned)(f->r[31] - D)); }
extern u32 tiny_hist[8], tiny_n;
extern u32 n_queued, n_queue_slow, n_resting, n_spheres;
void gfx_report(void) { { extern u32 n_cam, n_cam_saved, n_over; say("camera: %u steps, %u joined with the next; %u pictures with half rates\n", (unsigned)n_cam, (unsigned)n_cam_saved, (unsigned)n_over); }
    extern u32 n_rays, n_rays_saved, n_poses, n_poses_saved, n_events, n_names; gx_report(); { extern u32 n_plans, n_plans_cut, n_plans_drained, plan_most, n_plan_nodes, plan_us; say("computer player: %u steps of planning, %u times put off, %u ended early, longest %u us, %u nodes, together %u ms\n", (unsigned)n_plans, (unsigned)n_plans_cut, (unsigned)n_plans_drained, (unsigned)plan_most, (unsigned)n_plan_nodes, (unsigned)(plan_us / 1000)); } { extern void parts_report(void); parts_report(); } say("scheduler: %u tasks run, %u names fetched\n", (unsigned)n_events, (unsigned)n_names); say("figures: %u poses, %u not needed\n", (unsigned)n_poses, (unsigned)n_poses_saved); say("rays: %u, %u of the camera not needed\n", (unsigned)n_rays, (unsigned)n_rays_saved); say("spheres of groups %u, %u of them at rest; queue %u, %u by the original\n", (unsigned)n_spheres, (unsigned)n_resting, (unsigned)n_queued, (unsigned)n_queue_slow); say("left out as too small: %u; radius in pixels, up to 1 2 4 8 16 32 64, more:", (unsigned)tiny_n); for (int i = 0; i < 8; i++) say(" %u", (unsigned)tiny_hist[i]); say("\n"); say("graphics: begin list %u, end list %u, state %u, kick %u, texture %u, draw %u; ms between kicks:", (unsigned)gfx[0], (unsigned)gfx[1], (unsigned)gfx[2], (unsigned)gfx[3], (unsigned)gfx[4], (unsigned)gfx[5]);
    for (u32 i = gfx[3] > 15 ? gfx[3] - 15 : 1; i < gfx[3]; i++) say(" %u", (unsigned)(kicks[i & 15] - kicks[(i - 1) & 15]) / 1000); say("\n"); }
static void o_hud(Frame *f, Ctx *c) { static int n; u32 h = f->r[19], a = *(u32 *)(h + 204); u32 *v = outside(a) ? 0 : *(u32 **)a; if (n++ < 5 || !v || !v[10]) { say("object hud %08x vtable %08x: +200 %08x +204 %08x vtable %08x entry %08x\n", (unsigned)h, (unsigned)*(u32 *)h, (unsigned)*(u32 *)(h + 200), (unsigned)a, (unsigned)v, v && (u32)v > BASE ? (unsigned)v[10] : 0); for (int i = 0; i < 64; i++) say("%s%08x", i % 8 ? " " : "\nobject ", (unsigned)((u32 *)h)[i]); say("\n"); } }
static void o_worm(Frame *f, Ctx *c) { u8 *w = (u8 *)f->r[2]; say("object worm %u at %08x:", (unsigned)f->r[19], (unsigned)w); if (!outside((u32)w)) for (int i = 288; i < 308; i++) say(" %02x", w[i]); say("\n"); }
static void o_turn(Frame *f, Ctx *c) { u32 *t = (u32 *)f->r[19]; say("object turn slot %u team %u:", (unsigned)f->r[17], *(u8 *)f->r[3]); for (int i = 0; i < 24; i++) say(" %x", (unsigned)t[27 + i]); say("\n"); }
/* once per picture, in the middle of functions: the complete way through emu_tramp */
static const struct { u32 a; void (*o)(Frame *, Ctx *); } observers[] = { {0x3d1eb0, o_g0}, {0x3d2820, gx_end}, {0x3d0d58, gx_clear} };
/* at the start of functions, often: the light way */
/* The game sets a named text of its data bank. "map.txt" (tests) names the level of the next match, such as Multi.CarpetCapers. */
static char map_name[40];
static void o_text(Frame *f, Ctx *c) {
    const char *name = *(const char **)f->r[4], *v = (const char *)f->r[5]; if (!name || !v) return; int use = !strcmp(name, "WXD.Level.Current") && v[0]; if (!use && strncmp(name, "Land.", 5) && strncmp(name, "WXD.Level", 9)) return;
    say("map: %s = %s from %06x\n", name, v, (unsigned)(f->r[31] - D)); if (use && map_name[0]) f->r[5] = (u32)map_name;
}
/* The file "seed.txt" fixes the start value of the random numbers: the same scene in every run, for measurements. */
u32 seed;
static void o_seed(Frame *f, Ctx *c) { static int n; if (n++ < 24) say("random numbers start at %08x, asked by %06x\n", (unsigned)f->r[4], (unsigned)(f->r[31] - D)); if (seed) f->r[4] = seed; }
/* 4fc0a8 = lua_setgcthreshold(state, kbytes): the scripts' update passes 0, a complete garbage collection twice a picture. Every 16th does. */
static void o_lua_gc(Frame *f, Ctx *c) { static u32 n; if (f->r[5] == 0 && (++n & 15)) f->r[5] = (*(u32 *)(*(u32 *)(f->r[4] + 16) + 48) >> 10) + 1; }
/* 3b25a8(game, ms): one picture. The PAL game always passes 40 ms (25 pictures a second); the logic runs in steps of 20 ms whatever is
   passed. Above 25 pictures a second the real time is passed, so that the game keeps its speed; below that it slows down as on the PS2.
   Runs with a fixed seed keep the 40 ms: they are compared with each other. */
extern void o_plan_end(Frame *, Ctx *), o_reach(Frame *, Ctx *);
static void o_time_step(Frame *f, Ctx *c) {
    static u32 last, rest, n, sum, t0; u32 now = sceKernelGetSystemTimeLow(), d = now - last + rest; last = now; if (f->r[5] != 40 || seed) return;
    { extern int ahead; extern u32 show_time(void); static u32 over; if (ahead > 0) { d = show_time() + over; over = d % 1000; f->r[5] = d / 1000; sum += f->r[5]; if (++n == 100) { say("game time %u ms in %u ms\n", (unsigned)sum, (unsigned)(now - t0) / 1000); n = sum = 0; t0 = now; } return; } }
    u32 ms = d / 1000; rest = d % 1000; if (ms >= 40) { ms = 40; rest = 0; } if (ms < 10) ms = 10; f->r[5] = ms;
    sum += ms; if (++n == 300) { say("game time %u ms in %u ms\n", (unsigned)sum, (unsigned)(now - t0) / 1000); n = sum = 0; t0 = now; }
}
static const struct { u32 a; void (*o)(Frame *, Ctx *); } light[] = {
#ifdef PLANCHECK
    {0x102f68, o_reach},
#endif
    {0x104908, o_plan_end}, {0x0251f80, o_text}, {0x3b25a8, o_time_step}, {0x4fc0a8, o_lua_gc}, {0x3be228, o_seed}, {0x3be358, o_seed}, {0x3be490, o_seed}, {0x559930, o_seed}, {0x3d4808, gx_light0}, {0x3d4890, gx_light} };
extern void hook_tramp(void), obs_tramp(void); extern int fixed_set;
/* fast.c: rewritten hot functions; the file "slow.txt" leaves them out, for comparisons */
extern u32 fast_tree(Frame *, Ctx *), fast_1f0478(Frame *, Ctx *), fast_1f05f0(Frame *, Ctx *), fast_1f3e10(Frame *, Ctx *), fast_1f3ed8(Frame *, Ctx *);
static const struct { u32 a; u32 (*h)(Frame *, Ctx *); } fast[] = { {0x1efa38, fast_tree}, {0x1f0478, fast_1f0478}, {0x1f05f0, fast_1f05f0}, {0x1f3e10, fast_1f3e10}, {0x1f3ed8, fast_1f3ed8}, {0x3cf848, gx_sprites} };
#define NF (sizeof fast / sizeof *fast)
u32 hook_call(Frame *f, Ctx *c, int i) {
    if (i >= 0x1000) { observers[i - 0x1000].o(f, c); return 0; }
    u32 r = i >= 0x800 ? fast[i - 0x800].h(f, c) : hooks[i].h(f, c); set_v0(f, c, r); return r; }
/* a function's place in hot.bin, or the original one; and back */
static u32 moved(u32 a) { const u32 *h = (u32 *)HOT; for (u32 i = 0; i < h[0]; i++) if (h[1 + 3 * i] == a + D) return h[2 + 3 * i] - D; return a; }
static u32 moved_end(u32 a, u32 b) { const u32 *h = (u32 *)HOT; for (u32 i = 0; i < h[0]; i++) if (h[1 + 3 * i] == a + D) return h[3 + 3 * i] - D; return b; }
static u32 original(u32 a) { const u32 *h = (u32 *)HOT; for (u32 i = 0; i < h[0]; i++) if (a + D >= h[2 + 3 * i] && a + D < h[3 + 3 * i]) return h[1 + 3 * i] - D; return a; }
u32 orig_addr(u32 a) { return original(a); }
u32 hot_addr(u32 a) { return moved(a) + D; }
/* Stop watches for whole functions with everything they call: "timed.txt" holds their addresses. Once a second: milliseconds and calls
   per picture; the call chain of one of them after the other. */
#define NT 400
static struct { u32 a, us, n, deep; } tm[NT]; static u32 ntm, tm_ra[256], tm_id[256], tm_t[256], tm_d, tm_chain = ~0u, tm_said[NT]; extern void o_time(void), time_exit(void);
/* "args.txt": one of the timed functions; its time is split by its second argument (the root of the scene for 436ba0 and 42e180) */
static struct { u32 key, us, n; } by_arg[128]; static u32 arg_fn, tm_key[256];
void time_enter(Frame *f, Ctx *c, u32 i) {
    tm_key[tm_d] = tm[i].a == arg_fn ? f->r[5] : 0;
    if (i == tm_chain && tm_said[i] < 2) { tm_chain = ~0u; tm_said[i]++; say("%06x", (unsigned)tm[i].a); backtrace(f->r[29], f->r[31]); }
    tm_ra[tm_d] = f->r[31]; tm_id[tm_d] = i; tm[i].n++; tm[i].deep++; f->r[31] = (u32)time_exit; tm_t[tm_d++] = sceKernelGetSystemTimeLow();
}
/* "kids.txt": pairs start end of functions; every call they make is timed, sorted by the function called, virtual ones too */
extern void o_kid(void);
void kid_enter(Frame *f, Ctx *c, u32 to) {
    static struct { u32 to, i; } memo[1024]; u32 h = to >> 2 & 1023, i = 0; if (memo[h].to == to) { time_enter(f, c, memo[h].i); return; }
    u32 a = original(to - D); while (i < ntm && tm[i].a != a) i++; if (i == ntm) { if (ntm == NT) i = 0; else tm[ntm++].a = a; } memo[h].to = to; memo[h].i = i; time_enter(f, c, i);
}
u32 task_watch;
u32 task_timed(u32 task, u32 time, u32 fn) {
    extern u32 node_call(u32, u32, u32); u32 a = original(fn - D), i = 0; while (i < ntm && tm[i].a != a) i++; if (i == ntm) { if (ntm == NT) i = 0; else tm[ntm++].a = a; }
    u32 t = sceKernelGetSystemTimeLow(), r = node_call(task, time, fn); tm[i].us += sceKernelGetSystemTimeLow() - t; tm[i].n++; return r;
}
/* the timed functions of a single picture, if it took longer than 45 ms */
void time_picture(u32 us, u32 draws) {
    static u32 last[NT], lines; int slow = us > 45000 && draws > 150 && lines < 300; if (slow) { lines++; extern u32 pic_no; say("LONG %u: %u ms, %u draws, until %u:", (unsigned)pic_no, (unsigned)us / 1000, (unsigned)draws, (unsigned)sceKernelGetSystemTimeLow()); }
    for (u32 i = 0; i < ntm; i++) { u32 v = tm[i].us, d = v >= last[i] ? v - last[i] : v; last[i] = v; if (slow && d > 900) say(" %x %u.%u", (unsigned)tm[i].a, (unsigned)d / 1000, (unsigned)d / 100 % 10); }
#ifdef EMUHIST
    extern u32 emu_place[256], emu_from[256], emu_calls[256]; u32 all = 0; for (int i = 0; i < 256; i++) all += emu_calls[i]; if (slow) say(" emulated %u:", (unsigned)all);
    for (int j = 0; j < 14 && slow; j++) { int b = 0; for (int i = 1; i < 256; i++) if (emu_calls[i] > emu_calls[b]) b = i; if (!emu_calls[b]) break; say(" %x<%x %u", (unsigned)emu_place[b], (unsigned)(emu_from[b] - D), (unsigned)emu_calls[b]); emu_calls[b] = 0; }
    memset(emu_calls, 0, sizeof emu_calls);
#endif
    if (slow) say("\n");
}
u32 time_leave(void) { u32 t = sceKernelGetSystemTimeLow(), i = tm_id[--tm_d]; if (tm_key[tm_d]) { u32 k = 0; while (k < 127 && by_arg[k].key && by_arg[k].key != tm_key[tm_d]) k++; by_arg[k].key = tm_key[tm_d]; by_arg[k].us += t - tm_t[tm_d]; by_arg[k].n++; } if (!--tm[i].deep) tm[i].us += t - tm_t[tm_d]; return tm_ra[tm_d]; }
void time_report(u32 pictures) {
    static u32 turn; if (!ntm) return; say("times:"); if (ntm == NT) say(" (list full)"); for (u32 i = 0; i < ntm; i++) { u32 v = tm[i].us / pictures; if (v < 20) { tm[i].us = tm[i].n = 0; continue; } say(" %06x %u.%02u ms (%u)", (unsigned)tm[i].a, (unsigned)v / 1000, (unsigned)v % 1000 / 10, (unsigned)(tm[i].n / pictures)); tm[i].us = tm[i].n = 0; } say("\n"); tm_chain = turn++ % ntm;
    if (arg_fn) { say("by argument %06x:", (unsigned)arg_fn); for (int j = 0; j < 16; j++) { u32 b = 0; for (u32 k = 1; k < 128; k++) if (by_arg[k].us > by_arg[b].us) b = k; if (!by_arg[b].us) break; say(" %08x/%u %u us (%u)", (unsigned)by_arg[b].key, *(u16 *)(by_arg[b].key + 6), (unsigned)(by_arg[b].us / pictures), (unsigned)(by_arg[b].n / pictures)); by_arg[b].us = 0; } memset(by_arg, 0, sizeof by_arg); say("\n"); }
}
void hooks_install(void) {
    { extern void fast_init(void); fast_init(); }
    { SceUID o = sceIoOpen("seed.txt", PSP_O_RDONLY, 0); char t[12] = {0}; unsigned v = 0; if (o >= 0) { sceIoRead(o, t, 11); sceIoClose(o); sscanf(t, "%u", &v); seed = v; } }
    { SceUID o = sceIoOpen("map.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoRead(o, map_name, sizeof map_name - 1); sceIoClose(o); map_name[strcspn(map_name, "\r\n ")] = 0; } }
    for (unsigned i = 0; i < sizeof direct / sizeof *direct; i++) { u32 *t = (u32 *)(direct[i].a + D); t[0] = 2u << 26 | ((u32)direct[i].to >> 2 & 0x3ffffff); t[1] = 0; }
    u32 *p = (u32 *)HOOK_CODE;
    for (unsigned i = 0; i < sizeof observers / sizeof *observers; i++) {
        u32 *t = (u32 *)(observers[i].a + D), w0 = t[0], w1 = t[1]; t[0] = 2u << 26 | ((u32)p >> 2 & 0x3ffffff); t[1] = 0;
        *p++ = 0x27bdfff0; *p++ = 0xafbf0000; *p++ = 0xafa10004; *p++ = 0x3c010000 | STUBS >> 16; *p++ = 0x8c210000 | (STUBS & 0xffff); *p++ = 0x0020f809; *p++ = 0;
        *p++ = 1; *p++ = 12; *p++ = 0; *p++ = 0xf0001000 | i; *p++ = 0x8fbf0000; *p++ = 0x8fa10004; *p++ = 0x27bd0010; *p++ = w0; *p++ = w1; *p++ = 2u << 26 | ((u32)(t + 2) >> 2 & 0x3ffffff); *p++ = 0;
    }
#define AT(x) *p++ = 0x3c010000 | (u32)(x) >> 16; *p++ = 0x34210000 | ((u32)(x) & 0xffff)
#define JUMP(x) *p++ = 2u << 26 | ((u32)(x) >> 2 & 0x3ffffff)
#define PATCH(a) u32 *t = (u32 *)((a) + D), w0 = t[0], w1 = t[1]; t[0] = 2u << 26 | ((u32)p >> 2 & 0x3ffffff); t[1] = 0
    for (unsigned i = 0; i < sizeof light / sizeof *light; i++) { PATCH(light[i].a); u32 back = (u32)(p + 6);
        *p++ = 0x3c190000 | back >> 16; *p++ = 0x37390000 | (back & 0xffff); AT(light[i].o); JUMP(obs_tramp); *p++ = 0; *p++ = w0; *p++ = w1; JUMP(t + 2); *p++ = 0; }
    { PATCH(0x3cc9f0); AT(&fixed_set); *p++ = 0xac200000; *p++ = w0; *p++ = w1; JUMP(t + 2); *p++ = 0; }       /* starts a vertex set: fixed_set = 0 */
    char left[256] = {0}; SceUID slow = sceIoOpen("slow.txt", PSP_O_RDONLY, 0); if (slow >= 0) { sceIoRead(slow, left, sizeof left - 1); sceIoClose(slow); }    /* empty: all of fast[], else the addresses to leave out */
    for (unsigned i = 0; i < sizeof quick / sizeof *quick && !(slow >= 0 && !left[0]); i++) { char h[12]; snprintf(h, sizeof h, "%x", (unsigned)quick[i].a); if (strstr(left, h) || strstr(left, "quick")) { say("left out: %s\n", h); continue; }
        if (quick[i].a == 0x2d36d8) { extern int camera_step(void); if (!camera_step()) { say("camera: other code than expected, left as it is\n"); continue; } }
        u32 *t = (u32 *)(quick[i].a + D); 
#ifdef CLASSCHECK
        { extern void class_orig(u32, u32, u32); class_orig(quick[i].a, t[0], t[1]); }
#endif
        t[0] = 2u << 26 | ((u32)quick[i].to >> 2 & 0x3ffffff); t[1] = 0; }
    if (!(slow >= 0 && !left[0]) && !strstr(left, "1f0f90")) { extern void n_shade(void); extern u32 shade_old[2]; u32 *t = (u32 *)(0x01f0f90 + D); shade_old[0] = t[0]; shade_old[1] = t[1]; t[0] = 2u << 26 | ((u32)n_shade >> 2 & 0x3ffffff); t[1] = 0; }
    {   /* the memory card library: save.c (addresses with a leading 0: these functions are not moved, see relayout.py) */
        extern void mc_slots(void), mc_info(void), mc_open(void), mc_mkdir(void), mc_close(void), mc_seek(void), mc_read(void), mc_write(void), mc_flush(void), mc_format(void), mc_sync(void);
        static const struct { u32 a; void *to; } mc[] = { {0x0542c80, mc_slots}, {0x0543518, mc_info}, {0x0542d40, mc_open}, {0x0542e78, mc_mkdir}, {0x0542eb0, mc_close}, {0x0542f68, mc_seek}, {0x05430d0, mc_read}, {0x05431f0, mc_write},
            {0x0543bc0, mc_flush}, {0x05439d0, mc_format}, {0x05433e0, mc_sync} };
        if (!strstr(left, "nocard")) for (unsigned i = 0; i < sizeof mc / sizeof *mc; i++) { u32 *t = (u32 *)(mc[i].a + D); t[0] = 2u << 26 | ((u32)mc[i].to >> 2 & 0x3ffffff); t[1] = 0; }
    }
#ifdef MESHCHECK
    { extern u32 mesh_seen(u32, u32, u32); u32 to = (0x0267ff8 + D) >> 2 & 0x3ffffff, *q = (u32 *)((*(u32 *)(0x01a1eb0 + D) & 0x3ffffff) << 2); int i = 0;        /* the call lies in a stub */
      while (i < 24 && (q[i] & 0x3ffffff) != to) i++;
      if (i < 24) q[i] = (q[i] & 0xfc000000) | ((u32)mesh_seen >> 2 & 0x3ffffff); else say("MESHCHECK: other code\n"); }
#endif
    if (!(slow >= 0 && !left[0]) && !strstr(left, "carve")) { extern int carve_hook(void); if (!carve_hook()) say("explosions: other code than expected, left as it is\n"); }
    { extern int osk_hook(void); if (!osk_hook()) say("keyboard: other code than expected, the game keeps its own\n"); }
    if (!(slow >= 0 && !left[0]) && !strstr(left, "walk")) { extern int walk_hook(void); if (!walk_hook()) say("walk map: other code than expected, left as it is\n"); }
    if (!(slow >= 0 && !left[0]) && !strstr(left, "22ec10")) { extern void emitter_hook(void); emitter_hook(); }
    if (!(slow >= 0 && !left[0]) && !strstr(left, "4f4bf0")) {      /* malloc: only the search in its middle is replaced */
        extern void best_fit(void); extern u32 best_fit_back; u32 *t = (u32 *)(0x4f4bf0 + 0x108 + D);
        if (t[0] == 0x8d050000 && t[1] == 0x8ca20000 && t[27] == 0x809021) { best_fit_back = (u32)(t + 27); t[0] = 2u << 26 | ((u32)best_fit >> 2 & 0x3ffffff); t[1] = 0; } else say("malloc: other code than expected, left as it is\n");
    }
    for (unsigned k = 0, nh = sizeof hooks / sizeof *hooks; k < nh + (slow >= 0 && !left[0] ? 0 : NF); k++) {
        if (k >= nh && left[0]) { char h[12]; snprintf(h, sizeof h, "%x", (unsigned)fast[k - nh].a); if (strstr(left, h)) { say("left out: %s\n", h); continue; } }
        PATCH(k < nh ? hooks[k].a : fast[k - nh].a); (void)w0; (void)w1; AT(k < nh ? hooks[k].h : fast[k - nh].h); JUMP(hook_tramp); *p++ = 0; }
    { SceUID o = sceIoOpen("timed.txt", PSP_O_RDONLY, 0); static char t[1024]; if (o >= 0) { sceIoRead(o, t, sizeof t - 1); sceIoClose(o); }
        for (char *q = t; *q && ntm < NT;) { char *e; u32 a = strtoul(q, &e, 16); if (e == q) break; q = e; tm[ntm].a = a; u32 *w = (u32 *)(moved(a) + D); int j0 = w[0] >> 26 == 2, j1 = w[1] >> 26 == 2, k = j0 ? 2 : j1 ? 3 : 2; u32 o3[3] = {w[0], w[1], w[2]}; { int bad = 0; for (int i = 0; i < k; i++) { u32 o = o3[i] >> 26; if (!(i == 0 && j0) && !(i == 1 && (j0 || j1)) && ((o >= 4 && o <= 7) || (o >= 20 && o <= 23) || o == 1 || (o3[i] & 0xfc00003e) == 8 || (o == 17 && (o3[i] >> 21 & 31) == 8))) bad = 1; } if (bad) { say("%06x starts with a branch, not timed\n", (unsigned)a); continue; } }
            w[0] = 2u << 26 | ((u32)p >> 2 & 0x3ffffff); w[1] = 0; u32 back = (u32)(p + 7);
            *p++ = 0x3c190000 | back >> 16; *p++ = 0x37390000 | (back & 0xffff); AT(o_time); JUMP(obs_tramp); *p++ = 0x24180000 | ntm++; *p++ = 0; for (int i = 0; i < k; i++) *p++ = o3[i]; if (!j0 && !j1) { JUMP(w + 2); *p++ = 0; } } }
    { SceUID o = sceIoOpen("args.txt", PSP_O_RDONLY, 0); char t[12] = {0}; if (o >= 0) { sceIoRead(o, t, 11); sceIoClose(o); arg_fn = strtoul(t, 0, 16); } }
    { SceUID o = sceIoOpen("tasks.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); task_watch = 1; } }
    { extern int hud_off; SceUID o = sceIoOpen("nohud.txt", PSP_O_RDONLY, 0); if (o >= 0) { char t[12] = {0}; sceIoRead(o, t, 11); sceIoClose(o); extern int hud_only; sscanf(t, "%d %d", &hud_off, &hud_only);       /* second number: only this part */ } }
    { extern int cam_all; SceUID o = sceIoOpen("cam2.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); cam_all = 1; } }
    { extern int rays_all; SceUID o = sceIoOpen("rays.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoClose(o); rays_all = 1; } }
    { SceUID o = sceIoOpen("kids.txt", PSP_O_RDONLY, 0); static char t[800]; int seen = 0, lost = 0; if (o >= 0) { sceIoRead(o, t, sizeof t - 1); sceIoClose(o); }
        for (char *q = t; *q;) { char *e; u32 a = strtoul(q, &e, 16), b; if (e == q) break; b = strtoul(e, &q, 16); b = moved_end(a, b); a = moved(a);
            for (; a < b; a += 4) { u32 *w = (u32 *)(a + D), v = *w; int jr = v >> 26 == 0 && (v & 0x3f) == 9 && (v >> 21 & 31) && v != 0x0020f809;   /* not the call of the instruction helper */ if (v >> 26 != 3 && !jr) { if (v >> 26 == 2 && ((v & 0x3ffffff) << 2) >= STUBS) lost++; continue; }
                seen++; *w = 3u << 26 | ((u32)p >> 2 & 0x3ffffff); u32 to = (v & 0x3ffffff) << 2; if (jr) { *p++ = (v >> 21 & 31) << 21 | 24 << 11 | 0x21; *p++ = 0; } else { *p++ = 0x3c180000 | to >> 16; *p++ = 0x37180000 | (to & 0xffff); }
                *p++ = 0x0300c821; AT(o_kid); JUMP(obs_tramp); *p++ = 0; } }
        if (seen) say("calls timed: %d places, %d jumps into stubs left alone\n", seen, lost); }
}
