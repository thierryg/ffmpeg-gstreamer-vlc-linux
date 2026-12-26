#!/usr/bin/env python3
"""mmviz: turn multimedia graphs into SVG and PNG, and keep the raw input beside the picture.

mmviz.py gst       -o DIR FILE.dot...         GStreamer graphs (GST_DEBUG_DUMP_DOT_DIR)
mmviz.py gst       -o DIR --launch PIPELINE   run a pipeline and render all its transitions
mmviz.py ffmpeg    -o DIR FILE.json           output of ffmpeg -print_graphs_format json
mmviz.py pipewire  -o DIR [FILE.json]         output of pw-dump (executed if FILE is absent)
mmviz.py media     -o DIR [FILE.dot | /dev/mediaN]   media-ctl --print-dot
mmviz.py hardware  -o DIR [REPORT.json]       report of mmdiag; without it, PCI and USB of sysfs
mmviz.py network   -o DIR FILE.txt            lines "from -> to : label"
mmviz.py diff      -o DIR A.json B.json       two pw-dump snapshots: added green, removed red
"""

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

COLORS = {
    "src": "#e2f4e8",
    "sink": "#fdf1dc",
    "filter": "#e3eefb",
    "hw": "#e8e9ec",
    "gpu": "#efe6fa",
    "stream": "#dff3f4",
    "bad": "#fce6e4",
}
HEAD = (
    'digraph {{ rankdir={dir}; bgcolor="white"; node [shape=box, style="rounded,filled", '
    'fillcolor="#eef3f8", color="#5d7a96", fontname="Liberation Sans", fontsize=10]; '
    'edge [color="#44576a", fontname="Liberation Sans", fontsize=8];\n'
)


def q(s):
    return '"' + str(s).replace("\\", "/").replace('"', "'").replace("\n", "\\n") + '"'


# BOOK:save
def save(outdir, name, dot, raw, ext, engine="dot"):
    """Write NAME.<raw ext> (the original data), NAME.dot, NAME.svg and NAME.png."""
    outdir.mkdir(parents=True, exist_ok=True)
    base = outdir / name
    if ext != "dot":
        base.with_name(name + "." + ext).write_text(raw, encoding="utf-8")
    base.with_name(name + ".dot").write_text(dot, encoding="utf-8")
    for fmt in ("svg", "png"):
        opt = ["-Gdpi=110"] if fmt == "png" else []
        p = subprocess.run(
            [engine, f"-T{fmt}", *opt, "-o", f"{base}.{fmt}"],
            input=dot,
            text=True,
            capture_output=True,
            timeout=120,
        )
        if p.returncode:
            sys.exit(f"mmviz: {engine} failed: {p.stderr.strip()[:300]}")
    print(f"{base}.svg")
# BOOK:end


