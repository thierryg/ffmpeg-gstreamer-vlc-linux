#!/bin/bash
# Chapter 44: start time of "probe" and throughput of "frames", best of several runs, one after the other.
set -u; . tests/cookbook-lib.sh; L=${LANGS:-c cpp go rust python node}
for l in $L; do (build $l frames >/dev/null 2>&1; [ $l = c ] || [ $l = cpp ] && build $l probe) & done; wait
[[ $L = *rust* ]] && build rust probe
[[ $L = *go* ]] && (export PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig CGO_LDFLAGS=-Wl,-rpath,/opt/ffmpeg9/lib; cd "$T/gosrc" && go build -o "$T/gobin/" ./probe)
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30 -t 20 -c:v libx264 -preset ultrafast -pix_fmt yuv420p "$T/long.mp4"
for l in $L; do
    p=$(command_of $l probe); f=$(command_of $l frames); best=99999
    for i in 1 2 3 4 5 6 7 8; do s=$(date +%s%N); $p "$T/long.mp4" > /dev/null; t=$(( ($(date +%s%N)-s)/1000000 )); [ $t -lt $best ] && best=$t; done
    v=$(for i in 1 2 3; do $f "file://$T/long.mp4" -; done | awk '{if ($3>m) m=$3} END{print m}')
    echo "$l: probe $best ms, frames $v frames/s"; [ -n "$v" ] || rc=1
done
exit $rc
