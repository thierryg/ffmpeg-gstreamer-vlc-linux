#!/usr/bin/env python3
"""Reproducible benchmarks of software and hardware video processing.

    bench.py --list                         scenarios
    bench.py -o DIR                         run those that work here; results.json, .csv, .md
    bench.py --group decode encode -r 5     groups, five repetitions
    bench.py --streams 1 2 4 8 --group streams

Each scenario is an FFmpeg command. For each run the program measures the wall time, the CPU time of the
process, its memory, and the busy time of the GPU engines (DRM fdinfo of the process, or nvidia-smi).
The median of the repetitions is reported, with the spread. Input: synthetic, or --input FILE.
"""
import argparse
import csv
import json
import os
import re
import resource
import shutil
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

VA = ["-init_hw_device", "vaapi=v:{node}", "-filter_hw_device", "v"]
VAD = [*VA, "-hwaccel", "vaapi", "-hwaccel_device", "v"]
VAZ = [*VAD, "-hwaccel_output_format", "vaapi"]
QS = ["-init_hw_device", "qsv=q,child_device={node}", "-filter_hw_device", "q"]
QSZ = [*QS, "-hwaccel", "qsv", "-hwaccel_output_format", "qsv"]
NVD = ["-hwaccel", "cuda"]
NVZ = [*NVD, "-hwaccel_output_format", "cuda"]
NULL = ["-f", "null", "-"]
RATE = ["-b:v", "6M", "-maxrate", "6M", "-bufsize", "12M", "-g", "60"]

# group, name, device, options before the input, input, options after the input
SCENARIOS = [
    ("decode", "h264 CPU, all threads", "cpu", [], "h264", NULL),
    ("decode", "h264 CPU, 1 thread", "cpu", ["-threads", "1"], "h264", NULL),
    ("decode", "h264 VA-API, stays on GPU", "va", VAZ, "h264", NULL),
    ("decode", "h264 VA-API, copied back", "va", VAD, "h264", NULL),
    ("decode", "h264 QSV, stays on GPU", "va", [*QSZ, "-c:v", "h264_qsv"], "h264", NULL),
    ("decode", "h264 NVDEC, stays on GPU", "nv", NVZ, "h264", NULL),
    ("decode", "h264 NVDEC, copied back", "nv", NVD, "h264", NULL),
    ("decode", "hevc CPU, all threads", "cpu", [], "hevc", NULL),
    ("decode", "hevc VA-API, stays on GPU", "va", VAZ, "hevc", NULL),
    ("decode", "hevc NVDEC, stays on GPU", "nv", NVZ, "hevc", NULL),
    ("encode", "x264 veryfast", "cpu", [], "raw", ["-c:v", "libx264", "-preset", "veryfast", *RATE]),
    ("encode", "x264 medium", "cpu", [], "raw", ["-c:v", "libx264", "-preset", "medium", *RATE]),
    ("encode", "h264_vaapi", "va", VA, "raw", ["-vf", "format=nv12,hwupload", "-c:v", "h264_vaapi", *RATE]),
    ("encode", "h264_qsv medium", "va", QS, "raw", ["-c:v", "h264_qsv", "-preset", "medium", *RATE]),
    ("encode", "h264_nvenc p4", "nv", [], "raw", ["-c:v", "h264_nvenc", "-preset", "p4", *RATE]),
    ("encode", "x265 fast", "cpu", [], "raw",
     ["-c:v", "libx265", "-preset", "fast", "-x265-params", "log-level=error", *RATE]),
    ("encode", "hevc_vaapi", "va", VA, "raw", ["-vf", "format=nv12,hwupload", "-c:v", "hevc_vaapi", *RATE]),
    ("encode", "hevc_nvenc p4", "nv", [], "raw", ["-c:v", "hevc_nvenc", "-preset", "p4", *RATE]),
    ("encode", "SVT-AV1 preset 8", "cpu", [], "raw", ["-c:v", "libsvtav1", "-preset", "8", "-b:v", "6M"]),
    ("filter", "scale 720p CPU bicubic", "cpu", [], "raw", ["-vf", "scale=1280:720", *NULL]),
    ("filter", "scale 720p VA-API, with transfers", "va", VA, "raw",
     ["-vf", "format=nv12,hwupload,scale_vaapi=1280:720,hwdownload,format=nv12", *NULL]),
    ("filter", "scale 720p VA-API, inside GPU chain", "va", VAZ, "h264", ["-vf", "scale_vaapi=1280:720", *NULL]),
    ("filter", "scale 720p CUDA, inside GPU chain", "nv", NVZ, "h264", ["-vf", "scale_cuda=1280:720", *NULL]),
    ("transcode", "CPU only", "cpu", [], "h264", ["-c:v", "libx264", "-preset", "veryfast", *RATE]),
    ("transcode", "VA-API, frames copied twice", "va", VAD, "h264",
     ["-vf", "format=nv12,hwupload", "-c:v", "h264_vaapi", *RATE]),
    ("transcode", "VA-API, zero-copy", "va", VAZ, "h264", ["-c:v", "h264_vaapi", *RATE]),
    ("transcode", "NVIDIA, frames copied twice", "nv", NVD, "h264", ["-c:v", "h264_nvenc", "-preset", "p4", *RATE]),
    ("transcode", "NVIDIA, zero-copy", "nv", NVZ, "h264", ["-c:v", "h264_nvenc", "-preset", "p4", *RATE]),
    ("streams", "VA-API, zero-copy", "va", VAZ, "h264", ["-c:v", "h264_vaapi", *RATE]),
    ("streams", "NVIDIA, zero-copy", "nv", NVZ, "h264", ["-c:v", "h264_nvenc", "-preset", "p4", *RATE]),
    ("streams", "CPU only", "cpu", [], "h264", ["-c:v", "libx264", "-preset", "veryfast", *RATE]),
]


