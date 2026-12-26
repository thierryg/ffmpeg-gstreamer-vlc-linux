#!/bin/bash
# Chapter 46: four time stamps on an asymmetric path (30 ms forward, 10 ms back), in the VM.
set -u; N=$PWD/examples/cookbook/network; . examples/protocols/netns-lab.sh
gcc -O2 "$N/c/latency.c" -o /tmp/lat || exit 1
tx tc qdisc replace dev v0 root netem delay 30ms 2ms; rx tc qdisc replace dev v1 root netem delay 10ms
rx /tmp/lat serve 6500 & s=$!; sleep .3; tx /tmp/lat probe 10.0.0.2 6500 300 | tee /tmp/o; kill $s
echo "the clocks are identical: the offset is the error, half of the asymmetry"
o=$(sed -n 's/.*offset \([-0-9.]*\) ms/\1/p' /tmp/o); awk -v o="$o" 'BEGIN{exit !(o > 8 && o < 11)}' && echo PASS || { echo FAIL; exit 1; }
