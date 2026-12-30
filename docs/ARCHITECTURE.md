# Architecture

## Translation
The PS2 program (about 4.9 MB of code) is not turned into C. Almost every R5900 instruction exists on the Allegrex, so
`tools/recomp/translate.py` keeps each instruction in its place and moves the whole image by a constant
(0x100000 -> 0x08900000, D = 0x08800000). `relocs.py` decides which data words are addresses.

What does not fit into one slot (64-bit and 128-bit operations, multimedia instructions, unaligned 64-bit access) goes to
stubs at 0x0a800000, written by `stage2.py`. `width.py` proves for every register whether a value can be wider than 32
bits. Upper halves live in a per-thread context (`Ctx`, pointer in word 0 of the k0 area). Frequent operations are written
as native code; rare ones call the C helper `emu_run` through `emu_tramp`, which saves all registers and is slow.

## Memory (PSP-3000, large memory mode)
| Address | Content |
|---|---|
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
* `hw.c`: vblank, interrupts. `pad.c`: controls and scripted buttons.

## Tests
`tests/diff.c` interprets the original function and its translation side by side on the PC and compares all registers at
every common instruction plus the memory. `runtime/samp` is a small kernel module that notes the program counter about
1000 times a second on the real PSP.
