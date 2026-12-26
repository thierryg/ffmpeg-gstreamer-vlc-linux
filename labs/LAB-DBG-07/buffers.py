#!/usr/bin/env python3
"""buffers.py REPORT: from the vb2 events of trace-cmd, time in the driver and wait for the program."""
import re
import statistics as st
import sys

queued, done, driver, wait, dq = {}, {}, [], [], []
for ln in open(sys.argv[1]):
    m = re.search(r"\s(\d+\.\d+):\s+(vb2_\w+):.*?index = (\d+)", ln)
    if not m:
        continue
    t, ev, i = float(m[1]) * 1000, m[2], m[3]
    if ev == "vb2_buf_queue":
        queued[i] = t
    elif ev == "vb2_buf_done" and i in queued:
        driver.append(t - queued.pop(i))
        done[i] = t
    elif ev == "vb2_dqbuf" and i in done:
        wait.append(t - done.pop(i))
        dq.append(t)
gap = [b - a for a, b in zip(dq, dq[1:])]
print(f"frames {len(dq)}")
for name, v in (("in the driver", driver), ("done, not yet read", wait), ("between two frames", gap)):
    print(f"{name:20} min {min(v):7.2f}  median {st.median(v):7.2f}  max {max(v):7.2f} ms")
