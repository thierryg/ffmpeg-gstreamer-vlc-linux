#!/bin/bash
# Programs of chapter 37 on virtual devices: vivid (camera), snd-aloop (sound card), PipeWire.
#   tests/run.sh tests/diagnostics.vm.sh
set -u; B=/dev/shm/b; mkdir -p $B; fail=0; E=examples/diagnostics
check() { if grep -qE "$2" "$1"; then echo "PASS $1: $2"; else echo "FAIL $1: $2"; fail=1; fi; }
gcc -O2 -Wall -o $B/gst $E/gst_diag.c $(pkg-config --cflags --libs gstreamer-1.0) &
g++ -std=c++23 -O2 -Wall -o $B/ff $E/ff_diag.cpp $(pkg-config --cflags --libs libavdevice libavformat libavcodec libavutil) &
rustc -O --edition 2021 -o $B/alsa $E/alsa_diag.rs -l asound &
GOTMPDIR=/dev/shm go build -o $B/v4l2 $E/v4l2_diag.go &
wait
modprobe vivid n_devs=1 node_types=0x1; modprobe snd-aloop pcm_substreams=1; sleep 1; cd /dev/shm
T=/tmp/w
ffmpeg -v error -y -f lavfi -i testsrc2=s=640x360:r=30:d=3 -f lavfi -i sine=d=3 -pix_fmt yuv420p -c:v libx264 -c:a aac t.mp4
v4l2-ctl -d /dev/video0 -v width=640,height=360,pixelformat=YUYV -p 30 -c timestamp_source=1 >/dev/null
$B/v4l2 -d /dev/video0 -n 60 > v4l2.txt 2>&1; cat v4l2.txt; check v4l2.txt '"Frames": 60'
$B/gst "v4l2src num-buffers=60 ! video/x-raw,format=YUY2,width=640,height=360,framerate=30/1 ! videoconvert ! x264enc tune=zerolatency ! h264parse ! decodebin ! fakesink sync=true" > gst.txt 2>&1
cat gst.txt; check gst.txt '"result": "eos"'
$B/gst "filesrc location=missing.mp4 ! decodebin ! fakesink" > gsterr.txt 2>&1; tail -9 gsterr.txt; check gsterr.txt 'gst-resource-error-quark'
$B/ff t.mp4 > ff.txt 2>&1; cat ff.txt; check ff.txt '"frames": 90'
$B/ff t.mp4 vaapi > ff2.txt 2>&1; tail -5 ff2.txt; check ff2.txt '"step": "hardware device"'
$B/alsa hw:Loopback,0 3 > alsa.txt; $B/alsa hw:Loopback,0 3 --stall 300 >> alsa.txt; cat alsa.txt; check alsa.txt '"xruns": 1'
python3 $T/$E/vlc_diag.py t.mp4 --seconds 6 > vlc.txt 2>&1; cat vlc.txt; check vlc.txt '"decoded_video": [1-9]'
$T/tests/audio-session.sh sh -c "sleep 2; pw-play --help >/dev/null; ffmpeg -v error -f lavfi -i sine=d=6 s.wav; pw-play s.wav & sleep 2; node $T/$E/pw_diag.mjs" > pw.txt 2>&1
head -90 pw.txt; check pw.txt '"state": "running"'
exit $fail
