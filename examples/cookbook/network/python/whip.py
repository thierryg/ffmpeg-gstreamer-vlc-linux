#!/usr/bin/env python3
"""Publish an audio file or stream to a WHIP server, with aiortc.

    whip.py INPUT URL [TOKEN]       INPUT: anything that FFmpeg opens, for example .ogg or .sdp

aiortc has no input for packets that are already encoded: it decodes, then encodes Opus again.
"""

import asyncio
import sys
import urllib.request
from urllib.parse import urljoin

from aiortc import RTCConfiguration, RTCPeerConnection, RTCSessionDescription
from aiortc.contrib.media import MediaPlayer


# BOOK:whip
def request(method, url, token, body=None):
    head = {"Content-Type": "application/sdp"} | (
        {"Authorization": f"Bearer {token}"} if token else {}
    )
    r = urllib.request.Request(url, data=body, headers=head, method=method)
    with urllib.request.urlopen(r, timeout=10) as a:
        return a.read().decode(), a.headers.get("Location", "")


async def publish(source, url, token=""):
    # An empty list is necessary: without it, aiortc contacts a public STUN server.
    pc = RTCPeerConnection(RTCConfiguration(iceServers=[]))
    player = MediaPlayer(source)  # paced: 1 s of file = 1 s of stream
    pc.addTransceiver(player.audio, direction="sendonly")
    ended = asyncio.Event()

    @pc.on("connectionstatechange")
    async def changed():
        print("connection:", pc.connectionState, file=sys.stderr)
        if pc.connectionState in ("failed", "closed"):
            ended.set()

    player.audio.on("ended", ended.set)
    await pc.setLocalDescription(await pc.createOffer())  # waits for all the candidates
    # The HTTP call blocks: keep it out of the event loop, or ICE stops.
    answer, location = await asyncio.to_thread(
        request, "POST", url, token, pc.localDescription.sdp.encode()
    )
    await pc.setRemoteDescription(RTCSessionDescription(answer, "answer"))
    await ended.wait()
    await asyncio.to_thread(request, "DELETE", urljoin(url, location), token)
    await pc.close()


# BOOK:end


if __name__ == "__main__":
    asyncio.run(publish(*sys.argv[1:4])) if len(sys.argv) > 2 else sys.exit(__doc__)
