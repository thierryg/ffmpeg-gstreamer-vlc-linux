#!/bin/bash
# Unified JSON log of the three frameworks, journal protocol, log collection, log rotation.
set -eu
R=results/logging; mkdir -p $R
cc -Wall -Wextra examples/logging/unified_log.c -o /tmp/ul $(pkg-config --cflags --libs libavformat libavutil gstreamer-1.0 libvlc)
python3 - <<'P' &
import socket, os
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); s.bind("/tmp/j"); s.settimeout(20)
open("results/logging/journal.txt", "wb").write(s.recv(4096))
P
while [ ! -S /tmp/j ]; do sleep .1; done
head -c 5000 /dev/urandom > /tmp/broken.mp4
MM_JOURNAL=/tmp/j MM_SESSION=call-42 timeout 20 /tmp/ul /tmp/broken.mp4 2> $R/unified.jsonl; wait
jq -r '[.framework,.severity,.component,.message[0:80]]|@tsv' $R/unified.jsonl
[ "$(jq -r .framework $R/unified.jsonl | sort -u | wc -l)" = 3 ]; cat $R/journal.txt; grep -q MM_SESSION=call-42 $R/journal.txt
bash examples/logging/collect-logs.sh $R/run gst-launch-1.0 videotestsrc num-buffers=5 ! video/x-raw,format=NV12 ! capsfilter caps=video/x-raw,format=I420 ! fakesink || true
ls -R $R/run; cat $R/run/meta.json $R/run/output.log
python3 tools/log-analyzer/mmlog.py $R/run/output.log $R/run/gst.log@$(jq .start_epoch $R/run/meta.json)
if command -v logrotate; then head -c 60M /dev/zero > /tmp/media.json; sed 's|^/var/log.*{|/tmp/media.json {|' examples/logging/logrotate-media.conf > /tmp/lr; chmod 600 /tmp/lr; logrotate -s /tmp/st /tmp/lr; ls -l /tmp/media.json*; fi
command -v rsyslogd || echo "rsyslog absent"