def run(*argv):
    if not shutil.which(argv[0]):
        sys.exit(f"mmviz: {argv[0]} is not installed")
    p = subprocess.run(argv, capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
    if p.returncode:
        sys.exit(f"mmviz: {' '.join(argv)}: {p.stderr.strip()[:300]}")
    return p.stdout


def gst(a):
    files = [Path(f) for f in a.input]
    if a.launch:
        tmp = tempfile.mkdtemp(prefix="mmviz-")
        env = {**os.environ, "GST_DEBUG_DUMP_DOT_DIR": tmp}
        p = subprocess.run(
            ["gst-launch-1.0", "-q", *shlex.split(a.launch)],
            env=env,
            timeout=60,
            stdin=subprocess.DEVNULL,
        )
        print(f"pipeline exit code: {p.returncode}")
        files = sorted(Path(tmp).glob("*.dot"))
    for f in files:
        t = f.read_text(errors="replace")
        save(a.output, f.stem, t, t, "dot", a.engine)


# BOOK:ffmpeg
def ffmpeg_dot(g):
    """FFmpeg JSON graph: filters are nodes, negotiated formats are edge labels."""
    out = [HEAD.format(dir="LR")]
    node = lambda name: re.sub(r"^G\d+_", "", name)  # the graph prefix is not on every end
    for gr in g["graphs"]:
        for f in gr["filters"]:
            i = node((f.get("filter_outputs") or f.get("filter_inputs"))[0]["filter_id"])
            name = f["filter_name"]
            auto = "auto_" in i
            c = (
                "src"
                if "buffer" == name.lstrip("a")
                else (
                    "sink"
                    if "buffersink" in name
                    else (
                        "gpu"
                        if any(x in name for x in ("vaapi", "cuda", "vulkan", "qsv", "hw"))
                        else "bad" if auto else "filter"
                    )
                )
            )
            label = name + ("\ninserted automatically" if auto else "")
            out.append(f'{q(i)} [label={q(label)}, fillcolor="{COLORS[c]}"];')
            for o in f.get("filter_outputs") or []:
                if o.get("media_type") == "video":
                    t = f"{o.get('format')}\n{o.get('width')}x{o.get('height')}"
                else:
                    rate = str(o.get("time_base") or o.get("sample_rate")).split("/")[-1]
                    t = f"{rate} Hz\n{o.get('channel_layout', '')}"
                out.append(f"{q(i)} -> {q(node(o['dest_filter_id']))} [label={q(t)}];")
    return "\n".join(dict.fromkeys(out)) + "\n}\n"
# BOOK:end


def ffmpeg(a):
    raw = Path(a.input[0]).read_text()
    save(a.output, Path(a.input[0]).stem, ffmpeg_dot(json.loads(raw)), raw, "json", a.engine)


# BOOK:pipewire
def pipewire_model(objs):
    """Nodes, ports and links of a pw-dump, links keyed by (output node, input node)."""
    nodes, ports, links = {}, {}, {}
    for o in objs:
        info = o.get("info") or {}
        p = info.get("props") or {}
        kind = o.get("type", "").rsplit(":", 1)[-1]
        if kind == "Node":
            nodes[o["id"]] = {
                "name": p.get("node.name", "?"),
                "class": p.get("media.class", ""),
                "state": info.get("state", ""),
                "driver": p.get("node.driver") is True,
                "desc": p.get("node.nick")
                or p.get("node.description")
                or p.get("node.name", "?"),
            }
        elif kind == "Port":
            ports[o["id"]] = p.get("audio.channel") or p.get("port.name", "")
        elif kind == "Link":
            k = (info["output-node-id"], info["input-node-id"])
            links.setdefault(k, []).append(
                (info["output-port-id"], info["input-port-id"], info.get("state"))
            )
    return nodes, ports, links


def pipewire_dot(objs, before=None):
    nodes, ports, links = pipewire_model(objs)
    old, _, olinks = pipewire_model(before) if before is not None else (nodes, ports, links)
    out = [HEAD.format(dir="LR")]
    used = {i for k in {**olinks, **links} for i in k}
    for i in sorted({**old, **nodes}):
        if i not in used and "Driver" in (nodes.get(i) or old[i])["name"]:
            continue  # idle Dummy-Driver and Freewheel-Driver
        n = nodes.get(i) or old[i]
        c = (
            "sink"
            if "Sink" in n["class"]
            else (
                "src"
                if "Source" in n["class"]
                else "stream" if n["class"].startswith("Stream") else "hw"
            )
        )
        edge = (
            ""
            if i in nodes and i in old
            else (
                ', penwidth=2.5, color="#2c8a4f"'
                if i in nodes
                else ', penwidth=2.5, color="#c0392b", style="dashed,rounded"'
            )
        )
        label = f"{n['desc'][:34]}\n{n['class'] or 'driver'}, {n['state']}, id {i}"
        out.append(f'n{i} [label={q(label)}, fillcolor="{COLORS[c]}"{edge}];')
    for k in sorted({**olinks, **links}):
        ps = links.get(k) or olinks[k]
        names = ", ".join(sorted(f"{ports.get(x, x)}" for x, _, _ in ps))
        col = (
            ""
            if k in links and k in olinks
            else (
                ', color="#2c8a4f", penwidth=2'
                if k in links
                else ', color="#c0392b", style=dashed'
            )
        )
        out.append(f"n{k[0]} -> n{k[1]} [label={q(names)}{col}];")
    return "\n".join(out) + "\n}\n"
# BOOK:end


def pipewire(a):
    raw = Path(a.input[0]).read_text() if a.input else run("pw-dump")
    save(
        a.output,
        Path(a.input[0]).stem if a.input else "pipewire",
        pipewire_dot(json.loads(raw)),
        raw,
        "json",
        a.engine,
    )


def diff(a):
    x, y = (json.loads(Path(f).read_text()) for f in a.input[:2])
    save(
        a.output,
        "pipewire-diff",
        pipewire_dot(y, x),
        json.dumps({"before": x, "after": y}),
        "json",
        a.engine,
    )


def media(a):
    src = a.input[0] if a.input else "/dev/media0"
    raw = (
        run("media-ctl", "-d", src, "--print-dot")
        if src.startswith("/dev/")
        else Path(src).read_text()
    )
    # media-ctl uses solid bold for active and dashed for possible links: only adapt the colors
    dot = raw.replace("fillcolor=green", f'fillcolor="{COLORS["filter"]}"').replace(
        "fillcolor=yellow", f'fillcolor="{COLORS["sink"]}"'
    )
    save(
        a.output,
        Path(src).stem if not src.startswith("/dev/") else Path(src).name,
        dot,
        raw,
        "raw.dot",
        a.engine,
    )


def hardware(a):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "multimedia-diagnostics"))
    from mmdiag import analyze, collect, output
    from mmdiag.anonymize import anonymize
    from mmdiag.runner import Runner

    if a.input:
        rep = json.loads(Path(a.input[0]).read_text())
    else:
        r = Runner()
        data, _ = collect.collect(r, "quick", {})
        th = {"rcvbuf_errors": 1 << 60, "rmem_max": 0, "low_memory_mib": 0}
        rep = anonymize(analyze.build_report(data, r.log, "quick", th, "1.0"))
    save(a.output, "hardware", output.to_dot(rep), json.dumps(rep, indent=1), "json", a.engine)


