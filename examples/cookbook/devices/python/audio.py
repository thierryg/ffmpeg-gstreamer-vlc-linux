#!/usr/bin/env python3
"""audio.py: the PCM devices of ALSA with ctypes, no package. One JSON line for each direction."""
import ctypes as ct
import json

# BOOK:audio
alsa = ct.CDLL("libasound.so.2")
alsa.snd_pcm_format_name.restype = ct.c_char_p          # the default type, int, cuts pointers
alsa.snd_pcm_hw_params_free.argtypes = [ct.c_void_p]


def limits(function, params, *more):
    v = ct.c_uint()
    function(params, ct.byref(v), *more)
    return v.value


def describe(card, name, stream):
    pcm, p, sub = ct.c_void_p(), ct.c_void_p(), ct.c_int()
    if alsa.snd_pcm_open(ct.byref(pcm), name.encode(), stream, 1) < 0:      # 1: non-blocking
        return None
    try:
        alsa.snd_pcm_hw_params_malloc(ct.byref(p))
        alsa.snd_pcm_hw_params_any(pcm, p)
        a = alsa
        return {
            "pcm": name, "card": card, "direction": ("PLAYBACK", "CAPTURE")[stream],
            "channels": [limits(a.snd_pcm_hw_params_get_channels_min, p),
                         limits(a.snd_pcm_hw_params_get_channels_max, p)],
            "rates": [limits(a.snd_pcm_hw_params_get_rate_min, p, ct.byref(sub)),
                      limits(a.snd_pcm_hw_params_get_rate_max, p, ct.byref(sub))],
            "formats": [a.snd_pcm_format_name(f).decode() for f in range(53)
                        if a.snd_pcm_hw_params_test_format(pcm, p, f) == 0]}
    finally:
        alsa.snd_pcm_hw_params_free(p)
        alsa.snd_pcm_close(pcm)
# BOOK:end


def main():
    c = ct.c_int(-1)
    while alsa.snd_card_next(ct.byref(c)) == 0 and c.value >= 0:
        ctl, name, d = ct.c_void_p(), ct.c_char_p(), ct.c_int(-1)
        alsa.snd_card_get_name(c, ct.byref(name))
        if alsa.snd_ctl_open(ct.byref(ctl), b"hw:%d" % c.value, 0) < 0:
            continue
        while alsa.snd_ctl_pcm_next_device(ctl, ct.byref(d)) == 0 and d.value >= 0:
            for stream in (0, 1):
                if r := describe(name.value.decode(), f"hw:{c.value},{d.value}", stream):
                    print(json.dumps(r))
        alsa.snd_ctl_close(ctl)


if __name__ == "__main__":
    main()
