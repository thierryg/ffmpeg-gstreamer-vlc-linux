#!/bin/bash
# Complete report of a problem: system report, log collection, log analysis, graphs, one archive.
set -eu
R=$PWD/results/LAB-DBG-15; mkdir -p "$R"
(cd tools/multimedia-diagnostics && python3 -m mmdiag comprehensive -f md,json,html,svg -o "$R/system") || [ $? = 1 ]
bash examples/logging/collect-logs.sh "$R/run" ffmpeg -nostdin -loglevel level+warning -vaapi_device /dev/dri/renderD190 \
    -f lavfi -i testsrc2=d=1 -vf format=nv12,hwupload -c:v h264_vaapi -f null - || echo "the failure is expected"
bash examples/logging/collect-logs.sh "$R/run-ok" gst-launch-1.0 -q videotestsrc num-buffers=25 ! x264enc ! h264parse ! fakesink
python3 tools/log-analyzer/mmlog.py -o md "$R"/run/output.log > "$R/log-report.md"
python3 tools/pipeline-visualizer/mmviz.py gst -o "$R/graphs" "$R"/run-ok/dot/*PAUSED_PLAYING.dot
tar czf "$R/report.tar.gz" -C "$R" system run run-ok graphs log-report.md
sed -n '/## Problems/,$p' "$R/log-report.md"; tar tzf "$R/report.tar.gz" | grep -v '/$' | wc -l; ls -l "$R/report.tar.gz"
grep -q hardware-acceleration "$R/log-report.md"
