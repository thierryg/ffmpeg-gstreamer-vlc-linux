#!/bin/bash
# Intel Quick Sync: runtime, codecs, then an encode and a decode through libvpl.
export LIBVA_MESSAGING_LEVEL=0
grep -q 0x8086 /sys/class/drm/renderD*/device/vendor 2>/dev/null || { echo "SKIP: no Intel GPU"; exit 0; }
make -s -C examples/gpu-detection vpl_caps && examples/gpu-detection/vpl_caps || exit 1
Q="-init_hw_device qsv=q,child_device=${D:-/dev/dri/renderD128}"
ffmpeg -v error -y $Q -f lavfi -i testsrc2=s=1280x720:d=2 -pix_fmt nv12 -c:v hevc_qsv -global_quality 25 /tmp/q.mp4 &&
ffmpeg -v error $Q -hwaccel qsv -c:v hevc_qsv -i /tmp/q.mp4 -frames:v 50 -f null - &&
ffprobe -v error -show_entries stream=codec_name,profile,width,nb_frames -of csv=p=0 /tmp/q.mp4 && echo PASS
