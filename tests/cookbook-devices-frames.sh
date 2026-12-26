#!/bin/bash
# Chapter 45: all 36 combinations of sender and receiver share frames through a sealed memfd.
# The crate libc and the module golang.org/x/sys are downloaded.
set -u; E=$PWD/examples/cookbook/devices; B=$(mktemp -d); fail=0; export NATIVE=$B/native.node
gcc -std=gnu17 -O2 -Wall -Wextra -o "$B/c" "$E/c/frames.c" & g++ -std=c++23 -O2 -Wall -Wextra -o "$B/cpp" "$E/cpp/frames.cpp" &
gcc -std=gnu17 -O2 -Wall -Wextra -shared -fPIC -I/usr/include/node -o "$NATIVE" "$E/nodejs/native.c" &
(cd "$E/go/frames" && go mod tidy 2>/dev/null; go build -o "$B/go" .) & (cd "$E/rust" && cargo build -q --release --target-dir "$B/target" && cp "$B/target/release/frames" "$B/rust") &
wait; [ -n "${SHOW_LOCK:-}" ] && { cp "$E/go/frames/go.mod" "$E/go/frames/go.sum" results/; }
printf '#!/bin/sh\nexec python3 %s "$@"\n' "$E/python/frames.py" > "$B/python"; printf '#!/bin/sh\nexec node %s "$@"\n' "$E/nodejs/frames.mjs" > "$B/nodejs"; chmod +x "$B"/{python,nodejs}
ALL="c cpp go rust python nodejs"
echo "--- 100 frames/s, median latency of the notification in microseconds (line: sender, column: receiver)"
echo "sender $ALL"
for s in $ALL; do
    row=$s
    for r in $ALL; do
        timeout 15 "$B/$s" send "$B/$s$r" 60 100 & o=$(timeout 15 "$B/$r" recv "$B/$s$r"); wait $!
        if [ "$(jq -r '"\(.frames) \(.errors)"' <<<"$o")" = "60 0" ]; then row+=" $(jq .p50_us <<<"$o")"; else row+=" FAIL"; fail=1; fi
    done; echo "$row"
done
echo "--- maximum rate, same language on both sides"
for s in $ALL; do "$B/$s" send "$B/m$s" 1500 0 & o=$("$B/$s" recv "$B/m$s"); wait $!; echo "$s $o"; [ "$(jq .errors <<<"$o")" = 0 ] || fail=1; done
echo "--- the receiver cannot write, and nobody can shrink the file"
python3 - <<P
import sys, os, mmap, fcntl; sys.path.insert(0, "$E/python"); import frames
fd, m = frames.create()
for name, f in (("write mapping", lambda: mmap.mmap(fd, 4096)), ("truncate", lambda: os.ftruncate(fd, 0)), ("write()", lambda: os.write(fd, b"x"))):
    try: f(); print("FAIL", name); sys.exit(1)
    except PermissionError as e: print("refused:", name, "->", e.strerror)
P
[ $? = 0 ] || fail=1
[ $fail = 0 ] && echo "PASS 36 combinations"
exit $fail
