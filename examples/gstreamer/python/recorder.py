#!/usr/bin/env python3
"""recorder.py: a resilient camera recorder. The source can fail and come back; the output
continues with a black picture during the failure.

    recorder.py OUTPUT.mkv [--source DESCRIPTION] [--seconds N] [--fail-at N]
"""
import argparse
import sys

import gi
gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst  # noqa: E402

CAPS = "video/x-raw,format=I420,width=640,height=360,framerate=30/1"


class Recorder:
    # BOOK:init
    def __init__(self, path, source, seconds, fail_at):
        self.source, self.src, self.restarts, self.rc = source, None, 0, 0
        self.loop = GLib.MainLoop()
        # A permanent black input keeps the mixer running and its output format constant.
        self.pipe = Gst.parse_launch(
            f"videotestsrc is-live=true pattern=black ! {CAPS} ! queue ! mix."
            f" compositor name=mix ignore-inactive-pads=true ! {CAPS}"
            " ! x264enc tune=zerolatency speed-preset=veryfast key-int-max=60 ! h264parse"
            f" ! matroskamux ! filesink location={path}")
        self.mix = self.pipe.get_by_name("mix")
        bus = self.pipe.get_bus()
        bus.add_signal_watch()
        bus.connect("message", self.on_message)
        self.add_source()
        GLib.timeout_add_seconds(seconds, self.finish)
        if fail_at:
            GLib.timeout_add_seconds(fail_at, self.simulate_failure)
    # BOOK:end

    # BOOK:source
    def add_source(self):
        print("source: start", flush=True)
        self.src = Gst.parse_bin_from_description(
            f"{self.source} ! videoconvertscale ! {CAPS}"
            " ! queue leaky=downstream max-size-buffers=4",
            True)
        self.pipe.add(self.src)
        self.pad = self.mix.request_pad_simple("sink_%u")
        self.src.get_static_pad("src").link(self.pad)
        self.src.sync_state_with_parent()
        return GLib.SOURCE_REMOVE

    def remove_source(self):
        self.src.set_state(Gst.State.NULL)
        self.mix.release_request_pad(self.pad)
        self.pipe.remove(self.src)
        self.src = None

    def on_message(self, bus, msg):
        if msg.type == Gst.MessageType.EOS:
            self.loop.quit()
        elif msg.type == Gst.MessageType.ERROR:
            err, _ = msg.parse_error()
            if self.src and msg.src.has_as_ancestor(self.src):  # only the source failed
                print(f"source: {err.message} Restart in 1 s", flush=True)
                self.remove_source()
                self.restarts += 1
                GLib.timeout_add_seconds(1, self.add_source)
            else:
                print("fatal:", err.message, file=sys.stderr)
                self.rc = 1
                self.loop.quit()
    # BOOK:end

    def simulate_failure(self):
        e = next(iter(self.src.iterate_sources()))
        e.message_full(Gst.MessageType.ERROR, Gst.ResourceError.quark(), Gst.ResourceError.READ,
                       "Simulated failure.", None, "recorder.py", "simulate_failure", 0)
        return GLib.SOURCE_REMOVE

    def finish(self):
        self.pipe.send_event(Gst.Event.new_eos())
        return GLib.SOURCE_REMOVE

    def run(self):
        self.pipe.set_state(Gst.State.PLAYING)
        try:
            self.loop.run()
        except KeyboardInterrupt:
            self.finish()
            self.loop.run()
        self.pipe.set_state(Gst.State.NULL)
        print(f"finished, {self.restarts} restart(s)")
        return self.rc


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("output")
    ap.add_argument("--source", default="videotestsrc is-live=true pattern=ball")
    ap.add_argument("--seconds", type=int, default=6)
    ap.add_argument("--fail-at", type=int)
    a = ap.parse_args()
    Gst.init(None)
    sys.exit(Recorder(a.output, a.source, a.seconds, a.fail_at).run())
