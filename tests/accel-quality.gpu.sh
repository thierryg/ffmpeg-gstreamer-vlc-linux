#!/bin/bash
# Quality at the same bitrate: hardware and software encoders, VMAF and PSNR with ffmpeg9 (libvmaf).
# INPUT can name a real video; the default picture is a fractal zoom, blurred like a lens, with film grain.
# -r 60 on both inputs: Matroska rounds the times to 1 ms, and libvmaf would compare the wrong pictures.
M=/usr/local/share/model/vmaf_v0.6.1.json    # the libvmaf of the image has no built-in model
R=${R:-3M}; N=${N:-240}
if [ -n "${INPUT:-}" ]; then SRC=(-i "$INPUT"); else
SRC=(-f lavfi -i "mandelbrot=s=1920x1080:r=60:start_scale=0.4:end_scale=0.15:end_pts=300:maxiter=300,gblur=sigma=3,noise=alls=3:allf=t"); fi
ffmpeg -v error -y "${SRC[@]}" -frames:v "$N" -vf scale=1920:1080 -pix_fmt yuv420p -c:v rawvideo /tmp/ref.nut || exit 1
VA="-init_hw_device vaapi=v:/dev/dri/renderD128 -filter_hw_device v"
RC="-b:v $R -maxrate $R -bufsize 6M -g 120"
echo "| encoder | Mbit/s | VMAF | PSNR Y |"; echo "|---|--:|--:|--:|"
t() {                       # NAME OPTIONS_BEFORE OPTIONS_AFTER
    # shellcheck disable=SC2086
    ffmpeg -v error -y $2 -i /tmp/ref.nut $3 /tmp/o.mkv 2>/dev/null || { echo "| $1 | not available | | |"; return; }
    ffmpeg9 -v error -r 60 -i /tmp/o.mkv -r 60 -i /tmp/ref.nut -lavfi "libvmaf=model=path=$M:feature=name=psnr:log_fmt=json:log_path=/tmp/v.json:n_threads=4" -f null - 2>/dev/null
    python3 - "$1" "$N" <<'P'
import json, os, sys
p = json.load(open("/tmp/v.json"))["pooled_metrics"]
print(f"| {sys.argv[1]} | {os.path.getsize('/tmp/o.mkv') * 8 / (int(sys.argv[2]) / 60) / 1e6:.2f} "
      f"| {p['vmaf']['mean']:.1f} | {p['psnr_y']['mean']:.1f} |")
P
}
t "x264 veryfast" "" "-c:v libx264 -preset veryfast $RC"
t "x264 medium" "" "-c:v libx264 -preset medium $RC"
[ -e /dev/dri/renderD128 ] && t "h264_vaapi (Intel)" "$VA" "-vf format=nv12,hwupload -c:v h264_vaapi -bf 2 $RC"
[ -e /dev/nvidia0 ] && t "h264_nvenc p4" "" "-c:v h264_nvenc -preset p4 $RC"
t "x265 fast" "" "-c:v libx265 -preset fast -x265-params log-level=error $RC"
[ -e /dev/dri/renderD128 ] && t "hevc_vaapi (Intel)" "$VA" "-vf format=nv12,hwupload -c:v hevc_vaapi -bf 2 $RC"
[ -e /dev/nvidia0 ] && t "hevc_nvenc p4" "" "-c:v hevc_nvenc -preset p4 $RC"
t "SVT-AV1 preset 8" "" "-c:v libsvtav1 -preset 8 -b:v $R -g 120"
exit 0
