#!/bin/bash
# Waits until PSPLink answers (about 50 minutes at most), then runs the given command once: wait_psp.sh command...
cd "$(dirname "$0")/../.."; D=emu/psplink-4.0.1/pc/psplinkusb-windows
for i in $(seq 1 500); do
  if (cd $D; timeout 4 ./pspsh.exe -e ver 2>&1) | grep -q "PSPLink v"; then echo "PSP answers"; sleep 2; "$@"; exit; fi; sleep 2; done; echo "PSP did not answer"
