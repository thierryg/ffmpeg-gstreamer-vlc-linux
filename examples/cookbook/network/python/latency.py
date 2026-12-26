#!/usr/bin/env python3
"""One-way delay and clock offset with four time stamps (same contract as latency.c).

latency.py serve PORT | latency.py probe HOST PORT COUNT
"""

import os
import socket
import struct
import sys
import time

MESSAGE = struct.Struct("!4sIqqq")
SKEW = int(float(os.environ.get("CLOCK_SKEW_MS", 0)) * 1e6)


def now():
    return time.time_ns() + SKEW  # time.time() is a float: 200 ns of resolution


# BOOK:probe
def probe(host, port, count):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.connect((host, port))
    s.settimeout(0.2)
    samples = []
    for i in range(count):
        s.send(MESSAGE.pack(b"LAT1", i, now(), 0, 0))
        try:
            data = s.recv(64)
            t4 = now()
        except TimeoutError:  # lost: percentiles hide it, print the count
            continue
        _, seq, t1, t2, t3 = MESSAGE.unpack(data)
        if seq == i:
            samples.append(((t4 - t1) - (t3 - t2), ((t2 - t1) + (t3 - t4)) / 2, t2 - t1))
        time.sleep(0.005)
    if not samples:
        sys.exit("no answer")
    rtt, offset, _ = min(samples)
    forward = sorted((f - offset) / 1e6 for _, _, f in samples)
    p50, p95, p99, top = (forward[(len(forward) - 1) * q // 100] for q in (50, 95, 99, 100))
    print(f"answers {len(samples)}/{count}, rtt min {rtt / 1e6:.3f} ms, "
          f"clock offset {offset / 1e6:.3f} ms")
    print(f"one-way p50 {p50:.3f} ms, p95 {p95:.3f} ms, p99 {p99:.3f} ms, max {top:.3f} ms")


# BOOK:end


def serve(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("0.0.0.0", port))
    while True:
        data, peer = s.recvfrom(64)
        t2 = now()
        if len(data) == 32 and data[:4] == b"LAT1":
            s.sendto(data[:16] + struct.pack("!qq", t2, now()), peer)


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["serve"] and len(a) == 2:
        serve(int(a[1]))
    elif a[:1] == ["probe"] and len(a) == 4:
        probe(a[1], int(a[2]), int(a[3]))
    else:
        sys.exit(__doc__)
