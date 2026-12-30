/* Starts the translated game at its real entry point. */
#include "boot.h"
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
static SceUID out; static Ctx ctx __attribute__((aligned(16)));
void say(const char *f, ...) { char s[400]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v); if (n > 399) n = 399; sceIoWrite(out, s, n); }
void finish(void) { say("done\n"); sceIoClose(out); sceKernelExitGame(); sceKernelSleepThread(); }
void *emu_ptr(u32 a) { return (void *)a; }
static u32 count(void) { return sceKernelGetSystemTimeWide() * 294912 / 1000; }
static void unknown(u32 op, u32 pc) { static int n; if (n++ < 20) say("unknown instruction %08x at %06x\n", (unsigned)op, (unsigned)pc); }
static int load(const char *n, u32 a) { SceUID f = sceIoOpen(n, PSP_O_RDONLY, 0); int t = 0, k; if (f < 0) return f; while ((k = sceIoRead(f, (char *)a + t, 0x40000)) > 0) t += k; sceIoClose(f); return t; }
extern u32 emu_last[32], emu_ra[32], emu_n;
extern u32 *emu_watch, emu_watched; extern void (*emu_watch_hit)(u32, u32, u32); void backtrace(u32 sp, u32 ra);
static void watch_hit(u32 pc, u32 ra, u32 before) { say("WATCH %08x = %08x, seen at %06x (ra %06x), previous helper call %06x\n", (unsigned)emu_watch, (unsigned)emu_watched, (unsigned)pc, (unsigned)(ra - D), (unsigned)before); }
void cd_report(void); void gfx_report(void);
static void report(void) {
    cd_report(); gfx_report();
    say("helper calls %u, latest (address:return address):", (unsigned)emu_n);
    for (int i = 0; i < 32; i++) { int k = (emu_n + i) & 31; say(" %x:%x", (unsigned)emu_last[k], (unsigned)(emu_ra[k] - D)); }
    say("\n");
}
void report_hang(void) { report(); }
char home[128];
int main(void) {
    getcwd(home, sizeof home);
    SceUID m = sceKernelAllocPartitionMemory(2, "w4", PSP_SMEM_Addr, HOT + HOT_SIZE - BASE, (void *)BASE);   /* first of all: the heap goes behind it */
    out = sceIoOpen("results.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); wd_report = report; { SceUID w = sceIoOpen("seconds.txt", PSP_O_RDONLY, 0); char t[8] = {0}; int k = 5; if (w >= 0) { sceIoRead(w, t, 7); sceIoClose(w); sscanf(t, "%d", &k); } watchdog(k, out); } scePowerSetClockFrequency(333, 333, 166);
    say("free %u\n", (unsigned)sceKernelMaxFreeMemSize());
    if (m < 0) { say("no memory %08x\n", m); finish(); }
    memset((void *)BASE, 0, HOT + HOT_SIZE - BASE);
    say("image %d stubs %d, left %u\n", load("image.bin", BASE), load("stubs.bin", STUBS) + load("hot.bin", HOT), (unsigned)sceKernelMaxFreeMemSize()); *(u32 *)STUBS = (u32)emu_tramp;
    { SceUID w = sceIoOpen("watch.txt", PSP_O_RDONLY, 0); char t[16] = {0}; unsigned a = 0; if (w >= 0) { sceIoRead(w, t, 15); sceIoClose(w); sscanf(t, "%x", &a); } if (a) { emu_watch_hit = watch_hit; emu_watch = (u32 *)(a + D); emu_watched = *emu_watch; } }
    hooks_install(); emu_syscall = kernel_call; emu_unknown = unknown; emu_count = count; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
    set_ctx(&ctx); kernel_main_thread(&ctx); hw_start(); u32 io[13] = {0}; game_call(0x100008 + D, io); say("entry returned\n"); finish(); return 0;
}
