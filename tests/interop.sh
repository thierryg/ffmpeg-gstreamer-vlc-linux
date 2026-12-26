#!/bin/bash
# Ways to connect FFmpeg, GStreamer and VLC (chapter 18).
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; rc=0; T=$(mktemp -d); R=$PWD
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
frames() { ffprobe -v error -count_packets -select_streams v -show_entries stream=codec_name,width,height,nb_read_packets -of csv=p=0 "$1" | head -1; }
cd "$T" || exit 1
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=25 -f lavfi -i sine=440:r=48000 -t 4 -c:v libx264 -pix_fmt yuv420p -g 25 -c:a aac in.mp4
F=(videotestsrc num-buffers=100 ! "video/x-raw,format=I420,width=640,height=360,framerate=25/1")

gst-launch-1.0 -q "${F[@]}" ! y4menc ! fdsink fd=3 3>&1 >/dev/null 2>/dev/null | ffmpeg -v error -y -i - -c:v libx264 a1.mkv; frames a1.mkv; [ "$(frames a1.mkv)" = h264,640,360,100 ]; ok $? "GStreamer -> Y4M pipe -> ffmpeg"
ffmpeg -v error -i in.mp4 -an -f yuv4mpegpipe - | gst-launch-1.0 -q fdsrc fd=0 ! y4mdec ! x264enc ! h264parse ! matroskamux ! filesink location=a2.mkv; frames a2.mkv; [ "$(frames a2.mkv)" = h264,640,360,100 ]; ok $? "ffmpeg -> Y4M pipe -> GStreamer"
ffmpeg -v error -i in.mp4 -c copy -f matroska - | gst-launch-1.0 -q fdsrc fd=0 ! matroskademux name=d d.video_0 ! queue ! h264parse ! mp4mux name=m ! filesink location=a3.mp4 d.audio_0 ! queue ! aacparse ! m.; frames a3.mp4; [ "$(frames a3.mp4)" = h264,640,360,100 ]; ok $? "ffmpeg -> Matroska pipe -> GStreamer, both streams"
ffmpeg -v error -i in.mp4 -c:v rawvideo -c:a pcm_s16le -f nut - | ffmpeg -v error -y -f nut -i - -c:v libx264 -c:a aac a4.mkv; [ "$(frames a4.mkv)" = h264,640,360,100 ]; ok $? "ffmpeg -> NUT pipe (raw video and audio) -> ffmpeg"
ffmpeg -v error -i in.mp4 -c copy -f mpegts - | timeout 20 cvlc -q - --sout '#std{access=file,mux=mkv,dst=a5.mkv}' vlc://quit 2>/dev/null; frames a5.mkv; [ -s a5.mkv ]; ok $? "ffmpeg -> TS pipe -> VLC"
timeout 20 cvlc -q in.mp4 --sout '#std{access=file,mux=ts,dst=-}' vlc://quit 2>/dev/null | ffmpeg -v error -y -i - -c copy a6.mkv; frames a6.mkv; [ -s a6.mkv ]; ok $? "VLC -> TS pipe -> ffmpeg"
mkfifo v.fifo a.fifo
# One writer process per FIFO. A single ffmpeg with both outputs waits for the reader of a.fifo
# while the reader waits for the first bytes of v.fifo: deadlock.
ffmpeg -v error -y -i in.mp4 -map 0:v -f yuv4mpegpipe v.fifo &
ffmpeg -v error -y -i in.mp4 -map 0:a -f s16le -ar 48000 -ac 1 a.fifo &
timeout 20 ffmpeg -v error -y -thread_queue_size 64 -i v.fifo -thread_queue_size 64 -f s16le -ar 48000 -ac 1 -i a.fifo -c:v libx264 -c:a libopus a7.mkv; kill $(jobs -p) 2>/dev/null; wait; [ "$(frames a7.mkv)" = h264,640,360,100 ]; ok $? "two FIFOs, video and audio"

