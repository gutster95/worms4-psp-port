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
* Waiting for the screen was suspected as a hidden cost and ruled out: busy time equals picture time on the PSP.
* A quarter of all time went into instructions only the translation had added, most of it copies of structures with 64 and 128-bit
  registers. `live.py` finds out which registers and upper halves are still read: hot code 375 -> 321 KB (original 235 KB). Little gain
  in fps by itself (memory wait rose from 51 to 55 %), so the instruction cache was next.
* Trace of all code entered in two pictures (PPSSPP) and a cache simulation: 40,000 misses per picture, 15,800 without conflicts for the
  same place in a set. Pieces that never ran moved away, order found by a search: 16,100 simulated. On the PSP about +1 fps.
* The PSP still counted six times the simulated misses. A large part was our hardware thread, awake 4000 times a second (kernel, thread
  switch, VFPU registers). Now 2.5 ms between looks, 250 us only while DMA is going on. Same scenes on the PSP, both steps together:
  515 draws 10-11 -> 13-14 fps, 1190 draws 6-7 -> 8 fps.
* Runs are not repeatable to the picture on the PSP; compare lines with the same number of draws.
* Height field and flying objects against it (`1c6230`, `1c6800`) in C; pictures as before (at most 2 of 31 levels). Not yet timed on the PSP.
* Drawing is about half of the time in the heaviest scene: 19 % building GE lists, 34 % scene tree and the game's render code.
  `tools/analysis/draws.py` (build with `DRAWLOG=1`): of about 411 draws per picture 386 (94 %) are at rest with the same state, only the
  camera moves; they come in runs of 33 on average. Plan: list building on the Media Engine, parts at rest without walking the tree.
* Media Engine: runs our code on the PSP-3000 (`runtime/metest`, `tools/run/me_build.sh`, library in `third_party/me-core`, MIT). Same speed as
  the main CPU (list building 2.47 against 2.52 ms, cache misses 3.08 against 3.14 ms). Both at once cost the main CPU 0 to 10 %.
  It stops cleanly on a quit flag; the watchdog of the test sets it too. No VFPU there and no system calls.
* One ordinary picture on the PSP (about 440 draws, log of all node visits, `DRAWLOG=1`, `tools/analysis/tree.py`): drawing pass 25 to 27 ms
  (about 40 us a shape), visibility 11 to 14 ms, bounding spheres 7 to 8 ms. 447 of 590 shapes use one material and one geometry class.
* `n_shape` (3cabc0): these shapes skip the game's material and geometry functions; the vertices and state found once are kept (`Geo`, `Strip`)
  and looked at again every 8th picture. The planes of the view are made once per matrix. Pictures: at most 4 of 31 levels, 342 pixels.
* The table of kept vertices had been overflowing unnoticed (2048 places, bad hash): sets without a place were converted every picture.
  Now 4096 places, sets out of use for 30 pictures give theirs away, 8 MB for the vertices.
* PSP, same scenes: 515 draws 13-14 -> 16-17 fps, 1135 draws 10 -> 12 fps; 1190 draws still 8-9 fps, there the vertex memory overflows.
* The build scripts ran the old program after a failed build; they stop now.
* Six more functions of the scene tree in C (`42d9f8`, `42dba8`, `42ceb8`, `42c458`, `436f10`, `434750`).
* Kept vertices, second look: the key held pointers a set does not use (normals, colours), with whatever the set before had left there, so
  the same set was converted and kept again and again. Fixed: 22,105 -> 1,249 conversions in a run on the PSP. The memory is now a real
  allocator that takes back sets out of use; vertices without needed alpha take 12 instead of 16 bytes (colours in 16 bits, pictures at
  most 6 of 31 levels off). List building 24 -> 17 % of the time, 1190 draws: worst pictures about 150 -> 110 ms.
* First cut in the picture: nothing below a radius of 4 pixels is drawn, groups included (`tiny_px` in `fast.c`, `tiny.txt` for another
  limit, 0 = off). Less than 0.6 % of the pixels change: far tufts of grass and small parts. PSP, heaviest scene: 11 -> 14 fps, 1190 -> 950 draws, worst
  pictures about 110 -> 80 ms.
* Read for ideas: the skills of github.com/SandstoneDev/universal-ps2-recompiler (two skills and its notes adopted, see CLAUDE.md). Useful measurements: a kept
  GE list with one CALL per mesh instead of the commands every picture, Media Engine for computing rather than moving memory.
* Time of one picture on the PSP with stop watches at a few calls only (`kids.txt` over whole phases; at many calls the watch itself takes
  half of the time). 200 draws: drawing 28-31 ms, logic 19-22 ms; 930 draws: 48-52 and 24-26 ms. Inside the drawing part at 290 draws:
  visibility (`436ba0`) 10.2 ms, drawing pass (`3cc4d8`) 9-11 ms, spheres (`42e180`) 4.4 ms, animation (`3f0430`, 44 of them) about 5 ms, `3cba10` 3 ms.
* `473dd0` walked a map from its first entry for each of its 145 entries. Now it goes on where it ended (compared with the original walk in
  20,000 calls: no difference). Its share fell from 1.9 to 0.4 %, but the frame rate did not change: instruction cache misses rose with the
  new places of the code (2.47 -> 2.68 per 1000 cycles).
* New search for the order of the code (`layout_all.sh 60`), overdue after the many C functions: 31,100 -> 14,700 simulated misses per picture, on
  the PSP 2.68 -> 2.39 per 1000 cycles. 1 to 1.5 fps more everywhere: 200 draws 18-20 -> 19-22 fps, 910 draws 13-14 -> 14-15 fps. The trace build had
  no memory left for its table; it uses less for vertices now.
* Resting parts of the scene (`n_bounds`): the game computes all bounding spheres again every picture. A child whose subtree came out the same 8
  times is looked at every 4th picture only, one that changes slowly every 2nd (`norest.txt`: off). First try was wrong: checked by picture
  number instead of by age, a parent was computed from children that were not due, and twice as many objects were queued (115,000 instead of 64,000).
  Now the queue is the same; the gain on the PSP is only about 0.3 fps. Insertion into the queue (`4339b8`) in C.
* Game logic at 200 draws, 22 ms: the scheduler `58c3f0` 15 ms, of that the camera `145110` 6 to 9 ms, of that 28 rays through the landscape
  (`1df4f0`), 3 to 7 ms: 7 rays, 4 times a picture, nearly the same ones. `n_ray`: a camera ray that was free in this picture and has moved
  less than 4 units counts as free, hits are always computed (`rays.txt`: all rays). 16,600 of 26,200 rays saved. PSP: 200 draws 19-22 -> 20-23 fps, 910
  draws about 0.5 fps more. The camera turns a few pixels differently; weapons and worms use all rays as before.
