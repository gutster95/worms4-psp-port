#!/bin/bash
# optshots.sh [pictures]: screenshots of the options menu on the real PSP -> build/host/sky*.bmp. Waits for a running game to end by itself:
# a reset while the Media Engine works keeps it from starting the next time (start -6).
cd "$(dirname "$0")/../.." || exit 1; R="$PWD"; H=build/host; N=${1:-14}; P="$R/emu/psplink-4.0.1/pc/psplinkusb-windows"
running() { (cd "$P"; timeout 4 ./pspsh.exe -e modlist) | grep -q "W4Boot"; }
for i in $(seq 1 40); do running || break; sleep 2; done; running && { echo "the game still runs"; exit 1; }
cp $H/keys.txt build/keys_opt.bak; trap 'cp build/keys_opt.bak $H/keys.txt' EXIT; rm -f $H/results.txt $H/sky*.bmp; echo 78 > $H/seconds.txt
(printf '100 8 6\n170 4000 6\n'; for i in 0 1 2 3 4 5 6 7; do echo "$((400+i*24)) 40 6"; done; echo '620 4000 6') > $H/keys.txt
bash tools/run/psp.sh w4run 88 > build/psp_opt.log 2>&1 &
for i in $(seq 1 70); do grep -aqs "buttons 4000 in picture 62" $H/results.txt && break; sleep 1; done; sleep 3
for i in $(seq -w 1 $N); do (cd "$P"; timeout 8 ./pspsh.exe -e "scrshot host0:/sky$i.bmp" > /dev/null 2>&1); done
wait; ls $H/sky*.bmp | wc -l; grep -a "Media Engine: \|^done\|^WATCHDOG" build/psp_opt.log | cut -c1-100
