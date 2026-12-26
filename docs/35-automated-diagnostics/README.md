# Automated Diagnostics

A good bug report contains the hardware, the drivers, the versions, the permissions, and the tests that were done. People forget half of it. This chapter builds `mmdiag`, a program that collects the facts, checks them with rules, and writes a report that can be sent to another person.

## The diagnostic system

```mermaid
---
title: Architecture of the diagnostic system of this book
---
flowchart TB
  subgraph L[Observed system]
    HW["Hardware: PCI, USB, sensors"]:::hw
    KE["Kernel: drivers, nodes, log"]:::kernel
    SW["Software: ALSA, PipeWire, V4L2, VA-API, FFmpeg, GStreamer, VLC"]:::user
  end
  subgraph D[Discovery and capabilities]
    D1["mmdiag: inventory"]:::good
    D2["mmdiag: capabilities and tests"]:::good
  end
  subgraph O[Observation over time]
    O1["Logs: collect-logs.sh"]:::sec
    O2["Traces: bpftrace, trace-cmd, strace"]:::sec
    O3["Metrics: pw-top, progress, nstat"]:::sec
  end
  subgraph V[Interpretation]
    V1["Report: mmdiag"]:::good
    V2["Time line: mmlog"]:::good
    V3["Graphs: mmviz"]:::good
  end
  HW --> D1
  KE --> D1
  SW --> D2
  D1 --> D2
  KE --> O1
  SW --> O1
  KE --> O2
  SW --> O3
  D2 --> V1
  O1 --> V2
  O2 --> V2
  O3 --> V2
  D2 --> V3
```

The report has the four levels of [chapter 21](../21-linux-hardware-discovery/README.md). Each level depends on the previous one, and a difference between two levels is a finding:

| Level | Sections of the data | A difference with the previous level means |
|---|---|---|
| Hardware | PCI, USB | |
| Kernel | drivers, nodes, GPU | device without driver: module, firmware |
| Media | ALSA, PipeWire, V4L2, VA-API, NVENC, network | node without access or without capability |
| Application | FFmpeg, GStreamer, VLC, libraries, streaming | plug-in or library absent |

## Rules of the design

| Rule | Reason | Implementation |
|---|---|---|
| Read only | the tool runs on a machine in production | no command that sets a value |
| No root | the permissions of the user are a part of the problem | the refused information is listed |
| No shell | names of devices are untrusted input | list of arguments, `shell=False` |
| Every command has a timeout | a damaged driver blocks `lspci` or `vainfo` | 10 seconds |
| No camera, no microphone | privacy | the nodes are opened only with `--query-cameras` |
| Missing command: continue | minimal systems | named with its package |
| Anonymous by default | reports are published | `--no-anonymize` to keep the names |
| Evidence and hypothesis are separate | a rule can be wrong | two fields in each finding |

The class that runs the commands applies four of these rules:

```python file=tools/multimedia-diagnostics/mmdiag/runner.py tag=runner
class Runner:
    """Runs commands and remembers what happened, so that the report can explain gaps."""

    def __init__(self, timeout=10, disabled=()):
        self.timeout, self.disabled, self.log = timeout, set(disabled), []
        self.env = {
            **os.environ,
            "LC_ALL": "C",
            "GST_DEBUG_NO_COLOR": "1",
            "AV_LOG_FORCE_NOCOLOR": "1",
        }

    def run(self, *argv, timeout=None, merge=False):
        """Return standard output, or "" when the command is missing or takes too long."""
        rec = {"argv": list(argv), "status": "ok", "rc": None, "seconds": 0.0}
        self.log.append(rec)
        if argv[0] in self.disabled:
            rec["status"] = "disabled"
            return ""
        if not shutil.which(argv[0]):
            rec["status"] = "missing"
            return ""
        t0 = time.monotonic()
        try:
            p = subprocess.run(
                argv,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT if merge else subprocess.PIPE,
                env=self.env,
                timeout=timeout or self.timeout,
                text=True,
                errors="replace",
            )
        except subprocess.TimeoutExpired:
            rec["status"] = "timeout"
            return ""
        except OSError as e:
            rec.update(status="error", error=str(e))
            return ""
        finally:
            rec["seconds"] = round(time.monotonic() - t0, 2)
        rec["rc"] = p.returncode
        if p.returncode:
            err = ((p.stdout if merge else p.stderr) or "").strip()
            denied = "permission denied" in err.lower() or "not permitted" in err.lower()
            rec.update(status="denied" if denied else "error", error=err[:600])
        return p.stdout
```

