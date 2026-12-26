#!/bin/bash
# Chapter 46: RTP statistics and latency measurement, in six languages. Loopback only.
set -u; N=$PWD/examples/cookbook/network; W=$(mktemp -d); rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
"$N/build.sh" rtp "$W/rtp" & a=$!; "$N/build.sh" latency "$W/lat" & b=$!; wait $a; ok $? "build rtp"; wait $b; ok $? "build latency"
cd "$W" || exit 1; L=(c cpp go rust python nodejs)
echo "--- the same bad network for each receiver: 500 packets, 10 lost, 9 late"
i=0; for l in "${L[@]}"; do i=$((i + 1))
    (python3 "$N/impair.py" $((6000 + i)) $((6100 + i)) & rtp/$l recv $((6100 + i)) > r.$l & r=$!; sleep .7
     rtp/${L[$((i % 6))]} send 127.0.0.1 $((6000 + i)) 500; wait $r) & done; wait
for l in "${L[@]}"; do printf '%-7s %s\n' $l "$(cat r.$l)"; grep -q 'received 490, lost 10 (2.00 %), reordered 9,' r.$l; ok $? "statistics in $l"; done
echo "--- interoperability"
i=0; for l in "${L[@]}"; do i=$((i + 1))
    (rtp/$l recv $((6200 + i)) 90000 > f.$l & r=$!; sleep .7
     ffmpeg -v error -re -f lavfi -i testsrc2=size=320x180:rate=30:duration=3 -c:v libx264 -preset ultrafast -tune zerolatency \
         -pix_fmt yuv420p -f rtp rtp://127.0.0.1:$((6200 + i)) > /dev/null; wait $r) & 
    (timeout 6 gst-launch-1.0 -q udpsrc port=$((6300 + i)) caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=L16,channels=1,payload=96" \
         ! rtpL16depay ! audioconvert ! audio/x-raw,format=S16LE ! wavenc ! filesink location=g.$l.wav & g=$!; sleep .7
     rtp/$l send 127.0.0.1 $((6300 + i)) 300; sleep .3; kill -INT $(pgrep -P $g); wait $g) 2>/dev/null & done; wait
for l in "${L[@]}"; do echo "FFmpeg H.264 -> $l: $(cat f.$l)"; grep -q 'lost 0 ' f.$l; ok $? "FFmpeg to $l"
    f=$(sox -t raw -r 48000 -e signed -b 16 -c 1 <(tail -c +45 g.$l.wav) -n stat 2>&1 | awk '/Rough/{print $3}')
    echo "$l -> GStreamer: tone of $f Hz"; [ "${f:-0}" -ge 990 ] && [ "$f" -le 1010 ]; ok $? "$l to GStreamer"; done
echo "--- latency: the server clock is wrong by 250 ms"
i=0; for l in "${L[@]}"; do i=$((i + 1))
    CLOCK_SKEW_MS=250 lat/$l serve $((6400 + i)) & s=$!; sleep .6; echo "$l server, ${L[$((i % 6))]} client"
    lat/${L[$((i % 6))]} probe 127.0.0.1 $((6400 + i)) 300 | tee o; kill $s; wait $s 2>/dev/null
    grep -qE 'clock offset (249\.[5-9]|250\.[0-4])' o; ok $? "offset with $l server"; done
exit $rc
