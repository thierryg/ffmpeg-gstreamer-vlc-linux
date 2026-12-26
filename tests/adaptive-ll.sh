#!/bin/bash
# Chapters 40 and 41: Low-Latency HLS origin and client, latency compared with ordinary HLS.
set -u; . examples/low-latency/lib.sh; A=$PWD/examples/adaptive; T=$(mktemp -d)
(cd "$A/go/llorigin" && go vet main.go && go build -o /tmp/llorigin main.go) || exit 1
ENC=(-c:v libx264 -preset veryfast -tune zerolatency -b:v 3M -g 60 -keyint_min 60 -sc_threshold 0 -pix_fmt yuv420p)
gen 420 | ffmpeg "${RAW[@]}" -i - "${ENC[@]}" -movflags +frag_every_frame+empty_moov+default_base_moof -f mp4 -flush_packets 1 - |
    /tmp/llorigin -addr 127.0.0.1:8080 -part 0.2 -segment 2 & sleep 5
curl -s http://127.0.0.1:8080/live.m3u8 | tail -22
curl -s -o /dev/null -w 'blocking reload: %{time_total} s\n' "http://127.0.0.1:8080/live.m3u8?_HLS_msn=$(curl -s http://127.0.0.1:8080/live.m3u8 | grep -oP 'HINT.*part\K[0-9]+')&_HLS_part=9"
python3 "$A/python/playlist_check.py" http://127.0.0.1:8080/live.m3u8 --media; r=$?
node "$A/nodejs/ll-client.mjs" http://127.0.0.1:8080/live.m3u8 5 2>$T/log | ffmpeg "${LOW[@]}" -f mp4 -i - "${OUT[@]}" | read_stamps
cat $T/log; timeout 20 ffmpeg -hide_banner -v error -i http://127.0.0.1:8080/live.m3u8 -c copy -f null - ; echo "ffmpeg plays the LL-HLS playlist: rc=$?"
wait
echo "--- ordinary HLS, segments of 2 s"; mkdir "$T/h"; (cd "$T/h" && exec python3 -m http.server 8001 >/dev/null 2>&1) & S=$!
gen 420 | ffmpeg "${RAW[@]}" -i - "${ENC[@]}" -f hls -hls_time 2 -hls_list_size 6 -hls_flags delete_segments+independent_segments "$T/h/l.m3u8" & sleep 9
timeout 12 ffmpeg "${LOW[@]}" -re -i http://127.0.0.1:8001/l.m3u8 "${OUT[@]}" | read_stamps
kill $S; wait; exit $r
