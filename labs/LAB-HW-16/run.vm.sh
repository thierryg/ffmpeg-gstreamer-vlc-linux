#!/bin/bash
# Virtual camera (vivid) to virtual encoder (vicodec), with a copy and with DMA-BUF.
modprobe vivid n_devs=1 node_types=0x1 && modprobe vicodec && sleep 1 || exit 1
node() { for d in /sys/class/video4linux/video*; do grep -qx "$1" "$d/name" && { echo "/dev/${d##*/}"; return; }; done; }
CAM=$(node vivid-000-vid-cap); ENC=$(node stateful-encoder)
cd examples/hardware-acceleration/zero-copy && make -s cam2enc || exit 1
v4l2-ctl -d "$CAM" -c osd_text_mode=2,test_pattern=0,horizontal_movement=3   # a still picture, to compare
for m in copy zero; do ./cam2enc "$CAM" "$ENC" $m 90 /tmp/$m.fwht || exit 1; done
cmp /tmp/copy.fwht /tmp/zero.fwht && echo "PASS: both streams are identical"
