# Worms 4: Mayhem (PS2) for the PSP

A static recompiler that makes a native PSP program of the European PS2 version (PAL, SLES-530.96). The game's own program is translated from the PS2's CPU to the PSP's, and the PS2 hardware around it
(graphics, sound, pads, memory card, disc) is replaced by code written for the PSP. There is no emulator.

**This repository and its downloads contain no game code and no game data.** You need your own disc of the PAL version. The converter makes the PSP folder from it on your computer.

## What you need
* A PSP-2000, PSP-3000 or PSP Go with the custom firmware ARK. Tested only on a PSP-3000 with ARK-5; whether it starts on other firmware is not known, the game uses a function of ARK to get enough memory. If the game says there is not enough memory, set "Use Extra Memory" in the settings of ARK to Auto or Forced and switch plugins off for games.
* The PSP-1000 cannot run it: it has 32 MB of memory and the game needs about 55 MB.
* Up to 0.9 GB on the memory stick (0.6 GB with the videos in one language).
* An image (.iso or .bin) of your own PAL disc.
* A computer with Windows, macOS or Linux and Python 3.9 or newer. Tested on Windows.

## Making the PSP folder
1. Download `w4-psp-converter-….zip` from the [releases](../../releases/latest) and unpack it.
2. Start `convert.bat` (Windows), `convert.command` (macOS) or `./convert.sh` (Linux). A page opens in the browser.
3. Choose the disc image, and the memory stick if the game should be copied there (switch on the USB connection on the PSP first). Press Convert. It takes about a minute, copying not included.
4. On the PSP: Game > Memory Stick > Worms 4: Mayhem.

If you left the memory stick empty, copy the folder `PSP` from `output` onto it. A second run copies only what changed.
The videos need ffmpeg; if there is none, the converter fetches the Python package `imageio-ffmpeg` into its own folder.

Without the page: `python converter/convert.py <image.iso> [--install <memory stick>] [--videos all|none|english,german,...]`

## State
<img src="https://github.com/gutster95/worms4-psp-port/releases/download/v0.1/1-castle.png" width="400" alt="Explosion at a castle">
<img src="https://github.com/gutster95/worms4-psp-port/releases/download/v0.1/7-weapons.png" width="400" alt="Weapon panel">
<img src="https://github.com/gutster95/worms4-psp-port/releases/download/v0.1/3-western.png" width="400" alt="Explosion above a roof">
<img src="https://github.com/gutster95/worms4-psp-port/releases/download/v0.1/8-first-person.png" width="400" alt="Aiming with the bazooka">

The picture is 16:9: more of the map at the sides, the displays at the edges of the screen. Menus and matches with sound and videos work, and the progress is kept as a normal PSP savegame. On ARK-5 the game sets the PSP to 444 MHz. Matches then run at 30 pictures a second most of the time;
large explosions on the heaviest maps drop to 20 to 25 for a few seconds. Loading a map takes about 5 s. Without ARK-5 it stays at 333 MHz and is slower.

Known limits:
* Some surfaces lack their second texture layer.
* Only the PAL version is supported.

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
| L + left / L + right | fuse / bounce (L + right is also capslock when you enter a name) |
| START | pause |

X, circle or START skips a video.

## Files next to EBOOT.PBP
All optional, none is needed to play.
* `fps.txt` (empty): shows the pictures per second at the top right.
* `clock.txt` with a number from `333` to `444`: the clock in MHz, 444 without the file. Use `333` to save battery or if the PSP is not stable. After lowering it, switch the PSP off completely once. Needs ARK-5.
* `log.txt` (empty): writes `results.txt`. Please attach that file when you report an error, and take the `log.txt` away afterwards.

## Building from the repository
The release brings the loader ready built. In a copy of the repository the converter builds it itself with the [pspdev](https://github.com/pspdev/pspdev) toolchain in `/opt/pspdev`,
on Windows inside WSL (name of the distribution in `W4_WSL`). `python tools/run/release.py <version>` makes the zip of the release.
How it works: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). What was tried and measured: [docs/DEVLOG.md](docs/DEVLOG.md).

## Credits
* Made with the help of AI (Claude Code).
* Media Engine library (`third_party/me-core`): mcidclan, MIT.
* Video decoder (`third_party/pl_mpeg`): Dominic Szablewski, MIT, made faster for the PSP.
* Agent skills and measured PSP notes (`.claude/skills`, `third_party/universal-ps2-recompiler`), under their own licence, included there:
  Based on PS2RC by SandstoneDev, https://github.com/SandstoneDev/PS2RC, Community: https://discord.gg/wV8x46ZTDu
* The two menu pictures (`converter/pictures`: title screen and box front) come from the LaunchBox Games Database; the rights are with their owners. Replace them to have your own.

The code of this project is under the [MIT licence](LICENSE). Not affiliated with Team17. Worms is a trademark of its owner.
