#!/bin/bash
# psp_prof.sh <run seconds> <start of sampling after first picture> <sampling seconds> <name>: runs the game on the PSP and samples it
cd "$(dirname "$0")/../.."; echo $1 > build/host/seconds.txt; rm -f build/host/samples.raw
(bash tools/run/psp.sh w4boot $(($1 + 10)) > build/psp_run.txt 2>&1) &
for i in $(seq 1 50); do sleep 1; grep -aq "^fps [1-9]" build/host/results.txt 2>/dev/null && break; done; sleep $2
(cd emu/psplink-4.0.1/pc/psplinkusb-windows; timeout 5 ./pspsh.exe -e "ldstart host0:/w4samp.prx $3" > /dev/null 2>&1); wait
cp build/host/samples.raw build/samples_$4.raw; cp build/host/results.txt build/psp_$4.log; tail -1 build/psp_run.txt | cut -c1-80
MSYS_NO_PATHCONV=1 timeout 20 wsl -d GT2PSPDev -- /opt/pspdev/bin/psp-nm -n "/mnt/c${PWD#/c}/runtime/boot/w4boot.elf" > build/w4boot.nm
grep -a "^fps" build/psp_$4.log | awk '{printf "%s/%s ",$2+0,$4}'; echo; python -I tools/analysis/samp.py build/samples_$4.raw ${5:-40}