* Media Engine, reach (`runtime/metest`, PSP-3000, large memory): it reads, writes and runs code everywhere between 0x08910000 and 0x0bc00000, tested
  every 4 MB. The limit at 0x09000000 in the adopted notes does not apply to the start code used here. So it can work on the game's own
  data and run translated code, as long as that uses no VFPU and no system calls. Aim: drawing (28-31 ms at 200 draws) beside the logic (19-22 ms).
* Media Engine in the game (`me.c`, `me.h`): the main CPU writes no GE commands during a picture any more, only records (state, matrix, vertices, box);
  the Media Engine leaves out what is not in view and writes the commands, uncached, into its own memory. States and lights are lists of their own, made once a
  picture and called. PPSSPP and `nome.txt`: the main CPU runs the same code. `mecheck.txt`: every 16th picture both do it and compare.
  Two mistakes only the PSP shows: the code read two words behind a short record; when the next line had not been sent yet, its old content stayed in the
  Media Engine's cache and it waited for ever. Now 3,365 pictures without a fault, waiting 9 us a picture. Compared: 15 of 190 pictures
  differ, the eight logged ones in the last bit of one matrix value (rounding). It is halted before the program ends; standby is locked while it runs.
* What it gains so far: nothing (11-17 fps in the heavy scene with and without it). This part was too small a share of the main CPU's work.
* New search for the order of the code after that: 27,000 -> 14,000 simulated misses per picture, on the PSP 2.54 -> 2.24 per 1000 cycles. Back to the speed before
  (200 draws 20-23 fps, over 900 draws 12-17); with and without the Media Engine still the same. Next: whole passes of the drawing on it.
* Sound. The game's library runs as translated code; its driver on the I/O processor is replaced by `sal.c`, the sound chip by `snd.c` on the Media Engine
  (see ARCHITECTURE.md). Found on the way: the answers must not come at once (the library waited in a loop for time to pass), and a new thread does not know the
  folder of the program, so files are opened by the game's thread. Checked: a piece of music decoded on the PC is found again in the recording from
  PPSSPP, both channels at the same place (correlation 0.7 to 0.9, the other channel is mixed in). PSP: 7,697 blocks (89 s) mixed by the Media Engine,
  84 pieces of streams loaded, none too late. Heard so far: music, surroundings, banks loaded; effects of weapons and speech not tested by hand yet.
* Sound output through the SRC channel: the usual channels are mixed once more in the kernel. Kernel share 9.5 -> 3.2 %.
* Picture switches: two within one vblank left the buffer on screen that the GE got next (tearing). Now at most one per vblank, as in the other ports.
  It happened in 195 of 1,650 switches in PPSSPP, in 8 of 3,067 on the PSP. `novsync.txt`: only count.
* Lights (3cba10): the scene has 145, each at the end of a chain of matrices, all worked out in every picture; about 30 are ever asked for. Now worked out
  when asked for: 30,450 -> 2,406 in the test run.
* Runs (3cbeb0, `R_RUN`): the game's finished list of a picture is walked in C; shapes that follow each other with one matrix go to the Media Engine as one
  record, three words each. 234,313 shapes in 62,986 runs in a PSP run. `norun.txt`: off.
* Numbers of double precision: the PS2 library's software routines replaced by those of the PSP compiler. Compared with 4,000 random pairs each (DBLTEST): add,
  subtract, compare, to and from integers the same; multiply 16 and divide 5 differences, those looked at in the last bit of denormal numbers. The two conversions from
  and to single precision are not in that test.
* What the last three gain on the PSP: nothing measurable. Over 900 draws 13.2 fps before, 13.2 after; 200 draws 20.5 and 20.5. Same build with and without runs:
  13.0 and 13.0. The time is spread over hundreds of functions and 59 % of it is waiting for memory; single passes are too small a share.
* Known fault: small black dots and cracks in the sky of the menu.
* Overclocked for one run, with the user's consent: 444 MHz through ARK-5 (`runtime/oc`, started by hand).
  Counted 439.5 instead of 331 million cycles a second. Over 900 draws 13.2 -> 20.0 fps, 300-600 draws 15.9 -> 22.0, 200 draws 20.5 -> 28.2; GE 21.2 -> 14.5 ms.
  98 s without a fault, sound without gaps. More than the clock alone (1.33) explains. Two guesses, not checked: work done per second and not per
  picture weighs less, or the bus runs below 166 MHz in the normal state. To check: clock registers during a normal run after a restart.
  ARK goes back to 333 MHz only with a restart: do not measure before that.