It records the failures too. "vainfo is not installed" and "vainfo failed" must not give the same conclusion: the first version of the program confused them, and announced a broken driver on a machine where only the tool was absent.

## Modes

```python file=tools/multimedia-diagnostics/mmdiag/collect.py tag=modes
BASIC = (system, hardware, gpu, audio, video)
FULL = (*BASIC, network, frameworks, libraries, acceleration, streaming, logs)
MODES = {
    "quick": (BASIC, {}),
    "standard": ((*BASIC, network, frameworks, libraries, acceleration, logs), {}),
    "comprehensive": (FULL, {"test_acceleration": True, "extra": ("jack",)}),
    "hardware-only": ((system, hardware, gpu), {}),
    "audio-only": ((system, hardware, audio), {"extra": ("jack",)}),
    "video-only": ((system, hardware, gpu, video), {}),
    "acceleration-only": ((system, gpu, frameworks, acceleration), {"test_acceleration": True}),
    "streaming-only": ((system, network, frameworks, streaming), {}),
    "debug": (FULL, {"test_acceleration": True, "extra": ("jack",), "keep_command_log": True}),
}
```

| Mode | Duration in the laboratory | Use |
|---|---|---|
| `quick` | 0.5 s | first look |
| `standard` | 3.0 s | default |
| `comprehensive` | 4.0 s | bug report: adds encoding tests and streaming tools |
| `hardware-only`, `audio-only`, `video-only` | 0.4 s | one domain |
| `acceleration-only` | 3.7 s | after an update of a GPU driver |
| `streaming-only` | 0.5 s | network limits, protocols |
| `debug` | 3.9 s | adds every command, its duration, and its error |

```bash
cd tools/multimedia-diagnostics
python3 -m mmdiag quick                               # Markdown on the standard output
python3 -m mmdiag comprehensive -f all -o report      # seven files
python3 -m mmdiag audio-only -f json | jq '.findings'
```

The exit code is 1 if a finding has the severity `error`: a script or a monitoring agent can use it.

## Collecting

```mermaid
---
title: One run of mmdiag
---
sequenceDiagram
  participant C as cli
  participant K as collect
  participant R as Runner
  participant A as analyze
  participant N as anonymize
  participant O as output
  C->>K: mode
  loop each collector
    K->>K: read sysfs and /proc
    K->>R: run command, with a timeout
    R-->>K: text, or empty with a status
  end
  K-->>A: facts
  A->>A: rules give findings
  A-->>N: report
  N-->>O: without names, serial numbers, addresses
  O-->>C: JSON, YAML, Markdown, HTML, CSV, SVG
```

sysfs is the first source: it needs no program and has a stable form. The commands complete it.

