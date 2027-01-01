# Worms 4: Mayhem (PS2) to PSP

Work in progress: a native PSP port of the PAL PS2 version (SLES-530.96), made by translating the game's own code.
The MIPS R5900 program is translated in place to the PSP's Allegrex CPU; the PS2 kernel, graphics driver, pads and disc
access are replaced by native PSP code.

**This repository contains no game code and no game data.** You need your own disc of the PAL version; the converter makes the PSP folder from it.

## State (2026-12-31)
Playable on a real PSP-3000 with ARK-5 at 444 MHz: menus and matches with sound and videos, saving as a PSP savegame, the PSP's on-screen keyboard.
Measured on the two heaviest maps found: 30 pictures a second nearly all the time, 27 to 29 for about three seconds of the largest explosion; a map loads in 6 to 7 s.
Not done: 16:9, the second texture layer. A PSP-1000 has too little memory; at 333 MHz (other firmware) it is slower.

## Buttons
| PSP | in a match |
|---|---|
| stick | move the worm |
| D-pad | aim |
| X / square | fire / jump |
| triangle / circle | change worm / weapons |
| R (hold) | first person |
| **L + stick** | **turn the camera** |
| L + down | camera behind the worm again |
| L + up | distance of the camera |
| L + R (hold R) | view from above; the stick moves over the land, L + stick turns, triangle and square zoom |
| L + left / L + right | fuse / bounce |
| START | pause |

## Making the PSP folder
1. Needed: Python 3 and the [pspdev](https://github.com/pspdev/pspdev) toolchain in `/opt/pspdev`,
   on Windows inside WSL (name of the distribution in `W4_WSL`, default `GT2PSPDev`).
2. Start `convert.bat` (Windows) or `sh convert.sh`: a page opens in the browser. Choose the image of the disc, and the memory stick if it should be copied there.
   Without the page: `python converter/convert.py <image.iso> [--install <memory stick>]`.
3. It checks the disc, translates the program, builds the loader and converts the videos and packs the data without the PS2 drivers
   (0.5 GB and 0.07 to 0.3 GB of videos instead of 1.5 GB), about a minute in all.
   The result is `output/PSP/GAME/W4MPSP`. A second run copies only what changed.

Videos: X, O or START skips one. `--videos german` (or the choice on the page) takes one language only, `none` leaves them out. ffmpeg is needed for them; if there is none, the converter
fetches the Python package `imageio-ffmpeg` into its work folder.

Menu pictures: `ICON0.PNG` (144 x 80) and `PIC1.PNG` (480 x 272) in `converter/pictures` come with the converter (title screen and box
front, from the LaunchBox Games Database; the rights are with their owners). Replace them to have your own. For a report of an error put an empty `log.txt` next to `EBOOT.PBP`: the log is then in `results.txt`.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/DEVLOG.md](docs/DEVLOG.md).

Agent skills and measured PSP notes (`.claude/skills`, `third_party/universal-ps2-recompiler`): Based on PS2RC by SandstoneDev,
https://github.com/SandstoneDev/PS2RC, Community: https://discord.gg/wV8x46ZTDu (own licence, included there).
Media Engine library (`third_party/me-core`): mcidclan, MIT.
Video decoder (`third_party/pl_mpeg`): Dominic Szablewski, MIT, made faster for the PSP.

Not affiliated with Team17. Worms is a trademark of its owner.
