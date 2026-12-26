#!/bin/bash
# Chapter 44, tasks 1 and 2 in one or more languages: cookbook-media-ffmpeg.sh [c cpp go rust python node]
set -u; . tests/cookbook-lib.sh; L=${LANGS:-c cpp go rust python node}
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30 -f lavfi -i sine=440:r=48000 -t 4 -c:v libx264 -preset ultrafast -pix_fmt yuv420p \
    -c:a aac -ac 2 -metadata:s:a:0 language=eng "$T/in.mp4"
ffmpeg -v error -stream_loop 60 -i "$T/in.mp4" -c copy "$T/long.mp4"; head -c 300000 /dev/urandom > "$T/bad.mp4"
for l in $L; do
    echo "--- $l"; build $l probe convert || { ok 1 "$l build"; continue; }
    pkill -x ffmpeg; rm -f "$T"/.part* "$T"/no-*
    p=$(command_of $l probe); c=$(command_of $l convert)
    $p "$T/in.mp4" | tee "$T/o"; sed -i '1s/,[^,]*$//' "$T/o"
    printf 'mov,mp4,m4a,3gp,3g2,mj2, 4.00 s\n#0 h264 1280x720 yuv420p 30.00 fps\n#1 aac 48000 Hz 2 channels\n' | cmp - "$T/o"; ok $? "$l probe"
    $p "$T/bad.mp4"; [ $? = 1 ]; ok $? "$l probe: error status"
    s=$(date +%s%N); for i in 1 2 3 4 5; do $p "$T/in.mp4" > /dev/null; done; echo "probe: $(( ($(date +%s%N)-s)/5000000 )) ms"
    $c "$T/in.mp4" "$T/out-$l.mkv" < /dev/null 2> "$T/e"; r=$?; tr '\r' '\n' < "$T/e" | tail -2 | tr '\n' ' '; echo
    [ $r = 0 ] && [ "$(ffprobe -v error -count_packets -select_streams v -show_entries stream=nb_read_packets -of csv=p=0 "$T/out-$l.mkv")" = 120 ]; ok $? "$l convert"
    $c "$T/bad.mp4" "$T/no-$l.mkv" < /dev/null; [ $? = 1 ] && [ ! -e "$T/no-$l.mkv" ]; ok $? "$l convert: error"
    $c "$T/long.mp4" "$T/no-$l.mkv" 1 < /dev/null 2> "$T/e"; [ $? = 130 ] && [ -z "$(ls -A "$T" | grep -E 'part|no-')" ]; ok $? "$l convert: cancel"
    if [ $l != rust ]; then
        env --default-signal=INT $c "$T/long.mp4" "$T/no-$l.mkv" < /dev/null 2>/dev/null & k=$!; sleep 1.5; kill -INT $k; wait $k; r=$?; sleep .2
        [ $r = 130 ] && [ -z "$(ls -A "$T" | grep -E 'part|no-')" ] && ! pgrep -x ffmpeg >/dev/null; ok $? "$l convert: Ctrl-C"
    fi
done
exit $rc
