# Logging and Tracing

A log is what a program decided to say. A trace is what the kernel or a tracer saw, whether the program says it or not. This chapter is the reference for both: the levels and options of each framework, the system journal, then ftrace, perf, eBPF, strace, and GDB.

## Choosing the instrument

```mermaid
---
title: Where the information comes from
---
flowchart TB
  subgraph APP[Application]
    M["av_log, GST_DEBUG, msg_Dbg"]:::user
    F["functions of libav*, gst, vlc"]:::user
  end
  subgraph KER[Kernel]
    S["system calls"]:::kernel
    T["tracepoints: vb2, sched, irq, dma_fence"]:::kernel
    P["printk"]:::kernel
  end
  M --> L["log files, journal"]:::good
  P --> L
  F -->|"uprobes, ltrace, gdb"| X["traces"]:::sec
  S -->|"strace, perf trace"| X
  T -->|"ftrace, trace-cmd, perf, bpftrace"| X
  L --> C["one time axis"]:::good
  X --> C
```

| Tool | Question it answers | Overhead | Privilege |
|---|---|---|---|
| Log at level `warning` | What does the program report? | none | user |
| Log at level `debug` | Which decision did it take? | up to several times slower | user |
| `strace -c` | Which system calls dominate? | high: two context switches per call | user, own processes |
| `strace -e ioctl -T` | What does the driver answer, in how long? | high for the traced calls only | user, own processes |
| `ltrace` | Which library functions are called? | very high | user, own processes |
| `perf stat` | How many cycles, faults, switches? | very low | user, if `perf_event_paranoid` allows |
| `perf record` | Where does the CPU time go? | low, by sampling | user for own code; root for the kernel |
| `perf sched` | Who waits for a CPU? | medium, large files | root |
| `trace-cmd`, ftrace | In which order do kernel events occur? | low for events, medium for functions | root |
| `bpftrace`, BCC | Distribution of a duration, filtered in the kernel | low | root or `CAP_BPF` and `CAP_PERFMON` |
| `gdb` | Where is it blocked now? What is in this variable? | stops the program | user, own processes |
| `rr` | How did it reach this state? | about 1.2 to 5 times slower, one core | user, with a CPU counter |

Start at the top. A trace that is ten times slower than the program changes the timing, and can hide the race that you look for.

## Logs

### The levels, side by side

| Severity | syslog | FFmpeg | GStreamer | LibVLC | PipeWire |
|---|---|---|---|---|---|
| Unusable, abort | 0 to 2 | `panic` 0, `fatal` 8 | none | none | none |
| Error | 3 `err` | `error` 16 | 1 `ERROR` | `LIBVLC_ERROR` 4 | 1 `E` |
| Warning | 4 `warning` | `warning` 24 | 2 `WARN`, 3 `FIXME` | `LIBVLC_WARNING` 3 | 2 `W` |
| Notice | 5 `notice` | none | none | `LIBVLC_NOTICE` 2 | none |
| Information | 6 `info` | `info` 32 (default), `verbose` 40 | 4 `INFO` | none | 3 `I` |
| Debug | 7 `debug` | `debug` 48 | 5 `DEBUG` | `LIBVLC_DEBUG` 0 | 4 `D` |
| Trace | none | `trace` 56 | 6 `LOG`, 7 `TRACE`, 9 `MEMDUMP` | none | 5 `T` |

The scales do not have the same direction: a larger number is *more verbose* in syslog, FFmpeg, GStreamer, and PipeWire, but *more severe* in LibVLC.

Number of lines measured for a small encoding (10 frames in GStreamer, a few seconds elsewhere):

| Level | FFmpeg | GStreamer | VLC |
|---|---|---|---|
| default | 44 | 0 | 9 |
| next | 72 (`verbose`) | 257 (`INFO`) | 15 (`-v`) |
| debug | 115 | 27,664 (`DEBUG`) | 405 (`-vv`) |
| maximum | 119 | 59,958 (`TRACE`) | 405 |

A global `GST_DEBUG=5` is almost never the right choice: select categories.

### Destinations

| Destination | Written by | Advantage | Limit |
|---|---|---|---|
| Standard output | the data of the program | can be piped | never mix logs with media data |
| Standard error | all three frameworks | visible immediately, no buffer | lost if nobody redirects it |
| A file | `-report`, `GST_DEBUG_FILE`, `--logfile` | complete | no rotation |
| syslog | `logger`, `syslog()` | central server, standard | text only, 1 second precision in the old format |
| journald | `systemd-cat`, services, native protocol | fields, filters, rotation, kernel messages | binary format, `journalctl` necessary |
| Kernel ring buffer | `printk` | works before user space | fixed size: old messages are overwritten |

`printk` writes to a ring buffer of fixed size (`log_buf_len`, often 256 KiB to 1 MiB). A driver that repeats a message erases the reason of the first failure. The journal keeps it: prefer `journalctl -k -b` to `dmesg`.

### journald, rsyslog, logger

| Task | Command |
|---|---|
| Errors of this boot | `journalctl -b -p err` |
| Kernel only, between two dates | `journalctl -k --since 10:00 --until 10:05` |
| One user service | `journalctl --user -u pipewire -f` |
| A field | `journalctl MM_SESSION=call-42` |
| JSON, for a program | `journalctl -o json --since -5min` |
| Microseconds | `journalctl -o short-precise`, `-o short-monotonic` |
| Write one line | `logger -t media-test -p user.warning "text"` |
| Run a program into the journal | `systemd-cat -t media-enc -p info ffmpeg ...` |
| Mark the kernel log (root) | `echo "test 1 starts" > /dev/kmsg` |
| Size and limits | `journalctl --disk-usage`, `/etc/systemd/journald.conf` |

