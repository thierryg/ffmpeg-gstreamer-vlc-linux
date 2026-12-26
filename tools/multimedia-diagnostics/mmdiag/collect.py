"""Collectors. Each function receives a Runner and options, and returns {section: data}.

Ordinary discovery uses sysfs, procfs and the listing commands of each subsystem. Cameras are
not opened, sound is not recorded. query_cameras=True allows an open() of the video nodes to read
the formats: the camera does not stream, but some cameras switch their light on.
"""

import grp
import json
import os
import platform
import re
from pathlib import Path

from .runner import link_name, read

SYS = Path("/sys")


def render_nodes():
    return sorted(Path("/dev/dri").glob("renderD*")) if Path("/dev/dri").is_dir() else []


def groups():
    out = set()
    for g in os.getgroups():
        try:
            out.add(grp.getgrgid(g).gr_name)
        except KeyError:
            out.add(str(g))
    return sorted(out)


def system(r, o):
    osr = dict(re.findall(r'^(\w+)="?([^"\n]*)', read("/etc/os-release"), re.M))
    cpu = read("/proc/cpuinfo")
    flags = set((re.search(r"^(?:flags|Features)\s*:\s*(.*)$", cpu, re.M) or [0, ""])[1].split())
    simd = [
        f
        for f in (
            "sse2",
            "ssse3",
            "sse4_1",
            "sse4_2",
            "avx",
            "avx2",
            "avx512f",
            "avx512bw",
            "avx_vnni",
            "neon",
            "asimd",
            "sve",
            "sve2",
        )
        if f in flags
    ]
    mem = dict(re.findall(r"^(\w+):\s+(\d+)", read("/proc/meminfo"), re.M))
    return {
        "system": {
            "distribution": osr.get("PRETTY_NAME", ""),
            "kernel": platform.release(),
            "architecture": platform.machine(),
            "hostname": platform.node(),
            "session": os.environ.get("XDG_SESSION_TYPE", ""),
            "cpu": (re.search(r"^model name\s*:\s*(.*)$", cpu, re.M) or [0, ""])[1],
            "cpus": os.cpu_count(),
            "simd": simd,
            "ram_mib": int(mem.get("MemTotal", 0)) // 1024,
            "available_mib": int(mem.get("MemAvailable", 0)) // 1024,
            "groups": groups(),
        }
    }


# BOOK:pci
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
# BOOK:end


def gpu(r, o):
    gpus = []
    for n in render_nodes():
        dev = SYS / "class/drm" / n.name / "device"
        gpus.append(
            {
                "node": str(n),
                "driver": link_name(dev / "driver"),
                "id": f"{read(dev / 'vendor')[2:]}:{read(dev / 'device')[2:]}",
                "pci": os.path.basename(os.path.realpath(dev)),
                "accessible": os.access(n, os.R_OK | os.W_OK),
            }
        )
    con = [
        {
            "connector": c.name,
            "status": read(c / "status"),
            "mode": read(c / "modes").split("\n")[0],
        }
        for c in sorted((SYS / "class/drm").glob("card*-*"))
    ]
    out = {"gpus": gpus, "connectors": con}
    smi = r.run(
        "nvidia-smi", "--query-gpu=name,driver_version,memory.total,uuid", "--format=csv,noheader"
    )
    out["nvidia"] = [
        dict(zip(("name", "driver", "memory", "uuid"), (x.strip() for x in ln.split(","))))
        for ln in smi.splitlines()
        if ln.count(",") == 3
    ]
    vk = r.run("vulkaninfo", "--summary")
    out["vulkan"] = [
        {"name": a.strip(), "driver": b.strip()}
        for a, b in zip(
            re.findall(r"deviceName\s*=\s*(.*)", vk), re.findall(r"driverName\s*=\s*(.*)", vk)
        )
    ]
    out["opencl"] = [
        ln.strip(" `-|+") for ln in r.run("clinfo", "-l").splitlines() if "Device" in ln
    ]
    return {"gpu": out}


