#!/bin/bash
# ftrace-driver.sh FUNCTION-GLOB SECONDS: function_graph trace of driver functions,
# without any tool except a shell. Root. Example: ftrace-driver.sh 'vivid_*' 1
set -eu
T=/sys/kernel/tracing; [ -d $T/events ] || mount -t tracefs tracefs $T
cleanup() {
    echo 0 > $T/tracing_on; echo nop > $T/current_tracer
    echo > $T/set_graph_function; echo > $T/trace
}
trap cleanup EXIT
echo 0 > $T/tracing_on
echo "$1" > $T/set_graph_function || {
    echo "no function matches $1 (see available_filter_functions)"; exit 1; }
echo 2 > $T/max_graph_depth
echo function_graph > $T/current_tracer
echo 1 > $T/tracing_on; sleep "$2"; echo 0 > $T/tracing_on
grep -vE '^#' $T/trace | head -"${LINES_MAX:-40}"
