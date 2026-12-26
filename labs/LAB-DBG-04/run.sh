#!/bin/bash
# PipeWire graph of a private session: before and during playback, and the difference.
set -eu
R=results/LAB-DBG-04; V=tools/pipeline-visualizer/mmviz.py; mkdir -p $R
ffmpeg -v error -y -f lavfi -i sine=d=8 -ac 2 -ar 48000 /tmp/tone.wav
cat > /tmp/session.sh <<S
pw-dump > $R/before.json
timeout 8 pw-play --target lab /tmp/tone.wav &
timeout 8 parec -d lab.monitor > /dev/null &
sleep 2
pw-dump > $R/during.json
pw-link -l
timeout 4 pw-top -b -n 3 | tail -8
wait
S
timeout 45 bash examples/logging/pw-session.sh bash /tmp/session.sh | tee $R/links.txt
python3 $V pipewire -o $R $R/during.json
python3 $V diff -o $R $R/before.json $R/during.json
n=$(grep -c 'color="#2c8a4f", penwidth=2]' $R/pipewire-diff.dot)
echo "links added by the two programs: $n"; [ "$n" -ge 2 ]
