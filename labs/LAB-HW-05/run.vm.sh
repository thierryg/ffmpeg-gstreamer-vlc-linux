#!/bin/bash
set -u; B=/dev/shm/media_graph; mkdir -p results/hw
gcc -O2 -Wall -Werror -o $B examples/video-enumeration/media_graph.c || exit 1
modprobe vimc; udevadm settle
# The number of a media device is not stable: select it by its driver
M=$(for m in /dev/media*; do media-ctl -d $m -p | grep -q '^driver *vimc' && echo $m; done)
$B $M
$B -d $M > results/hw/vimc.dot; dot -Tsvg results/hw/vimc.dot -o results/hw/vimc.svg
media-ctl -d $M --print-dot | dot -Tsvg -o results/hw/vimc-media-ctl.svg
echo "--- set the formats of the pads from the sensor to the scaler, then capture"
media-ctl -d $M -V '"Sensor A":0[fmt:SBGGR8_1X8/640x480],"Debayer A":0[fmt:SBGGR8_1X8/640x480]'
media-ctl -d $M -V '"Scaler":0[fmt:RGB888_1X24/640x480],"Scaler":0[crop:(0,0)/640x480]'
media-ctl -d $M -V '"Scaler":1[fmt:RGB888_1X24/640x480]'
V=$(media-ctl -d $M -e "RGB/YUV Capture")
v4l2-ctl -d "$V" -v width=640,height=480,pixelformat=RGB3
echo "without the raw branch:"; v4l2-ctl -d "$V" --stream-mmap --stream-count=1 2>&1 | head -2
# Raw Capture 0 is linked to the same sensor by an immutable link: its format is checked as well
v4l2-ctl -d "$(media-ctl -d $M -e 'Raw Capture 0')" -v width=640,height=480,pixelformat=BA81
v4l2-ctl -d "$V" --stream-mmap --stream-count=5 --stream-to=/tmp/f.raw 2>&1; ls -l /tmp/f.raw | cut -d' ' -f5
echo "--- a wrong size in the middle of the graph"
media-ctl -d $M -V '"Debayer A":0[fmt:SBGGR8_1X8/320x240]'
v4l2-ctl -d "$V" --stream-mmap --stream-count=1 2>&1 | head -2
a=$(media-ctl -p -d $M | grep -c '^- entity'); b=$($B $M | grep -c '^entity')
echo "media-ctl: $a entities, program: $b"
[ "$a" = "$b" ] && [ "$(stat -c %s /tmp/f.raw)" = $((640*480*3*5)) ] && echo PASS || { echo FAIL; exit 1; }
