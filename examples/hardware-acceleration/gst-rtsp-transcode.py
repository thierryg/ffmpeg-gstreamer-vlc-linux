#!/usr/bin/env python3
"""gst-rtsp-transcode.py: RTSP relay that changes the codec and the size with the GPU, and falls
back to the CPU.  gst-rtsp-transcode.py rtsp://camera/stream [PORT]   -> rtsp://localhost:PORT/low
"""
import sys

import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstRtspServer", "1.0")
from gi.repository import GLib, Gst, GstRtspServer  # noqa: E402

# BOOK:chains
CHAINS = [      # (elements that must exist, decoder to payloader)
    (("vah264dec", "vah264enc"),
     "vah264dec ! vapostproc ! video/x-raw(memory:VAMemory),width=640,height=360"
     " ! vah264enc rate-control=cbr bitrate=800 key-int-max=50 b-frames=0"),
    (("nvh264dec", "nvh264enc"),
     "nvh264dec ! videoconvertscale ! video/x-raw,width=640,height=360"
     " ! nvh264enc rc-mode=cbr bitrate=800 gop-size=50 bframes=0 zerolatency=true"),
    (("avdec_h264", "x264enc"),
     "avdec_h264 ! videoconvertscale ! video/x-raw,width=640,height=360"
     " ! x264enc tune=zerolatency speed-preset=veryfast bitrate=800 key-int-max=50"),
]


def works(chain):
    """A real run of the chain, on a synthetic stream: the registry alone is not a proof."""
    p = Gst.parse_launch("videotestsrc num-buffers=10"
                         " ! video/x-raw,format=I420,width=1280,height=720"
                         f" ! x264enc speed-preset=ultrafast ! h264parse ! {chain} ! fakesink")
    p.set_state(Gst.State.PLAYING)
    m = p.get_bus().timed_pop_filtered(5 * Gst.SECOND,
                                       Gst.MessageType.EOS | Gst.MessageType.ERROR)
    p.set_state(Gst.State.NULL)
    return m is not None and m.type == Gst.MessageType.EOS
# BOOK:end


def main(uri, port="8554"):
    Gst.init(None)
    for names, chain in CHAINS:
        if all(Gst.ElementFactory.find(n) for n in names) and works(chain):
            break
    print("chain:", names, flush=True)
    server = GstRtspServer.RTSPServer(service=port)
    f = GstRtspServer.RTSPMediaFactory(shared=True, latency=100)
    f.set_launch(f"( rtspsrc location={uri} latency=100 protocols=tcp ! rtph264depay ! h264parse"
                 f" ! {chain} ! h264parse ! rtph264pay name=pay0 pt=96 config-interval=1 )")
    server.get_mount_points().add_factory("/low", f)
    server.attach(None)
    print(f"rtsp://localhost:{port}/low", flush=True)
    GLib.MainLoop().run()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(*sys.argv[1:3])
