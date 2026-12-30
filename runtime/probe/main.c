/* Hardware probe: can the translated image live at its fixed address, and how much memory is left? */
#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>
#include <stdarg.h>
PSP_MODULE_INFO("W4Probe", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(256);
#define BASE 0x08900000u
#define FILE_SIZE 0x7059dcu
#define IMAGE_SIZE 0x8935a4u
static SceUID out;
static void say(const char *f, ...) {
    char s[256]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v);
    sceIoWrite(out, s, n);
}
int main(void) {
    out = sceIoOpen("host0:/results.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    say("clock set %d\n", scePowerSetClockFrequency(333, 333, 166));
    say("cpu %d bus %d\n", scePowerGetCpuClockFrequencyInt(), scePowerGetBusClockFrequencyInt());
    say("main at %p, free total %u, largest block %u\n", (void *)main, (unsigned)sceKernelTotalFreeMemSize(), (unsigned)sceKernelMaxFreeMemSize());
    SceUID m = sceKernelAllocPartitionMemory(2, "w4image", PSP_SMEM_Addr, IMAGE_SIZE, (void *)BASE);
    say("image block %08x at %p\n", m, m >= 0 ? sceKernelGetBlockHeadAddr(m) : 0);
    if (m >= 0) {
        SceUID f = sceIoOpen("host0:/stage1.bin", PSP_O_RDONLY, 0);
        unsigned got = 0; int n;
        while (f >= 0 && got < FILE_SIZE && (n = sceIoRead(f, (char *)BASE + got, 65536)) > 0) got += n;
        if (f >= 0) sceIoClose(f);
        unsigned h = 0; for (unsigned i = 0; i < FILE_SIZE / 4; i++) h = h * 31 + ((unsigned *)BASE)[i];
        sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll();
        say("loaded %u of %u, hash %08x\n", got, FILE_SIZE, h);
        say("left: total %u, largest block %u\n", (unsigned)sceKernelTotalFreeMemSize(), (unsigned)sceKernelMaxFreeMemSize());
        sceKernelFreePartitionMemory(m);
    }
    say("done\n"); sceIoClose(out); sceKernelExitGame(); return 0;
}
