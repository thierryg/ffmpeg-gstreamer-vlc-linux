#!/usr/bin/env python3
"""Two WebRTC peers in one process: VP8 video from one to the other, over real ICE, DTLS and SRTP.

The "signaling" is a direct call: in a product it goes through a WebSocket or HTTP (WHIP, WHEP).
    webrtc_loopback.py [SECONDS]
"""
import sys
import gi
gi.require_version("Gst", "1.0")
gi.require_version("GstWebRTC", "1.0")
gi.require_version("GstSdp", "1.0")
from gi.repository import GLib, Gst, GstSdp, GstWebRTC  # noqa: E402

Gst.init(None)
SEND = ("webrtcbin name=w bundle-policy=max-bundle "
        "videotestsrc is-live=true ! video/x-raw,width=640,height=360,framerate=30/1 "
        "! vp8enc deadline=1 keyframe-max-dist=60 target-bitrate=800000 "
        "! rtpvp8pay pt=96 ! application/x-rtp,media=video,encoding-name=VP8,payload=96 ! w.")


# BOOK:signaling
class Peers:
    def __init__(self, seconds):
        self.loop = GLib.MainLoop()
        self.frames = 0
        self.a = Gst.parse_launch(SEND)
        self.b = Gst.Pipeline()
        w = Gst.ElementFactory.make("webrtcbin", "w")
        w.set_property("bundle-policy", GstWebRTC.WebRTCBundlePolicy.MAX_BUNDLE)
        w.set_property("latency", 50)               # jitter buffer, ms
        self.b.add(w)
        self.wa, self.wb = self.a.get_by_name("w"), self.b.get_by_name("w")
        # Each ICE candidate found by one peer is given to the other peer
        self.wa.connect("on-ice-candidate",
                        lambda _, m, c: self.wb.emit("add-ice-candidate", m, c))
        self.wb.connect("on-ice-candidate",
                        lambda _, m, c: self.wa.emit("add-ice-candidate", m, c))
        self.wa.connect("on-negotiation-needed", self.offer)
        self.wb.connect("pad-added", self.on_pad)
        self.wa.connect("notify::ice-connection-state", lambda w, _: print(
            "ICE:", w.get_property("ice-connection-state").value_nick))
        for p in (self.b, self.a):
            p.set_state(Gst.State.PLAYING)
        GLib.timeout_add_seconds(seconds, self.stats)

    def offer(self, _):
        self.wa.emit("create-offer", None, Gst.Promise.new_with_change_func(self.on_offer))

    def on_offer(self, promise):
        reply = promise.get_reply()         # keep a reference: the SDP lives inside the reply
        sdp = reply.get_value("offer")
        print("offer:", [ln for ln in sdp.sdp.as_text().splitlines() if ln.startswith("m=")])
        self.wa.emit("set-local-description", sdp, None)
        self.wb.emit("set-remote-description", self.transfer(sdp), None)
        self.wb.emit("create-answer", None, Gst.Promise.new_with_change_func(self.on_answer))

    def on_answer(self, promise):
        reply = promise.get_reply()         # keep a reference: the SDP lives inside the reply
        sdp = reply.get_value("answer")
        self.wb.emit("set-local-description", sdp, None)
        self.wa.emit("set-remote-description", self.transfer(sdp), None)

    @staticmethod
    def transfer(sdp):
        """What travels between the two machines is text."""
        _, msg = GstSdp.SDPMessage.new_from_text(sdp.sdp.as_text())
        return GstWebRTC.WebRTCSessionDescription.new(sdp.type, msg)
    # BOOK:end

    def on_pad(self, _, pad):
        if pad.direction != Gst.PadDirection.SRC:
            return
        out = Gst.parse_bin_from_description(
            "rtpvp8depay ! vp8dec ! fakesink name=s signal-handoffs=true sync=false", True)
        out.get_by_name("s").connect("handoff", self.on_frame)
        self.b.add(out)
        out.sync_state_with_parent()
        pad.link(out.get_static_pad("sink"))

    def on_frame(self, *_):
        self.frames += 1

    def stats(self):
        self.wb.emit("get-stats", None, Gst.Promise.new_with_change_func(self.on_stats))
        return False

    def on_stats(self, promise):
        r = promise.get_reply()
        for i in range(r.n_fields()):
            s = r.get_value(r.nth_field_name(i))
            if isinstance(s, Gst.Structure) and s.get_name() == "inbound-rtp":
                print("inbound-rtp: packets", s.get_value("packets-received"),
                      "lost", s.get_value("packets-lost"), "jitter", s.get_value("jitter"))
        self.loop.quit()


peers = Peers(int(sys.argv[1]) if len(sys.argv) > 1 else 4)
peers.loop.run()
print("frames decoded by the receiver:", peers.frames)
for p in (peers.a, peers.b):
    p.set_state(Gst.State.NULL)
sys.exit(peers.frames < 30)
