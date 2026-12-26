#!/usr/bin/env python3
"""Generate the glossary, the bibliography, the API reference, the index terms, and the laboratory
chapter from the files of docs/reference-data/ and labs/.

    ./scripts/build_reference.py

docs/reference-data/<area>-glossary.txt   term: definition
docs/reference-data/<area>-biblio.txt     title, author, URL
docs/reference-data/<area>-index.txt      Entry[!Sub] [= regex | see Other]
docs/reference-data/<area>-api.txt        Markdown tables
"""
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "docs" / "reference-data"
AREAS = {"cookbook1": "Six languages: media", "cookbook2": "Six languages: devices",
         "cookbook3": "Six languages: network",
         "ffmpeg": "FFmpeg", "gstreamer": "GStreamer", "vlc": "LibVLC and VLC", "discovery": "Device enumeration",
         "acceleration": "Acceleration and memory", "observability": "Logging and diagnostics",
         "streaming": "Network protocols", "tools": "Real-time communication and other libraries"}


def lines(kind):
    for f in sorted(DATA.glob(f"*-{kind}.txt")):
        for ln in f.read_text(encoding="utf-8").splitlines():
            if ln.strip() and not ln.startswith(("#", "```")):
                yield f, ln.strip().removeprefix("- ")


def write(name, text):
    f = ROOT / "docs" / name / "README.md"
    f.parent.mkdir(exist_ok=True)
    f.write_text(text.rstrip() + "\n", encoding="utf-8")


def glossary():
    terms = {}
    for _, ln in lines("glossary"):
        t, sep, d = ln.replace("**", "").partition(": ")
        if sep:
            terms.setdefault(re.sub(r"\W|s$", "", re.sub(r"\(.*?\)", "", t)).lower(), (t.strip("`"), d.strip()))
    out, letter = ["# Glossary\n", f"{len(terms)} terms. The index gives the pages where they are used.\n"], ""
    for k in sorted(terms):
        c = k[0].upper() if k[0].isalpha() else "0-9"
        if c != letter:
            letter = c
            out.append(f"\n### {c}\n\n| Term | Definition |\n|---|---|")
        t, d = terms[k]
        out.append(f"| **{t}** | {d.replace('|', '&#124;')} |")
    write("g-glossary", "\n".join(out))
    return len(terms)


GROUPS = [("Standards and RFCs", r"rfc-editor|ietf\.org|itu\.int|iso\.org|w3\.org|ebu\.ch|dashif|etsi|smpte|aomedia|vesa|usb\.org|khronos|jpeg"),
          ("Kernel", r"kernel\.org|lwn\.net|linuxtv|ebpf|bpftrace|iovisor|perf\.wiki"),
          ("FFmpeg", r"ffmpeg|libav"), ("GStreamer", r"gstreamer|gst-"), ("VLC", r"videolan"),
          ("Audio and device services", r"pipewire|alsa|libcamera|wireplumber|jackaudio|pulseaudio|freedesktop"),
          ("Hardware acceleration", r"nvidia|intel|amd|gpuopen|mesa|vulkan|rocm"), ("Tools, bindings, and other projects", r".")]


def bibliography():
    seen, groups = set(), {g: [] for g, _ in GROUPS}
    for _, ln in lines("biblio"):
        m = re.search(r"https?://[^\s,|)>]+", ln)
        if not m or m[0].rstrip("/") in seen:
            continue
        seen.add(m[0].rstrip("/"))
        title = re.sub(r"\]\($|[\[<(|]+$", "", ln[:m.start()].strip()).strip(" ,-|*[").replace("|", ",")
        groups[next(g for g, rx in GROUPS if re.search(rx, m[0].lower()))].append((title, m[0]))
    out = ["# Bibliography\n", f"{len(seen)} references. The documentation of the installed version is the first source: "
           "`man`, `ffmpeg -h`, `gst-inspect-1.0`.\n"]
    for g, items in groups.items():
        if items:
            out.append(f"\n## {g}\n")
            out += [f"- {t}. [{u.split('//')[1].rstrip('/')}]({u})" for t, u in sorted(items, key=lambda x: x[0].lower())]
    write("h-bibliography", "\n".join(out))
    return len(seen)


