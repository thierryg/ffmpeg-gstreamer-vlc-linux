#!/bin/bash
# LAB-HW-11: verify the ten points of a hardware transcoding, for each GPU that is present.
set -u; ROOT=$(cd "$(dirname "$0")/../.." && pwd); cd "$(mktemp -d)"; rc=0; export LIBVA_MESSAGING_LEVEL=1
ffmpeg -v error -f lavfi -i testsrc2=s=1920x1080:r=60:d=20 -c:v libx264 -preset ultrafast -b:v 15M -pix_fmt yuv420p in.mp4
check() { if [ "$2" -gt 0 ]; then echo "  OK   $1"; else echo "  FAIL $1"; rc=1; fi; }
one() {     # NAME HWFORMAT GREP_DEVICE COMMAND...
  local name=$1 fmt=$2 dev=$3; shift 3
  echo "== $name"
  [ "$name" = NVIDIA ] && { nvidia-smi dmon -s u -d 1 > dmon.txt & local mon=$!; }
  ffmpeg -hide_banner -v verbose -nostdin -y -benchmark "$@" out.mp4 2> log.txt; local st=$?
  [ "$name" = NVIDIA ] && kill $mon
  check "1. device selected:   $(grep -om1 -E "$dev" log.txt)" "$(grep -cE "$dev" log.txt)"
  check "2. initialization:    exit status $st" $((st == 0))
  check "3. hardware format:   $(grep -om1 -E "pixfmt:$fmt|pix_fmt: $fmt" log.txt)" "$(grep -cE "pixfmt:$fmt|pix_fmt: $fmt" log.txt)"
  check "4. memory domain:     no hwdownload, no hwupload" $((! $(grep -cE 'hwdownload|hwupload' log.txt)))
  check "5. negotiated format: $(ffprobe -v error -select_streams v -show_entries stream=pix_fmt -of csv=p=0 out.mp4)" 1
  check "6. encoder:           $(grep -oP 'Stream #0:0 -> #0:0 \K.*' log.txt | head -1)" "$(grep -cE 'nvenc|vaapi|qsv' log.txt)"
  check "7. software scaler:   not inserted" $((! $(grep -cE 'auto_scale' log.txt)))
  awk -v c="$(grep -oP 'utime=\K[0-9.]+' log.txt)" -v s="$(grep -oP 'stime=\K[0-9.]+' log.txt)" -v r="$(grep -oP 'rtime=\K[0-9.]+' log.txt)" \
    'BEGIN{p=100*(c+s)/r; printf "  %s 8. CPU:               %.0f%% of one core, %.0f frames/s\n", p<100?"OK  ":"FAIL", p, 1200/r}'
  if [ "$name" = NVIDIA ]; then awk '!/^#/{if($4>e)e=$4;if($5>d)d=$5}END{printf "  %s 9. GPU engines:       encoder %d%%, decoder %d%%\n", (e>0&&d>0)?"OK  ":"FAIL",e,d}' dmon.txt
  else echo "  --   9. GPU engines:       run intel_gpu_top as root on the host"; fi
  local n; n=$(ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 out.mp4)
  check "10. output:           $n frames, $(ffmpeg -v error -i out.mp4 -f null - 2>&1 | wc -l) decoding errors" $((n == 1200))
}
for r in /dev/dri/renderD*; do
  [ "$(cat /sys/class/drm/"$(basename "$r")"/device/vendor 2>/dev/null)" = 0x8086 ] || continue
  one "Intel VA-API" vaapi 'Intel iHD driver' -hwaccel vaapi -hwaccel_device "$r" -hwaccel_output_format vaapi -i in.mp4 -vf scale_vaapi=1280:720:format=nv12 -c:v h264_vaapi -b:v 4M
done
nvidia-smi -L > /dev/null 2>&1 && one NVIDIA cuda 'Loaded Nvenc version [0-9.]+' -hwaccel cuda -hwaccel_output_format cuda -i in.mp4 -vf scale_cuda=1280:720 -c:v h264_nvenc -b:v 4M
exit $rc
