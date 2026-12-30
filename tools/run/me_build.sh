#!/bin/bash
# (inside WSL) builds the Media Engine library in /tmp/me-core and runtime/metest -> build/host/w4me.prx
export PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:/usr/bin:/bin
R="$(cd "$(dirname "$0")/../.." && pwd)"
rm -rf /tmp/me-core /tmp/metest; cp -r "$R/third_party/me-core" /tmp/me-core; mkdir -p /tmp/metest; cp -r "$R/runtime/core" /tmp/metest/core; cp -r "$R/runtime/metest" /tmp/metest/metest
(cmake -S /tmp/me-core -B /tmp/me-core/build && make -C /tmp/me-core/build) > /tmp/me-core.log 2>&1 || { tail -30 /tmp/me-core.log; exit 1; }
cd /tmp/metest/metest && make 2>&1 | grep -iE "error|warning|undefined" ; cp w4me.prx "$R/build/host/" && ls -la "$R/build/host/w4me.prx"
