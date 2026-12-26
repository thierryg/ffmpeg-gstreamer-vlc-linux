#!/bin/bash
# V4L2 dialogue of a capture program: normal case, and three failures.
set -u
R=results/LAB-DBG-05; S=examples/tracing/v4l2-strace.sh; mkdir -p $R; modprobe vivid
V=/dev/$(basename "$(grep -l vivid-000-vid-cap /sys/class/video4linux/*/name | xargs -n1 dirname)")
show() { grep -E "$1" "$2" | sed -E 's/, (field|colorspace|flags|timestamp|capabilities)=.*(\}\)? =)/, ...\2/' | cut -c1-150; }
echo "== 1. normal capture"
bash $S ffmpeg -nostdin -v error -f v4l2 -video_size 640x360 -i "$V" -frames:v 3 -f null - > $R/normal.txt 2>&1
show 'openat|QUERYCAP|S_FMT|REQBUFS|MAP_SHARED|STREAMON|DQBUF|STREAMOFF' $R/normal.txt | awk '!/MAP_SHARED/ || ++m <= 2' | head -14
echo "== 2. not a capture device (ENOTTY)"
strace -f -e trace=ioctl ffmpeg -nostdin -v error -f v4l2 -i /dev/null -frames:v 1 -f null - 2>&1 | grep -E 'QUERYCAP|/dev/null:' | tee $R/notty.txt
echo "== 3. two programs (EBUSY)"
timeout 25 v4l2-ctl -d "$V" --stream-mmap --stream-count=1000 --stream-to=/dev/null > /dev/null 2>&1 &
sleep 2; strace --seccomp-bpf -f -e trace=ioctl ffmpeg -nostdin -v error -f v4l2 -i "$V" -frames:v 1 -f null - 2>&1 | grep -E 'EBUSY|busy' | tee $R/busy.txt | cut -c1-150; kill %1; wait
echo "== 4. an unsupported size: no error, S_FMT returns another size"
strace -f -e trace=ioctl v4l2-ctl -d "$V" --set-fmt-video=width=1000,height=700,pixelformat=NV12 2>&1 | grep -E 'S_FMT' | grep -oE '(width|height|pixelformat)=[^,/]*|=>|= -?[0-9].*' | tr '\n' ' ' | tee $R/fmt.txt
grep -q 'REQBUFS' $R/normal.txt && grep -q ENOTTY $R/notty.txt && grep -q EBUSY $R/busy.txt && grep -q 'width=1000.*=>.*width=' $R/fmt.txt
