#!/bin/bash
# The order of the hot code anew: layout_all.sh [seconds of search] [notrace]; needed after larger changes of our C code or of hot.txt
cd "$(dirname "$0")/../.."; set -e; P="/mnt/c${PWD#/c}"
[ "$2" = notrace ] || bash tools/run/trace.sh 85
MSYS_NO_PATHCONV=1 timeout 50 wsl -d GT2PSPDev -- bash "$P/tools/run/build.sh" boot > /dev/null
MSYS_NO_PATHCONV=1 wsl -d GT2PSPDev -- /opt/pspdev/bin/psp-nm -n "$P/runtime/boot/w4boot.elf" > build/w4boot.nm
MSYS_NO_PATHCONV=1 wsl -d GT2PSPDev -- bash "$P/tools/run/sections.sh" > build/w4boot.map.txt        # our functions that have a section: name, address, size
python -I tools/analysis/layout_prep.py used; bash tools/run/rebuild.sh; python -I tools/analysis/layout_prep.py in
MSYS_NO_PATHCONV=1 timeout $(( ${1:-40} + 25 )) wsl -d GT2PSPDev -- bash "$P/tools/run/layout.sh" "${1:-40}" build/layout.in build/layout.out
python -I tools/analysis/layout_prep.py out; bash tools/run/rebuild.sh > /dev/null
MSYS_NO_PATHCONV=1 timeout 50 wsl -d GT2PSPDev -- bash "$P/tools/run/build.sh" boot > /dev/null; MSYS_NO_PATHCONV=1 wsl -d GT2PSPDev -- /opt/pspdev/bin/psp-nm -n "$P/runtime/boot/w4boot.elf" > build/w4boot.nm; python -I tools/analysis/icache.py
