#!/bin/bash
# phases.sh <name> [timed: addresses] [kids: "start end" pairs]: where a picture's time goes on the real PSP, in milliseconds and calls per picture, as a
# table by load. timed = these functions with all they call; kids = every call made inside these functions, sorted by the function called. Watches cost
# about 1-2 us a call: only functions with few calls. Uses build/host/w4run.prx (promote.sh) and the scripted match. Result: build/phases_<name>.txt
cd "$(dirname "$0")/../.." || exit 1; H=build/host; P=emu/psplink-4.0.1/pc/psplinkusb-windows
for i in $(seq 1 40); do (cd $P; timeout 4 ./pspsh.exe -e modlist) | grep -q W4Boot || break; sleep 2; done
trap 'rm -f $H/timed.txt $H/kids.txt' EXIT; printf '%s' "${2:-2d1bf8 3bbe98 58c3f0 145110 436ba0 3cc4d8 42e180 3e4878}" > $H/timed.txt; [ -n "$3" ] && printf '%s' "$3" > $H/kids.txt
echo 84 > $H/seconds.txt; rm -f $H/results.txt; bash tools/run/psp.sh w4run 95 > build/phases_$1.log 2>&1
python -I tools/analysis/phases.py build/phases_$1.log | tee build/phases_$1.txt
