#ifndef EMU_H
#define EMU_H
#include <stdint.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64;
typedef struct { u32 hi[32], tag[32], q[32][2]; u32 cond, sa; u64 HI[2], LO[2]; float vf[32][4], acc[4], Q, I; u32 vi[16]; } Ctx; /* offsets of hi/tag/q/cond are used by stage2.py */
typedef struct { u32 r[32], hi, lo; float f[32]; } Frame;
extern u32 (*emu_syscall)(Frame *, Ctx *, u32 pc);
extern u32 (*emu_count)(void);                                 /* CPU cycles at 294.912 MHz */
extern void (*emu_unknown)(u32 op, u32 pc);
const u32 *emu_run(Frame *f, const u32 *data, Ctx *c);
void *emu_ptr(u32 a);
#endif
