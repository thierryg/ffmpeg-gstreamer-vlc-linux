#!/usr/bin/env python3
"""hotplug_recover.py: a camera pipeline that survives the disconnection of the camera.

    ./hotplug_recover.py KEY=VALUE [--seconds N] [--sink "ELEMENTS"]
    ./hotplug_recover.py ID_SERIAL_SHORT=SERIAL
    ./hotplug_recover.py ID_PATH=pci-0000:00:14.0-usb-0:2.4:1.0

The camera is selected by a udev property, never by /dev/videoN. When it leaves, the pipeline is
destroyed (the file descriptor must be closed, or the kernel keeps the old number busy).
When it returns, a new pipeline is built on the new node."""

import argparse
import signal
import sys
import time

import gi
import pyudev
import pyudev.glib  # noqa: F401  (GLib integration)

gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst  # noqa: E402


# BOOK:recover
class Recorder:
    BACKOFF = (0.1, 0.2, 0.5, 1, 2, 5)

    def __init__(self, match, sink):
        self.key, _, self.value = match.partition("=")
        self.sink = sink
        self.ctx = pyudev.Context()
        self.pipeline = self.node = None
        self.frames = self.total = self.starts = self.attempt = self.last_total = 0
        self.lost_at = None

    def log(self, text):
        print(f"{time.monotonic() - T0:7.3f} {text}", flush=True)

    def matches(self, dev):
        if dev.get(self.key) != self.value and dev.sys_name != self.value:
            return False
        return ":capture:" in dev.get("ID_V4L_CAPABILITIES", "")  # skip the metadata node

    def find(self):
        for d in self.ctx.list_devices(subsystem="video4linux"):
            if self.matches(d) and d.device_node:
                return d.device_node
        return None

    def start(self):
        if self.pipeline:
            return False
        node = self.find()
        if not node:
            self.log("camera absent, waiting for udev")
            return False
        self.node, self.frames = node, 0
        self.pipeline = Gst.parse_launch(
            f"v4l2src name=src device={node} ! videoconvert ! "
            f"identity name=count signal-handoffs=true ! {self.sink}"
        )
        self.pipeline.get_by_name("count").connect("handoff", self.on_frame)
        bus = self.pipeline.get_bus()
        bus.add_signal_watch()
        bus.connect("message::error", self.on_error)
        self.starts += 1
        self.log(f"start #{self.starts} on {node}")
        if self.pipeline.set_state(Gst.State.PLAYING) == Gst.StateChangeReturn.FAILURE:
            self.stop("cannot start")
            self.retry()
        return False  # GLib: do not call again

    def stop(self, reason):
        if not self.pipeline:
            return
        self.log(f"stop: {reason}, {self.frames} frames from {self.node}")
        self.pipeline.get_bus().remove_signal_watch()
        self.pipeline.set_state(Gst.State.NULL)  # closes the device
        self.pipeline = None
        self.lost_at = time.monotonic()

    def retry(self):
        delay = self.BACKOFF[min(self.attempt, len(self.BACKOFF) - 1)]
        self.attempt += 1
        self.log(f"retry in {delay} s")
        GLib.timeout_add(int(delay * 1000), self.start)

    def on_frame(self, _element, _buffer):  # streaming thread
        self.frames += 1
        self.total += 1
        if self.frames == 1:
            gap = (
                f", {time.monotonic() - self.lost_at:.3f} s without images"
                if self.lost_at
                else ""
            )
            self.log(f"first frame{gap}")
            self.attempt = 0

    def on_error(self, _bus, msg):
        err, _debug = msg.parse_error()
        self.stop(err.message)
        self.retry()  # covers errors without a disconnection

    def on_udev(self, _observer, dev):
        if dev.action == "remove" and dev.device_node == self.node:
            self.log(f"udev: {dev.device_node} removed")
            self.stop("camera disconnected")
        elif dev.action == "add" and self.matches(dev):
            self.log(f"udev: {dev.device_node} added")
            GLib.idle_add(self.start)

    def watchdog(self):
        """A camera can stop sending images without any error: compare the counter every 3 s."""
        if self.pipeline and self.total == self.last_total:
            self.stop("no image for 3 s")
            self.retry()
        self.last_total = self.total
        return True


# BOOK:end


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("match", metavar="KEY=VALUE")
    ap.add_argument("--seconds", type=float)
    ap.add_argument("--sink", default="fakesink sync=false")
    a = ap.parse_args()
    Gst.init(None)
    rec = Recorder(a.match, a.sink)
    monitor = pyudev.Monitor.from_netlink(rec.ctx)
    monitor.filter_by("video4linux")
    observer = pyudev.glib.MonitorObserver(monitor)
    observer.connect("device-event", rec.on_udev)
    monitor.start()  # listen before the first search
    loop = GLib.MainLoop()
    GLib.idle_add(rec.start)
    GLib.timeout_add_seconds(3, rec.watchdog)
    if a.seconds:
        GLib.timeout_add(int(a.seconds * 1000), loop.quit)
    for sig in (signal.SIGINT, signal.SIGTERM):
        GLib.unix_signal_add(GLib.PRIORITY_HIGH, sig, loop.quit)
    loop.run()
    rec.stop("end of the program")
    rec.log(f"total: {rec.total} frames, {rec.starts} starts")
    return 0 if rec.total else 1


T0 = time.monotonic()
if __name__ == "__main__":
    sys.exit(main())
