#!/bin/bash
# Speed, size, and quality of x264 presets, of rate-control modes, and of other encoders.
set -eu; cd "$(mktemp -d)"
# The libvmaf of the image has no built-in model: read it from a file.
curl -fsSL -o vmaf.json https://raw.githubusercontent.com/Netflix/vmaf/master/model/vmaf_v0.6.1.json
ffmpeg -v error -f lavfi -i "testsrc2=s=1280x720:r=30:d=3" -f lavfi -i "mandelbrot=s=640x360:r=30:start_scale=1.6:end_scale=1.2:end_pts=90" \
  -filter_complex "[1]trim=duration=3,setpts=PTS-STARTPTS,scale=1280:720[m];[0][m]concat=n=2,fps=30,noise=alls=4:allf=t,format=yuv420p" -c:v ffv1 ref.mkv
# CPU time does not depend much on the other work of the machine; frames per second do.
r() { local n=$1 u v k; shift
  u=$(ffmpeg9 -hide_banner -benchmark -nostats -y -i ref.mkv "$@" o.mkv 2>&1 | grep -oP 'utime=\K[0-9.]+')
  v=$(ffmpeg9 -hide_banner -i o.mkv -i ref.mkv -lavfi "libvmaf=model=path=vmaf.json:n_threads=4:n_subsample=3" -f null - 2>&1 | grep -oP 'VMAF score: \K[0-9.]+')
  k=$(ffprobe -v error -show_entries packet=pts_time,size -of csv=p=0 o.mkv | awk -F, '{b[int($1)]+=$2*8/1000} END{for(i in b)if(b[i]>m)m=b[i];printf "%.0f",m}')
  printf '| %s | %d | %s | %.1f | %.1f |\n' "$n" $(( $(stat -c %s o.mkv)*8/6000 )) "$k" "$u" "$v"; }
echo "| setting | kbit/s | peak second | CPU s | VMAF |"
for p in ultrafast veryfast fast medium slow veryslow; do r "x264 $p crf 23" -c:v libx264 -preset $p -crf 23; done
r "x264 CRF 23 + maxrate" -c:v libx264 -crf 23 -maxrate 5M -bufsize 5M
r "x264 ABR 4M" -c:v libx264 -b:v 4M
r "x264 CBR 4M" -c:v libx264 -b:v 4M -minrate 4M -maxrate 4M -bufsize 4M
ffmpeg9 -v error -y -i ref.mkv -c:v libx264 -b:v 4M -pass 1 -f null - ; r "x264 2-pass 4M" -c:v libx264 -b:v 4M -pass 2
r "x264 QP 26" -c:v libx264 -qp 26
r "x265 medium crf 26" -c:v libx265 -crf 26 -x265-params log-level=none
r "SVT-AV1 p8 crf 35" -c:v libsvtav1 -preset 8 -crf 35
r "VP9 cpu-used 4 crf 33" -c:v libvpx-vp9 -crf 33 -b:v 0 -cpu-used 4 -row-mt 1
