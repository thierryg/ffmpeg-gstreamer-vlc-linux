#!/bin/bash
# LAB-DBG-01: write the graph of a pipeline at each state change, convert it, compare two graphs.
set -eu; O=${1:-$(mktemp -d)}; mkdir -p "$O/good" "$O/bad"; cd "$O"
# BOOK:good
ffmpeg -v error -y -f lavfi -i testsrc2=size=640x360:rate=30 -f lavfi -i sine -t 2 \
       -c:v libx264 -pix_fmt yuv420p -c:a aac in.mp4
GST_DEBUG_DUMP_DOT_DIR=$O/good gst-launch-1.0 -q uridecodebin3 uri=file://$O/in.mp4 name=d \
    d. ! queue ! videoconvert ! fakesink   d. ! queue ! audioconvert ! fakesink
# BOOK:bad
# the same pipeline, but the video branch asks for an impossible format
GST_DEBUG_DUMP_DOT_DIR=$O/bad gst-launch-1.0 -q uridecodebin3 uri=file://$O/in.mp4 name=d \
    d. ! queue ! video/x-raw,format=RGB ! fakesink \
    d. ! queue ! audioconvert ! fakesink > bad/log 2>&1 || true
# BOOK:convert
for f in good/*.dot bad/*.dot; do
    dot -Tsvg "$f" -o "${f%.dot}.svg"
done
# BOOK:compare
pads() {    # one line per element, and one line per set of caps
    grep -oE 'label="(Gst[A-Za-z0-9]+)\\n[a-z0-9_-]+' "$1" | sed 's/label="//; s/\\n/ /' | sort -u
    grep -oE '(video|audio)/x-raw[^"]*format: *[A-Z0-9_]+' "$1" | sed 's/\\l//g; s/  */ /g' | sort | uniq -c
}
# BOOK:end
echo "graphs of the good run:"; ls good/*.dot | sed 's/.*-gst-launch/gst-launch/'
echo "graphs of the bad run:";  ls bad/*.dot  | sed 's/.*-gst-launch/gst-launch/'
echo "error: $(grep -m1 ERROR bad/log)"
g=$(ls good/*PAUSED_PLAYING.dot | head -1); b=$(ls bad/*.dot | grep -m1 -E 'error' || ls bad/*.dot | tail -1)
pads "$g" > g.txt; pads "$b" > b.txt
echo "elements and formats, good (<) and bad (>):"; diff g.txt b.txt || true
for e in dot neato fdp sfdp circo twopi; do
    printf '%-6s %s\n' $e "$( { TIMEFORMAT=%R; time $e -Tsvg "$g" -o $e.svg 2>/dev/null; } 2>&1 ) s, $(stat -c %s $e.svg 2>/dev/null) bytes"
done
[ -s "${g%.dot}.svg" ] && [ -s g.txt ] && ! cmp -s g.txt b.txt && echo "PASS LAB-DBG-01"