def api():
    out = ["# API Quick Reference\n", "The functions used in this book, by library. The chapters explain them; "
           "this appendix helps to find a name.\n"]
    for area, title in AREAS.items():
        f = DATA / f"{area}-api.txt"
        if f.is_file():
            t = re.sub(r"^#{1,3} ", "### ", f.read_text(encoding="utf-8").strip(), flags=re.M)
            out.append(f"\n## {title}\n\n{t}\n")
    write("c-api-reference", "\n".join(out))


def index():
    terms = {}
    for _, ln in lines("index"):
        if " see " in ln and " = " not in ln:
            terms.setdefault(ln.lower(), ln)
            continue
        name, _, rx = ln.partition(" = ")
        try:
            re.compile(rx.strip())
        except re.error as e:
            print(f"index: bad expression for {name}: {e}")
            continue
        terms.setdefault(name.strip("` ").lower(), f"{name.strip('` ')}{' = ' + rx.strip() if rx else ''}")
    (ROOT / "docs" / "index.txt").write_text("\n".join(terms[k] for k in sorted(terms)) + "\n", encoding="utf-8")
    return len(terms)


def rfcs(index_file=None):
    """docs/reference-data/rfc.txt + the official index -> e-rfc-reference. The titles are kept in
    rfc-titles.json, so that the index (13 MB) is needed only when a number is new:
        curl -O https://www.rfc-editor.org/rfc-index.xml; build_reference.py rfc-index.xml"""
    cache = DATA / "rfc-titles.json"
    info = json.loads(cache.read_text()) if cache.is_file() else {}
    items = [ln for ln in (DATA / "rfc.txt").read_text(encoding="utf-8").splitlines()
             if ln and not ln.startswith("# ")]
    if index_file:
        ns = {"r": "https://www.rfc-editor.org/rfc-index"}
        num = {ln.split(":")[0] for ln in items}
        info = {}
        for e in ET.parse(index_file).getroot().findall("r:rfc-entry", ns):
            n = e.find("r:doc-id", ns).text[3:].lstrip("0")
            if n in num:
                info[n] = [e.find("r:title", ns).text, e.find("r:date/r:year", ns).text,
                           e.find("r:current-status", ns).text.capitalize(),
                           [d.text[3:].lstrip("0") for d in e.findall("r:obsoleted-by/r:doc-id", ns)]]
        cache.write_text(json.dumps(info, indent=0, sort_keys=True) + "\n")
    out, count = [], 0
    for ln in items:
        if ln.startswith("## "):
            out.append(f"\n{ln}\n\n| RFC | Year | Title | State | Use |\n|---|---|---|---|---|")
            continue
        n, _, use = ln.partition(": ")
        if n not in info:
            print(f"rfc: {n} is not in the index")
            continue
        title, year, state, by = info[n]
        if by:
            state = "Replaced by " + ", ".join(f"[{b}](https://www.rfc-editor.org/rfc/rfc{b})" for b in by)
        out.append(f"| [{n}](https://www.rfc-editor.org/rfc/rfc{n}) | {year} | {title} | {state} | {use} |")
        count += 1
    drafts = """
## Internet-Drafts

A draft is not a standard and changes. State in December 2026.

| Draft | Subject | State |
|---|---|---|
| [draft-ietf-moq-transport](https://datatracker.ietf.org/doc/draft-ietf-moq-transport/) | Media over QUIC Transport | Version 23, working group |
| [draft-ietf-wish-whep](https://datatracker.ietf.org/doc/draft-ietf-wish-whep/) | WHEP | Version 5, evaluation by the area director |
| [draft-pantos-hls-rfc8216bis](https://datatracker.ietf.org/doc/draft-pantos-hls-rfc8216bis/) | HLS, second edition, with low latency | The reference that Apple maintains |
| [draft-sharabayko-srt](https://datatracker.ietf.org/doc/draft-sharabayko-srt/) | SRT | Expired; still the best description |
| [draft-ietf-avtcore-rtp-over-quic](https://datatracker.ietf.org/doc/draft-ietf-avtcore-rtp-over-quic/) | RTP over QUIC | Version 14, expired |
| [draft-ietf-avtcore-rtp-jpegxs-3ed](https://datatracker.ietf.org/doc/draft-ietf-avtcore-rtp-jpegxs-3ed/) | JPEG XS, third edition | Will replace RFC 9134 |
| [draft-ietf-webtrans-http3](https://datatracker.ietf.org/doc/draft-ietf-webtrans-http3/) | WebTransport over HTTP/3 | Working group |

## Standards that are not RFCs

| Standard | Where |
|---|---|
| SMPTE ST 2110, ST 2022, ST 2059 | [smpte.org](https://www.smpte.org/standards/st2110) |
| AES67 | [aes.org](https://www.aes.org/standards/) |
| RIST: VSF TR-06-1, TR-06-2, TR-06-3 | [vsf.tv](https://vsf.tv/) |
| NMOS: IS-04, IS-05, and others | [specs.amwa.tv](https://specs.amwa.tv/nmos/) |
| MPEG-TS: ITU-T H.222.0 | [itu.int](https://www.itu.int/rec/T-REC-H.222.0) |
| H.264, H.265, H.266 | [itu.int](https://www.itu.int/rec/T-REC-H.264) |
| AV1, AV1 in RTP | [aomedia.org](https://aomedia.org/specifications/av1/) |
| DASH-IF guidelines | [dashif.org](https://dashif.org/guidelines/) |
| WebRTC, WebCodecs, WebTransport APIs | [w3.org](https://www.w3.org/TR/webrtc/) |
| TSN: IEEE 802.1AS, 802.1Qbv, IEEE 1722 | [1.ieee802.org](https://1.ieee802.org/tsn/) |
"""
    write("e-rfc-reference", f"""# RFC Reference

The {count} RFCs that concern the protocols, the codecs, and the containers of this book, by subject. Titles and states come from the index of the RFC Editor (December 26, 2026). An RFC never changes: a new number replaces it. Read the current one, but the old number stays in products and in documentation.
""" + "\n".join(out) + "\n" + drafts)
    return count


