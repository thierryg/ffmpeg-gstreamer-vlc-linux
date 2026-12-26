#!/usr/bin/env python3
"""hwpick.py OUT [ENCODER...]: tries the encoders together, then uses the best one."""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ORDER = ["h264_nvenc", "h264_vaapi", "h264_qsv", "libx264"]


# BOOK:try
def command(name, frames, *out):
    vaapi = name.endswith("_vaapi")
    node = os.environ.get("VAAPI_DEVICE", "/dev/dri/renderD128")
    device = ["-vaapi_device", node] if vaapi else []
    return ["ffmpeg", "-nostdin", "-y", "-v", "error", *device,
            "-f", "lavfi", "-i", "testsrc2=size=1280x720:rate=30", "-frames:v", str(frames),
            "-vf", "format=nv12,hwupload" if vaapi else "format=nv12",   # surfaces of the GPU
            "-c:v", name, "-b:v", "2M", *out]


def attempt(name):
    """None if five frames were encoded, or the reason of the failure."""
    try:
        p = subprocess.run(command(name, 5, "-f", "null", "-"), capture_output=True,
                           text=True, timeout=15)
    except subprocess.TimeoutExpired:              # a driver can hang
        return "timeout"
    return None if p.returncode == 0 else f"status {p.returncode}: {p.stderr.splitlines()[0]}"


def pick(names):
    with ThreadPoolExecutor() as pool:             # the threads only wait: the GIL is no problem
        results = dict(zip(names, pool.map(attempt, names)))
    for name, error in results.items():
        print(f"{name:12} {error or 'OK':.110}", flush=True)
    return next((n for n in names if results[n] is None), None)
# BOOK:end


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: hwpick.py OUT [ENCODER...]")
    best = pick(sys.argv[2:] or ORDER)
    if not best:
        sys.exit(1)
    print("selected", best)
    sys.exit(subprocess.run(command(best, 90, sys.argv[1])).returncode)