`SystemMaxUse=` and `MaxRetentionSec=` limit the journal. `RateLimitBurst=` can drop messages of a verbose service: the journal then says `Suppressed N messages`.

rsyslog receives the same messages and writes them with a template, here as JSON lines:

```text file=examples/logging/rsyslog-media.conf
# /etc/rsyslog.d/30-media.conf: one file for the media programs, as JSON lines.
template(name="media-json" type="list" option.jsonf="on") {
    property(outname="time" name="timereported" dateFormat="rfc3339" format="jsonf")
    property(outname="host" name="hostname" format="jsonf")
    property(outname="severity" name="syslogseverity-text" format="jsonf")
    property(outname="program" name="programname" format="jsonf")
    property(outname="message" name="msg" format="jsonf" droplastlf="on")
}
if $programname startswith "media-" then {
    action(type="omfile" file="/var/log/media.json" template="media-json")
    stop
}
```

A file needs a rotation. With `copytruncate`, the program does not have to reopen it, but a few lines can be lost during the copy:

```text file=examples/logging/logrotate-media.conf
# /etc/logrotate.d/media: at most 7 files of 50 MB, compressed, without a restart of the program.
/var/log/media.json /var/log/media/*.log {
    size 50M
    rotate 7
    compress
    delaycompress
    missingok
    notifempty
    copytruncate
}
```

### What a good log line contains

```mermaid
---
title: From three formats to one stream
---
flowchart LR
  A["FFmpeg: av_log_set_callback"]:::user --> E["emit(): one JSON line, one write()"]:::good
  B["GStreamer: gst_debug_add_log_function"]:::user --> E
  C["LibVLC: libvlc_log_set"]:::user --> E
  E --> F["stderr or file"]:::sec
  E --> J["journal, with fields"]:::kernel
  J --> Q["journalctl MM_SESSION=call-42"]:::user
```

| Field | Why |
|---|---|
| Wall-clock time, with time zone | to compare with another computer |
| Monotonic time | to compare with the kernel; NTP and suspend do not move it |
| Severity as a number | to filter without parsing the text |
| Component and thread | to know who speaks |
| Correlation identifier | to follow one call or one stream through several programs |
| Message | for people |

| Clock | Jumps with NTP | Runs during suspend | Used by |
|---|---|---|---|
| `CLOCK_REALTIME` | yes | yes | journal, files, RTCP |
| `CLOCK_MONOTONIC` | no | no | V4L2 time stamps, GStreamer clock, `dmesg` (close to it) |
| `CLOCK_BOOTTIME` | no | yes | Android, some tracers |
| Start of the program | no | no | `GST_DEBUG`, first column |

The text of a log is an input like another: escape the control characters, and never write a password or a stream key. URLs often contain both.

The function that writes a line. A single `write()` keeps the lines of different threads apart:

```c file=examples/logging/unified_log.c tag=emit
static void escape(char *out, size_t size, const char *in)
{
    size_t n = 0;
    for (; *in && n + 7 < size; in++) {
        unsigned char c = *in;
        if (c == '"' || c == '\\')
            n += snprintf(out + n, size - n, "\\%c", c);
        else if (c < 0x20)
            n += snprintf(out + n, size - n, "\\u%04x", c);
        else
            out[n++] = c;
    }
    out[n] = 0;
}

/* One line, one write(): lines of different threads never mix. No global lock is held. */
static void emit(int prio, const char *framework, const char *component, const char *text)
{
    struct timespec w, m;
    char msg[2048], comp[128], line[2600];
    clock_gettime(CLOCK_REALTIME, &w);      /* to compare with other computers */
    clock_gettime(CLOCK_MONOTONIC, &m);     /* to compare with the kernel; never jumps */
    escape(msg, sizeof msg, text);
    escape(comp, sizeof comp, component);
    int n = snprintf(line, sizeof line,
        "{\"time\":%lld.%06ld,\"mono\":%lld.%06ld,\"priority\":%d,\"severity\":\"%s\","
        "\"framework\":\"%s\",\"component\":\"%s\",\"tid\":%ld,\"session\":\"%s\","
        "\"message\":\"%s\"}\n",
        (long long)w.tv_sec, w.tv_nsec / 1000, (long long)m.tv_sec, m.tv_nsec / 1000, prio,
        names[prio], framework, comp, syscall(SYS_gettid), session, msg);
    if (write(STDERR_FILENO, line, n) < 0)
        return;
    if (journal >= 0) {                     /* native protocol: FIELD=value, one per line */
        n = snprintf(line, sizeof line,
            "PRIORITY=%d\nSYSLOG_IDENTIFIER=%s\nMM_FRAMEWORK=%s\nMM_COMPONENT=%s\n"
            "MM_SESSION=%s\nMESSAGE=%s\n",
            prio, "unified_log", framework, comp, session, msg);
        sendto(journal, line, n, MSG_NOSIGNAL, (void *)&journal_addr, sizeof journal_addr);
    }
}
```

### Collecting a reproducible log

`collect-logs.sh DIR COMMAND...` runs a program and keeps its output with time stamps, the GStreamer log and graphs, the kernel and user journals of the same interval, the environment variables, and the exit code.

```bash file=examples/logging/collect-logs.sh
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
```

A log without the command, the versions, and the start time cannot be used by another person.

## GStreamer

### Variables

| Variable | Effect |
|---|---|
| `GST_DEBUG=LIST` | levels by category, for example `2,v4l2*:5,GST_CAPS:4` |
| `GST_DEBUG_FILE=F` | writes to a file; `%p` is replaced by the process number |
| `GST_DEBUG_NO_COLOR=1` | no color codes: necessary before `grep` or a parser |
| `GST_DEBUG_COLOR_MODE` | `on`, `off`, `auto`, `disable`, `unix` |
| `GST_DEBUG_OPTIONS` | `pretty-tags`, `full-tags` |
| `GST_DEBUG_DUMP_DOT_DIR=D` | graphs at each change of state ([chapter 31](../31-pipeline-visualization/README.md)) |
| `GST_TRACERS=LIST` | tracers: `stats`, `rusage`, `leaks`, `latency` |

