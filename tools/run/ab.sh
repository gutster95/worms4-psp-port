#!/bin/bash
# Two PPSSPP runs of the same build, without and with a rewritten function, and the difference of the pictures: ab.sh <address,...> [timeout]
# ab.sh image [timeout]: the translation in build/before against the one in build/stage1
cd "$(dirname "$0")/../.."; G=emu/ppsspp/memstick/PSP/GAME/W4_boot; T="${2:-50}"
give() { cp build/$1/{image.bin,stubs.bin,hot.bin} build/host/; }
trap 'rm -f $G/slow.txt; give stage1' EXIT
for k in without with; do
  rm -f $G/slow.txt; if [ "$1" = image ]; then [ $k = without ] && give before || give stage1; elif [ $k = without ]; then printf '%s' "$1" > $G/slow.txt; fi
  bash tools/run/pic.sh $T > build/pic.txt 2>&1; mkdir -p build/ab_$k; rm -f build/ab_$k/shot*.raw; cp $G/shot*.raw build/ab_$k/ 2>/dev/null; cp build/shots.png build/ab_$k.png; cp build/boot.log build/ab_$k.log
  echo "== $k: $(grep -a 'left out' build/boot.log | tr '\n' ' ') $(tail -1 build/boot.log | cut -c1-60) $(grep -c 'crash' build/pic.txt) crash(es)"; grep -a "^fps" build/boot.log | tail -2 | cut -c1-150
done
python -I - <<'P'
import glob,os,struct
for f in sorted(glob.glob('build/ab_with/shot*.raw'),key=lambda f:int(''.join(c for c in os.path.basename(f) if c.isdigit()))):
    g=f.replace('ab_with','ab_without')
    if not os.path.exists(g): print(os.path.basename(f),'only with'); continue
    a,b=open(f,'rb').read(),open(g,'rb').read(); n=0; m=0
    for y in range(272):
        p=struct.unpack_from('<480H',a,y*1024); q=struct.unpack_from('<480H',b,y*1024)
        for x in range(480):
            if y<16 and x>455: continue                      # FPS counter
            if p[x]!=q[x]: n+=1; m=max(m,abs((p[x]&31)-(q[x]&31)),abs((p[x]>>5&63)-(q[x]>>5&63))//2,abs((p[x]>>11)-(q[x]>>11)))
    print(os.path.basename(f),n,'pixels differ, at most',m,'of 31')
P
