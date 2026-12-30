/* Voices of the PS2's sound chip, decoded and mixed by the Media Engine (snd.c). Everything here is shared between the two processors and is
   only touched through the uncached address: the main CPU writes ctl, stream, want; the mixer writes st, done, out. */
#ifndef SND_H
#define SND_H
#include <stdint.h>
#define NV 48
#define NB 48
#define SND_N 512                       /* frames in a block: 11.6 ms at 44.1 kHz */
#define SND_BLOCKS 4
typedef struct { uint32_t gen, on, paused, loop, step, buf, ch, start, loopstart, end; int32_t vl, vr; } VCtl;    /* gen: counts the starts; buf: number + 1 of the stream, 0 a sound in memory; step 16.16 */
typedef struct { uint32_t gen, ended, k, pos; } VSt;                         /* gen: the start this belongs to; k: piece of the stream being played, pos: bytes played */
typedef struct { uint32_t base, half, ilv, total, last, avail; } VStream;    /* two halves of `half` bytes, channels interleaved by ilv; total pieces, last: bytes used of the last one; avail: pieces loaded since the start */
typedef struct { VCtl ctl[NV]; VStream stream[NB]; uint32_t want, pad0[15]; VSt st[NV]; uint32_t done, us, pad1[14]; int16_t out[SND_BLOCKS][SND_N * 2]; } SndShared;
extern SndShared snd_shared;
#define SND ((volatile SndShared *)(0x40000000 | (uint32_t)&snd_shared))
void snd_poll(void);                    /* mixes one block if one is wanted */
void snd_start(void);
extern int snd_quiet;
#endif
