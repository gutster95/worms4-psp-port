#!/bin/bash
# diffcmp.sh [file with functions]: translation against original for build/funcs.txt, old (build/before) and new (build/stage1) image; shows what got worse
cd "$(dirname "$0")/../.."; P="/mnt/c${PWD#/c}"; L="${1:-build/funcs.txt}"; rm -f build/diff_before.txt build/diff_stage1.txt
for k in before stage1; do MSYS_NO_PATHCONV=1 timeout 110 wsl -d GT2PSPDev -- bash "$P/tools/run/diffall.sh" "$L" build/$k build/diff_$k.txt & done; wait
for k in before stage1; do [ -s build/diff_$k.txt ] || { echo "$k: no result (time limit?)"; exit 1; }; done
for k in before stage1; do echo "$k: $(wc -l < build/diff_$k.txt) tested, $(grep -c BAD build/diff_$k.txt) differ"; done
python - <<'P'
r=lambda f:{l.split()[0]:l.strip() for l in open(f)}
a,b=r('build/diff_before.txt'),r('build/diff_stage1.txt')
n=[k for k in b if 'BAD' in b[k] and 'BAD' not in a.get(k,'BAD')]; g=[k for k in b if 'BAD' not in b[k] and 'BAD' in a.get(k,'')]
print('newly wrong',len(n)); [print(b[k][:230]) for k in n[:20]]; print('newly right',len(g),g[:10]); print('wrong in both:'); [print(b[k][:200]) for k in [k for k in b if 'BAD' in b[k] and k not in n][:8]]
P
