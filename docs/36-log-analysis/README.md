# Log Analysis

One failure can produce four thousand lines in five files. The useful information is often one line, and rarely the last one. This chapter gives a method, then a tool, `mmlog`, that normalizes the logs of the kernel and of the media programs, extracts the problems, and shows what happened at the same time.

## Method by hand

1. Find the *first* error, not the last. The last ones are consequences.
2. Look at the warnings in the seconds before it.
3. Count the identical messages: a thousand times the same line is one problem.
4. Ask which layer speaks: application, library, driver.
5. Compare with the log of a run that works.

```bash
grep -nE 'ERROR|WARN|error|failed' gst.log | head -5                       # the first ones
sed -E 's/0x[0-9a-f]+|[0-9]+/N/g' app.log | sort | uniq -c | sort -rn | head  # the most frequent
strip() { sed -E 's/^[0-9:.]+ +[0-9]+ 0x[0-9a-f]+//' "$1"; }
diff <(strip ok.log) <(strip bad.log)
```

The second command replaces numbers and addresses by `N`, so that similar lines become identical. `mmlog` uses the same idea.

## The tool

```mermaid
---
title: Processing in mmlog
---
flowchart LR
  subgraph I[Inputs]
    K["kernel, journal"]:::kernel
    G["GStreamer"]:::user
    F["FFmpeg"]:::user
    V["VLC, PipeWire, text"]:::user
  end
  I --> P["parse: time, severity, component, message"]:::sec
  P --> N["normalize the time"]:::sec
  N --> D["merge the duplicates"]:::sec
  D --> C["classify: 16 filters"]:::good
  C --> R["correlate: window of 2 s"]:::good
  R --> O["time line, problems, hypotheses: text, Markdown, JSON, CSV"]:::good
```

```bash
cd tools/log-analyzer
python3 mmlog.py samples/ffmpeg.log
python3 mmlog.py -o md kernel.log gst.log@2026-01-31T10:00:00 > report.md
python3 mmlog.py -s error -f xrun -f disconnection *.log
python3 mmlog.py -f list
```

| Option | Effect |
|---|---|
| `FILE@START` | start time of a log with relative times |
| `-s LEVEL` | minimum severity |
| `-f FILTER` | only these problems |
| `-c REGEX` | only these components |
| `-w SECONDS` | window for the correlation, 2 by default |
| `-o text`, `md`, `json`, `csv` | output |

## Formats

| Source | How to export | Time | Severity |
|---|---|---|---|
| Kernel | `journalctl -k -b -o short-iso-precise` | absolute | absent: deduced |
| Kernel, old system | `dmesg` | since boot | absent: deduced |
| journald | `journalctl -b -o json` | absolute | `PRIORITY` |
| GStreamer | `GST_DEBUG=2 GST_DEBUG_NO_COLOR=1` | since the start | yes |
| FFmpeg | `-loglevel level+warning` | none in version 7 | yes, with `level+` |
| VLC | `-vv --no-color` | none | yes |
| PipeWire | `journalctl --user -u pipewire`, or `PIPEWIRE_LOG` | time of day | one letter |
| ALSA tools, `v4l2-ctl` | standard error | none | absent: deduced |
| Other applications | text | none, or ISO at the start of the line | absent: deduced |

One regular expression for each format:

