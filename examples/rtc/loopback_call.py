#!/usr/bin/env python3
"""A complete WebRTC call in one process, with aiortc: signaling, ICE, DTLS, SRTP, statistics.

    loopback_call.py [--seconds 6] [--json FILE] [--sdp]

Two peers exchange an offer and an answer through a function call; a real application uses a
WebSocket or HTTP (WHIP). Video is synthetic. Requires python3-aiortc.
"""
import argparse
import asyncio
import fractions
import json
import time

import av
import numpy as np
from aiortc import RTCConfiguration, RTCPeerConnection, VideoStreamTrack
from aiortc.mediastreams import AudioStreamTrack


class Bars(VideoStreamTrack):
    """640x360, 30 frames/s, a moving bar: something that the encoder must follow."""
    n = 0

    async def recv(self):
        pts, base = await self.next_timestamp()
        img = np.zeros((360, 640, 3), np.uint8)
        img[:, :, 1] = np.linspace(40, 200, 640, dtype=np.uint8)
        x = self.n * 8 % 600
        img[:, x:x + 40] = 255
        self.n += 1
        frame = av.VideoFrame.from_ndarray(img, format="rgb24")
        frame.pts, frame.time_base = pts, base
        return frame


class Tone(AudioStreamTrack):
    """440 Hz, 48 kHz, blocks of 20 ms."""
    n = 0
    start = None

    async def recv(self):
        self.start = self.start or time.time()
        await asyncio.sleep(max(0, self.start + self.n / 48000 - time.time()))
        t = (np.arange(960) + self.n) / 48000
        s = (8000 * np.sin(2 * np.pi * 440 * t)).astype(np.int16)
        frame = av.AudioFrame.from_ndarray(s[None, :], format="s16", layout="mono")
        frame.sample_rate, frame.pts, frame.time_base = 48000, self.n, fractions.Fraction(1, 48000)
        self.n += 960
        return frame


async def main(a):
    # An empty list: no STUN server is contacted. aiortc uses a public one by default.
    alice, bob = (RTCPeerConnection(RTCConfiguration(iceServers=[])) for _ in range(2))
    frames, first, tasks = {"audio": 0, "video": 0}, {}, []
    t0 = time.monotonic()

    async def consume(track):
        while True:                                 # ends with MediaStreamError when the track stops
            await track.recv()
            frames[track.kind] += 1
            first.setdefault(track.kind, time.monotonic() - t0)

    # BOOK:call
    bob.on("track", lambda track: tasks.append(asyncio.ensure_future(consume(track))))
    alice.on("connectionstatechange",
             lambda: print(f"{time.monotonic() - t0:6.3f} s  alice: {alice.connectionState}"))
    chat = alice.createDataChannel("chat")
    bob.on("datachannel", lambda ch: ch.on("message", lambda m: ch.send("echo " + m)))
    chat.on("open", lambda: chat.send("hello"))
    chat.on("message", lambda m: print(f"{time.monotonic() - t0:6.3f} s  data channel: {m}"))

    alice.addTrack(Bars())
    alice.addTrack(Tone())
    await alice.setLocalDescription(await alice.createOffer())      # gathers the ICE candidates
    await bob.setRemoteDescription(alice.localDescription)          # signaling: offer
    await bob.setLocalDescription(await bob.createAnswer())
    await alice.setRemoteDescription(bob.localDescription)          # signaling: answer
    # BOOK:end
    if a.sdp:
        print(alice.localDescription.sdp)
    await asyncio.sleep(a.seconds)

    # BOOK:stats
    report = {}
    for name, pc in (("alice", alice), ("bob", bob)):
        for s in (await pc.getStats()).values():
            if s.type == "outbound-rtp" and name == "alice":
                report[f"{s.kind} sent"] = dict(packets=s.packetsSent,
                                                kbytes=s.bytesSent // 1000)
            elif s.type == "remote-inbound-rtp" and name == "alice":     # RTCP of bob
                report[f"{s.kind} remote report"] = dict(
                    lost=s.packetsLost, jitter=s.jitter,
                    rtt_ms=round((s.roundTripTime or 0) * 1000, 1))
            elif s.type == "inbound-rtp" and name == "bob":
                report[f"{s.kind} received"] = dict(packets=s.packetsReceived, lost=s.packetsLost,
                                                    jitter=s.jitter)
    # BOOK:end
    for kind in frames:
        report[f"{kind} frames"] = dict(decoded=frames[kind], first_after_s=round(first.get(kind, -1), 3))
    for k, v in sorted(report.items()):
        print(f"{k:<22}" + "  ".join(f"{x}={y}" for x, y in v.items()))
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=1)
    await alice.close()
    await bob.close()
    await asyncio.gather(*tasks, return_exceptions=True)
    return 0 if frames["video"] > 20 * a.seconds / 2 and frames["audio"] > 25 * a.seconds else 1


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--seconds", type=float, default=6)
    ap.add_argument("--json")
    ap.add_argument("--sdp", action="store_true")
    raise SystemExit(asyncio.run(main(ap.parse_args())))
