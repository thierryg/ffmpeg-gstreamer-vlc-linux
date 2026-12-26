#!/usr/bin/env python3
"""gst-hwprobe.py: which hardware codecs of GStreamer really work on this machine?

For each hardware encoder and decoder factory: create it, read its caps, then run a short stream
through it and count the output. "listed" and "works" are two different columns.
    gst-hwprobe.py [--json] [--klass Encoder|Decoder]
"""
import argparse
import atexit
import json
import os
import re
import shutil
import sys
import tempfile

import gi
gi.require_version("Gst", "1.0")
from gi.repository import Gst  # noqa: E402

SW_ENC = {"h264": "x264enc speed-preset=ultrafast ! video/x-h264,profile=high",
          "h265": "x265enc speed-preset=ultrafast", "vp8": "vp8enc deadline=1",
          "vp9": "vp9enc deadline=1", "av1": "av1enc cpu-used=8 usage-profile=realtime",
          "jpeg": "jpegenc", "mpeg1": "avenc_mpeg1video", "mpeg2": "avenc_mpeg2video",
          "mpeg4": "avenc_mpeg4"}
CODEC = {"video/x-h264": "h264", "video/x-h265": "h265", "video/x-vp8": "vp8", "video/x-vp9": "vp9",
         "video/x-av1": "av1", "image/jpeg": "jpeg"}
SW_DEC = {"h264": "avdec_h264", "h265": "avdec_h265", "vp8": "vp8dec", "vp9": "vp9dec",
          "av1": "av1dec", "jpeg": "jpegdec"}
PARSE = {"h264": "h264parse", "h265": "h265parse", "av1": "av1parse", "vp9": "vp9parse",
         "jpeg": "jpegparse", "mpeg1": "mpegvideoparse", "mpeg2": "mpegvideoparse",
         "mpeg4": "mpeg4videoparse"}
TMP = tempfile.mkdtemp(prefix="hwprobe-")
atexit.register(shutil.rmtree, TMP, ignore_errors=True)


def template(factory, direction):
    for t in factory.get_static_pad_templates():
        if t.direction == direction:
            return t.get_caps()
    return None


# BOOK:describe
def describe(factory):
    """Codec, memory types and size limits, read from the pad templates of the driver."""
    enc = "Encoder" in factory.get_metadata("klass")
    coded = template(factory, Gst.PadDirection.SRC if enc else Gst.PadDirection.SINK)
    raw = template(factory, Gst.PadDirection.SINK if enc else Gst.PadDirection.SRC)
    info = {"element": factory.get_name(), "rank": factory.get_rank(),
            "role": "encode" if enc else "decode", "codec": "?",
            "profiles": [], "memory": [], "max_width": None}
    text = coded.to_string() if coded else ""   # the same in all versions of the binding
    if text:
        name = re.match(r"[\w/-]+", text)[0]
        info["codec"] = CODEC.get(name, name)
        if name == "video/mpeg":
            info["codec"] = "mpeg" + re.search(r"mpegversion=\(int\)(?:\{ )?(\d)", text)[1]
        m = re.search(r"profile=\(string\)(\{[^}]*\}|[\w-]+)", text)
        info["profiles"] = re.findall(r"[a-z][\w.:-]*", m[1].replace("(string)", "")) if m else []
        m = re.search(r"width=\(int\)\[ (\d+), (\d+) \]", text)
        info["max_width"] = int(m[2]) if m else None
    for i in range(raw.get_size() if raw else 0):
        f = raw.get_features(i).to_string().replace("memory:", "")
        if f not in info["memory"]:
            info["memory"].append(f)
    return info
# BOOK:end


# BOOK:test
def run(description, timeout=15):
    """Run a pipeline to its end. Returns (frames, caps of the sink, error text)."""
    try:
        p = Gst.parse_launch(description)
    except Exception as e:      # GLib.Error: an element does not exist
        return 0, None, str(e)
    n = [0]
    pad = p.get_by_name("out").get_static_pad("sink")
    pad.add_probe(Gst.PadProbeType.BUFFER, lambda *_: (n.__setitem__(0, n[0] + 1),
                                                       Gst.PadProbeReturn.OK)[1])
    p.set_state(Gst.State.PLAYING)
    m = p.get_bus().timed_pop_filtered(timeout * Gst.SECOND,
                                       Gst.MessageType.EOS | Gst.MessageType.ERROR)
    caps = pad.get_current_caps()
    err = None
    if m is None:
        err = "timeout"
    elif m.type == Gst.MessageType.ERROR:
        err = m.parse_error()[0].message
    p.set_state(Gst.State.NULL)
    return n[0], caps, err


def test(info):
    e, codec, n = info["element"], info["codec"], 30
    size = "width=1280,height=720"
    src = f"videotestsrc num-buffers={n} ! video/x-raw,{size},framerate=30/1"
    parse = PARSE.get(codec)
    parse = f" ! {parse}" if parse else ""
    if info["role"] == "encode":    # hardware encoder, software decoder: real output
        desc = f"{src} ! videoconvert ! {e}{parse} ! {SW_DEC.get(codec, 'x')} ! fakesink name=out"
    else:
        sample = f"{TMP}/{codec}.mkv"
        if codec in SW_ENC and not os.path.exists(sample):      # one software encode per codec
            run(f"{src},format=I420 ! {SW_ENC[codec]}{parse} ! matroskamux ! filesink name=out"
                f" location={sample}")
        desc = f"filesrc location={sample} ! matroskademux{parse} ! {e} ! fakesink name=out"
    frames, caps, err = run(desc)
    if (err or frames < n * 0.8) and info["role"] == "encode":    # again, with the format imposed
        frames, caps, err2 = run(desc.replace(size, size + ",format=NV12"))
        info["note"] = "only with format=NV12" if not err2 and frames >= n * 0.8 else ""
        err = err2
    info["works"] = frames >= n * 0.8 and not err
    info["output"] = caps.to_string()[:60] if caps else None
    info["error"] = err
    return info
# BOOK:end


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--klass", choices=["Encoder", "Decoder"])
    a = ap.parse_args()
    Gst.init(None)
    out = []
    for f in Gst.Registry.get().get_feature_list(Gst.ElementFactory):
        k = f.get_metadata("klass") or ""
        if "Hardware" not in k or "Video" not in k or "Codec" not in k or "Parser" in k:
            continue
        if a.klass and a.klass not in k or "alpha" in f.get_name():
            continue
        out.append(test(describe(f)))
    out.sort(key=lambda i: (i["role"], i["codec"], i["element"]))
    if a.json:
        json.dump(out, sys.stdout, indent=1)
        return
    print(f"{'element':<20}{'role':<8}{'codec':<7}{'rank':>5}  {'max':>6} {'works':<6} memory / error")
    for i in out:
        print(f"{i['element']:<20}{i['role']:<8}{i['codec']:<7}{i['rank']:>5}  {i['max_width'] or '-':>6} "
              f"{'yes' if i['works'] else 'NO':<6} {(i.get('note') or ', '.join(i['memory'])) if i['works'] else i['error']}")
    print(f"{len(out)} hardware codecs listed, {sum(i['works'] for i in out)} work")


if __name__ == "__main__":
    main()
