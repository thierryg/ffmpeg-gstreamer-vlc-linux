#!/bin/bash
# V4L2 memory-to-memory encoder, camera to encoder without copy, DMA-BUF allocation. In the VM.
set -e
modprobe vivid; modprobe vicodec; sleep 1
node() { for n in /sys/class/video4linux/video*/name; do
    grep -qx "$1" "$n" && { echo "/dev/$(basename "$(dirname "$n")")"; return; }; done; }
CAM=$(node vivid-000-vid-cap); ENC=$(node stateful-encoder); DEC=$(node stateful-decoder)
echo "camera $CAM, encoder $ENC, decoder $DEC"
make -s -C examples/hardware-acceleration/zero-copy cam2enc udmabuf
gcc -O2 -Wall examples/hardware-acceleration/v4l2m2m/m2m_encode.c -o /tmp/m2m
echo "--- m2m_encode"; /tmp/m2m "$ENC" /tmp/a.fwht
echo "--- the same with v4l2-ctl: encode, decode, compare"
v4l2-ctl -d "$ENC" -x width=640,height=480,pixelformat=NV12 >/dev/null
v4l2-ctl -d "$ENC" --stream-mmap --stream-out-mmap --stream-count=30 --stream-to-hdr=/tmp/b.fwht 2>/dev/null; ls -l /tmp/b.fwht | awk '{print $5" bytes"}'
v4l2-ctl -d "$DEC" --stream-mmap --stream-out-mmap --stream-from-hdr=/tmp/b.fwht --stream-to=/tmp/b.yuv 2>/dev/null; ls -l /tmp/b.yuv | awk '{print $5" bytes decoded"}'
echo "--- camera to encoder"
v4l2-ctl -d "$CAM" -c osd_text_mode=2,test_pattern=0,horizontal_movement=3 # no text, still picture
P=examples/hardware-acceleration/zero-copy
"$P/cam2enc" "$CAM" "$ENC" copy 90 /tmp/copy.fwht
"$P/cam2enc" "$CAM" "$ENC" zero 90 /tmp/zero.fwht
cmp /tmp/copy.fwht /tmp/zero.fwht && echo "PASS: both streams are identical"
echo "--- vb2 and dma-buf state during a zero-copy run"
"$P/cam2enc" "$CAM" "$ENC" zero 60 > /dev/null & sleep 1
sed -n 1,16p /sys/kernel/debug/dma_buf/bufinfo; wait
echo "--- udmabuf and dma_heap"; "$P/udmabuf"