```python file=tools/log-analyzer/mmlog.py tag=formats
# One expression per format. Groups: t time, s severity, c component, m message
ISO = r"\d{4}-\d\d-\d\d[T ]\d\d:\d\d:\d\d(?:[.,]\d+)?(?:Z|[+-]\d\d:?\d\d)?"
FORMATS = [
    (
        "gstreamer",
        re.compile(
            r"^(?P<t>\d+:\d\d:\d\d\.\d{9})\s+\d+\s+0x[0-9a-f]+\s+(?P<s>[A-Z]+)\s+(?P<c>\S+)\s+"
            r"\S*?:\d*:[^:]*:(?:<[^>]*>)?\s*(?P<m>.*)$"
        ),
    ),
    (
        "ffmpeg",
        re.compile(
            rf"^(?:(?P<t>{ISO}) )?(?:\[(?P<c>[^\]@]+?) @ 0x[0-9a-f]+\] )*"
            r"\[(?P<s>panic|fatal|error|warning|info|verbose|debug|trace)\] (?P<m>.*)$"
        ),
    ),
    (
        "vlc",
        re.compile(
            r"^\[[0-9a-f]{8,}\] (?P<c>\S+ [\w ]+?) (?P<s>error|warning|debug|info): (?P<m>.*)$"
        ),
    ),
    (
        "pipewire",
        re.compile(
            r"^\[?(?P<s>[EWIDT])\]?[ \[](?P<t>\d\d:\d\d:\d\d\.\d+)\]?\s+(?P<c>\S+)"
            r"\s*\|?\s*(?P<m>.*)$"
        ),
    ),
    (
        "kernel",
        re.compile(
            rf"^(?:(?P<t>{ISO}) |\[\s*(?P<r>\d+\.\d+)\] )(?:\S+ kernel: )?"
            r"(?P<c>[\w.-]+(?: [\w.:-]+)?): "
            r"(?P<m>.*)$"
        ),
    ),
    ("journal", re.compile(rf"^(?P<t>{ISO}) \S+ (?P<c>[\w.@-]+)(?:\[\d+\])?: (?P<m>.*)$")),
]
LEVELS = {
    "E": "error",
    "W": "warning",
    "I": "info",
    "D": "debug",
    "T": "trace",
    "WARN": "warning",
    "FIXME": "warning",
    "LOG": "trace",
    "MEMDUMP": "trace",
    "PANIC": "fatal",
    "VERBOSE": "info",
}
```

A line that matches no format is not an error: it becomes a text event. A parser that stops at the first unknown line is useless, because media programs mix the output of five libraries.

The text formats of the kernel, ALSA, and applications have no severity. If such a line matches a filter, `mmlog` gives it the severity `warning`, and never more.

```python file=tools/log-analyzer/mmlog.py tag=parse
def parse_line(ln):
    """Return (format, time, relative?, severity, component, message)."""
    if ln.startswith("{"):  # journalctl -o json
        try:
            j = json.loads(ln)
            msg = j.get("MESSAGE", "")
            return (
                "journal-json",
                int(j["__REALTIME_TIMESTAMP"]) / 1e6,
                False,
                PRIORITY[int(j.get("PRIORITY", 6))],
                j.get("SYSLOG_IDENTIFIER", "?"),
                msg if isinstance(msg, str) else bytes(msg).decode(errors="replace"),
            )
        except (ValueError, KeyError):
            pass
    for name, rx in FORMATS:
        m = rx.match(ln)
        if m:
            g = m.groupdict()
            sev = LEVELS.get(g.get("s") or "", (g.get("s") or "info").lower())
            t, rel = None, False
            if g.get("r"):
                t, rel = float(g["r"]), True
            elif g.get("t"):
                rel = name in ("gstreamer", "pipewire")
                t = hms(g["t"]) if rel else to_epoch(g["t"])
            return name, t, rel, sev, (g.get("c") or name).strip(), g["m"]
    return "text", None, False, "info", "output", ln
```

### Time

```mermaid
---
title: Bringing the logs on one axis
---
flowchart TB
  A{"Which time does the line have?"}
  A -->|"ISO date"| B["convert to seconds since the epoch"]:::good
  A -->|"since boot or start"| C{"Is START given?"}
  C -->|yes| D["add START"]:::good
  C -->|no| E["keep as relative: +3.711"]:::sec
  A -->|none| F["keep the order of the lines only"]:::sec
  B --> G["comparable between files"]:::good
  D --> G
  E --> H["comparable inside one file"]:::sec
  F --> H
```

`collect-logs.sh` ([chapter 30](../30-logging-and-tracing/README.md)) writes the start time in `meta.json`. Precision of this method: a few tens of milliseconds, because the start of the GStreamer clock is a little later than the start of the process.

## Filters

A filter is a regular expression, a hypothesis, and the next commands. They are in `filters.json`: you can add yours without changing the program.

```json
"packet-loss": {
  "match": "(RTP: missed \\d+|max delay reached|CONTINUITY: Mismatch|...)",
  "hint": "network loss, a socket buffer that is too small, or a damaged file",
  "next": ["nstat -az UdpRcvbufErrors", "ip -s link", "tshark -z rtp,streams"]
}
```