def audio(r, o):
    cards = []
    for c in sorted((SYS / "class/sound").glob("card*")):
        pcms = sorted(p.name for p in c.glob("pcmC*"))
        cards.append(
            {
                "card": int(c.name[4:]),
                "id": read(c / "id"),
                "driver": link_name(c / "device/driver"),
                "playback": [p for p in pcms if p.endswith("p")],
                "capture": [p for p in pcms if p.endswith("c")],
            }
        )
    lst = {k: re.findall(r"^(card \d+: .*)$", r.run(k, "-l"), re.M) for k in ("aplay", "arecord")}
    states = [read(p) for p in Path("/proc/asound").glob("card*/pcm*/sub*/status")]
    nodes = []
    try:
        for x in json.loads(r.run("pw-dump") or "[]"):
            info = x.get("info") or {}
            p = info.get("props") or {}
            if x.get("type", "").endswith("Node") and "media.class" in p:
                nodes.append(
                    {
                        "id": x["id"],
                        "class": p["media.class"],
                        "name": p.get("node.name", ""),
                        "description": p.get("node.description", ""),
                        "state": info.get("state", ""),
                        "api": p.get("device.api", ""),
                    }
                )
    except ValueError:
        pass
    m = re.search(r"^Server Name: (.*)$", r.run("pactl", "info"), re.M)
    pulse = {
        k: [
            ln.split("\t")[1]
            for ln in r.run("pactl", "list", "short", k).splitlines()
            if "\t" in ln
        ]
        for k in ("sources", "sinks")
    }
    jack = r.run("jack_lsp").splitlines() if "jack" in o.get("extra", ()) else []
    return {
        "audio": {
            "cards": cards,
            "alsa": lst,
            "running_streams": sum("RUNNING" in s for s in states),
            "server": m[1] if m else "",
            "pipewire_nodes": nodes,
            "pulse": pulse,
            "jack_ports": [j for j in jack if ":" in j],
        }
    }


def video(r, o):
    devs = []
    for v in sorted((SYS / "class/video4linux").glob("*")):
        d = {
            "node": f"/dev/{v.name}",
            "name": read(v / "name"),
            "driver": link_name(v / "device/driver"),
            "index": read(v / "index"),
            "accessible": os.access(f"/dev/{v.name}", os.R_OK | os.W_OK),
        }
        if o.get("query_cameras") and v.name.startswith("video"):
            t = r.run("v4l2-ctl", "-d", d["node"], "--list-formats-ext")
            d["formats"] = [
                {"fourcc": p[:4].rstrip("'"), "sizes": p.count("Size:")}
                for p in re.split(r"\]: '", t)[1:]
            ]
        devs.append(d)
    media = [
        {
            "node": f"/dev/{m.name}",
            "model": read(m / "model"),
            "driver": link_name(os.path.realpath(m) + "/../driver"),
        }
        for m in sorted((SYS / "bus/media/devices").glob("media*"))
    ]
    cams = re.findall(r"^\d+: (.*)$", r.run("cam", "-l"), re.M) if o.get("query_cameras") else []
    return {"video": {"v4l2": devs, "media_controllers": media, "libcamera": cams}}


def network(r, o):
    out = []
    for n in sorted((SYS / "class/net").glob("*")):
        out.append(
            {
                "name": n.name,
                "state": read(n / "operstate"),
                "mtu": read(n / "mtu"),
                "speed_mbps": read(n / "speed"),
                "mac": read(n / "address"),
                "rx_dropped": int(read(n / "statistics/rx_dropped", "0") or 0),
                "rx_errors": int(read(n / "statistics/rx_errors", "0") or 0),
            }
        )
    u = [ln.split()[1:] for ln in read("/proc/net/snmp").splitlines() if ln.startswith("Udp:")]
    stat = dict(zip(u[0], map(int, u[1]))) if len(u) > 1 else {}
    return {
        "network": {
            "interfaces": out,
            "udp": {k: stat.get(k) for k in ("InErrors", "RcvbufErrors")},
            "rmem_max": int(read("/proc/sys/net/core/rmem_max", "0") or 0),
        }
    }


HW = r"(vaapi|nvenc|nvdec|cuvid|qsv|v4l2m2m|vulkan|amf|vdpau|rkmpp)"
GST_HW = r"^(?:va|vaapi|nvcodec|qsv|vulkan|amfcodec|v4l2codecs|video4linux2):\s+(\w*(?:enc|dec|postproc)\w*):"


