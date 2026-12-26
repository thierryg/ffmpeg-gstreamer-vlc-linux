#!/bin/bash
# LAB-DBG-02: three caps failures, and how to find the pad and the field that cause them.
set -u; O=${1:-$(mktemp -d)}; cd "$O"; export GST_DEBUG_NO_COLOR=1; n=0
case_() { echo; echo "=== $1"; }
# BOOK:static
case_ "1. incompatible templates: refused before the start"
gst-launch-1.0 -q videotestsrc num-buffers=5 ! audioconvert ! fakesink 2>&1 | grep WARN && n=$((n+1))
gst-inspect-1.0 audioconvert | sed -n '/SINK template/,/format/p'
# BOOK:runtime
case_ "2. compatible templates, impossible caps: refused at run time"
gst-launch-1.0 -q videotestsrc num-buffers=30 ! video/x-raw,format=I420 ! x264enc ! h264parse \
    ! matroskamux ! filesink location=in.mkv
GST_DEBUG=GST_CAPS:4,GST_PADS:4,basetransform:4,parsebin:2,decodebin3:4 GST_DEBUG_FILE=2.log \
    gst-launch-1.0 -v filesrc location=in.mkv ! decodebin3 ! video/x-raw,format=RGB ! fakesink \
    > 2.out 2>&1 || n=$((n+1))
grep -E '^(ERROR|WARNING|streaming stopped|Delayed)|reason' 2.out | cut -c1-160
echo "--- the last caps offered, and the pad link that failed"
grep -E 'src: caps = video/x-raw' 2.out | tail -1 | cut -c1-150
grep -m2 -iE 'link.*(failed|no common)|could not link' 2.log | cut -c1-190
# BOOK:profile
case_ "3. the pipeline runs, but the format is not the one you think"
gst-launch-1.0 -v videotestsrc num-buffers=5 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/'
gst-launch-1.0 -v videotestsrc num-buffers=5 ! video/x-raw,format=I420 ! x264enc ! fakesink 2>&1 |
    grep -m1 -oE 'x264enc0.GstPad:src: caps.*profile=\(string\)[a-z0-9:.-]+' | sed 's/caps.*profile/... profile/' && n=$((n+1))
# BOOK:repair
case_ "repair of case 2: an element that converts"
gst-launch-1.0 -q videotestsrc num-buffers=5 ! video/x-raw,format=NV12,width=640 ! videoconvert \
    ! video/x-raw,format=RGB ! fakesink && echo "runs" && n=$((n+1))
# BOOK:end
[ $n = 4 ] && echo "PASS LAB-DBG-02"
