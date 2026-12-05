#!/bin/sh
# vmem.sh [N]: the same random segment accesses with the fast path out of line (default), inline, and without: equal results?
cd "$(dirname "$0")"; export N=${1:-2000000}
for SEED in 1 2 3 4; do export SEED
for f in -DPLAIN -DIA32_VMEM_PM_INLINE -DIA32_NO_VMEM_PM_FAST; do python3 hosttest.py -f -fno-sanitize=pointer-overflow -f $f vmem || exit 1; done > /tmp/vmem.$$
[ "$(grep -c hash /tmp/vmem.$$)" = 3 ] && [ "$(grep -o 'hash.*' /tmp/vmem.$$ | sort -u | wc -l)" = 1 ] && grep -o 'hash.*' /tmp/vmem.$$ | head -1 || { echo DIFFERENT; cat /tmp/vmem.$$; rm -f /tmp/vmem.$$; exit 1; }
rm -f /tmp/vmem.$$; done
