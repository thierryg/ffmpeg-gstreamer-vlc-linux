"""pylevel: an element written in Python. It measures the RMS level of an audio stream.

    GST_PLUGIN_PATH=examples/gstreamer/python/plugins \\
        gst-launch-1.0 -m audiotestsrc num-buffers=20 volume=0.1 ! pylevel ! fakesink
The file must be in a directory named "python" inside a directory of GST_PLUGIN_PATH."""
import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstBase", "1.0")
from gi.repository import GObject, Gst, GstBase  # noqa: E402
import numpy as np  # noqa: E402

CAPS = Gst.Caps.from_string("audio/x-raw,format=S16LE,layout=interleaved,rate=[1,max],"
                            "channels=[1,max]")


class PyLevel(GstBase.BaseTransform):
    __gstmetadata__ = ("Python level", "Filter/Analyzer/Audio", "RMS level of audio",
                       "Encyclopedia")
    __gsttemplates__ = (
        Gst.PadTemplate.new("sink", Gst.PadDirection.SINK, Gst.PadPresence.ALWAYS, CAPS),
        Gst.PadTemplate.new("src", Gst.PadDirection.SRC, Gst.PadPresence.ALWAYS, CAPS))
    interval = GObject.Property(type=int, default=10, minimum=1, maximum=10000,
                                nick="Interval", blurb="Buffers between two messages")

    def __init__(self):
        super().__init__()
        self.set_in_place(True)
        self.set_passthrough(True)          # read only: the buffer is not copied
        self.n, self.total = 0, 0.0

    def do_transform_ip(self, buf):
        with buf.map(Gst.MapFlags.READ) as m:
            x = np.frombuffer(m.data, dtype="<i2").astype(np.float32) / 32768
        self.n += 1
        self.total += float(np.mean(x * x))
        if self.n == self.interval:
            db = 10 * np.log10(max(self.total / self.n, 1e-12))
            s = Gst.Structure.new_empty("pylevel")
            s.set_value("rms", float(db))
            self.post_message(Gst.Message.new_element(self, s))
            self.n, self.total = 0, 0.0
        return Gst.FlowReturn.OK


GObject.type_register(PyLevel)
__gstelementfactory__ = ("pylevel", Gst.Rank.NONE, PyLevel)
