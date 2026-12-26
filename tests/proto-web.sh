#!/bin/bash
# Chapter 39: WebSocket, QUIC, RTSP. aioquic is installed from PyPI for this test.
set -u; P=$PWD/examples/protocols; W=$(mktemp -d); cd "$W" || exit 1; rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
echo "--- WebSocket"
ffmpeg -v error -re -f lavfi -i testsrc2=size=640x360:rate=30:duration=6 -c:v libx264 -profile:v baseline \
    -preset ultrafast -tune zerolatency -g 30 -pix_fmt yuv420p \
    -movflags +frag_every_frame+empty_moov+default_base_moof -f mp4 - | node "$P/nodejs/ws-media.mjs" serve 8090 &
sleep 2; node "$P/nodejs/ws-media.mjs" pull 8090 3 > ws.mp4; wait
n=$(ffprobe -v error -count_packets -show_entries stream=nb_read_packets -of csv=p=0 ws.mp4); echo "packets received in 3 s: $n"
[ "${n:-0}" -gt 70 ]; ok $? "WebSocket: playable fragmented MP4"
echo "--- QUIC"; python3 -m venv v && v/bin/pip -q install aioquic
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout k.pem -out c.pem -days 2 -subj /CN=localhost 2>/dev/null
v/bin/python "$P/python/quic_media.py" c.pem k.pem; ok $? "QUIC streams"
echo "--- RTSP"; cat > srv.py <<'S'
import gi
gi.require_version("Gst", "1.0"); gi.require_version("GstRtspServer", "1.0")
from gi.repository import Gst, GstRtspServer, GLib
Gst.init(None); s = GstRtspServer.RTSPServer(service="8554"); f = GstRtspServer.RTSPMediaFactory(shared=True)
f.set_launch("( videotestsrc is-live=true ! video/x-raw,width=320,height=240,framerate=30/1 ! x264enc tune=zerolatency key-int-max=30 ! rtph264pay name=pay0 pt=96 )")
s.get_mount_points().add_factory("/live", f); s.attach(None); GLib.MainLoop().run()
S
python3 srv.py & srv=$!; sleep 1.5; timeout 20 python3 "$P/python/rtsp_client.py" rtsp://127.0.0.1:8554/live 200; ok $? "RTSP client"
kill $srv
exit $rc
