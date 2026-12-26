#!/bin/bash
# make-failures.sh DIR: provoke real failures of FFmpeg, GStreamer, VLC and PipeWire, keep the logs.
set -u
D=$1; mkdir -p "$D"
export GST_DEBUG_NO_COLOR=1 LC_ALL=C
FF="ffmpeg -nostdin -hide_banner -v repeat+level+info"
{   # FFmpeg: device, codec, pixel format, damaged file, permission
    $FF -vaapi_device /dev/dri/renderD190 -f lavfi -i testsrc2=d=1 -vf format=nv12,hwupload -c:v h264_vaapi -f null -
    $FF -f lavfi -i testsrc2=d=1 -c:v h264_nvenc -f null -
    $FF -f lavfi -i testsrc2=d=1,format=yuv420p10le -c:v libx264 -profile:v high -f null -
    ffmpeg -nostdin -v error -y -f lavfi -i testsrc2=d=2 -pix_fmt yuv420p -c:v libx264 -g 10 -f mpegts "$D/x.ts"
    python3 -c "
import sys; p=sys.argv[1]; b=bytearray(open(p,'rb').read())
for i in range(len(b)//3, len(b)//3+4000, 7): b[i]^=0x5a
open(p,'wb').write(b)" "$D/x.ts"
    $FF -i "$D/x.ts" -f null -
    touch "$D/no.mp4"; chmod 000 "$D/no.mp4"; $FF -i "$D/no.mp4" -f null -
    chmod 600 "$D/no.mp4"
} > "$D/ffmpeg.log" 2>&1
{   # GStreamer: caps, missing device, missing element, late frames
    G="timeout 8 gst-launch-1.0"
    export GST_DEBUG=3
    $G videotestsrc num-buffers=3 ! video/x-raw,format=I420 ! identity ! video/x-raw,format=NV12 ! fakesink
    $G filesrc location="$D/x.ts" ! decodebin ! audioconvert ! fakesink
    $G v4l2src device=/dev/video99 ! fakesink
    $G videotestsrc ! nosuchencoder ! fakesink
    $G -m videotestsrc num-buffers=60 is-live=true ! identity sleep-time=60000 ! fakesink sync=true qos=true max-lateness=20000000
} > "$D/gstreamer.log" 2>&1
timeout 15 cvlc -vv --no-color --play-and-exit --vout=dummy --aout=dummy /tmp/absent.mp4 "$D/x.ts" vlc://quit > "$D/vlc.log" 2>&1
rm -f "$D/x.ts" "$D/no.mp4"
# packet loss: a relay drops 5 % of the RTP packets
python3 - "$D" <<'P' &
import random, select, socket, sys, time
r = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); r.bind(("127.0.0.1", 6000)); random.seed(2)
end = time.time() + 9
while time.time() < end:
    if select.select([r], [], [], .2)[0]:
        b = r.recv(2048)
        if random.random() > .05: r.sendto(b, ("127.0.0.1", 6100))
P
printf 'v=0\no=- 0 0 IN IP4 127.0.0.1\ns=x\nc=IN IP4 127.0.0.1\nt=0 0\nm=video 6100 RTP/AVP 96\na=rtpmap:96 H264/90000\na=fmtp:96 packetization-mode=1\n' > "$D/x.sdp"
timeout 8 $FF -protocol_whitelist file,udp,rtp -i "$D/x.sdp" -t 4 -f null - > "$D/rtp-loss.log" 2>&1 &
sleep 1
ffmpeg -nostdin -v error -re -f lavfi -i testsrc2=d=6 -pix_fmt yuv420p -c:v libx264 -g 15 -bf 0 -b:v 3M -f rtp 'rtp://127.0.0.1:6000?pkt_size=1200' > /dev/null 2>&1
wait; rm -f "$D/x.sdp"
wc -l "$D"/*.log
