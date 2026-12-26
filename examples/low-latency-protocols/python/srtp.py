#!/usr/bin/env python3
"""SRTP (RFC 3711), AES_CM_128_HMAC_SHA1_80: key derivation, authentication, decryption.

    srtp.py PORT MASTER_BASE64 COUNT OUT     receives SRTP, writes the audio payloads
    srtp.py test                             test vectors of the RFC

Needs the package "cryptography". For learning: use libsrtp in a product.
"""
import base64
import hashlib
import hmac
import socket
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes


# BOOK:srtp
def keystream(key, iv, n):
    e = Cipher(algorithms.AES(key), modes.CTR(iv.to_bytes(16, "big"))).encryptor()
    return e.update(bytes(n))


def derive(master_key, master_salt, label, n):
    """Labels: 0 encryption, 1 authentication, 2 salt; 3, 4, 5 are the same for SRTCP."""
    x = int.from_bytes(master_salt, "big") ^ (label << 48)
    return keystream(master_key, x << 16, n)


class Receiver:
    def __init__(self, master):                       # 16 bytes of key + 14 bytes of salt
        key, salt = master[:16], master[16:30]
        self.enc, self.auth = derive(key, salt, 0, 16), derive(key, salt, 1, 20)
        self.salt = int.from_bytes(derive(key, salt, 2, 14), "big")
        self.roc, self.last = 0, None

    def unprotect(self, packet):
        body, tag = packet[:-10], packet[-10:]
        seq = int.from_bytes(body[2:4], "big")
        roc = self.roc                                # rollover counter: never on the wire
        if self.last is not None and self.last - seq > 0x8000:
            roc += 1
        mac = hmac.new(self.auth, body + roc.to_bytes(4, "big"), hashlib.sha1).digest()[:10]
        if not hmac.compare_digest(mac, tag):
            raise ValueError("authentication failed")
        self.roc, self.last = roc, seq                # only after the check
        ssrc = int.from_bytes(body[8:12], "big")
        head = 12 + 4 * (body[0] & 15)                # the header is authenticated, not encrypted
        iv = self.salt << 16 ^ ssrc << 64 ^ (roc << 16 | seq) << 16
        ks = keystream(self.enc, iv, len(body) - head)
        return body[:head], bytes(a ^ b for a, b in zip(body[head:], ks))
# BOOK:end


def test():
    key, salt = bytes.fromhex("E1F97A0D3E018BE0D64FA32C06DE4139"), bytes.fromhex("0EC675AD498AFEEBB6960B3AABE6")
    assert derive(key, salt, 0, 16).hex().upper() == "C61E7A93744F39EE10734AFE3FF7A087"
    assert derive(key, salt, 2, 14).hex().upper() == "30CBBC08863D8C85D49DB34A9AE1"
    assert derive(key, salt, 1, 20).hex().upper().startswith("CEBE321F6FF7716B6FD4AB49AF256A15")
    print("RFC 3711 key derivation: OK")


def main(port, master, count, out):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", port))
    s.settimeout(8)
    rx, good, bad = Receiver(base64.b64decode(master)), 0, 0
    with open(out, "wb") as f:
        while good < count:
            packet = s.recv(2048)
            if 200 <= packet[1] <= 207:               # SRTCP uses the same port sometimes
                continue
            forged = bytearray(packet)
            forged[20] ^= 1                           # one bit modified by an attacker
            try:
                rx.unprotect(bytes(forged))
            except ValueError:
                bad += 1
            head, payload = rx.unprotect(packet)
            f.write(payload)
            good += 1
    print(f"{good} packets decrypted, {bad} modified packets refused, payload type {head[1] & 127}")


if __name__ == "__main__":
    test() if sys.argv[1] == "test" else main(int(sys.argv[1]), sys.argv[2], int(sys.argv[3]), sys.argv[4])
