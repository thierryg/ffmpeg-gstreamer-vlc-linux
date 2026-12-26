#!/bin/bash
# pw-session.sh COMMAND...: run a command in a private PipeWire session with one virtual sink.
# The sound server of the user, if there is one, is not touched.
set -u
export XDG_RUNTIME_DIR; XDG_RUNTIME_DIR=$(mktemp -d /tmp/pw.XXXX)
trap 'rm -rf "$XDG_RUNTIME_DIR"' EXIT
# shellcheck disable=SC2016
dbus-run-session -- bash -c '
    pipewire & P=$!; sleep .7
    wireplumber 2>/dev/null & W=$!
    pipewire-pulse & U=$!
    for _ in $(seq 40); do pactl info >/dev/null 2>&1 && break; sleep .1; done
    pactl load-module module-null-sink sink_name=lab sink_properties=device.description=LabSink >/dev/null
    sleep .5
    "$@"; rc=$?
    kill $U $W $P 2>/dev/null; wait; exit $rc' sh "$@"