> [!NOTE]
> Some documents mention `GST_DEBUG_DUMP_DOT_BUNDLE`. This name does not exist in the library of GStreamer 1.26: setting it has no effect.

A line has seven columns:

```text
0:00:00.957312345  438 0x5d1c2a3b40 ERROR  GST_PIPELINE  gst/parse/grammar.y:1015:func:<elem> text
time from start    PID thread       level  category      file:line:function:<object>  message
```

The last rule that matches wins: `*:2,GST_CAPS:5` and not the opposite. `gst-launch-1.0 --gst-debug-help` lists the categories.

| Goal | Value of `GST_DEBUG` |
|---|---|
| Everything abnormal | `2` |
| One element | `2,x264enc:6` |
| One plug-in, several categories | `2,v4l2*:5` |
| Audio path | `2,alsa*:5,audio*:5,pulse*:5,pipewire*:5` |
| Video path | `2,video*:5,gl*:4,va*:5` |
| Negotiation | `2,GST_CAPS:5,basetransform:5,GST_NEGOTIATION:5` |
| Buffers | `2,GST_BUFFER:5,GST_BUFFER_POOL:6,GST_SCHEDULING:6` |
| States | `2,GST_STATES:4` |
| Memory, DMA-BUF | `2,GST_MEMORY:5,GST_ALLOCATOR:6,dmabuf*:6` |
| Late frames | `2,basesink:5,GST_QOS:5` |
| Which decoder was chosen | `2,decodebin*:5,GST_ELEMENT_FACTORY:4` |

### In your code

```c
GST_DEBUG_CATEGORY_STATIC(my_debug);
#define GST_CAT_DEFAULT my_debug

GST_DEBUG_CATEGORY_INIT(my_debug, "myfilter", 0, "My filter");  /* in class_init or plugin_init */

GST_DEBUG_OBJECT(self, "caps %" GST_PTR_FORMAT, caps);
GST_WARNING_OBJECT(self, "late by %" GST_TIME_FORMAT, GST_TIME_ARGS(late));
GST_ERROR_OBJECT(self, "allocation failed: %s", g_strerror(errno));
GST_DEBUG_BIN_TO_DOT_FILE(GST_BIN(pipeline), GST_DEBUG_GRAPH_SHOW_ALL, "after-error");
```

`GST_DEBUG_BIN_TO_DOT_FILE_WITH_TS` adds a time stamp to the name. `GST_ERROR_OBJECT` writes a log line only: the application learns about an error from `GST_ELEMENT_ERROR`, which posts a message on the bus.

A function that receives the messages:

```c file=examples/logging/unified_log.c tag=gst
static void on_gst(GstDebugCategory *cat, GstDebugLevel level, const gchar *file,
                   const gchar *func, gint line, GObject *obj, GstDebugMessage *m, gpointer user)
{
    (void)file; (void)func; (void)line; (void)user;
    if (level > gst_debug_category_get_threshold(cat))
        return;
    char comp[128];
    snprintf(comp, sizeof comp, "%s%s%s", gst_debug_category_get_name(cat), obj ? ":" : "",
             obj && GST_IS_OBJECT(obj) && GST_OBJECT_NAME(obj) ? GST_OBJECT_NAME(obj) : "");
    int prio = level == GST_LEVEL_ERROR ? 3 : level <= GST_LEVEL_FIXME ? 4 :
               level == GST_LEVEL_INFO ? 6 : 7;
    emit(prio, "gstreamer", comp, gst_debug_message_get(m));
}
```

## FFmpeg

| Option | Effect |
|---|---|
| `-loglevel L`, `-v L` | level; prefixes `repeat+` and `level+` |
| `-v level+warning` | adds `[warning]`, for a parser |
| `-v time+...`, `datetime+...` | adds the time: FFmpeg 9.1 yes, 7.1 rejects them |
| `-report` | complete log in `ffmpeg-DATE.log`; `FFREPORT=file=F:level=48` |
| `-stats`, `-nostats`, `-stats_period 5` | progress line |
| `-progress URL` | progress as `key=value`, for a program |
| `-debug FLAGS` | decoder internals: `pict`, `mmco`, `er`, `qp` |
| `-debug_ts` | time stamps at each step: demuxer, decoder, encoder, muxer |
| `-benchmark` | CPU time and maximum memory at the end |
| `-benchmark_all` | time of each call: user, system, real |
| `-print_graphs`, `-print_graphs_file F` | filter graph with formats (FFmpeg 8 and later) |
| `-print_graphs_format` | `json`, `xml`, `csv`, `mermaid`, `mermaidhtml`... |
| `AV_LOG_FORCE_NOCOLOR=1` | no color codes |

The report contains the command line, thus the credentials of the URLs. Read it before you publish it.

```text
$ ffmpeg9 -v level+datetime+warning -i /none
2026-12-26 11:04:01.414 [error] Error opening input file /none.
2026-12-26 11:04:01.414 [fatal] Error opening input files: No such file or directory
$ ffmpeg -benchmark -i a.mp4 -f null -
bench: utime=0.053s stime=0.026s rtime=0.033s
bench: maxrss=81248KiB
```

*Reading.* `utime` + `stime` larger than `rtime` means several threads. For a hardware codec, `utime` stays small and `rtime` measures the GPU.

### In your code

| Function | Role |
|---|---|
| `av_log(ctx, level, fmt, ...)` | writes; `ctx` is any structure that starts with an `AVClass` |
| `av_log_set_level()`, `av_log_get_level()` | global threshold |
| `av_log_set_callback()` | replaces the output; called from every thread |
| `av_log_format_line2()` | formats a line as the default callback does |
| `av_log_set_flags()` | `AV_LOG_SKIP_REPEATED`, `AV_LOG_PRINT_LEVEL` |

