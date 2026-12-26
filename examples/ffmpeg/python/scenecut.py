#!/usr/bin/env python3
"""Find the cuts of a video with PyAV. Usage: scenecut.py FILE [THRESHOLD]"""
import sys

import av
import numpy as np


# BOOK:main
def cuts(url, limit=25.0):
    """Yield (time, difference) for each cut; the return value is the number of frames."""
    before, n = None, 0
    with av.open(url) as container:                 # closes demuxer and decoders
        stream = container.streams.video[0]
        stream.codec_context.thread_type = "AUTO"   # frame and slice threads
        for frame in container.decode(stream):      # demux, send, receive, and final flush
            now = frame.reformat(160, 90, "gray", interpolation="AREA").to_ndarray().astype(int)
            if before is not None and (diff := np.abs(now - before).mean()) > limit:
                yield frame.time, diff
            before, n = now, n + 1
    return n


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    try:
        found = 0
        it = cuts(sys.argv[1], *map(float, sys.argv[2:3]))
        while True:
            try:
                t, d = next(it)
            except StopIteration as end:
                print(f"{end.value} frames, {found} cuts")
                return
            found += 1
            print(f"cut at {t:.3f} s (difference {d:.1f})")
    except av.FFmpegError as e:                     # one class for each AVERROR value
        sys.exit(f"{type(e).__name__}: {e}")
# BOOK:end


if __name__ == "__main__":
    main()
