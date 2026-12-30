/* Host test: does emu.c know every instruction the generator hands to it? */
#include "../runtime/core/emu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
static uint8_t mem[64]; void *emu_ptr(u32 a) { return mem + (a & 15); }
static int bad; static u32 sys(Frame *f, Ctx *c, u32 pc) { return 0; } static void unk(u32 op, u32 pc) { if (bad++ < 40) printf("unknown %08x (op %02x fn %02x sub %d rs %d) at %06x\n", op, op >> 26, op & 63, op >> 6 & 31, op >> 21 & 31, pc); }
int main(int c, char **v) {
    _Static_assert(offsetof(Ctx, tag) == 0x80 && offsetof(Ctx, q) == 0x100 && offsetof(Ctx, cond) == 0x200, "layout");
    static Ctx x; static Frame f; static u32 s[400000]; emu_syscall = sys; emu_unknown = unk; FILE *h = fopen(v[1], "rb"); int n = fread(s, 4, 400000, h), ops = 0;
    for (int i = 0; i + 8 < n; i++) if (s[i] == 0x0020f809 && s[i + 1] == 0 && s[i + 2] < 4096) { ops += s[i + 2]; memset(&f, 0, sizeof f); emu_run(&f, s + i + 2, &x); }
    printf("checked %d instructions, unknown %d\n", ops, bad); return bad != 0;
}