def network(a):
    raw = Path(a.input[0]).read_text()
    out = [HEAD.format(dir="LR")]
    for ln in raw.splitlines():
        if "->" in ln and not ln.startswith("#"):
            path, _, label = ln.partition(" : ")
            hop = [h.strip() for h in path.split("->")]
            for x, y in zip(hop, hop[1:]):
                out.append(f"{q(x)} -> {q(y)} [label={q(label.strip())}];")
    save(a.output, Path(a.input[0]).stem, "\n".join(out) + "\n}\n", raw, "txt", a.engine)


KINDS = {
    "gst": gst,
    "ffmpeg": ffmpeg,
    "pipewire": pipewire,
    "media": media,
    "hardware": hardware,
    "network": network,
    "diff": diff,
}


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("kind", choices=KINDS)
    ap.add_argument("input", nargs="*")
    ap.add_argument("-o", "--output", type=Path, default=Path("graphs"))
    ap.add_argument("--launch", help="gst: pipeline description to execute")
    ap.add_argument(
        "--engine", default="dot", choices=("dot", "neato", "fdp", "sfdp", "circo", "twopi")
    )
    a = ap.parse_args()
    need = {"gst": 0 if a.launch else 1, "ffmpeg": 1, "network": 1, "diff": 2}.get(a.kind, 0)
    if len(a.input) < need:
        ap.error(f"{a.kind} needs {need} input file(s)")
    KINDS[a.kind](a)


if __name__ == "__main__":
    main()
