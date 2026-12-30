/* Ends a hung test program, so that PSPLink stays usable. High priority: also interrupts endless loops. */
#ifndef WATCHDOG_H
#define WATCHDOG_H
#include <pspkernel.h>
#include <string.h>
static volatile int wd_seconds; static volatile SceUID wd_out = -1;
static void (*wd_report)(void); static int (*wd_asked)(void);      /* wd_asked: long runs (play) can be ended from outside */
__attribute__((weak)) volatile int wd_stop;      /* time is up: the program should end by itself at a safe place; forced after 6 more seconds */
static int wd_thread(SceSize n, void *a) {
    while (wd_seconds > 0) { sceKernelDelayThread(1000000); wd_seconds--; if (wd_seconds > 900 && !(wd_seconds & 1) && wd_asked && wd_asked()) break; }
    if (wd_report) { wd_stop = 1; if (wd_out >= 0) sceIoWrite(wd_out, "time is up\n", 11); for (int i = 0; i < 6 && wd_stop < 2; i++) sceKernelDelayThread(1000000); if (wd_stop == 2) { sceKernelExitDeleteThread(0); return 0; } }
    if (wd_report) wd_report();
    static const char m[] = "WATCHDOG: stopped\ndone\n"; if (wd_out >= 0) { sceIoWrite(wd_out, m, sizeof m - 1); sceIoClose(wd_out); }
    sceKernelExitGame(); return 0;
}
static inline void watchdog(int seconds, SceUID out) {
    wd_seconds = seconds; wd_out = out; SceUID t = sceKernelCreateThread("watchdog", wd_thread, 0x11, 0x1000, 0, 0); if (t >= 0) sceKernelStartThread(t, 0, 0);
}
#endif