# BOOK:fdinfo
def drm_busy(pid):
    """Busy nanoseconds of each GPU engine for a process (fdinfo, kernel 5.19+)."""
    clients = {}
    try:
        for f in os.listdir(f"/proc/{pid}/fdinfo"):
            t = Path(f"/proc/{pid}/fdinfo/{f}").read_text()
            if "drm-client-id" not in t:
                continue
            cid = re.search(r"drm-client-id:\s*(\d+)", t)[1]  # two descriptors, same client
            clients[cid] = {k: int(v) for k, v in
                            re.findall(r"drm-engine-([\w-]+):\s*(\d+) ns", t)}
    except OSError:
        pass                                                           # the process has finished
    total = {}
    for c in clients.values():
        for k, v in c.items():
            total[k] = total.get(k, 0) + v
    return total
# BOOK:end


class NvidiaSampler(threading.Thread):
    """Average of utilization and power, from repeated nvidia-smi queries."""

    def __init__(self):
        super().__init__(daemon=True)
        self.rows, self.proc = [], None

    def run(self):
        q = "utilization.encoder,utilization.decoder,utilization.gpu,power.draw,memory.used"
        self.proc = subprocess.Popen(["nvidia-smi", f"--query-gpu={q}", "--format=csv,noheader,nounits",
                                      "-lms", "100"], stdout=subprocess.PIPE, text=True)
        for ln in self.proc.stdout:
            try:
                self.rows.append([float(x) for x in ln.split(",")])
            except ValueError:
                pass

    def stop(self):
        if self.proc:
            self.proc.terminate()
        self.join(2)
        r = self.rows[1:] or self.rows
        keys = ("enc", "dec", "sm", "watt", "mem_mib")
        return {k: round(statistics.mean(c), 1) for k, c in zip(keys, zip(*r))} if r else {}