* 444 MHz is the default now (the user's decision): `clock_up()` in main.c asks ARK for it; other firmwares stay at 333. All measurements from here on at 444.
* Started from 222 MHz the game sets 444 itself: 439.7 million cycles a second counted, 160 s without a fault, no gap in the sound. (ARK reports 453, one step too many.)
* Second cut in the picture: nothing below a radius of 10 pixels instead of 4 (`tiny_px`). Heavy scene on the PSP 19-23 -> 25-26 fps, 900 -> 500-700 draws. Seen to be gone in
  the pictures: grass and a small green object far away. Open: the second may be a mine or a crate; what matters for the game must stay visible.
* Darker triangles flashing in the sky (seen by the user in the options menu, PSP only): the dome (radius 9545) and the clouds before it (9499, 9407 ...) fall on the same step of
  the 16 bit depth, so pieces of the dome hid the clouds. The dome does not write its depth any more (`DOME` in gfx.c). 14 screenshots before and after with
  `tools/run/optshots.sh`: shards in most of them before, none after. PPSSPP never showed it. Still there: single black pixels in the seams of the dome.
* PS (HOME) button: exit callback, the game ends between two pictures and halts the Media Engine first. Tested with `EXTRA=-DHOMETEST=20` (calls the callback by itself); after such a
  build touch main.c, make does not see that EXTRA changed.
* Media Engine `start -6`: seen twice, both times after the game before had been cut off by a reset while the Media Engine worked. The run after that starts it again. Let runs end by themselves.
* `tools/run/phases.sh <name> [functions] [kids]`: stop watches on the PSP as a table by load (light, middle, heavy). At 444 MHz, heavy, 38.8 ms a picture: game logic (`3bbe98`)
  14.4 (scheduler `58c3f0` 9.3, of that the camera `145110` 4.1 in 4 calls), drawing pass 9.8, visibility 7.2, figures `3f0430` 2.7 (43 of them), spheres 2.4.
* The scheduler keeps its tasks in a sorted list: time, then the class name (300 `strcmp` a picture), then number; every task is searched for and put in again each step. Next to rewrite.
* Figures (`n_figure`): the idea that every figure is posed twice a picture (two logic steps) was wrong, 43 of 59,694 calls. But of 42 figures in the test match only 8 are worms;
  those not in view are posed every 4th picture: 10,924 of 48,385 left out, heavy 40.3 -> 39.8 ms (one run each, with watches). No change in the test pictures but the known ones.

## Fewer runs instead of faster functions (444 MHz, scripted match, PSP)

* Scheduler of the game logic (58c3f0) in C: 9.4 -> 8.2 ms in the heavy scene. Only about 22 tasks run in a picture, the tasks themselves are what costs.
* `tasks.txt` times each task by its function. The most expensive one is the camera (2d36d8): it calls 145110 twice in every step of 20 ms,
  each time for 0.02 s, so four times in a picture. Now once for 0.04 s. Logic 14.5 -> 13.5 ms (heavy), 19.0 -> 17.6 (start of the match), 13.9 -> 12.2 (light).
  The camera stands a few pixels elsewhere while it moves.
* Tried and taken back: the landscape (1ebd30, 975 pieces) in C with groups of 8. A third of the tests, but no gain (heavy 1.19 -> 1.36 ms, light 0.81 -> 0.45).
  The 4 ms seen before were mostly the time measurement of 975 calls. Rule: never judge a function while its frequent callees are timed too;
  compare the same build with `slow.txt`.

## Displays that do not change are not computed again (436ba0, 42e180)

* `nohud.txt` (number of a picture) leaves the displays out from there on: drawing 10.8 -> 7.3 ms, visibility 7.4 -> 4.9, animation 2.9 -> 1.9. The displays are 45 of the
  61 parts of a picture. About 20 of the 43 animated figures belong to them, too.
* Counted what they put into the lists of things to draw (`parts:` in the log): most give the same shapes with the same matrices for seconds, up to a third of the pictures differ.
* So the entries of a part are noted after a visit. After three equal visits the part rests: visited in every 4th picture, its entries are made from the notes in between; its spheres
  and its animation rest too. A change ends the rest at once. Before notes are used, the tables of functions of shapes, geometry and materials are compared (freed ones differ).
  Only in a match (part 4, the landscape, is there). What can be seen: a display starts to move up to 3 pictures (0.1 s) later.
* PSP, whole picture: heavy 39.9 -> 33.4 ms, start of the match 42.9 -> 39.3, light 34.5 -> 34.0. Pictures in PPSSPP: equal but for rounding (at most 2 of 31).
* 3e8578 (3 ms, unexplained before) is the animation of all figures (3f0430).

## Single long pictures, and how much a picture really is (444 MHz, scripted match, PSP)

* The log names every picture over 45 ms with the time it ended (`LONG`), `tools/analysis/spikes.py` joins these with the samples of `psp_prof.sh`.
* Large meshes (over 500 vertices) that changed once were converted in each of the next 200 pictures; the ground after an explosion has 8,132. Now 12 pictures.
* The computer player: one step of its planning held a complete search for a way, up to 186 ms in one picture. The steps now run on a thread of their own that hands
  back after 3 ms (`n_plan`, `n_search` in fast.c); test runs with a fixed seed count 12 nodes instead, so they stay the same. The search (101fe8) is C; 10,000 finds in a row
  equal to the original's (`EXTRA=-DPLANCHECK`). It thinks about 180 pictures longer in the test match. Starting a new plan lets the old step end first.
* malloc and free take a semaphore each: up to 2,400 pairs in a picture with an explosion, each through the instruction helper and the kernel. Semaphores now only go to
  the kernel when somebody has to wait (`kernel.c`). malloc read its whole list of gaps every time, it stops at an exact fit or after 24 more (`best_fit`).
  Explosions 85-100 ms -> 54-80.
* `work` in the log: the time of a picture without waiting for the screen, `tools/analysis/work.py` makes a table of it. Use this and not the fps: those hardly move near 30.
* What the displays cost, left out by `nohud.txt`: 31.6 -> 22.5 ms on average. All the scenery below 60 pixels: 1.7 ms only.
* Limits for small things by part of the picture: scenery 16 pixels (distant wheels, small boards go), mines and crates stay at 10. 16 for everything also took the portraits
  and a green barrel away.
* Particles have no sphere, so all of them were drawn: 40 % of 48 sets a picture were outside the view. They are left out for three pictures at a time.
* Meshes marked as fixed by the game are looked at every 16th picture instead of every 8th.
* Displays at rest: writing their finished records again in 3 of 4 pictures gained 0.7 ms, but parts of the displays went missing or showed a wrong texture as soon as malloc
  handed out other addresses. The reason was not found; taken out again. The same for moving displays gained nothing.
* Together (still with the display records) 31.6 -> 28.2 ms of work a picture on average; 394 -> 163 of 1,190 pictures over 33 ms. Left: the first two seconds, three seconds after an explosion, single pictures of 50-95 ms.
* Nodes with a matrix (4343c8) are multiplied by the VFPU and entered directly, their class is asked for once: with this and the bounded malloc, and without the display
  records, 25.9 ms on average, 102 pictures over 33 ms.
* A run of 230 s with another seed (`seed.txt` 777, still with the display records and the old nodes) is much heavier: 35.2 ms on average, 3,738 of 5,289 pictures over 33 ms,
  up to 690 draws. The usual test match is too light to judge by; measure both.
* Skinning on the Media Engine (`R_SKIN`, `skin_points` in me.c): the main CPU only copies the bones into the record. Heavy match (seed 777, same build, 74 s): 35.3 -> 32.7 ms of
  work on average, 999 -> 356 pictures over 33 ms; the usual match 25.0 ms, 77 over 33. The main CPU still waits only 20 us a picture for the Media Engine.
  `mecheck.txt` now computes the points on the main CPU too: of 364,020 none differs, the others are off by 0.0003 units at most. The two processors round the last bit differently,
  which is also why single words of commands "differ". `noskin.txt`: the main CPU does the skinning.
* Tried and taken back: figures less than 45 pixels in radius posed every 2nd picture only. 32.7 -> 30.6 ms in the heavy match, but far worms lost parts or were not drawn at all, so part
  of that gain is false. Not caused by the resting spheres (`norest.txt` changes nothing); something of a figure in view seems to be reset every picture and only restored by the pose.
  The visible worm in `shot1` to `shot3` (far left, on the wagon) shows it: enlarge it after every change to figures, `shotdiff.py` reports under 200 pixels only.
* Phases of the heavy match (ms a picture, with watches): logic 6.5, of that the camera 3.4 (rays against objects, 1e5690); visibility 6.1; drawing pass 7.0; figures 3.2; spheres 2.4.

## Other maps

* `map.txt` names the level of the test match (`WXD.Level.Current`, such as `Multi.StormTheCastle`), `tools/run/maps.sh` runs several maps one after the other on the PSP. The usual
  match (seed 1234) was RiverBoatHarbour, one of the light ones. Work per picture, first 25 to 30 s of a match: TinCanWally 25.0 ms, CrateEscape 25.5, DinerMight 25.9, WindyWizard 26.4,
  CarpetCapers 27.2, Saboteurs 28.0, BridgeThieves 28.8, HighNoon 29.8, ChuteToVictory 30.9, DesertOasis 31.2, TurkishDelights 32.5, ValleyOfDinoWorms 33.8, LandWormsForgot 33.9, StormTheCastle 41.2.
* StormTheCastle converted 11,700 vertices in every picture: 52 sets of quads, marked as fixed by the game, but quads were never kept. Now they are (490 left): 41.2 -> 38.3 ms.
* Flying objects and rays against a piece of the land (1e4700, 1e5690, both with 1e3ec8) in C, `flight`, `straight` and `point_in` in fast.c. `EXTRA=-DCOLCHECK` runs original and C
  one after the other and compares all they write: 540,000 calls on the PSP and in PPSSPP, none differs. 38.3 -> 37.7 ms.
* 1f0f90 compares every piece of the land with every other one while a level loads (which pieces shade each other), twice. Now in C (`n_shade`), in one round and with the balls side by side:
  967 -> 103 ms in PPSSPP on StormTheCastle, tables equal byte for byte (`EXTRA=-DSHADECHECK`). PSP: longest picture while loading 12.0 -> 10.0 s.
* Particle emitters (22ec10, 55 a picture on StormTheCastle) whose particles are outside the view get a turn every 4th picture only (`n_emitter`): 3.1 -> 2.6 ms for the function itself. The whole
  picture does not show it (37.7 and 37.9 ms, one run each): other random numbers, so other worms. Phases there, over 550 draws, 37 ms: logic 18.5 (scheduler 7.2, of that the camera 3.4; emitters 2.6),
  drawing 7.8, visibility 4.6, spheres 2.2, figures 2.0.
* All 31 maps on the PSP (seed 1234, first 25 to 30 s of the match; ms of work per picture, share over 33 ms): NoRoomForError 22.5/3 %, WormwigsBigRigJig 22.9/3 %, CrateEscape 24.2/4 %, GibbonTake 24.6/8 %, TinCanWally 24.6/6 %, TraitorousWaters 25.0/7 %, WindyWizard 25.0/6 %, DinerMight 25.1/8 %, DoomCanyon 25.3/10 %, ThisGameDoesDragon 25.4/7 %, CarpetCapers 25.9/8 %, DestructAndServe 26.0/6 %, FastFoodDino 26.0/8 %, RiverBoatHarbour 26.0/8 %, GhostHill 26.3/13 %, Saboteurs 26.6/10 %, BridgeThieves 28.0/17 %, Escape 28.0/10 %, NiceToSiege 28.0/10 %, HighNoon 28.1/11 %, MineAllMine 28.8/21 %, RobInTheHood 29.1/31 %, DesertOasis 29.3/16 %, ChuteToVictory 29.5/18 %, ValleyOfDinoWorms 29.7/29 %, Hold 30.1/34 %, JoustAboutIt 30.3/21 %, TurkishDelights 31.8/46 %, LandWormsForgot 32.5/32 %, ReSubmission 34.2/65 %, StormTheCastle 37.3/68 %. Still single pictures of 60 to 100 ms everywhere.
* Loading, profiled on the PSP (StormTheCastle, 10.0 s after `n_shade`): 1.7 s go into the computer player's map of where a worm can stand (117650: nine rays down for each of 8,304 cells).
  The answers are now kept in `walk/<sum over the land>.bin` next to the program (`n_cell`, `n_fill`; with `slow.txt` = `walk` left out). Every entry holds its question; from the first misfit on
  everything is computed. `EXTRA=-DWALKCHECK`, PSP, two seeds: 8,304 cells, 0 different. Read again: 47 ms. Longest picture while loading 12.0 -> 10.0 -> 8.8 s; the first time on a map it is 1.7 s longer.
  Left: reading files (through PSPLink here, the memory stick will differ), creating the objects, 1a18e8/19a738 (many instructions through the C helper), 119a70.
* Since the emitter change the menu uses up other random numbers: seed 1234 now picks WormwigsBigRigJig instead of RiverBoatHarbour. For comparisons name the map (`map.txt`), or put 22ec10 into `slow.txt`:
  then the old reference pictures come out again.
* Profiles need the symbols of the very program that ran: `build/w4boot.nm` is written by `promote.sh`, not by a plain copy.

## Savegames
* The game's nine functions of Sony's card library are replaced by `runtime/boot/save.c` (`slow.txt` with `nocard`: no card, as before): one card in slot 1 with the game's one file (always 128 KB), kept in memory.
  The first question about the card loads the PSP savegame `W4MPSP000SAVE0`, closing the written file saves it, through the PSP's own utility in its automatic modes. The game's menus (Options, Save Game /
  Load Game) stay as they are; "Save Successful" only comes after the PSP has written it. The parameter block goes without the later firmware's fields (known from the GT2 port: 80110388 otherwise).
* The PSP's dialogs need the volatile 4 MB at 08400000. The sound's 2 MB lay there: the utility then stays at "starting" for ever. The sound memory is now a block of its own, the graphics memory went from 18
  to 17 MB for it (0.57 MB stay free on the heaviest maps). The volatile memory now serves the walk map while loading and the profiler `samp`.
* PSP: loaded 130 to 260 ms, saved the first time 950 ms, over an old one 460 ms, no gap in the sound; loaded again after a restart. Heaviest maps with it: StormTheCastle 36.3 ms, ReSubmission 34.7 ms.
* Open: the menus still speak of memory cards and slots, slot 2 is always empty; the savegame has to be loaded by hand after the start, as on the PS2.

## The PSP's keyboard for text fields

The game opens its own on-screen keyboard for names and numbers (functions 351528 to 354898). `osk.c` patches two calls in it: when its window is ready the PSP's keyboard utility comes up
between two pictures, with the last picture behind it and the old name filled in; afterwards the game sees circle (take the text) or triangle (leave it) and goes its own way. Limits are the
game's: number of characters, width in its font, largest number, only characters that are on its own keyboard. `nokeyboard.txt` brings the PS2 keyboard back. The dialog's states are those
of the other utilities (2 = visible), not the ones named in `psputility_osk.h`. Tested in PPSSPP (a worm renamed); on the PSP and leaving with cancel still to be tested.

The sampling profiler must not write to the volatile memory at 0x08400000 without the lock: the PSP froze. It allocates 24 s of samples again.

## Displays that flickered, places without contents, the land's loop

* **Flicker on heavy maps** (radar, wind, timer, names, grass; each thing visible in one of four pictures): the notes of a display's entries were
  taken only when the free place in the *first* block of the visitor's records had moved. When that block is full the game chains another one behind
  it, the first one stands still, and "nothing was added" was noted for a display that had added something. Light maps never fill the first block.
  Entries are counted now (`n_queued`). `entry_new` also looks for room along the chain itself instead of calling the original.
* **300 empty places**: Multi.StormTheCastle has a list of 300 groups with a place and no children. They cost 605 visits in the view and 217 in the
  spheres in every picture. A group with an empty list of children is left out exactly (`empty_group`, `noempty.txt` = off): 0.7 ms a picture
  in PPSSPP (16.4 -> 15.7 ms).
* **The land** (`n_land`, 1ebd30): about 925 blocks a picture, half of them in view; the test is done in one loop with the matrix fetched once: 0.68 -> 0.59 ms (PPSSPP).
* Camera: the two steps of a picture are joined into one (`cam2.txt` = every step). Load control: above 30.5 ms of work on average the emitters and the
  changing displays get a turn every second picture, until the work is below 26 ms (`load.txt` 0 never, 1 always).
* `make DRAWLOG=1` keeps its log in the 4 MB of volatile memory, taken only in a match (the dialog of the savegames needs it).
* **Not measured on the PSP yet:** all of this; the PSP has to be restarted first.

## Quads, explosions, pictures at even distances (2026-12-31, all in PPSSPP, StormTheCastle)

The PSP hung and could not be reached, so nothing here is measured on it yet.

* **Quads** (3ccf10) go the short way to the Media Engine too, kept as strips with an index: 15.2 -> 14.7 ms a picture (`noquads.txt`).
* **Cutting an explosion out of the land** (1dfab8, 1f0768): the original asks for each cell of a cube of 7 x 7 x 7 whether it is solid and works out where it lies. Now all cells of a cube
  near the explosion are found at its first cell and rows, layers and cubes without any are left; the original still decides about each cell. 7.5-11.7 -> 1.3-2.2 ms.
  Corner masks (1e2cf0, 1e2ed8) in C, by columns. `EXTRA=-DCARVECHECK`: every corner equal, no cell cut out that was not foreseen.
* **Even distances**: until now a picture was shown as soon as it was done, 25 to 60 a second. Now one every second vblank from a stock of two (ARCHITECTURE.md). With `brake.txt` 120
  (work 25 to 45 ms) nearly all single long pictures disappear from the screen.
  Found on the way: the first version stood still while loading. Two threads draw there, and the more important one took every free place while the other waited; everyone now waits for his own
  picture. Waiting for a vblank in `hw.c` could take two of them; it takes one now.
* **What an explosion leaves behind** is spread out: light on the land (2.0 ms a picture), the computer player's map (1.2), crater shapes (up to 11 ms, now every 2nd picture, under load every
  4th). Worst second of the test match with the brake: 45.2 -> 35.6 ms of work. Visible: craters and their shadows take up to about a second longer to get their final shape, mostly behind the smoke.
