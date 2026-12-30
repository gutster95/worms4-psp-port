#!/bin/bash
# Inside WSL: dis.sh start length (hex) -> original R5900 code
cd "$(dirname "$0")/../../build/stage1" && /opt/pspdev/bin/psp-objdump -D -b binary -m mips:5900 -EL --adjust-vma=0xff000 --start-address=0x$1 --stop-address=$((0x$1+0x$2)) original.elf | grep -P "^\s+[0-9a-f]+:"
