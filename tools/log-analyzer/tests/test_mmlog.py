"""Tests of mmlog. The sample logs were produced by real failures (examples/logging/make-*.sh)."""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE))
import mmlog  # noqa: E402

S = HERE / "samples"


def tags(name, start=None):
    out = {}
    for e in mmlog.load(S / name, start, lambda e: True):
        for f in e["filters"]:
            out[f] = out.get(f, 0) + e["count"]
    return out


def test_formats():
    p = mmlog.parse_line
    g = p("0:00:01.500000000   12 0x55d0 WARN   v4l2src gstv4l2src.c:10:func:<src0> error: text")
    assert (
        g[0] == "gstreamer" and g[1] == 1.5 and g[2] and g[3] == "warning" and g[4] == "v4l2src"
    )
    f = p("[h264 @ 0x56fa8d567800] [error] error while decoding MB 19 5, bytestream 1256")
    assert f[0] == "ffmpeg" and f[3] == "error" and f[4] == "h264"
    f = p("[vist#0:0/h264 @ 0x56] [dec:h264 @ 0x57] [warning] corrupt decoded frame")
    assert f[3] == "warning" and f[5] == "corrupt decoded frame"
    k = p("[   20.912914] usb 1-1: USB disconnect, device number 2")
    assert k[0] == "kernel" and k[1] == 20.912914 and k[2] and k[4] == "usb 1-1"
    v = p("[0000785c90000c90] main input error: Your input can't be opened")
    assert v[0] == "vlc" and v[3] == "error" and v[4] == "main input"
    j = p(
        '{"__REALTIME_TIMESTAMP":"1700000000500000","PRIORITY":"3","SYSLOG_IDENTIFIER":"kernel","MESSAGE":"x"}'
    )
    assert j[1] == 1700000000.5 and j[3] == "error"
    w = p("[W][10:32:11.177701] mod.null-sink | [module.c:   94 f()] connection error")
    assert w[0] == "pipewire" and w[3] == "warning"


def test_filters_on_real_failures():
    assert {
        "hardware-acceleration",
        "codec-initialization",
        "permission",
        "unsupported-format",
        "packet-loss",
    } <= set(tags("ffmpeg.log"))
    assert {"caps-negotiation", "device-initialization", "frame-drop"} <= set(
        tags("gstreamer.log")
    )
    assert tags("rtp-loss.log")["packet-loss"] > 5
    assert {"firmware", "disconnection"} <= set(tags("kernel.log"))
    assert tags("devices.log")["xrun"] == 2


def test_duplicates_are_merged():
    ev = mmlog.load(S / "kernel.log", None, lambda e: "firmware" in e["filters"])
    assert max(e["count"] for e in ev) == 3


def test_correlation_between_kernel_and_gstreamer():
    start = float((S / "usb-unplug.start").read_text())
    ev = mmlog.load(S / "kernel.log", None, lambda e: True) + mmlog.load(
        S / "usb-unplug.log", start, lambda e: True
    )
    ev.sort(key=lambda e: (e["time"] is None, e["time"] or 0))
    r = mmlog.correlate(ev, 2.0)
    same = [c for c in r if c["earlier"] == c["later"] == "disconnection"]
    assert same and same[0]["seconds"] < 1.0


def test_no_false_alarm():
    assert (
        mmlog.load(S / "vlc.log", None, lambda e: "hardware-acceleration" in e["filters"]) == []
    )
