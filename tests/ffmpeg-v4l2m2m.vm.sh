#!/bin/bash
# V4L2 memory-to-memory with the virtual codec vicodec (format FWHT, which only GStreamer and v4l2-ctl use).
set -u; modprobe vicodec; sleep 1; cd "$(mktemp -d)"
for d in /dev/video*; do echo "$d: $(v4l2-ctl -d $d -D | sed -n 's/.*Card type *: //p')"; v4l2-ctl -d $d --list-formats --list-formats-out 2>/dev/null | grep -E "\[[0-9]\]" | head -3; done
ffmpeg -hide_banner -encoders 2>/dev/null | grep v4l2m2m | awk '{print $2}' | tr '\n' ' '; echo
ffmpeg -hide_banner -v verbose -nostdin -f lavfi -i testsrc2=s=640x480:d=1,format=yuv420p -c:v h264_v4l2m2m -y o.mp4 2>&1 | grep -iE 'v4l2|could not|driver|error' | sed 's/ @ 0x[0-9a-f]*//' | head -12
ENC=$(for d in /dev/video*; do v4l2-ctl -d $d -D | grep -q 'stateful-encoder' && echo $d; done | head -1); echo "encoder: $ENC"
ffmpeg -v error -f lavfi -i testsrc2=s=640x480:r=30:d=1 -pix_fmt yuv420p -f rawvideo in.yuv
v4l2-ctl -d "${ENC:-/dev/video0}" -x width=640,height=480,pixelformat=YU12 --stream-mmap --stream-out-mmap --stream-from in.yuv --stream-to o.fwht 2>&1 | tail -1; ls -l in.yuv o.fwht | awk '{print $5,$9}'
[ -s o.fwht ]
