/* R5900 instructions without an Allegrex counterpart: 64-bit, 128-bit (MMI), VU0 macro mode, odds and ends. */
#include "emu.h"
#include <string.h>
#include <math.h>
u32 (*emu_syscall)(Frame *, Ctx *, u32); void (*emu_unknown)(u32, u32); u32 (*emu_count)(void);
typedef union { u64 d[2]; s64 sd[2]; u32 w[4]; s32 sw[4]; uint16_t h[8]; int16_t sh[8]; uint8_t b[16]; int8_t sb[16]; } Q;
#define RS (op >> 21 & 31)
#define RT (op >> 16 & 31)
#define RD (op >> 11 & 31)
#define SA (op >> 6 & 31)
#define IMM ((s32)(int16_t)op)
static inline u64 get(Frame *f, Ctx *c, int r, int st) {
    u32 l = f->r[r], h;
    if (!r) return 0;
    if (st == 1 || (st == 3 && c->tag[r] != l)) h = (u32)((s32)l >> 31); else h = c->hi[r];
    return (u64)h << 32 | l;
}
static inline void set(Frame *f, Ctx *c, int r, u64 v) { if (r) { f->r[r] = c->tag[r] = (u32)v; c->hi[r] = v >> 32; } }
static Q getq(Frame *f, Ctx *c, int r, int st) { Q q; q.d[0] = get(f, c, r, st); q.d[1] = r ? (u64)c->q[r][1] << 32 | c->q[r][0] : 0; return q; }
static void setq(Frame *f, Ctx *c, int r, Q q) { if (r) { set(f, c, r, q.d[0]); c->q[r][0] = q.w[2]; c->q[r][1] = q.w[3]; } }
static s32 clip32(s64 v) { return v > 0x7fffffff ? 0x7fffffff : v < -0x80000000LL ? (s32)0x80000000 : (s32)v; }
static s32 clip16(s32 v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static int clz31(u32 v) { if ((s32)v < 0) v = ~v; return v ? __builtin_clz(v) - 1 : 31; }
#define EACH(n) for (int i = 0; i < n; i++)
static int mmi(u32 op, Frame *f, Ctx *c, int ss, int st) {
    Q a = getq(f, c, RS, ss), b = getq(f, c, RT, st), d; int fn = op & 63, sub = SA; memset(&d, 0, sizeof d);
#define HL(k) f->lo = (u32)c->LO[k], f->hi = (u32)c->HI[k]
    switch (fn) {
    case 0: case 1: { s64 v = (s64)(s32)a.w[0] * (s32)b.w[0], ac = fn ? 0 : 0; (void)ac;                       /* madd / maddu */
        u64 acc = (u64)f->hi << 32 | f->lo; acc += fn ? (u64)a.w[0] * b.w[0] : (u64)v; f->lo = acc; f->hi = acc >> 32; set(f, c, RD, (s64)(s32)acc); return 1; }
    case 4: EACH(2) d.w[i] = clz31(a.w[i]); set(f, c, RD, d.d[0]); return 1;                                    /* plzcw */
    case 16: set(f, c, RD, c->HI[1]); return 1; case 17: c->HI[1] = a.d[0]; return 1;
    case 18: set(f, c, RD, c->LO[1]); return 1; case 19: c->LO[1] = a.d[0]; return 1;
    case 24: case 25: { u64 v = fn & 1 ? (u64)a.w[0] * b.w[0] : (u64)((s64)(s32)a.w[0] * (s32)b.w[0]);          /* mult1 */
        c->LO[1] = (s64)(s32)v; c->HI[1] = (s64)(s32)(v >> 32); set(f, c, RD, c->LO[1]); return 1; }
    case 26: if (b.sw[0] && !(a.w[0] == 0x80000000u && b.sw[0] == -1)) { c->LO[1] = (s64)(a.sw[0] / b.sw[0]); c->HI[1] = (s64)(a.sw[0] % b.sw[0]); }
        else { c->LO[1] = b.sw[0] ? (s64)(s32)0x80000000 : a.sw[0] < 0 ? 1 : -1; c->HI[1] = b.sw[0] ? 0 : (s64)a.sw[0]; } return 1;
    case 27: if (b.w[0]) { c->LO[1] = (s64)(s32)(a.w[0] / b.w[0]); c->HI[1] = (s64)(s32)(a.w[0] % b.w[0]); } else { c->LO[1] = -1; c->HI[1] = (s64)a.sw[0]; } return 1;
    case 48: { u32 lo = f->lo, hi = f->hi, l1 = (u32)c->LO[1], h1 = (u32)c->HI[1];                               /* pmfhl */
        if (sub == 0) { d.w[0] = lo; d.w[1] = hi; d.w[2] = l1; d.w[3] = h1; }
        else if (sub == 1) { d.w[0] = c->LO[0] >> 32; d.w[1] = c->HI[0] >> 32; d.w[2] = c->LO[1] >> 32; d.w[3] = c->HI[1] >> 32; }
        else return 0;
        setq(f, c, RD, d); return 1; }
    case 52: EACH(8) d.h[i] = b.h[i] << (sub & 15); break; case 54: EACH(8) d.h[i] = b.h[i] >> (sub & 15); break; case 55: EACH(8) d.h[i] = b.sh[i] >> (sub & 15); break;
    case 60: EACH(4) d.w[i] = b.w[i] << sub; break; case 62: EACH(4) d.w[i] = b.w[i] >> sub; break; case 63: EACH(4) d.w[i] = b.sw[i] >> sub; break;
    case 8: switch (sub) {                                                                                      /* MMI0 */
        case 0: EACH(4) d.w[i] = a.w[i] + b.w[i]; break; case 1: EACH(4) d.w[i] = a.w[i] - b.w[i]; break;
        case 2: EACH(4) d.w[i] = a.sw[i] > b.sw[i] ? ~0u : 0; break; case 3: EACH(4) d.sw[i] = a.sw[i] > b.sw[i] ? a.sw[i] : b.sw[i]; break;
        case 4: EACH(8) d.h[i] = a.h[i] + b.h[i]; break; case 5: EACH(8) d.h[i] = a.h[i] - b.h[i]; break;
        case 6: EACH(8) d.h[i] = a.sh[i] > b.sh[i] ? 0xffff : 0; break; case 7: EACH(8) d.sh[i] = a.sh[i] > b.sh[i] ? a.sh[i] : b.sh[i]; break;
        case 8: EACH(16) d.b[i] = a.b[i] + b.b[i]; break; case 9: EACH(16) d.b[i] = a.b[i] - b.b[i]; break; case 10: EACH(16) d.b[i] = a.sb[i] > b.sb[i] ? 255 : 0; break;
        case 16: EACH(4) d.sw[i] = clip32((s64)a.sw[i] + b.sw[i]); break; case 17: EACH(4) d.sw[i] = clip32((s64)a.sw[i] - b.sw[i]); break;
        case 18: d.w[0] = b.w[0]; d.w[1] = a.w[0]; d.w[2] = b.w[1]; d.w[3] = a.w[1]; break;                      /* pextlw */
        case 19: d.w[0] = b.w[0]; d.w[1] = b.w[2]; d.w[2] = a.w[0]; d.w[3] = a.w[2]; break;                      /* ppacw */
        case 20: EACH(8) d.sh[i] = clip16(a.sh[i] + b.sh[i]); break; case 21: EACH(8) d.sh[i] = clip16(a.sh[i] - b.sh[i]); break;
        case 22: EACH(4) d.h[i * 2] = b.h[i], d.h[i * 2 + 1] = a.h[i]; break; case 23: EACH(4) d.h[i] = b.h[i * 2], d.h[i + 4] = a.h[i * 2]; break;
        case 26: EACH(8) d.b[i * 2] = b.b[i], d.b[i * 2 + 1] = a.b[i]; break; case 27: EACH(8) d.b[i] = b.b[i * 2], d.b[i + 8] = a.b[i * 2]; break;
        default: return 0; } break;
    case 40: switch (sub) {                                                                                     /* MMI1 */
        case 1: EACH(4) d.w[i] = b.sw[i] < 0 ? -b.w[i] : b.w[i]; break; case 2: EACH(4) d.w[i] = a.w[i] == b.w[i] ? ~0u : 0; break;
        case 3: EACH(4) d.sw[i] = a.sw[i] < b.sw[i] ? a.sw[i] : b.sw[i]; break; case 5: EACH(8) d.h[i] = b.sh[i] < 0 ? -b.h[i] : b.h[i]; break;
        case 6: EACH(8) d.h[i] = a.h[i] == b.h[i] ? 0xffff : 0; break; case 7: EACH(8) d.sh[i] = a.sh[i] < b.sh[i] ? a.sh[i] : b.sh[i]; break;
        case 10: EACH(16) d.b[i] = a.b[i] == b.b[i] ? 255 : 0; break;
        case 18: d.w[0] = b.w[2]; d.w[1] = a.w[2]; d.w[2] = b.w[3]; d.w[3] = a.w[3]; break;
        case 22: EACH(4) d.h[i * 2] = b.h[i + 4], d.h[i * 2 + 1] = a.h[i + 4]; break; case 26: EACH(8) d.b[i * 2] = b.b[i + 8], d.b[i * 2 + 1] = a.b[i + 8]; break;
        case 24: EACH(16) { int v = a.b[i] + b.b[i]; d.b[i] = v > 255 ? 255 : v; } break; case 25: EACH(16) { int v = a.b[i] - b.b[i]; d.b[i] = v < 0 ? 0 : v; } break;
        case 27: { uint8_t t[32]; memcpy(t, &b, 16); memcpy(t + 16, &a, 16); memcpy(&d, t + (c->sa & 15), 16); } break;      /* qfsrv */
        default: return 0; } break;
    case 9: switch (sub) {                                                                                      /* MMI2 */
        case 8: d.d[0] = c->HI[0]; d.d[1] = c->HI[1]; d.w[0] = f->hi; break; case 9: d.d[0] = c->LO[0]; d.d[1] = c->LO[1]; d.w[0] = f->lo; break;
        case 12: EACH(2) { s64 v = (s64)a.sw[i * 2] * b.sw[i * 2]; d.sd[i] = v; c->LO[i] = (s64)(s32)v; c->HI[i] = v >> 32; } f->lo = d.w[0]; f->hi = d.w[1]; break; /* pmultw */
        case 14: d.d[0] = b.d[0]; d.d[1] = a.d[0]; break; case 18: d.d[0] = a.d[0] & b.d[0]; d.d[1] = a.d[1] & b.d[1]; break;
        case 19: d.d[0] = a.d[0] ^ b.d[0]; d.d[1] = a.d[1] ^ b.d[1]; break;
        case 28: { static const int o[8] = {0, 5, 2, 7, 1, 4, 3, 6}; s32 p[8]; (void)o; EACH(8) p[i] = a.sh[i] * b.sh[i];        /* pmulth */
            f->lo = p[0]; c->LO[0] = (u64)(u32)p[1] << 32 | (u32)p[0]; c->LO[1] = (u64)(u32)p[5] << 32 | (u32)p[4];
            f->hi = p[2]; c->HI[0] = (u64)(u32)p[3] << 32 | (u32)p[2]; c->HI[1] = (u64)(u32)p[7] << 32 | (u32)p[6];
            d.w[0] = p[0]; d.w[1] = p[2]; d.w[2] = p[4]; d.w[3] = p[6]; } break;
        case 30: d.w[0] = b.w[2]; d.w[1] = b.w[1]; d.w[2] = b.w[0]; d.w[3] = b.w[3]; break;                      /* pexew */
        case 27: EACH(4) d.h[i] = b.h[3 - i], d.h[i + 4] = b.h[7 - i]; break;                                     /* prevh */
        case 26: EACH(8) d.h[i] = b.h[i]; d.h[0] = b.h[2]; d.h[2] = b.h[0]; d.h[4] = b.h[6]; d.h[6] = b.h[4]; break;
        case 31: d.w[0] = b.w[1]; d.w[1] = b.w[2]; d.w[2] = b.w[0]; d.w[3] = b.w[3]; break;                      /* prot3w */
        default: return 0; } break;
    case 41: switch (sub) {                                                                                     /* MMI3 */
        case 8: c->HI[0] = a.d[0]; c->HI[1] = a.d[1]; f->hi = a.w[0]; return 1; case 9: c->LO[0] = a.d[0]; c->LO[1] = a.d[1]; f->lo = a.w[0]; return 1;
        case 14: d.d[0] = a.d[1]; d.d[1] = b.d[1]; break;                                                       /* pcpyud */
        case 18: d.d[0] = a.d[0] | b.d[0]; d.d[1] = a.d[1] | b.d[1]; break; case 19: d.d[0] = ~(a.d[0] | b.d[0]); d.d[1] = ~(a.d[1] | b.d[1]); break;
        case 27: EACH(4) d.h[i] = b.h[0], d.h[i + 4] = b.h[4]; break;                                             /* pcpyh */
        case 26: EACH(8) d.h[i] = b.h[i]; d.h[1] = b.h[2]; d.h[2] = b.h[1]; d.h[5] = b.h[6]; d.h[6] = b.h[5]; break;
        case 30: d.w[0] = b.w[0]; d.w[1] = b.w[2]; d.w[2] = b.w[1]; d.w[3] = b.w[3]; break;                      /* pexcw */
        case 10: d.h[0] = b.h[0]; d.h[1] = a.h[0]; d.h[2] = b.h[2]; d.h[3] = a.h[2]; d.h[4] = b.h[4]; d.h[5] = a.h[4]; d.h[6] = b.h[6]; d.h[7] = a.h[6]; break;
        default: return 0; } break;
    default: return 0;
    }
    setq(f, c, RD, d); return 1;
}
static int vu0(u32 op, Frame *f, Ctx *c, int st) {
    int rs = RS, dest = op >> 21 & 15, bc = op & 3; float *d, *s = c->vf[RD], *t = c->vf[RT], tmp[4], r[4]; c->vf[0][3] = 1.0f; c->vi[0] = 0;
    if (rs == 1) { Q q; memcpy(&q, c->vf[RD], 16); setq(f, c, RT, q); return 1; }                                /* qmfc2 */
    if (rs == 5) { Q q = getq(f, c, RT, st); if (RD) memcpy(c->vf[RD], &q, 16); return 1; }                      /* qmtc2 */
    if (rs == 2) { u32 v = 0; if (RD < 16) v = c->vi[RD]; else if (RD == 22) memcpy(&v, &c->Q, 4); else if (RD == 21) memcpy(&v, &c->I, 4); set(f, c, RT, (s64)(s32)v); return 1; }
    if (rs == 6) { u32 v = f->r[RT]; if (RD < 16) c->vi[RD] = v & 0xffff; else if (RD == 22) memcpy(&c->Q, &v, 4); else if (RD == 21) memcpy(&c->I, &v, 4); return 1; }
    if (rs < 16) return 0;
    int fn = op & 63, k; const float *b = t; float bb[4];
    if (fn < 60) {
        if (fn < 28) { k = fn >> 2; EACH(4) bb[i] = t[bc]; b = bb; }          /* 0 add 1 sub 2 madd 3 msub 4 max 5 min 6 mul */
        else if (fn < 40) { static const char kk[12] = {6, 4, 6, 5, 0, 2, 0, 2, 1, 3, 1, 3}; static const char useI[12] = {0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1};
            k = kk[fn - 28]; EACH(4) bb[i] = useI[fn - 28] ? c->I : c->Q; b = bb; }
        else if (fn == 46) { r[0] = c->acc[0] - s[1] * t[2]; r[1] = c->acc[1] - s[2] * t[0]; r[2] = c->acc[2] - s[0] * t[1]; if (SA) EACH(3) c->vf[SA][i] = r[i]; return 1; }
        else if (fn < 48) { static const signed char m[8] = {0, 2, 6, 4, 1, 3, -1, 5}; k = m[fn - 40]; }
        else return 0;
        EACH(4) { float x = s[i], y = b[i]; tmp[i] = k == 0 ? x + y : k == 1 ? x - y : k == 2 ? c->acc[i] + x * y : k == 3 ? c->acc[i] - x * y : k == 4 ? (x > y ? x : y) : k == 5 ? (x < y ? x : y) : x * y; }
        d = c->vf[SA]; if (SA) EACH(4) if (dest >> (3 - i) & 1) d[i] = tmp[i];
        return 1;
    }
    int s2 = (op >> 4 & 0x7c) | bc; d = c->acc;
    if (s2 < 16 || (s2 >= 24 && s2 < 28)) { k = s2 >> 2; if (k == 6) k = 6; EACH(4) { float x = s[i], y = t[bc]; tmp[i] = k == 0 ? x + y : k == 1 ? x - y : k == 2 ? d[i] + x * y : k == 3 ? d[i] - x * y : x * y; } }
    else if (s2 == 28 || s2 == 30) { EACH(4) tmp[i] = s[i] * (s2 == 28 ? c->Q : c->I); }
    else if (s2 >= 32 && s2 < 40) { EACH(4) { float x = s[i], y = s2 & 2 ? c->I : c->Q; tmp[i] = s2 < 36 ? (s2 & 1 ? d[i] + x * y : x + y) : (s2 & 1 ? d[i] - x * y : x - y); } }
    else if (s2 >= 40 && s2 <= 45 && s2 != 43) { k = s2 - 40;
        EACH(4) { float x = s[i], y = t[i]; tmp[i] = k == 0 ? x + y : k == 1 ? d[i] + x * y : k == 2 ? x * y : k == 4 ? x - y : d[i] - x * y; } }
    else if (s2 == 46) { d[0] = s[1] * t[2]; d[1] = s[2] * t[0]; d[2] = s[0] * t[1]; return 1; }                /* opmula */
    else if (s2 >= 16 && s2 < 24) { static const float up[4] = {1, 1 / 16.f, 1 / 4096.f, 1 / 32768.f}, dn[4] = {1, 16, 4096, 32768}; if (!RT) return 1;
        EACH(4) if (dest >> (3 - i) & 1) { s32 v; if (s2 < 20) { memcpy(&v, &s[i], 4); t[i] = v * up[bc]; } else { float x = s[i] * dn[bc]; v = x >= 2147483648.f ? 0x7fffffff : x <= -2147483648.f ? (s32)0x80000000 : (s32)x; memcpy(&t[i], &v, 4); } }
        return 1; }
    else if (s2 == 29) { if (RT) EACH(4) if (dest >> (3 - i) & 1) t[i] = fabsf(s[i]); return 1; }
    else if (s2 == 47 || s2 == 59) return 1;                                                                  /* vnop, vwaitq */
    else if (s2 == 48) { memcpy(tmp, s, 16); if (RT) EACH(4) if (dest >> (3 - i) & 1) memcpy(&t[i], &tmp[i], 4); return 1; }
    else if (s2 == 49) { memcpy(tmp, s, 16); if (RT) EACH(4) if (dest >> (3 - i) & 1) memcpy(&t[i], &tmp[(i + 1) & 3], 4); return 1; }
    else if (s2 >= 56 && s2 <= 58) { float x = s[dest & 3], y = t[dest >> 2 & 3];
        c->Q = s2 == 56 ? (y != 0 ? x / y : (x < 0) != (signbit(y) != 0) ? -3.4028235e38f : 3.4028235e38f) : s2 == 57 ? sqrtf(fabsf(y)) : (y != 0 ? x / sqrtf(fabsf(y)) : 3.4028235e38f); return 1; }
    else return 0;
    EACH(4) if (dest >> (3 - i) & 1) d[i] = tmp[i];
    return 1;
}
static int one(u32 op, u32 s, u32 pc, Frame *f, Ctx *c) {
    int o = op >> 26, fn = op & 63, ss = s & 3, st = s >> 2 & 3, sd = s >> 4 & 3; u32 a = f->r[RS] + IMM; u64 x, y;
    switch (o) {
    case 0: x = get(f, c, RS, ss); y = get(f, c, RT, st);
        switch (fn) {
        case 10: if (!y) set(f, c, RD, x); else set(f, c, RD, get(f, c, RD, sd)); return 1; case 11: if (y) set(f, c, RD, x); else set(f, c, RD, get(f, c, RD, sd)); return 1;
        case 12: { u32 v = emu_syscall(f, c, pc); (void)v; return 1; }
        case 0x14: x = y << (x & 63); break; case 0x16: x = y >> (x & 63); break; case 0x17: x = (s64)y >> (x & 63); break;
        case 0x24: x &= y; break; case 0x25: x |= y; break; case 0x26: x ^= y; break; case 0x27: x = ~(x | y); break;
        case 0x2a: x = (s64)x < (s64)y; break; case 0x2b: x = x < y; break; case 0x2c: case 0x2d: x += y; break; case 0x2e: case 0x2f: x -= y; break;
        case 0x38: x = y << SA; break; case 0x3a: x = y >> SA; break; case 0x3b: x = (s64)y >> SA; break; case 0x3c: x = y << (SA + 32); break;
        case 0x3e: x = y >> (SA + 32); break; case 0x3f: x = (s64)y >> (SA + 32); break;
        case 24: case 25: { u64 v = fn & 1 ? (u64)(u32)x * (u32)y : (u64)((s64)(s32)x * (s32)y); f->lo = v; f->hi = v >> 32; set(f, c, RD, (s64)(s32)v); return 1; }
        case 0x28: set(f, c, RD, c->sa); return 1; case 0x29: c->sa = x & 15; return 1;
        default: return 0; }
        set(f, c, RD, x); return 1;
    case 1: x = get(f, c, RS, ss); if (RT == 24) { c->sa = (f->r[RS] ^ op) & 15; return 1; } if (RT == 25) { c->sa = ((f->r[RS] ^ op) & 7) * 2; return 1; }
        c->cond = RT & 1 ? (s64)x >= 0 : (s64)x < 0; return 1;
    case 4: case 20: c->cond = get(f, c, RS, ss) == get(f, c, RT, st); return 1; case 5: case 21: c->cond = get(f, c, RS, ss) != get(f, c, RT, st); return 1;
    case 6: case 22: c->cond = (s64)get(f, c, RS, ss) <= 0; return 1; case 7: case 23: c->cond = (s64)get(f, c, RS, ss) > 0; return 1;
    case 10: set(f, c, RT, (s64)get(f, c, RS, ss) < (s64)IMM); return 1; case 11: set(f, c, RT, get(f, c, RS, ss) < (u64)(s64)IMM); return 1;
    case 13: set(f, c, RT, get(f, c, RS, ss) | (op & 0xffff)); return 1; case 14: set(f, c, RT, get(f, c, RS, ss) ^ (op & 0xffff)); return 1;
    case 0x18: case 0x19: set(f, c, RT, get(f, c, RS, ss) + (s64)IMM); return 1;
    case 0x10: if (RS == 0 && RT) { if (RD == 9 && emu_count) set(f, c, RT, (u64)(s64)(s32)emu_count()); else set(f, c, RT, 0); } return 1;                                                  /* mfc0/mtc0/ei/di: no kernel mode here */
    case 0x11: { float *fd = &f->f[SA], p = f->f[RD], q = f->f[RT];
        if (fn == 22) *fd = p / sqrtf(fabsf(q)); else if (fn == 40) *fd = p > q ? p : q; else if (fn == 41) *fd = p < q ? p : q; else return 0; return 1; }
    case 0x12: return vu0(op, f, c, st);
    case 0x1c: return mmi(op, f, c, ss, st);
    case 0x1a: case 0x1b: { uint8_t *m = emu_ptr(a & ~7u); int k = a & 7; memcpy(&y, m, 8); x = get(f, c, RT, st);
        if (o == 0x1a) { int sh = (7 - k) * 8; x = (y << sh) | (sh ? x & ((1ull << sh) - 1) : 0); } else { int sh = k * 8; x = (y >> sh) | (sh ? x & ~(~0ull >> sh) : 0); }
        set(f, c, RT, x); return 1; }
    case 0x2c: case 0x2d: { uint8_t *m = emu_ptr(a & ~7u); int k = a & 7; memcpy(&y, m, 8); x = get(f, c, RT, st);
        if (o == 0x2c) { int sh = (7 - k) * 8; y = (x >> sh) | (sh ? y & ~(~0ull >> sh) : 0); } else { int sh = k * 8; y = (x << sh) | (sh ? y & ((1ull << sh) - 1) : 0); }
        memcpy(m, &y, 8); return 1; }
    case 0x1e: { Q q; memcpy(&q, emu_ptr(a & ~15u), 16); setq(f, c, RT, q); return 1; }
    case 0x1f: { Q q = getq(f, c, RT, st); memcpy(emu_ptr(a & ~15u), &q, 16); return 1; }
    case 0x36: if (RT) memcpy(c->vf[RT], emu_ptr(a & ~15u), 16); return 1; case 0x3e: c->vf[0][3] = 1.0f; memcpy(emu_ptr(a & ~15u), c->vf[RT], 16); return 1;
    case 0x27: { u32 v; memcpy(&v, emu_ptr(a), 4); set(f, c, RT, v); return 1; }
    case 0x37: memcpy(&x, emu_ptr(a), 8); set(f, c, RT, x); return 1; case 0x3f: x = get(f, c, RT, st); memcpy(emu_ptr(a), &x, 8); return 1;
    }
    return 0;
}
u32 *emu_watch, emu_watched; void (*emu_watch_hit)(u32 pc, u32 ra, u32 before);   /* debugging: reports changes of one word */
u32 emu_last[32], emu_ra[32], emu_n;                /* the most recent helper calls, for hang reports */
u32 *emu_prof;                                      /* optional: calls per place, one word per instruction of the program */
#ifdef EMUHIST          /* calls per place in one picture, logged for the long ones (hooks.c) */
u32 emu_place[256], emu_from[256], emu_calls[256];
#endif
#ifdef EMUHIST          /* how often each place asks; told after every long pause (gfx.c) */
u32 emu_hist[4096][2];
#endif
const u32 *emu_run(Frame *f, const u32 *p, Ctx *c) {
#ifdef EMUHIST
    { u32 a = p[3], h = (a >> 2 ^ a >> 9) & 255; for (int i = 0; i < 8 && emu_calls[h] && emu_place[h] != a; i++) h = h + 1 & 255; emu_place[h] = a; emu_from[h] = f->r[31]; emu_calls[h]++; }
#endif
    if (emu_watch && *emu_watch != emu_watched) { emu_watched = *emu_watch; emu_watch_hit(p[3], f->r[31], emu_last[(emu_n - 1) & 31]); }
#ifdef EMUHIST
    { u32 h = (p[3] >> 2) * 2654435761u >> 20; while (emu_hist[h][0] && emu_hist[h][0] != p[3]) h = (h + 1) & 4095; emu_hist[h][0] = p[3]; emu_hist[h][1]++; }
#endif
    emu_last[emu_n & 31] = p[3]; emu_ra[emu_n++ & 31] = f->r[31];
    if (emu_prof && p[3] - 0x100000 < 0x48c000) emu_prof[(p[3] - 0x100000) >> 2]++;
    u32 n = *p++; for (; n; n--, p += 3) if (!one(p[0], p[1], p[2], f, c)) emu_unknown(p[0], p[2]);
    return p;
}
