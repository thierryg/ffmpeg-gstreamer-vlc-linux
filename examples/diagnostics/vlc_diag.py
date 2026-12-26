#!/usr/bin/env python3
"""vlc_diag.py: play a file with LibVLC and report devices, events, statistics, and filtered logs.

./vlc_diag.py FILE [--seconds N] [--hw any|none|vaapi] [--log LEVEL] [--component RE]
"""

import argparse
import ctypes
import json
import re
import sys
import threading
import time

import vlc

LEVELS = {0: "debug", 2: "notice", 3: "warning", 4: "error"}


# BOOK:log
class LogFilter:
    """libvlc_log_set(): the callback runs in VLC threads, and it must not call LibVLC."""

    def __init__(self, instance, level, component):
        self.min = {v: k for k, v in LEVELS.items()}[level]
        self.component = re.compile(component)
        self.counts, self.decoder, self.errors = {}, [], []
        libc = ctypes.CDLL(None)
        get_context = ctypes.CFUNCTYPE(None, ctypes.c_void_p, *[ctypes.c_void_p] * 3)(
            ("libvlc_log_get_context", vlc.dll)
        )

        @vlc.CallbackDecorators.LogCb
        def callback(_data, lvl, ctx, fmt, args):
            buf = ctypes.create_string_buffer(1024)
            libc.vsnprintf(buf, len(buf), fmt, ctypes.cast(args, ctypes.c_void_p))
            text = buf.value.decode(errors="replace")
            mod, src, line = ctypes.c_char_p(), ctypes.c_char_p(), ctypes.c_uint()
            get_context(ctx, ctypes.byref(mod), ctypes.byref(src), ctypes.byref(line))
            module = (mod.value or b"?").decode()
            name = LEVELS.get(lvl, "?")
            self.counts[name] = self.counts.get(name, 0) + 1
            if re.search(
                r"Using .* for hardware decoding|using .*decoder module|codec .* started", text
            ):
                self.decoder.append(f"{module}: {text}")  # the proof of what really decodes
            if lvl >= 4:
                self.errors.append(f"{module}: {text}")
            if lvl >= self.min and self.component.search(module):
                print(
                    json.dumps({"level": name, "component": module, "text": text}),
                    file=sys.stderr,
                )

        self.callback = callback  # keep a reference: ctypes does not
        instance.log_set(callback, None)


# BOOK:end


# BOOK:devices
def audio_outputs(instance, player):
    out = {}
    mods = head = instance.audio_output_list_get()
    while mods:
        m = mods.contents
        devs = d = instance.audio_output_device_list_get(m.name)
        names = []
        while d:
            names.append((d.contents.device or b"").decode())
            d = d.contents.next
        out[m.name.decode()] = names
        if devs:
            vlc.libvlc_audio_output_device_list_release(devs)
        mods = m.next
    vlc.libvlc_audio_output_list_release(head)
    return out


# BOOK:end


# BOOK:main
def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("file")
    ap.add_argument("--seconds", type=float, default=10)
    ap.add_argument("--hw", default="any")
    ap.add_argument("--log", default="error", choices=LEVELS.values())
    ap.add_argument("--component", default=".")
    ap.add_argument("--vout", default="dummy")
    ap.add_argument("--aout", default="adummy")
    a = ap.parse_args()
    inst = vlc.Instance(
        ["--no-video-title-show", f"--avcodec-hw={a.hw}", f"--vout={a.vout}", f"--aout={a.aout}"]
    )
    log = LogFilter(inst, a.log, a.component)
    player, media = inst.media_player_new(), inst.media_new_path(a.file)
    player.set_media(media)
    t0, events, done = time.monotonic(), [], threading.Event()

    def on_event(ev):  # VLC thread: record and leave, never call the player here
        events.append([round(time.monotonic() - t0, 3), str(ev.type).rpartition(".")[2]])
        if ev.type in (
            vlc.EventType.MediaPlayerEndReached,
            vlc.EventType.MediaPlayerEncounteredError,
        ):
            done.set()

    for name in ("Opening", "Playing", "Vout", "EndReached", "EncounteredError", "ESAdded"):
        player.event_manager().event_attach(
            getattr(vlc.EventType, "MediaPlayer" + name), on_event
        )

    rc = player.play()
    finished = done.wait(a.seconds)
    st = vlc.MediaStats()
    media.get_stats(st)
    tracks = [
        {"codec": t.codec.to_bytes(4, "little").decode(errors="replace"), "type": str(t.type)}
        for t in media.tracks_get() or []
    ]
    report = {
        "libvlc": vlc.libvlc_get_version().decode(),
        "started": rc == 0,
        "finished": finished,
        "state": str(player.get_state()),
        "events": events,
        "tracks": tracks,
        "decoder_evidence": log.decoder,
        "stats": {
            k: getattr(st, k)
            for k in (
                "decoded_video",
                "displayed_pictures",
                "lost_pictures",
                "decoded_audio",
                "played_abuffers",
                "lost_abuffers",
                "demux_corrupted",
                "demux_discontinuity",
            )
        },
        "log_counts": log.counts,
        "errors": log.errors[:10],
        "audio_outputs": audio_outputs(inst, player),
    }
    player.stop()
    player.release()
    print(json.dumps(report, indent=2))
    return 0 if st.decoded_video or st.decoded_audio else 1


# BOOK:end


if __name__ == "__main__":
    sys.exit(main())
