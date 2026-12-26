#!/usr/bin/env python3
"""Codec capability matrix of this machine, with five separate levels of evidence.

  theory       the hardware generation is documented as capable (small built-in table, "?" if unknown)
  driver       the driver announces the profile through its API (libva, NVDEC/NVENC, Vulkan)
  library      libavcodec was built with the decoder or encoder
  application  GStreamer offers an element for it on this machine
  tested       a real stream went through the engine and the pictures were compared

    capdetect.py                                 Markdown on standard output
    capdetect.py -o DIR                          DIR/matrix.md, matrix.json, matrix.csv
    capdetect.py --no-test                       the first four levels only (fast)
    capdetect.py --ffmpeg ffmpeg9 --api vulkan

No root, no camera, no network: the test pictures are synthetic.
"""
import argparse
import csv
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HELPERS = Path(__file__).resolve().parents[2] / "examples" / "gpu-detection"
YES, NO, UNKNOWN = "yes", "no", "?"

# key: codec, profile, bits, VA profile, libavcodec name, software encoder, container
CODECS = [
    ("MPEG-2", "Main", 8, "MPEG2Main", "mpeg2", "mpeg2video -q:v 2", "mkv"),
    ("H.264", "High", 8, "H264High", "h264", "libx264 -preset veryfast -crf 18", "mkv"),
    ("H.264", "High 10", 10, "H264High10", "h264", "libx264 -preset veryfast -crf 18", "mkv"),
    ("HEVC", "Main", 8, "HEVCMain", "hevc", "libx265 -preset ultrafast -x265-params log-level=error", "mkv"),
    ("HEVC", "Main 10", 10, "HEVCMain10", "hevc",
     "libx265 -preset ultrafast -x265-params log-level=error", "mkv"),
    ("VP8", "0", 8, "VP8Version0_3", "vp8", "libvpx -deadline realtime -cpu-used 8 -b:v 2M", "mkv"),
    ("VP9", "0", 8, "VP9Profile0", "vp9", "libvpx-vp9 -deadline realtime -cpu-used 8 -b:v 2M", "mkv"),
    ("VP9", "2", 10, "VP9Profile2", "vp9", "libvpx-vp9 -deadline realtime -cpu-used 8 -b:v 2M", "mkv"),
    ("AV1", "Main", 8, "AV1Profile0", "av1", "libsvtav1 -preset 12 -crf 30", "mkv"),
    ("AV1", "Main 10", 10, "AV1Profile0", "av1", "libsvtav1 -preset 12 -crf 30", "mkv"),
    ("JPEG", "Baseline", 8, "JPEGBaseline", "mjpeg", "mjpeg -q:v 2", "mkv"),
]
GST_NAME = {"mpeg2": "mpeg2", "h264": "h264", "hevc": "h265", "vp8": "vp8", "vp9": "vp9", "av1": "av1",
            "mjpeg": "jpeg"}

# What the vendor documents for a generation. The PCI device ID prefix selects it.
# (decode set, encode set); a missing generation gives "?", never a guess.
THEORY = [
    ("8086", r"a7|46|9a|4c", "Intel Gen12 (Xe-LP)",
     "MPEG-2:8 H.264:8 HEVC:8 HEVC:10 VP8:8 VP9:8 VP9:10 AV1:8 AV1:10 JPEG:8",
     "MPEG-2:8 H.264:8 HEVC:8 HEVC:10 VP9:8 VP9:10 JPEG:8"),
    ("8086", r"56|e2|64|7d", "Intel Xe-HPG and later",
     "MPEG-2:8 H.264:8 HEVC:8 HEVC:10 VP9:8 VP9:10 AV1:8 AV1:10 JPEG:8",
     "H.264:8 HEVC:8 HEVC:10 VP9:8 VP9:10 AV1:8 AV1:10 JPEG:8"),
    ("10de", r"22|24|25", "NVIDIA Ampere",
     "MPEG-2:8 H.264:8 HEVC:8 HEVC:10 VP8:8 VP9:8 VP9:10 AV1:8 AV1:10 JPEG:8",
     "H.264:8 HEVC:8 HEVC:10"),
    ("10de", r"26|27|28", "NVIDIA Ada",
     "MPEG-2:8 H.264:8 HEVC:8 HEVC:10 VP8:8 VP9:8 VP9:10 AV1:8 AV1:10 JPEG:8",
     "H.264:8 HEVC:8 HEVC:10 AV1:8 AV1:10"),
]