```python file=tools/multimedia-diagnostics/mmdiag/collect.py tag=pci
def hardware(r, o):
    """PCI and USB devices of the multimedia classes, with the driver bound in sysfs."""
    names = {m[1]: m[2] for m in re.finditer(r"^(\S+) (.*)$", r.run("lspci", "-D"), re.M)}
    pci, usb = [], []
    for d in sorted((SYS / "bus/pci/devices").glob("*")):
        cls = read(d / "class")[2:6]
        kind = {"03": "display", "04": "multimedia"}.get(cls[:2])
        if kind:
            pci.append(
                {
                    "address": d.name,
                    "kind": kind,
                    "class": cls,
                    "id": f"{read(d / 'vendor')[2:]}:{read(d / 'device')[2:]}",
                    "name": names.get(d.name, "").partition(": ")[2],
                    "driver": link_name(d / "driver"),
                    "iommu_group": link_name(d / "iommu_group"),
                }
            )
    for d in sorted((SYS / "bus/usb/devices").glob("*:*")):
        cls = {"01": "audio", "0e": "video"}.get(read(d / "bInterfaceClass"))
        if cls:
            p = d.parent / d.name.split(":")[0]
            usb.append(
                {
                    "path": p.name,
                    "interface": d.name,
                    "class": cls,
                    "driver": link_name(d / "driver"),
                    "id": f"{read(p / 'idVendor')}:{read(p / 'idProduct')}",
                    "name": read(p / "product"),
                    "speed_mbps": read(p / "speed"),
                    "serial": read(p / "serial"),
                }
            )
    return {"pci": pci, "usb": usb}
```

### Exposed is not tested

A driver can announce an encoder that fails. In the mode `comprehensive`, a synthetic encoding of a few frames tests each codec:

```python file=tools/multimedia-diagnostics/mmdiag/collect.py tag=accel
def accel_tests(r, va):
    """Encode 30 synthetic frames with each back end: the only real proof that it works."""
    src = ["-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30:duration=1"]
    base = ["ffmpeg", "-hide_banner", "-nostdin", "-v", "error"]
    jobs, dead = [], set()
    for d in va:
        for c in ("h264", "hevc", "av1", "vp9"):
            jobs.append(
                (
                    d["node"],
                    "VA-API",
                    c,
                    [
                        "-vaapi_device",
                        d["node"],
                        *src,
                        "-vf",
                        "format=nv12,hwupload",
                        "-c:v",
                        f"{c}_vaapi",
                    ],
                )
            )
    if Path("/dev/nvidia0").exists():
        for c in ("h264", "hevc", "av1"):
            jobs.append(
                ("/dev/nvidia0", "NVENC", c, [*src, "-pix_fmt", "yuv420p", "-c:v", f"{c}_nvenc"])
            )
    res = []
    for dev, api, codec, args in jobs:
        if (dev, api) in dead:
            continue
        r.run(*base, *args, "-f", "null", "-", timeout=20)
        last = r.log[-1]
        ok = last["status"] == "ok"
        why = (
            ""
            if ok
            else re.sub(r" @ 0x\w+", "", (last.get("error") or last["status"]).splitlines()[0])
        )
        if "AVHWDeviceContext" in why:  # the device itself does not open: do not try other codecs
            dead.add((dev, api))
            codec = "all"
        res.append(
            {
                "device": dev,
                "api": api,
                "codec": codec,
                "operation": "encode",
                "status": "tested" if ok else "failed",
                "reason": why[:160],
            }
        )
        if not ok:  # an unsupported codec is a result, not a broken command
            last["status"] = "unsupported"
    return res
```

Result on the test laptop, from the container:

| Device | API | Codec | Decode | Encode |
|---|---|---|---|---|
| Intel Iris Xe | VA-API | H.264, HEVC, VP9 | exposed | tested |
| Intel Iris Xe | VA-API | MPEG-2 | exposed | exposed |
| Intel Iris Xe | VA-API | AV1 | exposed | failed: absent from this generation |
| RTX A500 | NVENC | H.264, HEVC | not in this table | tested |
| RTX A500 | NVENC | AV1 | not in this table | failed: absent from this generation |

On the same machine, outside the container, HEVC with VA-API fails with an older driver (22.3) and works with the driver of the container (25.2). The hardware is identical: only a test shows it.

## Rules

A rule reads facts and adds a finding. The first two:

