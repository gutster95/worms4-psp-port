#!/bin/bash
# Builds the loader without any test switches (-DRELEASE, boot.h): build_release.sh <folder>  -> w4boot.prx there. In a folder of its own, so that it does not disturb a development build.
export PSPDEV="${PSPDEV:-/opt/pspdev}"; export PATH="$PSPDEV/bin:/usr/bin:/bin"; set -e
R="$(cd "$(dirname "$0")/../.." && pwd)"; bash "$R/tools/run/me_lib.sh"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mkdir -p "$T/runtime" "$T/build" "$T/third_party"; cp -r "$R/third_party/pl_mpeg" "$T/third_party/"; cp -r "$R/runtime/boot" "$R/runtime/core" "$T/runtime/"; cp -r "$R/build/me-core" "$T/build/"; cd "$T/runtime/boot"; rm -f ./*.o ../core/*.o ./*.prx ./*.elf; export EXTRA=-DRELEASE
make -j8 w4boot.prx; cp w4boot.prx "$1/"
