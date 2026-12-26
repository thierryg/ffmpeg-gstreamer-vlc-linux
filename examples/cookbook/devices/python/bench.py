#!/usr/bin/env python3
"""bench.py: measure a command. bench.py [-w WARM-UPS] [-n RUNS] COMMAND [ARGUMENT...]"""
import argparse
import json
import os
import statistics
import time


# BOOK:bench
def run(argv):
    null = [(os.POSIX_SPAWN_OPEN, 1, os.devnull, os.O_WRONLY, 0)]
    start = time.perf_counter()
    pid = os.posix_spawnp(argv[0], argv, os.environ, file_actions=null)
    _, status, u = os.wait4(pid, 0)          # subprocess gives no resource usage
    wall = (time.perf_counter() - start) * 1e3
    if status:
        raise SystemExit(f"{argv[0]}: exit code {os.waitstatus_to_exitcode(status)}")
    return wall, (u.ru_utime + u.ru_stime) * 1e3, u.ru_maxrss / 1024


def measure(argv, warm, runs):
    for _ in range(warm):
        run(argv)
    wall, cpu, rss = zip(*(run(argv) for _ in range(runs)))
    # median_high() is a real sample, like the programs in the other languages
    return {"runs": runs,
            "wall_ms": [round(f(wall), 1) for f in (min, statistics.median_high, max)],
            "cpu_ms": round(statistics.median_high(cpu), 1), "rss_mib": round(max(rss), 1)}
# BOOK:end


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("-w", type=int, default=1)
    p.add_argument("-n", type=int, default=10)
    p.add_argument("command", nargs=argparse.REMAINDER)
    a = p.parse_args()
    print(json.dumps(measure(a.command, a.w, a.n)))
