#!/bin/bash
# LAB-DBG-10: collect the messages of the FFmpeg libraries as JSON lines.
set -eu; ROOT=$(cd "$(dirname "$0")/../.." && pwd); cd "$(mktemp -d)"
make -s -C "$ROOT/examples/ffmpeg/c" bin/logcb PKG_CONFIG_PATH=
ffmpeg -v error -f lavfi -i testsrc2=s=1280x720:r=30:d=5 -c:v libx264 -pix_fmt yuv420p good.ts
ffmpeg -v error -i good.ts -c copy -bsf:v "noise=amount=20000" bad.ts
for f in good bad; do
  echo "== $f"; "$ROOT/examples/ffmpeg/c/bin/logcb" $f.ts 2> $f.jsonl || true
  jq -c . $f.jsonl > /dev/null && echo "$(wc -l < $f.jsonl) lines, valid JSON"
  jq -r '[.level, .component] | join(" ")' $f.jsonl | sort | uniq -c | sort -rn | head -5
done
head -2 bad.jsonl
[ "$(jq -r 'select(.level=="error")' good.jsonl | wc -l)" = 0 ] && [ "$(jq -r 'select(.level=="error") | .msg' bad.jsonl | wc -l)" -gt 0 ] && echo PASS