* The computer player had 3 ms for its plan in every picture, also when there was no time left. Now 1 to 7 ms, what the last picture did not use.
* Game with real time (no `seed.txt`), brake 120, 29 s of a match on the heaviest map: 2 pictures of about 870 came one vblank late. Game clock: 10,010 ms in 10,009 ms.
* A function named in `hooks.c` with a leading zero (0x01c8c60) is moved to the hot area by the next translation, and a hook at its old place never runs. Only good for functions that are not hot.
* Left: the first second after loading (many vertices converted for the first time), 219c38 (oil drum, 6-20 ms once), 3b7860 (messages, 7-12 ms when a weapon is fired or a crate falls).

### Loading a map (PPSSPP, StormTheCastle, 3.97 -> 3.79 s of CPU time in the long picture)
* The computer player's jump tables (119a70): for every step of time it took a root and a division for each cell. Now the distances are kept and only cells in the ring of the step are
  looked at (`n_jump_step`): 174 -> 35 ms, both tables equal (`EXTRA=-DJUMPCHECK`, with `-DOLDJUMPS` the original). They do not depend on the map.
* The points of the land's surface (1a18e8) in C (`n_surface`): meshes 1121 -> 1077 ms only; 750 pieces with 69,439 points equal (`EXTRA=-DMESHCHECK`). Not worth going on this way: the rest is
  spread over the cells (1a0d08) and the building of strips (2659f8, 266b28, 267900).
