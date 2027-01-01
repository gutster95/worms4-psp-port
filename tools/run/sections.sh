#!/bin/bash
# Inside WSL: name, address and size (hex) of the functions of our own C files, which each have a section of their own
cd "$(dirname "$0")/../../runtime/boot" || exit 1; B=/opt/pspdev/bin
for o in *.o ../core/*.o; do $B/psp-objdump -h "$o" | awk '$2 ~ /^\.text\./ {print substr($2, 7)}'; done | sort | uniq -c | awk '$1 == 1 {print $2}' > /tmp/w4sec
$B/psp-nm -n -S w4boot.elf | awk '$3 ~ /^[tT]$/ {print $4, $1, $2}' | awk 'NR == FNR {s[$1]; next} $1 in s' /tmp/w4sec -
