#!/usr/bin/env python3
"""record.py URI OUT.flac [LIMIT]: records at real speed. Ctrl-C or LIMIT stops cleanly."""
import signal
import sys

import gi
gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst


# BOOK:bus
def run(pipeline, limit=None):
    """Returns None after the end of stream, or the text of the error."""
    loop, error = GLib.MainLoop(), None

    def stop():
        print("stop: end of stream sent", flush=True)
        pipeline.send_event(Gst.Event.new_eos())
        return GLib.SOURCE_REMOVE

    def on_message(_bus, m):
        nonlocal error
        if m.type == Gst.MessageType.TAG:
            found, title = m.parse_tag().get_string(Gst.TAG_TITLE)
            if found:
                print("title:", title, flush=True)
        elif m.type == Gst.MessageType.ERROR:
            e, debug = m.parse_error()
            error = f"{m.src.get_name()}: {e.message}\n  {debug}"
            loop.quit()
        elif m.type == Gst.MessageType.EOS:
            loop.quit()

    bus = pipeline.get_bus()
    bus.add_signal_watch()                       # "message" arrives in the thread of the loop
    bus.connect("message", on_message)
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGINT, stop)   # not signal.signal()
    if limit:
        GLib.timeout_add(int(limit * 1000), stop)
    pipeline.set_state(Gst.State.PLAYING)
    try:
        loop.run()
    finally:
        pipeline.set_state(Gst.State.NULL)
        bus.remove_signal_watch()
    return error
# BOOK:end


if __name__ == "__main__":
    Gst.init(None)
    if len(sys.argv) < 3:
        sys.exit("usage: record.py URI OUT.flac [LIMIT]")
    p = Gst.parse_launch("uridecodebin3 name=in ! audioconvert ! clocksync"
                         " ! flacenc ! filesink name=out")
    p.get_by_name("in").props.uri = sys.argv[1]
    p.get_by_name("out").props.location = sys.argv[2]
    sys.exit(run(p, float(sys.argv[3]) if len(sys.argv) > 3 else None))
