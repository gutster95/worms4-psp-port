#!/bin/bash
# Both stages again, then the results go to the test programs (~40 s)
cd "$(dirname "$0")/../.."; set -e
timeout 90 python -I tools/recomp/translate.py build/stage1/original.elf build/stage1 > build/stage1.txt
bash tools/run/rebuild.sh
