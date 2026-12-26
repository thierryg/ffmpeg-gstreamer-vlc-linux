#!/bin/bash
# Chapter 41: remove the delays of a default chain one by one; key-frame size; CPU competition.
set -u; part=${1:-all}; . examples/low-latency/lib.sh; N=240
TS=(-f mpegts); TSL=(-f mpegts -flush_packets 1 -muxdelay 0 -muxpreload 0); D=(-hide_banner -nostdin -v error)
RAWOUT=(-fps_mode passthrough -flush_packets 1 -f rawvideo -pix_fmt yuv420p -)
P=6100
run() { # sender options -- receiver input options -- output options
    local s=() r=(); P=$((P+1)); while [ "$1" != -- ]; do s+=("$1"); shift; done; shift
    while [ "$1" != -- ]; do r+=("$1"); shift; done; shift
    (timeout 28 ffmpeg "${r[@]}" -i "udp://127.0.0.1:$P?timeout=3500000&buffer_size=2000000" "$@" | read_stamps) & sleep .8
    gen | ffmpeg "${RAW[@]}" -i - "${s[@]}" "udp://127.0.0.1:$P?pkt_size=1316"; wait; }
E1=(-c:v libx264 -preset veryfast -b:v 4M -pix_fmt yuv420p -g 60)
if [ "$part" != two ]; then
median "1 all defaults" run "${E1[@]}" "${TS[@]}" -- "${D[@]}" -- "${RAWOUT[@]}"
median "2 + tune zerolatency" run "${E1[@]}" -tune zerolatency "${TS[@]}" -- "${D[@]}" -- "${RAWOUT[@]}"
median "3 + short probe, nobuffer" run "${E1[@]}" -tune zerolatency "${TSL[@]}" -- "${D[@]}" -fflags nobuffer -probesize 100000 -analyzeduration 0 -- "${RAWOUT[@]}"
median "4 + decoder: one thread" run "${E1[@]}" -tune zerolatency "${TSL[@]}" -- "${LOW[@]}" -- "${RAWOUT[@]}"
median "5 + output: one thread" run "${E1[@]}" -tune zerolatency "${TSL[@]}" -- "${LOW[@]}" -- "${OUT[@]}"
fi
if [ "$part" != one ]; then
echo "=== size of the largest picture, 4 Mbit/s"; T=$(mktemp -d)
e() { local n=$1; shift; ffmpeg "${D[@]}" -f lavfi -i "testsrc2=size=1280x720:rate=30:duration=10,noise=alls=12:allf=t" -pix_fmt yuv420p -c:v libx264 -preset veryfast -tune zerolatency -b:v 4M "$@" "$T/$n.mp4"; }
e abr -g 60 & e vbv-1s -g 60 -maxrate 4M -bufsize 4M & wait
e vbv-100ms -g 60 -maxrate 4M -bufsize 400k & e vbv-33ms -g 60 -maxrate 4M -bufsize 133k & wait
e intra-refresh-100ms -g 60 -maxrate 4M -bufsize 400k -x264-params intra-refresh=1
python3 examples/low-latency/python/frame_sizes.py 6 "$T"/{abr,vbv-1s,vbv-100ms,vbv-33ms,intra-refresh-100ms}.mp4
echo "=== competition for one CPU"; W=640 H=360; . examples/low-latency/lib.sh; c=$(($(nproc)-1))
one() { gen | taskset -c $c ffmpeg "${RAW[@]}" -i - "${E1[@]}" -tune zerolatency "${TSL[@]}" - | taskset -c $c ffmpeg "${LOW[@]}" -f mpegts -i - "${OUT[@]}" | read_stamps; }
median "chain alone" one
for i in 1 2 3 4; do taskset -c $c sh -c 'while :; do :; done' & K="${K:-} $!"; done
median "with 4 busy programs" one
renice -n 19 -p $K > /dev/null; median "the 4 programs with nice 19" one
kill $K
fi
