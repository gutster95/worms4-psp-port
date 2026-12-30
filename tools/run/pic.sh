#!/bin/bash
# Boots in PPSSPP and collects the renderer's report and pictures: pic.sh [timeout]
cd "$(dirname "$0")/../.."; rm -f build/boot.log build/shots.png; rm -f emu/ppsspp/memstick/PSP/GAME/W4_boot/shot*.raw
bash tools/run/log.sh "${1:-34}" > build/log.out; grep -A12 "BUILD FAILED" build/log.out && exit 1
grep elapsed build/log.out; grep -A24 -E "^graphics|^pictures" build/boot.log | cut -c1-160 | head -14
grep -E "^draw|blend|texture|no memory|crash|detected" build/boot.log | grep -v "^graphics\|^pictures" | sed 's/first.*coords/ coords/;s/scale.*lit/lit/' | sort | uniq -c | sort -rn | head -40; tail -3 build/log.out | cut -c1-300; python -I tools/run/shots.py build/shots.png
