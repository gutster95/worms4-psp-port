/* Work for the Media Engine: a stream of records written by the main CPU, read by me_work() (me.c), which makes GE commands out of it.
   The Media Engine writes its commands uncached, skinned points through its cache into whole lines of 64 bytes; the game's data must never share a cache line with its writes. */
#ifndef ME_H
#define ME_H
#include <stdint.h>
typedef uint32_t me_u32;
typedef struct { float c[4], e[4]; const uint8_t *v; me_u32 n, type, index; } Strip;       /* middle and half size of the box, vertices */
enum { R_NOP, R_START, R_END, R_PROJ, R_HEAD, R_STRIPS, R_DRAW, R_BOXDRAW, R_FORGET, R_LAST, R_RUN, R_SKIN };
typedef struct { float x, y, z, w; me_u32 uv, normal; uint16_t a, b; me_u32 pad; } SkinV;           /* a point with two bones: B * w + A * (1 - w) */
/* first word: kind | length in words << 8
   START out | END | PROJ m[16] | HEAD state list, light list, u, v, scale[3], m[12] | STRIPS first, count
   DRAW v, type, primitive << 16 | n, index | BOXDRAW the same, c[4], e[4] | RUN light list, count, scale[3], m[12], then for each shape: state list, first strip, count of strips
   SKIN out (64-byte aligned), points, number, bones m[16] each
   FORGET: strips or items have changed | LAST: end of the picture */
#define W_START 2
#define W_HEAD 20
#define W_STRIPS 3
#define W_RUN 18
#define W_SKIN 4
#define W_DRAW 5
#define W_BOXDRAW 13
/* most words of GE commands for a record */
#define O_HEAD 21
#define O_PROJ 17
#define O_DRAW 6
#define O_END 1
typedef struct { volatile me_u32 alive, quit, halted, seq, start, end, done, beat, hidden, verts, words, at, saw, pad[3]; } MeShared;   /* only through the uncached address */
typedef struct { me_u32 hidden, verts, words, skinned, skin_bad; float skin_off; } MeResult;     /* the last three: check run only, points compared, points that really differ, largest distance of the others */
void me_work(const me_u32 *p, volatile MeShared *s, me_u32 shift, int engine, MeResult *r);
extern int me_on, me_check;
void me_init(void), me_stop(void), me_begin(const me_u32 *stream), me_publish(const me_u32 *end);
int me_wait(MeResult *r);
#endif
