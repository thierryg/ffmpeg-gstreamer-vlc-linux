#!/bin/bash
# Benchmarks of chapter 32. Long: LAB_TIMEOUT=2400 for all the groups on a busy machine. Groups can be given in BENCH_GROUPS.
set -e
for g in ${BENCH_GROUPS:-decode encode filter transcode streams}; do
    python3 tools/benchmark-suite/bench.py --group "$g" --streams 1 2 4 8 --loop "$([ "$g" = streams ] && echo 2 || echo 4)" -r 3 -o "results/bench-$g"
done
