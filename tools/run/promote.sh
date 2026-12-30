#!/bin/bash
# The build that has just passed PPSSPP becomes the one for the PSP (w4run.prx), so later builds cannot disturb a run
cd "$(dirname "$0")/../.."; cp build/host/w4boot.prx build/host/w4run.prx; cp emu/ppsspp/memstick/PSP/GAME/W4_boot/keys.txt build/host/
MSYS_NO_PATHCONV=1 timeout 20 wsl -d GT2PSPDev -- /opt/pspdev/bin/psp-nm -n "/mnt/c${PWD#/c}/runtime/boot/w4boot.elf" > build/w4boot.nm; ls -la build/host/w4run.prx
