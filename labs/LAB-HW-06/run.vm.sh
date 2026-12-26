#!/bin/bash
set -u; B=/dev/shm/cam_enum
g++ -std=c++23 -O2 -Wall -o $B examples/video-enumeration/cam_enum.cpp $(pkg-config --cflags --libs libcamera) || exit 1
modprobe vimc; udevadm settle; export LIBCAMERA_LOG_LEVELS='*:ERROR'
cam -l; $B 0 30 | grep -vE '^ +(RGB|BGR)' | tee /tmp/c.txt
echo "--- controls and configuration with cam"
cam -c1 --list-controls | head -5; cam -c1 -s role=viewfinder,width=640,height=480 -C5 | tail -5
echo "--- exclusive use"
stdbuf -oL cam -c1 -C60 >/tmp/cam.txt 2>&1 & for _ in $(seq 200); do grep -q 'seq: 000002' /tmp/cam.txt && break; sleep 0.1; done; $B 0 1 | tail -1; wait
grep -q '^30 frames' /tmp/c.txt && echo PASS || { echo FAIL; exit 1; }
