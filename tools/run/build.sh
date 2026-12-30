#!/bin/bash
# Usage (inside WSL): build.sh <directory below runtime/>  -> copies the PRX to build/host
export PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:/usr/bin:/bin
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
bash "$ROOT/tools/run/me_lib.sh" || exit 1
cd "$ROOT/runtime/$1" && rm -f ./*.prx && make -j8 2>&1 | tail -60 && ls ./*.prx && cp ./*.prx "$ROOT/build/host/"; [ -f EBOOT.PBP ] && mkdir -p "$ROOT/build/eboot/$1" && cp EBOOT.PBP "$ROOT/build/eboot/$1/"; true
