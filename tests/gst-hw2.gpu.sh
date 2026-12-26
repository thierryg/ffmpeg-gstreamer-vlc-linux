#!/bin/bash
# Programs of chapter 26: codec probe, encoder selection with fallback, RTSP transcoding relay.
set -u; cd "$(dirname "$0")/.."; T=$(mktemp -d); rc=0; export LIBVA_MESSAGING_LEVEL=0
ok() { [ "$1" = 0 ] && echo "PASS $2" || { echo "FAIL $2"; rc=1; }; }
python3 examples/hardware-acceleration/gst-hwprobe.py --json > results/gst-hw.json 2>/dev/null; python3 examples/hardware-acceleration/gst-hwprobe.py 2>/dev/null | tee "$T/p" | cut -c1-110
grep -q 'hardware codecs listed' "$T/p"; ok $? probe
gcc -Wall -o "$T/sel" examples/hardware-acceleration/gst-hwprobe-c.c $(pkg-config --cflags --libs gstreamer-1.0) && "$T/sel" "$T/o.mp4"; ok $? select
echo "--- the same program without GPU libraries"
LIBVA_DRIVER_NAME=none CUDA_VISIBLE_DEVICES= GST_REGISTRY=$T/reg GST_PLUGIN_FEATURE_RANK=qsvh264enc:NONE "$T/sel" "$T/o2.mp4" 2>/dev/null; ok $? fallback
make -s -C examples/gstreamer/c bin/rtsp_server && { examples/gstreamer/c/bin/rtsp_server 8701 > /dev/null & }
sleep 1; python3 examples/hardware-acceleration/gst-rtsp-transcode.py rtsp://127.0.0.1:8701/live 8702 2>/dev/null & 
sleep 5; ffprobe -v error -rtsp_transport tcp -show_entries stream=codec_name,width,height -of compact rtsp://127.0.0.1:8702/low 2>&1 | tee "$T/r"
grep -q 'width=640' "$T/r"; ok $? rtsp-transcode
kill %1 %2 2>/dev/null; exit $rc
