#!/bin/bash
# Scheduling latency of an audio player: idle, loaded, loaded with a high priority.
set -eu
R=results/LAB-DBG-08; mkdir -p $R; modprobe snd-aloop
P="aplay -q -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 --period-size=960 --buffer-size=3840 -d 3 /dev/zero"
load='for i in $(seq 8); do timeout 4 sh -c "while :; do :; done" & done;'
one() { echo "== $1"; bash examples/tracing/sched-latency.sh aplay bash -c "$2" > "$R/$1.txt"; grep -E 'aplay:' "$R/$1.txt" | sed 's/ | max start.*//' | head -1; }
one idle "$P 2> $R/idle.err"
one loaded "$load $P 2> $R/loaded.err"
one priority "$load nice -n -15 $P 2> $R/priority.err"
for i in idle loaded priority; do echo "$i: $(grep -c underrun $R/$i.err || true) underruns"; done
echo "== delays above 1 ms, by run"
for i in idle loaded priority; do echo "$i: $(awk '/aplay\[/ && $5 > 1 {n++} END {print n+0}' "$R/$i.txt") of the 5 worst"; done
grep -q 'aplay:' $R/idle.txt && grep -q 'aplay:' $R/loaded.txt && grep -q 'aplay:' $R/priority.txt
