#!/bin/bash
# Waits until PSPLink answers (at most 25 minutes), then runs one program once: wait_psp.sh name seconds
cd "$(dirname "$0")/../.."; D=emu/psplink-4.0.1/pc/psplinkusb-windows
for i in $(seq 1 300); do
  if (cd $D; timeout 4 ./pspsh.exe -e ver 2>&1) | grep -q "PSPLink v"; then echo "PSP answers"; sleep 2; bash tools/run/psp.sh "$1" "$2"; exit; fi; sleep 2; done; echo "PSP did not answer"
