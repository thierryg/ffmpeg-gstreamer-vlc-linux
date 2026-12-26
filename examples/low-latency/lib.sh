# lib.sh: functions for the latency experiments. Source this file.
# The chain is:  framestamp gen | encoder and sender | network | receiver and decoder | framestamp read
W=${W:-1280} H=${H:-720} FPS=${FPS:-30} N=${N:-240}
LL_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
gcc -O2 "$LL_DIR/c/framestamp.c" -o /tmp/framestamp -lm
gen() { /tmp/framestamp gen "$W" "$H" "$FPS" "${1:-$N}"; }
read_stamps() { /tmp/framestamp read "$W" "$H" 60; }
# RAW: input options for raw frames that arrive in a pipe, without analysis delay
RAW=(-hide_banner -nostdin -v error -f rawvideo -pix_fmt yuv420p -video_size "${W}x$H" -framerate "$FPS"
     -probesize 32 -analyzeduration 0 -fflags nobuffer)
# LOW: input options of a low-latency FFmpeg receiver
LOW=(-hide_banner -nostdin -v error -fflags nobuffer -flags low_delay -threads 1 -probesize 100000 -analyzeduration 0)
# One thread: the raw "encoder" uses frame threads by default, and each thread holds one frame
OUT=(-fps_mode passthrough -threads 1 -flush_packets 1 -f rawvideo -pix_fmt yuv420p -)
X264=(-c:v libx264 -preset veryfast -tune zerolatency -b:v 4M -maxrate 4M -bufsize 400k -g 60 -pix_fmt yuv420p)
# median NAME COMMAND...: run a measurement three times, print the run with the median p50
median() {
    local name=$1 i; shift
    for i in 1 2 3; do "$@" 2>&1 | grep -E 'latency ms' ; done | sort -t: -k2 -V |
        awk -v n="$name" '{for(i=1;i<=NF;i++)if($i=="p50")v[NR]=$(i+1);l[NR]=$0}
            END{if(!NR){printf "%-34s failed\n",n;exit}
                for(i=1;i<=NR;i++)for(j=i+1;j<=NR;j++)if(v[j]<v[i]){t=v[i];v[i]=v[j];v[j]=t;t=l[i];l[i]=l[j];l[j]=t}
                sub(/.*latency ms: /,"",l[int((NR+1)/2)]);printf "%-34s %s\n",n,l[int((NR+1)/2)]}'
}
