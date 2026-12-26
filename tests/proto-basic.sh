#!/bin/bash
# Chapter 39: the protocol programs, on the loopback interface.
set -u; P=$PWD/examples/protocols; W=$(mktemp -d); cd "$W" || exit 1; rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
gcc -O2 -Wall -Wextra "$P/c/udp_ts.c" -o udp_ts &&
gcc -O2 -Wall -Wextra "$P/c/srt_ts.c" -o srt_ts $(pkg-config --cflags --libs srt) &&
g++ -std=c++23 -O2 -Wall "$P/cpp/rtp_h264.cpp" -o rtp_h264 &&
rustc -O --edition 2021 "$P/rust/rtp_fec.rs" -o rtp_fec &&
(cd "$P/go/tcpframe" && go build -o "$W/tcpframe" main.go); ok $? "compile"
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=30:duration=4 -f lavfi -i sine=duration=4 \
    -c:v libx264 -preset veryfast -b:v 1500k -g 30 -bf 0 -pix_fmt yuv420p -x264-params slices=1:sliced-threads=0 \
    -c:a aac -f mpegts in.ts
ffmpeg -v error -i in.ts -an -c:v copy in.h264
frames() { ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$1" 2>/dev/null | head -1; }
kb=$(( $(stat -c %s in.ts) * 8 / 4 / 1000 ))

echo "--- UDP unicast"; ./udp_ts recv 127.0.0.1 5000 > u.ts & sleep .3; ./udp_ts send 127.0.0.1 5000 $kb < in.ts; wait
cmp in.ts u.ts; ok $? "UDP unicast: identical file"
echo "--- UDP multicast"; ./udp_ts recv 239.1.2.3 5001 eth0 > m.ts & sleep .3; grep -A2 eth0 /proc/net/igmp | tail -1
./udp_ts send 239.1.2.3 5001 $kb < in.ts; wait
cmp in.ts m.ts; ok $? "UDP multicast: identical file"
echo "--- RTP H.264, no loss"; ./rtp_h264 recv 5002 > r.h264 & sleep .3; ./rtp_h264 send 127.0.0.1 5002 30 < in.h264; wait
[ "$(frames r.h264)" = 120 ]; ok $? "RTP: 120 frames decoded"
echo "--- RTP H.264, 2 % loss"; ./rtp_h264 recv 5002 > r2.h264 & sleep .3; ./rtp_h264 send 127.0.0.1 5002 30 2 < in.h264; wait
echo "frames decoded: $(frames r2.h264)"
echo "--- RTP with FFmpeg as receiver"
printf 'v=0\no=- 0 0 IN IP4 127.0.0.1\ns=demo\nc=IN IP4 127.0.0.1\nt=0 0\nm=video 5004 RTP/AVP 96\na=rtpmap:96 H264/90000\n' > d.sdp
timeout 20 ffmpeg -v error -protocol_whitelist file,udp,rtp -i d.sdp -frames:v 60 -c copy f.mkv & sleep 1
./rtp_h264 send 127.0.0.1 5004 30 < in.h264; wait
[ "$(frames f.mkv)" -ge 59 ]; ok $? "our packets are readable by FFmpeg"
echo "--- FEC"; for l in 0 5; do ./rtp_fec recv 5006 5 150 & sleep .3; ./rtp_fec send 127.0.0.1 5006 5 $l; wait; done
echo "--- TCP"; ./tcpframe recv 127.0.0.1:9000 & sleep .3; ./tcpframe send 127.0.0.1:9000 -n 120; wait
echo "--- SRT, encrypted"; export SRT_PASS=correct-horse-battery
./srt_ts recv 5008 120 > s.ts & sleep .5; ./srt_ts send 127.0.0.1 5008 120 $kb < in.ts; wait
cmp in.ts s.ts; ok $? "SRT: identical file"
SRT_PASS=wrong-password-here ./srt_ts recv 5009 120 > x.ts & p=$!; sleep .5; ./srt_ts send 127.0.0.1 5009 120 $kb < in.ts; kill $p 2>/dev/null; wait
echo "--- UDP-Lite"; python3 "$P/python/udplite.py"; ok $? "UDP-Lite"
echo "--- STUN"; python3 "$P/python/stun.py" serve 3478 & sleep .4; python3 "$P/python/stun.py" 127.0.0.1 3478; ok $? "STUN"; wait
exit $rc
