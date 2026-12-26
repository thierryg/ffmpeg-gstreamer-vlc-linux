#!/bin/bash
# Audio loop with alsabat, and the counters of perf, in the virtual machine.
modprobe snd-aloop && sleep 1; cat /proc/asound/cards
echo "--- alsabat, tone of 997 Hz through the loop"
alsabat -P hw:Loopback,0,0 -C hw:Loopback,1,0 -c 2 -r 48000 -f S16_LE 2>&1 | grep -vE '^$' | tail -12
echo "--- perf stat"
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:d=4 -c:v libx264 -preset veryfast -y /tmp/a.mkv
perf stat -e task-clock,context-switches,cpu-migrations,page-faults ffmpeg -v error -i /tmp/a.mkv -f null - 2>&1 | grep -vE '^$'
echo "--- perf sched: longest delays"
perf sched record -o /tmp/s.data ffmpeg -v error -i /tmp/a.mkv -f null - >/dev/null 2>&1
perf sched latency -i /tmp/s.data -s max 2>/dev/null | head -9
exit 0
