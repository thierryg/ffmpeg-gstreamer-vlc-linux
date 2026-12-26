#!/bin/bash
# Chapter 45: the six enumeration programs must give the same answer (virtual cards and cameras).
set -u; E=examples/cookbook/devices; B=/dev/shm/b; mkdir -p $B/{c,cpp,go,rust}; fail=0; export GOTMPDIR=/dev/shm TMPDIR=/dev/shm   # the Go linker needs mmap
for s in audio video; do
    L=; [ $s = audio ] && L=-lasound
    gcc -std=gnu17 -O2 -Wall -Wextra -o $B/c/$s $E/c/$s.c $L & g++ -std=c++23 -O2 -Wall -Wextra -o $B/cpp/$s $E/cpp/$s.cpp $L &
    rustc -O --edition 2021 -o $B/rust/$s $E/rust/$s.rs ${L:+-l asound} & go build -o $B/go/$s $E/go/$s.go & wait
done
gcc -std=gnu17 -O2 -Wall -o $B/bench $E/c/bench.c || fail=1
modprobe snd-aloop pcm_substreams=1; modprobe snd-dummy; modprobe vivid n_devs=1 node_types=0x1; modprobe vimc; sleep 1
run() { case $1 in python) echo "python3 $E/python/$2.py";; nodejs) echo "node $E/nodejs/$2.mjs";; *) echo "$B/$1/$2";; esac; }
for s in audio video; do
    echo "=== $s"; $B/c/$s | head -3 | cut -c1-600
    for l in c cpp go rust python nodejs; do
        $(run $l $s) | jq -cS . > $B/$l.json
        if [ -s $B/$l.json ] && cmp -s $B/c.json $B/$l.json; then echo "PASS $s $l: $(wc -l < $B/$l.json) lines"
        else echo "FAIL $s $l"; diff $B/c.json $B/$l.json | cut -c1-500 | head -8; fail=1; fi
        [ $l = c ] && cp $B/c.json $B/ref.json
    done
    for l in c cpp go rust python nodejs; do echo "$l $($B/bench -n 5 $(run $l $s) 2>/dev/null)"; done
done
exit $fail
