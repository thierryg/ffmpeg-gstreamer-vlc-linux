#!/bin/bash
# CPU and GPU engines during a software decode, a hardware decode, and a zero-copy transcode.
L=labs/LAB-HW-14/loadwatch.py
F="ffmpeg -hide_banner -nostdin -v error -y"
$F -f lavfi -i testsrc2=s=1920x1080:r=60:d=5,noise=alls=4:allf=t -pix_fmt yuv420p -c:v libx264 -preset ultrafast -b:v 12M /tmp/one.mkv
$F -stream_loop 11 -i /tmp/one.mkv -c copy /tmp/in.mkv || exit 1
echo "--- software decode"; python3 $L $F -i /tmp/in.mkv -t 30 -f null - | head -6
if [ -e /dev/dri/renderD128 ]; then
    H="-hwaccel vaapi -hwaccel_device /dev/dri/renderD128 -hwaccel_output_format vaapi"
    echo "--- VA-API decode"; python3 $L $F $H -i /tmp/in.mkv -f null - | head -6
    echo "--- VA-API transcode"; python3 $L $F $H -i /tmp/in.mkv -t 20 -c:v h264_vaapi -b:v 6M -f null - | head -8
fi
if [ -e /dev/nvidia0 ]; then
    H="-hwaccel cuda -hwaccel_output_format cuda"
    echo "--- NVIDIA transcode"; python3 $L $F $H -i /tmp/in.mkv -t 20 -c:v h264_nvenc -b:v 6M -f null - | head -8
fi
echo PASS
