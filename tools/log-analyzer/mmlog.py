#!/usr/bin/env python3
"""mmlog: normalize, classify and correlate multimedia logs.

    mmlog.py FILE[@START]...             report on several logs, on one time axis
    mmlog.py -s warning -f xrun FILE     minimum severity, only some filters (-f list shows them)
    mmlog.py -o json|md|csv|text FILE    output format

START places a log with relative times (GStreamer, dmesg, no time at all) on the common axis:
an ISO date such as 2026-01-31T10:00:00, or a number of seconds since the epoch.
The tool reports evidence and hypotheses. It never claims to know the root cause.
"""

import argparse
import csv
import datetime as dt
import json
import re
import sys
from collections import Counter
from pathlib import Path

SEV = ["trace", "debug", "info", "warning", "error", "fatal"]
FILTERS = json.loads((Path(__file__).parent / "filters.json").read_text())
for f in FILTERS.values():
    f["rx"] = re.compile(f["match"], re.I)
    f["not"] = re.compile(f.get("unless", r"(?!)"), re.I)

# BOOK:formats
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
# BOOK:end
PRIORITY = ["fatal", "fatal", "fatal", "error", "warning", "info", "info", "debug"]  # syslog 0..7


def to_epoch(s):
    if re.fullmatch(r"\d+(\.\d+)?", s):
        return float(s)
    s = re.sub(r"([+-]\d\d)(\d\d)$", r"\1:\2", s.replace(",", ".").replace("Z", "+00:00"))
    return dt.datetime.fromisoformat(re.sub(r"(\.\d{6})\d+", r"\1", s)).astimezone().timestamp()


def hms(s):
    h, m, sec = s.split(":")
    return int(h) * 3600 + int(m) * 60 + float(sec)


# BOOK:parse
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
# BOOK:end


# BOOK:events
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
# BOOK:end


# BOOK:causes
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
# BOOK:end


# BOOK:correlate
def correlate(events, window):
    """Pairs of events that are close in time, or in the same file when there is no time."""
    out = {}

    def add(x, y, why, a, b, delta):
        r = out.setdefault(
            (x, y),
            {
                "earlier": x,
                "later": y,
                "seconds": delta,
                "hypothesis": why,
                "evidence": [f"{a['file']}:{a['line']}", f"{b['file']}:{b['line']}"],
                "occurrences": 0,
            },
        )
        r["occurrences"] += 1

    tagged = [e for e in events if e["filters"]]
    for i, a in enumerate(tagged):
        for b in tagged[i:]:
            timed = None not in (a["last"], b["time"]) and a["relative"] == b["relative"]
            if timed and (not a["relative"] or a["file"] == b["file"]):
                if b["time"] - a["last"] > window:
                    continue
                delta = max(0.0, b["time"] - a["time"])
            elif a["file"] == b["file"] and b["line"] - a["line"] < 12:
                delta = None
            else:
                continue
            if a["file"] != b["file"]:  # the same problem, seen by two layers
                for x in set(a["filters"]) & set(b["filters"]):
                    add(x, x, "one event seen by two layers", a, b, delta)
            for x, y, why in CAUSES:
                if x in a["filters"] and y in b["filters"] and (a is not b or x != y):
                    add(x, y, why, a, b, delta)
    return list(out.values())
# BOOK:end


def stamp(e):
    if e["time"] is None:
        return "-"
    if e["relative"]:
        return f"+{e['time']:.3f}"
    return dt.datetime.fromtimestamp(e["time"]).strftime("%H:%M:%S.%f")[:-3]


def report(events, window):
    found = Counter()
    for e in events:
        for f in e["filters"]:
            found[f] += e["count"]
    return {
        "events": [{k: v for k, v in e.items() if k != "key"} for e in events],
        "severities": Counter(e["severity"] for e in events),
        "components": Counter(
            e["component"] for e in events if SEV.index(e["severity"]) >= 3
        ).most_common(10),
        "problems": [
            {
                "filter": f,
                "count": n,
                "hypothesis": FILTERS[f]["hint"],
                "next": FILTERS[f]["next"],
            }
            for f, n in found.most_common()
        ],
        "correlations": correlate(events, window),
    }


