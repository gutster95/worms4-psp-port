/* The game's pad library on the PSP's buttons. Optional keys.txt ("picture mask length lx ly" per line, mask as on the PS2) plays recorded input for tests;
   a line that starts with p gives the PSP's buttons instead and goes through the layout below.
   The PSP has no right stick (the camera), no L2 (fuse), R2 (view from above), L3 (distance of the camera), R3 (camera behind the worm). They lie on L as a shift:
     L + stick: turn the camera     L + up: distance     L + down: behind the worm     L + left: fuse (L2)     L + right: bounce (L1)
     L + R: view from above as long as R is held; the stick moves over the land then, L need not be held any more, L + stick turns. */
#include "boot.h"
#include <pspctrl.h>
#include <stdio.h>
extern u32 gx_pictures(void);
static struct { u32 at, mask, n, lx, ly, psp; } keys[128]; static int nkeys = -1;
static void load_keys(void) {
    static char b[4096]; nkeys = 0; SceUID f = sceIoOpen("keys.txt", PSP_O_RDONLY, 0); if (f < 0) return; int n = sceIoRead(f, b, sizeof b - 1); sceIoClose(f); b[n > 0 ? n : 0] = 0;
    for (char *p = b; *p && nkeys < 128; ) { unsigned a, m, l, x = 128, y = 128; int q = *p == 'p'; if (q) p++; keys[nkeys].psp = q; if (sscanf(p, "%u %x %u %u %u", &a, &m, &l, &x, &y) >= 3) { keys[nkeys].at = a; keys[nkeys].mask = m; keys[nkeys].n = l; keys[nkeys].lx = x; keys[nkeys++].ly = y; } while (*p && *p != '\n') p++; if (*p) p++; }
    say("%d recorded inputs\n", nkeys);
}
u32 pad_read(Frame *f, Ctx *c) {                               /* scePadRead(port, slot, buffer) */
    u8 *b = (u8 *)f->r[6]; if (f->r[4] || f->r[5]) return 0; if (nkeys < 0) { load_keys(); sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG); }
    SceCtrlData d; sceCtrlPeekBufferPositive(&d, 1); u32 p = d.Buttons, m = 0; int lx = d.Lx, ly = d.Ly, rx = 128, ry = 128;
    u32 t = gx_pictures(); for (int i = 0; i < nkeys; i++) if (keys[i].psp && t >= keys[i].at && t < keys[i].at + keys[i].n) { p |= keys[i].mask; lx = keys[i].lx; ly = keys[i].ly; }
    static const struct { u32 psp, ps2; } map[] = {{PSP_CTRL_SELECT, 1}, {PSP_CTRL_START, 8}, {PSP_CTRL_UP, 0x10}, {PSP_CTRL_RIGHT, 0x20}, {PSP_CTRL_DOWN, 0x40}, {PSP_CTRL_LEFT, 0x80}, {PSP_CTRL_RTRIGGER, 0x800}, {PSP_CTRL_TRIANGLE, 0x1000}, {PSP_CTRL_CIRCLE, 0x2000}, {PSP_CTRL_CROSS, 0x4000}, {PSP_CTRL_SQUARE, 0x8000}},
        shift[] = {{PSP_CTRL_UP, 2}, {PSP_CTRL_DOWN, 4}, {PSP_CTRL_LEFT, 0x100}, {PSP_CTRL_RIGHT, 0x400}};
    {   /* a direction keeps the meaning it had when it was pressed, and R too: letting go of L first must not aim or change the view */
        static u32 was, with_l; const u32 dirs = PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER; u32 fresh = p & ~was; was = p;
        if (p & PSP_CTRL_LTRIGGER) { with_l |= fresh & dirs; rx = lx; ry = ly; lx = ly = 128; } with_l &= p;
        for (unsigned i = 0; i < sizeof shift / sizeof *shift; i++) if (with_l & shift[i].psp) m |= shift[i].ps2; if (with_l & PSP_CTRL_RTRIGGER) m |= 0x200; p &= ~with_l;
    }
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++) if (p & map[i].psp) m |= map[i].ps2;
    for (int i = 0; i < nkeys; i++) if (!keys[i].psp && t >= keys[i].at && t < keys[i].at + keys[i].n) { m |= keys[i].mask; lx = keys[i].lx; ly = keys[i].ly; }
    { extern int osk_buttons(void); int k = osk_buttons(); if (k >= 0) { m = k; lx = ly = rx = ry = 128; } }
    { static u32 last, n; n++; if (m != last) { say("pad object reads %u, buttons %x in picture %u, ra %06x\n", (unsigned)n, (unsigned)m, (unsigned)t, (unsigned)(f->r[31] - D)); last = m; } }
    b[0] = 0; b[1] = 0x79; b[2] = ~m; b[3] = ~m >> 8; b[4] = rx; b[5] = ry; b[6] = lx; b[7] = ly; static const u16 pr[12] = {0x20, 0x80, 0x10, 0x40, 0x1000, 0x2000, 0x4000, 0x8000, 0x400, 0x800, 0x100, 0x200}; for (int i = 8; i < 32; i++) b[i] = i < 20 && (m & pr[i - 8]) ? 255 : 0; return 32;
}
u32 pad_state(Frame *f, Ctx *c) {  if (!f->r[4] && !f->r[5]) { u32 *p = (u32 *)(0x98a240 + D); if (p[71] < 78) p[71] = 99; p[73] = 3; }   /* the game's own negotiation is skipped: DualShock 2, ready */ return f->r[4] || f->r[5] ? 0 : 6; }
u32 pad_mode(Frame *f, Ctx *c) { if (f->r[4] || f->r[5]) return 0; switch (f->r[6]) { case 1: return 7; case 2: return 7; case 3: return 1; case 4: return (s32)f->r[7] < 0 ? 2 : f->r[7] ? 7 : 4; } return 0; }
u32 pad_actuators(Frame *f, Ctx *c) { return f->r[4] || f->r[5] ? 0 : (s32)f->r[6] < 0 ? 2 : 1; }
