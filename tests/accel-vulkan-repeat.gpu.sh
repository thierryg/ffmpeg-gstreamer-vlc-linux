#!/bin/bash
# Decode the same streams N times with Vulkan Video and count the runs whose pictures differ
# from the software decoder. One good run proves nothing when the error is intermittent.
# A run that blocks is stopped after 15 s and counts as wrong.
N=${N:-8}
[ -e /dev/nvidia0 ] || { echo "SKIP: no NVIDIA GPU"; exit 0; }
printf '%s' '{"file_format_version":"1.0.0","ICD":{"library_path":"libEGL_nvidia.so.0","api_version":"1.4"}}' > /tmp/nv.json
export VK_ICD_FILENAMES=/tmp/nv.json
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30:d=2 -pix_fmt yuv420p -c:v libx264 -y /tmp/h264.mkv
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30:d=2 -pix_fmt yuv420p -c:v libx265 -x265-params log-level=error -y /tmp/hevc.mkv
sum() { timeout 15 "$@" -pix_fmt yuv420p -f md5 - 2>/dev/null; }
for f in ${STREAMS:-h264 hevc}; do
    ref=$(sum ffmpeg -v error -i /tmp/$f.mkv)
    for b in ffmpeg ffmpeg9; do
        for api in vulkan cuda; do
            bad=0; hung=0
            for _ in $(seq "$N"); do
                out=$(sum $b -v error -init_hw_device $api=v -hwaccel $api -hwaccel_output_format $api -i /tmp/$f.mkv \
                     -vf hwdownload,format=nv12); s=$?
                [ $s = 124 ] && hung=$((hung + 1))
                [ "$out" = "$ref" ] || bad=$((bad + 1))
            done
            echo "$f $b $api: $bad wrong of $N, of which $hung blocked"
        done
    done
done