def write_text(r, limit, md=False):
    esc = lambda s: s.replace("|", "/") if md else s
    row = (
        (lambda *c: "| " + " | ".join(esc(str(x)) for x in c) + " |")
        if md
        else (lambda *c: "  " + "  ".join(str(x) for x in c))
    )
    head = lambda t, *c: print(f"\n## {t}\n\n{row(*c)}\n{'|---' * len(c)}|" if md else f"\n{t}")
    head("Timeline", "Time", "Severity", "Component", "Filter", "Count", "Message", "Source")
    shown = [e for e in r["events"] if e["filters"] or SEV.index(e["severity"]) >= 4]
    for e in shown[:limit]:
        print(
            row(
                f"{stamp(e):>12}",
                f"{e['severity']:7}",
                e["component"][:22],
                ",".join(e["filters"]) or "-",
                f"x{e['count']}",
                e["message"][:90],
                f"{e['file']}:{e['line']}",
            )
        )
    if len(shown) > limit:
        print(f"\n... {len(shown) - limit} more events (--limit)")
    head("Problems", "Filter", "Count", "Hypothesis", "Next commands")
    for p in r["problems"]:
        print(row(p["filter"], f"x{p['count']}", p["hypothesis"], "; ".join(p["next"])))
    head(
        "Possible relations (close in time, not proven)",
        "Earlier",
        "Later",
        "Delay",
        "Hypothesis",
        "Evidence",
    )
    for c in r["correlations"]:
        d = "unknown" if c["seconds"] is None else f"{c['seconds']:.3f} s"
        print(row(c["earlier"], c["later"], d, c["hypothesis"], ", ".join(c["evidence"])))


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("files", nargs="*")
    ap.add_argument("-s", "--severity", default="info", choices=SEV)
    ap.add_argument(
        "-f",
        "--filter",
        action="append",
        help="keep only events of this filter; 'list' shows the names",
    )
    ap.add_argument("-c", "--component", help="regular expression on the component")
    ap.add_argument(
        "-w", "--window", type=float, default=2.0, help="seconds between related events"
    )
    ap.add_argument("-o", "--output", default="text", choices=("text", "md", "json", "csv"))
    ap.add_argument("--limit", type=int, default=40)
    a = ap.parse_args()
    if a.filter and "list" in a.filter:
        print("\n".join(f"{k:24} {v['hint']}" for k, v in FILTERS.items()))
        return 0
    if not a.files:
        ap.error("no file")
    for f in a.filter or []:
        if f not in FILTERS:
            ap.error(f"unknown filter {f}")
    keep = lambda e: (
        SEV.index(e["severity"]) >= SEV.index(a.severity)
        and (not a.filter or set(a.filter) & set(e["filters"]))
        and (not a.component or re.search(a.component, e["component"]))
    )
    events = []
    for spec in a.files:
        path, _, start = (spec, "", "") if Path(spec).exists() else spec.rpartition("@")
        events += load(path, to_epoch(start) if start else None, keep)
    order = {e: i for i, e in enumerate(map(id, events))}
    events.sort(
        key=lambda e: (
            e["time"] is None or e["relative"],
            e["time"] if e["time"] is not None and not e["relative"] else 0,
            order[id(e)],
        )
    )
    r = report(events, a.window)
    if a.output == "json":
        json.dump(r, sys.stdout, indent=1)
        print()
    elif a.output == "csv":
        w = csv.writer(sys.stdout)
        w.writerow(
            ("time", "severity", "component", "filters", "count", "message", "file", "line")
        )
        for e in r["events"]:
            w.writerow(
                (
                    stamp(e),
                    e["severity"],
                    e["component"],
                    " ".join(e["filters"]),
                    e["count"],
                    e["message"],
                    e["file"],
                    e["line"],
                )
            )
    else:
        write_text(r, a.limit, a.output == "md")
    return 0


if __name__ == "__main__":
    sys.exit(main())
