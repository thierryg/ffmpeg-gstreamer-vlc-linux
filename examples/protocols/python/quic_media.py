#!/usr/bin/env python3
"""Media over QUIC, the idea in one page: one unidirectional stream for each group of pictures.
A late group is abandoned with RESET_STREAM and never blocks the next one. This is not the MoQ
protocol: it shows the transport mechanism that MoQ uses. Needs: pip install aioquic

    quic_media.py cert.pem key.pem
"""
import asyncio
import ssl
import sys
import time

from aioquic.asyncio import QuicConnectionProtocol, connect, serve
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import StreamDataReceived, StreamReset

GROUPS, FRAMES, SIZE = 5, 15, 6000


# BOOK:quic
class Publisher(QuicConnectionProtocol):
    def quic_event_received(self, event):
        if isinstance(event, StreamDataReceived) and event.data == b"SUBSCRIBE live/video":
            self.task = asyncio.ensure_future(self.publish())

    async def publish(self):
        for g in range(GROUPS):
            sid = self._quic.get_next_available_stream_id(is_unidirectional=True)
            for f in range(FRAMES):
                head = g.to_bytes(2, "big") + f.to_bytes(2, "big") \
                    + time.time_ns().to_bytes(8, "big")
                self._quic.send_stream_data(sid, head + bytes(SIZE - 12),
                                             end_stream=f == FRAMES - 1)
                self.transmit()
                if g == 2 and f == 7:                    # this group became too old: abandon it
                    self._quic.reset_stream(sid, error_code=1)
                    self.transmit()
                    break
                await asyncio.sleep(1 / 60)
        await asyncio.sleep(.3)
        self.close()


class Player(QuicConnectionProtocol):
    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.buf, self.delay, self.groups, self.reset = {}, [], set(), 0

    def quic_event_received(self, event):
        if isinstance(event, StreamReset):
            self.reset += 1
        if not isinstance(event, StreamDataReceived):
            return
        b = self.buf.setdefault(event.stream_id, bytearray())
        b += event.data
        while len(b) >= SIZE:                            # streams are byte streams: reassemble
            self.groups.add(int.from_bytes(b[:2], "big"))
            self.delay.append((time.time_ns() - int.from_bytes(b[4:12], "big")) / 1e6)
            del b[:SIZE]
# BOOK:end


async def main(cert, key):
    alpn = ["demo-media"]
    sc = QuicConfiguration(is_client=False, alpn_protocols=alpn)
    sc.load_cert_chain(cert, key)
    server = await serve("127.0.0.1", 4433, configuration=sc, create_protocol=Publisher)
    cc = QuicConfiguration(is_client=True, alpn_protocols=alpn, verify_mode=ssl.CERT_NONE)  # test only
    async with connect("127.0.0.1", 4433, configuration=cc, create_protocol=Player) as p:
        p._quic.send_stream_data(p._quic.get_next_available_stream_id(), b"SUBSCRIBE live/video", True)
        p.transmit()
        await p.wait_closed()
        d = sorted(p.delay)
        print(f"groups {sorted(p.groups)}, frames {len(d)}, streams reset {p.reset}, "
              f"delay p50 {d[len(d)//2]:.2f} ms, max {d[-1]:.2f} ms")
    server.close()

asyncio.run(main(*sys.argv[1:3]))
