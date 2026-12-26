#!/usr/bin/env python3
"""STUN (RFC 8489): discover the public address that a NAT gives to a UDP socket.

    stun.py serve PORT        a reflector for tests
    stun.py HOST PORT         a binding request
"""
import os
import socket
import struct
import sys

COOKIE = 0x2112A442


# BOOK:stun
def request():
    tid = os.urandom(12)
    return struct.pack("!HHI", 0x0001, 0, COOKIE) + tid, tid      # type, length, cookie, id


def mapped_address(msg, tid):
    typ, n, cookie = struct.unpack("!HHI", msg[:8])
    if typ != 0x0101 or cookie != COOKIE or msg[8:20] != tid:
        raise ValueError("not the answer to this request")
    i = 20
    while i < 20 + n:
        a, ln = struct.unpack("!HH", msg[i:i + 4])
        if a == 0x0020:                                             # XOR-MAPPED-ADDRESS
            port, ip = struct.unpack("!HI", msg[i + 6:i + 12])      # IPv4
            return socket.inet_ntoa(struct.pack("!I", ip ^ COOKIE)), port ^ (COOKIE >> 16)
        i += 4 + (ln + 3) // 4 * 4
    raise ValueError("no mapped address")
# BOOK:end


def serve(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("", port))
    msg, (ip, p) = s.recvfrom(1500)
    ipn = struct.unpack("!I", socket.inet_aton(ip))[0]
    at = struct.pack("!HHBBHI", 0x20, 8, 0, 1, p ^ (COOKIE >> 16), ipn ^ COOKIE)
    s.sendto(struct.pack("!HH", 0x0101, len(at)) + msg[4:20] + at, (ip, p))


if sys.argv[1] == "serve":
    serve(int(sys.argv[2]))
else:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(3)
    req, tid = request()
    s.sendto(req, (sys.argv[1], int(sys.argv[2])))
    print("local port", s.getsockname()[1], "is seen as", mapped_address(s.recv(1500), tid))