* What is left, in ms: meshes 1078, lights and textures of the pieces (1e0e10) 186, light on the land (1c8c60) 215, worms (2a6458) 130, 3b7898 136, finding templates by name (3b1890) about 100.
  The next real step would be to keep finished meshes in a file, as with the walk map.
* Last check with brake 120 and `seed.txt`, about 18 s of a match after the first second: StormTheCastle 12 late pictures, all around the explosions; ReSubmission 5, four of them in the second second.
  The first second after loading has 7 to 8 late ones on both.

## The same on the PSP (444 MHz, StormTheCastle unless said otherwise)

* The day's changes, worst second of the scripted match: 63 -> 45 ms of work. A plateau stayed: 11 s of a wide view with 676 draws at 36.3 ms, 23 of 28 pictures on time.
* Split up there: game logic 17.4 ms (scheduler 7.6, else many small parts), drawing pass 9.6, visibility 5.5. No single large thing left, so fewer things are drawn when there is too much work:
  the limit for tiny objects grows slowly to twice its size (`tiny_grow`). 676 -> 574 draws, 36.3 -> about 31 ms, nearly all pictures of the plateau on time. Seen: small plants and stones far away are missing.
* Speed of the game: it passes the time the pictures are shown, not a fixed step. Measured without `seed.txt` at 27.6 pictures a second: 10,873 ms of game time in 10,879 ms. The cap was
  40 ms a picture (slower below 25 a second), now 50 (20 a second). After that every 100 pictures of the match within 20 ms of real time.
* Left: the big explosion (two seconds at 38-40 ms, 25 to 27 pictures a second) and the first second after loading.

## Explosions and loading, on the PSP (444 MHz)

* `gx_over` has a second level above 34 ms: crater pieces every 6th picture instead of 4th, and the limit for tiny scenery grows faster and to 2.4 times. It is also set for the first pictures after loading.
* Withdrawn: the grown limit for world objects as well (up to three times). It gave 36 / 35 ms in the two worst seconds of the explosion and 31 ms on the plateau, but crates, the worms' hats and
  battlements vanished. The better figures of the section above rest on it. Without: explosion 44 / 42 ms (23 to 24 pictures a second), plateau about 35 ms (28 to 29).
* Holes in land and sky for a single picture (found with `brake.txt` 150): the table of strips was full and was refilled from the start in the middle of a picture, while records of the same picture still
  pointed at it. Now it is tidied before the next picture (`geo_pack`), and what is in use stays. Checked on the very same run: the hole is gone.
* Arrows and labels stood in the old place for one to three pictures after a cut of the camera, because their parts rested. Nobody rests in the picture of a cut.
* 6 KB more in our program's own data cost 0.55 s of loading on the PSP (StormTheCastle: 7.42 and 7.45 s against 6.90 s): where data lies matters. The table of `geo_pack` is in graphics memory.
* Loading is another picture on the PSP than in PPSSPP: meshes of the land 2.2 s, reads of the sound library 1.1 s, light and textures 0.6 s, creating objects 0.6 s, light on the land 0.3 s.
* The sound library reads 16 to 64 bytes at a time, and each file is looked for in the directory of the image, sector by sector. Every such read took milliseconds. Now 32 KB are read at once and two
  such blocks kept (`read_part`): 1.09 -> 0.20 s. They lie in the graphics memory: our program itself has no room to grow (96 KB more: "no memory" at the start).
