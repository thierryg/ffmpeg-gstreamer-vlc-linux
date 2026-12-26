#!/bin/bash
set -u; B=/dev/shm/v4l2_enum
gcc -O2 -Wall -Werror -o $B examples/video-enumeration/v4l2_enum.c || exit 1
modprobe vivid n_devs=1 node_types=0x101 num_inputs=1 input_types=0x00; modprobe vicodec; sleep 1
v4l2-ctl --list-devices; $B > /tmp/v.txt; grep -E '^/dev|devices|fps|input' /tmp/v.txt | sort | uniq -c | sort -rn | head -14
grep -A3 "'YUYV'" /tmp/v.txt | head -4
D=$(v4l2-ctl --list-devices | grep -A1 '^vivid' | tail -1 | tr -d '\t ')
$B -c "$D" | grep -A6 'User Controls'
echo "--- two applications on one camera"
v4l2-ctl -d "$D" --stream-mmap --stream-count=20 >/dev/null 2>&1 & sleep 1
$B "$D" | head -1; v4l2-ctl -d "$D" --stream-mmap --stream-count=1 2>&1 | head -2; wait
a=$(ls /dev/video* | wc -l); b=$(sed -n 's/ video devices//p' /tmp/v.txt)
echo "nodes: $a, program: $b"; [ "$a" = "$b" ] && echo PASS || { echo FAIL; exit 1; }
