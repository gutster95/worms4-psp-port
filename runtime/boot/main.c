/* Starts the translated game at its real entry point. */
#include "boot.h"
#include "me.h"
#include "../core/watchdog.h"
#include <psppower.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <psploadexec_kernel.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
PSP_MODULE_INFO("W4Boot", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
PSP_HEAP_SIZE_KB(256);
static SceUID out = -1; int testing; static Ctx ctx __attribute__((aligned(16)));
/* On the memory stick what was written only counts once the file is closed: a log of a start that hangs would be empty. So the first lines are closed one by one;
   the later ones are only put aside and written by a thread of low priority, because a write costs the game some ms. */
static int sure; static SceUID sure_one; extern char home[]; static char put[2][6144]; static int put_n, put_at;
static void sure_write(const char *s, int n) { char p[160]; snprintf(p, sizeof p, "%s/results.txt", home); sceIoWrite(out, s, n); sceIoClose(out); out = sceIoOpen(p, PSP_O_WRONLY | PSP_O_APPEND, 0777); }
static void say_sure(const char *s, int n) {
    static int lines; sceKernelWaitSema(sure_one, 1, 0);
    if (lines < 250) { lines++; sure_write(s, n); } else if (put_n + n <= (int)sizeof put[0]) { memcpy(put[put_at] + put_n, s, n); put_n += n; }
    sceKernelSignalSema(sure_one, 1);
}
static void sure_flush(void) { sceKernelWaitSema(sure_one, 1, 0); int n = put_n, k = put_at; put_at ^= 1; put_n = 0; sceKernelSignalSema(sure_one, 1); if (n) sure_write(put[k], n); }
static u32 real_mhz(void);
static int sure_thread(SceSize n, void *p) { for (int i = 0;; i++) { sceKernelDelayThread(2000000); if (i % 5 == 0) say("real clock %u MHz\n", (unsigned)real_mhz()); sure_flush(); } return 0; }
void say(const char *f, ...) { if (out < 0) return; char s[400]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v); if (n > 399) n = 399; if (sure) { say_sure(s, n); return; } sceIoWrite(out, s, n); }
extern int sctrlKernelLoadExecVSHMs2(const char *, struct SceKernelLoadExecVSHParam *), sctrlKernelLoadExecVSHEf2(const char *, struct SceKernelLoadExecVSHParam *);
static void next_program(void) {                                 /* next.txt: what a test run started from the memory stick starts at its end, e.g. PSPLink again */
    static char p[128]; static struct SceKernelLoadExecVSHParam q; char h[160]; snprintf(h, sizeof h, "%s/next.txt", home); SceUID o = test_open(h); if (o < 0) return; sceIoRead(o, p, sizeof p - 1); sceIoClose(o);
    q.size = sizeof q; q.args = strlen(p) + 1; q.argp = p; q.key = "game"; sctrlKernelLoadExecVSHMs2(p, &q);
}
void finish(void) { static volatile int once; if (once++) sceKernelSleepThread(); me_stop(); say("done\n"); if (sure) sure_flush(); sceIoClose(out); if (testing) next_program(); sceKernelExitGame(); sceKernelSleepThread(); }
void *emu_ptr(u32 a) { return (void *)a; }
static u32 count(void) { return sceKernelGetSystemTimeWide() * 294912 / 1000; }
static void unknown(u32 op, u32 pc) { static int n; if (n++ < 20) say("unknown instruction %08x at %06x\n", (unsigned)op, (unsigned)pc); }
static int load(const char *n, u32 a) { SceUID f = sceIoOpen(n, PSP_O_RDONLY, 0); int t = 0, k; if (f < 0) return f; while ((k = sceIoRead(f, (char *)a + t, 0x40000)) > 0) t += k; sceIoClose(f); return t; }
extern u32 emu_last[32], emu_ra[32], emu_n;
extern u32 *emu_watch, emu_watched; extern void (*emu_watch_hit)(u32, u32, u32); void backtrace(u32 sp, u32 ra);
static void watch_hit(u32 pc, u32 ra, u32 before) { say("WATCH %08x = %08x, seen at %06x (ra %06x), previous helper call %06x\n", (unsigned)emu_watch, (unsigned)emu_watched, (unsigned)pc, (unsigned)(ra - D), (unsigned)before); }
void cd_report(void); void gfx_report(void);
static void report(void) {
    me_stop();
    cd_report(); gfx_report();
    say("helper calls %u, latest (address:return address):", (unsigned)emu_n);
    for (int i = 0; i < 32; i++) { int k = (emu_n + i) & 31; say(" %x:%x", (unsigned)emu_last[k], (unsigned)(emu_ra[k] - D)); }
    say("\n");
}
void report_hang(void) { report(); }
char home[128];
/* trace.bin (TRACE=1 bash tools/run/rebuild.sh, PPSSPP only): code that notes every piece of hot code entered, for tools/analysis/icache.py */
#define TR 0x0aae0000u
#define TRBUF 0x0ab80000u
#define TREND 0x0aec0000u
static int tracing; static u32 tr_seen;
static void trace_memory(void) { SceUID o = sceIoOpen("trace.bin", PSP_O_RDONLY, 0); if (o < 0) return; sceIoClose(o); tracing = sceKernelAllocPartitionMemory(2, "trace", PSP_SMEM_Addr, TREND - TR, (void *)TR) >= 0; }
static void trace_load(void) { if (!tracing) return; memset((void *)TR, 0, TREND - TR); say("trace code %d bytes\n", load("trace.bin", TR)); ((u32 *)TRBUF)[0] = TRBUF + 16; }
#ifdef TRACEC                                                 /* our own code too: make TRACEC=1, every piece calls this */
__attribute__((no_sanitize_coverage)) void __sanitizer_cov_trace_pc(void) { u32 *b = (u32 *)TRBUF; if (!tracing || !b[1] || b[0] > TREND - 64) return; *(unsigned short *)b[0] = 0x8000 | ((u32)__builtin_return_address(0) - 0x08804000u) >> 3; b[0] += 2; }
#endif
void trace_picture(u32 draws) {                                  /* after every picture of the level: three of them are recorded */
    u32 *b = (u32 *)TRBUF; if (!tracing) return; u32 n = tr_seen += draws > 300 || tr_seen >= 30;
    if (n >= 30 && n <= 33) { b[2 + 0] = n; if (n == 30) b[1] = 2; else if (b[0] < TREND - 0x1c0000 && n < 33) { *(unsigned short *)b[0] = 0xffff; b[0] += 2; } else { b[1] = 0; char s[160]; snprintf(s, sizeof s, "%s/trace.raw", home); SceUID o = sceIoOpen(s, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); sceIoWrite(o, b + 4, b[0] - TRBUF - 16); sceIoClose(o); say("trace: %u entries\n", (unsigned)(b[0] - TRBUF - 16) / 2); tracing = 0; } }
}
/* The PS (HOME) button: after the question of the system the game ends between two pictures (present), so that the GE and the Media Engine are at rest;
   while it loads and draws nothing, after two seconds from here. */
