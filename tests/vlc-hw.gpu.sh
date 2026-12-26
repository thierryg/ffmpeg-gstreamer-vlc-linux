#!/bin/bash
# Hardware decoding in VLC: which decoder is really used, for each value of --avcodec-hw, with
# the CPU time of the process. Needs a render node; Xvfb gives a display without a GPU.
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; rc=0; T=$(mktemp -d)
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=1920x1080:rate=60 -t 5 -c:v libx264 -preset fast -b:v 12M -pix_fmt yuv420p "$T/h264.mp4" &
ffmpeg -v error -f lavfi -i testsrc2=size=1920x1080:rate=60 -t 5 -c:v libx265 -preset ultrafast -x265-params log-level=error -pix_fmt yuv420p10le "$T/hevc10.mp4" & wait
Xvfb :9 -screen 0 1280x720x24 >/dev/null 2>&1 & X=$!; export DISPLAY=:9; sleep 1
run() { # NAME FILE ARGS
    local n=$1 f=$2; shift 2
    { TIMEFORMAT='%U %S'; time timeout 25 cvlc -vv --no-color --aout=adummy --play-and-exit "$@" "$f" > "$T/log" 2>&1; } 2> "$T/time"
    printf '%-22s cpu %5.2f s | %s\n' "$n" "$(awk '{print $1+$2}' "$T/time")" \
        "$(grep -oE 'Using .* for hardware decoding|using hw decoder module "[a-z0-9_]+"|using vout display module "[a-z0-9_]+"' "$T/log" | sort -u | tr '\n' ';')"
}
for f in h264.mp4 hevc10.mp4; do echo "== $f"
    run "none, yuv" "$T/$f" --avcodec-hw=none --vout=yuv --yuv-file=/dev/null
    run "vaapi_drm, yuv" "$T/$f" --avcodec-hw=vaapi_drm --vout=yuv --yuv-file=/dev/null
    grep -q 'for hardware decoding' "$T/log"; ok $? "VA-API decoding of $f is proved by the log"
    run "any, vdummy" "$T/$f" --avcodec-hw=any --vout=vdummy
    run "any, xcb_x11 on Xvfb" "$T/$f" --avcodec-hw=any --vout=xcb_x11
done
kill $X; unset DISPLAY
echo "== wrong option"; timeout 5 cvlc --vaapi-drm-device=/dev/dri/renderD128 "$T/h264.mp4" 2>&1 | head -4
echo "== application log"
make -s -C examples/vlc/c
VLC_HW=vaapi_drm VLC_VOUT=yuv timeout 20 examples/vlc/c/bin/vlc_log "$T/h264.mp4" nothing 2>&1 | tee "$T/a"
grep -q 'decoding: yes' "$T/a"; ok $? "LibVLC log callback detects hardware decoding"
echo "== transcode"
timeout 40 cvlc -vv --no-color --avcodec-hw=vaapi_drm "$T/h264.mp4" --sout '#transcode{vcodec=h264,venc=x264{preset=ultrafast},vb=4000,scale=0.5,acodec=none}:std{access=file,mux=mp4,dst='"$T"'/a.mp4}' vlc://quit 2>&1 | grep -oE 'Using .* for hardware decoding|using hw decoder.*|x264 encoder.*frame I.*' | head -3
timeout 40 cvlc -vv --no-color "$T/h264.mp4" --sout '#transcode{vcodec=h264,venc=avcodec{codec=h264_nvenc},vb=4000,acodec=none}:std{access=file,mux=mp4,dst='"$T"'/n.mp4}' vlc://quit > "$T/nv" 2>&1; grep -iE 'nvenc|avcodec encoder' "$T/nv" | sed 's/^\[[0-9a-f]*\] //' | head -6; ffprobe -v error -show_entries stream=codec_name,width,height,nb_frames:stream_tags=encoder -of compact "$T/n.mp4"
exit $rc
