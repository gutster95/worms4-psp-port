/* Media Engine test: start it, give it jobs, measure them against the main CPU, stop it cleanly. Real PSP only. */
#include <pspkernel.h>
#include <psppower.h>
#include <kubridge.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../core/watchdog.h"
#include "me-core.h"
PSP_MODULE_INFO("W4ME", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(256);
typedef struct { u32 alive, quit, seq, done, job, arg, halted, result; } Shared;      /* both CPUs: only through the uncached address, own cache lines */
static Shared shared_mem __attribute__((aligned(64))); static char shared_end[64] __attribute__((aligned(64)));
#define SH ((volatile Shared *)(0x40000000 | (u32)&shared_mem))
#define DRAWS 1024
static float models[2][DRAWS][16] __attribute__((aligned(64))); static u32 lists[2][DRAWS * 32] __attribute__((aligned(64)));
static u32 big[2][32768] __attribute__((aligned(64))); static float view[16] __attribute__((aligned(64)));
static SceUID out;
static void say(const char *f, ...) { char s[256]; va_list v; va_start(v, f); int n = vsnprintf(s, sizeof s, f, v); va_end(v); sceIoWrite(out, s, n); }

__attribute__((noinline)) static u32 job_count(u32 set) { u32 h = set; for (int i = 0; i < 1000000; i++) h = h * 31 + i; return h; }      /* pure computing */
__attribute__((noinline)) static u32 job_read(u32 set) { u32 h = 0; for (int r = 0; r < 8; r++) for (int i = 0; i < 32768; i += 16) h += big[set][i]; return h; }   /* one word per line: only cache misses */
__attribute__((noinline)) static u32 job_list(u32 set) {                                   /* like the list building of the game: matrix product without VFPU, 28 words per draw */
    u32 *o = lists[set], h = 0;
    for (int d = 0; d < DRAWS; d++) {
        const float *m = models[set][d]; u32 *s = o;
        for (int c = 0; c < 4; c++) for (int r = 0; r < 3; r++) { union { float f; u32 u; } x; x.f = m[c * 4] * view[r] + m[c * 4 + 1] * view[4 + r] + m[c * 4 + 2] * view[8 + r] + (c == 3 ? view[12 + r] : 0); *o++ = 0x3b000000 | x.u >> 8; }
        for (int i = 0; i < 16; i++) *o++ = (u32)(0x10 + i) << 24 | (d * i & 0xffffff);
        o = s + 32; h += s[11];
    }
    return h;
}
/* Reach: read, write and run code at any address (the game's memory lies at 0x08900000 to 0x0b800000) */
__attribute__((noinline)) static u32 job_sum(u32 at) { u32 h = 0; const u32 *p = (const u32 *)at; for (int i = 0; i < 1024; i++) h = h * 33 + p[i]; return h; }
__attribute__((noinline)) static u32 job_fill(u32 at) { u32 *p = (u32 *)at; for (int i = 0; i < 1024; i++) p[i] = at + i * 13; return at; }
__attribute__((noinline)) static u32 job_run(u32 at) { return ((u32 (*)(u32))at)(5); }
static u32 (*const jobs[])(u32) = {job_count, job_read, job_list, job_sum, job_fill, job_run}; static const char *const names[] = {"count", "misses", "list"};

__attribute__((noinline, aligned(4))) void meLibOnProcess(void) {
    volatile Shared *s = SH; u32 seen = 0; s->alive = 1; meLibSync();
    while (!s->quit) {
        if (s->seq == seen) { for (int i = 0; i < 40; i++) asm volatile("nop"); continue; }
        seen = s->seq; meLibDcacheWritebackInvalidateAll(); s->result = jobs[s->job](s->arg); meLibDcacheWritebackInvalidateAll(); s->done = seen; meLibSync();
    }
    s->halted = 1; meLibSync(); meLibHalt();
}
static u32 now(void) { return sceKernelGetSystemTimeLow(); }
static int me_wait(u32 seq) { u32 t = now(); while (SH->done != seq) if (now() - t > 2000000) return 0; return 1; }
static void me_start(int job, int arg) { SH->job = job; SH->arg = arg; asm volatile("sync"); SH->seq++; }
static void me_stop(void) { SH->quit = 1; for (int i = 0; i < 100 && !SH->halted; i++) sceKernelDelayThread(1000); }

int main(void) {
    out = sceIoOpen("host0:/results.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); wd_report = me_stop; watchdog(12, out);
    scePowerSetClockFrequency(333, 333, 166); say("model %d, firmware %08x, cpu %d bus %d\n", kuKernelGetModel(), sceKernelDevkitVersion(), scePowerGetCpuClockFrequencyInt(), scePowerGetBusClockFrequencyInt());
    for (int s = 0; s < 2; s++) { for (int i = 0; i < DRAWS * 16; i++) ((float *)models[s])[i] = (i % 97) * 0.01f; for (int i = 0; i < 32768; i++) big[s][i] = i * 7; }
    for (int i = 0; i < 16; i++) view[i] = i * 0.1f;
    sceKernelDcacheWritebackInvalidateAll(); shared_end[0] = 0;
    say("starting the Media Engine\n"); int r = meLibDefaultInit(); say("init %d\n", r);
    if (r >= 0) {
        for (int i = 0; i < 1000 && !SH->alive; i++) sceKernelDelayThread(1000);
        say("alive %d\n", (int)SH->alive);
        if (SH->alive) for (int j = 0; j < 3; j++) {
            sceKernelDcacheWritebackInvalidateAll(); u32 t = now(), a = jobs[j](0); sceKernelDcacheWritebackInvalidateAll(); u32 cpu = now() - t;
            t = now(); me_start(j, 0); int ok = me_wait(SH->seq); u32 me = now() - t, b = SH->result;
            t = now(); me_start(j, 1); u32 seq = SH->seq; jobs[j](0); sceKernelDcacheWritebackInvalidateAll(); u32 both_cpu = now() - t; ok &= me_wait(seq); u32 both = now() - t;
            int same = j != 2 || !memcmp((void *)(0x40000000 | (u32)lists[0]), (void *)(0x40000000 | (u32)lists[1]), sizeof lists[0]);
            say("%-7s main CPU %6u us, Media Engine %6u us; both at once: main CPU %6u, all done %6u; %s\n", names[j], (unsigned)cpu, (unsigned)me, (unsigned)both_cpu, (unsigned)both, !ok ? "NO ANSWER" : a == b && same ? "results equal" : "RESULTS DIFFER");
        }
        { u32 t = now(); for (int i = 0; i < 100; i++) { me_start(1, 0); if (!me_wait(SH->seq)) break; } say("100 miss jobs in a row %u us\n", (unsigned)(now() - t)); }
        SceUID b = sceKernelAllocPartitionMemory(2, "reach", PSP_SMEM_Low, 1024, 0); u32 low = (u32)sceKernelGetBlockHeadAddr(b), size = sceKernelMaxFreeMemSize() & ~0xffffu; sceKernelFreePartitionMemory(b);
        b = sceKernelAllocPartitionMemory(2, "reach", PSP_SMEM_Low, size, 0); say("block of %u KB, lowest free address %08x: %08x\n", (unsigned)size >> 10, (unsigned)low, b);
        if (b >= 0) { u32 base = ((u32)sceKernelGetBlockHeadAddr(b) + 0xffff) & ~0xffffu, end = (u32)sceKernelGetBlockHeadAddr(b) + size - 0x10000; int alive = 1;
            for (u32 a = base; a < end && alive; a = a == base ? (base & ~0x3fffffu) + 0x400000 : a + 0x400000) {
                for (int i = 0; i < 1024; i++) ((u32 *)a)[i] = a ^ i * 7; sceKernelDcacheWritebackInvalidateAll();
                me_start(3, a); alive = me_wait(SH->seq); int read = alive && SH->result == job_sum(a), wrote = 0, ran = 0; sceKernelDcacheWritebackInvalidateAll();
                if (alive) { me_start(4, a); alive = me_wait(SH->seq); sceKernelDcacheInvalidateRange((void *)a, 4096); wrote = alive; for (int i = 0; i < 1024; i++) wrote &= ((u32 *)a)[i] == a + i * 13; }
                if (alive) { memcpy((void *)(a + 8192), (void *)job_count, 256); sceKernelDcacheWritebackInvalidateAll(); sceKernelIcacheInvalidateAll(); me_start(5, a + 8192); alive = me_wait(SH->seq); ran = alive && SH->result == job_count(5); }
                say("%08x: read %s, write %s, run code %s%s\n", (unsigned)a, read ? "ok" : "WRONG", wrote ? "ok" : "WRONG", ran ? "ok" : "WRONG", alive ? "" : "  NO ANSWER"); }
        }
        me_stop(); say("halted %d\n", (int)SH->halted);
    }
    say("done\n"); wd_stop = 2; sceIoClose(out); sceKernelExitGame(); return 0;
}
