#!/bin/bash
set -u; O=/tmp/o.txt; V=/sys/bus/platform/drivers/vivid
modprobe vivid n_devs=1 node_types=0x1; udevadm settle
python3 examples/hotplug/hotplug_recover.py ID_PATH=platform-vivid.0 --seconds 50 > $O 2>&1 & P=$!
wait_for() { for _ in $(seq 300); do [ "$(grep -c "$1" $O)" -ge "$2" ] && return; sleep 0.1; done; echo "timeout: $1"; }
wait_for 'first frame' 1; sleep 1
for n in 2 3; do echo vivid.0 > $V/unbind; sleep 1; echo vivid.0 > $V/bind; wait_for 'first frame' $n; sleep 1; done
kill $P; wait $P; cat $O
[ "$(grep -c 'without images' $O)" = 2 ] && echo PASS || { echo FAIL; exit 1; }
