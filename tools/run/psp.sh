#!/bin/bash
# Keep the wait short: a hung program is reported after [seconds].
# Runs build/host/<name>.prx on the real PSP and prints results.txt. Usage: psp.sh name [seconds]
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; HOST="$ROOT/build/host"; W="$(cygpath -w "$ROOT")"
rm -f "$HOST/results.txt"
if ! tasklist | grep -qi usbhostfs_pc; then
  powershell -NoProfile -Command "Start-Process -WindowStyle Hidden -WorkingDirectory '$W\\build\\host' -FilePath '$W\\emu\\psplink-4.0.1\\pc\\psplinkusb-windows\\usbhostfs_pc.exe' -ArgumentList '-v','.' -RedirectStandardOutput '$W\\build\\usbhostfs.log' -RedirectStandardError '$W\\build\\usbhostfs.err'"
  sleep 2
fi
cd "$ROOT/emu/psplink-4.0.1/pc/psplinkusb-windows"; sh_() { timeout 3 ./pspsh.exe -e "$1" 2>&1; }
sh_ "reset" > /dev/null; sleep 2                 # a program that hung before would block the next one
ok=0; for i in 1 2 3 4 5 6 7 8; do sh_ "ls host0:/" | grep -q "$1.prx" && { ok=1; break; }; sleep 1; done
[ $ok = 1 ] || { echo "no PSPLink connection"; sh_ "ls host0:/"; cat "$ROOT/build/usbhostfs.log" "$ROOT/build/usbhostfs.err"; exit 1; }
sh_ "./$1.prx" | head -5
for i in $(seq 1 "${2:-8}"); do grep -q ^done "$HOST/results.txt" 2>/dev/null && break; sleep 1; done
cat "$HOST/results.txt" 2>/dev/null; grep -q ^done "$HOST/results.txt" 2>/dev/null || { echo "NOT FINISHED"; sh_ "exprint"; }
