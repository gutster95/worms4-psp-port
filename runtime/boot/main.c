/* Starts the translated game at its real entry point. */
#include "boot.h"
#include "me.h"
#include "../core/watchdog.h"
#include <psppower.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
PSP_MODULE_INFO("W4Boot", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
PSP_HEAP_SIZE_KB(256);
static SceUID out = -1; int testing; static Ctx ctx __attribute__((aligned(16)));
void say(const char *f, ...) { if (out < 0) return; char s[400]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v); if (n > 399) n = 399; sceIoWrite(out, s, n); }
void finish(void) { static volatile int once; if (once++) sceKernelSleepThread(); me_stop(); say("done\n"); sceIoClose(out); sceKernelExitGame(); sceKernelSleepThread(); }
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
static int exit_thread(SceSize n, void *p) {
    int cb = sceKernelCreateCallback("exit", on_exit, 0), r = sceKernelRegisterExitCallback(cb); if (cb < 0 || r < 0) say("no exit callback %08x %08x\n", cb, r);
#ifdef HOMETEST
    sceKernelDelayThread(HOMETEST * 1000000); say("test: the exit callback is called\n"); sceKernelNotifyCallback(cb, 0);
#endif
    sceKernelSleepThreadCB(); return 0;
}
/* 444 MHz is what the game runs at (the user's decision; 333 is too slow). Only ARK-5 can do it, in steps from 333; elsewhere it stays at 333. ARK keeps
   the clock until the PSP is restarted, so it may already be up. clock.txt: another number of MHz. */
extern void sctrlHENSetSpeed(int cpu, int bus); extern u32 sctrlHENGetSpeed(void);
static void clock_up(void) {
    int mhz = 444; char t[8] = {0}; SceUID o = sceIoOpen("clock.txt", PSP_O_RDONLY, 0); if (o >= 0) { sceIoRead(o, t, 7); sceIoClose(o); sscanf(t, "%d", &mhz); } if (mhz > 444) mhz = 444;
    if (sceIoDevctl("kemulator:", 3, 0, 0, 0, 0) == 0) { scePowerSetClockFrequency(333, 333, 166); say("clock: emulator\n"); return; }
    u32 was = sctrlHENGetSpeed(); if (was > 333) { say("clock: %u MHz already, %d asked for\n", (unsigned)was, mhz); return; }
    scePowerSetClockFrequency(333, 333, 166); if (mhz > 333) { sctrlHENSetSpeed(mhz, mhz / 2); sceKernelDelayThread(100000); } say("clock: %u MHz, before %u, %d asked for\n", (unsigned)sctrlHENGetSpeed(), (unsigned)was, mhz);
}
static int stop_asked(void) { char s[160]; snprintf(s, sizeof s, "%s/stop.txt", home); SceUID o = sceIoOpen(s, PSP_O_RDONLY, 0); if (o < 0) return 0; sceIoClose(o); return 1; }      /* stop.txt: ends a run of more than 15 minutes cleanly */
int main(void) {
    getcwd(home, sizeof home);
    SceUID m = sceKernelAllocPartitionMemory(2, "w4", PSP_SMEM_Addr, HOT + HOT_SIZE - BASE, (void *)BASE);   /* first of all: the heap goes behind it */
    if (m >= 0) trace_memory();
    /* seconds.txt makes it a test run, which ends by itself; without it the game is played: no end, no pictures, and the log only when there is a log.txt */
    char t[8] = {0}; int k = 5; SceUID w = sceIoOpen("seconds.txt", PSP_O_RDONLY, 0), l = sceIoOpen("log.txt", PSP_O_RDONLY, 0); if (w >= 0) { testing = 1; sceIoRead(w, t, 7); sceIoClose(w); sscanf(t, "%d", &k); } if (l >= 0) sceIoClose(l);
    if (testing || l >= 0) out = sceIoOpen("results.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (testing) { wd_report = report; wd_asked = stop_asked; watchdog(k, out); } clock_up();
    { SceUID t = sceKernelCreateThread("exit", exit_thread, 0x11, 0x2000, THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); }
    say("free %u\n", (unsigned)sceKernelMaxFreeMemSize());
    if (m < 0) { say("no memory %08x\n", m); finish(); }
    memset((void *)BASE, 0, HOT + HOT_SIZE - BASE);
    say("image %d stubs %d, left %u\n", load("image.bin", BASE), load("stubs.bin", STUBS) + load("hot.bin", HOT), (unsigned)sceKernelMaxFreeMemSize()); *(u32 *)STUBS = (u32)emu_tramp;
    { SceUID w = sceIoOpen("watch.txt", PSP_O_RDONLY, 0); char t[16] = {0}; unsigned a = 0; if (w >= 0) { sceIoRead(w, t, 15); sceIoClose(w); sscanf(t, "%x", &a); } if (a) { emu_watch_hit = watch_hit; emu_watch = (u32 *)(a + D); emu_watched = *emu_watch; } }
    trace_load(); hooks_install(); emu_syscall = kernel_call; emu_unknown = unknown; emu_count = count; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
    me_init(); set_ctx(&ctx); kernel_main_thread(&ctx); hw_start(); u32 io[13] = {0}; game_call(0x100008 + D, io); say("entry returned\n"); finish(); return 0;
}
