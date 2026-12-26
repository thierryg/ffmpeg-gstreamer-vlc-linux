#!/usr/bin/env python3
"""SCTP and DCCP with the standard library: partial reliability, streams, congestion control.

    sctp_dccp.py sctp|sctp-pr|dccp recv PORT COUNT
    sctp_dccp.py sctp|sctp-pr|dccp send HOST PORT COUNT       one message each 5 ms

"sctp" delivers everything in order; "sctp-pr" abandons a message after 60 ms and does not wait for
the order. SCTP needs the kernel module sctp, DCCP the module dccp (Linux 6.15 or older).
"""
import socket
import struct
import sys
import time

# BOOK:constants
SOL_SCTP, SCTP_NODELAY, SCTP_DEFAULT_SNDINFO = 132, 3, 34
SCTP_DEFAULT_PRINFO, SCTP_PR_TTL, SCTP_UNORDERED = 114, 0x0010, 1
SOCK_DCCP, IPPROTO_DCCP, SOL_DCCP, DCCP_SOCKOPT_SERVICE = 6, 33, 269, 2
SERVICE = int.from_bytes(b"LIVE", "big")          # DCCP: port + service code


def make(kind):
    if kind == "dccp":
        s = socket.socket(socket.AF_INET, SOCK_DCCP, IPPROTO_DCCP)
        s.setsockopt(SOL_DCCP, DCCP_SOCKOPT_SERVICE, struct.pack("!I", SERVICE))
        return s
    # A one-to-one SCTP socket looks like TCP, but keeps the limits of the messages.
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM, socket.IPPROTO_SCTP)
    s.setsockopt(SOL_SCTP, SCTP_NODELAY, 1)
    if kind == "sctp-pr":
        # struct sctp_sndinfo: stream, flags, protocol identifier, context, association
        info = struct.pack("HHIIi", 0, SCTP_UNORDERED, 0, 0, 0)
        s.setsockopt(SOL_SCTP, SCTP_DEFAULT_SNDINFO, info)
        # struct sctp_default_prinfo (RFC 7496): association, value in milliseconds, policy
        s.setsockopt(SOL_SCTP, SCTP_DEFAULT_PRINFO, struct.pack("iIH2x", 0, 60, SCTP_PR_TTL))
    return s
# BOOK:end


def receive(kind, port, count):
    s = make(kind)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", port))
    s.listen(1)
    s.settimeout(10)
    c, _ = s.accept()
    c.settimeout(3)
    seen, delay = set(), []
    try:
        while data := c.recv(2048):
            seq, sent = struct.unpack("!Id", data[:12])
            seen.add(seq)
            delay.append((time.time() - sent) * 1e3)
    except (TimeoutError, ConnectionError):
        pass
    delay.sort()
    n = len(delay)
    print(f"{kind:8} received {len(seen)}/{count}, delay p50 {delay[n // 2]:.0f} ms, "
          f"p95 {delay[n * 95 // 100]:.0f} ms, max {delay[-1]:.0f} ms")


def send(kind, host, port, count):
    for attempt in range(20):                      # the receiver is perhaps not ready
        s = make(kind)
        try:
            s.connect((host, port))
            break
        except ConnectionRefusedError:
            s.close()
            time.sleep(.3)
    t0 = time.monotonic()
    for seq in range(count):
        time.sleep(max(0, t0 + seq * .005 - time.monotonic()))
        try:
            s.send(struct.pack("!Id", seq, time.time()) + bytes(1000))
        except BlockingIOError:                    # DCCP: the congestion control says "not now"
            pass
    time.sleep(1)
    s.close()


if __name__ == "__main__":
    if sys.argv[2] == "recv":
        receive(sys.argv[1], int(sys.argv[3]), int(sys.argv[4]))
    else:
        send(sys.argv[1], sys.argv[3], int(sys.argv[4]), int(sys.argv[5]))