```python file=tools/multimedia-diagnostics/mmdiag/analyze.py tag=rules
def analyze(d, log, config):
    out = []
    add = lambda *a, **k: out.append(finding(*a, **k))
    for p in d.get("pci", []):
        if not p["driver"]:
            add(
                "error",
                "driver",
                f"PCI {p['address']} {p['name'] or p['id']} has no driver",
                "module missing, blacklisted, or its probe failed",
                [f"lspci -nnk -s {p['address']}", "journalctl -k -b -g 'probe|firmware'"],
                privileged=True,
            )
    for u in d.get("usb", []):
        if not u["driver"]:
            add(
                "warning",
                "driver",
                f"USB interface {u['interface']} ({u['name']}, {u['class']}) has no driver",
                "driver not loaded, or the interface is claimed by a program through libusb",
                ["lsusb -t", f"udevadm info /sys/bus/usb/devices/{u['interface']}"],
            )
```

| Rule | Severity |
|---|---|
| PCI device without driver | error |
| USB interface without driver | warning |
| Render node or video node not accessible | error |
| Firmware message in the kernel log | error |
| No ALSA card | warning |
| Cards but no sound server | warning |
| Capture card but no source in PipeWire | warning |
| VA-API does not initialize | warning |
| Encoding test failed | information |
| FFmpeg or GStreamer without usual components | information |
| UDP datagrams dropped, small receive buffer | warning, information |
| Camera on USB 2 | information |
| Command refused, command missing | information |

A finding contains the evidence, a hypothesis, and the commands to verify it:

```json
{
 "severity": "warning",
 "area": "acceleration",
 "evidence": "VA-API does not initialize on /dev/dri/renderD129",
 "hypothesis": "media driver missing, wrong LIBVA_DRIVER_NAME, or GPU without VA-API driver",
 "commands": ["vainfo --display drm --device /dev/dri/renderD129"],
 "needs_root": false
}
```

Here the third hypothesis is correct: `renderD129` is the NVIDIA card, which has no VA-API driver. It is not a fault. The program cannot know what you expect; the reader decides.

False alarms destroy the confidence in a tool. During the development, these were removed:

| False alarm | Correction |
|---|---|
| "No source in PipeWire" with a PulseAudio server | test the name of the server first |
| "VA-API is broken" without `vainfo` | three states: initialized, failed, unknown |
| The same fault five times, once per codec | one line if the device does not open |
| `/dev/video0` of `v4l2loopback` "without driver" | "virtual" |

## Anonymization

A report contains serial numbers, MAC addresses, the host name, and the user name, often inside other strings. The program first collects the known secrets, then replaces them everywhere, and finally applies patterns.

```python file=tools/multimedia-diagnostics/mmdiag/anonymize.py tag=anon
def anonymize(rep):
    host, user = platform.node(), getpass.getuser()
    secrets = set()

    def find(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in KEYS and isinstance(v, str) and len(v) > 3:
                    secrets.add((v, KEYS[k]))
                find(v)
        elif isinstance(x, list):
            for v in x:
                find(v)

    def clean(s):
        for v, name in sorted(secrets, key=lambda t: -len(t[0])):
            s = s.replace(v, name)
        s = re.sub(
            r"\b(?:[0-9A-Fa-f]{2}[:_]){5}[0-9A-Fa-f]{2}\b", "MAC", s
        )  # also Bluetooth nodes
        s = re.sub(r"GPU-[0-9a-f-]{36}", "UUID", s)
        s = re.sub(
            r"(?<![\w.:-])(?!127\.|0\.|255\.)\d{1,3}(?:\.\d{1,3}){3}(?![\w.-])", "ADDRESS", s
        )
        for v, name in ((host, "HOST"), (user, "USER")):
            if len(v) > 2:
                s = re.sub(rf"(?<!\w){re.escape(v)}(?!\w)", name, s)
        return re.sub(r"/home/[^/\s\"']+", "/home/USER", s)

    def walk(x):
        if isinstance(x, dict):
            return {k: v if k in KEEP else walk(v) for k, v in x.items()}
        if isinstance(x, list):
            return [walk(v) for v in x]
        return clean(x) if isinstance(x, str) else x

    find(rep)
    return {**walk(rep), "anonymized": True}
```

