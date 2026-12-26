#!/bin/bash
set -u; cd "$(dirname "$0")/../.."; B=/dev/shm; F=$(pkg-config --cflags --libs libpipewire-0.3)
if [ "${1:-}" != in-session ]; then
    gcc -O2 -Wall -o $B/pw_enum examples/audio-enumeration/pw_enum.c $F || exit 1
    gcc -O2 -Wall -o $B/pw_mic examples/audio-enumeration/pw_mic_probe.c $F -lm || exit 1
    modprobe snd-aloop pcm_substreams=1; modprobe -q snd-usb-audio; sleep 1
    exec tests/audio-session.sh "$0" in-session
fi
for _ in $(seq 50); do pw-cli ls Node | grep -q alsa_input && break; sleep 0.1; done
wpctl status | sed -n '/^Audio/,/^Video/p'
$B/pw_enum > /tmp/e.txt; grep -E ' (Device|Node) |    ' /tmp/e.txt
echo "--- physical microphones, with jq"
pw-dump | jq -r '.[] | select(.info.props["media.class"]=="Audio/Source") | .info.props |
    [."node.name", ."device.api", ."api.alsa.path", ."audio.channels"] | @tsv'
echo "--- effective format"; $B/pw_mic | head -8
a=$(pw-dump | jq '[.[] | select(.type=="PipeWire:Interface:Node" and .info.props["media.class"])] | length')
b=$(grep -cE '^\+ .* Node .*Audio/' /tmp/e.txt); echo "pw-dump: $a nodes, program: $b"
[ "$a" = "$b" ] && [ "$b" -gt 0 ] && echo PASS || { echo FAIL; exit 1; }