Two traps: the callback receives *all* the levels, so it must compare with `av_log_get_level()`; and one line can arrive in several calls.

```c file=examples/logging/unified_log.c tag=ffmpeg
static void on_ffmpeg(void *ctx, int level, const char *fmt, va_list ap)
{
    static __thread char part[1024];        /* av_log() can send a line in several pieces */
    static __thread size_t used;
    if (level > av_log_get_level())         /* the callback receives every level: filter here */
        return;
    used += vsnprintf(part + used, sizeof part - used, fmt, ap);
    if (used >= sizeof part)
        used = sizeof part - 1;
    if (!used || (part[used - 1] != '\n' && used < sizeof part - 1))
        return;
    part[strcspn(part, "\n")] = 0;
    used = 0;
    int prio = level <= AV_LOG_FATAL ? 2 : level <= AV_LOG_ERROR ? 3 :
               level <= AV_LOG_WARNING ? 4 : level <= AV_LOG_INFO ? 6 : 7;
    AVClass *c = ctx ? *(AVClass **)ctx : NULL;
    emit(prio, "ffmpeg", c ? c->item_name(ctx) : "-", part);
}
```

## VLC

| Option | Effect |
|---|---|
| `-v`, `--verbose=1` | warnings and errors |
| `-vv`, `--verbose=2` | debug |
| `--file-logging --logfile=F` | copy to a file |
| `--log-verbose=2` | level of this file |
| `--logmode=text`, `html` | format of the file |
| `--syslog --syslog-debug` | system log |
| `--no-color` | no color codes |

VLC 3 has no filter by module: use `grep`. A line gives the object, the module, and the level:

```text
[0000785c88c06790] ts demux warning: lost synchro at 33464
[0000785c88c90ab0] main input error: Your input can't be opened
```

The number in brackets is the address of the object: it follows one decoder among several. `libvlc_log_set()` gives the same messages to an application; `libvlc_log_get_context()` adds the module and the source line:

```c file=examples/logging/unified_log.c tag=vlc
static void on_vlc(void *user, int level, const libvlc_log_t *ctx, const char *fmt, va_list ap)
{
    (void)user;
    const char *module = NULL, *file = NULL;
    unsigned line;
    char text[1024];
    libvlc_log_get_context(ctx, &module, &file, &line);
    vsnprintf(text, sizeof text, fmt, ap);
    emit(level == LIBVLC_ERROR ? 3 : level == LIBVLC_WARNING ? 4 : level == LIBVLC_NOTICE ? 5 : 7,
         "vlc", module ? module : "-", text);
}
```

The program `unified_log` opens a damaged file with the three frameworks. Extract of the result, one stream in one format:

```text
ffmpeg     err      mov,mp4,m4a,3gp,3g2,mj2  moov atom not found
ffmpeg     err      -                        broken.mp4: Invalid data found when processing input
gstreamer  warning  typefind:typefind        error: Internal data stream error.
vlc        err      avformat                 Could not open broken.mp4: Unknown error 1094995529
vlc        warning  ps                       this does not look like an MPEG PS stream, ...
```

The number 1094995529 is `-AVERROR_INVALIDDATA`: the same cause as the first line, seen by VLC.

## PipeWire

| Variable | Effect |
|---|---|
| `PIPEWIRE_DEBUG=3` | level, 0 to 5, for the daemon or for one application |
| `PIPEWIRE_DEBUG=E,mod.*:4,spa.alsa:5` | by category |
| `PIPEWIRE_LOG=F` | file |
| `SPA_DEBUG=4` | the SPA plug-ins, when they are used without PipeWire |
| `WIREPLUMBER_DEBUG=4` | the session manager |

Set it on the application first: `PIPEWIRE_DEBUG=4 pw-play file.wav` shows the client side without a restart of the service. For the daemon, `pw-metadata -n settings 0 log.level 4` changes the level at run time; put it back to 2 after the test.

```text
[I][11:04:18.465309] mod.rt | [module-rt.c: 1112] invalid nice level 20 (not between -20 and 19)
[I][11:04:18.465328] mod.rt | [module-rt.c:  585] failed to set realtime policy: Operation not
                              permitted
```

*Reading.* The client has no real-time priority: a risk of xruns, not a failure.

## Kernel messages on demand

*Dynamic Debug* activates the `pr_debug()` and `dev_dbg()` lines of a driver without compiling it (kernel with `CONFIG_DYNAMIC_DEBUG`, root):

```bash
echo 'module uvcvideo +p' > /sys/kernel/debug/dynamic_debug/control     # +p: print
echo 'file vb2_core.c +pt' > /sys/kernel/debug/dynamic_debug/control    # t: with the thread
echo 'module uvcvideo -p' > /sys/kernel/debug/dynamic_debug/control
```

Some subsystems have their own switch:

| Subsystem | Switch |
|---|---|
| videobuf2 | `/sys/module/videobuf2_common/parameters/debug`, 0 to 5 |
| V4L2, one node | `/sys/class/video4linux/video0/dev_debug`: 1 ioctl names, 2 arguments, 4 file operations, 8 streaming |
| DRM | `/sys/module/drm/parameters/debug`, bit mask |
| ALSA PCM | `/proc/asound/card0/pcm0p/xrun_debug`, with `CONFIG_SND_PCM_XRUN_DEBUG` |

```text
video0: VIDIOC_QUERYCAP: driver=vivid, card=vivid, bus=platform:vivid-000, version=0x00060c7a, ...
videobuf2_common: [cap-...] __vb2_queue_alloc: allocated 4 buffers, 1 plane(s) each
videobuf2_common: [cap-...] vb2_mmap: buffer 0, plane 0 successfully mapped
```

