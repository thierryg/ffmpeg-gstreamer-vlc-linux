#!/bin/bash
# Streaming between the three frameworks on the loopback interface (chapter 17).
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; rc=0; R=$PWD; T=$(mktemp -d); cd "$T" || exit 1
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
probe() { timeout 8 ffprobe -v fatal -show_entries stream=codec_name -of csv=p=0 "$@" 2>/dev/null | sort -u | tr '\n' ' '; }
stop() { kill $(jobs -p) 2>/dev/null; wait 2>/dev/null; }
has() { case "$1" in *h264*) true;; *) false;; esac; ok $? "$2: $1"; }
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=25 -f lavfi -i sine=440:r=48000 -t 20 -c:v libx264 -pix_fmt yuv420p -g 25 -bf 0 -c:a aac in.mp4
X264="x264enc tune=zerolatency speed-preset=veryfast bitrate=1000 key-int-max=30"
CAM="videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=30/1"

part1() {
cvlc -q in.mp4 --sout '#rtp{dst=127.0.0.1,port=5004,mux=ts}' 2>/dev/null & sleep 1.5; has "$(probe rtp://127.0.0.1:5004)" "VLC RTP/TS -> ffmpeg"; stop
cvlc -q in.mp4 --sout '#rtp{sdp=rtsp://127.0.0.1:8554/live}' 2>/dev/null & sleep 1.5; has "$(probe -rtsp_transport udp rtsp://127.0.0.1:8554/live)" "VLC RTSP server -> ffmpeg (UDP)"
timeout 5 ffprobe -v error -rtsp_transport tcp rtsp://127.0.0.1:8554/live 2>&1 | grep -q 461; ok $? "VLC RTSP server refuses TCP interleaving (461)"; stop
cvlc -q in.mp4 --sout '#std{access=http,mux=ts,dst=127.0.0.1:8080/live}' 2>/dev/null & sleep 1.5; has "$(probe http://127.0.0.1:8080/live)" "VLC HTTP/TS -> ffmpeg"; stop
ffmpeg -v fatal -re -i in.mp4 -c copy -f mpegts 'srt://127.0.0.1:9001?mode=listener&latency=200000' & sleep 1; timeout 5 cvlc -q srt://127.0.0.1:9001 --sout '#std{access=file,mux=ts,dst=v.ts}' 2>/dev/null; has "$(probe v.ts)" "ffmpeg SRT listener -> VLC"; stop
}
part2() {
timeout 8 ffmpeg -v fatal -y -listen 1 -i rtmp://127.0.0.1:1935/live/k -t 3 -c copy r.mp4 & sleep 1; timeout 6 ffmpeg -v fatal -re -i in.mp4 -c copy -f flv rtmp://127.0.0.1:1935/live/k; has "$(probe r.mp4)" "ffmpeg RTMP -> ffmpeg listener"; stop
timeout 9 ffmpeg -v fatal -y -listen 1 -i rtmp://127.0.0.1:1936/live/k -t 3 -c copy r2.mp4 & sleep 1; timeout 7 gst-launch-1.0 -q $CAM ! $X264 ! h264parse ! flvmux streamable=true ! rtmp2sink location=rtmp://127.0.0.1:1936/live/k 2>/dev/null; has "$(probe r2.mp4)" "GStreamer RTMP -> ffmpeg listener"; stop
timeout 9 gst-launch-1.0 -q $CAM ! $X264 ! rtph264pay config-interval=-1 aggregate-mode=zero-latency ! udpsink host=127.0.0.1 port=5000 & 
timeout 5 gst-launch-1.0 -q -e udpsrc port=5000 caps='application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96' num-buffers=300 ! rtpjitterbuffer latency=50 ! rtph264depay ! h264parse ! mp4mux ! filesink location=g.mp4; has "$(probe g.mp4)" "GStreamer RTP -> GStreamer"
cp "$R/examples/streaming/cam.sdp" s.sdp; has "$(probe -protocol_whitelist file,udp,rtp s.sdp)" "GStreamer RTP + SDP file -> ffmpeg"; stop
ffmpeg -v fatal -re -i in.mp4 -c copy -f mpegts 'udp://239.1.1.1:5555?pkt_size=1316&localaddr=127.0.0.1&ttl=1' & sleep 1; has "$(probe 'udp://239.1.1.1:5555?localaddr=127.0.0.1')" "UDP multicast"; stop
timeout 9 ffmpeg -v fatal -y -i 'rist://@127.0.0.1:6000' -t 3 -c copy ri.ts & sleep 1; timeout 7 cvlc -q in.mp4 --sout '#std{access=rist,mux=ts,dst=127.0.0.1:6000}' 2>/dev/null; has "$(probe ri.ts)" "VLC RIST -> ffmpeg"; stop
}
part3() {
gcc -O2 -Wall -Wextra "$R/examples/streaming/rtsp_server.c" -o rs $(pkg-config --cflags --libs gstreamer-rtsp-server-1.0 gstreamer-rtsp-1.0); ok $? "rtsp_server.c compiles"
./rs 8600 >/dev/null & sleep 2; has "$(probe -rtsp_transport tcp rtsp://127.0.0.1:8600/live)" "GStreamer RTSP server -> ffmpeg (TCP)"
timeout 8 gst-launch-1.0 -q rtspsrc location=rtsp://127.0.0.1:8600/live protocols=tcp latency=100 ! rtph264depay ! h264parse ! avdec_h264 ! fakesink num-buffers=60 && ok 0 "rtspsrc receives 60 frames" || ok 1 "rtspsrc"; stop
timeout 9 gst-launch-1.0 -q $CAM ! $X264 ! h264parse config-interval=-1 ! mpegtsmux alignment=7 ! srtsink uri='srt://:9100?mode=listener' latency=120 & sleep 1.5; has "$(probe 'srt://127.0.0.1:9100?mode=caller')" "GStreamer SRT -> ffmpeg"; stop
P=0123456789abcdef; timeout 9 ffmpeg -v fatal -re -i in.mp4 -c copy -f mpegts "srt://127.0.0.1:9101?mode=listener&passphrase=$P&pbkeylen=32" & sleep 1; has "$(probe "srt://127.0.0.1:9101?passphrase=$P&pbkeylen=32")" "SRT with AES-256"; stop
timeout 9 gst-launch-1.0 -q audiotestsrc is-live=true ! audio/x-raw,rate=48000,channels=2 ! audioconvert ! rtpL24pay pt=97 min-ptime=1000000 max-ptime=1000000 ! udpsink host=239.69.0.1 port=5004 auto-multicast=true multicast-iface=lo & sleep 1; timeout 5 ffmpeg -v fatal -y -localaddr 127.0.0.1 -protocol_whitelist file,udp,rtp -i "$R/examples/streaming/aes67.sdp" -t 1 -f null - ; ok $? "L24 multicast, 1 ms packets"; stop
timeout 12 gst-launch-1.0 -q rtpbin name=b $CAM ! $X264 ! rtph264pay config-interval=-1 ! b.send_rtp_sink_0 b.send_rtp_src_0 ! udpsink host=127.0.0.1 port=5010 b.send_rtcp_src_0 ! udpsink host=127.0.0.1 port=5011 sync=false async=false udpsrc port=5012 ! b.recv_rtcp_sink_0 & 
timeout 9 gst-launch-1.0 -v rtpbin name=b latency=100 udpsrc port=5010 caps='application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96' ! b.recv_rtp_sink_0 b. ! rtph264depay ! h264parse ! avdec_h264 ! fakesink num-buffers=60 udpsrc port=5011 ! b.recv_rtcp_sink_0 b.send_rtcp_src_0 ! udpsink host=127.0.0.1 port=5012 sync=false async=false > bin.log 2>&1; ok $? "rtpbin with RTCP in both directions"; stop
timeout 20 python3 "$R/examples/streaming/webrtc_loopback.py" 4; ok $? "WebRTC loopback"
}
part1 > p1 2>&1 & part2 > p2 2>&1 & part3 > p3 2>&1 & wait; cat p1 p2 p3
! grep -q FAIL p1 p2 p3
