#!/bin/bash
# NVDEC and NVENC: the driver answers, then a real encoder confirms.
[ -e /dev/nvidia0 ] || { echo "SKIP: no NVIDIA GPU"; exit 0; }
nvidia-smi --query-gpu=name,driver_version,memory.total --format=csv,noheader
make -s -C examples/gpu-detection nvcaps && examples/gpu-detection/nvcaps || exit 1
rc=0
try() {                     # EXPECTED ENCODER FORMAT
    ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:d=1 -pix_fmt "$3" -c:v "$2" -f null - 2>/tmp/err && r=yes || r=no
    echo "$2 $3: $r (announced: $1)"; [ "$r" = "$1" ] || rc=1
}
C=$(examples/gpu-detection/nvcaps | grep encode)
has() { grep -q "$1" <<<"$C" && echo yes || echo no; }
try "$(has 'H.264 max')" h264_nvenc yuv420p
try "$(has 'H.264 .*10-bit 1')" h264_nvenc p010le
try "$(has 'HEVC .*10-bit 1')" hevc_nvenc p010le
try "$(has 'AV1 .*max')" av1_nvenc yuv420p
[ $rc = 0 ] && echo PASS
exit $rc
