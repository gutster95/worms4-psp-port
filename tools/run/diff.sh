#!/bin/bash
# Inside WSL: diff.sh func... compares original and translated functions, one process each, 8 at a time
cd "$(dirname "$0")/../.." && gcc -O2 -w -fwrapv -frounding-math -o /tmp/w4diff tests/diff.c -lm && cd build/stage1 || exit 1
printf '%s\n' "$@" | xargs -P 8 -I{} sh -c 'timeout 20 /tmp/w4diff original.elf image.bin stubs.bin {} > /tmp/w4diff.{}.txt 2>&1; r=$?; [ $r -gt 1 ] && echo "{}: tester exit $r" >> /tmp/w4diff.{}.txt'
for f in "$@"; do cat /tmp/w4diff.$f.txt; done
