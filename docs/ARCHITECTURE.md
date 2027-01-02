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
| 0x08400000 | the 4 MB that all PSP programs may lock (`sceKernelVolatileMemLock`). The PSP's own dialogs (savegames) need them, so they are only lent: kept vertices when memory is short, walk map while loading, profiler, draw log |
| 0x08804000 | our program (w4boot) |
| 0x08900000 | game image, bss and game heap up to 0x0a7ff000 |
| 0x0a800000 | stubs, helper address in word 0; code of the hooks from +0x1f0000 |
| 0x0aa00000 | PS2 hardware registers as plain memory, played by the thread "hw" |
| behind it | graphics memory: display lists, vertex pools, kept vertices, converted textures; the PS2 sound chip's 2 MB |
| video memory (4 MB, PSP-2000 and later) | five pictures of 512 x 272 in 16 bits, the depth buffer, kept vertices (about 1.9 MB), at the end two times 160 KB for the vertices of a picture and 128 KB for figures. Vertices belong here: read from the main memory they make the CPU wait. The Media Engine cannot reach it. |

ARK gives a program 55 MB, or 51 if the PSP has its partition 11 of 4 MB (`core/compat/psp/high_mem.c` of ARK). That changes from start to start and no setting changes it, so the game gets along with
51 MB, and with about 1.5 MB less for plugins. `arena_open` in `gfx.c` takes what there is, up to 17 MB; what is missing is taken from the kept vertices (6.5 MB, 1 MB at least). If they are then full, they get
the volatile 4 MB as a second place (`vol_take`). Before a savegame, the walk map or sleep `vol_give` waits until no picture is being made, forgets the sets that lie there and unlocks; they are made again.
Below `NEED` the firmware did not look at MEMSIZE (24 MB); then the loader starts itself once more through `sctrlKernelLoadExecVSHMs2` (`again.txt` marks it), and if that does not help a message says so.

## Runtime (`runtime/boot`)
* `kernel.c`: PS2 threads and semaphores on PSP threads. The main thread must stay on its own PSP stack: moving sp to the
  top of the PS2 memory, as the game does, froze the real PSP.
* `hooks.c`: replaces whole game functions (`hooks`, light call through `hook_tramp`), jumps straight to C library functions
  (`direct`) and watches a few places (`observers`, `light`). `fast.c`: hot game functions rewritten in C.
* `gfx.c`: replaces the PS2 graphics driver (VU1/GIF) with GE lists. Vertices are converted once and kept; sets the game
  does not call fixed are checked at sample points every picture and completely every 32nd picture. Sets of quads are kept as strips with an index.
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

### Pictures at even distances
A thread (`show_thread` in `gfx.c`) shows one finished picture every second vblank: 30 a second, never more. The game may be two pictures in front of the screen (`ahead`), so a single
long picture (an explosion, a crater) uses up the stock and is not seen. Price: about 66 ms more from a button to the screen. `ahead.txt` with 0: no stock, each picture shown at once, as before.
* Picture k lies in buffer k % 5. After sending it to the GE the game waits until the screen has reached picture k - 3. Each thread waits for its own picture: while loading two threads draw.
* The time a picture stands for (`show_time`, given to the game in `o_time_step`) is what the screen shows, two vblanks, plus the vblanks the screen had to wait, at most 50 ms in one go: the speed of the game does not depend on the pictures a second down to 20.
  Not the time the CPU took: with a stock that is shorter or longer than what is seen. Runs with `seed.txt` always pass 40 ms.
* Before a video starts the stock is shown and the thread stands still (`show_hold`).
* Log: "shown 30, after 2 vblanks 30, 3: 0 ..." once a second. This line says whether the picture is smooth; "work" says how much there was to do.

### Too much work
`gx_over` is set above 30.5 ms of work on average and cleared below 26 ms (`load.txt`: 0 never, 1 always). Then these get fewer turns: particle emitters, displays that change, the light on
the land after an explosion, the computer player's walk map, the shapes of the land around craters. Above 34 ms (`gx_over` 2) craters wait longer still.
Nothing disappears because of the load: land, objects and worms are cover and targets. The land has no lower limit at all, things go below a radius of 2 pixels (`tiny_px`), the parts of a figure
and splinters smaller than a quarter of a worm below 5 (`part_px`). The computer player plans in the time the last picture had left (1 to 7 ms).

In the picture of a cut of the camera no part rests (`look_for_cut`), its notes hold matrices of the old view. The table of strips (`strips`) is only tidied between two pictures (`geo_pack`):
records of the current one point into it.

