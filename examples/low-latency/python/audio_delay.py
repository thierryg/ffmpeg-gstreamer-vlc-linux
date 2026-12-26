#!/usr/bin/env python3
"""Delay of audio codecs and chains: send a chirp, find it again by cross-correlation.

    audio_delay.py                    measure FFmpeg encoders at several frame sizes
    audio_delay.py REF.wav REC.wav    compare a recording with its reference (loopback cable)
Needs: numpy, ffmpeg.
"""
import subprocess
import sys

import numpy as np

SR = 48000


def chirp():
    t = np.arange(int(.1 * SR)) / SR
    return .5 * np.sin(2 * np.pi * (300 * t + 40000 * t ** 2)) * np.hanning(t.size)


# BOOK:delay
def delay_ms(ref, rec):
    """Position of the maximum of the cross-correlation, computed with an FFT."""
    n = 1 << (len(ref) + len(rec)).bit_length()
    c = np.fft.irfft(np.fft.rfft(rec, n) * np.conj(np.fft.rfft(ref, n)), n)
    k = int(np.argmax(np.abs(c)))
    return (k if k < n / 2 else k - n) / SR * 1000
# BOOK:end


def ff(args, data):
    return subprocess.run(["ffmpeg", "-v", "error", *args], input=data, capture_output=True, check=True).stdout


def wav(path):
    return np.frombuffer(ff(["-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], b""), "<f4")


if len(sys.argv) == 3:
    print(f"{delay_ms(wav(sys.argv[1]), wav(sys.argv[2])):.2f} ms")
    sys.exit()

sig = np.concatenate([np.zeros(SR // 2), chirp(), np.zeros(SR // 2)]).astype("<f4")
raw = ["-f", "f32le", "-ar", str(SR), "-ac", "1"]
print("encoder, frame                 algorithmic delay")
for name, fmt, a in (
        ("Opus 2.5 ms, lowdelay", "opus", ["-c:a", "libopus", "-application", "lowdelay", "-frame_duration", "2.5"]),
        ("Opus 10 ms, lowdelay", "opus", ["-c:a", "libopus", "-application", "lowdelay", "-frame_duration", "10"]),
        ("Opus 20 ms, audio", "opus", ["-c:a", "libopus", "-application", "audio", "-frame_duration", "20"]),
        ("Opus 60 ms, audio", "opus", ["-c:a", "libopus", "-application", "audio", "-frame_duration", "60"]),
        ("AAC-LC, 1024 samples", "adts", ["-c:a", "aac"]),
        ("MP3, 1152 samples", "mp3", ["-c:a", "libmp3lame", "-write_xing", "0"]),
        ("AC-3, 1536 samples", "ac3", ["-c:a", "ac3"])):
    frame = float(a[-1]) if fmt == "opus" else {"adts": 1024, "mp3": 1152, "ac3": 1536}[fmt] / 48
    # skip_manual: keep the priming samples that a file player would remove
    enc = ff([*raw, "-i", "-", *a, "-f", fmt, "-"], sig.tobytes())
    dec = ff(["-flags2", "skip_manual", "-f", {"adts": "aac", "opus": "ogg"}.get(fmt, fmt), "-i", "-", *raw, "-"], enc)
    d = delay_ms(sig, np.frombuffer(dec, "<f4"))
    print(f"{name:26} {d:6.2f} ms + block {frame:5.2f} ms = {d + frame:6.2f} ms")
