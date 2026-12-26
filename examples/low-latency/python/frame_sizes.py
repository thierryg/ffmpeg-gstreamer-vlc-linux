#!/usr/bin/env python3
"""Size of the largest picture of a stream, and the time that a link needs to carry it.

    frame_sizes.py LINK_MBITS FILE...
A picture is complete only when its last byte arrives: a large key frame adds this delay.
"""
import json
import statistics
import subprocess
import sys

link = float(sys.argv[1]) * 1e6
print(f"{'file':24} {'kbit/s':>7} {'mean KB':>8} {'max KB':>7} {'max/mean':>8} {'link ms':>8}")
for path in sys.argv[2:]:
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                          "packet=size,duration_time", "-of", "json", path],
                         capture_output=True, check=True, text=True).stdout
    p = json.loads(out)["packets"][1:]          # the first picture is always large: skip it
    size = [int(x["size"]) for x in p]
    rate = sum(size) * 8 / sum(float(x["duration_time"]) for x in p) / 1000
    mean, top = statistics.mean(size), max(size)
    print(f"{path.split('/')[-1]:24} {rate:7.0f} {mean / 1000:8.1f} {top / 1000:7.1f} "
          f"{top / mean:8.1f} {top * 8 / link * 1000:8.1f}")
