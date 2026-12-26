#!/bin/bash
# sched-latency.sh PROGRAM-NAME COMMAND...: scheduling delays of one program. Root.
set -eu
N=$1; shift; F=$(mktemp /tmp/sched.XXXX)
trap 'rm -f "$F"' EXIT
perf sched record -q -o "$F" -- "$@" > /dev/null 2>&1 || true
echo "== summary: average and maximum delay between wake-up and execution"
perf sched latency -i "$F" --sort max 2>/dev/null | grep -E "Task  |$N" | head -8
echo "== worst wake-ups, in milliseconds (column: scheduling delay)"
perf sched timehist -i "$F" 2>/dev/null | grep "$N" | sort -k5 -n -r | head -5