| Pattern | Trap found in the tests |
|---|---|
| IPv4 address | `3-2.1.4` is a USB path, and `1.2.13.0` can be a version |
| MAC address | PipeWire writes Bluetooth addresses with `_` |
| Host name | shorter than three letters: would replace parts of words |
| Home directory | inside error messages |

Read the report before you publish it. Device names given by people ("Anna's headset") are not detected.

## Output formats

| Format | Reader | Contains |
|---|---|---|
| JSON | programs; the reference | everything |
| YAML | people who compare two reports with `diff` | everything |
| Markdown | ticket, wiki | 17 sections |
| HTML | browser, e-mail | 17 sections and the graph, one file, no script |
| CSV | spreadsheet | one line per value: `path,value` |
| SVG, DOT | documentation | device, driver, node |

`schemas/report.schema.json` describes the JSON. The tests validate each sample against it. When you add a field, the old readers continue to work; when you remove or rename one, increase the version.

The 17 sections: system, hardware, drivers, audio devices, video devices, GPU, hardware acceleration, codec compatibility, GStreamer, FFmpeg, VLC, missing dependencies, problems, bottlenecks, recommended commands, graphs, raw data.

## Using the report

```mermaid
---
title: A report in the support process
---
stateDiagram-v2
  [*] --> Collect: user runs mmdiag comprehensive
  Collect --> Review: user reads the report
  Review --> Send: nothing private remains
  Send --> Compare: with a report of a machine that works
  Compare --> Hypothesis: first difference
  Hypothesis --> Verify: recommended command
  Verify --> Hypothesis: refuted
  Verify --> Fixed: confirmed
  Fixed --> Collect: new reference
```

The strongest method is the comparison with a reference: the same machine last week, or a second machine that works.

```bash
python3 -m mmdiag standard -f yaml > before.yaml
sudo apt upgrade
python3 -m mmdiag standard -f yaml > after.yaml
diff before.yaml after.yaml
```

| Integration | How |
|---|---|
| Installation check | `mmdiag quick`, exit code |
| Fleet inventory | `standard -f json`, once a day, in a database |
| Bug template | "attach the output of `mmdiag comprehensive -f md`" |
| Continuous integration with GPU | `acceleration-only`, compared with a reference |

## Related tools

| Tool | Scope | Difference |
|---|---|---|
| `inxi -Fz` | whole machine | short, no media capabilities, no tests |
| `alsa-info` | ALSA | deeper for sound; publishes only if you agree |
| `v4l2-compliance` | one V4L2 driver | tests a driver, for its author |
| `hwinventory.py`, `capdetect.py` of this repository | hardware, codecs | one level each; [chapter 21](../21-linux-hardware-discovery/README.md) and [chapter 24](../24-hardware-acceleration-discovery/README.md) |
| `sosreport` | server support | large archive, needs root |

## Tests

`tests/tools-diag.gpu.sh` runs the unit tests, then the nine modes with the Intel and NVIDIA GPUs. The unit tests check that no source uses a shell, that a missing, refused, or slow command does not stop the program, that the rules find simulated faults, and that no serial number survives. AMD GPUs and embedded boards were not available.

`tools/multimedia-diagnostics/samples/` contains a real report in each format.

- LAB-DBG-12: hardware report. LAB-DBG-15: complete report of a problem.

## Summary

- Collect facts at four levels, and look for the difference between two levels.
- Read only, no root, no shell, timeouts, anonymous by default.
- "Exposed" comes from the driver; "tested" comes from a real encoding.
- A finding is evidence, a hypothesis, and a command to verify it. It is not a verdict.
- Keep a report of the machine when it works.
