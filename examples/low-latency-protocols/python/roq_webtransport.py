#!/usr/bin/env python3
"""RTP over QUIC and WebTransport on one HTTP/3 server (aioquic).

    roq_webtransport.py CERT KEY          runs server and clients, and checks both

RTP over QUIC: each datagram, or each stream, starts with a flow identifier (a QUIC varint).
"""
import asyncio
import ssl
import struct
import sys
import time

from aioquic.asyncio import QuicConnectionProtocol, connect, serve
from aioquic.buffer import Buffer, encode_uint_var
from aioquic.h3.connection import H3_ALPN, H3Connection
from aioquic.h3.events import DatagramReceived, HeadersReceived, WebTransportStreamDataReceived
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import DatagramFrameReceived, ProtocolNegotiated, StreamDataReceived

VIDEO, AUDIO, COUNT = 0, 2, 200


def rtp(pt, seq, ts, payload):
    return struct.pack("!BBHII", 0x80, pt, seq & 0xffff, ts & 0xffffffff, 0x1234) + payload


# BOOK:roq
class RoqReceiver(QuicConnectionProtocol):
    """Audio in datagrams (a late packet is useless), video in one stream per frame."""
    stats = {"audio": 0, "video": 0, "bytes": 0}

    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.streams = {}

    def quic_event_received(self, event):
        if isinstance(event, DatagramFrameReceived):
            b = Buffer(data=event.data)
            if b.pull_uint_var() == AUDIO:
                self.stats["audio"] += b.pull_bytes(12)[1] & 0x7f == 111      # payload type
        elif isinstance(event, StreamDataReceived):
            self.streams.setdefault(event.stream_id, bytearray()).extend(event.data)
            if event.end_stream:
                b = Buffer(data=bytes(self.streams.pop(event.stream_id)))
                assert b.pull_uint_var() == VIDEO
                while not b.eof():                        # length + RTP packet, repeated
                    self.stats["bytes"] += len(b.pull_bytes(b.pull_uint_var()))
                self.stats["video"] += 1


async def roq_send(client):
    for i in range(COUNT):
        client._quic.send_datagram_frame(encode_uint_var(AUDIO)
                                          + rtp(111, i, i * 960, bytes(160)))
        if i % 2 == 0:                                    # 25 frames/s, audio packets of 20 ms
            frame = encode_uint_var(VIDEO)
            for k in range(8):
                p = rtp(96, i * 4 + k, i * 1800, bytes(1100))
                frame += encode_uint_var(len(p)) + p
            sid = client._quic.get_next_available_stream_id(is_unidirectional=True)
            client._quic.send_stream_data(sid, frame, end_stream=True)
        client.transmit()
        await asyncio.sleep(.004)
    await asyncio.sleep(.3)
# BOOK:end


# BOOK:webtransport
class WebTransportServer(QuicConnectionProtocol):
    """Accepts a session on /live and returns each datagram and each stream."""

    def quic_event_received(self, event):
        if isinstance(event, ProtocolNegotiated):
            self.h3 = H3Connection(self._quic, enable_webtransport=True)
        for e in self.h3.handle_event(event):
            if isinstance(e, HeadersReceived):
                h = dict(e.headers)
                ok = h.get(b":protocol") == b"webtransport" and h.get(b":path") == b"/live"
                self.h3.send_headers(e.stream_id, [(b":status", b"200" if ok else b"404")],
                                     end_stream=not ok)
            elif isinstance(e, DatagramReceived):
                self.h3.send_datagram(e.stream_id, e.data)
            elif isinstance(e, WebTransportStreamDataReceived):
                self._quic.send_stream_data(e.stream_id, e.data, e.stream_ended)
        self.transmit()


class WebTransportClient(QuicConnectionProtocol):
    rtt = []

    def start(self):
        self.session = self._quic.get_next_available_stream_id()
        self.accepted = asyncio.get_running_loop().create_future()
        self.h3.send_headers(self.session, [
            (b":method", b"CONNECT"), (b":scheme", b"https"), (b":authority", b"localhost"),
            (b":path", b"/live"), (b":protocol", b"webtransport"),
            (b"origin", b"https://localhost")])
        self.transmit()

    def quic_event_received(self, event):
        if isinstance(event, ProtocolNegotiated):          # now: the settings follow
            self.h3 = H3Connection(self._quic, enable_webtransport=True)
        for e in self.h3.handle_event(event) if hasattr(self, "h3") else []:
            if isinstance(e, HeadersReceived):
                self.accepted.set_result(dict(e.headers)[b":status"])
            elif isinstance(e, DatagramReceived):
                sent = int.from_bytes(e.data[:8], "big")
                self.rtt.append((time.perf_counter_ns() - sent) / 1e6)
# BOOK:end


async def main(cert, key):
    def server_config(alpn, **k):
        c = QuicConfiguration(is_client=False, alpn_protocols=alpn, max_datagram_frame_size=65536, **k)
        c.load_cert_chain(cert, key)
        return c

    def client_config(alpn):
        return QuicConfiguration(is_client=True, alpn_protocols=alpn, max_datagram_frame_size=65536,
                                 verify_mode=ssl.CERT_NONE)      # self-signed certificate of the test

    a = await serve("127.0.0.1", 4450, configuration=server_config(["roq-14"]), create_protocol=RoqReceiver)
    async with connect("127.0.0.1", 4450, configuration=client_config(["roq-14"])) as c:
        await roq_send(c)
    a.close()
    print("RTP over QUIC:", RoqReceiver.stats)
    ok = RoqReceiver.stats["audio"] >= COUNT * .98 and RoqReceiver.stats["video"] == COUNT // 2

    b = await serve("127.0.0.1", 4451, configuration=server_config(H3_ALPN), create_protocol=WebTransportServer)
    async with connect("127.0.0.1", 4451, configuration=client_config(H3_ALPN),
                       create_protocol=WebTransportClient) as c:
        c.start()
        status = await asyncio.wait_for(c.accepted, 5)
        for _ in range(COUNT):
            c.h3.send_datagram(c.session, time.perf_counter_ns().to_bytes(8, "big") + bytes(500))
            c.transmit()
            await asyncio.sleep(.002)
        await asyncio.sleep(.2)
        r = sorted(c.rtt)
        print(f"WebTransport: status {status.decode()}, {len(r)}/{COUNT} datagrams returned, "
              f"round trip p50 {r[len(r) // 2]:.2f} ms")
        ok = ok and status == b"200" and len(r) >= COUNT * .98
    b.close()
    return ok


if __name__ == "__main__":
    sys.exit(0 if asyncio.run(main(*sys.argv[1:3])) else 1)