| Filter | Typical message | Seen in the laboratory |
|---|---|---|
| `device-initialization` | `Cannot identify device '/dev/video99'`, `Device creation failed: -22` | yes |
| `driver-error` | `NVRM: Xid`, `GPU HANG`, `Call Trace` | no |
| `firmware` | `Direct firmware load for missing-codec.bin failed with error -2` | yes |
| `unsupported-format` | `high profile doesn't support a bit depth of 10` | yes |
| `caps-negotiation` | `could not link identity0 to fakesink0 ... can't handle caps` | yes |
| `codec-initialization` | `Error while opening encoder` | yes |
| `hardware-acceleration` | `No VA display found for device`, `Cannot load libcuda.so.1` | yes |
| `dmabuf` | `PRIME_FD_TO_HANDLE failed`, `failed to import dmabuf` | no |
| `buffer-allocation` | `Cannot allocate memory`, `swiotlb buffer is full` | no |
| `memory-mapping` | `mmap failed`, `DMAR: ... fault` | no |
| `permission` | `Permission denied`, `Operation not permitted` | yes |
| `disconnection` | `USB disconnect`, `The device has been disconnected` | yes |
| `xrun` | `underrun!!! (at least 322.110 ms long)` | yes |
| `frame-drop` | `A lot of buffers are being dropped`, `picture is too late` | yes |
| `clock-sync` | `clock gap`, `Non-monotonic DTS`, `GAP detected` | yes |
| `packet-loss` | `RTP: missed 1 packets`, `CONTINUITY: Mismatch` | yes |

The column "seen" says whether a real failure of the laboratory verified the expression. The four others come from the source code and from public bug reports.

A filter can be too greedy. `Operation not permitted` appears in FFmpeg when a thread stops because *another* one failed: error -1 is reused. The field `unless` excludes these lines:

```json
"permission": { "unless": "^(Error sending frames|Task finished|Terminating thread)", ... }
```

## Duplicates

```python file=tools/log-analyzer/mmlog.py tag=events
def load(path, start, keep):
    """Read a file; merge repeated messages; attach the filters that match."""
    out, last = [], None
    for n, ln in enumerate(Path(path).read_text(errors="replace").splitlines(), 1):
        ln = re.sub(r"\x1b\[[0-9;]*m", "", ln.split("\r")[-1]).strip()
        if not ln:
            continue
        fmt, t, rel, sev, comp, msg = parse_line(ln)
        if rel and start is not None:
            t, rel = t + start, False
        elif t is None and start is not None and last is None:
            t = start
        tags = [
            k
            for k, f in FILTERS.items()
            if f["rx"].search(msg) and not f["not"].search(msg) and (SEV.index(sev) >= 2)
        ]
        if tags and fmt in ("text", "kernel", "journal"):  # formats without severity
            sev = "warning"
        key = re.sub(r"0x[0-9a-f]+|\d+", "#", f"{comp} {msg}")
        if last and last["key"] == key:
            last["count"] += 1
            last["last"] = t if t is not None else last["last"]
            continue
        last = {
            "file": Path(path).name,
            "line": n,
            "format": fmt,
            "time": t,
            "relative": rel,
            "last": t,
            "severity": sev,
            "component": comp,
            "message": msg,
            "filters": tags,
            "count": 1,
            "key": key,
        }
        out.append(last)
    return [e for e in out if keep(e)]
```

The key is the component and the message without its numbers. Only *consecutive* repetitions are merged: the order of the events stays correct.

## Correlation

Two events are related if they are close in time and if a known mechanism connects them:

```python file=tools/log-analyzer/mmlog.py tag=causes
CAUSES = [  # (earlier filter, later filter, hypothesis)
    ("disconnection", "xrun", "the audio stream was interrupted by the loss of the device"),
    (
        "disconnection",
        "device-initialization",
        "the program tries to open a device that has left",
    ),
    ("driver-error", "disconnection", "the driver removed the device after a fault"),
    (
        "driver-error",
        "hardware-acceleration",
        "the codec engine is unusable after a driver fault",
    ),
    ("firmware", "device-initialization", "the driver could not start without its firmware"),
    ("firmware", "hardware-acceleration", "the codec engine needs the missing firmware"),
    ("packet-loss", "frame-drop", "frames are incomplete because packets are missing"),
    ("permission", "device-initialization", "the open() was refused"),
    (
        "device-initialization",
        "hardware-acceleration",
        "the hardware device could not be created",
    ),
    (
        "hardware-acceleration",
        "codec-initialization",
        "the encoder or decoder depends on this library",
    ),
    ("buffer-allocation", "caps-negotiation", "the buffer pool failed during the negotiation"),
]
```

