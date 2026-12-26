#!/usr/bin/env python3
"""Play a file without a window with python-vlc: tracks, events in a queue, statistics.

    pip install python-vlc        (or: apt install python3-vlc)
    vlc_player.py FILE
"""
import ctypes
import queue
import sys
import vlc


# BOOK:main
def main(path):
    inst = vlc.Instance("--quiet", "--vout=vdummy", "--aout=adummy")
    media = inst.media_new(path)

    events = queue.Queue()
    media.event_manager().event_attach(
        vlc.EventType.MediaParsedChanged, lambda ev: events.put("parsed"))
    media.parse_with_options(vlc.MediaParseFlag.local, 5000)
    events.get(timeout=6)
    print("duration", media.get_duration(), "ms")
    for t in media.tracks_get() or []:
        text = vlc.libvlc_media_get_codec_description(t.type, t.codec).decode()
        if t.type == vlc.TrackType.video:
            # The C structure has a union here. python-vlc 3.0.21203 declares three separate
            # pointers: the only valid one is in the first field, "audio".
            v = ctypes.cast(t.audio, ctypes.POINTER(vlc.VideoTrack)).contents
            text += f", {v.width}x{v.height}"
        elif t.type == vlc.TrackType.audio:
            text += f", {t.audio.contents.rate} Hz"
        print("track", t.id, text)

    player = inst.media_player_new()
    player.set_media(media)
    em = player.event_manager()
    for name in ("Playing", "EndReached", "EncounteredError"):
        # Callbacks run in a LibVLC thread: only put a value in the queue
        em.event_attach(getattr(vlc.EventType, "MediaPlayer" + name),
                        lambda ev, n: events.put(n), name)
    player.play()
    while (ev := events.get(timeout=30)) == "Playing":
        print("event", ev)
    print("event", ev)
    st = vlc.MediaStats()
    media.get_stats(st)
    print(f"decoded {st.decoded_video}, displayed {st.displayed_pictures},",
          f"lost {st.lost_pictures}")
    player.stop()
    player.release()
    media.release()
    inst.release()
    return ev != "EndReached"
# BOOK:end


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]) if len(sys.argv) == 2 else __doc__)
