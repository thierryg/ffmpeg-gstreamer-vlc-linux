#!/usr/bin/env python3
"""Encode NumPy pictures and sound with PyAV. Usage: encode.py OUTPUT [SECONDS]"""
import sys
from fractions import Fraction

import av
import numpy as np

W, H, FPS, RATE = 640, 360, 30, 48000


# BOOK:encode
def main(path, seconds=3.0):
    with av.open(path, "w", options={"movflags": "+faststart"}) as out:
        v = out.add_stream("libx264", rate=FPS, options={"crf": "23", "preset": "fast"})
        enc = v.codec_context
        enc.width, enc.height, enc.pix_fmt = W, H, "yuv420p"
        a = out.add_stream("aac", rate=RATE, layout="stereo")

        x = np.linspace(0, 255, W, dtype=np.uint8)
        for i in range(int(seconds * FPS)):
            rgb = np.empty((H, W, 3), np.uint8)
            rgb[..., 0], rgb[..., 1] = np.roll(x, 4 * i), 255 - x
            rgb[..., 2] = 127
            frame = av.VideoFrame.from_ndarray(rgb, format="rgb24")
            frame.pts, frame.time_base = i, Fraction(1, FPS)
            out.mux(v.encode(frame))                # converts rgb24 to yuv420p when needed

        t = np.arange(int(seconds * RATE)) / RATE
        pcm = (0.2 * np.sin(2 * np.pi * np.outer([440, 880], t))).astype(np.float32)
        for pos in range(0, pcm.shape[1], 1024):
            frame = av.AudioFrame.from_ndarray(pcm[:, pos:pos + 1024].copy(), "fltp", "stereo")
            frame.sample_rate, frame.pts, frame.time_base = RATE, pos, Fraction(1, RATE)
            out.mux(a.encode(frame))
        out.mux(v.encode(None))                     # flush both encoders
        out.mux(a.encode(None))
# BOOK:end


if __name__ == "__main__":
    main(sys.argv[1], *map(float, sys.argv[2:3]))
