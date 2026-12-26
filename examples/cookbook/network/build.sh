#!/bin/bash
# build.sh SUBJECT DIR: build one program of the cookbook in the six languages.
#   SUBJECT: rtp, srt, manifest, whip, latency. Result: DIR/{c,cpp,go,rust,python,nodejs}
set -u; S=$1; mkdir -p "$2"; D=$(cd "$2" && pwd); cd "$(dirname "$0")" || exit 1; HERE=$PWD
export GOTOOLCHAIN=local GOCACHE=${GOCACHE:-$D/.go} CARGO_TARGET_DIR=$D/.rust; [ -w "$HOME" ] || export HOME=$D
CW="-O2 -Wall -Wextra"; XW="-std=c++23 -O2 -Wall -Wextra -Wno-missing-field-initializers"
case $S in
    srt) L=$(pkg-config --cflags --libs srt);;
    whip) L=$(pkg-config --cflags --libs gstreamer-webrtc-1.0 gstreamer-sdp-1.0);;
    *) L=-lm;;
esac
pids=()
(cd c && gcc $CW "$S.c" -o "$D/c" $L) & pids+=($!)
if [ "$S" = whip ]; then
    (cmake -S cpp -B "$D/.cmake" -DCMAKE_BUILD_TYPE=Release && cmake --build "$D/.cmake" -j6 --target whip \
        && cp "$D/.cmake/whip" "$D/cpp") > "$D/.cmake.log" 2>&1 & pids+=($!)
    (cd go && go build -o "$D/whipd" ./whipd) & pids+=($!)
else
    (cd cpp && g++ $XW -I../c "$S.cpp" -o "$D/cpp" $L) & pids+=($!)
fi
(cd go && go build -o "$D/go" "./$S") & pids+=($!)
f=(); case $S in srt|manifest|whip) f=(--features "$S");; esac
(cd rust && cargo build -q --release -j6 "${f[@]}" --bin "$S" && cp "$D/.rust/release/$S" "$D/rust") & pids+=($!)
py=python3
[ "$S" = whip ] && { python3 -m venv "$D/.venv" && "$D/.venv/bin/pip" -q install aiortc; py=$D/.venv/bin/python; } 
case $S in srt|manifest|whip) [ -d nodejs/node_modules ] || npm --prefix nodejs install --silent --no-audit --no-fund;; esac
printf '#!/bin/sh\nexec %s %s/python/%s.py "$@"\n' "$py" "$HERE" "$S" > "$D/python"
printf '#!/bin/sh\nexec node %s/nodejs/%s.mjs "$@"\n' "$HERE" "$S" > "$D/nodejs"
chmod +x "$D/python" "$D/nodejs"
rc=0; for p in "${pids[@]}"; do wait "$p" || rc=1; done
[ $rc = 0 ] || echo "build of $S failed (see $D/.cmake.log for C++)" >&2
exit $rc