def frameworks(r, o):
    ff, gst, vlc = {}, {}, {}
    v = r.run("ffmpeg", "-hide_banner", "-version")
    if v:
        ff = {
            "version": v.split()[2],
            "hwaccels": r.run("ffmpeg", "-hide_banner", "-hwaccels")
            .split("methods:")[-1]
            .split(),
        }
        for k in ("encoders", "decoders"):
            names = re.findall(
                r"^ [VAS][.FSXBD]{5} (\w\S*)", r.run("ffmpeg", "-hide_banner", f"-{k}"), re.M
            )
            ff[k] = len(names)
            ff[f"hw_{k}"] = [n for n in names if re.search(HW, n)]
        ff["filters"] = len(re.findall(r"->", r.run("ffmpeg", "-hide_banner", "-filters")))
    out = r.run("gst-inspect-1.0", timeout=60)
    if out:
        m = re.search(r"Total count: (\d+) plugins.*?(\d+) features", out)
        have = set(re.findall(r"^[\w.-]+:\s+(\w+):", out, re.M))
        gst = {
            "version": (
                re.search(r"version (\S+)", r.run("gst-inspect-1.0", "--version")) or [0, ""]
            )[1],
            "plugins": int(m[1]) if m else 0,
            "features": int(m[2]) if m else 0,
            "hw_elements": sorted(set(re.findall(GST_HW, out, re.M))),
            "missing_common": [
                e
                for e in (
                    "x264enc",
                    "avdec_h264",
                    "opusenc",
                    "webrtcbin",
                    "srtsink",
                    "rtspsrc",
                    "v4l2src",
                    "pipewiresrc",
                    "pulsesink",
                )
                if e not in have
            ],
        }
    v = r.run("vlc", "--version", merge=True)
    if "VLC version" in v:
        mods = r.run("vlc", "--list", timeout=30, merge=True)
        vlc = {
            "version": re.search(r"VLC version (\S+)", v)[1],
            "modules": len(re.findall(r"^  \w\S* {2,}\S", mods, re.M)),
            "hw_modules": sorted(
                set(re.findall(r"^  (\S*(?:vaapi|vdpau|nvdec|drm)\S*)", mods, re.M))
            ),
        }
    return {"ffmpeg": ff, "gstreamer": gst, "vlc": vlc}


def libraries(r, o):
    out = {}
    for p in (
        "alsa",
        "libpipewire-0.3",
        "libpulse",
        "jack",
        "libcamera",
        "libdrm",
        "libva",
        "vpl",
        "vulkan",
        "libavcodec",
        "gstreamer-1.0",
        "libvlc",
        "x264",
        "x265",
        "SvtAv1Enc",
        "dav1d",
        "opus",
        "srt",
    ):
        out[p] = r.run("pkg-config", "--modversion", p).strip() or None
        if r.log[-1]["status"] == "error":  # an absent development package is not a fault
            r.log.pop()
    return {"libraries": out}


def acceleration(r, o):
    va = []
    for n in render_nodes():
        t = r.run("vainfo", "--display", "drm", "--device", str(n), merge=True)
        state = r.log[-1]["status"]
        prof = {}
        for a, b in re.findall(r"VAProfile(\S+)\s*:\s*VAEntrypoint(\S+)", t):
            if a != "None":
                prof.setdefault(a, []).append(b)
        m = re.search(r"Driver version: (.*)", t)
        va.append(
            {
                "node": str(n),
                "driver": m[1].strip() if m else None,
                "state": "initialized" if m else "unknown" if state == "missing" else "failed",
                "decode": sorted(p for p, e in prof.items() if "VLD" in e),
                "encode": sorted(
                    p for p, e in prof.items() if any(x.startswith("EncSlice") for x in e)
                ),
            }
        )
    tests = accel_tests(r, va) if o.get("test_acceleration") else []
    return {"acceleration": {"vaapi": va, "tests": tests}}


# BOOK:accel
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
# BOOK:end


def streaming(r, o):
    have = r.run("ffmpeg", "-hide_banner", "-protocols").split()
    tools = {}
    for t, arg in (
        ("srt-live-transmit", "-version"),
        ("tcpdump", "--version"),
        ("tshark", "--version"),
    ):
        r.run(t, arg)
        tools[t] = r.log[-1]["status"] != "missing"
    return {
        "streaming": {
            "protocols": [
                x
                for x in ("https", "rist", "rtmp", "rtmps", "rtp", "srt", "srtp", "tcp", "udp")
                if x in have
            ],
            "tools": tools,
        }
    }


def logs(r, o):
    """Kernel warnings about multimedia. dmesg can be restricted: the journal is the alternative."""
    t = r.run(
        "journalctl",
        "-k",
        "-b",
        "--no-pager",
        "-o",
        "short-monotonic",
        "-p",
        "warning",
        timeout=20,
    )
    if r.log[-1]["status"] != "ok" or "No entries" in t:
        t = r.run("dmesg", "--level=err,warn")
    rx = re.compile(
        r"snd|hda|audio|uvc|usb \d|i915|\bxe\b|amdgpu|nouveau|nvidia|NVRM|drm|v4l|video|"
        r"firmware|sof",
        re.I,
    )
    return {"kernel_messages": [ln for ln in t.splitlines() if rx.search(ln)][-60:]}


# BOOK:modes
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
# BOOK:end


def collect(r, mode, options):
    funcs, opt = MODES[mode]
    opt = {**opt, **{k: v for k, v in options.items() if v is not None}}
    data = {}
    for f in funcs:
        try:
            data.update(f(r, opt))
        except Exception as e:  # one broken collector must not hide the others
            r.log.append(
                {
                    "argv": [f"collector:{f.__name__}"],
                    "status": "error",
                    "rc": None,
                    "seconds": 0.0,
                    "error": repr(e),
                }
            )
    return data, opt
