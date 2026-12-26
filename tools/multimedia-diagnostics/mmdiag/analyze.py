"""Rules that turn collected facts into findings: evidence plus a hypothesis, never a verdict."""

PACKAGES = {  # command: Debian package
    "lspci": "pciutils",
    "vainfo": "vainfo",
    "v4l2-ctl": "v4l-utils",
    "aplay": "alsa-utils",
    "arecord": "alsa-utils",
    "pw-dump": "pipewire-bin",
    "pactl": "pulseaudio-utils",
    "vulkaninfo": "vulkan-tools",
    "clinfo": "clinfo",
    "ffmpeg": "ffmpeg",
    "gst-inspect-1.0": "gstreamer1.0-tools",
    "vlc": "vlc",
    "pkg-config": "pkg-config",
    "cam": "libcamera-tools",
    "tcpdump": "tcpdump",
    "tshark": "tshark",
    "srt-live-transmit": "srt-tools",
    "jack_lsp": "jack-example-tools",
    "nvidia-smi": "the NVIDIA driver",
    "journalctl": "systemd",
    "dmesg": "util-linux",
}

LEVELS = {
    "hardware": ("pci", "usb"),
    "kernel": ("system", "gpu", "kernel_messages"),
    "media": ("audio", "video", "acceleration", "network"),
    "application": ("ffmpeg", "gstreamer", "vlc", "libraries", "streaming"),
}


def finding(sev, area, evidence, hypothesis, commands, privileged=False):
    return {
        "severity": sev,
        "area": area,
        "evidence": evidence,
        "hypothesis": hypothesis,
        "commands": commands,
        "needs_root": privileged,
    }


# BOOK:rules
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
# BOOK:end
        elif u["class"] == "video" and u["speed_mbps"] in ("12", "480"):
            add(
                "info",
                "bandwidth",
                f"camera {u['name']} is connected at {u['speed_mbps']} Mbit/s",
                "raw formats are limited in size and rate; HD needs a compressed format",
                ["lsusb -t", "v4l2-ctl --list-formats-ext"],
            )
    nodes = [
        ("render node", g["node"], g["accessible"]) for g in d.get("gpu", {}).get("gpus", [])
    ]
    nodes += [
        ("video node", v["node"], v["accessible"]) for v in d.get("video", {}).get("v4l2", [])
    ]
    for kind, n, ok in nodes:
        if not ok:
            add(
                "error",
                "permission",
                f"{kind} {n} is not accessible for this user",
                "user not in the render or video group, or no active seat (ACL)",
                [f"getfacl {n}", "id"],
            )
    a = d.get("audio")
    if a:
        if not a["cards"]:
            add(
                "warning",
                "audio",
                "no ALSA card",
                "no audio hardware, or driver not bound",
                ["cat /proc/asound/cards", "journalctl -k -b -g 'snd|sof|hda'"],
                privileged=True,
            )
        elif not a["server"] and not a["pipewire_nodes"]:
            add(
                "warning",
                "audio",
                "ALSA cards exist but no sound server answers",
                "PipeWire is not running in this session, or the report runs in another session",
                ["systemctl --user status pipewire wireplumber pipewire-pulse"],
            )
        caps = [c for c in a["cards"] if c["capture"]]
        srcs = [n for n in a["pipewire_nodes"] if n["class"] == "Audio/Source"]
        if caps and not srcs and "PipeWire" in a["server"]:
            add(
                "warning",
                "audio",
                "ALSA has capture devices, PipeWire shows no Audio/Source node",
                "card profile without input, or UCM configuration missing",
                ["pactl list cards", "wpctl status"],
            )
    for v in d.get("acceleration", {}).get("vaapi", []):
        if v["state"] == "failed":
            add(
                "warning",
                "acceleration",
                f"VA-API does not initialize on {v['node']}",
                "media driver missing, wrong LIBVA_DRIVER_NAME, or GPU without VA-API driver",
                [f"vainfo --display drm --device {v['node']}"],
            )
        elif v["decode"] and not v["encode"]:
            add(
                "info",
                "acceleration",
                f"{v['node']} decodes but does not encode",
                "limitation of the hardware or of a driver built without encoders",
                ["vainfo"],
            )
    for t in d.get("acceleration", {}).get("tests", []):
        if t["status"] == "failed":
            add(
                "info",
                "acceleration",
                f"{t['api']} {t['codec']} encode failed on {t['device']}: {t['reason']}",
                "codec absent from this GPU, or driver and library versions do not match",
                [],
            )
    ff, gst = d.get("ffmpeg"), d.get("gstreamer")
    if ff is not None and ff and not ff.get("hw_encoders"):
        add(
            "info",
            "framework",
            "this FFmpeg build has no hardware encoder",
            "minimal build",
            ["ffmpeg -buildconf"],
        )
    if gst and gst.get("missing_common"):
        add(
            "info",
            "framework",
            "GStreamer elements not found: " + ", ".join(gst["missing_common"]),
            "plug-in package not installed, or plug-in blocked in the registry",
            ["gst-inspect-1.0 -b"],
        )
    net = d.get("network")
    if net:
        if (net["udp"].get("RcvbufErrors") or 0) > config["rcvbuf_errors"]:
            add(
                "warning",
                "network",
                f"{net['udp']['RcvbufErrors']} UDP datagrams dropped: receive buffer full",
                "a receiver reads too slowly, or its socket buffer is too small",
                ["nstat -az UdpRcvbufErrors"],
            )
        if 0 < net["rmem_max"] < config["rmem_max"]:
            add(
                "info",
                "bottleneck",
                f"net.core.rmem_max is {net['rmem_max']} bytes",
                "too small for RTP or SRT video above about 20 Mbit/s",
                ["sysctl net.core.rmem_max"],
            )
    s = d.get("system")
    if s and s["available_mib"] and s["available_mib"] < config["low_memory_mib"]:
        add(
            "warning",
            "bottleneck",
            f"only {s['available_mib']} MiB of memory available",
            "swapping makes frames late",
            ["free -m", "vmstat 1 5"],
        )
    for ln in d.get("kernel_messages", []):
        if "firmware" in ln.lower() and ("fail" in ln.lower() or "error" in ln.lower()):
            add(
                "error",
                "firmware",
                ln[:160],
                "firmware package missing or wrong version",
                ["journalctl -k -b -g firmware"],
                privileged=True,
            )
    denied = sorted({" ".join(c["argv"][:3]) for c in log if c["status"] == "denied"})
    for c in denied:
        add(
            "info",
            "permission",
            f"'{c}' was refused",
            "this information needs more privileges",
            [f"sudo {c}"],
            privileged=True,
        )
    out = list({f["evidence"]: f for f in out}.values())  # one finding for each distinct fact
    order = {"error": 0, "warning": 1, "info": 2}
    return sorted(out, key=lambda f: order[f["severity"]])