C='video/x-raw,format=I420,width=640,height=360,framerate=25/1'
timeout 12 gst-launch-1.0 -q videotestsrc is-live=true ! "$C" ! shmsink socket-path=shm.sock shm-size=20000000 wait-for-connection=true sync=false &
sleep 1; timeout 10 gst-launch-1.0 -q shmsrc socket-path=shm.sock is-live=true do-timestamp=true num-buffers=50 ! "$C" ! x264enc ! h264parse ! matroskamux ! filesink location=b1.mkv; frames b1.mkv; [ "$(frames b1.mkv | cut -d, -f1-3)" = h264,640,360 ]; ok $? "shmsink -> shmsrc between two processes"; kill %1 2>/dev/null; wait
timeout 12 gst-launch-1.0 -q videotestsrc is-live=true ! "$C" ! unixfdsink socket-path=u.sock &
sleep 1; timeout 10 gst-launch-1.0 -q unixfdsrc socket-path=u.sock num-buffers=50 ! x264enc ! h264parse ! matroskamux ! filesink location=b2.mkv; frames b2.mkv; [ "$(frames b2.mkv | cut -d, -f1-3)" = h264,640,360 ]; ok $? "unixfdsink -> unixfdsrc, caps are transmitted"; kill %1 2>/dev/null; wait
timeout 12 gst-launch-1.0 -q videotestsrc is-live=true ! "$C" ! x264enc tune=zerolatency key-int-max=25 ! mpegtsmux alignment=7 ! udpsink host=127.0.0.1 port=7000 &
sleep 1; timeout 10 ffmpeg -v error -y -i 'udp://127.0.0.1:7000?fifo_size=50000' -t 2 -c copy b3.mkv 2>/dev/null; frames b3.mkv; [ -s b3.mkv ]; ok $? "GStreamer -> UDP -> ffmpeg"; kill %1 2>/dev/null; wait

cd "$R" || exit 1; E=examples/interop
gcc -O2 -Wall -Wextra $E/gst_to_libav.c -o "$T/g2l" $(pkg-config --cflags --libs gstreamer-app-1.0 gstreamer-video-1.0 libavcodec libavformat libavutil) && timeout 30 "$T/g2l" "$T/c1.mkv" 2>/dev/null; frames "$T/c1.mkv"; [ "$(frames "$T/c1.mkv")" = h264,1280,720,120 ]; ok $? "appsink -> libavcodec without copy"
gcc -O2 -Wall -Wextra $E/vlc_to_gst.c -o "$T/v2g" $(pkg-config --cflags --libs libvlc gstreamer-app-1.0 gstreamer-video-1.0) && timeout 30 "$T/v2g" "$T/in.mp4" "videoflip method=clockwise ! x264enc ! h264parse ! matroskamux ! filesink location=$T/c2.mkv"; frames "$T/c2.mkv"; [ "$(frames "$T/c2.mkv" | cut -d, -f1-3)" = h264,360,640 ]; ok $? "LibVLC -> appsrc -> GStreamer"

# PipeWire: a private session
dbus-run-session -- bash -c 'pipewire & sleep .7; wireplumber & sleep 1.5
  timeout 10 gst-launch-1.0 -q videotestsrc is-live=true ! video/x-raw,format=YUY2,width=640,height=360,framerate=25/1 ! pipewiresink mode=provide stream-properties="props,media.class=Video/Source,node.name=demo-cam" & sleep 1.5
  pw-cli ls Node | grep -A3 -B6 demo-cam | grep -E "node.name|media.class"
  timeout 8 gst-launch-1.0 -q pipewiresrc target-object=demo-cam num-buffers=50 ! videoconvert ! x264enc ! h264parse ! matroskamux ! filesink location='"$T"'/d.mkv
  kill $(jobs -p)' 2>/dev/null; frames "$T/d.mkv"; [ -s "$T/d.mkv" ]; ok $? "PipeWire video node between two processes"
exit $rc
