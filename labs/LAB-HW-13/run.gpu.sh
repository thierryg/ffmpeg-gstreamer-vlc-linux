#!/bin/bash
# LAB-HW-13: hardware and software encoders at the same bitrate: quality, speed, CPU.
set -u; cd "$(mktemp -d)"; export LIBVA_MESSAGING_LEVEL=1; V=vmaf.json
curl -fsSL -o $V https://raw.githubusercontent.com/Netflix/vmaf/master/model/vmaf_v0.6.1.json || exit 77
ffmpeg -v error -f lavfi -i "testsrc2=s=1280x720:r=30,trim=duration=3,format=yuv420p" -f lavfi -i "mandelbrot=s=640x360:r=30:start_scale=1.6:end_scale=1.2:end_pts=90" \
  -filter_complex "[1]trim=duration=3,setpts=PTS-STARTPTS,scale=1280:720,format=yuv420p[m];[0][m]concat=n=2,fps=30,noise=alls=4:allf=t,format=yuv420p" -c:v ffv1 ref.mkv
I=; for r in /dev/dri/renderD*; do [ "$(cat /sys/class/drm/"$(basename "$r")"/device/vendor 2>/dev/null)" = 0x8086 ] && I=$r; done
vm() { ffmpeg9 -hide_banner -i "$1" -i ref.mkv -lavfi "libvmaf=model=path=$V:n_threads=4:n_subsample=3" -f null - 2>&1 | grep -oP 'VMAF score: \K[0-9.]+'; }
echo "| Encoder | kbit/s | VMAF | frames/s | CPU s |"; echo "|---|--:|--:|--:|--:|"
e() { local n=$1 l; shift; l=$(ffmpeg -hide_banner -nostdin -y -benchmark "$@" o.mkv 2>&1) || { echo "| $n | failed: $(echo "$l" | grep -iE 'error|cannot|no capable' | head -1 | cut -c1-70) |"; return; }
  printf '| %s | %d | %.1f | %.0f | %.1f |\n' "$n" $(($(stat -c %s o.mkv)*8/6000)) "$(vm o.mkv)" "$(grep -oP 'rtime=\K[0-9.]+' <<< "$l" | awk '{print 180/$1}')" "$(grep -oP 'utime=\K[0-9.]+' <<< "$l")"; }
B="-b:v 4M -maxrate 6M -bufsize 8M -g 60"; U="format=nv12,hwupload"
e "libx264 veryfast" -i ref.mkv -c:v libx264 -preset veryfast $B
e "libx264 medium" -i ref.mkv -c:v libx264 $B
[ -n "$I" ] && e "h264_vaapi (Intel)" -vaapi_device "$I" -i ref.mkv -vf $U -c:v h264_vaapi $B
[ -n "$I" ] && e "h264_qsv (Intel)" -init_hw_device qsv=q,child_device="$I" -i ref.mkv -vf format=nv12 -c:v h264_qsv -preset slow $B
e "h264_nvenc p5 hq" -i ref.mkv -c:v h264_nvenc -preset p5 -tune hq -rc vbr $B
e "libx265 medium" -i ref.mkv -c:v libx265 -x265-params log-level=error $B
[ -n "$I" ] && e "hevc_vaapi (Intel)" -vaapi_device "$I" -i ref.mkv -vf $U -c:v hevc_vaapi $B
e "hevc_nvenc p5 hq" -i ref.mkv -c:v hevc_nvenc -preset p5 -tune hq -rc vbr $B
e "av1_nvenc" -i ref.mkv -c:v av1_nvenc $B
e "libsvtav1 preset 8" -i ref.mkv -c:v libsvtav1 -preset 8 -b:v 4M -g 60