* Strips of the land's triangles (264ee0, 265238, 265408, 2649e8, 264520) in C: meshes 2.18 -> 1.95 s; craters use the same code. Compared with `EXTRA=-DSTRIPCHECK`: 1490 checks equal, after that the
  same pieces come in another order (the nearest crater first), each with as many points and places.
* The loading screen (thread 3d25b8) drew each of its four pictures four times; now once. Only 0.1 to 0.2 s, its pictures are cheap.
* Together: StormTheCastle 7.87 -> 6.90 s, ReSubmission 7.42 -> 6.34 s (best builds in between: 6.55 and 6.08 s; the difference is where code and data lie).
* Tried in vain: `kids.txt` on 3bbb58, 1eeac8, 1ed9d8 and 3b9d40 at once stops the PSP while loading (twice; PPSSPP does not). Without stop watches five loads in a row went well.
* Next for loading: cells (1a12a8) 0.54 s, 197058 0.24 s, 1ed9d8 0.54 s.

## The graphics chip slowed the CPU down: vertices in the video memory (PSP, 444 MHz, StormTheCastle)

* In heavy scenes every function took longer, not a single one. Test: the chip gets an empty list (`EXTRA=-DNOGE`): explosion 42 -> 34 ms, plateau 34.8 -> 28.8 ms of work, with more draws.
  With hardly any pixels (`EXTRA=-DNOPIX`, scissor of one pixel) it stayed slow: so it is the vertices, 100,000 to 135,000 a picture (`EXTRA=-DVERTLOG`: more than half of them the land), not textures or pixels.
* The PSP-2000 and later have 4 MB of video memory, 2 of them hidden: `sceGeEdramSetSize(4 MB)`, through the kernel library because the user version fails (8002013a).
  2.3 MB are free behind the pictures. Kept vertices lie there first (`place_vram`), sets seen again later move there (`move_up`): plateau 31 ms, explosion 37.5.
* Vertices of particles and sprites are written there directly (`VPOOL`). The Media Engine cannot reach the video memory (other memory lies at that address on its side; it stopped, and the sound with it).
  Figures stay in the main memory and the graphics chip fetches them in one copy at the start of its list (`VSKIN`, 128 KB at most).
* Points of a cell of the land (19a738, 1a0550) and the columns of cells (1a0d08) in C, 24 KB of code less: 69,439 points with coordinates, normals, weights equal (`MESHCHECK`, now over everything a point has).
  Loading 6.90 -> 6.38 s, explosion 44.2 -> 42.3 ms.
* All together: plateau 35 -> 27 to 28 ms (28 -> 30 pictures a second), three worst seconds of the explosion 44 -> 35 ms (23 -> 28 to 29), time of the graphics chip 17 -> 10.5 ms. ReSubmission: 30 all the time, worst second 31.4 ms.
  Nothing is left out for it. Seen on pictures from the PSP itself (`scrshot` of PSPLink; writing pictures from the game over USB stops the connection).

## Converter

* `converter/convert.py` (all steps, also from the command line) and `converter/server.py` with `converter/web/index.html` (page in the browser, only reachable from this computer).
  36 s from the image to the folder; `image.bin`, `stubs.bin`, `hot.bin` are the same bytes as from `full.sh`.
* The data is a small ISO of 98 files: no videos (1.2 GB, not played), no PS2 drivers; each file starts at a multiple of 32 KB. All files and all 2576 entries of DATA.ZIP compared with the disc: equal.
  The places of the files are now looked up in the image (`disc_places`) instead of being fixed.
* DATA.ZIP without compression: the game hangs on stored entries (its reader always calls inflate), so they are deflate streams of plain blocks.
  Loading of StormTheCastle 6.39 -> 6.17 s, start 8.65 -> 8.31 s, one run each and over USB; not yet measured from the memory stick.
* Without `seconds.txt` the program is no test run any more: no watchdog, no log, no pictures. Before, it ended after 5 s.
* Order of the hot code searched again: 21,000 -> 14,200 misses of the instruction cache per picture in the model.

## Videos

* On the disc: MPEG-2, 640 x 480 or 512, 25 pictures a second, PCM at 48 kHz (SShd/SSbd in the private stream), 1.2 GB for five languages. All are made for 4:3 with subtitles in the picture, so they are not cut to 16:9.
  `converter/movies.py` takes them apart, ffmpeg makes MPEG-1 of 368 x 272 with MP2 sound at 44.1 kHz: 32 videos in 13 s, 336 MB.
* The PSP's own decoder needs the Media Engine with Sony's program on it, and ours runs there. So `movie.c` decodes on the main CPU with pl_mpeg. It replaces the game's player at its eight functions (2d56c8 to 2d5b70)
  and plays the whole video between two pictures, like the on-screen keyboard. Memory: 1.5 MB from the game's own heap, where its player took 3.6 (the PSP's heap has 0.4 MB left).
