#!/bin/bash
# Builds and runs the GStreamer examples in C++23, Rust, Go, Python and Node.js.
#   gst-languages.sh [cpp|python|rust|go|node ...]     default: all
# Needs network access (crates, Go modules, npm). Node.js needs libgirepository1.0-dev,
# libcairo2-dev and python3-setuptools; the part is skipped when they are missing.
set -u; cd "$(dirname "$0")/../examples/gstreamer" || exit 1
T=$(mktemp -d); rc=0; W=" ${*:-cpp python rust go node} "
export GOPATH=${GOPATH:-$T/go} GOCACHE=${GOCACHE:-$T/gocache} CARGO_TARGET_DIR=${CARGO_TARGET_DIR:-$T/target}
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=1280x720:rate=30 -f lavfi -i "sine=440:sample_rate=48000,volume=-6dB" \
       -t 3 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a flac "$T/in.mkv"
case $W in *" cpp "*)
    g++ -std=c++23 -O2 -Wall -Wextra $(pkg-config --cflags gstreamer-app-1.0 gstreamer-video-1.0) -o "$T/thumb" cpp/thumbnail.cpp \
        $(pkg-config --libs gstreamer-app-1.0 gstreamer-video-1.0) && "$T/thumb" "file://$T/in.mkv" "$T/t" 0.5 1.5 2.5; ok $? cpp
    file "$T"/t-2.ppm | sed 's/.*: //'
    "$T/thumb" file:///nonexistent "$T/t" 0; [ $? = 1 ]; ok $? cpp-error;; esac
case $W in *" python "*)
    python3 python/recorder.py "$T/r.mkv" --seconds 6 --fail-at 2 && \
        ffprobe -v error -count_frames -show_entries stream=nb_read_frames -of csv=p=0 "$T/r.mkv" | tr -d , | awk '{print $1" frames in the file"; exit !($1 > 165 && $1 < 215)}'; ok $? python-recorder
    # the loader opens libpythonX.Y.so, a name that only the -dev package installs
    mkdir -p "$T/lib"; ln -sf "$(ldconfig -p | awk '/libpython3\..*so\.1/{print $NF; exit}')" "$T/lib/libpython$(python3 -c 'import sys; print("%d.%d" % sys.version_info[:2])').so"
    LD_LIBRARY_PATH=$T/lib GST_REGISTRY=$T/pyreg GST_PLUGIN_PATH=$PWD/python/plugins gst-launch-1.0 -m audiotestsrc num-buffers=20 volume=0.1 ! pylevel ! fakesink 2>&1 | grep -m1 'pylevel, rms' ; ok "${PIPESTATUS[1]}" python-element;; esac
case $W in *" rust "*)
    (cd rust && cargo build -q -j4) && mkdir -p "$T/seg" && "$CARGO_TARGET_DIR/debug/segmenter" "$T/seg" 2 3; ok $? rust-segmenter
    ls -s --block-size=K "$T/seg"
    export GST_PLUGIN_PATH=$CARGO_TARGET_DIR/debug GST_REGISTRY=$T/rreg
    gst-inspect-1.0 timebar | sed -n '/Factory/,/Klass/p' && gst-launch-1.0 -q videotestsrc num-buffers=60 pattern=black ! video/x-raw,format=I420,width=320,height=180,framerate=30/1 ! timebar period=2000000000 ! multifilesink location="$T/f.yuv" && \
        [ "$(od -An -tu1 -j$((320*179)) -N1 "$T/f.yuv" | tr -d ' ')" = 235 ] && [ "$(od -An -tu1 -j$((320*180-1)) -N1 "$T/f.yuv" | tr -d ' ')" = 40 ]; ok $? rust-plugin
    unset GST_PLUGIN_PATH GST_REGISTRY;; esac
case $W in *" go "*)
    (cd go && go mod tidy 2>&1 | grep -v downloading; GOFLAGS=-p=4 go build -o "$T/meter" . && "$T/meter" "file://$T/in.mkv"); ok $? go
    cp go/go.sum ../../results/gst-go.sum;; esac
case $W in *" node "*)
    if pkg-config --exists gobject-introspection-1.0 cairo; then
        (cd nodejs && npm install --no-fund --no-audit 2>&1 | grep -v WARN
         node snapshot-server.mjs 8091 & p=$!; for i in 1 2 3 4 5 6; do sleep 1; curl -sf localhost:8091/snapshot.jpg -o "$T/s.jpg" && break; done
         file "$T/s.jpg" | sed 's/.*: //'; curl -s localhost:8091/pipeline.dot | head -2; kill $p; wait $p; file "$T/s.jpg" | grep -q 'JPEG.*640x360'); ok $? node
    else echo "SKIP node: install libgirepository1.0-dev libcairo2-dev python3-setuptools"; fi;; esac
exit $rc
