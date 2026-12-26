#!/usr/bin/env python3
"""frames.py URI OUT.mkv: appsink -> negative of the luma plane -> appsrc. OUT "-": no encoder."""
import sys
import time

import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstApp", "1.0")
from gi.repository import Gst, GstApp  # noqa: F401  GstApp adds the methods of appsink and appsrc
import numpy as np


# BOOK:loop
def process(bus, source, sink):
    n = 0
    while True:
        sample = source.try_pull_sample(100 * Gst.MSECOND)
        if not sample:
            if source.is_eos():
                break
            if m := bus.pop_filtered(Gst.MessageType.ERROR):     # then EOS never arrives
                raise RuntimeError(m.parse_error()[0].message)
            continue
        caps, old = sample.get_caps(), sample.get_buffer()
        w, h = caps[0]["width"], caps[0]["height"]
        sink.set_caps(caps)
        ok, info = old.map(Gst.MapFlags.READ)
        if not ok:
            raise RuntimeError("memory not accessible")
        try:
            data = np.array(info.data, dtype=np.uint8)              # our own copy
        finally:
            old.unmap(info)
        data[:w * h] = 255 - data[:w * h]            # numpy: no loop in Python
        new = Gst.Buffer.new_wrapped(data.tobytes())
        new.pts, new.duration = old.pts, old.duration               # a new buffer has no time
        if sink.push_buffer(new) != Gst.FlowReturn.OK:
            break
        n += 1
    sink.end_of_stream()
    return n
# BOOK:end


def main(name, out):
    save = out != "-"
    a = Gst.parse_launch("uridecodebin3 name=file ! videoconvert ! video/x-raw,format=I420"
                         " ! appsink name=in sync=false max-buffers=4")
    b = Gst.parse_launch("appsrc name=out format=time block=true max-buffers=4 ! " + (
        "x264enc speed-preset=ultrafast ! h264parse ! matroskamux ! filesink name=file"
        if save else "fakesink"))
    a.get_by_name("file").props.uri = name
    if save:
        b.get_by_name("file").props.location = out
    try:
        a.set_state(Gst.State.PLAYING)
        b.set_state(Gst.State.PLAYING)
        t = time.monotonic()
        n = process(a.get_bus(), a.get_by_name("in"), b.get_by_name("out"))
        for p in a, b:
            m = p.get_bus().timed_pop_filtered(10 * Gst.SECOND,
                                               Gst.MessageType.EOS | Gst.MessageType.ERROR)
            if not m or m.type == Gst.MessageType.ERROR:
                return m.parse_error()[0].message if m else "timeout"
        print(f"{n} frames, {n / (time.monotonic() - t):.0f} frames/s")
    except RuntimeError as e:
        return str(e)
    finally:
        a.set_state(Gst.State.NULL)
        b.set_state(Gst.State.NULL)


if __name__ == "__main__":
    Gst.init(None)
    sys.exit(main(*sys.argv[1:3]) if len(sys.argv) == 3 else "usage: frames.py URI OUT.mkv")
