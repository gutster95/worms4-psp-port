# Title

Worms 4: Mayhem (PS2) runs natively on the PSP: static recompiler, 16:9, own disc required

# Body

Worms 4: Mayhem now runs on the PSP as a native port of the PS2 version, with sound, videos and saves. It's a static recompiler: the converter takes the PS2 program from your own disc and translates it to PSP code on your PC. What ends up on the memory stick is a normal PSP program that runs directly on the hardware, without an emulator.

The PS2's graphics, sound, memory card and disc access are replaced by new code for the PSP. The Media Engine, the PSP's second CPU, animates the worms and mixes the sound. The picture is real 16:9, so you see more of the map at the sides, and the displays moved out to the screen edges.

On a PSP-3000 with ARK-5 the game sets the clock to 444 MHz and runs at 30 fps most of the time. Big explosions on the heaviest maps pull it down to 20 to 25 fps for a few seconds. Loading a map takes about 5 seconds.

**Requirements**

- PSP-2000, PSP-3000 or PSP Go with custom firmware. ARK-5 is recommended, because without the 444 MHz it's slower
- your own disc of the PAL version (SLES-530.96) as .iso or .bin, other versions don't work
- up to 0.9 GB on the memory stick, 0.6 GB with the videos in one language
- a PC with Python 3.9 or newer (tested on Windows, macOS and Linux should work)

**Why there's no PSP-1000 support**

The PSP-1000 has 32 MB of RAM, the later models have 64 MB. The game needs about 55 MB while it runs: the PS2 itself had 32 MB, and the translated code, the graphics buffers and the sound memory come on top of that. It can't fit, so please don't wait for a 1000 version.

**How to**

1. Download the zip from the releases page and unpack it: https://github.com/gutster95/worms4-psp-port/releases/latest
2. Start convert.bat (Windows), convert.command (macOS) or convert.sh (Linux). A page opens in your browser.
3. Pick your disc image. If the PSP is connected over USB, pick its memory stick too.
4. Press Convert. It takes about a minute plus the time for copying.
5. Start it on the PSP under Game > Memory Stick.

No game files are included in the download.

**Controls**

| PSP | in a match |
|---|---|
| analog stick | move |
| D-pad | aim |
| X | fire |
| square | jump |
| triangle | change worm |
| circle | weapons |
| R (hold) | first person |
| L + stick | turn the camera |
| L + down | camera behind the worm |
| L + up | camera distance |
| L + R (hold R) | view from above |
| L + left | fuse |
| L + right | bounce |
| START | pause |

**Known issues**

- fps drops during big explosions, see above
- some surfaces lack their second texture layer
- I've only tested it on a PSP-3000 and haven't played through all the story missions. If you have a 2000 or a Go, tell me if it starts

If something breaks, open an issue on GitHub. A photo of the screen helps a lot.

We made this with the help of AI (Claude Code). Thanks to mcidclan for me-core, which makes the Media Engine usable, to Dominic Szablewski for pl_mpeg, and to SandstoneDev for the PSP notes from PS2RC (https://github.com/SandstoneDev/PS2RC).

This is a fan project and has nothing to do with Team17. Worms is their trademark.
