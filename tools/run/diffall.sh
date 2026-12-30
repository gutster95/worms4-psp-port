#!/bin/bash
# Inside WSL: diffall.sh <file with functions> <dir with image.bin, stubs.bin> <result file>: "function ok" or "function BAD first line"
cd "$(dirname "$0")/../.." && gcc -O2 -w -fwrapv -frounding-math -o /tmp/w4diff_$$ tests/diff.c -lm || exit 1
export PTR=1 T=/tmp/w4diff_$$ I="$2"; tr -d '\r' < "$1" | xargs -P 10 -I{} sh -c 'o=$(timeout 6 $T build/stage1/original.elf "$I/image.bin" "$I/stubs.bin" {} 2>&1 | grep -a -m1 "original" | cut -c1-230); if [ -z "$o" ]; then echo "{} ok"; else echo "{} BAD $o"; fi' | sort > "$3"; rm -f $T