def run(cmd, timeout=60, env=None):
    """Run a program given as a list. Never a shell. Returns (exit status, stdout, stderr)."""
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, errors="replace",
                           env={**os.environ, "LC_ALL": "C", **(env or {})}, stdin=subprocess.DEVNULL)
        return p.returncode, p.stdout, p.stderr
    except FileNotFoundError:
        return 127, "", f"{cmd[0]}: not installed"
    except subprocess.TimeoutExpired:
        return 124, "", "timeout"


# -- devices -------------------------------------------------------------------------------------
def gpus(sysfs=Path("/sys/class/drm")):
    out = []
    for r in sorted(sysfs.glob("renderD*")):
        dev = r / "device"
        try:
            ven, did = ((dev / f).read_text().strip()[2:] for f in ("vendor", "device"))
        except OSError:
            continue                                    # a platform device: no PCI identity
        drv = os.path.basename(os.path.realpath(dev / "driver"))
        slot = os.path.basename(os.path.realpath(dev))
        rc, txt, _ = run(["lspci", "-s", slot])
        name = re.sub(r"^\S+ [^:]+: ", "", txt.strip()) or f"{ven}:{did}"
        name = re.sub(r"^(Intel) Corporation |^(NVIDIA) Corporation ", lambda m: f"{m[1] or m[2]} ", name)
        name = re.sub(r" \(rev \w+\)$", "", name)
        out.append({"node": f"/dev/dri/{r.name}", "pci": f"{ven}:{did}", "vendor": ven, "device": did,
                    "driver": drv, "name": name, "kernel": platform.release()})
    return out


def theory(gpu, codec, bits, direction):
    for ven, rx, _, dec, enc in THEORY:
        if gpu["vendor"] == ven and re.match(rx, gpu["device"]):
            return YES if f"{codec}:{bits}" in (dec if direction == "decode" else enc).split() else NO
    return UNKNOWN


# -- driver level --------------------------------------------------------------------------------
def parse_va_enum(text):
    """va_enum output -> {(profile, 'decode'|'encode'): (max size, formats)}"""
    caps, prof = {}, None
    for ln in text.splitlines():
        if re.fullmatch(r"\w+", ln):
            prof = ln
        m = re.match(r"  (VLD|EncSlice|EncSliceLP|EncPicture) +(?:max (\d+x\d+))?([^|]*)", ln)
        if m and prof:
            key = (prof, "decode" if m[1] == "VLD" else "encode")
            old = caps.get(key, ("", set()))
            caps[key] = (m[2] or old[0], old[1] | set(m[3].split()))
    return caps


def parse_nvcaps(text):
    caps = {}
    for ln in text.splitlines():
        m = re.match(r"  decode (\S+) +(\d+)-bit (4:\S+) +\S+ to (\d+x\d+)", ln)
        if m and m[3] == "4:2:0":
            caps[m[1], int(m[2]), "decode"] = m[4]
        m = re.match(r"  encode (\S+) +max (\d+x\d+), .*10-bit (\d)", ln)
        if m:
            caps[m[1], 8, "encode"] = m[2]
            if m[3] == "1":
                caps[m[1], 10, "encode"] = m[2]
    return caps


def parse_vk_video(text):
    """vk_video output -> {device name: {(codec, direction)}}"""
    caps, dev = {}, None
    for ln in text.splitlines():
        if ln and not ln.startswith(" "):
            dev = caps.setdefault(ln, set())
        for d, c in re.findall(r", (decode|encode) (H\.264|HEVC|AV1)", ln):
            dev.add((c, d))
    return caps


class Helpers:
    """Compile the small C programs of examples/gpu-detection into a temporary directory."""
    LIBS = {"va_enum": ["libva", "libva-drm"], "nvcaps": ["ffnvcodec"], "vk_video": ["vulkan"]}

    def __init__(self, tmp):
        self.tmp, self.notes = Path(tmp), []

    def output(self, name, *args, env=None):
        exe = self.tmp / name
        if not exe.is_file():
            cc = shutil.which("cc") or shutil.which("gcc")
            rc, flags, err = run(["pkg-config", "--cflags", "--libs", *self.LIBS[name]])
            if not cc or rc:
                self.notes.append(f"{name}: not compiled ({err.strip() or 'no C compiler'}): driver level unknown")
                return None
            rc, _, err = run([cc, "-O1", str(HELPERS / f"{name}.c"), "-o", str(exe), *flags.split(), "-ldl"])
            if rc:
                self.notes.append(f"{name}: compilation failed: {err.strip()[:200]}")
                return None
        rc, out, err = run([str(exe), *args], env=env)
        if rc:
            self.notes.append(f"{name} {' '.join(args)}: {(err or out).strip().splitlines()[-1:]}")
        return out


