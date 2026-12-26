#!/bin/bash
# LAB-DBG-03: find a hidden conversion in a filter graph, then remove it.
set -eu; cd "$(mktemp -d)"
ffmpeg9 -v error -f lavfi -i testsrc2=s=1280x720:r=30:d=6 -pix_fmt yuv420p10le -c:v libx265 -x265-params log-level=error in.mp4
G="split[a][b];[b]scale=320:-2[s];[a]negate[n];[n][s]overlay=W-w-20:H-h-20"
run() { ffmpeg9 -hide_banner -y -v verbose -nostdin -benchmark -i in.mp4 -filter_complex "[0:v]$1[v]" -map '[v]' -c:v ffv1 -print_graphs_file "$2.json" -print_graphs_format json "$2.mkv" 2> "$2.log"
  ffmpeg9 -v error -y -i in.mp4 -filter_complex "[0:v]$1[v]" -map '[v]' -frames:v 1 -c:v ffv1 -print_graphs_file "$2.html" -print_graphs_format mermaidhtml "$2-1.mkv"
  echo "== $2: output $(ffprobe -v error -show_entries stream=pix_fmt -of csv=p=0 "$2.mkv"), CPU $(grep -oP 'utime=\K[0-9.]+' "$2.log") s"
  grep -oP "auto-inserting filter '\K[^']+' between the filter '[^']+' and the filter '[^']+" "$2.log" | sort -u | sed "s/^/   inserted: /; s/'//g" || true
  grep -oP 'fmt:[a-z0-9]+ .*-> .*fmt:[a-z0-9]+' "$2.log" | grep -oP 'fmt:\K[a-z0-9]+' | paste -d' ' - - | sort -u | sed 's/ / -> /; s/^/   conversion: /'; }
run "$G" before
run "$G:format=yuv420p10" after
jq -r '[.. | objects | select(has("filter_name")) | .filter_name] | unique | join(" ")' after.json || jq -c 'keys' after.json
ls -s ./*.html
mkdir -p "$OLDPWD/results/LAB-DBG-03" && cp ./*.html ./*.json "$OLDPWD/results/LAB-DBG-03/"
[ "$(ffprobe -v error -show_entries stream=pix_fmt -of csv=p=0 after.mkv)" = yuv420p10le ] && echo "PASS: the 10 bits are preserved"
