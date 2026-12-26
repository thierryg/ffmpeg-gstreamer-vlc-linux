#!/bin/bash
# Chapter 41: residence time by element, latency tracer, queues, audio codec delay.
set -u; . examples/low-latency/lib.sh
gcc -O2 -Wall examples/low-latency/c/gst_stages.c -o /tmp/gst_stages $(pkg-config --cflags --libs gstreamer-1.0) || exit 1
SRC="videotestsrc is-live=true num-buffers=150 pattern=ball ! video/x-raw,format=I420,width=1280,height=720,framerate=30/1"
RX="h264parse ! avdec_h264 max-threads=1"
echo "=== before: default encoder"; /tmp/gst_stages "$SRC ! videoconvert ! x264enc speed-preset=veryfast name=enc ! $RX name=dec ! queue name=q ! videoconvert name=conv ! fakesink sync=true"
echo "=== after: zerolatency"; /tmp/gst_stages "$SRC ! videoconvert ! x264enc speed-preset=veryfast tune=zerolatency name=enc ! $RX name=dec ! queue name=q leaky=downstream max-size-buffers=1 ! videoconvert name=conv ! fakesink sync=true"
echo "=== slow stage behind a queue"
/tmp/gst_stages "$SRC ! queue name=q ! identity name=slow sleep-time=45000 ! fakesink sync=false"
echo "=== the same, leaky"
/tmp/gst_stages "$SRC ! queue name=q leaky=downstream max-size-buffers=1 max-size-bytes=0 max-size-time=0 ! identity name=slow sleep-time=45000 ! fakesink sync=false"
echo "=== latency tracer (blocks with the GStreamer 1.26.2 packages of the laboratory)"
GST_TRACERS=latency timeout 5 gst-launch-1.0 -q videotestsrc num-buffers=30 ! fakesink; echo "rc=$? (124 = time-out)"
echo "=== audio codecs"; python3 examples/low-latency/python/audio_delay.py
