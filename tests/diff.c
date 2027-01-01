/* Differential test on the PC: interprets the original R5900 function and its translation with the same input and
 * reports the first call or return where they differ. Usage: diff image.elf-body image.bin stubs.bin func [a b]... */
#include "../runtime/core/emu.c"
#include <stdio.h>
#include <stdlib.h>
#define D 0x08800000u
#define TRAMP 0x0a000000u
#define STOP 0x0a000100u
static uint8_t *M[2]; static int cur; static u32 cp;
#define MS 0x2300000u
typedef struct { u32 pc, a[4], v0; } Ev; static Ev *ev[2]; static int ne[2];
typedef struct { u32 pc, r[32], h[32]; } Tr; static Tr *tr_[2]; static int nt[2];
#define TN 60000
#define HOTO 0x2250000u                              /* hot.bin of stage 3, in the original's address space */
static u32 hotmap[0x90000 / 4];      /* new place -> original address */
static u32 live[4872160 / 4];        /* live.bin: registers somebody still reads, the others may differ (hot code uses them as scratch registers) */
static int failed; static char why[160];
static int ptrmode; void *emu_ptr(u32 a) { u32 o = cur ? a - D : a; if (ptrmode && (o < 0x100000 || o >= MS - 16)) return M[cur] + 0x1620000 + (a & 0x7fff); if ((a >> 16) == (cur ? 1 : 0x7000)) return M[cur] + MS + (a & 0x3fff); if (o < 0x100000 || o >= MS) { if (!failed) snprintf(why, 160, "bad address %08x at pc %08x", a, cp); failed = 1; return M[cur] + MS + 0x4000; } return M[cur] + o; }
static u32 sysc(Frame *f, Ctx *c, u32 pc) { if (getenv("FMT")) { u32 n = f->r[3]; u32 v = n == 62 ? 0x1500000 + (cur ? D : 0) : 1; f->r[2] = c->tag[2] = v; c->hi[2] = 0; return v; } snprintf(why, 160, "syscall %d at %x", (int)f->r[3], pc); failed = 1; return 0; }
static void unk(u32 op, u32 pc) { snprintf(why, 160, "unknown %08x at %x (run pc %x)", op, pc, cp); failed = 1; }
static u32 rdw(u32 a) { u32 v; memcpy(&v, emu_ptr(a), 4); return v; }
static int isfn[0x500000 / 4];
static void run(Frame *f, Ctx *c, u32 pc) {
    u32 npc = pc + 4; long n = 0; int cc = 0;
    while (pc != STOP && !failed) {
        if (ptrmode) { u32 q = cur ? pc - D : pc; if (!((q >= 0x100000 && q < 0x5a57e0) || (cur && q >= 0x2000000 && q < 0x21f0000) || (cur && q >= HOTO && q < MS)) || (pc & 3)) { pc = f->r[31]; npc = pc + 4; f->r[2] = c->tag[2] = 0; c->hi[2] = 0; if (++n > 200000) break; continue; } if (n > 120000) break; }
        if (++n > 3000000) { snprintf(why, 160, "does not end, pc %08x", pc); failed = 1; break; }
        cp = pc; u32 op = rdw(pc), nn = npc + 4, o = op >> 26, fn = op & 63; u32 op0 = cur ? pc - D : pc; if (cur && op0 >= HOTO && op0 < HOTO + sizeof hotmap) { u32 z = hotmap[(op0 - HOTO) / 4]; op0 = z ? z : 1; }
        if (cur && pc == TRAMP) { failed = 1; break; }
        if (failed) break;
        if (op0 >= 0x100000 && op0 < 0x5a5800 && isfn[(op0 - 0x100000) / 4] == 1 && ne[cur] < 200000) { Ev *e = &ev[cur][ne[cur]++]; e->pc = op0; for (int i = 0; i < 4; i++) e->a[i] = f->r[4 + i]; }
        if (failed) break;
        static u32 jt; int skip = cur && (op0 == jt || (op >> 26 == 2 && ((op & 0x3ffffff) << 2) >= 0x2000000 + D && ((op & 0x3ffffff) << 2) < 0x2300000 + D)); if (skip && op0 != jt) jt = op0 + 4; else jt = 0;
        if (!skip && op0 >= 0x100000 && op0 < 0x5a5800 && nt[cur] < TN) { Tr *q = &tr_[cur][nt[cur]++]; q->pc = op0; memcpy(q->r, f->r, 128); memcpy(q->h, c->hi, 128); }
        u32 *r = f->r, s = r[RS], t = r[RT]; s32 im = IMM; int d = -1; u32 v = 0; u32 bt = pc + 4 + (im << 2);
#define BR(x, likely) do { if (x) nn = bt; else if (likely) { pc = npc + 4; npc = pc + 4; r[0] = 0; goto next; } } while (0)
        if (!cur) {                                          /* original: everything 64-bit is the truth */
            int h = o == 0x10 || o == 0x1c || o == 0x12 || (o >= 0x18 && o <= 0x1b) || o == 0x1e || o == 0x1f || o == 0x27 || o == 0x2c || o == 0x2d || o == 0x36 || o == 0x37 || o == 0x3e || o == 0x3f || o == 13 || o == 14 || o == 10 || o == 11
                || (o == 0 && (fn == 10 || fn == 11 || fn == 12 || (fn >= 0x24 && fn <= 0x2f) || fn == 0x14 || fn == 0x16 || fn == 0x17 || fn >= 0x38 || fn == 24 || fn == 25 || fn == 0x28 || fn == 0x29)) || (o == 0x11 && RS == 16 && (fn == 22 || fn == 40 || fn == 41));
            if (o == 1 && RT < 4) { one(op, 0x2a, pc, f, c); BR(c->cond, RT & 2); goto adv; }
            if ((o >= 4 && o <= 7) || (o >= 20 && o <= 23)) { one(op, 0x2a, pc, f, c); BR(c->cond, o >= 20); goto adv; }
            if (h) { if (!one(op, 0x2a, pc, f, c)) unk(op, pc); r[0] = 0; goto adv; }
        }
        switch (o) {
        case 0: switch (fn) {
            case 0: d = RD, v = t << SA; break; case 2: d = RD, v = t >> SA; break; case 3: d = RD, v = (s32)t >> SA; break;
            case 4: d = RD, v = t << (s & 31); break; case 6: d = RD, v = t >> (s & 31); break; case 7: d = RD, v = (s32)t >> (s & 31); break;
            case 8: nn = s; break; case 9: nn = s; d = RD, v = pc + 8; break; case 10: if (!t) d = RD, v = s; break; case 11: if (t) d = RD, v = s; break;
            case 13: snprintf(why, 160, "break at %08x", pc); failed = 1; break; case 15: break;
            case 16: d = RD, v = f->hi; break; case 17: f->hi = s; break; case 18: d = RD, v = f->lo; break; case 19: f->lo = s; break;
            case 24: { s64 x = (s64)(s32)s * (s32)t; f->lo = x; f->hi = x >> 32; } break; case 25: { u64 x = (u64)s * t; f->lo = x; f->hi = x >> 32; } break;
            case 28: { u64 x = ((u64)f->hi << 32 | f->lo) + (u64)((s64)(s32)s * (s32)t); f->lo = x; f->hi = x >> 32; } break; case 29: { u64 x = ((u64)f->hi << 32 | f->lo) + (u64)s * t; f->lo = x; f->hi = x >> 32; } break;      /* Allegrex madd, maddu */
            case 26: if (t && !(s == 0x80000000u && t == ~0u)) f->lo = (s32)s / (s32)t, f->hi = (s32)s % (s32)t; else f->lo = t ? s : (s32)s < 0 ? 1 : -1, f->hi = t ? 0 : s; break;
            case 27: if (t) f->lo = s / t, f->hi = s % t; else f->lo = -1, f->hi = s; break;
            case 32: case 33: d = RD, v = s + t; break; case 34: case 35: d = RD, v = s - t; break; case 36: d = RD, v = s & t; break; case 37: d = RD, v = s | t; break;
            case 38: d = RD, v = s ^ t; break; case 39: d = RD, v = ~(s | t); break; case 42: d = RD, v = (s32)s < (s32)t; break; case 43: d = RD, v = s < t; break;
            default: unk(op, pc); } break;
        case 1: if ((RT & 15) > 3) { unk(op, pc); break; } if (RT & 16) d = 31, v = pc + 8; BR((RT & 1) ? (s32)s >= 0 : (s32)s < 0, RT & 2); break;
        case 2: case 3: nn = ((pc + 4) & 0xf0000000) | (op & 0x3ffffff) << 2; if (o == 3) d = 31, v = pc + 8; break;
        case 4: case 20: BR(s == t, o & 16); break; case 5: case 21: BR(s != t, o & 16); break; case 6: case 22: BR((s32)s <= 0, o & 16); break; case 7: case 23: BR((s32)s > 0, o & 16); break;
        case 8: case 9: d = RT, v = s + im; break; case 10: d = RT, v = (s32)s < im; break; case 11: d = RT, v = s < (u32)im; break;
        case 12: d = RT, v = s & (op & 0xffff); break; case 13: d = RT, v = s | (op & 0xffff); break; case 14: d = RT, v = s ^ (op & 0xffff); break; case 15: d = RT, v = op << 16; break;
        case 32: d = RT, v = (s32) * (int8_t *)emu_ptr(s + im); break; case 36: d = RT, v = *(uint8_t *)emu_ptr(s + im); break;
        case 33: d = RT, v = (s32) * (int16_t *)emu_ptr(s + im); break; case 37: d = RT, v = *(uint16_t *)emu_ptr(s + im); break; case 35: d = RT, v = rdw(s + im); break;
        case 34: { u32 a = s + im, w = rdw(a & ~3), k = (3 - (a & 3)) * 8; d = RT; v = w << k | (k ? t & ((1u << k) - 1) : 0); } break;
        case 38: { u32 a = s + im, w = rdw(a & ~3), k = (a & 3) * 8; d = RT; v = w >> k | (k ? t & ~(~0u >> k) : 0); } break;
        case 40: *(uint8_t *)emu_ptr(s + im) = t; break; case 41: *(uint16_t *)emu_ptr(s + im) = t; break; case 43: memcpy(emu_ptr(s + im), &t, 4); break;
        case 42: { u32 a = s + im, w = rdw(a & ~3), k = (3 - (a & 3)) * 8; w = t >> k | (k ? w & ~(~0u >> k) : 0); memcpy(emu_ptr(a & ~3), &w, 4); } break;
        case 46: { u32 a = s + im, w = rdw(a & ~3), k = (a & 3) * 8; w = t << k | (k ? w & ((1u << k) - 1) : 0); memcpy(emu_ptr(a & ~3), &w, 4); } break;
        case 47: case 51: break;
        case 31: if (fn == 4) { u32 k = RD - SA + 1, m = (k > 31 ? ~0u : (1u << k) - 1) << SA; d = RT; v = (t & ~m) | (s << SA & m); } else unk(op, pc); break;   /* Allegrex ins */
        case 49: { u32 w = rdw(s + im); memcpy(&f->f[RT], &w, 4); } break; case 57: memcpy(emu_ptr(s + im), &f->f[RT], 4); break;
        case 17: { float *F = f->f, a = F[RD], b = F[RT]; u32 w;
            if (RS == 0) { memcpy(&v, &F[RD], 4); d = RT; } else if (RS == 4) memcpy(&F[RD], &t, 4); else if (RS == 2 || RS == 6) { if (RS == 2) d = RT, v = 0; }
            else if (RS == 8) BR((RT & 1) == cc, RT & 2); else if (RS == 20) { memcpy(&w, &a, 4); F[SA] = (float)(s32)w; }
            else switch (fn) { case 0: F[SA] = a + b; break; case 1: F[SA] = a - b; break; case 2: F[SA] = a * b; break; case 3: F[SA] = a / b; break; case 4: F[SA] = sqrtf(fabsf(cur ? a : b)); break;
                case 5: F[SA] = fabsf(a); break; case 6: F[SA] = a; break; case 7: F[SA] = -a; break; case 13: case 36: { s32 q = a >= 2147483648.f ? 0x7fffffff : a <= -2147483648.f ? (s32)0x80000000 : (s32)a; memcpy(&F[SA], &q, 4); } break;
                case 48: cc = 0; break; case 50: cc = a == b; break; case 52: case 60: cc = a < b; break; case 54: case 62: cc = a <= b; break; default: unk(op, pc); } } break;
        default: unk(op, pc);
        }
        if (d > 0) { r[d] = v; if (!cur) c->hi[d] = (s32)v >> 31; }
        r[0] = 0;
    adv:
        if (cur && nn == TRAMP) {                            /* helper call: finish the delay slot (always nop), then emulate the trampoline */
            Frame g = *f; u32 sp = f->r[29]; g.r[29] = sp + 16; g.r[31] = rdw(sp); g.r[1] = rdw(sp + 4);
            const u32 *p = (const u32 *)emu_ptr(pc + 8), *q = emu_run(&g, p, c); u32 ret = pc + 8 + (q - p) * 4;
            u32 ra = g.r[31], at = g.r[1]; memcpy(emu_ptr(sp), &ra, 4); memcpy(emu_ptr(sp + 4), &at, 4); g.r[29] = sp; g.r[31] = ret; *f = g; pc = ret; npc = pc + 4; continue;
        }
        pc = npc; npc = nn;
    next:;
    }
}
static u32 norm(u32 v) { if (v - D - HOTO < sizeof hotmap && hotmap[(v - D - HOTO) / 4]) return hotmap[(v - D - HOTO) / 4]; return v - D >= 0x100000 && v - D < MS ? v - D : v; }
static int load(const char *n, uint8_t *p, long skip) { FILE *h = fopen(n, "rb"); if (!h) { perror(n); exit(2); } fseek(h, skip, 0); int k = fread(p, 1, 0x7059dc, h); fclose(h); return k; }
/* PTR mode: four pointers to random data as arguments, garbage addresses wrap into a small area; every register at every
 * common instruction and the data area afterwards have to agree */
