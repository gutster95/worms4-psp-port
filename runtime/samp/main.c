/* Sampling profiler for the real PSP (own kernel module, development only). An alarm interrupt notes the interrupted
   address (EPC) and thread every 1009 us. PSPLink: ldstart host0:/w4samp.prx <seconds> [delay]  ->  host0:/samples.raw
   (word 0: number of samples, then pc, thread uid, time each). */
#include <pspkernel.h>
PSP_MODULE_INFO("W4Samp", 0x1000, 1, 0);
PSP_MAIN_THREAD_ATTR(0);
#define STEP 1009
#define MAXS 24000          /* 24 s; more memory is not left beside the game */
static u32 *buf; static volatile u32 n; static volatile int on; static int secs = 15, wait_s;
static SceUInt tick(void *arg) {
    u32 pc; asm volatile("mfc0 %0, $14; nop" : "=r"(pc));
    if (!on) return 0;
    if (n < MAXS) { u32 *p = buf + 1 + n * 3; p[0] = pc; p[1] = (u32)sceKernelGetThreadId(); p[2] = sceKernelGetSystemTimeLow(); n++; }
    return STEP;
}
static int run(SceSize a, void *b) {
    sceKernelDelayThread(wait_s * 1000000 + 1);
    /* not the volatile memory at 08400000: it is protected while nobody has locked it, writing there from the interrupt freezes the PSP */
    SceUID m = sceKernelAllocPartitionMemory(2, "samples", PSP_SMEM_High, 4 + MAXS * 12, 0); if (m < 0) { Kprintf("w4samp: no memory\n"); sceKernelExitDeleteThread(0); }
    buf = sceKernelGetBlockHeadAddr(m); n = 0; on = 1; SceUID al = sceKernelSetAlarm(STEP, tick, 0);
    sceKernelDelayThread(secs * 1000000); on = 0; sceKernelDelayThread(5000); sceKernelCancelAlarm(al);
    /* then three seconds with the CPU's own counters: cycles, waiting for memory, cache misses */
    volatile u32 *hw = (volatile u32 *)0xbc400000; static u32 reg[21]; hw[0] = 0; for (int i = 1; i < 20; i++) hw[i] = 0; asm volatile("sync"); hw[0] = 1; asm volatile("sync");
    sceKernelDelayThread(3000000); hw[0] = 0; asm volatile("sync"); for (int i = 1; i < 20; i++) reg[i] = hw[i];
    { SceUID g = sceIoOpen("host0:/counters.raw", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (g >= 0) { sceIoWrite(g, reg, 80); sceIoClose(g); } }
    buf[0] = n; SceUID f = sceIoOpen("host0:/samples.raw", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f >= 0) { sceIoWrite(f, buf, 4 + n * 12); sceIoClose(f); }
    sceKernelFreePartitionMemory(m); sceKernelExitDeleteThread(0); return 0;
}
int module_start(SceSize args, void *argp) {
    char *s = argp; SceSize i = 0; while (i < args && s[i]) i++; i++;
    if (i < args) { int v = 0; for (; i < args && s[i] >= '0' && s[i] <= '9'; i++) v = v * 10 + s[i] - '0'; if (v > 0 && v <= 60) secs = v; }
    i++; if (i < args) { int v = 0; for (; i < args && s[i] >= '0' && s[i] <= '9'; i++) v = v * 10 + s[i] - '0'; wait_s = v; }      /* second argument: start later (a busy game leaves PSPLink no time) */
    SceUID t = sceKernelCreateThread("w4samp", run, 0x12, 0x1000, 0, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); return 0;
}
int module_stop(SceSize a, void *b) { return 0; }
