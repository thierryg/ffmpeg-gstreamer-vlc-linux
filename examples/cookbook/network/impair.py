#!/usr/bin/env python3
"""A bad network that is always the same: impair.py IN_PORT OUT_PORT

Packet n is lost when n % 50 == 10, sent 25 ms late when n % 40 == 20 (thus after its two
successors), and all packets get 0 to 3 ms of delay. Deterministic: every receiver must report
the same loss and the same number of reordered packets.
"""
import heapq
import itertools
import select
import socket
import sys
import time

rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
rx.bind(("127.0.0.1", int(sys.argv[1])))
tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
queue, n, end = [], itertools.count(), time.monotonic() + 15
while time.monotonic() < end:
    wait = max(0, queue[0][0] - time.monotonic()) if queue else .5
    if select.select([rx], [], [], wait)[0]:
        i, p = next(n), rx.recv(2048)
        if i % 50 != 10:
            delay = .025 if i % 40 == 20 else (i * 7 % 4) / 1000
            heapq.heappush(queue, (time.monotonic() + delay, i, p))
        end = time.monotonic() + 3
    while queue and queue[0][0] <= time.monotonic():
        try:
            tx.sendto(heapq.heappop(queue)[2], ("127.0.0.1", int(sys.argv[2])))
        except ConnectionRefusedError:
            pass