def repositories():
    """docs/reference-data/repositories.txt: name; URL; description; license -> f-repositories."""
    out, count = [], 0
    for ln in (DATA / "repositories.txt").read_text(encoding="utf-8").splitlines():
        if ln.startswith("## "):
            out.append(f"\n{ln}\n\n| Project | Description | Repository |\n|---|---|---|")
        elif ln and not ln.startswith("#"):
            name, url, text = (x.strip() for x in ln.split(";", 2))
            out.append(f"| **{name}** | {text} | [{url.split('//')[1].removeprefix('github.com/')}]({url}) |")
            count += 1
    write("f-repositories", f"""# Source Repositories

The {count} repositories of the tools, libraries, bindings, servers, and drivers that this book describes. Every address was opened on December 26, 2026. When the address has no host name, it is on GitHub. "Mirror" means that the development happens elsewhere: send your patches there. "Archived" means read-only: do not start a new project with it.
""" + "\n".join(out))
    return count


def laboratories():
    dirs = sorted((ROOT / "labs").glob("LAB-*"), key=lambda d: ("HW" not in d.name, d.name))
    rows = []
    for d in dirs:
        title = re.search(r"^# (.+)$", (d / "README.md").read_text(encoding="utf-8"), re.M)[1]
        runs = [p.name for p in sorted(d.glob("run*.sh"))]
        env = {"run.sh": "Container", "run.gpu.sh": "GPU", "run.vm.sh": "Virtual machine"}
        rows.append(f"| [{d.name}](../../labs/{d.name}/README.md) | {title.partition(': ')[2]} | "
                    f"{', '.join(env.get(r, r) for r in runs) or 'See the text'} |")
    text = f"""# Laboratories

The {len(dirs)} laboratories are directories of the repository. Each one has its source code or uses the programs of `examples/`, a script that runs it, the expected result, and a validation. No laboratory needs a camera or a microphone.

| Script | Command | Environment |
|---|---|---|
| `run.sh` | `tests/run.sh labs/LAB-NAME/run.sh` | Container |
| `run.gpu.sh` | `tests/run.sh labs/LAB-NAME/run.gpu.sh` | Container with the GPUs of the host |
| `run.vm.sh` | `tests/run.sh labs/LAB-NAME/run.vm.sh` | Disposable virtual machine, as root |

| Laboratory | Subject | Environment |
|---|---|---|
""" + "\n".join(rows) + "\n\n" + "\n\n".join(f"<!-- include labs/{d.name}/README.md -->" for d in dirs)
    write("47-laboratories", text)
    return len(dirs)


if __name__ == "__main__":
    api()
    print(f"{glossary()} glossary terms, {bibliography()} references, {index()} index terms, "
          f"{laboratories()} laboratories, {rfcs(*sys.argv[1:2])} RFCs, {repositories()} repositories")
