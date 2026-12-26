#!/bin/bash
# LAB-HW-12: a GStreamer pipeline that keeps the pictures in GPU memory, its proof and its fallback.
set -u; O=${1:-$(mktemp -d)}; cd "$O"; export LIBVA_MESSAGING_LEVEL=0; ok=0
gst-inspect-1.0 --exists vah264dec || { echo "SKIP: no VA driver for this GPU"; exit 0; }
ffmpeg -v error -y -f lavfi -i testsrc2=size=1920x1080:rate=30 -t 10 -c:v libx264 -preset ultrafast \
       -vf scale=out_color_matrix=bt709,format=yuv420p -colorspace bt709 -color_primaries bt709 \
       -color_trc bt709 -color_range tv in.mp4
# BOOK:run
IN="filesrc location=in.mp4 ! qtdemux ! h264parse"
OUT="h264parse ! mp4mux ! filesink location"
run() { echo "=== $1"; shift; TIMEFORMAT='%R s, CPU %U s'; time gst-launch-1.0 -v "$@" 2>/dev/null > log
        grep -E 'Gst(Va|Nv|Video|avdec|X264)[A-Za-z0-9_-]*:[a-z0-9_-]+\.GstPad:src: caps = video/x-raw' log |
        sed -E 's/.*:([a-z0-9_-]+)\.GstPad.*(video\/x-raw(\([^)]*\))?).*/  \1: \2/' | sort -u; }
run "all in GPU memory" $IN ! vah264dec ! vapostproc \
    ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc bitrate=3000 ! $OUT=gpu.mp4
run "scaling with the CPU" $IN ! vah264dec ! video/x-raw ! videoscale \
    ! video/x-raw,width=1280,height=720 ! vah264enc bitrate=3000 ! $OUT=mixed.mp4
run "all with the CPU" $IN ! avdec_h264 ! videoscale ! video/x-raw,width=1280,height=720 \
    ! x264enc speed-preset=veryfast bitrate=3000 ! $OUT=cpu.mp4
# BOOK:check
echo "=== quality against the source"
for f in gpu mixed cpu; do
    p=$(ffmpeg -v info -i $f.mp4 -i in.mp4 -lavfi '[1:v]scale=1280:720[r];[0:v][r]psnr' -f null - 2>&1 |
        grep -oE 'average:[0-9.]+')
    printf '%-6s %s  %s\n' $f "$p" "$(ffprobe -v error -count_packets -show_entries \
        stream=codec_name,width,height,nb_read_packets -of csv=p=0 $f.mp4)"
    [ "$(ffprobe -v error -show_entries stream=width -of csv=p=0 $f.mp4 | tr -d ,)" = 1280 ] && ok=$((ok+1))
done
# BOOK:end
[ $ok = 3 ] && echo "PASS LAB-HW-12"
