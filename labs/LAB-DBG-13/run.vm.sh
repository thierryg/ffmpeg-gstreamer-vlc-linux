#!/bin/bash
# With a USB sound card emulated by QEMU:
#   VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0"
set -u; B=/dev/shm/hotplug_udev; O=/tmp/o.txt; USB=/sys/bus/usb/drivers/usb; L=/sys/bus/platform/drivers/snd_aloop
gcc -O2 -Wall -o $B examples/hotplug/hotplug_udev.c $(pkg-config --cflags --libs libudev alsa) || exit 1
modprobe -q snd-usb-audio; modprobe snd-aloop pcm_substreams=1; sleep 1; cat /proc/asound/cards
$B 20 > $O & P=$!; udevadm monitor --udev --kernel --subsystem-match=sound > /tmp/m.txt & M=$!
until grep -q ready $O; do sleep 0.1; done; sleep 0.5
echo snd_aloop.0 > $L/unbind; [ -e $USB/1-1 ] && echo 1-1 > $USB/unbind; sleep 1
echo snd_aloop.0 > $L/bind;   [ -d /sys/bus/usb/devices/1-1 ] && echo 1-1 > $USB/bind; sleep 3
kill $P $M; wait 2>/dev/null; cat $O; echo; cat /proc/asound/cards
echo "raw events: $(grep -c '^\(UDEV\|KERNEL\) ' /tmp/m.txt), kept: $(sed '1,/ready/d' $O | grep -c '^[a-z]')"
grep -q '^remove .*card' $O && sed '1,/ready/d' $O | grep -q 'input available' && echo PASS || { echo FAIL; exit 1; }
