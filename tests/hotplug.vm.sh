#!/bin/bash
# Hotplug programs of chapter 33. Devices: a USB sound card emulated by QEMU, snd-aloop, vivid.
# "Unplug" = unbind of the driver through sysfs: the kernel runs the same removal path.
#   VM_QEMU="-device qemu-xhci,id=x -audiodev none,id=a0 -device usb-audio,audiodev=a0,bus=x.0" \
#       tests/run.sh tests/hotplug.vm.sh
set -u; B=/tmp/b; mkdir -p $B; fail=0
gcc -O2 -Wall -o $B/udev examples/hotplug/hotplug_udev.c $(pkg-config --cflags --libs libudev alsa) || fail=1
g++ -std=c++23 -O2 -Wall -o $B/gst examples/hotplug/hotplug_gst.cpp $(pkg-config --cflags --libs gstreamer-1.0) || fail=1
# the linker needs a mapped file, which the root file system of the virtual machine refuses
(cd examples/hotplug && GOTMPDIR=/dev/shm go build -o /dev/shm/go hotplug_netlink.go) || fail=1
rustc -O --edition 2021 -o $B/rust examples/hotplug/hotplug_alsa.rs -l asound || fail=1
modprobe snd-usb-audio; modprobe snd-aloop pcm_substreams=1; modprobe vivid n_devs=1 node_types=0x1; sleep 1
ALOOP=/sys/bus/platform/drivers/snd_aloop; VIVID=/sys/bus/platform/drivers/vivid; USB=/sys/bus/usb/drivers/usb
$B/udev > /tmp/udev.txt & SHOW_ALL=1 $B/gst > /tmp/gst.txt 2>&1 & /dev/shm/go > /tmp/go.txt &
$B/rust "hw:Loopback" > /tmp/rust.txt &
tests/audio-session.sh node examples/hotplug/hotplug_pipewire.mjs > /tmp/node.txt 2>&1 &
python3 examples/hotplug/hotplug_recover.py ID_PATH=platform-vivid.0 > /tmp/python.txt 2>&1 &
ready() { for _ in $(seq 300); do grep -q "$2" "/tmp/$1.txt" 2>/dev/null && return; sleep 0.1; done; echo "FAIL $1 is not ready"; }
for p in udev gst go rust; do ready $p ready; done; ready python 'first frame'; ready node 'added.*camera'
amixer -q -c Loopback cset iface=PCM,name='PCM Notify' 1
sleep 1; echo vivid.0 > $VIVID/unbind; echo snd_aloop.0 > $ALOOP/unbind; [ -e $USB/1-1 ] && echo 1-1 > $USB/unbind
sleep 2; echo vivid.0 > $VIVID/bind; echo snd_aloop.0 > $ALOOP/bind; [ -d /sys/bus/usb/devices/1-1 ] && echo 1-1 > $USB/bind
sleep 6; for p in "$B/udev" "$B/gst" /dev/shm/go hotplug_pipewire hotplug_recover; do pkill -TERM -f "$p"; done; wait
check() { if grep -qE "$2" "/tmp/$1.txt"; then echo "PASS $1: $2"; else echo "FAIL $1: $2"; fail=1; fi; }
for p in udev gst go rust python node; do echo "--- $p"; cut -c1-170 "/tmp/$p.txt"; done
check udev '^remove +sound'; check udev '^(add|change) +sound'; check udev 'input available'
check udev '^remove +video4linux'; check udev '^add +video4linux'
check gst '^removed +Video/Source'; check gst '^added +Video/Source'
check go '^remove +sound'; check go '^add +video4linux'
check rust '^value .*PCM Notify'; check rust '^card lost'
check python 'start #2'; check python 'without images'
check node '^removed +microphone'; check node '^added +microphone'
exit $fail
