#!/usr/bin/env python3
"""Inventory of the multimedia hardware of a Linux machine, read from sysfs and procfs only.

    hwinventory.py                  readable text
    hwinventory.py --format json    one JSON document (also: markdown, csv)
    hwinventory.py --only gpu,video limit the classes: cpu gpu video audio usb

Read-only, no root, no external program. Serial numbers are not printed (--serials to see them).
"""
import argparse
import csv
import io
import json
import os
import platform
import re
import sys
from pathlib import Path

PCI_IDS = ("/usr/share/misc/pci.ids", "/usr/share/hwdata/pci.ids")
CLASSES = ("cpu", "gpu", "video", "audio", "usb")


class Inventory:
    def __init__(self, root="/", serials=False):
        self.root, self.serials, self._ids = Path(root), serials, None

    def read(self, p, default=""):
        try:
            return (p if isinstance(p, Path) else self.root / p).read_text(errors="replace").strip()
        except OSError:
            return default

    def pci_name(self, ven, dev):
        if self._ids is None:
            self._ids, cur = {}, None
            text = next((self.read(Path(f)) for f in PCI_IDS if Path(f).is_file()), "")
            for ln in text.splitlines():
                if m := re.match(r"([0-9a-f]{4})  (.+)", ln):
                    cur = m[1]
                    self._ids[cur] = m[2]
                elif cur and (m := re.match(r"\t([0-9a-f]{4})  (.+)", ln)):
                    self._ids[cur, m[1]] = m[2]
                elif ln.startswith("C "):
                    break
        return " ".join(x for x in (self._ids.get(ven), self._ids.get((ven, dev))) if x)

    # BOOK:identity
    def identity(self, dev):
        """Follow a class device to its bus device: driver, bus, IDs, name."""
        if not dev.exists():                        # v4l2loopback and other software devices
            return {"driver": None, "bus": "virtual", "id": None, "name": None, "address": None}
        dev = Path(os.path.realpath(dev))
        out = {"driver": None, "bus": None, "id": None, "name": None, "address": dev.name}
        for d in [dev, *dev.parents]:
            if d == self.root / "sys/devices":
                break
            if not out["driver"] and (d / "driver").exists():
                out["driver"] = os.path.basename(os.path.realpath(d / "driver"))
            bus = os.path.basename(os.path.realpath(d / "subsystem")) if (d / "subsystem").exists() else ""
            if bus == "pci":
                ven, did = (self.read(d / f)[2:] for f in ("vendor", "device"))
                return out | {"bus": "pci", "id": f"{ven}:{did}", "address": d.name,
                              "name": self.pci_name(ven, did) or None}
            if bus == "usb" and (d / "idVendor").exists():
                return out | {"bus": "usb", "id": f"{self.read(d / 'idVendor')}:{self.read(d / 'idProduct')}",
                              "address": d.name, "speed_mbit": self.read(d / "speed"),
                              "name": self.read(d / "product") or None}
            if bus == "platform" and not out["bus"]:
                out |= {"bus": "platform", "address": d.name,
                        "id": self.read(d / "of_node/compatible").split("\0")[0] or None}
        return out
    # BOOK:end

    def cpu(self):
        t = self.read("proc/cpuinfo")
        flags = set((re.search(r"^(?:flags|Features)\s*: (.*)$", t, re.M) or ["", ""])[1].split())
        simd = [n for n in ("mmx", "sse", "sse2", "pni", "ssse3", "sse4_1", "sse4_2", "avx", "avx2", "avx512f",
                            "avx512bw", "asimd", "asimddp", "sve", "sve2") if n in flags]
        name = (re.search(r"^model name\s*: (.*)$", t, re.M) or ["", platform.machine()])[1]
        return [{"name": name, "threads": len(re.findall(r"^processor\s*:", t, re.M)),
                 "simd": ["sse3" if s == "pni" else s for s in simd]}]

    def gpu(self):
        out = []
        for r in sorted((self.root / "sys/class/drm").glob("renderD*")):
            g = self.identity(r / "device") | {"node": f"/dev/dri/{r.name}"}
            d = Path(os.path.realpath(r / "device"))
            g["card"] = next((c.name for c in sorted((d / "drm").glob("card*"))), None)
            g["engines"] = sorted(e.name for e in (d / "drm" / (g["card"] or "-") / "engine").glob("*"))
            g["outputs"] = {c.name.split("-", 1)[1]: self.read(c / "status")
                            for c in sorted((d / "drm" / (g["card"] or "-")).glob("card*-*"))}
            if vram := self.read(d / "mem_info_vram_total"):
                g["vram_bytes"] = int(vram)
            g["accessible"] = os.access(g["node"], os.R_OK | os.W_OK)
            out.append(g)
        return out

    def video(self):
        out = []
        for v in sorted((self.root / "sys/class/video4linux").glob("*"), key=lambda p: (len(p.name), p.name)):
            out.append(self.identity(v / "device") | {
                "node": f"/dev/{v.name}", "label": self.read(v / "name"), "index": self.read(v / "index"),
                "accessible": os.access(f"/dev/{v.name}", os.R_OK | os.W_OK)})
        return out

    def audio(self):
        out = []
        for c in sorted((self.root / "sys/class/sound").glob("card*")):
            pcm = sorted(p.name for p in Path(os.path.realpath(c)).glob("pcmC*"))
            n = c.name[4:]
            out.append(self.identity(c / "device") | {
                "card": int(n), "label": self.read(c / "id"),
                "playback": [p for p in pcm if p.endswith("p")], "capture": [p for p in pcm if p.endswith("c")],
                "codec": sorted({m for f in (self.root / f"proc/asound/card{n}").glob("codec*")
                                 for m in re.findall(r"^Codec: (.*)$", self.read(f), re.M)})})
        return out

    def usb(self):
        names = {"01": "audio", "0e": "video", "10": "audio/video"}
        out = []
        for d in sorted((self.root / "sys/bus/usb/devices").glob("*-*")):
            if ":" in d.name:
                continue
            kinds = {names[c] for i in d.glob(f"{d.name}:*") if (c := self.read(i / "bInterfaceClass")) in names}
            if kinds:
                e = {"id": f"{self.read(d / 'idVendor')}:{self.read(d / 'idProduct')}", "address": d.name,
                     "name": self.read(d / "product"), "speed_mbit": self.read(d / "speed"), "classes": sorted(kinds)}
                if self.serials:
                    e["serial"] = self.read(d / "serial")
                out.append(e)
        return out

    def collect(self, only=CLASSES):
        return {"schema": 1, "kernel": platform.release(), "arch": platform.machine(),
                **{c: getattr(self, c)() for c in only}}


