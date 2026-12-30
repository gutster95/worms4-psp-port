# Architecture

## Translation
The PS2 program (about 4.9 MB of code) is not turned into C. Almost every R5900 instruction exists on the Allegrex, so
`tools/recomp/translate.py` keeps each instruction in its place and moves the whole image by a constant
(0x100000 -> 0x08900000, D = 0x08800000). `relocs.py` decides which data words are addresses.

What does not fit into one slot (64-bit and 128-bit operations, multimedia instructions, unaligned 64-bit access) goes to
stubs at 0x0a800000, written by `stage2.py`. `width.py` proves for every register whether a value can be wider than 32
bits. Upper halves live in a per-thread context (`Ctx`, pointer in word 0 of the k0 area). Frequent operations are written
as native code; rare ones call the C helper `emu_run` through `emu_tramp`, which saves all registers and is slow.

### Stage 3: hot functions together
`tools/recomp/relayout.py` writes the functions listed in `hot.txt` one after the other with their stub code inline
(`hot.bin`, loaded at 0x0aa50000). The old entries jump there and pointers in class and switch tables are changed. Functions
that `hooks.c` names stay where they are. `tools/analysis/hot.py <samples>` makes the list from profiler samples.

`live.py` (liveness of registers, their upper halves and upper 64 bits) lets the replacements in hot code use dead registers and drop
results nobody reads. `layout.json` holds the pieces of code that ran in a trace and the order of the functions; the rest of each function
lies outside of the hot area. `tools/run/layout_all.sh` makes it anew (trace in PPSSPP, `layout.c` searches with a simulation of the
16 KB instruction cache that includes our own C code); do this after larger changes of our code or of `hot.txt`. `NOLIVE=1` and
`NOLAYOUT=1` before `rebuild.sh` leave the steps out. `tests/diff.c` compares only registers that are still read (`live.bin`, written
with `LIVEMASK=1`).

## Memory (PSP-3000, large memory mode)
| Address | Content |
|---|---|
| 0x08400000 | the 4 MB that all PSP programs may lock: the PS2 sound chip's 2 MB, the rest free |
| 0x08804000 | our program (w4boot) |
| 0x08900000 | game image, bss and game heap up to 0x0a7ff000 |
| 0x0a800000 | stubs, helper address in word 0; code of the hooks from +0x1f0000 |
| 0x0aa00000 | PS2 hardware registers as plain memory, played by the thread "hw" |
| behind it | graphics memory: display lists, vertex pools, kept vertices, converted textures |

## Runtime (`runtime/boot`)
* `kernel.c`: PS2 threads and semaphores on PSP threads. The main thread must stay on its own PSP stack: moving sp to the
  top of the PS2 memory, as the game does, froze the real PSP.
* `hooks.c`: replaces whole game functions (`hooks`, light call through `hook_tramp`), jumps straight to C library functions
  (`direct`) and watches a few places (`observers`, `light`). `fast.c`: hot game functions rewritten in C.
* `gfx.c`: replaces the PS2 graphics driver (VU1/GIF) with GE lists. Vertices are converted once and kept; sets the game
  does not call fixed are checked at sample points every picture and completely every 16th picture.
* `me.c`: runs on the Media Engine: reads the records `gfx.c` writes during a picture, leaves out what is not in view, writes the GE commands; between
  records it mixes sound. PPSSPP, `nome.txt`: the main CPU does both. Shapes that follow each other with one matrix are one record (`R_RUN`). Rules: it writes only to its own memory, uncached; it never reads behind a record.
* Sound: the game keeps its own library (Sensaura CODA) as translated code. `sal.c` stands in for the library's driver on the I/O processor: it takes the lists of
  commands (RPC 0x12347), keeps files, buffers and voices, loads banks and stream pieces in a thread and answers with the status the library expects. The
  answer to a list that was not waited for is delivered at the next call of the audio manager (`sal_deliver`); at once, the library would loop for ever.
  `snd.c` decodes and mixes the 48 voices in blocks of 512 frames at 44.1 kHz, on the Media Engine. Left out: reverb, envelopes (the game asks for flat ones), sample queues.
* Files of the disc are opened by name (`d_open` ... in `hooks.c`) instead of through the PS2's CD library.
* `hw.c`: vblank, interrupts. `pad.c`: controls and scripted buttons.

### Measuring
* `timed.txt` (function addresses) and `kids.txt` (pairs start/end: every call these functions make, by target) next to the
  program: log line "times:" once a second with ms and calls per picture. The stop watches themselves cost time.
* `seed.txt` fixes the random start values, `noshots.txt` switches the pictures off.
* `snddump.txt` next to the program: everything played goes to `sound.raw`; `soundraw.py` shows level and gaps, makes a WAV.
* `tools/analysis/`: `samp.py` (samples), `counters.py` (CPU counters), `stubcost.py`, `dis.py <addr>` (original code).

## Tests
`tests/diff.c` interprets the original function and its translation side by side on the PC and compares all registers at
every common instruction plus the memory. `runtime/samp` is a small kernel module that notes the program counter about
1000 times a second on the real PSP.
