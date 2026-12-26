#!/bin/bash
# Provoke failures, then check that the analyzer finds them.
set -eu
bash examples/logging/make-failures.sh results/fail
python3 tools/log-analyzer/mmlog.py --limit 200 results/fail/*.log > results/fail/report.txt
for f in device-initialization caps-negotiation codec-initialization hardware-acceleration permission frame-drop packet-loss; do
    grep -q "^  $f " results/fail/report.txt && echo "found: $f" || { echo "NOT found: $f"; exit 1; }
done