volatile int exit_asked;
static int on_exit(int a, int c, void *p) { exit_asked = 1; for (int i = 0; i < 20 && exit_asked == 1; i++) sceKernelDelayThread(100000); if (exit_asked == 1) { say("ending from the outside\n"); finish(); } return 0; }
/* The PSP goes to sleep: nobody may hold the volatile memory then */
extern void vol_give(void), vol_back(void);
static int on_power(int a, int what, void *p) { static int given; if (what & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING)) { if (!given) { given = 1; vol_give(); } } else if ((what & PSP_POWER_CB_RESUME_COMPLETE) && given) { given = 0; vol_back(); } return 0; }
#ifdef VOLTEST                                                 /* every 3 s somebody else takes the volatile memory for 0.3 s and fills it with rubbish; every 12 s the game is saved instead */
extern int sceKernelVolatileMemTryLock(int, void **, int *), sceKernelVolatileMemUnlock(int);
extern void save_test(void);
static int vol_test(SceSize n, void *p) { for (int i = 1;; i++) { sceKernelDelayThread(3000000); if (i % 4 == 0) { save_test(); continue; } vol_give(); void *m = 0; int z = 0, r = sceKernelVolatileMemTryLock(0, &m, &z); if (r >= 0 && m) { memset(m, 0xd5, z); sceKernelDcacheWritebackInvalidateAll(); sceKernelDelayThread(300000); sceKernelVolatileMemUnlock(0); } say("VOLTEST %x %x\n", r, z); vol_back(); } return 0; }
#endif
static int exit_thread(SceSize n, void *p) {
#ifdef VOLTEST
    { SceUID t = sceKernelCreateThread("voltest", vol_test, 0x12, 0x2000, THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); }
#endif
    int cb = sceKernelCreateCallback("exit", on_exit, 0), r = sceKernelRegisterExitCallback(cb); if (cb < 0 || r < 0) say("no exit callback %08x %08x\n", cb, r);
#ifdef HOMETEST
    sceKernelDelayThread(HOMETEST * 1000000); say("test: the exit callback is called\n"); sceKernelNotifyCallback(cb, 0);
#endif
    { int p = sceKernelCreateCallback("power", on_power, 0); if (p >= 0) scePowerRegisterCallback(-1, p); }
    sceKernelSleepThreadCB(); return 0;
}
/* 444 MHz is what the game runs at (the user's decision; 333 is too slow). Only ARK-5 can do it, in steps from 333; elsewhere it stays at 333. ARK keeps
   the clock until the PSP is restarted, so it may already be up. clock.txt: another number of MHz. */
