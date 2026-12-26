#!/bin/bash
# Chapter 45: JSON logs and the benchmark harness, in the six languages. In the C program, the two
# libraries share one callback of libavutil: all decoder messages have the source "ffmpeg".
set -u; E=$PWD/examples/cookbook/devices; B=$(mktemp -d); fail=0; export NATIVE=$B/native.node
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; fail=1; fi; }
AV=$(pkg-config --cflags --libs libavformat libavcodec libavutil); GST=$(pkg-config --cflags --libs gstreamer-1.0)
gcc -std=gnu17 -O2 -Wall -o "$B/log-c" "$E/c/logjson.c" $GST $AV & g++ -std=c++23 -O2 -Wall -Wextra -o "$B/log-cpp" "$E/cpp/logjson.cpp" $AV &
gcc -std=gnu17 -O2 -Wall -Wextra -o "$B/bench-c" "$E/c/bench.c" & g++ -std=c++23 -O2 -Wall -Wextra -o "$B/bench-cpp" "$E/cpp/bench.cpp" &
for p in logjson bench; do rustc -O --edition 2021 -o "$B/${p/json}-rust" "$E/rust/$p.rs" & go build -o "$B/${p/json}-go" "$E/go/$p.go" & done
gcc -std=gnu17 -O2 -shared -fPIC -I/usr/include/node -o "$NATIVE" "$E/nodejs/native.c" & wait
for p in logjson bench; do
    printf '#!/bin/sh\nexec python3 %s "$@"\n' "$E/python/$p.py" > "$B/${p/json}-python"; printf '#!/bin/sh\nexec node %s "$@"\n' "$E/nodejs/$p.mjs" > "$B/${p/json}-nodejs"
done; chmod +x "$B"/*; ALL="c cpp go rust python nodejs"; cd "$B" || exit 1
ffmpeg -v error -f lavfi -i testsrc2=s=320x240:r=25:d=4 -c:v libx264 -g 25 -bf 0 -pix_fmt yuv420p clean.mp4
python3 - <<'P'
import re
d = bytearray(open("clean.mp4", "rb").read()); a = d.find(b"mdat") + 5000; end = d.rfind(b"moov")
for i in range(a, end if end > a else len(d) - 6000, 3001): d[i:i + 6] = b"\xa5\x5a\xff\x13\x37\x42"
open("damaged.mp4", "wb").write(d)
P
gst-inspect-1.0 avdec_h264 > /dev/null
echo "=== JSON logs"
for l in $ALL; do
    JOB=job-$l timeout 40 ./log-$l damaged.mp4 > $l.json 2> $l.err; s=$?
    jq -es --arg j job-$l 'length > 5 and all(.[]; .job == $j and (.ts | type) == "number" and (.level | IN("ERROR", "WARN", "INFO")) and (.msg | type) == "string")
        and ([.[].source] | unique | if $j == "job-c" then . == ["app", "ffmpeg"] else . == ["app", "ffmpeg", "gst"] end) and (group_by(.source) | all(.[]; [.[].ts] | . == sort))' $l.json > /dev/null && [ $s = 0 ]
    ok $? "log $l: $(jq -s -c 'group_by(.source) | map("\(.[0].source) \(length)") | join(", ")' $l.json 2>&1 | head -1)"; head -3 $l.err
done
echo "--- merged"; jq -c 'select(.source != "app")' python.json | head -4; jq -c 'select(.source == "gst")' c.json | head -2
cat ./*.json | jq -s -r 'group_by(.job) | .[] | "\(.[0].job) \(length) records, first error after \((map(select(.level == "ERROR"))[0].ts - .[0].ts) * 1000 | round) ms: \(map(select(.level == "ERROR"))[0].msg)"'
echo "--- without the callback after the plug-in"; TRAP=1 ./log-c damaged.mp4 2>&1 | jq -s -c 'group_by(.source) | map("\(.[0].source) \(length)")' | tee trap; grep -q 'ffmpeg' trap && fail=1
echo "=== benchmark harness"
for l in $ALL; do ./bench-$l -w 1 -n 5 ffmpeg -v error -f lavfi -i testsrc2=s=640x360:d=2 -c:v libx264 -threads 2 -f null - > b; echo "$l $(cat b)"
    jq -e '.runs == 5 and .cpu_ms > 50 and .rss_mib > 20 and .wall_ms[0] <= .wall_ms[1] and .wall_ms[1] <= .wall_ms[2]' b > /dev/null; ok $? "bench $l"; done
echo "--- a failed command is not measured"; for l in $ALL; do ./bench-$l -n 2 false > /dev/null 2>&1; [ $? != 0 ]; ok $? "bench $l refuses a failure"; done
echo "--- smallest possible program: what the harness itself adds"
for l in $ALL; do echo "$l $(./bench-$l -n 20 true)"; done
exit $fail
