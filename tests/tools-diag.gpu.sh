#!/bin/bash
# Diagnostic application and log analyzer: unit tests, then every mode of mmdiag with the GPUs.
set -eu
export PYTHONDONTWRITEBYTECODE=1
python3 -m pytest -q -p no:cacheprovider tools/multimedia-diagnostics/tests tools/log-analyzer/tests \
    tools/pipeline-visualizer/tests
cd tools/multimedia-diagnostics
for m in quick standard comprehensive hardware-only audio-only video-only acceleration-only streaming-only debug; do
    s=$(date +%s.%N); python3 -m mmdiag $m -f all -o "$OLDPWD/results/diag/$m" > /dev/null || [ $? = 1 ]
    printf '%-18s %5.1f s  %s findings\n' $m "$(echo "$(date +%s.%N)-$s" | bc)" "$(jq '.findings|length' "$OLDPWD/results/diag/$m/mmdiag.json")"
done
