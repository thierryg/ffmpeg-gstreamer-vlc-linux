#!/usr/bin/env python3
"""UDP-Lite (RFC 3828): deliver a datagram whose payload is damaged, protect only its start.

    udplite.py            loopback demonstration
"""
import socket

UDPLITE_SEND_CSCOV, UDPLITE_RECV_CSCOV = 10, 11     # not defined by the socket module
HEADER = 8 + 12                                     # UDP-Lite header + RTP header


def pair():
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDPLITE)
    rx.setsockopt(socket.IPPROTO_UDPLITE, UDPLITE_RECV_CSCOV, HEADER)   # minimum accepted
    rx.bind(("127.0.0.1", 0))
    rx.settimeout(1)
    tx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDPLITE)
    tx.setsockopt(socket.IPPROTO_UDPLITE, UDPLITE_SEND_CSCOV, HEADER)   # checksum coverage
    tx.connect(rx.getsockname())
    return tx, rx


tx, rx = pair()
tx.send(b"\x80\x60" + bytes(10) + b"payload that may contain bit errors")
data = rx.recv(2048)
print(f"received {len(data)} bytes, checksum covers {HEADER} of {len(data) + 8}")