### The land as a table
`land_pick` / `land_draw` in `gfx.c`: the blocks of the land (700 to 850 in about three lists) are kept as a table with sphere, material and strips, sorted by scale, light and material. The queue of things to draw gets one entry
for each list, the draws come from the table as `R_RUN` records; the Media Engine tests each strip against the view as always. An 8th of the blocks is compared with the game in every picture, all of them when a
crater has made new shapes (`n_surface` sets `land_fresh`). New or changed blocks go the long way (`n_shape`), so does each one every 32nd picture. `geo_pack` makes the table start again. `noland.txt`: off.

### Order of our own functions
Every C function has a section of its own; `own_order.txt` says which come first in the program and in what order (`ordered.ld` is made from it). `layout_all.sh` searches the order of the game's hot code and of these together.
Without it a few lines more in `gx_draw` made every picture 4 ms longer, because other functions then shared places in the instruction cache.

### Triangles close to the camera
The GE only cuts at the near plane. A triangle that after that still has a corner more than 2048 pixels beside the middle is left out as a whole: a wall or a beam right in front of the camera
vanished for some pictures (the PS2 game cut such triangles itself). `cut_draw` and `cut_strip` in `gfx.c` find them and cut them at the near plane and a little outside the view.
Tests from cheap to dear: the sphere of the shape against its longest side (`cut_near`), its box (`cut_box`), groups of corners (`chunks_of`, for sets above 64 corners), corners (VFPU).
The longest side of a kept set is worked out once it stayed the same for some pictures (`kept_edge`). Sky and the open water are not looked at. `nocut.txt`: off.
Builds with `EXTRA`: `-DGUARDLOG` counts in PPSSPP the visible triangles the GE would leave out, `-DCUTLOG` shows what the cutting costs, `-DBURST` writes series of 60 pictures in a row (`burst<n>.raw`).

### 16:9
The game's own cameras get wider (`tools/recomp/patches.py`, 8 numbers in the program), so projection and culling both know the wider picture. More belongs to it:
* The weapon panel, the frame and title of the box that explains a weapon, and the black bars of a scene have their places in the program (`PANEL` in patches.py); the text of that box is in
  `MENUTWKXINGAME.XOM` (`wide_help`), in steps of two units.
* The displays of a match are placed around the centre of a picture of +-320 units; now +-424 are visible. The converter moves 13 named positions in `HUDTWK.XOM` outwards by 103.5 (`wide_displays`).
* gfx.c, `gx_draw`: the shade at the top when the turn changes is as wide as the 4:3 picture; it is stretched to the edges. `gx_sprites`: texts that wait beside the 4:3 picture would show their last pixels; left out.
* gfx.c, `gx_proj`: the menus were drawn to 94% of the width; without land in the picture the camera of texts is stretched by 6%.
`W4_43=1` before a translation gives the old stretched 4:3 picture, for comparisons.

### Buttons
`pad.c`. The PSP has no right stick, L2, R2, L3, R3; L is a shift for them (table in README.md). A direction keeps the meaning it had when it was pressed.
Lines in `keys.txt` that start with `p` are PSP buttons and go through the layout, the others are PS2 buttons.

### Savegames
`save.c` stands in for Sony's memory card library: one card in memory with one file, kept as a PSP savegame through the utility. Its background picture is the PIC1.PNG
of the program's own EBOOT.PBP, read at every save into graphics memory and given back afterwards. Text fields use the game's own on-screen keyboard.

## Tests
`brake.txt` with 120 makes every picture of a match take 120 % longer in PPSSPP, about what the real PSP needs. Good for pacing and load control, not for finding out what is dear on the PSP.

`tests/diff.c` interprets the original function and its translation side by side on the PC and compares all registers at
every common instruction plus the memory. `runtime/samp` is a small kernel module that notes the program counter about
1000 times a second on the real PSP.

## The user's folder (converter)

`PSP/GAME/W4MPSP`: `EBOOT.PBP` (our loader, title, menu pictures), `image.bin`, `stubs.bin`, `hot.bin` (the translated program), `disc/disc.iso` (the data the PSP needs),
`walk/` (answers the game keeps for later matches). The converter identifies the disc by the SHA-256 of its program. Work files lie in `build/converter`, each step is
skipped when nothing it depends on has changed. Test switches are files next to the program; the folder has none of them.

## Videos

`movie.c` stands in for the game's player. The game names a video (`FMV/<LANGUAGE>/<NAME>.pss`), `disc/disc.iso` holds it as `.MPG` (MPEG-1, MP2). If that language is missing, any other is taken; if there is none, the video counts as finished.
The sound is the clock. One thread feeds the sound, one shows pictures at the vertical blank, the game's thread decodes. The game's own sound is silent meanwhile (`movie_on`). The Media Engine has no part in it.
