#!/bin/bash
# Compiles and runs the C examples of chapters 10 to 12.
set -u; cd "$(dirname "$0")/../examples/gstreamer/c" || exit 1
make -s -j4 || exit 1
T=$(mktemp -d); rc=0; export GST_PLUGIN_PATH=$PWD/bin GST_REGISTRY=$T/registry.bin
gst-inspect-1.0 lumastat > "$T/scan" 2>&1
t() { local n=$1; shift; echo "--- $n"; timeout 40 "$@" 2>&1 | grep -v '^libva' > "$T/o"
      local s=${PIPESTATUS[0]}; head -n "${LINES_MAX:-22}" "$T/o"
      if [ "$s" = 0 ]; then echo "PASS $n"; else echo "FAIL $n ($s)"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=1920x1080:rate=30 -f lavfi -i sine=440 -t 4 \
       -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a libopus "$T/in.mkv"
t play        bin/play "playbin3 uri=file://$T/in.mkv video-sink=fakevideosink audio-sink=fakeaudiosink" 2.0
t transcode   bin/transcode "file://$T/in.mkv" "$T/out.mp4"
t check       bash -c "ffprobe -v error -show_entries stream=codec_name,profile,width,height -of compact $T/out.mp4 | tee /dev/stderr | grep -q height=720"
t appsrc      bin/appsrc_appsink
t record      bin/record_branch "$T/rec.mp4"
t check-rec   bash -c "ffprobe -v error -count_frames -show_entries stream=codec_name,nb_read_frames -of compact $T/rec.mp4 | tee /dev/stderr | grep -qE 'nb_read_frames=(5|6)[0-9]'"
t inspect     bin/inspect_run
t devices     bin/devices
t discover    bin/discover "file://$T/in.mkv"
t mosaic      bin/mosaic "$T/m.mkv"
ffmpeg -v error -y -ss 0.4 -i "$T/m.mkv" -frames:v 1 ../../../results/mosaic.png
t logging     bin/logging
t webrtc      bin/webrtc_loopback
t pool        bin/pool
t plugin      bash -c "gst-inspect-1.0 lumastat | grep -A6 'Factory Details'; gst-launch-1.0 -m videotestsrc num-buffers=3 pattern=black ! lumastat ! fakesink | tee /dev/stderr | grep -q 'luma-black, active=(boolean)true'"
t gain        bash -c "gst-launch-1.0 -q videotestsrc num-buffers=1 pattern=white ! lumastat gain=0.5 ! filesink location=$T/f.yuv && test \$(od -An -tu1 -N1 $T/f.yuv) = 125"
bin/rtsp_server 8655 > "$T/srv" & srv=$!; sleep 1.5
t rtsp        bash -c "ffprobe -v error -rtsp_transport tcp -show_entries stream=codec_name -of compact rtsp://localhost:8655/live | tee /dev/stderr | grep -q opus; cat $T/srv"
kill $srv
exit $rc
