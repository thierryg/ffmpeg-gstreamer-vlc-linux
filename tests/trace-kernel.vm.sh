#!/bin/bash
# ftrace, trace-cmd, perf, strace, dynamic debug on virtual devices (virtual machine only).
set -u
T=examples/tracing; R=results/trace; mkdir -p $R; rc=0
modprobe vivid; modprobe snd-aloop; mount -t debugfs debugfs /sys/kernel/debug 2>/dev/null
V=/dev/$(basename "$(grep -l vivid-000-vid-cap /sys/class/video4linux/*/name | xargs -n1 dirname)")
v4l2-ctl -d "$V" --set-parm=25 > /dev/null
S="v4l2-ctl -d $V --stream-mmap --stream-count=25 --stream-to=/dev/null"
ok() { [ -s "$1" ] && echo "PASS $1" || { echo "FAIL $1"; rc=1; }; }
$S > /dev/null 2>&1 & bash $T/ftrace-driver.sh 'vivid_fillbuff' .5 > $R/ftrace.txt 2>&1; wait; ok $R/ftrace.txt; head -30 $R/ftrace.txt
trace-cmd record -q -e vb2 -e sched:sched_wakeup -e irq:irq_handler_entry -o /tmp/t.dat $S > /dev/null 2>&1
trace-cmd report -i /tmp/t.dat -F 'vb2' -F 'sched_wakeup: comm == "v4l2-ctl"' 2>/dev/null | sed -n '60,76p' | cut -c1-150 > $R/trace-cmd.txt; ok $R/trace-cmd.txt; cat $R/trace-cmd.txt
trace-cmd record -q -p function_graph -g vb2_ioctl_dqbuf --max-graph-depth 3 -o /tmp/g.dat $S > /dev/null 2>&1; trace-cmd report -i /tmp/g.dat 2>/dev/null | sed -n '30,50p' | cut -c1-110 > $R/graph.txt; ok $R/graph.txt; cat $R/graph.txt
printf 'for i in $(seq 8); do timeout 3 sh -c "while :; do :; done" & done\ntimeout 3 aplay -q -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 /dev/zero\n' > /tmp/load.sh
bash $T/sched-latency.sh aplay bash /tmp/load.sh > $R/sched.txt; ok $R/sched.txt; cut -c1-150 $R/sched.txt
perf stat -e task-clock,context-switches,cpu-migrations,page-faults,cycles,instructions,cache-misses ffmpeg -nostdin -v error -f lavfi -i testsrc2=d=2 -c:v libx264 -f null - 2> $R/perf-stat.txt; ok $R/perf-stat.txt; cat $R/perf-stat.txt
perf record -q -g -F 499 -o /tmp/p.dat ffmpeg -nostdin -v error -f lavfi -i testsrc2=d=3 -c:v libx264 -f null - 2>/dev/null; perf report -i /tmp/p.dat --no-children -g none --stdio 2>/dev/null | grep -vE '^#|^$' | head -12 > $R/perf-report.txt; ok $R/perf-report.txt; cut -c1-130 $R/perf-report.txt
bash $T/v4l2-strace.sh v4l2-ctl -d "$V" --stream-mmap --stream-count=2 --stream-to=/dev/null > $R/strace-v4l2.txt 2>&1; ok $R/strace-v4l2.txt; grep -E 'S_FMT|G_FMT|REQBUFS|QBUF|STREAM|mmap|openat' $R/strace-v4l2.txt | cut -c1-200 | head -16
bash $T/alsa-strace.sh aplay -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 -d 1 /dev/zero > $R/strace-alsa.txt; ok $R/strace-alsa.txt; head -45 $R/strace-alsa.txt
strace -c -f ffmpeg -nostdin -v error -f v4l2 -i "$V" -frames:v 20 -f null - 2>&1 | head -14 > $R/strace-c.txt; ok $R/strace-c.txt; cat $R/strace-c.txt
perf trace -s -e ioctl,poll,ppoll,mmap -- $S 2>&1 | tail -12
echo 'module videobuf2_common +p' > /sys/kernel/debug/dynamic_debug/control; grep -c videobuf2 /sys/kernel/debug/dynamic_debug/control; echo 3 > /sys/module/videobuf2_common/parameters/debug; dmesg -C; $S >/dev/null 2>&1; dmesg | head -8; echo 0 > /sys/module/videobuf2_common/parameters/debug
echo 0x1f > /sys/class/video4linux/$(basename $V)/dev_debug; dmesg -C;  v4l2-ctl -d $V -V > /dev/null; dmesg | head -5
timeout 3 bpftrace --dry-run $T/dma-fence.bt && echo "dma-fence compiles"
exit $rc
