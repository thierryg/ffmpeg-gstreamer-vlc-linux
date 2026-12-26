#!/bin/bash
# Chapter 46: WHIP publishers in six languages against a local server. No STUN server is contacted.
# The build of libdatachannel and webrtc-rs takes most of the time.
set -u; N=$PWD/examples/cookbook/network; W=$(mktemp -d); rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
t=$SECONDS; "$N/build.sh" whip "$W/w"; ok $? "build in $((SECONDS - t)) s"; cd "$W" || exit 1
ffmpeg -v error -f lavfi -i sine=440:r=48000:d=8 -ac 2 -c:a libopus -b:a 64k tone.ogg
one() { # LANGUAGE INDEX
    local l=$1 h=$((8100 + $2)) r=$((8200 + 2 * $2)) p s
    w/whipd 127.0.0.1:$h 4 $l.ogg > $l.srv 2>&1 & s=$!; sleep .5
    if [ $l = python ]; then timeout 40 w/python tone.ogg http://127.0.0.1:$h/whip 2> $l.err & p=$!
    else LOOPBACK=1 timeout -s INT 40 w/$l $r http://127.0.0.1:$h/whip 2> $l.err & p=$!; sleep 1
         timeout 30 ffmpeg -v fatal -re -stream_loop 5 -i tone.ogg -c copy -payload_type 111 -f rtp rtp://127.0.0.1:$r > /dev/null & fi
    wait $s; kill -INT $p 2>/dev/null; kill $! 2>/dev/null
}
i=0; for l in c cpp go rust python nodejs; do i=$((i + 1)); one $l $i & done; wait
for l in c cpp go rust python nodejs; do
    f=$(ffmpeg -v error -i $l.ogg -ac 1 -f wav - 2>/dev/null | sox -t wav - -n stat 2>&1 | awk '/Rough/{print $3}')
    echo "$l: $(cat $l.srv) | $(tr '\n' ' ' < $l.err | cut -c1-150)| tone $f Hz"
    [ "${f:-0}" -ge 430 ] && [ "$f" -le 450 ]; ok $? "WHIP publisher in $l"; done
exit $rc
