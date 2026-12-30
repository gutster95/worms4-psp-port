#!/bin/bash
# Inside WSL: compares functions, then prints original code ranges given as start:length
cd "$(dirname "$0")/../.."; F=(); R=(); for a in "$@"; do case $a in *:*) R+=("$a");; *) F+=("$a");; esac; done
bash tools/run/diff.sh "${F[@]}" | grep -v "calls equal" | head -30
for a in "${R[@]}"; do echo "-- $a"; bash tools/run/dis.sh "${a%:*}" "${a#*:}"; done
