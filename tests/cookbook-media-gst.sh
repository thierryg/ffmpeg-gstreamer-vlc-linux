#!/bin/bash
# Chapter 44, tasks 4 and 5 in one or more languages (LANGS="c cpp go rust python node").
# Node.js needs libgirepository1.0-dev, libcairo2-dev and python3-setuptools; skipped without them.
set -u; . tests/cookbook-lib.sh; L=${LANGS:-c cpp go rust python node}
ffmpeg -v error -f lavfi -i sine=440:r=48000 -t 3 -metadata title="Test tone" -c:a flac "$T/in.flac"
ffmpeg -v error -f lavfi -i color=black:s=1280x720:r=30 -t 2 -c:v libx264 -preset ultrafast -pix_fmt yuv420p "$T/v.mp4"
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30 -t 20 -c:v libx264 -preset ultrafast -pix_fmt yuv420p "$T/long.mp4"
for l in $L; do
    [ $l = node ] && ! pkg-config --exists gobject-introspection-1.0 cairo && { echo "SKIP node: missing development packages"; continue; }
    echo "--- $l"; build $l record frames || { ok 1 "$l build"; continue; }
    r=$(command_of $l record); f=$(command_of $l frames)
    $r "file://$T/in.flac" "$T/a.flac" | tee "$T/o" | uniq -c; d=$(soxi -D "$T/a.flac"); echo "$d s"
    grep -q 'title: Test tone' "$T/o" && awk "BEGIN{exit !($d > 2.95 && $d < 3.05)}"; ok $? "$l record: tags and end of stream"
    $r "file://$T/in.flac" "$T/b.flac" 1.5; s=$?; d=$(soxi -D "$T/b.flac"); echo "$d s"
    flac -t -s "$T/b.flac" 2>/dev/null || sox "$T/b.flac" -n stat 2>/dev/null; [ $s = 0 ] && awk "BEGIN{exit !($d > 1.4 && $d < 2.9)}"; ok $? "$l record: time limit"
    env --default-signal=INT $r "file://$T/in.flac" "$T/c.flac" & k=$!; sleep 1.6; kill -INT $k; wait $k; s=$?; d=$(soxi -D "$T/c.flac"); echo "$d s"
    [ $s = 0 ] && awk "BEGIN{exit !($d > 0.3 && $d < 2.9)}"; ok $? "$l record: Ctrl-C"
    $r file:///nonexistent "$T/x.flac"; [ $? = 1 ]; ok $? "$l record: error status"
    timeout 40 $f "file://$T/v.mp4" "$T/n.mkv"; y=$(ffmpeg -v error -i "$T/n.mkv" -frames:v 1 -vf format=gray -f rawvideo - 2>/dev/null | od -An -tu1 -N1 | tr -d ' ')
    n=$(ffprobe -v error -count_packets -show_entries stream=nb_read_packets -of csv=p=0 "$T/n.mkv"); echo "$n frames, luma $y"
    [ "$n" = 60 ] && [ "$y" -ge 235 ]; ok $? "$l frames: negative"
    $f "file://$T/long.mp4" - ; ok $? "$l frames: speed"; timeout 40 $f file:///nonexistent - ; [ $? = 1 ]; ok $? "$l frames: error status"
done
exit $rc
