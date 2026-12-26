# LAB-DBG-09: Capture and Filter GStreamer Logs

## Objective

Capture a useful log without changing the behavior of the pipeline, then answer questions with simple filters.

## Prerequisites

GStreamer, `awk`, and `grep`. No device is necessary.

```bash
tests/run.sh labs/LAB-DBG-09/run.sh
```

## Source code

The first part measures the cost of each level:

```bash file=labs/LAB-DBG-09/run.sh tag=levels
for l in 2 3 4 5 6; do          # cost of each level: lines, size, time
    a=$(date +%s%N); GST_DEBUG=$l GST_DEBUG_FILE=l$l.log gst-launch-1.0 -q $P; b=$(date +%s%N)
    printf 'level %s: %7s lines %9s bytes %6s ms\n' $l "$(wc -l < l$l.log)" "$(stat -c %s l$l.log)" "$(((b-a)/1000000))"
done
echo "=== one element, one subject"
GST_DEBUG=2,x264enc:5,GST_STATES:4 GST_DEBUG_FILE=enc.log gst-launch-1.0 -q $P
wc -l < enc.log
echo "=== categories with the most lines"
awk '{print $5}' l5.log | sort | uniq -c | sort -rn | head -6
echo "=== state changes of one element"
grep -E 'GST_STATES.*<enc>' enc.log | sed -E 's/^([0-9:.]+) .*GST_STATES +[^ ]+ */\1 /' | head -6
echo "=== threads"
awk '{print $3}' l5.log | sort | uniq -c
echo "=== longest silence in the log"
awk '{split($1,a,":"); t=a[1]*3600+a[2]*60+a[3]; if (NR>1 && t-p>m) {m=t-p; l=$0} p=t}
     END {printf "%.1f ms before: %s\n", m*1000, substr(l,1,150)}' l5.log
```

## Procedure

1. Always set `GST_DEBUG_NO_COLOR=1` and `GST_DEBUG_FILE`. Color codes break the filters, and a terminal is slow.
2. Start with level 2 for all categories. Add the categories of the question:

```bash file=labs/LAB-DBG-09/run.sh tag=targeted
echo "=== one element, one subject"
GST_DEBUG=2,x264enc:5,GST_STATES:4 GST_DEBUG_FILE=enc.log gst-launch-1.0 -q $P
wc -l < enc.log
echo "=== categories with the most lines"
awk '{print $5}' l5.log | sort | uniq -c | sort -rn | head -6
echo "=== state changes of one element"
grep -E 'GST_STATES.*<enc>' enc.log | sed -E 's/^([0-9:.]+) .*GST_STATES +[^ ]+ */\1 /' | head -6
echo "=== threads"
awk '{print $3}' l5.log | sort | uniq -c
echo "=== longest silence in the log"
awk '{split($1,a,":"); t=a[1]*3600+a[2]*60+a[3]; if (NR>1 && t-p>m) {m=t-p; l=$0} p=t}
     END {printf "%.1f ms before: %s\n", m*1000, substr(l,1,150)}' l5.log
```

3. Learn the columns: 1 time, 2 process, 3 thread, 4 level, 5 category, 6 position in the code and object, then the message.
4. Filter:

```bash file=labs/LAB-DBG-09/run.sh tag=filter
echo "=== categories with the most lines"
awk '{print $5}' l5.log | sort | uniq -c | sort -rn | head -6
echo "=== state changes of one element"
grep -E 'GST_STATES.*<enc>' enc.log | sed -E 's/^([0-9:.]+) .*GST_STATES +[^ ]+ */\1 /' | head -6
echo "=== threads"
awk '{print $3}' l5.log | sort | uniq -c
echo "=== longest silence in the log"
awk '{split($1,a,":"); t=a[1]*3600+a[2]*60+a[3]; if (NR>1 && t-p>m) {m=t-p; l=$0} p=t}
     END {printf "%.1f ms before: %s\n", m*1000, substr(l,1,150)}' l5.log
```

## Expected results

```text
level 2:      16 lines      2990 bytes   2526 ms
level 4:     432 lines     80193 bytes   1055 ms
level 5:   40091 lines   6867700 bytes    874 ms
level 6:   66734 lines  11214020 bytes   1152 ms
=== categories with the most lines
  11824 GST_REGISTRY
   5263 default
   2743 h264parse
=== state changes of one element
0:00:00.025582045 current NULL pending VOID_PENDING, desired next READY
=== threads
  28232 0x6116b966af40
   8244 0x76e4a0000e70
=== longest silence in the log
11.8 ms before: 0:00:00.759231718    87 0x76e4a0000e70 DEBUG  videoencoder ... frame_number : 79
```

The first line contains the construction of the registry, therefore its time is the longest. The number of lines grows by 100 between the levels 4 and 5. The targeted log has 219 lines and answers the same question. The longest silence is in the encoder: the place where the time is spent.

## Validation

- The script prints `PASS LAB-DBG-09`.
- With the targeted log, find the time at which the encoder reached `PAUSED`.

## Troubleshooting

| Problem | Solution |
|---|---|
| Empty file | The program changes its environment or its working directory. Use an absolute path |
| The problem disappears with the log | The log changes the timing. Fewer categories, or a file in `/dev/shm` |
| Several processes write in the same file | `GST_DEBUG_FILE=/tmp/gst-%p.log` |
| The log of a service | `Environment=GST_DEBUG=2` in the systemd unit; the output goes to the journal |
| Too large to read | [Chapter 36](../../docs/36-log-analysis/README.md) |