| Relation | Condition |
|---|---|
| Between two files | both have absolute time, difference smaller than the window |
| Inside one file with time | the same window |
| Inside one file without time | fewer than 12 lines apart; the delay is "unknown" |
| The same filter in two files | "one event seen by two layers" |

> [!IMPORTANT]
> A correlation is not a cause. `mmlog` writes "possible relations, not proven", and gives the line numbers. Verify with an experiment: change one thing, and look whether the effect disappears.

Three reasons for a false relation: a common cause (the CPU load makes both the sound and the picture late), a coincidence, and an error of time. In the test with a USB sound card, the message of GStreamer has an earlier time than the message of the kernel, although the kernel saw the removal first: the computed start is a little too early.

## Two examples

### A missing GPU device

```text
$ python3 mmlog.py samples/ffmpeg.log
Timeline
  -  error  AVHWDeviceContext    device-initialization,hardware-acceleration  x1
            No VA display found for device /dev/dri/renderD190.               ffmpeg.log:1
  -  error  h264_nvenc           hardware-acceleration  x1
            Cannot load libcuda.so.1                                          ffmpeg.log:10
  -  error  vost#0:0/h264_nvenc  codec-initialization   x1
            Error while opening encoder                                       ffmpeg.log:11
Possible relations (close in time, not proven)
  hardware-acceleration  codec-initialization  the encoder or decoder depends on this library
```

*Reading.* FFmpeg ends with "Invalid argument", which describes nothing. The cause is one line before: the library `libcuda.so.1` is absent. In a container, this means that the NVIDIA runtime was not used.

### A sound card that disappears

```mermaid
---
title: Two logs, one event
---
timeline
  title Removal of a USB sound card during playback
  t0 : GStreamer, write fails, device disconnected
  t0 + 20 ms : ALSA library, pause and drop fail with -19
  t0 + 0.1 s : kernel log, USB disconnect
```

```text
$ python3 mmlog.py kernel.log usb-unplug.log@$(cat usb-unplug.start)
  11:37:18.722  warning  alsa     disconnection  x1  Error outputting to audio device. The device
                                                     has been disconnected.    usb-unplug.log:9
  11:37:18.733  error    alsa     disconnection  x1  alsa-stop: pcm drop error: No such device
  11:37:18.819  warning  usb 1-1  disconnection  x1  USB disconnect, device number 2
Possible relations (close in time, not proven)
  disconnection  disconnection  0.097 s  one event seen by two layers
```

*Reading.* Seventeen errors in GStreamer are one problem. Without the kernel log, one would search in the pipeline.

## Other tools

| Tool | Strength | Limit for media |
|---|---|---|
| `grep`, `awk`, `jq` | always present | one format at a time |
| `journalctl` | fields, dates, boots | only what reached the journal |
| `lnav` | several files on one time axis, interactive | no knowledge of the media messages |
| `gst-debug-viewer` | time line of GStreamer logs, very large files | GStreamer only |
| Loki, Elasticsearch | many machines, alerts | infrastructure; send them JSON lines |
| `mmlog` | media filters, hypotheses | small: no index, one machine |

For a service, write JSON lines from the start (program `unified_log` of chapter 30) and alert on *rates*: ten xruns per hour is a trend, one is an accident.

## Tests

| Test | Content |
|---|---|
| `tests/tools-logs.sh` | creates real failures of FFmpeg, GStreamer, VLC, and RTP, then checks that seven filters find them |
| `examples/logging/make-kernel-failures.sh` | virtual machine: camera disconnected, xruns, USB removed, firmware absent |
| `tools/log-analyzer/tests` | each format, the filters on the sample logs, duplicates, correlation, absence of a false alarm |

- LAB-DBG-11: correlation of a kernel log and a GStreamer log.

## Summary

- Search for the first error and the warnings before it; count similar lines as one.
- Export with a severity and a time: `level+`, `-o short-iso-precise`, start time of the program.
- A filter is an expression, a hypothesis, and a command. Add yours to `filters.json`.
- Close in time does not mean caused by. Verify with an experiment.
