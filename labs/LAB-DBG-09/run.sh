#!/bin/bash
# LAB-DBG-09: capture a GStreamer log once, then answer questions with filters.
set -u; O=${1:-$(mktemp -d)}; cd "$O"; export GST_DEBUG_NO_COLOR=1
P="videotestsrc num-buffers=90 ! video/x-raw,format=I420,width=640,height=360,framerate=30/1 ! queue
   ! x264enc tune=zerolatency name=enc ! h264parse ! mp4mux ! filesink location=o.mp4"
# BOOK:levels
for l in 2 3 4 5 6; do          # cost of each level: lines, size, time
    a=$(date +%s%N); GST_DEBUG=$l GST_DEBUG_FILE=l$l.log gst-launch-1.0 -q $P; b=$(date +%s%N)
    printf 'level %s: %7s lines %9s bytes %6s ms\n' $l "$(wc -l < l$l.log)" "$(stat -c %s l$l.log)" "$(((b-a)/1000000))"
done
# BOOK:targeted
echo "=== one element, one subject"
GST_DEBUG=2,x264enc:5,GST_STATES:4 GST_DEBUG_FILE=enc.log gst-launch-1.0 -q $P
wc -l < enc.log
# BOOK:filter
echo "=== categories with the most lines"
awk '{print $5}' l5.log | sort | uniq -c | sort -rn | head -6
echo "=== state changes of one element"
grep -E 'GST_STATES.*<enc>' enc.log | sed -E 's/^([0-9:.]+) .*GST_STATES +[^ ]+ */\1 /' | head -6
echo "=== threads"
awk '{print $3}' l5.log | sort | uniq -c
echo "=== longest silence in the log"
awk '{split($1,a,":"); t=a[1]*3600+a[2]*60+a[3]; if (NR>1 && t-p>m) {m=t-p; l=$0} p=t}
     END {printf "%.1f ms before: %s\n", m*1000, substr(l,1,150)}' l5.log
# BOOK:end
[ "$(wc -l < l5.log)" -gt "$(wc -l < l3.log)" ] && grep -q '<enc>' enc.log && echo "PASS LAB-DBG-09"
