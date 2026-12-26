#!/bin/bash
# One publisher, every protocol: MediaMTX as a test server. Downloads the release at run time.
V=${MEDIAMTX_VERSION:-$(curl -fsSLI -o /dev/null -w '%{url_effective}' https://github.com/bluenviron/mediamtx/releases/latest | sed 's|.*/v||')}
cd "$(mktemp -d)" || exit 1; rc=0
curl -fsSL "https://github.com/bluenviron/mediamtx/releases/download/v$V/mediamtx_v${V}_linux_amd64.tar.gz" | tar xz || exit 1
echo "MediaMTX $V"
has() { case "$1" in *h264*) echo "PASS $2: $1";; *) echo "FAIL $2: $1"; rc=1;; esac; }
probe() { timeout 12 ffprobe -v fatal -show_entries stream=codec_name -of csv=p=0 "$@" 2>/dev/null | sort -u | tr '\n' ' '; }
./mediamtx > log 2>&1 & sleep 1
IN=(-re -f lavfi -i testsrc2=size=640x360:rate=30 -f lavfi -i sine=440:r=48000 -c:v libx264 -preset veryfast -tune zerolatency -profile:v baseline -pix_fmt yuv420p -g 30 -c:a libopus -ac 2)
ffmpeg -v error -t 40 "${IN[@]}" -f rtsp -rtsp_transport tcp rtsp://127.0.0.1:8554/cam &
sleep 3
has "$(probe -rtsp_transport tcp rtsp://127.0.0.1:8554/cam)" "RTSP publish -> RTSP read"
has "$(probe 'srt://127.0.0.1:8890?streamid=read:cam')" "RTSP publish -> SRT read"
has "$(probe http://127.0.0.1:8888/cam/index.m3u8)" "RTSP publish -> HLS read"
ffmpeg9 -v error -t 12 "${IN[@]}" -f whip http://127.0.0.1:8889/web/whip & sleep 5
has "$(probe -rtsp_transport tcp rtsp://127.0.0.1:8554/web)" "WHIP publish (FFmpeg 9) -> RTSP read"
grep -iE 'is publishing|is reading' log | cut -d' ' -f3- | sed 's/[0-9a-f]\{8\}//; s/:[0-9]\{5\}//' | sort | uniq -c
kill $(jobs -p); exit $rc