def measure(cmds, frames, nvidia, timeout=120):
    """Run one or several identical commands together."""
    smp = NvidiaSampler() if nvidia else None
    if smp:
        smp.start()
    r0, t0 = resource.getrusage(resource.RUSAGE_CHILDREN), time.monotonic()
    ps = [subprocess.Popen(c, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                           text=True, env={**os.environ, "SVT_LOG": "1", "LIBVA_MESSAGING_LEVEL": "0"})
          for c in cmds]
    busy, rss = [{} for _ in ps], [0] * len(ps)
    while any(p.poll() is None for p in ps):
        for i, p in enumerate(ps):
            for k, v in drm_busy(p.pid).items():
                busy[i][k] = max(v, busy[i].get(k, 0))
            try:
                rss[i] = max(rss[i], int(Path(f"/proc/{p.pid}/statm").read_text().split()[1]) * 4096)
            except (OSError, IndexError):
                pass
        if time.monotonic() - t0 > timeout:
            for p in ps:
                p.kill()
            break
        time.sleep(0.02)
    wall = time.monotonic() - t0
    errs = [p.communicate()[1] for p in ps]
    r1 = resource.getrusage(resource.RUSAGE_CHILDREN)
    gpu = smp.stop() if smp else {}
    for p, e in zip(ps, errs):
        if p.returncode:
            return {"error": next((ln for ln in e.splitlines() if ln.strip()), f"exit {p.returncode}")[:160]}
    cpu = r1.ru_utime + r1.ru_stime - r0.ru_utime - r0.ru_stime
    n = frames * len(cmds)
    out = {"fps": n / wall, "ms_per_frame": 1e3 * wall / n, "cpu_ms_per_frame": 1e3 * cpu / n,
           "cpu_cores": cpu / wall, "rss_mib": sum(rss) / 2 ** 20}
    eng = {}
    for b in busy:
        for k, v in b.items():
            eng[k] = eng.get(k, 0) + v
    out |= {f"gpu_{k}_pct": 100 * v / 1e9 / wall for k, v in eng.items() if v}
    out |= {f"nv_{k}": v for k, v in gpu.items()}
    return out


def median(runs):
    keys = dict.fromkeys(k for r in runs for k in r)
    out = {k: round(statistics.median(r.get(k, 0) for r in runs), 2) for k in keys}
    f = sorted(r["fps"] for r in runs)
    out["spread_pct"] = round(100 * (f[-1] - f[0]) / out["fps"], 1) if out["fps"] else 0
    return out


def prepare(ff, tmp, src, frames, size, loop):
    """Raw and compressed inputs with the same pictures: a zoom in a fractal, with film-like noise."""
    raw = Path(tmp) / "in.nut"
    vin = ["-i", src] if src else ["-f", "lavfi", "-i",
                                   f"mandelbrot=s={size}:r=60:start_scale=0.05:end_scale=0.002:end_pts=300,"
                                   "noise=alls=4:allf=t"]
    subprocess.run([ff, "-v", "error", "-y", *vin, "-frames:v", str(frames), "-an", "-pix_fmt", "yuv420p",
                    "-vf", f"scale={size.replace('x', ':')}", "-c:v", "rawvideo", str(raw)], check=True)
    files = {"raw": raw}
    for k, enc in (("h264", ["libx264", "-preset", "veryfast", "-b:v", "12M"]),
                   ("hevc", ["libx265", "-preset", "ultrafast", "-b:v", "8M", "-x265-params", "log-level=error"])):
        one, files[k] = Path(tmp) / f"{k}-one.mkv", Path(tmp) / f"{k}.mkv"
        subprocess.run([ff, "-v", "error", "-y", "-i", str(raw), "-c:v", *enc, "-g", "60", str(one)], check=True)
        # longer stream without a new encoding; -stream_loop at run time would rebuild the GPU filter graph
        subprocess.run([ff, "-v", "error", "-y", "-stream_loop", str(loop - 1), "-i", str(one), "-c", "copy",
                        str(files[k])], check=True)
    raw.read_bytes()                                                   # in the page cache
    return files


