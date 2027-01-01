#ifndef BOOT_H
#define BOOT_H
#include <pspkernel.h>
#include "../core/emu.h"
#include "switches.h"
typedef uint8_t u8; typedef uint16_t u16; typedef int16_t s16; typedef int8_t s8;
#define BASE 0x08900000u
#define D 0x08800000u
#define RAM_TOP 0x01fff000u
#define STUBS (0x02000000u + D)
#define FAKE_HW 0x0aa00000u            /* PS2 hardware registers as plain memory, five blocks of 64 KB (translate.py) */
#define FAKE_HW_SIZE 0x50000u
#define HOT (FAKE_HW + FAKE_HW_SIZE)   /* hot.bin: the functions that take the time, in one piece (relayout.py) */
#define HOT_SIZE 0x90000u
extern void emu_tramp(void), game_call(u32, u32 *), set_ctx(Ctx *);
void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
void finish(void);
u32 hook_call(Frame *f, Ctx *c, int i);
void hooks_install(void);
u32 kernel_call(Frame *f, Ctx *c, u32 pc);
void kernel_main_thread(Ctx *c);
int hw_add(int dmac, u32 cause, u32 fn, u32 arg, u32 gp), hw_enable(int dmac, u32 cause, int on), hw_di(void), hw_ei(void);
void hw_remove(int i), hw_start(void), hw_wait_vblank(void); extern volatile u32 hw_vblanks;
static inline void set_v0(Frame *f, Ctx *c, u32 v) { f->r[2] = c->tag[2] = v; c->hi[2] = (s32)v >> 31; }
#ifdef DRAWLOG
typedef struct { u32 vis, node, fn, up, draws, t0, t1, end; } Visit;      /* up: number of the visit it belongs to (from 1), end: visits so far when it was left */
extern Visit *vl; extern u32 vl_n, vl_now;
#endif
#endif
