#!/bin/bash
# (inside WSL) builds the Media Engine library from third_party/me-core once -> build/me-core
export PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:/usr/bin:/bin
R="$(cd "$(dirname "$0")/../.." && pwd)"; [ -f "$R/build/me-core/build/libme-core-lib.a" ] && exit 0
rm -rf /tmp/me-core; cp -r "$R/third_party/me-core" /tmp/me-core
(cmake -S /tmp/me-core -B /tmp/me-core/build && make -C /tmp/me-core/build) > /tmp/me-core.log 2>&1 || { tail -30 /tmp/me-core.log; exit 1; }
rm -rf "$R/build/me-core"; cp -r /tmp/me-core "$R/build/me-core"