def report(res):
    out = [f"{res['frames']} frames {res['size']} (compressed input: {res['loop']} times longer), median of {res['repeat']} runs, {res['ffmpeg']}", ""]
    for g in dict.fromkeys(r["group"] for r in res["rows"]):
        out += [f"## {g}", "", "| scenario | streams | frames/s | CPU ms/frame | CPU cores | GPU engines | spread |",
                "|---|--:|--:|--:|--:|---|--:|"]
        for r in (r for r in res["rows"] if r["group"] == g):
            if "error" in r:
                out.append(f"| {r['name']} | {r['streams']} | failed | | | {r['error'].replace('|', '/')} | |")
                continue
            eng = [f"{k[4:-4]} {v:.0f} %" for k, v in r.items() if k.startswith("gpu_") and v >= 1]
            if r.get("nv_enc") is not None:
                eng += [f"enc {r['nv_enc']:.0f} %, dec {r['nv_dec']:.0f} %, {r['nv_watt']:.0f} W"]
            out.append(f"| {r['name']} | {r['streams']} | {r['fps']:.0f} | {r['cpu_ms_per_frame']:.2f} | "
                       f"{r['cpu_cores']:.1f} | {', '.join(eng) or '-'} | {r['spread_pct']:.0f} % |")
        out.append("")
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--list", action="store_true")
    ap.add_argument("-o", "--output", type=Path)
    ap.add_argument("--group", nargs="+", default=["decode", "encode", "filter", "transcode"],
                    choices=sorted({s[0] for s in SCENARIOS}))
    ap.add_argument("-r", "--repeat", type=int, default=3)
    ap.add_argument("--streams", nargs="+", type=int, default=[1, 2, 4], help="for the group streams")
    ap.add_argument("--frames", type=int, default=300)
    ap.add_argument("--loop", type=int, default=4, help="repetitions of the picture in the compressed inputs")
    ap.add_argument("--size", default="1920x1080")
    ap.add_argument("--input", help="video to use in place of the synthetic picture")
    ap.add_argument("--node", default="/dev/dri/renderD128", help="render node for VA-API and QSV")
    ap.add_argument("--ffmpeg", default="ffmpeg")
    a = ap.parse_args(argv)
    todo = [s for s in SCENARIOS if s[0] in a.group]
    if a.list:
        for g, n, dev, *_ in SCENARIOS:
            print(f"{g:10} {dev:4} {n}")
        return 0
    have = {"cpu": True, "va": os.access(a.node, os.R_OK | os.W_OK), "nv": bool(shutil.which("nvidia-smi"))}
    ver = subprocess.run([a.ffmpeg, "-version"], capture_output=True, text=True).stdout.split(" Copyright")[0]
    res = {"schema": 1, "ffmpeg": ver, "frames": a.frames, "size": a.size, "loop": a.loop, "repeat": a.repeat,
           "load_before": os.getloadavg()[0], "rows": []}
    with tempfile.TemporaryDirectory(prefix="bench-") as tmp:
        files = prepare(a.ffmpeg, tmp, a.input, a.frames, a.size, a.loop)
        for g, name, dev, before, inp, after in todo:
            if not have[dev]:
                continue
            for n in a.streams if g == "streams" else [1]:
                cmds = [[x.format(node=a.node) for x in
                         [a.ffmpeg, "-hide_banner", "-nostdin", "-v", "error", "-y", *before, "-i", str(files[inp]),
                          *after, *([] if after[-1] == "-" else ["-f", "matroska", f"{tmp}/out{k}.mkv"])]]
                        for k in range(n)]
                runs = []
                for _ in range(a.repeat):
                    runs.append(measure(cmds, a.frames * (a.loop if inp != "raw" else 1), dev == "nv"))
                    if "error" in runs[-1]:
                        break
                row = {"group": g, "name": name, "streams": n}
                row |= runs[-1] if "error" in runs[-1] else median(runs)
                res["rows"].append(row)
                print(f"{g} {name} x{n}: " + (row.get("error") or f"{row['fps']:.0f} frames/s"), file=sys.stderr)
    if a.output:
        a.output.mkdir(parents=True, exist_ok=True)
        (a.output / "results.json").write_text(json.dumps(res, indent=1) + "\n")
        (a.output / "results.md").write_text(report(res))
        keys = list(dict.fromkeys(k for r in res["rows"] for k in r))
        with open(a.output / "results.csv", "w", newline="") as f:
            w = csv.DictWriter(f, keys)
            w.writeheader()
            w.writerows(res["rows"])
    print(report(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
