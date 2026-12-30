#!/bin/bash
# (inside WSL) builds runtime/samp -> build/host/w4samp.prx
export PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:/usr/bin:/bin
R="$(cd "$(dirname "$0")/../.." && pwd)"; rm -rf /tmp/samp; cp -r "$R/runtime/samp" /tmp/samp; cd /tmp/samp && make 2>&1 | tail -15; cp w4samp.prx "$R/build/host/"
