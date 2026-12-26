#!/bin/bash
# Hardware pipelines of chapter 26, with the elapsed time and the CPU time of each one.
# Needs an Intel or AMD GPU for the va elements and an NVIDIA GPU for nvcodec; missing parts are skipped.
set -u; T=$(mktemp -d); rc=0; export LIBVA_MESSAGING_LEVEL=0
N=600; have() { gst-inspect-1.0 --exists "$1"; }
gst-launch-1.0 -q videotestsrc num-buffers=$N pattern=ball ! video/x-raw,format=I420,width=1920,height=1080,framerate=30/1 \
    ! x264enc speed-preset=ultrafast bitrate=8000 ! h264parse ! mp4mux ! filesink location="$T/in.mp4" || exit 1
p() {   # NAME NEEDED_ELEMENT PIPELINE...
    local n=$1 e=$2 s; shift 2; have "$e" || { echo "SKIP $n: no $e"; return; }
    TIMEFORMAT="%R %U %S"; { time timeout 60 gst-launch-1.0 -q "$@" > "$T/log" 2>&1; echo $? > "$T/rc"; } 2> "$T/t"
    s=$(cat "$T/rc"); read -r r u k < "$T/t"
    if [ "$s" = 0 ] && ! grep -q '^ERROR' "$T/log"; then
        printf 'PASS %-22s %6.1f s  %5.0f fps  CPU %5.1f ms/frame\n' "$n" "$r" "$(echo "$N/$r" | bc -l)" "$(echo "($u+$k)*1000/$N" | bc -l)"
    else echo "FAIL $n: $(grep -m1 ERROR "$T/log")"; rc=1; fi; }
D="filesrc location=$T/in.mp4 ! qtdemux ! h264parse"
p sw-transcode        x264enc  $D ! avdec_h264 ! videoscale ! video/x-raw,width=1280,height=720 ! x264enc bitrate=3000 speed-preset=veryfast ! h264parse ! mp4mux ! filesink location="$T/a.mp4"
p va-transcode        vah264enc $D ! vah264dec ! vapostproc ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc bitrate=3000 ! h264parse ! mp4mux ! filesink location="$T/b.mp4"
p va-through-memory   vah264enc $D ! vah264dec ! video/x-raw ! videoscale ! video/x-raw,width=1280,height=720 ! vah264enc bitrate=3000 ! h264parse ! mp4mux ! filesink location="$T/c.mp4"
p nv-transcode        nvh264enc $D ! nvh264dec ! "video/x-raw(memory:CUDAMemory)" ! nvh265enc bitrate=3000 ! h265parse ! mp4mux ! filesink location="$T/d.mp4"
p nv-through-memory   nvh264enc $D ! nvh264dec ! video/x-raw ! nvh265enc bitrate=3000 ! h265parse ! mp4mux ! filesink location="$T/e.mp4"
p qsv-transcode       qsvh264enc $D ! qsvh264dec ! qsvh265enc bitrate=3000 ! h265parse ! mp4mux ! filesink location="$T/f.mp4"
p sw-decode           avdec_h264 $D ! avdec_h264 ! fakesink
p va-decode           vah264dec $D ! vah264dec ! "video/x-raw(memory:VAMemory)" ! fakesink
p nv-decode           nvh264dec $D ! nvh264dec ! "video/x-raw(memory:CUDAMemory)" ! fakesink
p va-dmabuf           vah264dec $D ! vah264dec ! "video/x-raw(memory:DMABuf)" ! vah265enc bitrate=3000 ! h265parse ! mp4mux ! filesink location="$T/g.mp4"
p va-ladder           vah264enc $D ! vah264dec ! tee name=t \
    t. ! queue ! vapostproc ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc bitrate=3000 ! h264parse ! mp4mux ! filesink location="$T/h1.mp4" \
    t. ! queue ! vapostproc ! "video/x-raw(memory:VAMemory),width=640,height=360" ! vah264enc bitrate=800 ! h264parse ! mp4mux ! filesink location="$T/h2.mp4"
N=300; TS="videotestsrc num-buffers=$N ! video/x-raw,format=NV12,width=1280,height=720,framerate=30/1"
p va-mosaic           vacompositor vacompositor name=m sink_1::xpos=640 sink_2::ypos=360 sink_3::xpos=640 sink_3::ypos=360 \
    sink_0::width=640 sink_0::height=360 sink_1::width=640 sink_1::height=360 sink_2::width=640 sink_2::height=360 sink_3::width=640 sink_3::height=360 \
    ! "video/x-raw(memory:VAMemory),width=1280,height=720,framerate=30/1" ! vah264enc ! h264parse ! mp4mux ! filesink location="$T/i.mp4" \
    $TS ! queue ! m. $TS ! queue ! m. $TS ! queue ! m. $TS ! queue ! m.
p vulkan              vulkancolorconvert videotestsrc num-buffers=$N ! video/x-raw,format=NV12,width=1280,height=720 ! vulkanupload ! vulkancolorconvert ! "video/x-raw(memory:VulkanImage),format=RGBA" ! vulkandownload ! fakesink
export GST_GL_PLATFORM=egl GST_GL_WINDOW=surfaceless GST_GL_API=gles2
p gl-filter           glupload $TS ! glupload ! glcolorconvert ! gleffects_sobel ! glcolorconvert ! gldownload ! video/x-raw,format=RGBA ! fakesink
for f in a b c d e f g h1 h2 i; do [ -s "$T/$f.mp4" ] && echo "$f $(ffprobe -v error -count_packets -show_entries stream=codec_name,width,height,nb_read_packets -of csv=p=0 "$T/$f.mp4")"; done
echo "--- negotiated memory, zero-copy chain"
gst-launch-1.0 -v $D ! vah264dec ! vapostproc ! "video/x-raw(memory:VAMemory),width=1280,height=720" ! vah264enc ! fakesink 2>/dev/null | grep -E 'GstVa.*\.GstPad:(src|sink): caps' | sed -E 's/, (interlace|multiview|pixel|chroma|colori|frame).*//' | cut -c1-150
echo "--- fallback order for decodebin3"
gst-launch-1.0 -v filesrc location="$T/in.mp4" ! decodebin3 ! fakesink 2>/dev/null | grep -oE '[a-z0-9]*h264dec[0-9]|avdec_h264-[0-9]' | sort | uniq -c
GST_PLUGIN_FEATURE_RANK=vah264dec:NONE,nvh264dec:NONE,qsvh264dec:NONE gst-launch-1.0 -v filesrc location="$T/in.mp4" ! decodebin3 ! fakesink 2>/dev/null | grep -oE 'GstVaH264Dec|avdec_h264-[0-9]|GstNvH264Dec' | sort | uniq -c
exit $rc
