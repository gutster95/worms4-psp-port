/* Runs the game's own 64-bit functions (soft-float doubles) on the PSP and prints what they return. */
#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../core/emu.h"
#include "../core/watchdog.h"
PSP_MODULE_INFO("W4Math", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(256);
#define BASE 0x08900000u
#define D (BASE - 0x100000u)
#define STUBS (0x9a0000u + D)
extern void emu_tramp(void), game_call(u32, u32 *), set_ctx(Ctx *);
static SceUID out; static Ctx ctx __attribute__((aligned(16)));
static void say(const char *f, ...) { char s[256]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v); sceIoWrite(out, s, n); }
void *emu_ptr(u32 a) { return (void *)a; }
static void unknown(u32 op, u32 pc) { say("unknown instruction %08x at %06x\n", (unsigned)op, (unsigned)pc); }
static u32 sys(Frame *f, Ctx *c, u32 pc) { say("syscall %d at %06x\n", (int)f->r[3], (unsigned)pc); return 0; }
static int load(const char *n, u32 a) { SceUID f = sceIoOpen(n, PSP_O_RDONLY, 0); int t = 0, k; if (f < 0) return f; while ((k = sceIoRead(f, (char *)a + t, 65536)) > 0) t += k; sceIoClose(f); return t; }
static u64 call2(u32 fn, u64 a, u64 b) {
    u32 io[13] = {0}; io[0] = a; io[1] = b; io[12] = 0x80d8f0 + D;
    ctx.hi[4] = a >> 32; ctx.tag[4] = a; ctx.hi[5] = b >> 32; ctx.tag[5] = b;
    game_call(fn + D, io); return (u64)ctx.hi[2] << 32 | io[0];
}
int main(void) {
    out = sceIoOpen("results.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); watchdog(6, out); scePowerSetClockFrequency(333, 333, 166);
    SceUID m = sceKernelAllocPartitionMemory(2, "w4", PSP_SMEM_Addr, STUBS + 0x200000 - BASE, (void *)BASE);
    if (m < 0) { say("no memory %08x\ndone\n", m); sceKernelExitGame(); }
    memset((void *)BASE, 0, STUBS + 0x200000 - BASE);
    say("image %d stubs %d\n", load("image.bin", BASE), load("stubs.bin", STUBS)); *(u32 *)STUBS = (u32)emu_tramp;
    emu_syscall = sys; emu_unknown = unknown; sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll(); set_ctx(&ctx);
    static const u32 fn[] = {0x551fb8, 0x551ef8, 0x551f50, 0x552260, 0x552530}; union { double d; u64 u; } a, b, r;
    static const double va[] = {3.7, 1e10, -0.125, 7.0}, vb[] = {-1.3, 3.0, 1e-3, 7.0};
    for (int i = 0; i < 5; i++) for (int k = 0; k < 4; k++) { a.d = va[k]; b.d = vb[k]; r.u = call2(fn[i], a.u, b.u);
        say("%06x(%g, %g) = %.17g  bits %08x%08x%s\n", (unsigned)fn[i], a.d, b.d, r.d, (unsigned)(r.u >> 32), (unsigned)r.u, r.d == a.d + b.d ? "  = a+b" : r.d == a.d - b.d ? "  = a-b" : r.d == a.d * b.d ? "  = a*b" : r.d == a.d / b.d ? "  = a/b" : ""); }
    u32 t = sceKernelGetSystemTimeLow(); for (int i = 0; i < 10000; i++) call2(fn[0], a.u, b.u); say("10000 calls of the first: %u us\n", (unsigned)(sceKernelGetSystemTimeLow() - t));
    say("done\n"); sceIoClose(out); sceKernelExitGame(); return 0;
}
