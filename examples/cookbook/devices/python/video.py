#!/usr/bin/env python3
"""video.py: capture devices of V4L2 with fcntl and struct, no package."""
import fcntl
import glob
import json
import os
import struct

# BOOK:video
QUERYCAP, ENUM_FMT = (0, "16s32s32s6I"), (2, "3I32s4s4I")
ENUM_SIZES, ENUM_INTERVALS = (74, "3I6I2I"), (75, "5I6I2I")


def call(fd, request, *values):
    """The size of the structure is computed from its description: no magic number."""
    number, layout = request
    direction = 2 if request is QUERYCAP else 3
    code = direction << 30 | struct.calcsize(layout) << 16 | ord("V") << 8 | number
    data = struct.pack(layout, *values) if values else bytes(struct.calcsize(layout))
    return struct.unpack(layout, fcntl.ioctl(fd, code, data))      # raises OSError


def enumerate_v4l2(fd, request, *fixed):
    size = len(struct.unpack(request[1], bytes(struct.calcsize(request[1]))))
    for index in range(1000):
        try:
            yield call(fd, request, index, *fixed, *[0] * (size - 1 - len(fixed)))
        except OSError:                                             # EINVAL: end of the list
            return


def best(fd, fourcc):
    code, w, h, fps = int.from_bytes(fourcc, "little"), 0, 0, 0
    for _, _, kind, *v in enumerate_v4l2(fd, ENUM_SIZES, code):
        w, h = max((w, h), (v[0], v[1]) if kind == 1 else (v[1], v[4]), key=lambda s: s[0] * s[1])
        if kind != 1:                                               # 1: discrete
            break
    for _, _, _, _, kind, num, den, *_ in enumerate_v4l2(fd, ENUM_INTERVALS, code, w, h):
        fps = max(fps, den / num if num else 0)
        if kind != 1:
            break
    return f"{w}x{h}@{fps:.2f}"
# BOOK:end


def formats(fd, kind):
    for index in range(1000):
        try:
            f = call(fd, ENUM_FMT, index, kind, 0, b"", b"", 0, 0, 0, 0)
        except OSError:
            return
        code = f[4]                                  # bit 31: big-endian variant, not a letter
        name = (code[:3] + bytes([code[3] & 127])).decode() + ("-BE" if code[3] > 127 else "")
        yield name, best(fd, code)


def main():
    for node in sorted(glob.glob("/dev/video*")):
        try:
            fd = os.open(node, os.O_RDWR | os.O_NONBLOCK)
        except OSError:
            continue
        try:
            driver, card, _, _, _, caps, *_ = call(fd, QUERYCAP)
            if caps & 0x1001:                       # capture, single-planar or multi-planar
                print(json.dumps({"device": node, "driver": driver.rstrip(b"\0").decode(),
                                  "card": card.rstrip(b"\0").decode(),
                                  "formats": dict(formats(fd, 1 if caps & 1 else 9))}))
        except OSError:
            pass
        finally:
            os.close(fd)


if __name__ == "__main__":
    main()
