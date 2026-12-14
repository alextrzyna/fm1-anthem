#!/bin/sh
# ANTHEM's tests: the DSP on its own, then the whole firmware in the host simulator.
set -e
cd "$(dirname "$0")/../app"
exec sh tests/run_tests.sh
