#!/bin/bash
# The same program, a scene cut detector, in C++23, Python, Go, Rust, and Node.js.
# Needs the network: the bindings are downloaded.
set -eu
W=$(mktemp -d); cd examples/ffmpeg
ffmpeg -v error -f lavfi -i "testsrc2=s=1280x720:r=30:d=1" -f lavfi -i "smptehdbars=s=1280x720:r=30:d=1" \
    -f lavfi -i "color=white:s=1280x720:r=30:d=1" -filter_complex "concat=n=3,format=yuv420p" "$W/t.mp4"
one() { local n=$1; shift; { echo "--- $n"; "$@"; } > "$W/$n.log" 2>&1 || echo "FAILED ($?)" >> "$W/$n.log"; }
cpp() { make -s -C cpp && cpp/bin/scenecut "$W/t.mp4" && ! cpp/bin/scenecut /none; }
py()   { python3 -m venv "$W/v" && "$W/v/bin/pip" -q install av numpy && "$W/v/bin/python" -c 'import av; print("PyAV", av.__version__, av.library_versions["libavcodec"])' \
         && "$W/v/bin/python" python/scenecut.py "$W/t.mp4" && "$W/v/bin/python" python/encode.py "$W/p.mp4" 2 && ffprobe -v error -show_entries stream=codec_name,nb_frames -of compact "$W/p.mp4"; }
golang() { cd go; export PKG_CONFIG_PATH=/opt/ffmpeg9/lib/pkgconfig GOFLAGS=-mod=mod CGO_LDFLAGS="-Wl,-rpath,/opt/ffmpeg9/lib" GOPATH=$W/go; go vet ./... ; go build -o "$W/sc" . && "$W/sc" "$W/t.mp4"; }
rust() { cd rust; CARGO_HOME=$W/cargo cargo build -q --release --target-dir "$W/target" 2>&1 | tail -20; "$W/target/release/scenecut" "$W/t.mp4"; }
node_() {
    node nodejs/scenecut-pipe.mjs "$W/t.mp4"
    mkdir "$W/n22" "$W/n"; cp nodejs/*.mjs "$W/n"
    cd "$W/n22"; echo '{}' > package.json; npm i --silent node@22       # node-av needs 22.18
    export PATH=$W/n22/node_modules/.bin:$PATH
    cd "$W/n"; echo '{"type":"module"}' > package.json; npm i --silent --no-fund node-av
    node scenecut-av.mjs "$W/t.mp4"
}
one cpp cpp & one python py & one node node_ & wait
one go golang & one rust rust & wait
cat "$W"/*.log; ! grep -q FAILED "$W"/*.log
