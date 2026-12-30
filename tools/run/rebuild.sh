#!/bin/bash
# Translate again and hand the result to the test programs
cd "$(dirname "$0")/../.."; set -e
timeout 90 python -I tools/recomp/stage2.py build/stage1/original.elf build/stage1 > build/stage2.txt
grep -E "^instructions|stub area|unsolved|relayout" build/stage2.txt | cut -c1-260; cp build/stage1/image.bin build/stage1/stubs.bin build/stage1/hot.bin build/host/
