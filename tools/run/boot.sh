#!/bin/bash
# Builds the loader, boots the game in PPSSPP for at most ten seconds and shows the log from line $1 on
cd "$(dirname "$0")/../.."; P="/mnt/c${PWD#/c}"
rm -f build/host/w4boot.prx
MSYS_NO_PATHCONV=1 timeout 50 wsl -d GT2PSPDev -- bash "$P/tools/run/build.sh" boot | grep -E "error:|Error |undefined" && { echo "BUILD FAILED"; exit 1; }
[ -f build/host/w4boot.prx ] || { echo "BUILD FAILED"; exit 1; }
timeout $(( ${2:-10} + 12 )) powershell -NoProfile -ExecutionPolicy Bypass -File tools/run/ppsspp.ps1 -Name boot -Timeout "${2:-10}" > build/boot.log
head -1 build/boot.log; wc -l < build/boot.log; cut -c1-200 build/boot.log | grep -vE "SetSYSCALL|\] (90|91|74|75) " | tail -n +"${1:-1}" | head -110
A=$(grep -A1 "Stopping emulation" build/ppsspp.log | grep -oE "^[0-9a-f]{8}" | head -1)
if [ -n "$A" ]; then grep "Bad memory access detected!" build/ppsspp.log | grep -oE "detected! [0-9a-f]+" | head -1; python -I tools/run/where.py "$A"; fi
