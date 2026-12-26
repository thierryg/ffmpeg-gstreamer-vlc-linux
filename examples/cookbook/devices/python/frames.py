#!/usr/bin/env python3
"""frames.py: video frames in a sealed memfd, passed through a Unix socket.

    frames.py send SOCKET COUNT FPS  |  frames.py recv SOCKET
"""
import ctypes
import fcntl
import json
import mmap
import os
import socket
import struct
import sys
import time

W, H, SLOTS = 1920, 1080, 4
SIZE = W * H * 3 // 2
F_SEAL_FUTURE_WRITE = 0x10                               # not in the module fcntl before 3.15


def create():
    fd = os.memfd_create("frames", os.MFD_CLOEXEC | os.MFD_ALLOW_SEALING)
    os.ftruncate(fd, SLOTS * SIZE)
    memory = mmap.mmap(fd, SLOTS * SIZE)                 # shared, read and write
    fcntl.fcntl(fd, fcntl.F_ADD_SEALS, fcntl.F_SEAL_SHRINK | fcntl.F_SEAL_GROW
                | F_SEAL_FUTURE_WRITE | fcntl.F_SEAL_SEAL)
    return fd, memory


def send(c, count, fps):
    fd, memory = create()
    socket.send_fds(c, [struct.pack("<4s4I", b"FRM1", W, H, SLOTS, SIZE)], [fd])
    base = ctypes.addressof(ctypes.c_char.from_buffer(memory))
    start = time.monotonic()
    for q in range(count):
        slot = q % SLOTS
        if q >= SLOTS and not c.recv(4):                 # wait for a free slot
            return
        if fps:
            time.sleep(max(0, start + q / fps - time.monotonic()))
        ctypes.memset(base + slot * SIZE, q & 255, SIZE)   # memory[a:b] = bytes(...) copies
        c.send(struct.pack("<IIQ", slot, q, time.monotonic_ns()))
    for _ in range(min(count, SLOTS)):                   # close() with unread answers would give
        c.recv(4)                                        # ECONNRESET to the receiver


# BOOK:frames
def receive(c):
    hello, fds, _, _ = socket.recv_fds(c, 20, 1)
    magic, _, _, slots, size = struct.unpack("<4s4I", hello)
    if magic != b"FRM1" or not fcntl.fcntl(fds[0], fcntl.F_GET_SEALS) & fcntl.F_SEAL_SHRINK:
        raise ValueError("bad hello")
    view = memoryview(mmap.mmap(fds[0], slots * size, prot=mmap.PROT_READ))
    late, times, errors = [], [], 0
    while len(m := c.recv(16)) == 16:
        times.append(time.monotonic_ns())
        slot, seq, sent = struct.unpack("<IIQ", m)
        late.append(times[-1] - sent)
        frame = view[slot * size:(slot + 1) * size]      # a view: no pixel is copied
        sample = bytes(frame[::4096])
        errors += len(sample) - sample.count(seq & 255)
        c.send(m[:4])
    return late, times, errors
# BOOK:end


def main(role, path, count="0", fps="0"):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    if role == "send":
        if os.path.exists(path):
            os.unlink(path)
        s.bind(path)
        s.listen(1)
        return send(s.accept()[0], int(count), int(fps))
    for _ in range(200):
        try:
            s.connect(path)
            break
        except OSError:
            time.sleep(.02)
    late, times, errors = receive(s)
    late.sort()
    n = len(late)
    print(json.dumps({"frames": n, "errors": errors, "p50_us": late[n // 2] // 1000,
                      "p95_us": late[n * 95 // 100] // 1000,
                      "fps": round((n - 1) * 1e9 / (times[-1] - times[0] + 1))}))


if __name__ == "__main__":
    main(*sys.argv[1:])
