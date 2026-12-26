#!/bin/bash
# System calls of three programs: profile, blocking calls, one mistake that only strace shows.
set -u
R=results/LAB-DBG-06; mkdir -p $R
ffmpeg -v error -y -f lavfi -i testsrc2=d=3 -f lavfi -i sine=d=3 -c:v libx264 -c:a aac /tmp/a.mp4
echo "== 1. profile of a transcoding"
strace -f -c -o $R/profile.txt ffmpeg -nostdin -v error -i /tmp/a.mp4 -c:v libx264 -f null -; head -9 $R/profile.txt
echo "== 2. an MP4 file with its index at the end: reads and seeks"
strace -f -e trace=read,lseek -P /tmp/a.mp4 ffmpeg -nostdin -v error -i /tmp/a.mp4 -c copy -f null - 2>&1 | grep -c 'read(' 
strace -f -e trace=read,lseek -P /tmp/a.mp4 ffmpeg -nostdin -v error -i /tmp/a.mp4 -c copy -f null - 2>&1 | grep lseek | sed 's/.*\] //' | head -4
echo "== 3. blocking calls longer than 50 ms in a live pipeline"
strace -f -T -e trace=futex,poll,ppoll,clock_nanosleep,epoll_wait -o $R/live.txt timeout 10 gst-launch-1.0 -q videotestsrc is-live=true num-buffers=60 ! videoconvert ! fakesink sync=true
sed -nE 's/^[0-9]+ +(<\.\.\. )?([a-z_0-9]+).*<([0-9.]+)>$/\2 \3/p' $R/live.txt | awk '$2 > .05 {n[$1]++; t[$1]+=$2} END {for (k in n) printf "%-16s %4d calls %7.2f s\n", k, n[k], t[k]}'
echo "== 4. which files does it look for?"
strace -f -e trace=openat,access,newfstatat gst-launch-1.0 -q filesrc location=absent.mp4 ! fakesink 2>&1 | grep absent | head -3
echo "== 5. threads created by the encoder"
strace -f -e trace=clone3,clone ffmpeg -nostdin -v error -i /tmp/a.mp4 -c:v libx264 -threads 2 -f null - 2>&1 | grep -cE 'clone3?\(.*= [0-9]+'
[ -s $R/profile.txt ] && [ -s $R/live.txt ]
