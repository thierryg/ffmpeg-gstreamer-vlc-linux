#!/bin/bash
# collect-logs.sh DIR COMMAND...: run a media program and keep everything that explains the run.
# No root. Files: meta.json, output.log, gst.log, kernel.log, journal.json, dot/, exit code.
set -u
D=$1; shift; mkdir -p "$D/dot"
export MM_SESSION=${MM_SESSION:-$(date +%Y%m%d-%H%M%S)-$$}
export GST_DEBUG=${GST_DEBUG:-2} GST_DEBUG_NO_COLOR=1 GST_DEBUG_FILE="$D/gst.log"
export GST_DEBUG_DUMP_DOT_DIR="$D/dot"
export AV_LOG_FORCE_NOCOLOR=1
start=$(date +%s.%N); mono=$(cut -d' ' -f1 /proc/uptime)
stamp() {
    while IFS= read -r l; do printf '%(%Y-%m-%dT%H:%M:%S%z)T %s\n' -1 "$l"; done
}
"$@" 2>&1 < /dev/null | stamp > "$D/output.log"; rc=${PIPESTATUS[0]}
python3 - "$D" "$start" "$mono" "$rc" "$@" <<'P'
import json, os, platform, sys
d, start, mono, rc, *cmd = sys.argv[1:]
keep = ("GST_", "LIBVA", "PIPEWIRE", "SPA_")
meta = {"session": os.environ["MM_SESSION"], "start_epoch": float(start),
        "start_uptime": float(mono), "exit_code": int(rc), "command": cmd,
        "kernel": platform.release(),
        "env": {k: v for k, v in os.environ.items() if k.startswith(keep)}}
json.dump(meta, open(f"{d}/meta.json", "w"), indent=1)
P
journalctl -k --since "@${start%.*}" -o short-iso-precise --no-pager \
    > "$D/kernel.log" 2> /dev/null
journalctl --user --since "@${start%.*}" -o json --no-pager \
    > "$D/journal.json" 2> /dev/null
echo "$D: exit code $rc, session $MM_SESSION, start $start"
exit "$rc"
