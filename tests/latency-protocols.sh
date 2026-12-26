#!/bin/bash
# Chapter 41: the same video through several protocols and receiver settings, on loopback.
part=${1:-a}; set -u; . examples/low-latency/lib.sh; N=240
send() { gen | ffmpeg "${RAW[@]}" -i - "${X264[@]}" "$@"; }
both() { # RECEIVER_DELAY then sender args until --, then receiver args
    local s=() ; while [ "$1" != -- ]; do s+=("$1"); shift; done; shift
    (timeout 25 ffmpeg "$@" "${OUT[@]}" | read_stamps) & sleep .8; send "${s[@]}"; wait; }
TS=(-f mpegts -flush_packets 1 -muxdelay 0 -muxpreload 0)
udp() { both "${TS[@]}" "udp://127.0.0.1:6000?pkt_size=1316" -- "${LOW[@]}" -i "udp://127.0.0.1:6000?timeout=3000000"; }
udpdef() { both "${TS[@]}" "udp://127.0.0.1:6001?pkt_size=1316" -- -hide_banner -v error -nostdin -i "udp://127.0.0.1:6001?timeout=3000000"; }
srt() { local l=$1; both "${TS[@]}" "srt://127.0.0.1:6002?latency=$((l*1000))&pkt_size=1316" -- "${LOW[@]}" -i "srt://:6002?mode=listener&latency=$((l*1000))"; }
tcp() { both "${TS[@]}" "tcp://127.0.0.1:6003?tcp_nodelay=1" -- "${LOW[@]}" -f mpegts -i "tcp://127.0.0.1:6003?listen=1"; }
printf 'v=0\no=- 0 0 IN IP4 127.0.0.1\ns=d\nc=IN IP4 127.0.0.1\nt=0 0\nm=video 6004 RTP/AVP 96\na=rtpmap:96 H264/90000\na=fmtp:96 packetization-mode=1\n' > /tmp/d.sdp
rtp() { both -bsf:v dump_extra -f rtp "rtp://127.0.0.1:6004?pkt_size=1200" -- "${LOW[@]}" -protocol_whitelist file,udp,rtp -i /tmp/d.sdp; }
gst() { local l=$1; (timeout 14 gst-launch-1.0 -q udpsrc port=6005 caps='application/x-rtp,media=video,encoding-name=H264,payload=96,clock-rate=90000' \
      ! rtpjitterbuffer latency=$l ! rtph264depay ! avdec_h264 max-threads=1 ! videoconvert ! video/x-raw,format=I420 ! fdsink fd=1 sync=true | read_stamps) & sleep .8
      send -bsf:v dump_extra -f rtp "rtp://127.0.0.1:6005?pkt_size=1200"; wait; }
case ${1:-a} in a)
median "MPEG-TS/UDP, low-latency reader" udp
median "MPEG-TS/UDP, default reader" udpdef
median "MPEG-TS/TCP" tcp;;
b)
median "RTP/UDP, FFmpeg" rtp
median "RTP, GStreamer, jitter buffer 20" gst 20
median "RTP, GStreamer, jitter buffer 200" gst 200;;
c)
median "SRT latency 20 ms" srt 20
median "SRT latency 120 ms" srt 120
median "SRT latency 500 ms" srt 500;;
esac