def flat(v):
    if isinstance(v, dict):
        return ", ".join(f"{k}: {x}" for k, x in v.items())
    if isinstance(v, (list, tuple)):
        return " ".join(map(str, v))
    return "" if v is None else str(v)


def render(data, fmt):
    if fmt == "json":
        return json.dumps(data, indent=1) + "\n"
    tables = {k: v for k, v in data.items() if isinstance(v, list) and v}
    if fmt == "csv":
        f = io.StringIO()
        w = csv.writer(f)
        w.writerow(["class", "item", "property", "value"])
        for k, rows in tables.items():
            for i, r in enumerate(rows):
                w.writerows([k, i, p, flat(v)] for p, v in r.items())
        return f.getvalue()
    out = [f"Kernel {data['kernel']}, {data['arch']}", ""]
    for k, rows in tables.items():
        if fmt == "markdown":
            cols = list(dict.fromkeys(c for r in rows for c in r))
            out += [f"## {k}", "", "| " + " | ".join(cols) + " |", "|---" * len(cols) + "|"]
            out += ["| " + " | ".join(flat(r.get(c)).replace("|", "/") for c in cols) + " |" for r in rows] + [""]
        else:
            for r in rows:
                head = r.get("node") or r.get("card", "") if k != "audio" else f"card {r['card']}"
                out.append(f"[{k}] {head or ''} {r.get('label') or r.get('name') or r.get('address')}".replace("  ", " "))
                out += [f"    {p}: {flat(v)}" for p, v in r.items() if flat(v)]
    return "\n".join(out) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--format", choices=["text", "json", "markdown", "csv"], default="text")
    ap.add_argument("--only", default=",".join(CLASSES))
    ap.add_argument("--serials", action="store_true", help="include USB serial numbers (private data)")
    a = ap.parse_args(argv)
    only = a.only.split(",")
    if bad := set(only) - set(CLASSES):
        ap.error(f"unknown class: {', '.join(sorted(bad))}")
    sys.stdout.write(render(Inventory(serials=a.serials).collect(only), a.format))
    return 0


if __name__ == "__main__":
    sys.exit(main())
