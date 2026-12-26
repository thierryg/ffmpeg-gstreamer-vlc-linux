#!/usr/bin/env python3
"""Read an HLS or DASH manifest, choose a rendition, download the latest segments.

manifest.py URL KBPS COUNT OUT      KBPS: measured throughput; 80 % of it is used
"""

import re
import sys
import urllib.request
import xml.etree.ElementTree as ET
from urllib.parse import urljoin

NS = {"m": "urn:mpeg:dash:schema:mpd:2011"}


def get(url):
    with urllib.request.urlopen(url, timeout=10) as r:
        return r.read()


# BOOK:choose
def choose(renditions, kbps):
    """The best rendition below 80 % of the throughput, otherwise the smallest one."""
    fits = [r for r in renditions if r[0] <= kbps * 800]
    return max(fits) if fits else min(renditions)


# BOOK:end


def hls(url, text, kbps):
    lines = text.split()
    if "#EXT-X-STREAM-INF" in text:  # multivariant playlist
        found = re.findall(r"#EXT-X-STREAM-INF:(?:.*,)?BANDWIDTH=(\d+).*\n([^#\s].*)", text)
        rate, uri = choose([(int(b), u.strip()) for b, u in found], kbps)
        url = urljoin(url, uri)
        lines = get(url).decode().split()
    else:
        rate = 0
    init = re.findall(r'#EXT-X-MAP:URI="([^"]+)"', " ".join(lines))
    media = [x for x in lines if not x.startswith("#")]
    return rate, [urljoin(url, u) for u in init + media], len(init)


# BOOK:parse
def dash(url, text, kbps):
    period = ET.fromstring(text).find("m:Period", NS)  # a real player handles all of them
    sets = period.findall("m:AdaptationSet", NS)
    video = next(a for a in sets if a.find("m:Representation[@width]", NS) is not None)
    reps = {int(r.get("bandwidth")): r for r in video.findall("m:Representation", NS)}
    rate = choose([(b,) for b in reps], kbps)[0]
    t = reps[rate].find("m:SegmentTemplate", NS)  # it can be inherited from the parent
    t = video.find("m:SegmentTemplate", NS) if t is None else t
    count = sum(int(s.get("r", 0)) + 1 for s in t.findall("m:SegmentTimeline/m:S", NS))
    first = int(t.get("startNumber", 1))

    def name(pattern, n=0):
        pattern = pattern.replace("$RepresentationID$", reps[rate].get("id"))
        digits = lambda m: str(n).zfill(int(m[1] or 1))
        return urljoin(url, re.sub(r"\$Number(?:%0(\d+)d)?\$", digits, pattern))

    media = [name(t.get("media"), first + i) for i in range(count)]
    return rate, [name(t.get("initialization"))] + media, 1


# BOOK:end


def main(url, kbps, count, out):
    text = get(url).decode()
    rate, urls, init = (hls if text.startswith("#EXTM3U") else dash)(url, text, int(kbps))
    chosen = urls[:init] + urls[init:][-int(count) :]  # initialization + the live edge
    data = b"".join(map(get, chosen))
    with open(out, "wb") as f:
        f.write(data)
    print(f"rendition {rate} bit/s, {len(chosen) - init} of {len(urls) - init} segments, "
          f"{len(data)} bytes")


if __name__ == "__main__":
    main(*sys.argv[1:]) if len(sys.argv) == 5 else sys.exit(__doc__)