def missing(log):
    out = {}
    for c in log:
        if c["status"] == "missing":
            out[c["argv"][0]] = PACKAGES.get(c["argv"][0], "?")
    return [{"command": k, "package": v} for k, v in sorted(out.items())]


# BOOK:compat
def codec_matrix(d):
    """One row per device, API, codec: what is exposed by the driver, and what was tested."""
    import re

    fam = lambda p: re.match(r"(MPEG2|H264|HEVC|VP8|VP9|AV1|JPEG|VC1|VVC)", p)
    rows = {}
    for v in d.get("acceleration", {}).get("vaapi", []):
        for op in ("decode", "encode"):
            for p in v[op]:
                if fam(p):
                    c = fam(p)[1].lower()
                    rows.setdefault((v["node"], "VA-API", c), {"decode": "-", "encode": "-"})[
                        op
                    ] = "exposed"
    for t in d.get("acceleration", {}).get("tests", []):
        if t["status"] == "tested":
            rows.setdefault((t["device"], t["api"], t["codec"]), {"decode": "-", "encode": "-"})[
                t["operation"]
            ] = "tested"
    return [{"device": k[0], "api": k[1], "codec": k[2], **v} for k, v in sorted(rows.items())]
# BOOK:end


def build_report(d, log, mode, config, version, keep_log=False):
    lost = [c for c in log if c["status"] not in ("ok", "missing", "disabled", "unsupported")]
    rep = {
        "tool": "mmdiag",
        "version": version,
        "mode": mode,
        "anonymized": False,
        "levels": {lv: [k for k in keys if d.get(k)] for lv, keys in LEVELS.items()},
        "findings": analyze(d, log, config),
        "missing_commands": missing(log),
        "codec_matrix": codec_matrix(d),
        "data": d,
        "command_problems": [
            {"argv": c["argv"], "status": c["status"], "error": c.get("error", "")[:200]}
            for c in lost
        ],
    }
    if keep_log:
        rep["command_log"] = log
    return rep
