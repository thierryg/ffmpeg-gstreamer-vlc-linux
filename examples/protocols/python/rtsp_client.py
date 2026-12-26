#!/usr/bin/env python3
"""Minimal RTSP 1.0 client (RFC 2326): OPTIONS, DESCRIBE, SETUP, PLAY over one TCP connection.
RTP packets are interleaved in the same connection. Prints the dialog and counts the packets.

    rtsp_client.py rtsp://HOST:PORT/path [PACKETS]
"""
import re
import socket
import sys
from urllib.parse import urljoin, urlsplit


class Rtsp:
    def __init__(self, url):
        self.url, u = url, urlsplit(url)
        self.s = socket.create_connection((u.hostname, u.port or 554), timeout=10)
        self.f, self.seq, self.session = self.s.makefile("rb"), 0, None

    # BOOK:request
    def request(self, method, url=None, **headers):
        self.seq += 1
        h = {"CSeq": self.seq, "User-Agent": "rtsp-demo", **headers}
        if self.session:
            h["Session"] = self.session
        msg = f"{method} {url or self.url} RTSP/1.0\r\n" + "".join(
            f"{k.replace('_', '-')}: {v}\r\n" for k, v in h.items()) + "\r\n"
        self.s.sendall(msg.encode())
        print("C->S", msg.split("\r\n")[0])
        while (first := self.f.read(1)) == b"$":            # RTP can arrive between replies
            self.interleaved()
        status = (first + self.f.readline()).decode().strip()
        print("S->C", status)
        r = {}
        while line := self.f.readline().decode().strip():
            k, _, v = line.partition(":")
            r[k.lower()] = v.strip()
        body = self.f.read(int(r.get("content-length", 0))).decode()
        if "session" in r:
            self.session = r["session"].split(";")[0]
        if " 200 " not in status:
            raise SystemExit(f"{method}: {status}")
        return r, body

    def interleaved(self):
        """After '$': channel (1 byte), length (2 bytes), then the RTP or RTCP packet."""
        ch, n = self.f.read(1)[0], int.from_bytes(self.f.read(2), "big")
        return ch, self.f.read(n)
    # BOOK:end


c = Rtsp(sys.argv[1])
want = int(sys.argv[2]) if len(sys.argv) > 2 else 200
c.request("OPTIONS")
h, sdp = c.request("DESCRIBE", Accept="application/sdp")
print("\n".join("  " + x for x in sdp.splitlines() if x[:2] in ("m=", "a=") and "fmtp" not in x))
base = h.get("content-base", c.url.rstrip("/") + "/")
for i, ctl in enumerate(re.findall(r"^m=.*?^a=control:(\S+)", sdp, re.S | re.M)):
    c.request("SETUP", urljoin(base, ctl), Transport=f"RTP/AVP/TCP;unicast;interleaved={2*i}-{2*i+1}")
c.request("PLAY", base, Range="npt=0.000-")
count = {}
while sum(count.values()) < want:
    b = c.f.read(1)
    if b != b"$":
        break
    ch, pkt = c.interleaved()
    count[ch] = count.get(ch, 0) + 1
print("packets by channel (even = RTP, odd = RTCP):", count)
c.request("TEARDOWN", base)
