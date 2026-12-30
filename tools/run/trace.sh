#!/bin/bash
# Which pieces of the hot code and of our own code run in some pictures of the level (PPSSPP): build/trace.raw, trace.json,
# trace_hot.json, trace.nm for tools/analysis/icache.py
cd "$(dirname "$0")/../.."; G=emu/ppsspp/memstick/PSP/GAME/W4_boot; O="runtime/boot/*.o runtime/core/*.o runtime/boot/w4boot.elf runtime/boot/w4boot.prx"
trap 'rm -f $G/trace.bin build/stage1/trace.bin $O' EXIT
TRACE=1 bash tools/run/rebuild.sh || exit 1; grep trace: build/stage2.txt; cp build/stage1/trace.bin $G/; cp build/stage1/hot.json build/trace_hot.json; cp build/stage1/trace.json build/trace.json
K=$(cat $G/seconds.txt); echo $(( ${1:-80} - 10 )) > $G/seconds.txt; rm -f $G/trace.raw $O; export TRACEC=1 WSLENV="$WSLENV:TRACEC"; bash tools/run/pic.sh "${1:-80}" > build/pic.txt 2>&1; grep -a "^trace\|crash\|no .*memory" build/boot.log; tail -1 build/boot.log
MSYS_NO_PATHCONV=1 wsl -d GT2PSPDev -- /opt/pspdev/bin/psp-nm -n "/mnt/c${PWD#/c}/runtime/boot/w4boot.elf" > build/trace.nm
mv $G/trace.raw build/trace.raw && ls -la build/trace.raw; unset TRACEC; echo "$K" > $G/seconds.txt
rm -f $G/trace.bin; bash tools/run/rebuild.sh > /dev/null          # the normal code again
