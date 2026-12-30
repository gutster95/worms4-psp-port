#!/bin/bash
# Inside WSL: ranges.sh start:length... prints original code
cd "$(dirname "$0")/../.."; for a in "$@"; do echo "-- $a"; bash tools/run/dis.sh "${a%:*}" "${a#*:}"; done