This is strace for all the programs at once, from the side of the driver.

For driver developers, these options of a *test* kernel find what no log shows:

| Tool | Finds | Cost |
|---|---|---|
| KASAN | use after free, out of bounds | about 2 to 3 times slower, more memory |
| KCSAN | data races | very slow |
| lockdep (`CONFIG_PROVE_LOCKING`) | wrong lock order, before the deadlock occurs | 10 % and more |
| `CONFIG_DMA_API_DEBUG` | missing synchronization, leaks of DMA mappings | medium |
| KGDB | step by step in the kernel, from a second machine | the machine stops |

## ftrace and trace-cmd

ftrace is in every distribution kernel. The interface is a file system, `/sys/kernel/tracing`; `trace-cmd` makes it comfortable. Both need root.

```mermaid
---
title: The path of a kernel trace
---
flowchart LR
  E["Tracepoints and functions"]:::kernel --> B["Ring buffer, one per CPU"]:::kernel
  B --> P["trace_pipe: live text"]:::user
  B --> R["trace-cmd record: trace.dat"]:::user
  R --> T["trace-cmd report"]:::user
  R --> K["KernelShark: time line"]:::user
```

| Command | Effect |
|---|---|
| `trace-cmd list -e`, `-f`, `-t` | events, functions, tracers |
| `trace-cmd record -e vb2 COMMAND` | records events during a command |
| `trace-cmd record -p function_graph -g FUNC` | calls made by a function, with durations |
| `--max-graph-depth 2` | limits the depth: always use it |
| `trace-cmd report -F 'FILTER'` | text, filtered |
| `trace-cmd record -e sched:sched_switch -P PID` | one process |

The events that matter for media:

| Group | Events | Shows |
|---|---|---|
| `vb2`, `v4l2` | `vb2_buf_queue`, `vb2_buf_done`, `vb2_dqbuf`, `v4l2_qbuf` | life of each video buffer |
| `dma_fence` | `dma_fence_emit`, `_signaled`, `_wait_start`, `_wait_end` | GPU work and waits |
| `drm` | `drm_vblank_event`, on kernels where a GPU driver is loaded | display rhythm |
| `i915`, `amdgpu`, `gpu_scheduler` | depends on the driver | jobs of the GPU |
| `sched` | `sched_wakeup`, `sched_switch` | who runs, who waits |
| `irq` | `irq_handler_entry`, `softirq_entry` | interrupts |
| `dma`, `iommu`, `swiotlb` | `dma_map_*`, `map`, `swiotlb_bounced` | mappings and hidden copies |
| `snd_pcm` | `hwptr`, `xrun`, `applptr` | ALSA pointers; only if `CONFIG_SND_PCM_XRUN_DEBUG` is set |

The kernel of the laboratory has no `snd_pcm` events: the kprobes of the next section replace them.

The life of a buffer in a capture with vivid at 25 fps:

```text
    v4l2-ctl-393  [000] 20.085455: vb2_qbuf:      queued = 4, owned_by_drv = 3, index = 0
    v4l2-ctl-393  [000] 20.085455: vb2_buf_queue: queued = 4, owned_by_drv = 4, index = 0
 vivid-000-v-394  [003] 20.246410: vb2_buf_done:  queued = 4, owned_by_drv = 3, index = 0
    v4l2-ctl-393  [000] 20.246528: vb2_dqbuf:     queued = 3, owned_by_drv = 3, index = 0
```

*Reading.* The buffer stays 161 ms in the driver: four buffers at 25 fps, 4 × 40 ms. This is not latency: the picture is captured in the last period. The program reads it 0.12 ms after `done`. If `owned_by_drv` falls to 0, the program is too slow and the driver drops frames.

`function_graph` measures the functions of a driver without changing it:

```bash file=examples/tracing/ftrace-driver.sh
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
```

```text
 1)               |  vivid_fillbuff [vivid]() {
 1)   2.601 us    |    __v4l2_ctrl_s_ctrl [videodev]();
 1) ! 153.288 us  |    tpg_fill_plane_buffer [v4l2_tpg]();
 1)   2.947 us    |    tpg_gen_text [v4l2_tpg]();
 1) ! 210.261 us  |  }
```

The marks `+`, `!`, `#`, `*` mean more than 10 µs, 100 µs, 1 ms, 10 ms.

## perf

| Command | Question |
|---|---|
| `perf stat COMMAND` | counters: cycles, instructions, faults, context switches |
| `perf record -g COMMAND`, then `perf report` | which functions use the CPU |
| `perf top -p PID` | the same, live |
| `perf sched record`, then `perf sched latency` | delay between wake-up and execution |
| `perf trace -s COMMAND` | summary of system calls, cheaper than strace |
| `perf list` | available events |

`/proc/sys/kernel/perf_event_paranoid` controls the access: 2 allows a user to observe their own code, 1 adds the kernel part, -1 allows everything. Debian and Ubuntu add stricter values, 3 and 4.

```text
$ perf report --no-children -g none --stdio
    22.85%  vf#0:0          libx264.so.164           [.] x264_8_trellis_coefn
    11.59%  ffmpeg          [kernel.kallsyms]        [k] 0xffffffffa092994d
     5.30%  ffmpeg          ld-linux-x86-64.so.2     [.] do_lookup_x
```

*Reading.* The columns are: part, thread name, library, symbol. FFmpeg names its threads, which tells the filter from the encoder. Kernel addresses without a name mean `kptr_restrict`. The dynamic linker is visible because the program lasts only three seconds.

In a virtual machine, `cycles <not supported>` is normal: the hypervisor hides the counters.

### Scheduling latency

An audio thread is ready at each period. If it waits for a CPU longer than the buffer lasts, there is an xrun.

