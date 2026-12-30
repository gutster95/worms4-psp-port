/* PS2 EE kernel calls on top of the PSP kernel. Every PS2 thread is a PSP thread with its own Ctx. */
#include "boot.h"
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#define MAXT 64
#define MAXS 512
typedef struct { SceUID uid; u32 entry, arg, gp, prio, stack, size; int used, wake; Ctx *ctx; } Thr;
static Thr th[MAXT]; static struct { SceUID uid; int used, max; } se[MAXS];
static u32 heap_end = RAM_TOP - 0x20000 + D, sifreg[64]; int trace_sys = 1; u32 sys_count[256];
static int pprio(u32 p) { return 0x20 + (int)(p > 127 ? 127 : p) * 0x50 / 128; }
extern SceUID plan_thread;      /* fast.c: works for the main thread */
static int self(void) { SceUID u = sceKernelGetThreadId(); if (u == plan_thread) return 1; for (int i = 1; i < MAXT; i++) if (th[i].used && th[i].uid == u) return i; return 0; }
static int start(SceSize n, void *a) {
    Thr *t = &th[*(int *)a]; u32 io[13] = {0}; io[0] = t->arg; io[12] = t->gp; set_ctx(t->ctx); game_call(t->entry, io);
    t->used = 0; sceKernelExitDeleteThread(0); return 0;
}
void kernel_main_thread(Ctx *c) { th[1].used = 1; th[1].uid = sceKernelGetThreadId(); th[1].ctx = c; th[1].prio = 1; }
static const char *name(int n) {
    switch (n) { case 2: return "SetGsCrt"; case 16: return "AddIntcHandler"; case 18: return "AddDmacHandler"; case 20: return "EnableIntc"; case 21: return "DisableIntc"; case 22: return "EnableDmac"; case 32: return "CreateThread";
    case 34: return "StartThread"; case 60: return "SetupThread"; case 61: return "SetupHeap"; case 62: return "EndOfHeap"; case 64: return "CreateSema"; case 66: return "SignalSema"; case 68: return "WaitSema"; case 100: return "FlushCache";
    case 116: return "SetSYSCALL"; case 119: return "SifSetDma"; case 121: return "SifSetReg"; case 122: return "SifGetReg"; default: return ""; }
}
u32 kernel_call(Frame *f, Ctx *c, u32 pc) {
    if (pc >> 28 == 15) return hook_call(f, c, pc & 0xffff);
    int n = (int)f->r[3], m = n < 0 ? -n : n; u32 a0 = f->r[4], a1 = f->r[5], a2 = f->r[6], *p = (u32 *)a0, r = 0; int logit = trace_sys && sys_count[m & 255]++ < 2; int k;
    if (logit) say("[%d] %d %s(%x, %x, %x) from %06x ra %06x\n", self(), n, name(m), (unsigned)a0, (unsigned)a1, (unsigned)a2, (unsigned)pc, (unsigned)(f->r[31] - D));
    switch (m) {
    case 60: r = (a1 == 0xffffffff ? RAM_TOP + D : a1 < 0x02000001 ? a1 + D + a2 : a1 + a2) - 0x2a0; if (r > RAM_TOP + D) r = RAM_TOP + D - 0x2a0; heap_end = r - 0x20000; 
        r = (f->r[29] - 0x100) & ~15; break;      /* stay on the PSP thread's own stack: suspected cause of the freeze on the real PSP right after this call (PPSSPP accepts a foreign sp) */
    case 61: if (a1 != 0xffffffff) heap_end = a0 + a1; r = heap_end; break;
    case 62: r = heap_end; break;
    case 32: for (k = 2; k < MAXT && th[k].used; k++); if (k == MAXT) { r = -1; break; }        /* ThreadParam: status, func, stack, size, gp, prio */
        th[k] = (Thr){.used = 1, .entry = p[1], .stack = p[2], .size = p[3], .gp = p[4], .prio = p[5]}; th[k].ctx = memalign(16, sizeof(Ctx)); memset(th[k].ctx, 0, sizeof(Ctx));
        th[k].uid = sceKernelCreateThread("ps2", start, pprio(p[5]), p[3] + 0x2000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, 0);
        if (logit) say("    thread %d entry %06x prio %d stack %x uid %x\n", k, (unsigned)(p[1] - D), (int)p[5], (unsigned)p[3], th[k].uid); r = th[k].uid < 0 ? (th[k].used = 0, -1) : k; break;
    case 33: if (a0 < MAXT && th[a0].used) { sceKernelTerminateDeleteThread(th[a0].uid); th[a0].used = 0; } r = a0; break;
    case 34: if (a0 < MAXT) { th[a0].arg = a1; int id = a0; sceKernelStartThread(th[a0].uid, 4, &id); } r = a0; break;
    case 35: case 36: k = self(); th[k].used = 0; sceKernelExitDeleteThread(0); break;
    case 37: sceKernelTerminateThread(th[a0 & 63].uid); r = a0; break;
    case 41: case 42: k = a0 ? (int)a0 : self(); r = th[k].prio; th[k].prio = a1; sceKernelChangeThreadPriority(th[k].uid, pprio(a1)); break;
    case 43: case 44: sceKernelRotateThreadReadyQueue(pprio(a0)); break;
    case 47: r = self(); break;
    case 48: case 49: k = a0 ? (int)a0 : self(); if (a1) { u32 *q = (u32 *)a1; memset(q, 0, 48); q[0] = 1; q[1] = th[k].entry; q[2] = th[k].stack; q[3] = th[k].size; q[4] = th[k].gp; q[5] = q[6] = th[k].prio; } r = th[k].used ? (k == self() ? 1 : 4) : 16; break;
    case 50: sceKernelSleepThread(); r = self(); break;
    case 51: case 52: sceKernelWakeupThread(th[a0 & 63].uid); r = a0; break;
    case 53: case 54: r = 0; break;
    case 55: case 56: sceKernelSuspendThread(th[a0 & 63].uid); r = a0; break; case 57: case 58: sceKernelResumeThread(th[a0 & 63].uid); r = a0; break;
    case 64: for (k = 1; k < MAXS && se[k].used; k++); if (k == MAXS) { r = -1; break; }        /* SemaParam: count, max, init, wait, attr, option */
        se[k].uid = sceKernelCreateSema("ps2", 0, p[2], p[1] > 0 && (int)p[1] < 0x7fff ? p[1] : 0x7fff, 0); se[k].used = 1; se[k].max = p[1]; r = se[k].uid < 0 ? -1 : k; break;
    case 65: if (a0 < MAXS && se[a0].used) { sceKernelDeleteSema(se[a0].uid); se[a0].used = 0; } r = a0; break;
    case 66: case 67: sceKernelSignalSema(a0 < MAXS ? se[a0].uid : 0, 1); r = a0; break;
    case 68: k = sceKernelWaitSema(a0 < MAXS ? se[a0].uid : 0, 1, 0); r = k < 0 ? -1 : a0; break;
    case 69: case 70: k = sceKernelPollSema(a0 < MAXS ? se[a0].uid : 0, 1); r = k < 0 ? -1 : a0; break;
    case 71: case 72: { SceKernelSemaInfo i = {.size = sizeof i}; if (a0 < MAXS && sceKernelReferSemaStatus(se[a0].uid, &i) >= 0) { ((u32 *)a1)[0] = i.currentCount; ((u32 *)a1)[1] = i.maxCount; ((u32 *)a1)[2] = i.initCount; ((u32 *)a1)[3] = i.numWaitThreads; r = a0; } else r = -1; } break;
    case 100: case 104: sceKernelDcacheWritebackInvalidateAll(); break;
    case 121: sifreg[a0 & 63] = a1; break;
    case 122: r = (a0 & 0x80000000) ? sifreg[a0 & 63] : a0 == 4 ? 0x60000 : sifreg[a0 & 63]; break;
    case 127: r = 0x2000000; break;                                                              /* GetMemorySize */
    case 16: case 18: r = hw_add(m == 18, a0, a1, f->r[7], f->r[28]); break;                     /* (cause, handler, next, argument) */
    case 17: case 19: hw_remove(a1); break;
    case 20: case 26: r = hw_enable(0, a0, 1); break; case 21: case 27: r = hw_enable(0, a0, 0); break;
    case 22: case 28: r = hw_enable(1, a0, 1); break; case 23: case 29: r = hw_enable(1, a0, 0); break;
    case 4: say("game exits with %d\n", (int)a0); finish(); break;
    default: break;
    }
    set_v0(f, c, r); return r;
}
/* smallest free stack of every game thread so far, one line; a full stack freezes the real PSP */
void kernel_stacks(void) { static int low[MAXT]; char b[300]; int n = 0; for (int i = 1; i < MAXT && n < 270; i++) if (th[i].used) { int v = sceKernelGetThreadStackFreeSize(th[i].uid); if (!low[i] || v < low[i]) low[i] = v; n += snprintf(b + n, sizeof b - n, " %d:%d", i, low[i]); } say("stack free%s\n", b); }
