#!/usr/bin/env python3
"""Check an HLS playlist or a DASH manifest and the media behind it.

    playlist_check.py URL-OR-FILE [--media]     --media: also run ffprobe on the segments
Exit code 1 when an error is found. Standard library only.
"""
import argparse
import json
import re
import subprocess
import sys
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path
from urllib.parse import urljoin

problems = []


def note(level, text):
    problems.append(level)
    print(f"{level:7} {text}")


def fetch(u):
    if "://" in u:
        with urllib.request.urlopen(u, timeout=15) as r:
            return r.read()
    return Path(u).read_bytes()


def join(base, ref):
    return urljoin(base, ref) if "://" in base else str(Path(base).parent / ref)


def attrs(s):
    return {k: v.strip('"') for k, v in re.findall(r'([A-Z0-9-]+)=("[^"]*"|[^,]*)', s)}


def probe(data, *args):
    """Run ffprobe on bytes: an initialization segment followed by a media segment."""
    r = subprocess.run(["ffprobe", "-v", "error", "-of", "json", *args, "-i", "pipe:0"],
                       input=data, capture_output=True)
    return json.loads(r.stdout or b"{}")


# BOOK:hls
def media_playlist(url, media):
    t = fetch(url).decode()
    lines = [x.strip() for x in t.splitlines() if x.strip()]
    if not lines or lines[0] != "#EXTM3U":
        note("ERROR", "the first line is not #EXTM3U")
    tag = {k: v for k, _, v in (x.partition(":") for x in lines if x.startswith("#EXT-X-"))}
    target = int(tag.get("#EXT-X-TARGETDURATION", 0))
    durs = [float(x[8:].split(",")[0]) for x in lines if x.startswith("#EXTINF:")]
    uris = [x for x in lines if not x.startswith("#")]
    version = int(tag.get("#EXT-X-VERSION", 1))
    if not target:
        note("ERROR", "EXT-X-TARGETDURATION is missing")
    for i, d in enumerate(durs):
        if round(d) > target:
            note("ERROR", f"segment {i}: {d:.3f} s, longer than the target duration {target}")
    if len(durs) != len(uris):
        note("ERROR", f"{len(durs)} EXTINF for {len(uris)} segments")
    if "#EXT-X-MAP" in tag and version < 6:
        note("WARNING", f"EXT-X-MAP needs version 6, the playlist says {version}")
    live = "#EXT-X-ENDLIST" not in tag
    if live and sum(durs) < 3 * target:
        note("WARNING", f"live window of {sum(durs):.1f} s: less than three target durations")
    if "#EXT-X-PART-INF" in tag:
        pt = float(attrs(tag["#EXT-X-PART-INF"])["PART-TARGET"])
        hb = float(attrs(tag.get("#EXT-X-SERVER-CONTROL", "")).get("PART-HOLD-BACK", 0))
        if hb < 2 * pt:
            note("ERROR", f"PART-HOLD-BACK {hb} is less than twice PART-TARGET {pt}")
        for x in lines:
            if x.startswith("#EXT-X-PART:") and float(attrs(x)["DURATION"]) > pt + 1e-3:
                note("ERROR", "a part is longer than PART-TARGET")
    print(f"  {len(uris)} segments, {sum(durs):.1f} s, target {target} s, version {version}, "
          f"{'live' if live else 'complete'}")
    keys = []
    if media:
        init = fetch(join(url, attrs(tag["#EXT-X-MAP"])["URI"])) if "#EXT-X-MAP" in tag else b""
        for i, u in enumerate(uris[:5]):
            j = probe(init + fetch(join(url, u)), "-select_streams", "v:0", "-show_entries",
                      "packet=pts_time,flags")
            p = j.get("packets", [])
            if p and "K" not in p[0]["flags"]:
                note("ERROR", f"{u}: does not start with a key frame")
            if p:
                keys.append(round(float(p[0]["pts_time"]), 3))
    return durs, keys


def hls(url, text, media):
    lines = text.splitlines()
    variants = [(attrs(a), b) for a, b in zip(lines, lines[1:])
                if a.startswith("#EXT-X-STREAM-INF:")]
    if not variants:
        return media_playlist(url, media)
    ref = None
    for a, u in sorted(variants, key=lambda v: int(v[0].get("BANDWIDTH", 0))):
        print(f"variant {u}: {int(a.get('BANDWIDTH', 0)) // 1000} kbit/s, "
              f"{a.get('RESOLUTION', 'audio only')}, {a.get('CODECS', 'NO CODECS')}")
        for k in ("BANDWIDTH", "CODECS"):
            if k not in a:
                note("ERROR" if k == "BANDWIDTH" else "WARNING", f"{u}: {k} is missing")
        durs, keys = media_playlist(join(url, u), media)
        if ref and keys != ref[1][:len(keys)]:
            note("ERROR", f"{u}: key frames at {keys}, other variants at {ref[1]}")
        ref = ref or (durs, keys)
# BOOK:end


# BOOK:dash
def seconds(s):
    m = re.fullmatch(r"P(?:(\d+)D)?T?(?:(\d+)H)?(?:(\d+)M)?(?:([\d.]+)S)?", s or "PT0S")
    return sum(float(x or 0) * k for x, k in zip(m.groups(), (86400, 3600, 60, 1)))


def dash(url, text):
    root = ET.fromstring(text)
    q = lambda e, p: e.findall(p, {"d": "urn:mpeg:dash:schema:mpd:2011"})
    dyn = root.get("type", "static") == "dynamic"
    print(f"MPD {'dynamic' if dyn else 'static'}, profiles {root.get('profiles')}")
    for need in ("availabilityStartTime", "publishTime", "minimumUpdatePeriod") if dyn else ():
        if need not in root.attrib:
            note("WARNING", f"dynamic MPD without {need}")
    if dyn and not q(root, "d:UTCTiming"):
        note("WARNING", "no UTCTiming: the client clock must be right")
    for p in q(root, "d:Period"):
        for a in q(p, "d:AdaptationSet"):
            for r in q(a, "d:Representation"):
                st = (q(r, "d:SegmentTemplate") or q(a, "d:SegmentTemplate") or [None])[0]
                size = f"{r.get('width')}x{r.get('height')}" if r.get("width") else "audio"
                rate = int(r.get("bandwidth")) // 1000
                print(f"  representation {r.get('id')}: {rate} kbit/s, {size}, "
                      f"{r.get('codecs') or a.get('codecs')}")
                if st is None:
                    continue
                ts, t, n = int(st.get("timescale", 1)), 0, 0
                for s in q(st, "d:SegmentTimeline/d:S"):
                    if s.get("t") is not None and n and int(s.get("t")) != t:
                        note("ERROR",
                             f"hole of {(int(s.get('t')) - t) / ts:.3f} s in the timeline")
                    t = int(s.get("t", t)) + int(s.get("d")) * (int(s.get("r", 0)) + 1)
                    n += int(s.get("r", 0)) + 1
                first = st.get("initialization", "").replace("$RepresentationID$", r.get("id"))
                fetch(join(url, first))                          # raises when it is missing
                print(f"    {n or 'computed'} segments, time scale {ts}, "
                      f"availabilityTimeOffset {st.get('availabilityTimeOffset', 0)}")
# BOOK:end


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("url")
ap.add_argument("--media", action="store_true")
a = ap.parse_args()
text = fetch(a.url).decode()
(dash if "<MPD" in text else lambda u, t: hls(u, t, a.media))(a.url, text)
print(f"{problems.count('ERROR')} errors, {problems.count('WARNING')} warnings")
sys.exit("ERROR" in problems)