```bash file=examples/tracing/sched-latency.sh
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
```

```text
== summary: average and maximum delay between wake-up and execution
  Task       |   Runtime ms  |  Count   | Avg delay ms    | Max delay ms    |
  aplay:397  |     30.228 ms |      844 | avg:   0.090 ms | max:   7.787 ms |
```

*Reading.* The average says nothing: look at the maximum, and compare it with the buffer. Here 7.8 ms with a buffer of 80 ms: no risk. With a quantum of 128 frames (2.7 ms), it would be an xrun.

A thread can be late for two reasons: it was woken up late (interrupt, timer, driver), or it was woken up in time but did not run (scheduler). `perf sched` measures only the second.

## eBPF, bpftrace, and BCC

eBPF runs a small verified program in the kernel, at a probe. It aggregates there: the trace does not go through a file, and a histogram of a million events costs little.

```mermaid
---
title: Kinds of probes and the layers that they observe
---
flowchart TB
  U["uprobe: function of libavcodec, libgstreamer"]:::user
  D["USDT: probe written in the source"]:::user
  T1["tracepoint: syscalls"]:::kernel
  T2["tracepoint: vb2, sched, dma_fence, irq"]:::kernel
  K["kprobe, fentry: any kernel function"]:::kernel
  P["perf event: counter, timer"]:::hw
  U --> M["Maps: histograms, counters"]:::good
  D --> M
  T1 --> M
  T2 --> M
  K --> M
  P --> M
  M --> O["Text at the end, or live"]:::good
```

| Probe | Stable between versions | Requirement |
|---|---|---|
| `tracepoint` | mostly | kernel 4.7 |
| `kprobe`, `kretprobe` | no: internal functions change | kernel 4.1 |
| `fentry`, `kfunc` | no, but typed arguments | kernel 5.5 with BTF |
| `uprobe` | as the ABI of the library | symbols of the library |
| `usdt` | yes, by contract | program compiled with the probes |
| `profile`, `interval` | yes | kernel 4.9 |

Privileges: root, or `CAP_BPF` with `CAP_PERFMON` since kernel 5.8. Secure Boot with lockdown in *confidentiality* mode forbids the reading of kernel memory. A container needs the host PID namespace and the capabilities: trace from the host.

### Video buffers

```text file=examples/tracing/v4l2-latency.bt
#!/usr/bin/env bpftrace
// v4l2-latency.bt: time of each buffer in the driver, then in the queue for the application.
// Works with every driver built on videobuf2. Kernel >= 4.5, bpftrace >= 0.9, root.
tracepoint:vb2:vb2_buf_queue { @q[args.owner, args.index] = nsecs; }

tracepoint:vb2:vb2_buf_done /@q[args.owner, args.index]/ {
    @driver_us = hist((nsecs - @q[args.owner, args.index]) / 1000);
    delete(@q, (args.owner, args.index));
    @d[args.owner, args.index] = nsecs;
    if (@last[args.owner]) {
        @interval_ms = lhist((nsecs - @last[args.owner]) / 1000000, 0, 300, 20);
    }
    @last[args.owner] = nsecs;
}

tracepoint:vb2:vb2_dqbuf /@d[args.owner, args.index]/ {
    @wait_for_app_us = hist((nsecs - @d[args.owner, args.index]) / 1000);
    delete(@d, (args.owner, args.index));
}

END { clear(@q); clear(@d); clear(@last); }
```

```text
@driver_us:
[64K, 128K)            4 |@@@@@                                               |
[128K, 256K)          36 |@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@|
@interval_ms:
[20, 40)              17 |@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@            |
[40, 60)              22 |@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@|
```

*Reading.* The interval is around 40 ms: the camera is regular. A second group at 80 ms would mean lost frames at the source, before any application.

### ALSA periods and xruns

```text file=examples/tracing/alsa-pcm.bt
#!/usr/bin/env bpftrace
// alsa-pcm.bt: ALSA streams: open, trigger, interval between periods, underruns and overruns.
// ALSA has few tracepoints in distribution kernels: kprobes on exported functions of snd_pcm.
// Load the modules first (snd_pcm must be present). A kprobe depends on the kernel version.
kprobe:snd_pcm_open_substream { printf("%-8d open by %s\n", elapsed / 1000000, comm); }

kprobe:snd_pcm_period_elapsed_under_stream_lock {
    if (@p[arg0]) { @period_us = hist((nsecs - @p[arg0]) / 1000); }
    @p[arg0] = nsecs;
}

kprobe:__snd_pcm_xrun {
    @xruns = count();
    printf("%-8d XRUN, substream %p, current task %s\n", elapsed / 1000000, arg0, comm);
}

END { clear(@p); }
```

```text
297      open by aplay
1241     XRUN, substream 0xffff8c6841e60e00, current task swapper/0
@period_us:
[4K, 8K)             327 |@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@|
[8K, 16K)             38 |@@@@@@                                              |
[128K, 256K)           1 |                                                    |
```

*Reading.* The test stopped `aplay` for 100 ms. The task named with the XRUN is the one that was interrupted, not the guilty one.

### Waiting for a CPU, a GPU, or memory

| Script | Shows |
|---|---|
| `sched-delay.bt NAME` | distribution of the delay after wake-up, and who was running |
| `dma-fence.bt` | time spent by each program waiting for a GPU or another device |
| `v4l2-ioctl.bt` | V4L2 calls, total time, and errors by program |
| `av-alloc.bt` | allocations of FFmpeg by size, use of buffer pools |

