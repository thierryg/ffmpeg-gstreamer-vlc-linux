#!/bin/bash
# Hardware acceleration with the GPUs of the host: commands of chapter 25, lab HW-11, lab HW-13.
set -u; ROOT=$PWD; W=$(mktemp -d); cd "$W"; rc=0; unset LIBVA_DRIVER_NAME; export LIBVA_MESSAGING_LEVEL=1
I=; for r in /dev/dri/renderD*; do [ "$(cat /sys/class/drm/$(basename $r)/device/vendor 2>/dev/null)" = 0x8086 ] && I=$r; done
NV=; nvidia-smi -L > /dev/null 2>&1 && NV=1
q="ffmpeg -hide_banner -v error -nostdin -y"; q9="ffmpeg9 -hide_banner -v error -nostdin -y"
t() { local n=$1; shift; if bash -c "$*" > log 2>&1; then echo "PASS $n"; else echo "FAIL $n: $(tail -3 log | tr '\n' ' ' | cut -c1-300)"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=s=1920x1080:r=30:d=10,noise=alls=6:allf=t,format=yuv420p -c:v libx264 -preset veryfast -b:v 12M -g 60 in.mp4
ffmpeg -v error -i in.mp4 -t 3 -pix_fmt yuv420p10le -c:v libx264 -preset ultrafast h10.mp4
echo "Intel: ${I:-none}; NVIDIA: ${NV:-none}"
if [ -n "$I" ]; then
D="-init_hw_device vaapi=va:$I -filter_hw_device va"
t vaapi-decode "$q -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -f null -"
t vaapi-encode "$q $D -i in.mp4 -vf format=nv12,hwupload -c:v h264_vaapi -qp 24 a.mp4"
t vaapi-full "$q -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720:format=nv12 -c:v hevc_vaapi -rc_mode VBR -b:v 3M -maxrate 4M b.mp4"
t vaapi-lowpower "$q $D -i in.mp4 -vf format=nv12,hwupload -c:v h264_vaapi -low_power 1 -qp 24 c.mp4"
t vaapi-tonemap-filters "$q -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -vf denoise_vaapi=20,sharpness_vaapi=30,procamp_vaapi=c=1.1 -c:v h264_vaapi -qp 24 -frames:v 60 d.mp4"
t vaapi-to-cpu "$q -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -vf hwdownload,format=nv12,drawbox=c=red -c:v libx264 -frames:v 60 e.mp4"
Q="-init_hw_device qsv=qs,child_device=$I"
t qsv-full "$q $Q -hwaccel qsv -hwaccel_output_format qsv -c:v h264_qsv -i in.mp4 -vf scale_qsv=1280:720 -c:v hevc_qsv -global_quality 25 -look_ahead 1 f.mp4"
t qsv-av1-decode-only "$q $Q -i in.mp4 -frames:v 60 -c:v av1_qsv g.mp4 || true"
t vulkan-filter "$q9 -init_hw_device vaapi=va:$I -init_hw_device vulkan=vk@va -filter_hw_device vk -i in.mp4 -vf format=nv12,hwupload,scale_vulkan=1280:720,hwdownload,format=nv12 -c:v libx264 -preset veryfast -frames:v 60 h.mp4"
t vulkan-decode "$q9 -init_hw_device vulkan=vk:0 -hwaccel vulkan -hwaccel_output_format vulkan -i in.mp4 -frames:v 60 -f null -"
fi
if [ -n "$NV" ]; then
t cuda-decode "$q -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -f null -"
t nvenc-encode "$q -i in.mp4 -c:v h264_nvenc -preset p5 -tune hq -rc vbr -cq 24 -b:v 0 i.mp4"
t cuda-full "$q -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v hevc_nvenc -preset p5 -cq 28 -b:v 0 j.mp4"
t cuda-abr "$q -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -filter_complex '[0:v]split=2[a][b];[a]scale_cuda=1280:720[x];[b]scale_cuda=640:360[y]' -map '[x]' -c:v h264_nvenc -b:v 3M k.mp4 -map '[y]' -c:v h264_nvenc -b:v 800k l.mp4"
t nvenc-lowlat "$q -i in.mp4 -c:v h264_nvenc -preset p3 -tune ull -rc cbr -b:v 6M -bufsize 200k -bf 0 -zerolatency 1 m.mp4"
echo "av1_nvenc: $($q -i in.mp4 -frames:v 30 -c:v av1_nvenc n.mp4 2>&1 | head -1 | sed 's/\[[^]]*\] //')"
fi
echo "--- fallback of -hwaccel with 10-bit H.264"
[ -n "$I" ] && ffmpeg -hide_banner -v verbose -nostdin -hwaccel vaapi -hwaccel_device $I -i h10.mp4 -frames:v 5 -f null - 2>&1 | grep -iE 'support|fail|software|hwaccel|pixfmt' | sed 's/ @ 0x[0-9a-f]*//' | sort -u | head -8
[ -n "$NV" ] && ffmpeg -hide_banner -v verbose -nostdin -hwaccel cuda -i h10.mp4 -frames:v 5 -f null - 2>&1 | grep -iE 'support|fail|software|hwaccel|pixfmt' | sed 's/ @ 0x[0-9a-f]*//' | sort -u | head -8
echo "--- proof in the log"; [ -n "$I" ] && ffmpeg -hide_banner -v verbose -nostdin -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720 -c:v h264_vaapi -qp 24 -frames:v 5 -y z.mp4 2>&1 | grep -iE 'driver|pixfmt|vaapi|surface|entrypoint|RC mode' | sed 's/ @ 0x[0-9a-f]*//' | cut -c1-170 | head -24
make -s -C "$ROOT/examples/ffmpeg/c" bin/hw_decode PKG_CONFIG_PATH= ; H=$ROOT/examples/ffmpeg/c/bin/hw_decode
make -s -C "$ROOT/examples/ffmpeg/c" bin9/hw_decode BIN=bin9 PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig
echo "--- hw_decode"
for d in ${I:+vaapi:$I} ${NV:+cuda} none; do echo "$d:"; $H $d in.mp4; done
[ -n "$I" ] && { echo "vulkan (FFmpeg 9.1):"; $ROOT/examples/ffmpeg/c/bin9/hw_decode vulkan:0 in.mp4; echo "10-bit H.264 on vaapi:"; $H vaapi:$I h10.mp4; }
if [ -n "$I" ]; then ( cd "$ROOT/examples/hardware-acceleration" && make -s -f ffmpeg-vaapi-transcode.mk && bin/ffmpeg-vaapi-transcode "$W/in.mp4" "$W/p.mp4" "$I" 1280 720 ) && ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of compact p.mp4 || rc=1; fi
echo "--- transfer cost: 300 frames 1920x1080 -> 1280x720, H.264"
b() { local n=$1; shift; local o; o=$( { ffmpeg -hide_banner -v info -nostdin -y -benchmark "$@" -c:a copy o.mp4; } 2>&1 ); printf '| %s | %s | %s |\n' "$n" "$(echo "$o" | grep -oP 'rtime=\K[0-9.]+' | awk '{printf "%.0f", 300 / $1}')" "$(echo "$o" | grep -oP 'utime=\K[0-9.]+')"; }
echo "| chain | fps | CPU user time, s |"
b "CPU: decode, scale, x264 veryfast" -i in.mp4 -vf scale=1280:720 -c:v libx264 -preset veryfast -b:v 4M
if [ -n "$I" ]; then
b "VA-API encode only" $D -i in.mp4 -vf scale=1280:720,format=nv12,hwupload -c:v h264_vaapi -b:v 4M
b "VA-API with download and upload" -init_hw_device vaapi=va:$I -hwaccel vaapi -hwaccel_device va -hwaccel_output_format vaapi -filter_hw_device va -i in.mp4 -vf hwdownload,format=nv12,scale=1280:720,format=nv12,hwupload -c:v h264_vaapi -b:v 4M
b "VA-API complete on the GPU" -hwaccel vaapi -hwaccel_device $I -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720 -c:v h264_vaapi -b:v 4M
b "Quick Sync complete on the GPU" $Q -hwaccel qsv -hwaccel_output_format qsv -c:v h264_qsv -i in.mp4 -vf scale_qsv=1280:720 -c:v h264_qsv -b:v 4M
fi
if [ -n "$NV" ]; then
b "NVENC encode only" -i in.mp4 -vf scale=1280:720 -c:v h264_nvenc -b:v 4M
b "NVIDIA complete on the GPU" -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v h264_nvenc -b:v 4M
fi
exit $rc
