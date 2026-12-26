#!/bin/bash
# Quality metrics and rate control figures of chapter 20.
set -eu; MODEL=/usr/local/share/model/vmaf_v0.6.1.json; cd "$(mktemp -d)"
S="testsrc2=size=1280x720:rate=30:duration=4"
ffmpeg -v error -f lavfi -i "$S,noise=alls=3:allf=t,format=yuv420p" -c:v ffv1 ref.mkv
echo "encoder | crf | kbit/s | encode s | PSNR | SSIM | VMAF"
run() {  # NAME CRF ARGS
    local n=$1 q=$2 t0 t1; shift 2; t0=$(date +%s.%N)
    ffmpeg -v error -y -i ref.mkv "$@" out.mkv; t1=$(date +%s.%N)
    local kb; kb=$(( $(stat -c %s out.mkv) * 8 / 4000 ))
    ffmpeg9 -hide_banner -i out.mkv -i ref.mkv -lavfi "[0:v]split=3[a][b][c];[1:v]split=3[x][y][z];[a][x]psnr[p];[b][y]ssim[s];[c][z]libvmaf=n_threads=4:model=path=$MODEL[v]" -map "[p]" -f null - -map "[s]" -f null - -map "[v]" -f null - 2> m.txt
    printf '%s | %s | %s | %.1f | %s | %s | %s\n' "$n" "$q" "$kb" "$(echo "$t1-$t0" | bc)" \
        "$(grep -oP 'PSNR.*average:\K[0-9.]+' m.txt)" "$(grep -oP 'SSIM.*All:\K[0-9.]+' m.txt)" "$(grep -oP 'VMAF score: \K[0-9.]+' m.txt)"
}
for q in 18 23 28 33; do run libx264-medium $q -c:v libx264 -crf $q; done
run libx264-ultrafast 23 -c:v libx264 -preset ultrafast -crf 23
run libx264-veryslow 23 -c:v libx264 -preset veryslow -crf 23
for q in 23 28; do run libx265-medium $q -c:v libx265 -crf $q -x265-params log-level=error; done
for q in 30 38; do SVT_LOG=1 run libsvtav1-p6 $q -c:v libsvtav1 -preset 6 -crf $q; done
echo "one-frame offset:"
ffmpeg9 -hide_banner -i out.mkv -ss 0.033 -i ref.mkv -lavfi "libvmaf=n_threads=4:model=path=/usr/local/share/model/vmaf_v0.6.1.json" -f null - 2>&1 | grep -o 'VMAF score.*'
ffmpeg -hide_banner -f lavfi -i "sine=440:d=5,volume=-14dB" -af ebur128=peak=true -f null - 2>&1 | grep -E '^ +(I|Peak):' 
ffmpeg -version | head -3 | tail -1 | tr ' ' '\n' | grep -E 'gpl|nonfree|version3'
