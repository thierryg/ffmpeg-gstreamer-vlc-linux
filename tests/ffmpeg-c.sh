#!/bin/bash
# Compile the C examples with FFmpeg 7.1 and 9.1, and run them on generated media.
set -eu
W=$(mktemp -d); cd examples/ffmpeg/c
make -s -j4; make -s -j4 PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig BIN=bin9
for B in bin bin9; do
    echo "--- $B: $(ldd $B/probe | grep -o 'libavcodec.so[^ ]*' | head -1)"
    $B/encode "$W/$B.mp4" libx264 5
    $B/probe "$W/$B.mp4"
    $B/decode "$W/$B.mp4" v 3.5
    $B/decode "$W/$B.mp4" a
    $B/transcode "$W/$B.mp4" "$W/$B-t.mkv" "scale=640:-2,drawbox=c=red:t=8,fps=25" "volume=-6dB"
    ffprobe -v error -count_frames -show_entries \
        stream=codec_name,width,height,avg_frame_rate,nb_read_frames -of compact "$W/$B-t.mkv"
    $B/avio_mem "$W/$B.mp4" "$W/$B-m.mkv"
    for x in "$W/$B.mp4" "$W/$B-m.mkv"; do
        ffmpeg -v error -i "$x" -map 0:v -f framemd5 - | grep -v '^#' | awk '{print $NF}' | md5sum
    done | uniq | wc -l | grep -qx 1 && echo "avio_mem: decoded pictures identical"
    $B/resample "$W/$B.mp4" 16000 mono > "$W/o.pcm"
    echo "resample: $(( $(stat -c %s "$W/o.pcm") / 2 )) samples at 16 kHz"
    $B/bsf "$W/$B.mp4" "$W/$B.h264"
    ffprobe -v error -show_entries stream=codec_name,width -of compact "$W/$B.h264"
    $B/logcb "$W/$B.mp4" verbose h264 2>&1 | head -4
    ffmpeg -v error -y -i "$W/$B.mp4" -c copy -bsf:v noise=amount=20000 "$W/bad.mkv"
    $B/logcb "$W/bad.mkv" warning 2> "$W/log.json"; head -4 "$W/log.json"
    jq -r '[.level,.component]|join(" ")' < "$W/log.json" | sort | uniq -c
done
valgrind -q --error-exitcode=9 --leak-check=full --errors-for-leak-kinds=definite \
    bin/avio_mem "$W/bin.mp4" "$W/v.mkv" && echo "valgrind: no error, no leak"
