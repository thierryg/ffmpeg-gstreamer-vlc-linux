#!/usr/bin/env python3
"""probe.py FILE: duration, bit rate, streams. Needs PyAV ("pip install av")."""
import sys

import av


# BOOK:probe
def probe(url):
    with av.open(url) as f:
        seconds = (f.duration or 0) / av.time_base
        print(f"{f.format.name}, {seconds:.2f} s, {f.bit_rate // 1000} kbit/s")
        for s in f.streams:
            c = s.codec_context
            if s.type == "video":
                text = f"{c.width}x{c.height} {c.pix_fmt} {float(s.average_rate):.2f} fps"
            elif s.type == "audio":
                text = f"{c.sample_rate} Hz {c.layout.nb_channels} channels"
            else:
                text = s.type
            print(f"#{s.index} {c.name if c else '?'} {text}")


try:
    probe(sys.argv[1])
except av.FFmpegError as e:              # also an OSError when the file does not exist
    sys.exit(f"{sys.argv[1]}: {e.strerror}")
# BOOK:end
