#!/bin/bash
# Runs the test match on several maps on the PSP and prints the work per picture of each: maps.sh <name> <seconds> <map> ... ("-" = the match's own map)
# Program: build/host/w4map.prx. Logs: build/map_<name>_<map>.txt
cd "$(dirname "$0")/../.."; N="$1" S="$2"; shift 2; OLD=$(cat build/host/seconds.txt)
trap 'rm -f build/host/map.txt; echo "$OLD" > build/host/seconds.txt' EXIT; echo "$S" > build/host/seconds.txt
for m in "$@"; do
  if [ "$m" = - ]; then rm -f build/host/map.txt; else echo -n "$m" > build/host/map.txt; fi
  o="build/map_${N}_$m.txt"; bash tools/run/psp.sh w4map $((S + 20)) > "$o" 2>&1
  echo "$m: $(grep -a '^map: Land.File' "$o" | tail -1 | cut -d' ' -f4) $(grep -a '^map: Land.Theme' "$o" | tail -1 | cut -d' ' -f4)$(grep -aq ^done "$o" || echo ' NOT FINISHED')"; python -I tools/analysis/work.py "$o"
done
