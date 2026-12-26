#!/bin/bash
# The aiortc call on a degraded network: loss, delay, and jitter by netem on the loopback interface.
#   IMAGE=multimedia-lab-tools tests/run.sh tests/rtc-loss.vm.sh
set -u
export HOME=/root; ip link set lo up
modprobe sch_netem; rc=0
ip addr add 10.9.9.1/32 dev lo
for n in "none" "delay 20ms" "delay 40ms 10ms loss 2%" "delay 40ms 10ms loss 10%"; do
    tc qdisc del dev lo root 2>/dev/null
    # shellcheck disable=SC2086
    [ "$n" = none ] || tc qdisc add dev lo root netem $n
    echo "== $n"
    python3 examples/rtc/loopback_call.py --seconds 6 2>&1 | grep -v Warning | grep -vE 'for packet|closed' || rc=1
done
exit $rc
