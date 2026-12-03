#!/bin/sh
# paging.sh [N]: the same random accesses with the shortcuts (checked), with them (plain) and without: equal results?
cd "$(dirname "$0")"; export N=${1:-3000000}
for SEED in 1 2 3 4; do export SEED
for f in -DIA32_PAGING_VERIFY -DIA32_NO_PAGING_SHORTCUT -DPLAIN; do python3 hosttest.py -f $f paging || exit 1; done | tee /tmp/paging.$$ | grep checked
[ "$(grep -c hash /tmp/paging.$$)" = 3 ] && [ "$(grep -o 'hash.*' /tmp/paging.$$ | sort -u | wc -l)" = 1 ] && grep -o 'hash.*' /tmp/paging.$$ | head -1 || { echo DIFFERENT; cat /tmp/paging.$$; rm -f /tmp/paging.$$; exit 1; }
rm -f /tmp/paging.$$; done