/* what ARK reports is what it was asked for; this counts. 512 instructions of one cycle each in a row, so that the cost of the
   branch does not matter; best of eight (interrupts) */
static u32 real_mhz(void) {
    u32 best = ~0u; for (int i = 0; i < 8; i++) { u32 n = 400, t = sceKernelGetSystemTimeLow(); asm volatile(".set push\n.set noreorder\n1: .rept 512\n nop\n.endr\n addiu %0, %0, -1\n bnez %0, 1b\n nop\n.set pop" : "+r"(n)); t = sceKernelGetSystemTimeLow() - t; if (t < best) best = t; }
    return 400 * 515 / (best ? best : 1);
}
extern void sctrlHENSetSpeed(int cpu, int bus); extern u32 sctrlHENGetSpeed(void);
static void clock_up(void) {
    int mhz = 444; char t[8] = {0}; SceUID o = sceIoOpen("clock.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoRead(o, t, 7); sceIoClose(o); sscanf(t, "%d", &mhz); } if (mhz > 444) mhz = 444;
    if (sceIoDevctl("kemulator:", 3, 0, 0, 0, 0) == 0) { scePowerSetClockFrequency(333, 333, 166); say("clock: emulator\n"); return; }
    u32 was = sctrlHENGetSpeed(); if (was > 333) { say("clock: %u MHz already, %d asked for\n", (unsigned)was, mhz); say("real clock %u MHz\n", (unsigned)real_mhz()); return; }
    scePowerSetClockFrequency(333, 333, 166); say("real clock at 333: %u MHz\n", (unsigned)real_mhz()); if (mhz > 333) { sctrlHENSetSpeed(mhz, mhz / 2); sceKernelDelayThread(100000); } say("clock: %u MHz, before %u, %d asked for\n", (unsigned)sctrlHENGetSpeed(), (unsigned)was, mhz); say("real clock %u MHz\n", (unsigned)real_mhz());
}
static int stop_asked(void) { char s[160]; snprintf(s, sizeof s, "%s/stop.txt", home); SceUID o = test_open(s); if (o < 0) return 0; sceIoClose(o); return 1; }      /* stop.txt: ends a run of more than 15 minutes cleanly */
/* ARK gives a program 55 MB, or only 51 if the PSP has its partition 11 (ARK's high_mem.c): that changes from start to start, whatever the settings. The game gets along with 51 and about
   1.5 MB less for plugins (arena_open in gfx.c). Less than that is the normal memory of 24 MB, because the firmware did not look at MEMSIZE: then starting once more can help. The mark of the
   second start is a file (again.txt, deleted at the next start). sceKernelLoadExec refuses that (80020149), ARK's own call does it. lowmem.txt, for tests: 1, 2: act as if there were too little
   (1: at the first start, 2: always); 3: take away what is above 51 MB; 4: 1.3 MB more than that. */
#define NEED 50000000u
static void enough_memory(int argc, char **argv, int again) {
    u32 have = sceKernelMaxFreeMemSize(); int r = 0; say("start %d, %d arguments, %u bytes free\n", again + 1, argc, (unsigned)have); char t = '0'; SceUID o = test_open("lowmem.txt"); if (o >= 0) { sceIoRead(o, &t, 1); sceIoClose(o); }
    if (t == '3' || t == '4') { u32 want = 50524u * 1024 - (t == '4' ? 1300u * 1024 : 0); if (have > want) { int m = sceKernelAllocPartitionMemory(2, "test", PSP_SMEM_High, have - want, 0); have = sceKernelMaxFreeMemSize(); say("test: %x, %u bytes free now\n", m, (unsigned)have); } }
    if (t == '2' || (t == '1' && !again)) have = 1; if (have >= NEED) return;
    if (!again && argc > 0 && (!strncmp(argv[0], "ms0:", 4) || !strncmp(argv[0], "ef0:", 4))) {
        static char a[200]; static struct SceKernelLoadExecVSHParam p; int n = snprintf(a, sizeof a - 8, "%s", argv[0]) + 1; p.size = sizeof p; p.args = n; p.argp = a; p.key = "game";
        SceUID f = sceIoOpen("again.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (f >= 0) { sceIoClose(f); say("starting again\n"); r = argv[0][0] == 'm' ? sctrlKernelLoadExecVSHMs2(a, &p) : sctrlKernelLoadExecVSHEf2(a, &p); sceIoRemove("again.txt"); }
    }
    say("not enough memory: %u bytes free, second start %08x\n", (unsigned)have, (unsigned)r);
    pspDebugScreenInit(); pspDebugScreenPrintf("\n  Worms 4 cannot start: not enough memory.\n\n  Free: %u KB, needed: %u KB (%08x)\n\n  A PSP-2000, 3000 or Go with the custom firmware ARK is needed.\n  Set \"Use Extra Memory\" in the settings of ARK to Auto or Forced\n  and switch plugins off for games.\n\n  Press X to go back to the menu.\n", (unsigned)have / 1024, NEED / 1024, (unsigned)r);
    SceCtrlData c; do { sceKernelDelayThread(50000); sceCtrlReadBufferPositive(&c, 1); } while (!(c.Buttons & PSP_CTRL_CROSS)); sceKernelExitGame(); sceKernelSleepThread();
}
int main(int argc, char **argv) {
    getcwd(home, sizeof home); int again = sceIoRemove("again.txt") >= 0;
    /* seconds.txt makes it a test run, which ends by itself; without it the game is played: no end, no pictures, and the log only when there is a log.txt */
    char t[8] = {0}; int k = 5; SceUID w = test_open("seconds.txt"), l = sceIoOpen("log.txt", PSP_O_RDONLY, 0); if (w >= 0) { testing = 1; sceIoRead(w, t, 7); sceIoClose(w); sscanf(t, "%d", &k); } if (l >= 0) sceIoClose(l);
    if (testing || l >= 0) out = sceIoOpen("results.txt", PSP_O_WRONLY | PSP_O_CREAT | (again ? PSP_O_APPEND : PSP_O_TRUNC), 0777); if (out >= 0 && !strncmp(home, "ms0", 3)) { sure_one = sceKernelCreateSema("log", 0, 1, 1, 0); sure = 1; SceUID w = sceKernelCreateThread("log", sure_thread, 0x6e, 0x2000, THREAD_ATTR_USER, 0); if (w >= 0) sceKernelStartThread(w, 0, 0); }
    enough_memory(argc, argv, again);
    SceUID m = sceKernelAllocPartitionMemory(2, "w4", PSP_SMEM_Addr, HOT + HOT_SIZE - BASE, (void *)BASE);   /* first of all: the heap goes behind it */
    if (m >= 0) trace_memory();
    if (testing) { wd_report = report; wd_asked = stop_asked; watchdog(k, out); } clock_up();
    { SceUID t = sceKernelCreateThread("exit", exit_thread, 0x11, 0x2000, THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); }
    say("free %u\n", (unsigned)sceKernelMaxFreeMemSize());
    if (m < 0) { say("no memory %08x\n", m); finish(); }
    memset((void *)BASE, 0, HOT + HOT_SIZE - BASE);
    say("image %d stubs %d, left %u\n", load("image.bin", BASE), load("stubs.bin", STUBS) + load("hot.bin", HOT), (unsigned)sceKernelMaxFreeMemSize()); *(u32 *)STUBS = (u32)emu_tramp;
    { SceUID w = test_open("watch.txt"); char t[16] = {0}; unsigned a = 0; if (w >= 0) { sceIoRead(w, t, 15); sceIoClose(w); sscanf(t, "%x", &a); } if (a) { emu_watch_hit = watch_hit; emu_watch = (u32 *)(a + D); emu_watched = *emu_watch; } }
    trace_load(); hooks_install(); emu_syscall = kernel_call; emu_unknown = unknown; emu_count = count; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
    me_init(); set_ctx(&ctx); kernel_main_thread(&ctx); hw_start(); u32 io[13] = {0}; game_call(0x100008 + D, io); say("entry returned\n"); finish(); return 0;
}