# -- real tests ----------------------------------------------------------------------------------
W, H, N = 640, 360, 30


# BOOK:psnr
def psnr(ref, got, bits):
    """Average PSNR of two raw 4:2:0 files. Uses numpy when present."""
    a, b = Path(ref).read_bytes(), Path(got).read_bytes()
    if not a or len(a) != len(b):
        return -1.0
    if a == b:
        return float("inf")
    import numpy as np
    t = np.uint8 if bits == 8 else np.uint16
    e = np.mean((np.frombuffer(a, t).astype(np.float64) - np.frombuffer(b, t)) ** 2)
    return float(10 * np.log10((2 ** bits - 1) ** 2 / e))
# BOOK:end


class Tester:
    def __init__(self, ffmpeg, tmp):
        self.ff, self.tmp, self.raw = ffmpeg, Path(tmp), {}
        self.env = {"VK_ICD_FILENAMES": str(self.tmp / "nv.json")}
        (self.tmp / "nv.json").write_text(json.dumps({"file_format_version": "1.0.0", "ICD": {
            "library_path": "libEGL_nvidia.so.0", "api_version": "1.4"}}))

    def ffmpeg(self, *args, env=None):
        rc, _, err = run([self.ff, "-hide_banner", "-nostdin", "-v", "error", "-y", *map(str, args)], env=env)
        lines = [ln for ln in err.splitlines() if "libva info" not in ln]
        why = next((ln for ln in lines if re.search(r"not supp|required|No |[Ii]nvalid|fail|Cannot|cannot", ln)),
                   lines[0] if lines else "")
        return rc == 0, re.sub(r"^\[[^]]*\] *", "", re.sub(r" @ 0x\w+", "", why))[:160]

    def source(self, bits):
        """Raw pictures: moving pattern with light noise."""
        fmt = "yuv420p" if bits == 8 else "yuv420p10le"
        f = self.tmp / f"src{bits}.yuv"
        if not f.is_file():
            self.ffmpeg("-f", "lavfi", "-i", f"testsrc2=s={W}x{H}:r=30,noise=alls=6:allf=t,format={fmt}",
                        "-frames:v", N, "-f", "rawvideo", f)
        return f, ["-f", "rawvideo", "-pix_fmt", fmt, "-s", f"{W}x{H}", "-r", 30, "-i", f], fmt

    def device(self, api, gpu):
        node = gpu["node"]
        return {"vaapi": (["-init_hw_device", f"vaapi=d:{node}"], "vaapi", {}),
                "qsv": (["-init_hw_device", f"qsv=d,child_device={node}"], "qsv", {}),
                "nvidia": (["-init_hw_device", "cuda=d"], "cuda", {}),
                "vulkan": (["-init_hw_device", "vulkan=d"], "vulkan",
                           self.env if gpu["vendor"] == "10de" else {})}[api]

    def encode(self, api, gpu, codec):
        name, _, bits, _, av, _, ext = codec
        enc = {"vaapi": f"{av}_vaapi", "qsv": f"{av}_qsv", "nvidia": f"{av}_nvenc", "vulkan": f"{av}_vulkan"}[api]
        src, inp, fmt = self.source(bits)
        init, _, env = self.device(api, gpu)
        out = self.tmp / f"enc.{ext}"
        out.unlink(missing_ok=True)
        ok, why = self.ffmpeg(*init, "-filter_hw_device", "d", *inp, "-vf",
                              f"format={'nv12' if bits == 8 else 'p010le'},hwupload", "-c:v", enc,
                              *(["-global_quality", 80] if av == "mjpeg" else ["-b:v", "6M"]), out, env=env)
        if not ok:
            return NO, why
        dec = self.tmp / "dec.yuv"
        ok, why = self.ffmpeg("-i", out, "-pix_fmt", fmt, "-fps_mode", "passthrough", "-f", "rawvideo", dec)
        q = psnr(src, dec, bits) if ok else -1
        rc, prof, _ = run([self.ff.replace("ffmpeg", "ffprobe"), "-v", "error", "-show_entries",
                           "stream=pix_fmt", "-of", "csv=p=0", str(out)])
        deep = prof.strip().endswith("10le") == (bits == 10)
        if not deep:
            return NO, f"the output is {prof.strip()}, not {bits} bits"
        return (YES if q > 28 else NO), f"PSNR {q:.1f} dB" if q >= 0 else f"output not decodable: {why}"

    def decode(self, api, gpu, codec):
        name, _, bits, _, av, sw, ext = codec
        init, hw, env = self.device(api, gpu)
        f, ref, got = (self.tmp / x for x in (f"{av}{bits}.{ext}", f"{av}{bits}.ref", "got.yuv"))
        _, inp, fmt = self.source(bits)
        if not ref.is_file():
            ok, why = self.ffmpeg(*inp, "-pix_fmt", "yuvj420p" if av == "mjpeg" else fmt, "-c:v", *sw.split(), f,
                                  env={"SVT_LOG": "1"})
            if not ok:
                return UNKNOWN, f"cannot prepare the stream: {why}"
            self.ffmpeg("-i", f, "-pix_fmt", fmt if av != "mjpeg" else "yuvj420p", "-fps_mode", "passthrough",
                        "-f", "rawvideo", ref)
        got.unlink(missing_ok=True)
        # hwaccel_output_format keeps the frames in the GPU; hwdownload then fails if the decoder
        # silently fell back to software. That is the proof that the engine was used.
        cv = ["-c:v", f"{av}_qsv"] if api == "qsv" else []
        ok, why = self.ffmpeg(*init, "-hwaccel", hw, "-hwaccel_device", "d", "-hwaccel_output_format", hw, *cv,
                              "-i", f, "-vf", f"hwdownload,format={'nv12' if bits == 8 else 'p010le'},"
                              f"format={fmt}", "-fps_mode", "passthrough", "-f", "rawvideo", got, env=env)
        if not ok:
            return NO, why
        q = psnr(ref, got, bits)
        return (YES if q > 38 else NO), "bit-exact" if q == float("inf") else f"PSNR {q:.1f} dB"


