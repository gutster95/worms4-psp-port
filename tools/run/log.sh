#!/bin/bash
# Boots and shows only the interesting part of the log
cd "$(dirname "$0")/../.."; bash tools/run/boot.sh 1 "${1:-10}" > build/boot.txt
grep -A3 "BUILD FAILED" build/boot.txt; grep -E "WATCH|inflate|class|object|list|chain|helper calls|crash|elapsed|GAME|RPC|IOP|open|read |sector|search|unknown|printf|exits|error|detected|^DBG|^interrupt|^0|thread [0-9]+ entry" build/boot.txt | cut -c1-280 | uniq | head -${2:-90}
echo "... last lines:"; grep -vE "helper calls" build/boot.txt | tail -5 | cut -c1-200
