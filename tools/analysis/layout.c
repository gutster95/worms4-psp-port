/* layout.c: looks for an order of the hot functions with few instruction cache misses (16 KB, 2 ways, 64-byte lines).
 * layout <in> <out> <seconds> <seed>.  in: two base addresses, number of units, how many of them belong to the first (the game's hot code; the others are our C functions), pieces, trace length;
 * size of each unit; per piece: unit (or -1: fixed), size, place in the unit or address;
 * then the trace (piece numbers).  Units are laid one after the other from the base address in the order found.  out: the order. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef unsigned u32;
static int nu, na, np, nt; static u32 base[2], *trace; static int *unit, *size, *addr, *order, *best, *usize, *off;
static long sim(void) {
    static u32 way[128][2]; memset(way, 0xff, sizeof way); u32 a = base[0];
    static u32 *ustart; if (!ustart) ustart = malloc(4 * (nu + 1)); for (int i = 0; i < nu; i++) { if (i == na) a = base[1]; ustart[order[i]] = a; a += usize[order[i]]; }
    static u32 *l0, *l1; if (!l0) { l0 = malloc(4 * np); l1 = malloc(4 * np); }
    for (int i = 0; i < np; i++) { u32 s = unit[i] < 0 ? (u32)addr[i] : ustart[unit[i]] + off[i]; l0[i] = s >> 6; l1[i] = (s + size[i] - 1) >> 6; }
    long m = 0; for (int i = 0; i < nt; i++) { u32 p = trace[i]; for (u32 l = l0[p]; l <= l1[p]; l++) { u32 *w = way[l & 127]; if (w[0] == l) continue; if (w[1] != l) m++; w[1] = w[0]; w[0] = l; } }
    return m;
}
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); int h[6]; fread(h, 4, 6, f); base[0] = h[0]; base[1] = h[1]; nu = h[2]; na = h[3]; np = h[4]; nt = h[5];
    unit = malloc(4 * np); size = malloc(4 * np); addr = malloc(4 * np); off = calloc(4, np); trace = malloc(4 * nt); order = malloc(4 * nu); best = malloc(4 * nu); usize = calloc(4, nu);
    fread(usize, 4, nu, f); for (int i = 0; i < np; i++) { int q[3]; fread(q, 4, 3, f); unit[i] = q[0]; size[i] = q[1]; addr[i] = off[i] = q[2]; }
    fread(trace, 4, nt, f); fclose(f); srand(atoi(v[4])); for (int i = 0; i < nu; i++) order[i] = i;
    long cur = sim(), first = cur; time_t end = time(0) + atoi(v[3]); long n = 0; double T = cur * 0.0015; int *old = malloc(4 * nu); long bm = cur; memcpy(best, order, 4 * nu);
    while (time(0) < end) {
        memcpy(old, order, 4 * nu); int len = rand() % 4 ? 1 : 1 + rand() % 6, k[8], own = rand() % nu >= na, g0 = own ? na : 0, g = own ? nu - na : na, a = g0 + rand() % (g - len), b = g0 + rand() % (g - len);
        if (rand() % 3 == 0) { b = g0 + rand() % g; a = g0 + rand() % g; int t = order[a]; order[a] = order[b]; order[b] = t; }
        else { memcpy(k, order + a, 4 * len); memmove(order + a, order + a + len, 4 * (g0 + g - a - len)); memmove(order + b + len, order + b, 4 * (g0 + g - b - len)); memcpy(order + b, k, 4 * len); }
        long m = sim(); n++; double left = (double)(end - time(0)) / atoi(v[3]);
        if (m <= cur + T * left * (rand() % 1000) / 1000.0 * (rand() % 3 == 0)) { cur = m; if (m < bm) { bm = m; memcpy(best, order, 4 * nu); } } else memcpy(order, old, 4 * nu);
    }
    printf("%ld %ld tries, %ld -> %ld\n", bm, n, first, bm); f = fopen(v[2], "wb"); fwrite(best, 4, nu, f); fclose(f); return 0;
}
