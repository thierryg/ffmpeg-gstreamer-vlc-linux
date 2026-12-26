#!/bin/bash
# Virtual audio devices in a PipeWire session: null sink, pw-loopback, recording of a monitor.
#   tests/run.sh tests/companion-virtual.sh
set -u
if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then exec dbus-run-session -- "$0" "$@"; fi
export XDG_RUNTIME_DIR; XDG_RUNTIME_DIR=$(mktemp -d); cd "$XDG_RUNTIME_DIR" || exit 1
pipewire > pw.log 2>&1 & P1=$!; sleep 1; wireplumber > wp.log 2>&1 & P2=$!; pipewire-pulse > pp.log 2>&1 & P3=$!
sleep 3
pactl load-module module-null-sink sink_name=mix sink_properties=device.description=Mix > /dev/null
pw-loopback --capture-props='media.class=Audio/Sink node.name=voice node.description=Voice' \
            --playback-props='node.target=mix target.object=mix' & P4=$!
sleep 1.5
pactl list short sinks
sox -q -n -r 48000 -c 2 t.wav synth 6 sine 1000 gain -12
pw-play --target voice t.wav & sleep 1.5
pw-link -l | head -24
timeout 3 parecord -d mix.monitor --file-format=wav rec.wav; wait $!
F=$(sox rec.wav -n remix 1 trim 1 1 stat 2>&1 | awk '/Rough/{print $3}'); echo "recorded frequency: $F Hz"
pactl load-module module-echo-cancel aec_method=webrtc source_name=clean_mic sink_name=ec_sink > /dev/null && pactl list short sources | grep clean_mic || echo "echo-cancel: not available"
echo "D-Bus:"; busctl --user list --no-legend 2>/dev/null | awk '{print $1}' | grep -v '^:' | grep -E "Notif|portal|Audio|jack"
kill $P4 $P3 $P2 $P1
[ "${F:-0}" -gt 950 ] && [ "$F" -lt 1050 ]
