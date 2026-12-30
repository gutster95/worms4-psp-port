# Worms 4: Mayhem (PS2) to PSP

Work in progress: a native PSP port of the PAL PS2 version (SLES-530.96), made by translating the game's own code.
The MIPS R5900 program is translated in place to the PSP's Allegrex CPU; the PS2 kernel, graphics driver, pads and disc
access are replaced by native PSP code.

**This repository contains no game code and no game data.** You need your own disc of the PAL version. There is no
release and no converter yet.

State (2026-12-30): the game starts on a real PSP-3000, the main menu holds 29 to 30 fps there. In the emulator PPSSPP
levels are playable by script (turns, weapons, damage, crates). Not done yet: 30 fps in levels, sound, saving, videos,
the Media Engine, the converter. See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/DEVLOG.md](docs/DEVLOG.md).

Agent skills and measured PSP notes (`.claude/skills`, `third_party/universal-ps2-recompiler`): Based on PS2RC by SandstoneDev,
https://github.com/SandstoneDev/PS2RC, Community: https://discord.gg/wV8x46ZTDu (own licence, included there).
Media Engine library (`third_party/me-core`): mcidclan, MIT.

Not affiliated with Team17. Worms is a trademark of its owner.
