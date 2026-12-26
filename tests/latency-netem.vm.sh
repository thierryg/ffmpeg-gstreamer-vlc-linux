#!/bin/bash
# Chapters 39 and 41: protocols on a network with 40 ms of round trip and packet loss (VM).
set -u; W=640 H=360 N=300; . examples/low-latency/lib.sh; . examples/protocols/netns-lab.sh
X264=(-c:v libx264 -preset ultrafast -tune zerolatency -b:v 2M -maxrate 2M -bufsize 200k -g 30 -pix_fmt yuv420p)
TS=(-f mpegts -flush_packets 1 -muxdelay 0 -muxpreload 0)
export -f gen read_stamps; export W H FPS N
one() { # NAME SENDER_URL RECEIVER_URL
    local name=$1 out
    rx timeout 20 ffmpeg "${LOW[@]}" -f mpegts -i "$3" "${OUT[@]}" 2>/dev/null > >(read_stamps 2>/tmp/o) & local p=$!
    sleep .8; gen | tx timeout 18 ffmpeg "${RAW[@]}" -i - "${X264[@]}" "${TS[@]}" "$2" 2>/dev/null; wait $p; sleep .4
    out=$(cat /tmp/o); printf '%-22s %s\n' "$name" "${out:-no frame}"
}
part=${PART:-1}
if [ "$part" = 1 ]; then L="0 1"; else L="5"; fi
for loss in $L; do
    impair 20 0 "$loss"; echo "== RTT 40 ms, loss $loss %"
    one "UDP" "udp://10.0.0.2:7000?pkt_size=1316" "udp://10.0.0.2:7000?timeout=2500000&buffer_size=4000000"
    one "SRT 80 ms (2 RTT)" "srt://10.0.0.2:7001?latency=80000&pkt_size=1316" "srt://:7001?mode=listener&latency=80000"
    one "SRT 160 ms (4 RTT)" "srt://10.0.0.2:7002?latency=160000&pkt_size=1316" "srt://:7002?mode=listener&latency=160000"
    one "TCP" "tcp://10.0.0.2:7003?tcp_nodelay=1" "tcp://0.0.0.0:7003?listen=1"
done
