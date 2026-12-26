#!/bin/bash
# session.sh: run a command inside a private audio session (no hardware needed).
#   tests/run.sh -c "tests/audio-session.sh COMMAND"      or with -v: real ALSA devices of the VM
# Environment: LAB_CONF=dir  extra XDG_CONFIG_HOME content (pipewire/, wireplumber/)
set -u
if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
    export XDG_RUNTIME_DIR; XDG_RUNTIME_DIR=$(mktemp -d /tmp/lab-run.XXXX)
    exec dbus-run-session -- "$0" "$@"
fi
export XDG_CONFIG_HOME; XDG_CONFIG_HOME=$(mktemp -d /tmp/lab-cfg.XXXX)
[ -n "${LAB_CONF:-}" ] && cp -r "$LAB_CONF"/. "$XDG_CONFIG_HOME"/
export XDG_STATE_HOME=$XDG_RUNTIME_DIR/state PIPEWIRE_LOG_LEVEL=${LAB_LOG:-2} NO_COLOR=1
L=$XDG_RUNTIME_DIR; pids=()
wait_for() {
    for _ in $(seq 100); do "$@" >/dev/null 2>&1 && return 0; sleep 0.05; done
    echo "timeout: $*" >&2
}
pipewire          > "$L/pipewire.log" 2>&1 & pids+=($!)
wait_for test -S "$XDG_RUNTIME_DIR/pipewire-0"
wireplumber       > "$L/wireplumber.log" 2>&1 & pids+=($!)
pipewire-pulse    > "$L/pulse.log" 2>&1 & pids+=($!)
wait_for pactl info
# LAB_NULL=1: a null sink takes the place of the sound card.
if [ "${LAB_NULL:-0}" = 1 ]; then
    pactl load-module module-null-sink sink_name=lab_out \
        sink_properties=device.description=Lab_Output >/dev/null
    wait_for sh -c 'pactl list short sinks | grep -q lab_out'
    wait_for pactl set-default-sink lab_out      # needs the metadata created by WirePlumber
fi
export LAB_LOGS=$L
"$@"; rc=$?
kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null
exit $rc
