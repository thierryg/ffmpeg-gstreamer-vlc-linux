#!/bin/bash
# Compile and run the LibVLC examples in six languages, and the VLC module.
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR; rc=0; T=$(mktemp -d)
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=25 -f lavfi -i "sine=440:r=48000" -t 4 \
    -c:v libx264 -pix_fmt yuv420p -g 25 -c:a aac -metadata title="Test pattern" -metadata:s:a language=eng "$T/in.mp4"
E=examples/vlc
make -s -C $E/c; ok $? "build C"
$E/c/bin/vlc_play "$T/in.mp4" 2>&1 | tee "$T/play"; grep -q EndReached "$T/play"; ok $? "vlc_play"
$E/c/bin/vlc_play /nonexistent.mp4 >/dev/null 2>&1; [ $? = 1 ]; ok $? "vlc_play reports an error"
$E/c/bin/vlc_probe "$T/in.mp4" 2>&1 | tee "$T/probe"; grep -q '640x360' "$T/probe"; ok $? "vlc_probe"
$E/c/bin/vlc_frames "$T/in.mp4" "$T/f.pgm" | tee "$T/fr"; grep -q '640x360' "$T/fr" && grep -q 'dBFS' "$T/fr" && [ "$(head -c2 "$T/f.pgm")" = P5 ]; ok $? "vlc_frames"
$E/c/bin/vlc_log "$T/in.mp4" avcodec 0 > "$T/log"; head -4 "$T/log"; jq -e .msg "$T/log" >/dev/null; ok $? "vlc_log writes valid JSON"
$E/c/bin/vlc_devices 2>/dev/null > "$T/dev"; ok $? "vlc_devices"; cut -c1-170 "$T/dev"
$E/c/bin/vlc_memory "$T/in.mp4" 2>/dev/null; ok $? "vlc_memory: callbacks and equalizer"
g++ -std=c++23 -O2 -Wall -Wextra $E/cpp/player.cpp -o "$T/pp" $(pkg-config --cflags --libs libvlc) && "$T/pp" "$T/in.mp4"; ok $? "C++23"
python3 $E/python/vlc_player.py "$T/in.mp4"; ok $? "Python"
(cd $E/go && go mod tidy >/dev/null 2>&1 && go build -o "$T/govlc" . && "$T/govlc" "$T/in.mp4"); ok $? "Go"
(cd $E/rust && cargo build -q --release 2>&1 && ./target/release/vlc-ffi "$T/in.mp4"); ok $? "Rust"
(cd $E/nodejs && npm install --silent >/dev/null 2>&1; node player.mjs "$T/in.mp4"); ok $? "Node.js"
make -s -C $E/module; ok $? "build module"
export VLC_PLUGIN_PATH=$PWD/$E/module/bin
timeout 20 cvlc -vv --no-color --video-filter=lumabar --lumabar-invert --vout=vdummy --aout=adummy "$T/in.mp4" vlc://quit > "$T/m" 2>&1
grep lumabar "$T/m" | sed 's/^\[[0-9a-f]*\] //' | head -5; grep -q 'mean luma' "$T/m"; ok $? "module runs"
vlc --no-color -p lumabar 2>/dev/null | head -12
timeout 30 cvlc -q "$T/in.mp4" --sout '#transcode{vcodec=h264,vfilter=lumabar{invert},acodec=none}:std{access=file,mux=mp4,dst='"$T"'/o.mp4}' vlc://quit 2>/dev/null
ffmpeg -v error -i "$T/o.mp4" -vf 'select=eq(n\,30)' -frames:v 1 results/lumabar.png; ok $? "module in a transcode"
cp $E/go/go.sum results/vlc-go.sum 2>/dev/null
exit $rc
