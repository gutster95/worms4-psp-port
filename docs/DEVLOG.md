# Development log

## 2026-12-30
* Disc analysed, in-place translation chosen, translator and runtime written; menu and levels run in PPSSPP.
* Crash when a crate drops: eight pointers to texts looked like short strings and were not moved. Rule: a word of .data that
  leads exactly to the start of a text is an address.
* PSPLink did not answer: PC and PSP side were from July 2025. Updated both to 4.0.1.
* First start on the real PSP froze it right after SetupThread. Cause: the stack pointer left the thread's own stack. Fixed.
* First run on the PSP: main menu 19 to 26 fps, other menu pages down to 8, level not loaded within 100 s.
* Sampling profiler for the PSP: 37 % of the menu time was spent in the C helper for missing instructions, 17 % in vertex
  conversion.
* Frequent missing instructions are native code now: main menu 29 to 30 fps on the PSP, level loading in PPSSPP 18 -> 11 s.
* More than 99 % of the vertices converted every picture never change (menu up to 41,000, level 49,000 per picture). All sets
  are kept now: about 800 and 1,400 per picture in PPSSPP.
* "Crash" on the PSP: the PSP itself was alive ("No exception occurred"). `usbhostfs_pc` on the PC was out of step, probably
  because a picture written over USB collided with other writes. Pictures are off on the PSP (`noshots.txt`), `psp.sh`
  restarts its own host program, and the program ends between two pictures.
* Swizzled textures with mip levels: slow menu pages 9-12 -> 24-30 fps, GE time 80-110 -> 8-10 ms.
* VU0 arithmetic and split unaligned accesses as native code: calls of the C helper in a level 10,257 -> 179 per picture.
* `seed.txt` fixes the random start values, so that every run shows the same level; all numbers below use it.
* Level on the PSP: 8-10 fps, 100-130 ms per picture, GE only 8-12 ms. The CPU counters say 50.8 % waiting for memory.
* Skinning on the VFPU: `gx_draw` 19 -> 11 % of the samples.
* Stage 3 (hot functions moved together, stub code inline): 466 functions, 392 KB. Memory wait 50.8 -> 48.4 %, instruction
  cache misses 4.10 -> 3.54 per 1000 cycles; the frame rate stays at 8-10 fps. Worth little on its own.
* Culling of skinned sets by their bones' positions: correct pictures, but nothing was ever hidden. Reason not examined;
  taken out again.
* The timing hooks patched `jalr zero` and the call of the instruction helper as well and crashed; both are left alone now.
  `promote.sh` refuses a build whose PPSSPP run did not end cleanly.
* Sprites (`3cf848`) write GE vertices directly; states, lights and matrices are only set when they change; vertices the game
  marks as fixed are compared every 8th picture only: 9.3 -> about 10 fps on the PSP.
* The scripts' update forces a complete Lua garbage collection twice a picture (`lua_setgcthreshold(0)`). Now every 16th
  call does it. Scene graph functions (matrix, view test, bounds, groups) in C: 10 -> 10.5 fps.
* Skinned sets: each different point is computed once (12,086 -> 3,875 per picture in the same scene in PPSSPP).
* `tools/run/ab.sh <addresses>` compares pictures of one build with and without functions rewritten in C.
* After skinning unique points only: 11-12 fps in the fixed scene (9.3 at the start of the day's measurements).
* The logic gets a fixed 40 ms per picture (`3b2490`) and works in 20 ms steps: the PAL original runs at 25 fps, and at 30 fps
  the port ran 20 % too fast. Now the real time is passed (at most 40 ms), checked with the game's clock: 60 pictures at
  30 fps = 2 s. Budget: 40 ms per picture for the original's frame rate, 33.3 ms with 1.67 logic steps for 30 fps. Runs with
  `seed.txt` keep the fixed 40 ms.
