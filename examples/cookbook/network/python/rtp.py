#!/usr/bin/env python3
"""RTP sender and receiver with the statistics of RFC 3550 (same contract as rtp.c).

rtp.py send HOST PORT PACKETS | rtp.py recv PORT [CLOCK_RATE]
"""

import math
import socket
import struct
import sys
import time


# BOOK:recv
def receive(port, rate=48000):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)  # a pause of the interpreter
    s.bind(("0.0.0.0", port))
    s.settimeout(10)
    first = high = received = reordered = 0
    jitter = transit = 0.0
    while True:
        try:
            p = s.recv(2048)
        except TimeoutError:
            break  # silence: end of the stream
        at = time.monotonic() * rate
        if len(p) < 12 or p[0] >> 6 != 2 or 192 <= p[1] < 224:
            continue  # not RTP, or RTCP
        seq, ts = struct.unpack_from("!HI", p, 2)
        received += 1
        if received == 1:
            first = high = seq
            s.settimeout(1)
        else:
            step = (seq - high) & 0xFFFF  # integers never overflow: mask
            if 0 < step < 0x8000:
                high += step
            else:
                reordered += 1
            jitter += (abs(math.remainder(at - ts - transit, 2**32)) - jitter) / 16
        transit = at - ts
    # BOOK:end
    if not received:
        sys.exit("no packet")
    expected = high - first + 1
    lost = expected - received
    print(
        f"received {received}, lost {lost} ({100 * lost / expected:.2f} %), "
        f"reordered {reordered}, jitter {jitter / rate * 1000:.2f} ms"
    )


def send(host, port, packets):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    start = time.monotonic()
    for i in range(packets):
        pcm = [
            int(8000 * math.sin(2 * math.pi * 1000 * (i * 480 + k) / 48000)) for k in range(480)
        ]
        head = struct.pack("!BBHII", 0x80, 96, (65500 + i) & 0xFFFF, i * 480, 0xC0DE)
        time.sleep(max(0, start + i * 0.01 - time.monotonic()))
        s.sendto(head + struct.pack("!480h", *pcm), (host, port))


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["send"] and len(a) == 4:
        send(a[1], int(a[2]), int(a[3]))
    elif a[:1] == ["recv"] and len(a) > 1:
        receive(int(a[1]), *map(int, a[2:]))
    else:
        sys.exit(__doc__)
