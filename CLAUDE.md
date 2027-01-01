# CLAUDE.md
Worms 4: Mayhem (PS2 PAL, SLES-530.96) -> PSP by in-place binary translation (R5900 -> Allegrex). Sibling ports by the
same author: GT2, NFS3 (PS1 recompilation), NFS Porsche. Repo: github.com/gutster95/worms4-psp-port.

## Rules
* Code, comments, docs and commits in English; talk German with the user.
* Never commit game data or anything made from it: `ISO/`, `disc/`, `build/`, `emu/` are ignored. No game scripts,
  textures, screenshots or disassembly listings either. Only exception (the user's decision): the two menu pictures in `converter/pictures`. Check `git status` before every commit.
* The real PSP is the truth. PPSSPP hides bugs (foreign stack pointers, caches) and is far too fast.
* The PSP runs at 444 MHz (the user's decision, through ARK-5, set by the game at the start; `clock.txt`: other MHz). ARK keeps it until the PSP is restarted, so
  `clock.txt` with 333 only works after a restart. Compare only runs with the same clock (first line of `psp_prof.sh`).
* Order for every change: PC comparison (`diffcmp.sh`) -> PPSSPP -> real PSP. Always with the watchdog (`seconds.txt`).
* Optimisations are measured on the two heaviest maps only (now `Multi.StormTheCastle` and `Multi.ReSubmission`), never on all of them: the user's wish, it costs too much time.
* Measure first, then optimise; judge by the worst frame (33.3 ms). Keep docs/DEVLOG.md and docs/ARCHITECTURE.md current.
* The FPS counter looks like in the other ports: small white number, top right. Do not restyle it.
* No absolute user paths, e-mail addresses or other private details in committed files.

## Goals of the user
Constant 30 fps on the real PSP and good controls first, with the Media Engine used for offloading. The port need not be 1:1: graphics may be reduced
where that measurably gains time (say what visibly goes away). Never cut land, objects or worms, and nothing may pop in or out under load: the player needs them to judge a shot. Then (text fields keep the game's own on-screen keyboard, the user's decision): sound, saves as
real PSP savegames (savedata utility), short loading times, all data repacked
for the PSP by a converter on the PC, 16:9.

## Commands (Git Bash on Windows, from the project root)
* `bash tools/run/full.sh`: translate again (stage 1 + 2, about 26 s) -> `build/stage1/image.bin`, `stubs.bin`, copied to `build/host`
* `bash tools/run/pic.sh 62`: build the loader, run in PPSSPP, collect log (`build/boot.log`) and pictures (`build/shots.png`)
* `bash tools/run/psp.sh w4boot 75`: run on the PSP through PSPLink; log in `build/host/results.txt`
* `bash tools/run/psp_prof.sh <run s> <start s> <sampling s> <name>`: the same with the sampling profiler (`runtime/samp`);
  evaluate again with `python -I tools/analysis/samp.py build/samples_<name>.raw 40 <from s> <to s>`
* `bash tools/run/phases.sh <name> ["functions"] ["start end" pairs]`: ms and calls per picture of the phases on the PSP, as a table
* `bash tools/run/diffcmp.sh`: original against translation on the PC for the functions in `build/funcs.txt`; compares the
  image in `build/before` with the new one and lists what got worse. About 270 of 929 differ in both because the test
  feeds garbage pointers.
* `bash tools/run/layout_all.sh 60`: trace, search for the best order of the hot code and of our C functions (`runtime/boot/own_order.txt`), translate again (after larger changes)
* `bash tools/run/ab.sh image`: pictures of the translation in `build/before` against the one in `build/stage1`
* `python converter/convert.py <iso> [--install <stick>]` or `convert.bat` (page): the user's PSP folder `output/PSP/GAME/W4MPSP`; loader built by `tools/run/build_release.sh` (`-DRELEASE`: no test switches, `switches.h`; the counter only with `fps.txt`)
* `python tools/run/release.py <version>`: the zip for the GitHub release, loader ready built -> `build/release`. Texts of the release and the Reddit post: `docs/release`
* Inside WSL (`GT2PSPDev`, toolchain `/opt/pspdev`): `tools/run/ranges.sh <hex start>:<hex length>` prints original code

`seed.txt` picks the match: 1234 a light one, 777 a heavy one; judge by both, with `python -I tools/analysis/work.py <log>` (work per picture without waiting).
`map.txt` names another map for it (`Multi.StormTheCastle` is the heaviest known); `tools/run/maps.sh <name> <seconds> <map> ...` measures several on the PSP (`build/host/w4map.prx`). `seconds.txt` (run time of the watchdog; without it the game is played: no end, no log unless `log.txt` lies there) and `keys.txt` (scripted buttons: picture, button mask, length) lie next to the
program: `build/host` for the PSP, `emu/ppsspp/memstick/PSP/GAME/W4_boot` for PPSSPP. On the memory stick `log.txt` gives a log in
`results.txt` (first 250 lines written at once, the rest every 2 s; "real clock" is measured, the "cpu 333 MHz" line is not evidence); remove it after the diagnosis. `lowmem.txt` (1: first start, 2: always) fakes too little memory,
`next.txt` names the program a test run starts at its end. PSPLink hides the small memory of a start from the PSP's menu. `nofps.txt` hides the FPS counter,
`tiny.txt` ("2 5") sets the radius in pixels below which things and parts of figures are not drawn (0 = original), `EXTRA=-DWHY WSLENV=EXTRA` before a build logs why
vertices are converted. `-DFLASHLOG`: reports every picture that differs from the one before and the one after it (`FLASH` lines, `flash<n>.raw`); run it after every change of the land, the strips or the tables in gfx.c. Before/after switches (empty files): `nome.txt` no Media Engine, `noskin.txt` skinning on the main CPU, `mecheck.txt` main CPU checks it, `norun.txt`, `nolights.txt`, `norest.txt`, `novsync.txt`, `noquads.txt`, `noempty.txt`, `noland.txt`, `nocut.txt`, `cam2.txt`, `ahead.txt` (0: no stock of pictures), `load.txt` (0/1); `brake.txt` (120: PPSSPP about as slow as the PSP; look at the log's "shown" lines); `snddump.txt` records the sound. `movies.txt` plays the videos in a test run too (empty: all; `FMV/GERMAN/JURASSIC.MPG`: this one for every other; `-MEET 150`: only those with MEET in the name, skipped after 150 pictures). `slow.txt` leaves out the functions rewritten in C (empty: all, else the addresses; `ab.sh` uses it to compare pictures).

## PSPLink
Version 4.0.1 on both sides. Start `usbhostfs_pc` WITHOUT `-n` (daemon mode dies silently on Windows); `psp.sh` does this.
A frozen PSP (no answer to `pspsh -e ver`) has to be restarted by the user.

## Adopted skills
`.claude/skills/ps2rc-psp-porting` and `psp-performance` (from universal-ps2-recompiler, the user's wish): measured rules for the GE, Media Engine, caches,
sound, disc and pacing; their `knowledge/` notes are in `third_party/universal-ps2-recompiler`. Read the topic's file before such work. What they
say about the PS2RC engine, game packs and its translator does not apply here. Our own measurements on the PSP win over theirs.
Keep licence, notice and the credit in README.md.