# -- matrix --------------------------------------------------------------------------------------
def collect(args):
    notes, rows = [], []
    with tempfile.TemporaryDirectory(prefix="capdetect-") as tmp:
        hlp, tst = Helpers(tmp), Tester(args.ffmpeg, tmp)
        _, encs, _ = run([args.ffmpeg, "-hide_banner", "-encoders"])
        _, decs, _ = run([args.ffmpeg, "-hide_banner", "-decoders"])
        _, hwa, _ = run([args.ffmpeg, "-hide_banner", "-hwaccels"])
        _, gst, _ = run(["gst-inspect-1.0"])
        encs, decs = (set(re.findall(r"^ V\S+ (\S+)", t, re.M)) for t in (encs, decs))
        hwa, gst = set(hwa.split()), set(re.findall(r"^\S+: +(\S+):", gst, re.M))
        found = gpus()
        if not found:
            notes.append("no render node in /sys/class/drm: no GPU, or a container without devices")
        for gpu in found:
            apis = {"8086": ["vaapi", "qsv", "vulkan"], "10de": ["nvidia", "vulkan"]}.get(
                gpu["vendor"], ["vaapi", "vulkan"])
            if not os.access(gpu["node"], os.R_OK | os.W_OK):
                notes.append(f"{gpu['node']}: permission denied: add the user to the group of the node")
                continue
            for api in [a for a in apis if a in args.api]:
                rows += matrix_of(gpu, api, hlp, tst, encs, decs, hwa, gst, not args.no_test)
        notes += hlp.notes
        rc, ver, _ = run([args.ffmpeg, "-version"])
        return {"schema": 1, "ffmpeg": ver.split("\n")[0].split(" Copyright")[0], "tested": not args.no_test,
                "gpus": found, "rows": rows, "notes": notes}


