#!/bin/bash
# Throughput and CPU cost of the links between two processes: 1920x1080 I420, 600 frames.
# Median of RUNS runs. The first gst-launch of a new container scans all the plugins: the
# warm-up keeps this time out of the first result.
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; cd "$(mktemp -d)" || exit 1
N=600; RUNS=${RUNS:-5}
SRC="gst-launch-1.0 -q videotestsrc num-buffers=$N pattern=solid-color ! video/x-raw,format=I420,width=1920,height=1080,framerate=60/1"
CAPS="video/x-raw,format=I420,width=1920,height=1080,framerate=60/1"
SINK="fakesink sync=false"; M=$((N - 20))   # the readers stop first, then the writer is ended
gst-launch-1.0 -q videotestsrc num-buffers=1 ! fakesink; ffmpeg -v error -f lavfi -i nullsrc -frames:v 1 -f null -
b() { # NAME COMMAND
    local t0 t1 i
    for ((i = 0; i < RUNS; i++)); do
        rm -f s u; t0=$(date +%s.%N)
        { TIMEFORMAT='%U %S'; time bash -c "$2" >/dev/null 2>&1; } 2> t; t1=$(date +%s.%N)
        echo "$(echo "$t1-$t0" | bc) $(awk '{print $1+$2}' t)"
    done | sort -n | sed -n "$((RUNS / 2 + 1))p" | awk -v n="$1" -v N=$N \
        '{printf "%-30s %5.0f frames/s  %5.1f GB/s  cpu %.2f ms/frame\n", n, N/$1, N*3110400/$1/1e9, $2*1000/N}'
}
w() { echo "while [ ! -S $1 ]; do sleep .005; done"; }
b "same process, queue" "$SRC ! queue ! $SINK"
b "pipe y4m, gst to gst" "$SRC ! y4menc ! fdsink fd=1 | gst-launch-1.0 -q fdsrc fd=0 ! y4mdec ! $SINK"
b "same, fdsrc blocksize=1M" "$SRC ! y4menc ! fdsink fd=1 | gst-launch-1.0 -q fdsrc fd=0 blocksize=1048576 ! y4mdec ! $SINK"
b "pipe y4m, gst to ffmpeg" "$SRC ! y4menc ! fdsink fd=1 | ffmpeg -v error -i - -f null -"
b "shmsink" "$SRC ! shmsink socket-path=s shm-size=40000000 wait-for-connection=true sync=false & $(w s); gst-launch-1.0 -q shmsrc socket-path=s num-buffers=$M ! $CAPS ! $SINK; kill %1; wait"
b "unixfdsink" "$SRC ! unixfdsink socket-path=u sync=false wait-for-connection=true & $(w u); gst-launch-1.0 -q unixfdsrc socket-path=u num-buffers=$M ! $SINK; kill %1; wait"