* Measured on the PSP (40 ms a picture allowed), JURASSIC, the dearest one: at first decoding 22.4 + colours 9.9 + sound 5.9 ms, 271 of 1282 pictures not shown.
  After the changes to pl_mpeg (32 bits at a time from the stream, four points at a time for motion, empty columns and rows in the IDCT, the sound's window summed in a register): decoding 15.8, sound 4.7 ms, 0 of 1285 not shown.
  The output is the same to the bit: 6982 pictures and 10699 pieces of sound of five videos compared on the PC.
* Writing the picture through the cache made the colours slower (9.9 -> 23.4 ms): the cache first reads the video memory. Rows are made in the cache and sent with `sv.q` past it.
* Two finished pictures in stock and a thread that shows them when the sound gets there. Test runs leave the videos out, except with `movies.txt`.
* `-O3` for `movie.o` made the program too large for the room below the game's image (790 KB in all; 759 fit): "no memory 800200d9" at the start.
* Seen on the PSP: the three logos at the start, story mode -> MEETPROF -> skipped -> book -> mission. The heaviest maps are as fast as before.

## Objects came and went (31 December)

* Played by hand: things popped in and out, so nobody could judge whether something stood in front of an enemy. The reason was our own limit for small things: 10 pixels of radius, 16 to 38 for part 4 under load.
  A log of what fell under it: part 4 holds nothing but the blocks of the land (up to 50 a picture), part 8 mines (radius 6 to 8), crates and the bodies of worms (20). So it was never "small scenery".
* Now fixed limits that do not depend on the load: land none, things 2 pixels, parts of figures and splinters below radius 4.6: 5 pixels. `tiny.txt`: "things parts". `tinypart.txt` is gone (there `4 0` meant "10", not "off",
  which made the land look free at first).
* Price on the PSP: up to 250 draws more, 3 to 8 ms. Each block of the land went the whole way (view, queue, shape, record). As a table (ARCHITECTURE, "The land as a table") that costs 2 to 4 ms less.
* Work per second, ms, before / now. StormTheCastle: quiet 26 to 28 / 26 to 30, the three worst seconds of the explosion 34 to 36 / 39 to 41 (one run 44). ReSubmission: worst seconds 32 / 34 to 38 (one run 40).
  Two runs of the same program differ by about 2 ms. So large explosions on the heaviest maps are at 25 to 27 pictures a second for some seconds, instead of 28 to 29: the price for seeing everything.
* Tried without gain: moving the limbs of far figures in every 2nd picture only.
* What an explosion consists of now (drawing, ms): skinned figures 1.7, particles 1.5, shapes the game does not call fixed 1.0, 74 sets of lights 0.8.
* `psp.sh` goes back to `host0:/` first: after playing from another folder PSPLink stayed there and did not find the program.

## Things vanished right in front of the camera, and the camera could not be turned (1 January)

* Seen by hand and in the menu's demo: beams, walls and rocks came and went when the camera was close. Series of 60 pictures in a row from the PSP (`-DBURST`) showed it, a count in PPSSPP (`-DGUARDLOG`) the reason:
  the GE drops a triangle with a corner more than 2048 pixels beside the middle. In one picture ten triangles were missing that cover 107,000 of 130,560 pixels.
* Now such triangles are cut by us (ARCHITECTURE, "Triangles close to the camera"). Count after that: none in the matches on StormTheCastle and ReSubmission, one picture right after loading on RiverBoatHarbour.
* Price: at first 15 ms a picture (every corner of large sets read from the video memory), now about 0.7 ms on StormTheCastle and 1 to 2 ms in the explosions of ReSubmission.
  What made the difference: longest side of a set known in advance, boxes for groups of corners, the sky left out, the sphere of a shape asked first.
* The table of resting parts (128 KB) moved from the program to the graphics memory: with the new code the program was too large to start ("no memory 800200d9").
* Camera: until now the PSP version had no right stick, L2, R2, L3, R3, so the camera could not be turned at all. L is a shift for them now. Tried on the PSP with scripted buttons: turning, view from above with moving,
  distance, behind the worm.

## Start, loading and leaving (1 January, PSP over USB, 444 MHz)

| longest picture | before | now |
|---|---|---|
| start of the game | 8.3 s | 4.2 to 4.6 s |
| map of the menu's demo | 6.5 s | 5.5 s |
| StormTheCastle / ReSubmission | 6.2 / - s | 4.9 / 4.4 s |
| leaving a match | 3.4 s | 1.9 s |

* Found with samples of the pauses. `build/host/disc` held the packed DATA.ZIP beside the image and the test runs read that; now they use the converter's image like a player.
* Questions asked again and again, now answered once: the class that owns an attribute (4c59a8), a class by its name (5a03b0), a resource by its name (3e8d60: 15,771 searches took 399,347 steps, at most 1047 for one),
  the classes below a class (4c1990, 4c2238: each time a walk through the list of all classes; 0.9 s of the start). The last two against the original in PPSSPP (`-DCLASSCHECK`): 1281 calls equal.
* Files: the converter puts each file of DATA.ZIP down as 5 bytes and then the data in one piece. `n_zread` reads that straight to where it belongs: no zlib, two copies less, one read instead of two or three
  (`d_read`), whole buffers past the buffer (`n_bread`). All 2576 files compared with the disc: equal. Packed data still works, the old way.
* `madd` with three registers went to the C helper (300,000 calls for a map in 1972bc, 267980, 266bb0): now `madd` and `mflo`. `diffcmp.sh`: 929 functions, none worse. `-DEMUHIST` lists the places that ask the helper.
* The loading screen showed 10 pictures a second because it waited for 6 vblanks between two; now 30, price 0.1 to 0.2 s.
* Half of the time is waiting for memory. Order of the code searched again, now with our 135 C functions in the search: 21,200 -> 12,300 misses of the instruction cache per picture in the model.
  PSP, quiet end of the run: StormTheCastle 33 to 34 -> 31 to 32 ms, ReSubmission 34 to 35 -> 32 to 34 ms. The worst second of the explosions stays at 44 to 47 ms (21 to 23 pictures a second):
  nothing stands out there any more, it is everything together (shapes of the crater, figures, particles, light).
* Flashes, first reason: about every 5 to 10 seconds one single picture had land, sky and water in wrong colours. `-DFLASHLOG` compares every picture with the one before and the one after it (60 x 34
  points, on the PSP) and logs what happened to textures and strips around it: every `geo_pack` was such a picture. The blocks of the land are picked before the picture begins, `geo_pack` moves the strips at its
  beginning, and the table of the land noticed it only with the next picture. Now it follows at once (`land_moved`). Demo of 150 s: 10 flashes -> 0 with 14 times `geo_pack`. Starting the table again is gone as well.
* Flashes, second reason, and the worse one: on ReSubmission whole groups of the land (roof, crane, ground) were missing in single pictures, 14 of them in a run. Same draws, same vertices, but the wrong scale: a run of
  blocks took its scale from the place of its first shape in the table `geos`, and with 900 shapes in 1024 places that place often belonged to another shape by then. Now it is a copy (`run_scale`). The test whether a
  block needs cutting also used the longest side of the first block of the run; now its own (`run_edge`). Table: 2048 places, 8 to look at; `geo_pack` is hardly needed any more, a third fewer shapes go the long way.
  Found by leaving out one part after the other in PPSSPP, which shows the same pictures. Now 0 wrong pictures on StormTheCastle, RiverBoatHarbour, TurkishDelights, Saboteurs (PPSSPP), the demo and ReSubmission (PSP);
  what is still reported there is the camera flying through a beam or a tractor. Speed unchanged.

## 1 Jan 2027: started from the memory stick
* The converted game did not start from the PSP's menu (`no graphics memory 800200d9`); all earlier runs came through PSPLink. Measured on the PSP-3000 with ARK-5: 51 MB free after a start from the menu, 55 MB after
  a start by another program. The loader needs the 4 MB, so it now starts itself once more if they are missing (`enough_memory`); if they are still missing it says so on the screen. The converter was not at fault.
* First round from the stick: 14 to 19 fps for long stretches (RiverBoatHarbour). The reason was the log switched on for the diagnosis: each picture over the limit wrote a line, closing the file for each, which made
  the next picture late as well (about 300 such lines). Quiet stretches of the same round: 28 to 30 fps. Now only the first 250 lines are closed one by one, the rest is collected and written every 2 s by a thread of low priority.
* Second round, with the cheap log (ThisGameDoesDragon, two matches): 28 to 32 pictures in every second of play, 20 to 33 ms of work.
* The mark of the second start is a file now: the second argument never showed up in the PSP's log, and without a mark a PSP with too little memory would restart for ever. The next logs of the PSP show a first start with enough memory
  (55.9 MB), so the second start with this mark has not been seen there yet.
* `real_mhz` measures the clock with a loop of known length, because ARK reports only what it was asked for. Its first version (3 instructions a round) said 263 at 444: the branch costs more than one cycle there. Now
  512 instructions in a row; PPSSPP says 332 at 333. On the PSP, game started from the
  menu: 437 to 438 MHz in all measurements, ARK reports 453. So the 444 are in effect.
* Checked by the user on the PSP: videos with sound, savegame in the PSP's menu, controls.
* The PSP's keyboard for text fields is out again (`osk.c`): the user prefers the game's own. Tested in PPSSPP: a worm renamed with it. Its "L1" (capslock) is L + right in our layout.
* The savegame has a background picture now, the one of the program (`background` in save.c). PPSSPP: written with the save, identical to the converter's picture, the save loads again. `-DSAVETEST` saves right after
  loading. An older savegame gets the picture with the next save.

## 1 Jan 2027: release v0.1
* The loader for users is built with `-DRELEASE`: 37 places that read a test switch (`test_open`, switches.h) know none any more. Left are `log.txt`, `clock.txt` and `fps.txt`; the counter is off unless asked for.
* The zip (`tools/run/release.py`) holds the converter, the translator and the ready loader, 25 files, 0.6 MB. Unpacked elsewhere and run without WSL, pspdev and ffmpeg in the path: done in 35 s with the videos of one
  language; image.bin, stubs.bin and hot.bin equal to those of the working copy. Tested on Windows only.
* `nofps.txt` was not found in PPSSPP: a thread of the game has no current folder there. The counter's file is opened with its whole path now.
* 16:9 instead of 4:3 stretched (see ARCHITECTURE). On the PSP, same seed and program, 444 MHz, fps of the seconds of play after the start:
  StormTheCastle 4:3 worst 22, 16:9 worst 21 (another run 23), about 1 to 3 ms more work in the heavy seconds; ReSubmission 4:3 worst 22, 16:9 worst 24 and 23, no clear difference.
* The converter did not notice changes of a few bytes in `disc.iso` when it put the folder together (it compares samples of large files). The image now starts with a hash of what it was made from.
* Looked at in PPSSPP: matches on six maps, menus, dialogs, pause menu, weapon panel, first person, view from above, the tutorial's scene with subtitles. Not seen yet: the briefing box of a mission. On the PSP: StormTheCastle and ReSubmission.

## 1 Jan 2027: after the 16:9 picture (PSP, 444 MHz, scripted match, seconds 13 to 31, work per picture)
* StormTheCastle 34.4 -> 32.0 ms on average, worst second 43 -> 40; ReSubmission 34.0 -> 30.7 ms, worst second 46 -> 41. Two runs of the same build differ by up to 1 ms.
* Order of the code searched again (`layout_all.sh 90`, trace on StormTheCastle): 20,300 -> 12,500 simulated misses a picture; the largest part on ReSubmission (34.0 -> 31.4).
* Collision: of about 100 rays and 100 flights a picture against a piece of the land, 9 and 7 of 10 miss its box. Found out before the walls are sorted (`ray_misses`, `path_misses`): 33.5 -> 32.4 and 31.4 -> 30.7 ms.
  `COLCHECK` on the PSP: 100,000 calls, none differs from the original.
* Figures no longer get a box: it was made of the points at rest and they are not cut. Boxes of particles by the vector unit. Edge lengths of new sets are spread over the first pictures (`edge_due`). Each below the noise.
* Looked at and left: `EXTRA=-DMEMLOG` (with `nome.txt`) shows that over 90 % of the vertices already come from the video memory; running code outside the hot area is 6 % in 335 functions.
* An explosion costs 13 ms more than a calm scene, spread over about 60 places with 0.6 ms at most. Fewer particles do not help:
  with none drawn at all StormTheCastle takes 32.6 ms against 32.0 (noise), so the effects stay as they are.
* Profiles need `build/w4boot.nm` of the same build. With an old one the names are wrong: a function shown with 5 % took 0.8 %.
* Never translate while `layout_all.sh` runs: it builds a tracing version in the same folders.

## 2 Jan 2027: "not enough memory" although ARK is set up correctly
* Reported by players and seen on our own PSP-3000: 50,524 KB free after the second start, 53,222 wanted. Starting once more (1 Jan) was luck: ARK's source shows that a program gets 51 MB instead of 55 whenever
  partition 11 exists. Now the game needs 48,828 KB and no second start (see ARCHITECTURE, memory).
* `lowmem.txt` 3 leaves exactly the memory of that PSP, 4 takes 1.3 MB more. PPSSPP: StormTheCastle and ReSubmission play with both, no `FLASH`.
* `EXTRA=-DVOLTEST`: every 3 s another thread takes the volatile memory and fills it with rubbish for 0.3 s. Five times in a match, 26 to 236 sets forgotten, waited 17 ms at most, no `FLASH`, pictures in order.
* On the PSP-3000, started from the memory stick: 51,735,040 bytes free at the first start (the case of the message) and the game runs.
* PSP, scripted match, work per picture with 51 MB against 55: StormTheCastle 33.3 / 33.1 ms, ReSubmission 31.5 / 31.6 ms, worst second 42 / 42 and 44 / 43. No set without a place.
* PSP, `lowmem.txt` 4 and `-DVOLTEST`, which also saves the game every 12 s: saved three times during the match (0.5 to 1.1 s each, result 0), volatile memory given back in between, match goes on, sound without gaps.
* Not tested: sleep during a match.

## 2 Jan 2027: no sound effects
* Reported by the user: no sound after the first shot, music back for a moment in the next turn, effects always missing. All effects kept in the sound memory (weapons, explosions, clicks of
  the menu) were missing since the sound went in; only streams (music, speech, some effects) were heard. Line above, "effects of weapons not tested by hand yet", was the open end.
* Cause: the library takes a bank as loaded when its buffer, reported as active before, is missing from the list of active buffers (4a1458 sets the state to 0, 4a21e0 calls back). `sal.c` kept it
  in the list for ever with a flag in the upper bits of the mode, which the library cuts off. Now a loaded bank is reported once and then left out.
* Commands 9 and 10 (a voice that plays sounds one after the other) came up for the first time and are done too; the game puts in one sound at a time so far.
* PPSSPP, same shots: command 7 (play from memory) 0 -> 64 times, 10 35 times, up to 40 voices at an explosion instead of 3, 25 samples clipped in the loudest second.
  No command left that changes what is heard in this run. On the PSP: effects heard by the user. Measured over USB with the same shots: up to 42 voices, never more than
  11.8 ms between two blocks of 11.6 ms, no piece of a stream too late, 23 to 31 fps in the match.
* False trails: the log on the memory stick, 444 MHz, the additional 4 MB. Test runs started from the memory stick hung the PSP, most likely in the automatic screenshots (`shot1.raw`
  stayed empty, the runs ended at about the time of it): always put `noshots.txt` beside a test run on the stick.
