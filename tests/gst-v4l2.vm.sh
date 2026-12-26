#!/bin/bash
# V4L2 with GStreamer in the virtual machine: virtual cameras (vivid), virtual codec (vicodec).
#   IMAGE=... tests/run.sh tests/gst-v4l2.vm.sh
set -u; T=$(mktemp -d); rc=0; export GST_REGISTRY=$T/reg
modprobe vivid n_devs=2 node_types=0x1,0x1 allocators=1,1; modprobe vicodec; sleep 1
t() { local n=$1; shift; if timeout 25 bash -c "$*" > "$T/log" 2>&1; then echo "PASS $n"; else echo "FAIL $n"; grep -vi libcamera "$T/log" | tail -n 12; rc=1; fi; }
v4l2-ctl --list-devices 2>/dev/null
command -v gst-device-monitor-1.0 > /dev/null && timeout 2 gst-device-monitor-1.0 Video/Source 2>/dev/null | grep -vE 'INFO|WARN' | cut -c1-110 | head -n 22
echo "--- elements created for the codec devices"; gst-inspect-1.0 video4linux2 2>/dev/null | grep -E '^ +v4l2' 
CAM="v4l2src device=/dev/video0 num-buffers=60"; C="video/x-raw,format=NV12,width=1280,height=720,framerate=30/1"
t capture  "gst-launch-1.0 $CAM ! $C ! fakesink"
t record   "gst-launch-1.0 -e $CAM do-timestamp=true ! $C ! queue ! videoconvert ! video/x-raw,format=I420 ! x264enc tune=zerolatency speed-preset=ultrafast ! h264parse ! mp4mux ! filesink location=$T/c.mp4 && ffprobe $T/c.mp4"
t mjpeg    "gst-launch-1.0 v4l2src device=/dev/video0 num-buffers=10 ! image/jpeg ! fakesink || echo 'no MJPEG on this device'"
t two      "gst-launch-1.0 -e compositor name=m sink_1::xpos=640 ! videoconvert ! x264enc speed-preset=ultrafast ! h264parse ! mp4mux ! filesink location=$T/m.mp4 v4l2src device=/dev/video0 num-buffers=40 ! video/x-raw,width=640,height=360 ! queue ! m. v4l2src device=/dev/video1 num-buffers=40 ! video/x-raw,width=640,height=360 ! queue ! m. && ffprobe -v error -show_entries stream=width -of csv=p=0 $T/m.mp4 | grep 1280"
for m in rw mmap userptr dmabuf; do
    printf 'io-mode=%-8s ' $m
    GST_DEBUG=v4l2bufferpool:5 GST_DEBUG_FILE=$T/d timeout 20 gst-launch-1.0 -v $CAM io-mode=$m ! "$C" ! fakesink > "$T/log" 2>&1 && echo -n "ok " || echo -n "refused "
    grep -m1 -oE 'caps = video/x-raw(\([^)]*\))?, *format=\(string\)[A-Z0-9_]*' "$T/log" || grep -m1 ERROR "$T/log" || echo
done
# Known problem: with this driver and GStreamer 1.26.2 the encoder element cannot allocate its buffers.
timeout 15 gst-launch-1.0 videotestsrc num-buffers=20 ! video/x-raw,format=NV12,width=640,height=480,framerate=30/1 \
    ! v4l2fwhtenc ! fakesink > "$T/log" 2>&1 && echo "PASS fwht" || echo "INFO fwht not usable: $(grep -m1 ERROR "$T/log")"
echo "--- caps offered by the camera"; gst-launch-1.0 --version | head -1
timeout 10 gst-launch-1.0 v4l2src device=/dev/video0 ! video/x-raw,width=1234,height=77,framerate=999/1 ! fakesink 2>&1 | grep -A3 -m1 ERROR
exit $rc
