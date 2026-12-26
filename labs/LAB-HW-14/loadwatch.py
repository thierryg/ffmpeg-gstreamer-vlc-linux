#!/usr/bin/env python3
"""Run a command and show its CPU, memory, and GPU engine use twice per second.

    loadwatch.py ffmpeg -hwaccel vaapi -i in.mp4 -f null -

GPU engines: DRM fdinfo of the process (Intel, AMD). NVIDIA: whole GPU, from nvidia-smi.
"""
import os
import re
import shutil
import signal
import subprocess
import sys
import time

TICK = os.sysconf("SC_CLK_TCK")
SMI = ["nvidia-smi", "--query-gpu=utilization.gpu,utilization.decoder,utilization.encoder,power.draw",
       "--format=csv,noheader,nounits"]


def cpu_and_memory(pid):
    with open(f"/proc/{pid}/stat") as f:
        v = f.read().rsplit(")", 1)[1].split()
    return (int(v[11]) + int(v[12])) / TICK, int(v[21]) * os.sysconf("SC_PAGE_SIZE") / 2**20


def engines(pid):
    clients = {}
    for fd in os.listdir(f"/proc/{pid}/fdinfo"):
        try:
            with open(f"/proc/{pid}/fdinfo/{fd}") as f:
                t = f.read()
        except OSError:
            continue
        if m := re.search(r"drm-client-id:\s*(\d+)", t):      # several descriptors can be one client
            clients[m[1]] = {k: int(n) for k, n in re.findall(r"drm-engine-([\w-]+):\s*(\d+) ns", t)}
    out = {}
    for c in clients.values():
        for k, n in c.items():
            out[k] = out.get(k, 0) + n
    return out


def main(cmd):
    nv = shutil.which("nvidia-smi") if any(w in " ".join(cmd) for w in ("cuda", "nvenc", "cuvid")) else None
    p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL)
    t0, last = time.monotonic(), None
    print(f"{'s':>5} {'CPU cores':>9} {'MiB':>6}  engines")
    while p.poll() is None:
        try:
            now, (cpu, mem), eng = time.monotonic(), cpu_and_memory(p.pid), engines(p.pid)
        except (OSError, IndexError):
            break
        if last:
            dt = now - last[0]
            txt = [f"{k} {(n - last[2].get(k, 0)) / 1e7 / dt:.0f} %" for k, n in eng.items() if n > last[2].get(k, 0)]
            if nv:
                g = subprocess.run(SMI, capture_output=True, text=True).stdout.split(",")
                txt.append("sm {} %, dec {} %, enc {} %, {} W".format(*(x.strip() for x in g[:4])))
            print(f"{now - t0:5.1f} {(cpu - last[1]) / dt:9.2f} {mem:6.0f}  {', '.join(txt) or '-'}", flush=True)
        last = (now, cpu, eng)
        time.sleep(0.5)
    return p.wait()


if __name__ == "__main__":
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)                  # "| head" stops the display quietly
    sys.exit(main(sys.argv[1:]) if len(sys.argv) > 1 else __doc__)
