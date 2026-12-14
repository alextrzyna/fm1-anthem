#!/bin/sh
# ANTHEM's tests on this computer: the DSP's unit tests, then the app in fm1-base's host simulator.
set -e
cd "$(dirname "$0")/.."
PY=python3; [ -x ../base/.venv/bin/python ] && PY=../base/.venv/bin/python
mkdir -p build/host
for t in bank voice chain; do
    [ -f tests/${t}_test.c ] || continue
    cc -O2 -ffp-contract=off -Wall -Wextra -I../base/include -Idsp tests/${t}_test.c dsp/*.c -lm -o build/host/${t}_test
    build/host/${t}_test
done
"$PY" ../base/tools/build.py . --host > build/host/build.log 2>&1 || { tail -20 build/host/build.log; exit 1; }
for s in tests/*.txt; do
    n=$(basename "$s" .txt); mkdir -p build/host/$n
    build/host/anthem_host "$s" build/host/$n > build/host/$n.log 2>&1 || { echo "FAIL $n"; tail -5 build/host/$n.log; exit 1; }
    echo "ok   $n"
done
