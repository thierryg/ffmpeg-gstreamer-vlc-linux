#!/bin/bash
# Chapter 46: SRT in six languages. Each language sends to the next one; the file must be identical.
# Go and Rust are never neighbors: gosrt refuses the old version number that srt-tokio announces.
set -u; N=$PWD/examples/cookbook/network; W=$(mktemp -d); rc=0
ok() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; rc=1; fi; }
"$N/build.sh" srt "$W/srt"; ok $? "build"; cd "$W" || exit 1; L=(c cpp go python rust nodejs)
ffmpeg -v error -f lavfi -i testsrc2=size=640x360:rate=30:duration=5 -c:v libx264 -preset ultrafast -b:v 2M -pix_fmt yuv420p -f mpegts in.ts
pair() { # NAME SENDER RECEIVER PORT [PASS]
    SRT_PASS=${5:-} ; [ -n "${5:-}" ] && export SRT_PASS || unset SRT_PASS
    timeout 25 srt/$3 listen $4 120 > "$1.ts" 2> "$1.rx" & local r=$!; sleep 1
    pace < in.ts | timeout 25 srt/$2 call 127.0.0.1 $4 120 2> "$1.tx"; wait $r
}
pace() { python3 -c 'import sys,time          # about 330 kbytes/s, as a live encoder
while b:=sys.stdin.buffer.read(3290): sys.stdout.buffer.write(b); sys.stdout.buffer.flush(); time.sleep(.01)'; }
for pass in "" "correct horse battery"; do
    for i in 0 1 2 3 4 5; do s=${L[$i]}; r=${L[$(((i + 1) % 6))]}; pair "p$i${pass:+e}" $s $r $((7000 + i + ${#pass})) "$pass" & done; wait
    for i in 0 1 2 3 4 5; do n=p$i${pass:+e}; cmp -s in.ts $n.ts; ok $? "${L[$i]} -> ${L[$(((i + 1) % 6))]}${pass:+, AES-128}: $(stat -c %s $n.ts)/$(stat -c %s in.ts) bytes $(grep sent $n.tx)"; done
done
echo "--- a wrong passphrase must be refused"
SRT_PASS=the-right-passphrase timeout 6 srt/c listen 7100 120 > w.ts 2>/dev/null & sleep .5
SRT_PASS=another-passphrase timeout 6 srt/cpp call 127.0.0.1 7100 120 < in.ts; [ $? != 0 ] && [ ! -s w.ts ]; ok $? "refused"
tail -n 3 p*.rx p*.tx | grep -vE '^$|^==>' | sort | uniq -c | head
echo "--- known incompatibility"
pair gr go rust 7110; [ ! -s gr.ts ]; ok $? "gosrt refuses srt-tokio: $(tail -1 gr.tx)"
exit $rc
