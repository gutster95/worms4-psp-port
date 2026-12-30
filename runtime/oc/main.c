/* Overclocking through ARK-5 for a measurement (own kernel module, development only, only with the user's consent).
   PSPLink: ldstart host0:/w4oc.prx <MHz>  ->  host0:/oc.log.  ARK goes back to 333 MHz only when the PSP is restarted. */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <stdio.h>
#include <string.h>
#include <systemctrl.h>
PSP_MODULE_INFO("W4Oc", 0x1000, 1, 0);
PSP_MAIN_THREAD_ATTR(0);
static int mhz = 0; static char b[600];
#define HW(a) (*(volatile u32 *)(a))
static u32 cycles(void) { u32 a, e; u32 t = sceKernelGetSystemTimeLow(); asm volatile("mfc0 %0, $9" : "=r"(a)); while (sceKernelGetSystemTimeLow() - t < 200000); asm volatile("mfc0 %0, $9" : "=r"(e)); return (e - a) / 200000; }      /* the CPU's own counter against the clock of the system */
static int run(SceSize n, void *a) {
    int l = sprintf(b, "before: %u MHz counted, PLL %08x %08x, CPU %08x bus %08x\n", (unsigned)cycles(), (unsigned)HW(0xbc100068), (unsigned)HW(0xbc1000fc), (unsigned)HW(0xbc200000), (unsigned)HW(0xbc200004));
    if (mhz > 333 && mhz <= 444) { sctrlHENSetSpeed(mhz, mhz / 2); sceKernelDelayThread(200000); }
    l += sprintf(b + l, "after:  %u MHz counted, PLL %08x %08x, CPU %08x bus %08x, asked for %d\n", (unsigned)cycles(), (unsigned)HW(0xbc100068), (unsigned)HW(0xbc1000fc), (unsigned)HW(0xbc200000), (unsigned)HW(0xbc200004), mhz);
    SceUID f = sceIoOpen("host0:/oc.log", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (f >= 0) { sceIoWrite(f, b, l); sceIoClose(f); } sceKernelExitDeleteThread(0); return 0;
}
int module_start(SceSize args, void *argp) {
    char *s = argp; SceSize i = 0; while (i < args && s[i]) i++; i++; for (; i < args && s[i] >= '0' && s[i] <= '9'; i++) mhz = mhz * 10 + s[i] - '0';
    SceUID t = sceKernelCreateThread("w4oc", run, 0x12, 0x1000, 0, 0); if (t >= 0) sceKernelStartThread(t, 0, 0); return 0;
}
int module_stop(SceSize a, void *p) { return 0; }
