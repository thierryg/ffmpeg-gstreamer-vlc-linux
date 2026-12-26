#!/bin/bash
# Kernel events of a capture with trace-cmd: life of each buffer, interrupt and driver time.
set -eu
R=results/LAB-DBG-07; mkdir -p $R; modprobe vivid
V=/dev/$(basename "$(grep -l vivid-000-vid-cap /sys/class/video4linux/*/name | xargs -n1 dirname)")
v4l2-ctl -d "$V" --set-parm=25 > /dev/null
S="v4l2-ctl -d $V --stream-mmap --stream-count=30 --stream-to=/dev/null"
echo "== 1. events of videobuf2"
trace-cmd list -e | grep -E '^(vb2|v4l2|dma_fence):' | tr '\n' ' '; echo
trace-cmd record -q -e vb2 -o /tmp/t.dat $S > /dev/null 2>&1
trace-cmd report -i /tmp/t.dat > $R/events.txt; grep 'index = 0' $R/events.txt | sed -n '1,8p' | cut -c1-150
echo "== 2. life of the buffers, computed from the events"
python3 labs/LAB-DBG-07/buffers.py $R/events.txt | tee $R/buffers.txt
echo "== 3. time in the driver function"
trace-cmd record -q -p function_graph -g vivid_fillbuff --max-graph-depth 1 -o /tmp/g.dat $S > /dev/null 2>&1
trace-cmd report -i /tmp/g.dat | grep -E 'vivid_fillbuff|us +\|' | head -4 | cut -c1-110
grep -q 'frames' $R/buffers.txt
