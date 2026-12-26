#!/bin/bash
# Tools of chapter 19: virtual camera with v4l2loopback. Root in the VM.
#   IMAGE=multimedia-lab-tools tests/run.sh tests/companion-video.vm.sh
set -u
export HOME=/root; SRC=$PWD; rc=0; ok() { echo "PASS $1"; }; ko() { echo "FAIL $1"; rc=1; }
ip link set lo up
cd "$(mktemp -d)" || exit 1
echo "== v4l2loopback"
modprobe v4l2loopback devices=1 video_nr=42 card_label="Lab Camera" exclusive_caps=1 && v4l2-ctl --list-devices
v4l2loopback-ctl list 2>&1 | head -4
v4l2-ctl -d 42 -D | sed -n '/Device Caps/,$p'
ffmpeg -v error -re -f lavfi -i testsrc2=size=640x360:rate=30:duration=40 -pix_fmt yuv420p -f v4l2 /dev/video42 & P=$!
for _ in $(seq 60); do v4l2-ctl -d 42 -D | grep -q 'Video Capture' && break; sleep .5; done; echo "-- a producer is active"
v4l2-ctl -d 42 -D | sed -n '/Device Caps/,$p'; v4l2-ctl -d 42 --list-formats-ext | tail -5
ffmpeg -v error -f v4l2 -i /dev/video42 -frames:v 30 -y l.mkv && ffprobe -v error -count_frames -show_entries stream=nb_read_frames,width -of compact l.mkv && ok loopback || ko loopback
kill $P
exit $rc
