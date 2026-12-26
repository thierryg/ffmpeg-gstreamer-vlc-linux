#!/bin/bash
# Chapter 44, task 3: hardware encoder with fallback, on the GPUs of the host, then without them.
set -u; . tests/cookbook-lib.sh; L=${LANGS:-c cpp go rust python node}
for l in $L; do (build $l hwpick; echo $? > "$T/b-$l") & done; wait
for l in $L; do
    echo "--- $l"; h=$(command_of $l hwpick); [ "$(cat "$T/b-$l")" = 0 ]; ok $? "$l build"
    $h "$T/$l.h264"; r=$?; n=$(ffprobe -v error -count_packets -show_entries stream=nb_read_packets -of csv=p=0 "$T/$l.h264" | head -1); echo "$n frames"
    [ $r = 0 ] && [ "$n" = 90 ]; ok $? "$l: best encoder"
    VAAPI_DEVICE=/dev/dri/none $h "$T/$l-2.h264" h264_vaapi h264_nothing libx264 | tee "$T/o"; grep -q 'selected libx264' "$T/o"; ok $? "$l: fallback to software"
done
exit $rc
