#!/bin/bash
# Pipeline visualizer: GStreamer, FFmpeg, PipeWire, differences.
set -eu
V=tools/pipeline-visualizer/mmviz.py; R=results/viz; mkdir -p $R
python3 $V gst -o $R/gst --launch "videotestsrc num-buffers=20 ! video/x-raw,width=320,height=240 ! tee name=t t. ! queue ! x264enc ! h264parse ! mp4mux ! fakesink t. ! queue ! videoconvert ! fakesink"
ffmpeg9 -v error -f lavfi -i testsrc2=d=0.2 -f lavfi -i testsrc=d=0.2:s=640x360 -f lavfi -i sine=d=0.2 \
    -filter_complex "[0:v]scale=320:180,hflip[a];[1:v][a]overlay=W-w:0,format=yuv420p[o];[2:a]volume=0.5,aresample=44100[s]" \
    -map "[o]" -map "[s]" -c:v libx264 -c:a aac -print_graphs_file $R/overlay.json -print_graphs_format json -f null -
python3 $V ffmpeg -o $R/ffmpeg $R/overlay.json
cat > $R/s.sh <<'S'
pw-dump > results/viz/before.json
ffmpeg -v error -y -f lavfi -i sine=d=6 -ac 2 -ar 48000 results/viz/tone.wav
timeout 6 pw-play --target lab results/viz/tone.wav &
timeout 6 parec -d lab.monitor > /dev/null &
sleep 2; pw-dump > results/viz/after.json
timeout 3 pw-top -b -n 3 > results/viz/pw-top.txt; pw-link -l > results/viz/pw-link.txt; wpctl status > results/viz/wpctl.txt; pw-cli ls Node > results/viz/pw-cli.txt; wait
S
timeout 40 bash examples/logging/pw-session.sh bash $R/s.sh 2>&1 | tail -3
python3 $V pipewire -o $R/pw $R/after.json; python3 $V diff -o $R/pw $R/before.json $R/after.json
printf 'camera -> encoder -> MediaMTX : SRT 6 Mbit/s\nMediaMTX -> browser : WebRTC\nMediaMTX -> CDN : HLS\n' > $R/net.txt
python3 $V network -o $R/net $R/net.txt
python3 $V hardware -o $R/hw
rm -f $R/s.sh $R/tone.wav
n=$(find $R -name '*.svg' | wc -l); echo "SVG files: $n"; [ "$n" -ge 9 ]
