#!/bin/bash
# Chapter 41: latency added by encoder settings. No network: the packets go through a pipe.
set -u; . examples/low-latency/lib.sh
chain() { gen | ffmpeg "${RAW[@]}" -i - "$@" -g 60 -f mpegts -flush_packets 1 -muxdelay 0 -muxpreload 0 - |
          ffmpeg "${LOW[@]}" -f mpegts -i - "${OUT[@]}" | read_stamps; }
Y=(-pix_fmt yuv420p -b:v 4M)
VA=(-vaapi_device /dev/dri/renderD128); vf=(-vf format=nv12,hwupload -b:v 4M)
raw() { gen | ffmpeg "${RAW[@]}" -i - "${OUT[@]}" | read_stamps; }
case ${1:-all} in all|sw)
median "no codec (method floor)" raw
median "x264 medium, default" chain -c:v libx264 "${Y[@]}"
median "x264 veryfast, default" chain -c:v libx264 -preset veryfast "${Y[@]}"
median "x264 veryfast, -bf 0" chain -c:v libx264 -preset veryfast -bf 0 "${Y[@]}"
median "x264 veryfast, zerolatency" chain -c:v libx264 -preset veryfast -tune zerolatency "${Y[@]}";;
esac
case ${1:-all} in all|hw)
median "h264_nvenc p4, default" chain -c:v h264_nvenc "${Y[@]}"
median "h264_nvenc p4, bf 3 + lookahead 20" chain -c:v h264_nvenc -bf 3 -rc-lookahead 20 "${Y[@]}"
median "h264_nvenc p2, ull, delay 0" chain -c:v h264_nvenc -preset p2 -tune ull -zerolatency 1 -delay 0 -bf 0 "${Y[@]}"
median "h264_vaapi, default" chain "${VA[@]}" "${vf[@]}" -c:v h264_vaapi
median "h264_vaapi, bf 0, async 1" chain "${VA[@]}" "${vf[@]}" -c:v h264_vaapi -bf 0 -async_depth 1;;
esac