static void ptr_test(u32 fn) {
    int good = 0; ptrmode = 1; u32 where = 0; char msg[200] = "";
    for (int t = 0; t < 8; t++) {
        for (cur = 0; cur < 2; cur++) { static Frame f; Ctx *cx = (Ctx *)(M[cur] + 0x1700000); memset(&f, 0, sizeof f); memset(cx, 0, sizeof *cx); u32 off = cur ? D : 0, x = 12345 + t * 777;
            memset(M[cur] + 0x17f0000, 0, 0x10000);
            for (u32 a = 0x1600000; a < 0x1630000; a += 4) { x = x * 1664525 + 1013904223; u32 k = x >> 28, y = x >> 4, v; float g = ((int)(y & 0xffff) - 32768) / 256.f; if (k < 9) v = y & 63; else if (k < 13) memcpy(&v, &g, 4); else v = x ^ x >> 11; memcpy(M[cur] + a, &v, 4); }
            for (int i = 0; i < 4; i++) { f.r[4 + i] = i > 1 && t & 2 ? 3 + t * i : 0x1600000 + i * 0x2000 + off; cx->tag[4 + i] = f.r[4 + i]; }
            for (int i = 0; i < 32; i++) f.f[i] = 1.5f + i; cx->vf[0][3] = 1;
            ne[cur] = nt[cur] = 0; failed = 0; why[0] = 0; f.r[28] = 0x80d8f0 + off; f.r[29] = 0x17ff000 + off; f.r[31] = STOP;
            if (cur) { u32 p = 0x1700000 + D; memcpy(M[1] + 0x16ff000, &p, 4); f.r[26] = 0x16ff000 + D; } run(&f, cx, fn + off); }
        int bad = 0, x0 = 0; u32 last = 0;
        for (int y1 = 0; y1 < nt[1] && !bad; y1++) { Tr *b = &tr_[1][y1]; int z = x0; while (z < nt[0] && z < x0 + 400 && tr_[0][z].pc != b->pc) z++;
            if (z >= nt[0]) break;
            if (z >= x0 + 400) { bad = 1; snprintf(msg, 200, "path splits at %06x after %06x", b->pc, last); break; }
            Tr *a = &tr_[0][z]; for (int q = 2; q < 31; q++) if (q != 26 && q != 27 && live[(b->pc - 0x100000) / 4 % (4872160 / 4)] >> q & 1 && a->r[q] != norm(b->r[q]) && a->r[q] != b->r[q]) { bad = 1; snprintf(msg, 200, "r%d at %06x (after %06x): original %08x translated %08x", q, b->pc, last, a->r[q], b->r[q]); break; }
            last = b->pc; x0 = z + 1; }
        if (!bad && nt[0] < TN && nt[1] < TN) for (u32 a = 0x1600000; a < 0x1630000; a += 4) { u32 v, w; memcpy(&v, M[0] + a, 4); memcpy(&w, M[1] + a, 4); if (v != w && v != norm(w)) { bad = 1; snprintf(msg, 200, "memory %06x: original %08x translated %08x", a, v, w); break; } }
        good += !bad; (void)where; }
    if (good == 8) printf("%06x same\n", fn); else printf("%06x original differs, %d of 8 equal: %s\n", fn, good, msg);
}
int main(int argc, char **v) {
    emu_syscall = sysc; emu_unknown = unk; int bad = 0;
    for (int i = 0; i < 2; i++) { M[i] = calloc(1, MS + 0x10000); ev[i] = malloc(200000 * sizeof(Ev)); tr_[i] = malloc(TN * sizeof(Tr)); }
    load(v[1], M[0] + 0x100000, 0x1000); load(v[2], M[1] + 0x100000, 0); load(v[3], M[1] + 0x2000000, 0); { char h[300]; snprintf(h, 300, "%s", v[3]); char *e = strstr(h, "stubs.bin"); if (e) { strcpy(e, "hot.bin"); FILE *t = fopen(h, "rb"); if (t) { fclose(t); load(h, M[1] + HOTO, 0); strcpy(e, "hotmap.bin"); load(h, (uint8_t *)hotmap, 0); }
        memset(live, 0xff, sizeof live); strcpy(e, "live.bin"); if ((t = fopen(h, "rb"))) { fread(live, 1, sizeof live, t); fclose(t); } } }
    u32 tr = TRAMP; memcpy(M[1] + 0x2000000, &tr, 4);
    for (u32 a = 0x100000; a < 0x5a5800; a += 4) { u32 w; memcpy(&w, M[0] + a, 4); if (w >> 26 == 3) { u32 t = (w & 0x3ffffff) << 2; if (t >= 0x100000 && t < 0x5a5800) isfn[(t - 0x100000) / 4] = 1; } }
    if (getenv("PTR")) { for (int k = 4; k < argc; k++) ptr_test(strtoul(v[k], 0, 16)); return 0; }
    static const double va[] = {2.0, 1e10, -0.125, 7.0, 0.0, 123456.0}, vb[] = {-1.3, 3.0, 1e-3, 7.0, 2.0, 0.0};
    for (int k = 4; k < argc; k++) { u32 fn = strtoul(v[k], 0, 16); int ok = 0;
        for (int t = 0; t < 6; t++) { u64 A, Bv, res[2]; memcpy(&A, &va[t], 8); memcpy(&Bv, &vb[t], 8); int fl[2]; char wh[2][160];
            for (cur = 0; cur < 2; cur++) { static Frame f; Ctx *cx = (Ctx *)(M[cur] + 0x1700000); memset(&f, 0, sizeof f); memset(cx, 0, sizeof *cx);
#define c (*cx)
                ne[cur] = nt[cur] = 0; failed = 0; why[0] = 0; u32 off = cur ? D : 0;
                f.r[4] = A; c.hi[4] = A >> 32; c.tag[4] = A; f.r[5] = Bv; c.hi[5] = Bv >> 32; c.tag[5] = Bv; f.r[28] = 0x80d8f0 + off; f.r[29] = 0x17ff000 + off; f.r[31] = STOP; if (getenv("FMT")) { f.r[4] = 0x1600000 + off; f.r[5] = 0x1600100 + off; c.hi[5] = 0; strcpy((char *)M[cur] + 0x1600100, getenv("FMT")); memset(M[cur] + 0x1600000, 0, 64); f.r[6] = A; c.hi[6] = A >> 32; c.tag[6] = A; c.hi[4] = 0; } if (cur) { u32 p = 0x1700000 + D; memcpy(M[1] + 0x16ff000, &p, 4); f.r[26] = 0x16ff000 + D; } run(&f, &c, fn + off);
                res[cur] = (u64)c.hi[2] << 32 | f.r[2]; if (getenv("FMT")) { printf("%s %-10g '%s'\n", cur ? "translated" : "original  ", va[t], M[cur] + 0x1600000); res[cur] = 0; memcpy(&res[cur], M[cur] + 0x1600000, 8); } fl[cur] = failed; strcpy(wh[cur], why);
#undef c
            }
            int n = ne[0] < ne[1] ? ne[0] : ne[1], i; for (i = 0; i < n; i++) { Ev *a = &ev[0][i], *b = &ev[1][i]; if (a->pc != b->pc || a->a[0] != norm(b->a[0])) break; }
            double x, y; memcpy(&x, &res[0], 8); memcpy(&y, &res[1], 8);
            if (res[0] == res[1] && !fl[0] && !fl[1]) { ok++; if (t == 0) printf("%06x(%g, %g) = %.17g\n", fn, va[t], vb[t], x); }
            else { bad++; if (bad < 12) { printf("%06x(%g, %g): original %.17g [%s], translated %.17g [%s]\n", fn, va[t], vb[t], x, wh[0], y, wh[1]);
                if (i < n) printf("   call %d differs: %06x a0 %08x / %06x a0 %08x (previous %06x)\n", i, ev[0][i].pc, ev[0][i].a[0], ev[1][i].pc, ev[1][i].a[0], i ? ev[0][i - 1].pc : 0); else printf("   calls equal so far (%d/%d), last %06x\n", ne[0], ne[1], n ? ev[0][n - 1].pc : 0);
                int x0 = 0, last = 0; for (int y1 = 0; y1 < nt[1]; y1++) { Tr *b = &tr_[1][y1]; int z = x0; while (z < nt[0] && z < x0 + 400 && tr_[0][z].pc != b->pc) z++;
                    if (z >= nt[0] || z >= x0 + 400) { printf("   path splits: translated reaches %06x after %06x\n", b->pc, last); break; }
                    Tr *a = &tr_[0][z]; int q; for (q = 1; q < 32; q++) if (q != 26 && q != 1 && q != 31 && a->r[q] != norm(b->r[q]) && a->r[q] != b->r[q]) break;
                    if (q < 32) { printf("   first difference at %06x (after %06x): r%d original %08x:%08x translated %08x:%08x\n", b->pc, last, q, a->h[q], a->r[q], b->h[q], b->r[q]); if (getenv("TRACE")) { int R = atoi(getenv("TRACE")); u32 lh = 0, ll = 0; for (int k = 0; k <= y1; k++) { Tr *t = &tr_[1][k]; if (t->h[R] != lh || t->r[R] != ll) printf("     before %06x r%d %x:%x\n", t->pc, R, t->h[R], t->r[R]); lh = t->h[R]; ll = t->r[R]; } } break; }
                    last = b->pc; x0 = z + 1; } } } }
        printf("%06x: %d of 6 equal\n", fn, ok); }
    return bad != 0;
}
