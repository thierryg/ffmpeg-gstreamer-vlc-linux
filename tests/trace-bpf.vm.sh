#!/bin/bash
# bpftrace programs on virtual devices (virtual machine only).
set -u
T=examples/tracing; R=results/trace; mkdir -p $R; rc=0
modprobe vivid; modprobe snd-aloop
V=/dev/$(basename "$(grep -l vivid-000-vid-cap /sys/class/video4linux/*/name | xargs -n1 dirname)")
v4l2-ctl -d "$V" --set-parm=25 > /dev/null
bt() { local n=$1; shift; timeout 25 bpftrace "$@" > $R/$n.txt 2>&1 || { [ $? = 124 ] || { echo "$n failed"; rc=1; }; }; echo "--- $n"; head -${L:-24} $R/$n.txt; }
bt v4l2-latency -c "/usr/bin/v4l2-ctl -d $V --stream-mmap --stream-count=40 --stream-to=/dev/null" $T/v4l2-latency.bt
bt v4l2-ioctl -c "/usr/bin/v4l2-ctl -d $V --stream-mmap --stream-count=20 --stream-to=/dev/null" $T/v4l2-ioctl.bt
cat > /tmp/xrun.sh <<'S'
aplay -q -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 --buffer-size=1024 --period-size=256 -d 3 /dev/zero & sleep 1
pkill -STOP -x aplay; sleep .1; pkill -CONT -x aplay; wait
S
chmod +x /tmp/xrun.sh; bt alsa-pcm -c "/bin/bash /tmp/xrun.sh" $T/alsa-pcm.bt
printf 'for i in $(seq 8); do timeout 5 sh -c "while :; do :; done" & done\ntimeout 4 aplay -q -D hw:Loopback,0 -f S16_LE -r 48000 -c 2 /dev/zero\n' > /tmp/load.sh
bt sched-delay -c "/bin/bash /tmp/load.sh" $T/sched-delay.bt aplay
bt av-alloc -c "/usr/bin/ffmpeg -nostdin -v error -f lavfi -i testsrc2=d=1 -c:v libx264 -f null -" $T/av-alloc.bt
timeout 3 bpftrace --dry-run $T/dma-fence.bt && echo "dma-fence: compiles (no GPU in the virtual machine)"
exit $rc
