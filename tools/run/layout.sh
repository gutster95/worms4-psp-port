#!/bin/bash
# Inside WSL: layout.sh <seconds> <in> <out>: six searches at once, the best order wins
cd "$(dirname "$0")/../.." && gcc -O3 -w -o /tmp/w4layout tools/analysis/layout.c || exit 1
for k in 1 2 3 4 5 6; do /tmp/w4layout "$2" "$3.$k" "$1" "$k" > "/tmp/w4layout.$k" & done; wait; b=$(cat /tmp/w4layout.? | sort -n | head -1); k=$(grep -lF "$b" /tmp/w4layout.? | head -1); cp "$3.${k##*.}" "$3"; rm -f "$3".?; echo "$b"