```text file=examples/tracing/sched-delay.bt
#!/usr/bin/env bpftrace
// sched-delay.bt NAME: how long the threads of a program wait for a CPU after they are woken up.
// A value above one audio period, or above one frame, explains an xrun or a late frame.
tracepoint:sched:sched_wakeup, tracepoint:sched:sched_wakeup_new { @w[args.pid] = nsecs; }

tracepoint:sched:sched_switch /@w[args.next_pid]/ {
    if (strncmp(args.next_comm, str($1), 6) == 0) {
        $d = (nsecs - @w[args.next_pid]) / 1000;
        @delay_us[args.next_comm] = hist($d);
        if ($d > 2000) {
            printf("%s waited %d us; %s was running\n", args.next_comm, $d, args.prev_comm);
        }
    }
    delete(@w, args.next_pid);
}

END { clear(@w); }
```

```text
aplay waited 7952 us; ksoftirqd/3 was running
aplay waited 3957 us; sh was running
```

The culprit has a name. `ksoftirqd` means interrupts of the network or of the disk; `sh` was the artificial load.

### One-liners

| Question | Command |
|---|---|
| Who opens the camera? | `bpftrace -e 'tracepoint:syscalls:sys_enter_openat { printf("%s %s\n", comm, str(args.filename)); }'` |
| Size of the network writes | `bpftrace -e 'tracepoint:syscalls:sys_enter_sendmmsg { @[comm] = hist(args.vlen); }'` |
| Page faults by program | `bpftrace -e 'software:page-faults:100 { @[comm] = count(); }'` |
| Kernel functions of a driver | `bpftrace -l 'kprobe:uvc_*'` |

BCC gives ready tools; in Debian and Ubuntu (package `bpfcc-tools`) they have the suffix `-bpfcc`:

| Tool | Use for media |
|---|---|
| `opensnoop-bpfcc` | which configuration files and nodes a program tries |
| `runqlat-bpfcc` | distribution of the scheduling delay of the system |
| `offcputime-bpfcc -p PID` | where a thread sleeps, with the stack |
| `biolatency-bpfcc` | disk latency during a recording |
| `funclatency-bpfcc 'c:malloc'` | duration of a function |
| `memleak-bpfcc -p PID` | allocations that are never freed |

`sysdig` records the system calls of the whole system in a file and filters it later: `sysdig fd.name contains /dev/video`. It needs its own module or eBPF program. `iotop -o` shows which program writes to the disk during a recording. These three packages were not run in the laboratory.

## strace

strace shows the dialogue between a program and the kernel, with the real error. It is the fastest way to answer "what does this program really do with the device?"

| Option | Effect |
|---|---|
| `-f` | follows the threads: always necessary with media programs |
| `-e trace=openat,close,ioctl,mmap,munmap,poll` | selection |
| `-T`, `-r`, `-tt` | duration, interval, time |
| `-y` | name of the file beside the descriptor |
| `-P /dev/video0` | only the calls on this path |
| `-c` | counts and times only |
| `-k` | stack of each call |
| `--seccomp-bpf` | with `-f`: no stop on the calls that are not selected |
| `-p PID` | attaches to a running program |

### Reading a V4L2 session

```bash
strace -f -T -e trace=openat,close,ioctl,mmap,munmap,poll v4l2-ctl --stream-mmap --stream-count=2
```

```text
openat(AT_FDCWD, "/dev/video0", O_RDWR|O_NONBLOCK) = 4 <0.000125>
ioctl(4, VIDIOC_QUERYCAP, {driver="vivid", card="vivid", ...}) = 0
ioctl(4, VIDIOC_S_FMT, {type=..., fmt.pix={width=640, height=360, pixelformat=YU12...}}) = 0
ioctl(4, VIDIOC_REQBUFS, {type=..., memory=V4L2_MEMORY_MMAP, count=256 => 64}) = 0
mmap(NULL, 345600, PROT_READ|PROT_WRITE, MAP_SHARED, 4, 0) = 0x7f6d5ed7d000
ioctl(4, VIDIOC_STREAMON, [V4L2_BUF_TYPE_VIDEO_CAPTURE]) = 0
ioctl(4, VIDIOC_DQBUF, {type=...}) = -1 EAGAIN (Resource temporarily unavailable)
```

strace prints `value => value`: request and answer. The driver can *change* what you ask: 256 buffers became 64. In the laboratory, `S_FMT` with 1000 × 700 returned success with 1280 × 720.

| Call | Error | Meaning | Action |
|---|---|---|---|
| `openat` | `ENOENT` | the node does not exist | driver, udev |
| `openat` | `EACCES` | permission | group `video`, ACL |
| `openat` | `EBUSY` | driver with exclusive open | `fuser -v` |
| `VIDIOC_QUERYCAP` | `ENOTTY` | not a V4L2 node | wrong path |
| `VIDIOC_S_FMT` | `EBUSY` | another program has buffers | stop it, or share through PipeWire |
| `VIDIOC_S_FMT` | `EINVAL` | wrong buffer type for this node | metadata or output node |
| `VIDIOC_REQBUFS` | `EINVAL` | memory type not supported | `mmap` in place of `dmabuf` or `userptr` |
| `VIDIOC_REQBUFS` | `ENOMEM` | no contiguous memory | CMA, fewer buffers |
| `VIDIOC_STREAMON` | `ENOSPC` | not enough USB bandwidth | smaller format, other bus |
| `VIDIOC_STREAMON` | `EPIPE` | formats of the pads do not match | `media-ctl -p` |
| `VIDIOC_DQBUF` | `EAGAIN` | no picture yet, with `O_NONBLOCK` | normal: `poll` first |
| `VIDIOC_DQBUF` | `EIO` | lost data or signal | cable, dmesg |
| any | `ENODEV` | the device was removed | hotplug |

### Other calls in a media program