def matrix_of(gpu, api, hlp, tst, encs, decs, hwa, gst, test):
    rows = []
    if api in ("vaapi", "qsv"):
        txt = hlp.output("va_enum", gpu["node"])
        va = parse_va_enum(txt) if txt else None
        if txt:
            gpu["user_driver"] = txt.splitlines()[0].split(", ", 1)[-1]
    elif api == "nvidia":
        txt = hlp.output("nvcaps")
        nv = parse_nvcaps(txt) if txt else None
        rc, v, _ = run(["nvidia-smi", "--query-gpu=driver_version", "--format=csv,noheader"])
        gpu["user_driver"] = f"NVIDIA {v.strip()}"
    else:
        txt = hlp.output("vk_video", env=tst.env if gpu["vendor"] == "10de" else None)
        vk = next((c for d, c in parse_vk_video(txt or "").items() if "llvmpipe" not in d), set()) if txt else None
    for c in CODECS:
        name, prof, bits, vap, av, _, _ = c
        for direction in ("decode", "encode"):
            size = ""
            if api in ("vaapi", "qsv"):
                hit = va and va.get((vap, direction))
                if hit and bits == 10 and hit[1] and "420/10" not in hit[1]:
                    hit = None
                drv, size = (UNKNOWN if va is None else YES if hit else NO), hit[0] if hit else ""
            elif api == "nvidia":
                size = (nv or {}).get((name, bits, direction), "")
                drv = UNKNOWN if nv is None else YES if size else NO
            else:
                # a queue family announces the codec, not the profile: 10 bits stay unknown
                drv = UNKNOWN if vk is None else NO if (name, direction) not in vk else YES if bits == 8 else UNKNOWN
            if direction == "encode":
                suffix = {"nvidia": "nvenc"}.get(api, api)
                lib = f"{av}_{suffix}" in encs
                el = {"vaapi": [f"va{GST_NAME[av]}enc", f"va{GST_NAME[av]}lpenc"], "qsv": [f"qsv{GST_NAME[av]}enc"],
                      "nvidia": [f"nv{GST_NAME[av]}enc"], "vulkan": [f"vulkan{GST_NAME[av]}enc"]}[api]
            else:
                lib = f"{av}_qsv" in decs if api == "qsv" else {"nvidia": "cuda"}.get(api, api) in hwa
                g = GST_NAME[av]
                el = [f"{ {'vaapi': 'va', 'qsv': 'qsv', 'nvidia': 'nv', 'vulkan': 'vulkan'}[api]}{g}dec"]
                if api == "nvidia" and g == "mpeg2":
                    el = ["nvmpeg2videodec"]
            row = {"device": gpu["name"], "node": gpu["node"], "api": api, "codec": name, "profile": prof,
                   "bits": bits, "direction": direction, "max_size": size,
                   "theory": theory(gpu, name, bits, direction), "driver": drv, "library": YES if lib else NO,
                   "application": YES if gst & set(el) else NO, "tested": "-", "detail": ""}
            if row["theory"] == NO and drv == NO and not lib:
                continue                                 # nobody claims it: no line
            if test and lib:
                row["tested"], row["detail"] = getattr(tst, direction)(api, gpu, c)
            elif test:
                row["tested"], row["detail"] = NO, "not in this build of FFmpeg"
            rows.append(row)
    return rows


COLS = ["api", "codec", "profile", "bits", "direction", "max_size", "theory", "driver", "library",
        "application", "tested", "detail"]


def markdown(rep):
    out = [f"FFmpeg: {rep['ffmpeg']}", ""]
    for g in rep["gpus"]:
        out += [f"## {g['name']}", "", f"PCI {g['pci']}, kernel driver `{g['driver']}` ({g['kernel']}), "
                f"user-space driver: {g.get('user_driver', 'none')}", "",
                "| " + " | ".join(c.replace("_", " ") for c in COLS) + " |", "|---" * len(COLS) + "|"]
        out += ["| " + " | ".join(str(r[c]).replace("|", "/") for c in COLS) + " |"
                for r in rep["rows"] if r["node"] == g["node"]]
        out.append("")
    out += [f"- {n}" for n in rep["notes"]]
    return "\n".join(out) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", type=Path, help="directory for matrix.md, matrix.json, matrix.csv")
    ap.add_argument("--no-test", action="store_true", help="do not run the engines")
    ap.add_argument("--ffmpeg", default="ffmpeg", help="FFmpeg program to use")
    ap.add_argument("--api", nargs="+", default=["vaapi", "qsv", "nvidia", "vulkan"],
                    choices=["vaapi", "qsv", "nvidia", "vulkan"])
    a = ap.parse_args(argv)
    rep = collect(a)
    if not a.output:
        print(markdown(rep), end="")
        return 0
    a.output.mkdir(parents=True, exist_ok=True)
    (a.output / "matrix.md").write_text(markdown(rep))
    (a.output / "matrix.json").write_text(json.dumps(rep, indent=1) + "\n")
    with open(a.output / "matrix.csv", "w", newline="") as f:
        w = csv.DictWriter(f, ["device", "node", *COLS])
        w.writeheader()
        w.writerows(rep["rows"])
    n = sum(r["tested"] == YES for r in rep["rows"])
    print(f"{len(rep['rows'])} rows, {n} features tested with success; results in {a.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
