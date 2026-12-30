# Worms 4: Mayhem (PS2, PAL) -> PSP: disc analysis (2026-12-30)

Goal: native port by static recompilation of the user's own disc. Constant 30 fps, good controls, Media Engine
used from the start, all data repacked for the PSP by a converter on the PC. No game data in the repository.

## Disc
- SLES_530.96, VER 1.01, PAL. ISO SHA-256 5bd97daa5242ad3183cec71178ec93c981b0d5c2ebe2e1f90923adbc22070c3a
- Executable SHA-256 2360bfcec1fa651b435e6753004af40bf46799478f9fff1b3da4529baa6ff8a5
- DATA.ZIP 114 MB (2576 entries, deflate), AUDIO 208 MB (.sab/.sob), FMV 1.18 GB (32 .pss)

## Executable
- .text 4,872,160 bytes, 1.218 M instructions, about 15,500 functions (estimate); no symbol table
- Loaded image + bss: 0x100000..0x9935a4 = about 8.6 MB
- 698 MMI, 435 COP2, 391 LQC2/SQC2 instructions; VU0 code in 30 functions, MMI in 99
- 102,257 LQ/SQ, of which 101,597 are sp-relative (mostly register saves)
- VU1 microcode: six DVP overlays, about 12 KB; needs a native GE renderer
- About 131,000 64-bit ALU instructions: most should be plain moves, to be proven by the recompiler

## Data
- .xom/.xan: 'MOIK' container, type count at 0x18, 64-byte TYPE records from 0x40 (instances +8, name +32)
- .xan: levels (LandFrameStore, DetailEntityStore). .csh: 471 files, 172 MB unpacked, day/evening/night per map;
  meaning not confirmed (probably baked land lighting). .hmp: 127 files of 50,000 bytes, probably height maps
- .tga: 787, nearly all 8-bit palettised, 8..256 px

## Open risks
1. Size of the recompiled code in RAM (code overlays may be needed)
2. Land rebuild after explosions
3. VU1/GS renderer replacement
4. 64-bit register semantics

## Architecture decision: in-place translation instead of C (2026-12-30)
- 128,740 of about 131,000 "64-bit" ALU instructions are register moves; 294 functions do real 64-bit arithmetic
- R5900 code is translated to Allegrex 1:1 in its slot (tools/recomp/translate.py); the image keeps its layout and
  moves by one constant (0x100000 -> 0x08900000). About 97% of the instructions stay in place
- The rest goes to out-of-line code: ldl/sdl struct copies (62% of it), 3-operand mult, 64-bit, quad, MMI, VU0
- Not solved yet: out-of-line code, delay-slot cases, undecided lui (about 3,800), doubtful data pointers, syscalls

## Hardware probe on the PSP-3000 (2026-12-30, runtime/probe)
- 333/166 MHz. The translated image (7,363,036 bytes) loads at 0x08900000 with a matching hash
- Free user memory: 52.8 MB before, 43.8 MB after reserving image + bss (largest block 42.9 MB)

## State of the translator (2026-12-30)
- tools/recomp/stage2.py: about 47,700 instructions handled out of line in 1.9 MB of stubs, 9 sites unsolved
- tools/recomp/width.py: interprocedural data flow for values wider than 32 bits (doubles live in one 64-bit register)
- tests/diff.c (tools/run/diff.sh): interprets original and translation side by side on the PC. The soft-float double
  functions add, sub, mul, div, compare and convert match in all tested cases
- First run of translated game code on the PSP-3000 worked, but with an early faulty build; the corrected build has not
  run on the PSP yet (PSPLink stopped answering after a hung test, the console needs a manual restart)
- Rule: every build runs in the PC tester and in PPSSPP before it goes to the PSP