| Call | Normal use | Suspect sign |
|---|---|---|
| `futex` | locks and conditions between threads; dominates every profile | thousands per frame |
| `poll`, `ppoll`, `epoll_wait` | wait for a picture, the network, PipeWire | returns at once, in a loop: a CPU at 100 % |
| `eventfd2`, `read` on it | wake-up between threads and with PipeWire | none |
| `mmap` | files, V4L2 and ALSA buffers, GPU objects | at each frame: no buffer pool |
| `sendmsg`, `sendmmsg`, `recvmsg` | network; descriptors through Unix sockets | `EAGAIN` on send: full buffer |
| `sched_setscheduler` | real-time priority of audio threads | `EPERM` |
| `SNDRV_PCM_IOCTL_WRITEI_FRAMES` | ALSA playback without `mmap` | `EPIPE`: underrun; `ESTRPIPE`: suspend |

`alsa-strace.sh` summarizes an ALSA session. A normal playback has this sequence: `HW_REFINE` several times (search of a configuration), `HW_PARAMS`, `SW_PARAMS`, `PREPARE`, `WRITEI_FRAMES`, `DRAIN`, `HW_FREE`. Many `PREPARE` calls mean many xruns: each recovery makes one.

```bash file=examples/tracing/alsa-strace.sh
#!/bin/bash
# alsa-strace.sh COMMAND...: the ALSA dialogue of a program, summarized by request.
F=$(mktemp); trap 'rm -f "$F"' EXIT
strace -f -qq -e trace=openat,ioctl,mmap,ppoll,poll,write -e signal=none \
    -o "$F" "$@" > /dev/null 2>&1
echo "== first use of each request"
grep -E '/dev/snd|SNDRV' "$F" | sed -E 's/^[0-9]+ +//' |
    awk -F'[(,]' '{k=$1 $3} !s[k]++' | cut -c1-120
echo "== number of calls"
grep -oE 'SNDRV_[A-Z_]+|^[0-9]+ +(poll|ppoll|write)' "$F" | sed -E 's/^[0-9]+ +//' |
    sort | uniq -c | sort -rn
```

A program that uses `mmap` access writes samples without any system call: strace then shows only `ppoll` and `HWSYNC`. The same limit exists for the command rings of a GPU.

## ltrace, GDB, and rr

`ltrace -f -e 'av_*' PROGRAM` shows calls to shared libraries. It stops the program at each one, and does not see `libavcodec` calling its own functions. Uprobes are better for a busy program.

GDB answers one question very well: *where is it blocked?*

```bash
gdb -p PID -batch -ex 'thread apply all bt 8' 2>/dev/null | grep -E '^(Thread|#)'
```

| In the stack | Interpretation |
|---|---|
| `pthread_cond_wait` in `gst_queue_chain` | the queue is full: what follows is too slow |
| `gst_base_sink_wait_preroll` | normal in PAUSED |
| `gst_poll_wait` in `gst_v4l2src_create` | no picture comes from the camera |
| `ppoll` in `snd_pcm_wait` | the sound card does not consume |
| `av_read_frame` in `poll` | the network does not answer: set a timeout |
| two threads in `__lll_lock_wait` | possible deadlock: compare the locks |

Install the symbols, or set `DEBUGINFOD_URLS`. `rr record` then `rr replay` allows a step backwards from a crash: ideal for a race, but it needs hardware counters, has one core, and cannot replay the direct access to a GPU or to V4L2 memory. `rr` was not run in the laboratory. [Chapter 37](../37-application-debugging/README.md) covers memory checkers and crash dumps.

## One time axis

```mermaid
---
title: A USB sound card is removed during playback, as two logs see it
---
sequenceDiagram
  participant U as USB core
  participant S as snd-usb-audio
  participant G as GStreamer alsasink
  U->>S: device removed
  S->>G: write returns ENODEV
  G->>G: "The device has been disconnected"
  G->>G: snd_pcm_drop fails with -19
  U->>U: "USB disconnect" printed in the kernel log
```

In the laboratory, the message of GStreamer has an *earlier* time stamp than the message of the kernel, by about 0.1 s. The recorded start is the start of the process; the GStreamer clock starts later, after the loading of the libraries. All its computed times are thus a little too early. Two lines close in time are related; their order is not a proof.

| Format | Time of a line | Convert to wall-clock |
|---|---|---|
| journal, `short-iso-precise` | absolute | nothing to do |
| `dmesg` | seconds since boot | `date -d "$(uptime -s) + N seconds"`; wrong after a suspend |
| `GST_DEBUG` | since the start of the program | start time recorded by `collect-logs.sh` |
| FFmpeg, VLC | none | pipe through a program that adds the time |
| trace-cmd | since boot; `-C mono` for `CLOCK_MONOTONIC` | compare with `clock_gettime` |

[Chapter 36](../36-log-analysis/README.md) automates this with `mmlog`.

## Tests

| Script | Content |
|---|---|
| `tests/tools-logging.sh` | unified log, journal protocol with a simulated socket, collection, rotation |
| `tests/trace-kernel.vm.sh` | ftrace, trace-cmd, perf, strace, Dynamic Debug, in the virtual machine |
| `tests/trace-bpf.vm.sh` | the bpftrace programs; `dma-fence.bt` is only compiled, because the machine has no GPU |

The configuration of rsyslog was not loaded in a running daemon.

- LAB-DBG-05: V4L2 ioctls. LAB-DBG-06: system calls. LAB-DBG-07: kernel events. LAB-DBG-08: scheduling latency. LAB-DBG-11: correlation.

## Summary

- Logs first, at level `warning`, then one category at a time. Traces when the program says nothing.
- The severity scales differ, and LibVLC counts in the opposite direction.
- Record the start time, the command, and the versions with each log; use monotonic time to compare with the kernel.
- `strace -f -T -e trace=ioctl` gives the exact answer of a driver. A driver can accept a call and change its values.
- `vb2`, `sched`, and `dma_fence` events show where a frame waits: in the driver, for a CPU, or for the GPU.
- Compare a maximum delay with the duration of the buffer, never an average.
