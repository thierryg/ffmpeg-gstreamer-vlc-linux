#!/bin/bash
# Commands of chapter 9. Each line runs a pipeline and checks its result.
set -u; T=$(mktemp -d); rc=0; cd "$T"
# The latency tracer is absent: it blocks with GStreamer 1.26.2 (fixed in 1.26.3). splitmuxsink sometimes
# never ends with this version; async-finalize=true avoids it. hlssink2 contains a splitmuxsink: 3 trials.
# gst-discoverer-1.0, gst-device-monitor-1.0 and gst-play-1.0 are in gstreamer1.0-plugins-base-apps
t() { local n=$1; shift; if timeout 40 bash -c "$*" > "$T/log" 2>&1; then echo "PASS $n"; else echo "FAIL $n"; tail -n 4 "$T/log"; rc=1; fi; }
probe() { echo "ffprobe -v error -show_entries stream=codec_name -of csv=p=0 $1 | tr '\n' ' ' | grep -q '$2'"; }
t mp4      "gst-launch-1.0 -e videotestsrc num-buffers=90 ! video/x-raw,format=I420,width=640,height=360,framerate=30/1 ! x264enc ! h264parse ! mux. audiotestsrc num-buffers=140 ! audio/x-raw,rate=48000 ! audioconvert ! avenc_aac ! mux. mp4mux name=mux ! filesink location=a.mp4 && $(probe a.mp4 'h264.*aac')"
t webm     "gst-launch-1.0 videotestsrc num-buffers=60 ! vp9enc deadline=1 ! queue ! mux. audiotestsrc num-buffers=90 ! opusenc ! queue ! mux. webmmux name=mux ! filesink location=b.webm && $(probe b.webm 'vp9.*opus')"
t av1      "gst-launch-1.0 videotestsrc num-buffers=30 ! video/x-raw,format=I420_10LE ! svtav1enc preset=10 ! av1parse ! matroskamux ! filesink location=c.mkv && $(probe c.mkv av1)"
t remux    "gst-launch-1.0 filesrc location=a.mp4 ! qtdemux name=d d.video_0 ! queue ! h264parse ! mux. d.audio_0 ! queue ! aacparse ! mux. matroskamux name=mux ! filesink location=d.mkv && $(probe d.mkv 'h264.*aac')"
t transcode "gst-launch-1.0 uridecodebin3 uri=file://$T/a.mp4 name=d d. ! videoconvertscale ! video/x-raw,width=320,height=180 ! queue ! x264enc ! h264parse ! mux. d. ! queue max-size-time=4000000000 max-size-buffers=0 ! audioconvert ! audioresample ! opusenc ! mux. matroskamux name=mux ! filesink location=e.mkv && $(probe e.mkv 'h264.*opus')"
t mp3      "gst-launch-1.0 filesrc location=a.mp4 ! decodebin3 ! audioconvert ! lamemp3enc target=bitrate bitrate=192 ! id3v2mux ! filesink location=f.mp3 && $(probe f.mp3 mp3)"
t image    "gst-launch-1.0 filesrc location=a.mp4 ! decodebin3 ! videoconvert ! jpegenc snapshot=true ! filesink location=g.jpg && file g.jpg | grep -q 640x360"
t frames   "gst-launch-1.0 filesrc location=a.mp4 ! decodebin3 ! videorate ! video/x-raw,framerate=1/1 ! videoconvert ! pngenc ! multifilesink location=h-%03d.png && ls h-002.png"
t fromimg  "gst-launch-1.0 multifilesrc location=h-%03d.png index=0 caps=image/png,framerate=1/1 ! pngdec ! videoconvert ! videorate ! video/x-raw,format=I420,framerate=30/1 ! x264enc ! h264parse ! mp4mux ! filesink location=i.mp4 && $(probe i.mp4 h264)"
t overlay  "gst-launch-1.0 videotestsrc num-buffers=30 ! timeoverlay ! clockoverlay halignment=right ! textoverlay text=Camera\ 1 valignment=bottom ! x264enc ! h264parse ! mp4mux ! filesink location=j.mp4"
t tee      "gst-launch-1.0 -e videotestsrc num-buffers=60 ! video/x-raw,format=I420 ! tee name=t t. ! queue ! x264enc tune=zerolatency ! h264parse ! mp4mux ! filesink location=k.mp4 t. ! queue ! videoconvertscale ! video/x-raw,width=160,height=120 ! jpegenc ! avimux ! filesink location=k.avi && $(probe k.avi mjpeg)"
t split    "gst-launch-1.0 -e videotestsrc num-buffers=180 ! video/x-raw,format=I420,framerate=30/1 ! x264enc key-int-max=30 ! h264parse ! splitmuxsink muxer-factory=matroskamux async-finalize=true location=seg-%02d.mkv max-size-time=2000000000 && ls seg-02.mkv"
t hls      "for i in 1 2 3; do timeout 10 gst-launch-1.0 videotestsrc num-buffers=180 ! video/x-raw,format=I420,framerate=30/1 ! x264enc key-int-max=60 ! h264parse ! hlssink2 location=s%05d.ts playlist-location=l.m3u8 target-duration=2 && break; done; grep -q EXTINF l.m3u8"
t crop     "gst-launch-1.0 videotestsrc num-buffers=5 ! videocrop top=60 bottom=60 ! videoflip video-direction=90r ! videobalance saturation=0 ! deinterlace ! fakesink"
t audiofx  "gst-launch-1.0 audiotestsrc num-buffers=100 wave=pink-noise ! audioconvert ! audiocheblimit mode=high-pass cutoff=80 ! audiodynamic threshold=0.3 ratio=0.5 ! volume volume=0.8 ! audioresample ! audio/x-raw,rate=16000 ! wavenc ! filesink location=m.wav && file m.wav | grep -q 16000"
t level    "gst-launch-1.0 -m audiotestsrc num-buffers=50 ! level interval=100000000 ! fakesink | grep -q 'level, endtime'"
t rtp      "gst-launch-1.0 -q udpsrc port=5611 num-buffers=100 caps=application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96 ! rtpjitterbuffer latency=50 ! rtph264depay ! h264parse ! avdec_h264 ! fakesink & p=\$!; sleep 1; gst-launch-1.0 -q videotestsrc is-live=true num-buffers=150 ! video/x-raw,format=I420 ! x264enc tune=zerolatency key-int-max=30 ! rtph264pay config-interval=1 pt=96 ! udpsink host=127.0.0.1 port=5611; wait \$p"
t srt      "gst-launch-1.0 -q srtsrc uri=srt://:5612?mode=listener ! tsdemux ! h264parse ! avdec_h264 ! fakesink num-buffers=60 & p=\$!; sleep 1; timeout 10 gst-launch-1.0 -q videotestsrc is-live=true ! video/x-raw,format=I420 ! x264enc tune=zerolatency key-int-max=30 ! mpegtsmux alignment=7 ! srtsink uri=srt://127.0.0.1:5612 & wait \$p"
t shm      "gst-launch-1.0 -q videotestsrc is-live=true num-buffers=90 ! video/x-raw,format=I420,width=320,height=240,framerate=30/1 ! shmsink socket-path=$T/sock wait-for-connection=true & sleep 1; gst-launch-1.0 -q shmsrc socket-path=$T/sock num-buffers=30 is-live=true ! video/x-raw,format=I420,width=320,height=240,framerate=30/1 ! fakesink"
t fdpipe   "gst-launch-1.0 -q videotestsrc num-buffers=30 ! video/x-raw,format=I420 ! y4menc ! fdsink fd=1 | ffmpeg -v error -i - -f null -"
t v4l2caps "gst-launch-1.0 videotestsrc num-buffers=3 ! 'video/x-raw,width=[1,100],height=[1,100]' ! fakesink"
t subs     "printf '1\n00:00:00,000 --> 00:00:02,000\nHello\n' > s.srt; gst-launch-1.0 filesrc location=a.mp4 ! decodebin3 ! videoconvert ! o. filesrc location=s.srt ! subparse ! o. textoverlay name=o ! x264enc ! h264parse ! mp4mux ! filesink location=n.mp4"
t dot      "mkdir dot; GST_DEBUG_DUMP_DOT_DIR=dot gst-launch-1.0 videotestsrc num-buffers=3 ! fakesink && ls dot/*PAUSED_PLAYING.dot && dot -Tsvg dot/*PAUSED_PLAYING.dot -o x.svg"
t neg-fail "! gst-launch-1.0 videotestsrc num-buffers=3 ! audioconvert ! fakesink && ! gst-launch-1.0 audiotestsrc num-buffers=3 ! audio/x-raw,format=S16LE ! audiomixer ! audio/x-raw,format=F64BE ! opusenc ! fakesink"
t tracers  "GST_DEBUG=GST_TRACER:7 GST_TRACERS='stats;rusage' GST_DEBUG_FILE=tr.log gst-launch-1.0 videotestsrc num-buffers=60 ! x264enc tune=zerolatency ! fakesink && gst-stats-1.0 tr.log | grep -q 'Element Statistics'"
command -v gst-discoverer-1.0 > /dev/null && t discoverer "gst-discoverer-1.0 a.mp4 | grep -q 'H.264'"
if [ "${1:-}" = show ]; then
    echo; echo "--- gst-stats"; gst-stats-1.0 tr.log | tail -n +1 | cut -c1-120 | head -n 50
    echo "--- -v"; gst-launch-1.0 -v videotestsrc num-buffers=3 ! videoconvert ! x264enc ! fakesink | cut -c1-230 | head -20
    echo "--- failure"; gst-launch-1.0 videotestsrc num-buffers=3 ! audioconvert ! fakesink
    gst-launch-1.0 videotestsrc num-buffers=3 ! video/x-raw,format=NV12 ! jpegenc ! x264enc ! fakesink
    gst-discoverer-1.0 -v a.mp4 | head -60; gst-typefind-1.0 a.mp4 b.webm
    GST_DEBUG=GST_CAPS:0,x264enc:4 GST_DEBUG_NO_COLOR=1 gst-launch-1.0 -q videotestsrc num-buffers=2 ! x264enc ! fakesink 2>&1 | head -4 | cut -c1-200
    GST_DEBUG_BIN_TO_DOT=1 gst-inspect-1.0 --types=Encoder/Video | head -12; gst-inspect-1.0 --print-plugin-auto-install-info x264 | head
    gst-launch-1.0 --gst-version; GST_DEBUG=2 gst-launch-1.0 playbin3 uri=file:///nofile video-sink=fakesink 2>&1 | tail -6
fi
exit $rc
