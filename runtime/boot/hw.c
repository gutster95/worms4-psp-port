/* The part of the PS2 hardware that the game waits for: vblank, DMA completion and the interrupt handlers behind them.
   The registers are plain memory (FAKE_HW); one PSP thread above all game threads plays the hardware. */
#include "boot.h"
#include <pspdisplay.h>
#define MAXH 16
typedef struct { u32 fn, arg, gp; int dmac, cause, used; } Handler;
static Handler hd[MAXH]; static u32 intc_on, dmac_on; static volatile int di; static Ctx hctx __attribute__((aligned(16)));
volatile u32 hw_vblanks; u32 hw_wakes, hw_dmas;
#define REG(a) (*(volatile u32 *)(FAKE_HW + (a)))                       /* 0x1000xxxx */
#define GS_CSR (*(volatile u32 *)(FAKE_HW + 0x41000))                   /* 0x12001000 */
int hw_add(int dmac, u32 cause, u32 fn, u32 arg, u32 gp) {
    for (int i = 1; i < MAXH; i++) if (!hd[i].used) { hd[i] = (Handler){fn, arg, gp, dmac, cause, 1}; say("interrupt handler %06x for %s %d\n", (unsigned)(fn - D), dmac ? "DMA channel" : "INTC", (int)cause); return i; }
    return -1;
}
void hw_remove(int i) { if (i > 0 && i < MAXH) hd[i].used = 0; }
int hw_enable(int dmac, u32 cause, int on) {
    u32 *m = dmac ? &dmac_on : &intc_on, b = 1u << (cause & 31); int was = !!(*m & b); if (on) *m |= b; else *m &= ~b; return was != on;
}
int hw_di(void) { int was = !di; di = 1; return was; }
int hw_ei(void) { int was = !di; di = 0; return was; }
static void fire(int dmac, u32 cause) {
    if (!((dmac ? dmac_on : intc_on) >> cause & 1)) return;
    for (int i = 1; i < MAXH; i++) if (hd[i].used && hd[i].dmac == dmac && hd[i].cause == (int)cause) { u32 io[13] = {0}; io[0] = cause; io[1] = hd[i].arg; io[12] = hd[i].gp; game_call(hd[i].fn, io); }
}
static int hw_thread(SceSize n, void *a) {
    static const u16 chcr[10] = {0x8000, 0x9000, 0xa000, 0xb000, 0xb400, 0xc000, 0xc400, 0xc800, 0xd000, 0xd400};
    u32 last = sceDisplayGetVcount(); int late = 0, quick = 0; set_ctx(&hctx);
    for (;;) {
        sceKernelDelayThread(quick ? 250 : 2500); hw_wakes++; if (quick) quick--;       /* waking up is dear: kernel, thread switch and VFPU registers push the game out of the caches */
        if (di) continue;                                               /* the game has interrupts switched off */
        for (int i = 0; i < 10; i++) if (REG(chcr[i]) & 0x100) { REG(chcr[i]) &= ~0x100u; REG(chcr[i] + 0x20) = 0; fire(1, i); quick = 8; hw_dmas++; }
        u32 v = sceDisplayGetVcount(); if (v == last) continue;
        late += v - last; last = v; GS_CSR ^= 0x2000; GS_CSR |= 0xe;    /* field, FINISH, HSINT, VSINT */
        while (late > 0) { late--; hw_vblanks++; REG(0xf000) |= 0xc; fire(0, 2); fire(0, 3); }
    }
    return 0;
}
void hw_start(void) { SceUID t = sceKernelCreateThread("hw", hw_thread, 0x18, 0x8000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, 0); sceKernelStartThread(t, 0, 0); }
/* One vblank, never two: the game waits for an even field when it starts (2d5e10), and two at a time are always odd ones. */
void hw_wait_vblank(void) { extern u32 idle_us; u32 t = sceKernelGetSystemTimeLow(), v = hw_vblanks; if (v == hw_vblanks) sceDisplayWaitVblankStart(); while (v == hw_vblanks) sceKernelDelayThread(200); idle_us += sceKernelGetSystemTimeLow() - t; }
