#!/bin/bash
# Chapter 46: HLS and DASH reader in six languages, with a local HTTP server.
set -u; N=$PWD/examples/cookbook/network; W=$(mktemp -d); rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
"$N/build.sh" manifest "$W/m" & b=$!; cd "$W" || exit 1; mkdir www; L=(c cpp go rust python nodejs)
ffmpeg -v error -f lavfi -i testsrc2=size=1280x720:rate=30:duration=12 -f lavfi -i sine=duration=12 \
    -filter_complex '[0:v]split=3[a][b][c];[a]null[v0];[b]scale=960:540[v1];[c]scale=640:360[v2]' -map '[v0]' -map '[v1]' -map '[v2]' -map 1:a \
    -c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 60 -sc_threshold 0 -b:v:0 3000k -maxrate:v:0 3000k -bufsize:v:0 3000k \
    -b:v:1 1500k -maxrate:v:1 1500k -bufsize:v:1 1500k -b:v:2 600k -maxrate:v:2 600k -bufsize:v:2 600k -c:a aac \
    -f dash -seg_duration 2 -hls_playlist 1 -adaptation_sets "id=0,streams=v id=1,streams=a" www/live.mpd
grep -A1 STREAM-INF www/master.m3u8
python3 -m http.server -d www -b 127.0.0.1 8070 > /dev/null 2>&1 & h=$!; wait $b; ok $? "build"
for man in master.m3u8 live.mpd; do for kbps in 2600 100; do
    want=$([ $kbps = 2600 ] && echo 960 || echo 640); echo "--- $man, throughput $kbps kbit/s"
    for l in "${L[@]}"; do
        o=$(m/$l http://127.0.0.1:8070/$man $kbps 3 $l.mp4 2>&1)
        p=$(ffprobe -v error -count_packets -show_entries stream=width,nb_read_packets -of csv=p=0 $l.mp4 2>&1 | head -1)
        [ "$p" = "$want,180" ]; ok $? "$l: $o -> $p"
    done; done; done
kill $h; exit $rc
