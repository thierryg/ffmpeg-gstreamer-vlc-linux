#!/usr/bin/env python3
"""MPEG-TS over SRT: libsrt called with ctypes (same contract as srt.c).

srt.py listen PORT LATENCY_MS > out.ts | srt.py call HOST PORT LATENCY_MS < in.ts
"""

import ctypes as C
import ctypes.util
import os
import socket
import struct
import sys
import time

# BOOK:srt
name = next(filter(None, map(ctypes.util.find_library, ("srt-gnutls", "srt-openssl", "srt"))))
srt = C.CDLL(name)  # CDLL releases the GIL during each call
srt.srt_getlasterror_str.restype = C.c_char_p  # the default type is int: 64-bit crash
SRTO_LATENCY, SRTO_PASSPHRASE, SRTO_PBKEYLEN = 23, 26, 27  # values of the enum in srt.h


def check(result, what):
    if result == -1:
        raise OSError(f"{what}: {srt.srt_getlasterror_str().decode()}")
    return result


def make(latency):
    s = check(srt.srt_create_socket(), "socket")
    value = C.c_int(latency)
    check(srt.srt_setsockflag(s, SRTO_LATENCY, C.byref(value), 4), "latency")
    if key := os.environ.get("SRT_PASS", "").encode():
        check(srt.srt_setsockflag(s, SRTO_PASSPHRASE, key, len(key)), "passphrase")
        value.value = 16  # AES-128, announced: srt-tokio refuses "not specified"
        check(srt.srt_setsockflag(s, SRTO_PBKEYLEN, C.byref(value), 4), "key length")
    return s


# BOOK:end


def address(host, port):  # struct sockaddr_in
    return (
        struct.pack("=H", socket.AF_INET)
        + struct.pack("!H", port)
        + socket.inet_aton(host)
        + bytes(8)
    )


# BOOK:listen
def listen(port, latency):
    s, buffer = make(latency), C.create_string_buffer(1316)
    check(srt.srt_bind(s, address("0.0.0.0", port), 16), "bind")
    check(srt.srt_listen(s, 1), "listen")
    c = check(srt.srt_accept(s, None, None), "accept")
    while (n := srt.srt_recvmsg(c, buffer, 1316)) > 0:
        sys.stdout.buffer.write(buffer[:n])


# BOOK:end


def call(host, port, latency):
    s = make(latency)
    check(srt.srt_connect(s, address(host, port), 16), "connect")
    while data := sys.stdin.buffer.read(1316):  # blocks until 1316 bytes, or the end
        check(srt.srt_sendmsg2(s, data, len(data), None), "send")
    time.sleep(latency / 1000 + 0.2)
    srt.srt_close(s)


if __name__ == "__main__":
    srt.srt_startup()
    a = sys.argv[1:]
    if a[:1] == ["call"] and len(a) == 4:
        call(a[1], int(a[2]), int(a[3]))
    elif a[:1] == ["listen"] and len(a) == 3:
        listen(int(a[1]), int(a[2]))
    else:
        sys.exit(__doc__)
    srt.srt_cleanup()
