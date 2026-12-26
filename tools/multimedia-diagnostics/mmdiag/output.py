"""Writers: JSON, YAML, Markdown, HTML, CSV, SVG."""

import csv
import html
import io
import json
import shutil
import subprocess


def to_json(rep):
    return json.dumps(rep, indent=2, ensure_ascii=False) + "\n"


def to_yaml(x, ind=0):
    """A small emitter: every scalar is a JSON scalar, which is valid YAML."""
    pad = "  " * ind
    if isinstance(x, dict) and x:
        out = ""
        for k, v in x.items():
            nested = isinstance(v, (dict, list)) and v
            out += f"{pad}{json.dumps(k)}:" + (
                "\n" + to_yaml(v, ind + 1)
                if nested
                else f" {json.dumps(v, ensure_ascii=False)}\n"
            )
        return out
    if isinstance(x, list) and x:
        out = ""
        for v in x:
            if isinstance(v, (dict, list)) and v:
                out += f"{pad}-\n{to_yaml(v, ind + 1)}"
            else:
                out += f"{pad}- {json.dumps(v, ensure_ascii=False)}\n"
        return out
    return f"{pad}{json.dumps(x, ensure_ascii=False)}\n"


def cell(v):
    if isinstance(v, bool):
        return "yes" if v else "no"
    if isinstance(v, list):
        return (
            ", ".join(
                cell(x) if not isinstance(x, dict) else " ".join(map(str, x.values())) for x in v
            )
            or "-"
        )
    return str(v if v not in (None, "") else "-").replace("|", "/").replace("\n", " ")


def table(rows, cols=None):
    if not rows:
        return "None.\n"
    cols = cols or list(rows[0])
    out = (
        "| "
        + " | ".join(c.replace("_", " ").capitalize() for c in cols)
        + " |\n"
        + "|---" * len(cols)
        + "|\n"
    )
    return out + "".join("| " + " | ".join(cell(r.get(c)) for c in cols) + " |\n" for r in rows)


def pairs(d):
    return (
        table([{"item": k.replace("_", " "), "value": v} for k, v in d.items()])
        if d
        else "Not collected.\n"
    )


# BOOK:sections
def sections(rep):
    """The 17 parts of the report, as (title, Markdown)."""
    d = rep["data"]
    g, a, v, acc = (
        d.get("gpu", {}),
        d.get("audio", {}),
        d.get("video", {}),
        d.get("acceleration", {}),
    )
    libs = {k: x for k, x in d.get("libraries", {}).items() if x}
    drivers = {}
    for x in [*d.get("pci", []), *d.get("usb", []), *g.get("gpus", []), *v.get("v4l2", [])]:
        drivers.setdefault(x["driver"] or "(none or virtual)", set()).add(
            x.get("address") or x.get("interface") or x["node"]
        )
    find = rep["findings"]
    commands = [
        {"command": c, "needs_root": f["needs_root"], "because": f["evidence"][:70]}
        for f in find
        for c in f["commands"]
    ]
    return [
        ("System overview", pairs(d.get("system"))),
        ("Hardware inventory", table(d.get("pci")) + "\n" + table(d.get("usb"))),
        (
            "Driver inventory",
            table([{"driver": k, "devices": sorted(x)} for k, x in sorted(drivers.items())]),
        ),
        (
            "Audio device inventory",
            f"Sound server: {a.get('server') or 'none'}. "
            f"Streams now running in ALSA: {a.get('running_streams', 0)}.\n\n"
            + table(a.get("cards"))
            + "\n"
            + table(a.get("pipewire_nodes"), ["id", "class", "name", "state", "api"]),
        ),
        (
            "Video device inventory",
            table(v.get("v4l2")) + "\n" + table(v.get("media_controllers")),
        ),
        (
            "GPU capabilities",
            table(g.get("gpus")) + "\n" + table(g.get("nvidia")) + "\n" + table(g.get("vulkan")),
        ),
        (
            "Hardware acceleration capabilities",
            table(acc.get("vaapi")) + "\nTests executed:\n\n" + table(acc.get("tests")),
        ),
        (
            "Codec compatibility",
            "*exposed*: announced by the driver. *tested*: executed in this run.\n\n"
            + table(rep["codec_matrix"]),
        ),
        ("GStreamer capabilities", pairs(d.get("gstreamer"))),
        ("FFmpeg capabilities", pairs(d.get("ffmpeg"))),
        ("VLC capabilities", pairs(d.get("vlc"))),
        (
            "Missing dependencies",
            table(rep["missing_commands"])
            + "\nLibraries found: "
            + (", ".join(f"{k} {x}" for k, x in libs.items()) or "none")
            + ".\n",
        ),
        (
            "Detected problems",
            "Hypotheses are starting points, not proofs.\n\n"
            + table(
                [f for f in find if f["area"] != "bottleneck"],
                ["severity", "area", "evidence", "hypothesis"],
            ),
        ),
        (
            "Potential bottlenecks",
            table(
                [f for f in find if f["area"] in ("bottleneck", "bandwidth", "network")],
                ["severity", "evidence", "hypothesis"],
            ),
        ),
        ("Recommended diagnostic commands", table(commands)),
        ("Graphs", "See the SVG file of this report.\n"),
        (
            "Raw data",
            "See the JSON file of this report. Commands with problems:\n\n"
            + table(rep["command_problems"]),
        ),
    ]
# BOOK:end


def to_markdown(rep):
    lv = "; ".join(f"**{k}**: {', '.join(x) or 'nothing'}" for k, x in rep["levels"].items())
    out = f"# Multimedia diagnostic report\n\nMode: {rep['mode']}. Anonymized: {cell(rep['anonymized'])}.\n\n"
    out += f"Discovery levels. {lv}.\n"
    for i, (t, body) in enumerate(sections(rep), 1):
        out += f"\n## {i}. {t}\n\n{body}"
    return out


CSS = """body{font:14px/1.45 sans-serif;max-width:1100px;margin:2em auto;padding:0 1em;color:#1b2733}
h1,h2{color:#12344f}table{border-collapse:collapse;margin:.6em 0;font-size:12.5px}td,th{border:1px solid #c9d4de;
padding:3px 7px;text-align:left;vertical-align:top}th{background:#12344f;color:#fff}.error td:first-child{background:#fce6e4}
.warning td:first-child{background:#fdf1dc}svg{max-width:100%;height:auto}"""


def to_html(rep, svg=""):
    out = [
        f"<!DOCTYPE html><html lang='en'><meta charset='utf-8'><title>Multimedia diagnostic report</title>"
        f"<style>{CSS}</style><h1>Multimedia diagnostic report</h1><p>Mode: {html.escape(rep['mode'])}</p>"
    ]
    for i, (t, body) in enumerate(sections(rep), 1):
        out.append(f"<h2>{i}. {html.escape(t)}</h2>")
        if t == "Graphs" and svg:
            out.append(svg[svg.find("<svg") :])
            continue
        intable = False
        for ln in body.splitlines():
            if ln.startswith("|---"):
                continue
            if ln.startswith("| "):
                c = [html.escape(x.strip()) for x in ln.strip("|").split(" | ")]
                tag = "td" if intable else "th"
                out.append(
                    ("" if intable else "<table>")
                    + f"<tr class='{c[0]}'>"
                    + "".join(f"<{tag}>{x.strip()}</{tag}>" for x in c)
                    + "</tr>"
                )
                intable = True
                continue
            if intable:
                out.append("</table>")
                intable = False
            if ln.strip():
                out.append(f"<p>{html.escape(ln)}</p>")
        if intable:
            out.append("</table>")
    return "\n".join(out) + "</html>\n"


def to_csv(rep):
    """Flat table for a spreadsheet: one line for each scalar value of the report."""
    f = io.StringIO()
    w = csv.writer(f)
    w.writerow(("path", "value"))

    def walk(p, x):
        if isinstance(x, dict):
            for k, v in x.items():
                walk(f"{p}.{k}" if p else k, v)
        elif isinstance(x, list):
            for i, v in enumerate(x):
                walk(f"{p}[{i}]", v)
        else:
            w.writerow((p, x))

    walk("", rep)
    return f.getvalue()


# BOOK:dot
def to_dot(rep):
    d, out = rep["data"], []
    q = lambda s: '"' + str(s).replace("\\", "").replace('"', "'") + '"'
    style = {"hw": "#e8e9ec", "drv": "#e3eefb", "node": "#dff3f4", "srv": "#fdf1dc"}

    def node(i, label, kind):
        out.append(f'{q(i)} [label={q(label)}, fillcolor="{style[kind]}"];')

    def chain(hw, hwl, drv, *ends):
        node(hw, hwl, "hw")
        node("drv " + (drv or "none"), drv or "no driver", "drv")
        out.append(f'{q(hw)} -> {q("drv " + (drv or "none"))};')
        for e in ends:
            node(e, e, "node")
            out.append(f'{q("drv " + (drv or "none"))} -> {q(e)};')

    gpus = {g["pci"]: g["node"] for g in d.get("gpu", {}).get("gpus", [])}
    for p in d.get("pci", []):
        chain(
            p["address"],
            f"{p['name'][:40] or 'PCI'} [{p['id']}]",
            p["driver"],
            *([gpus[p["address"]]] if p["address"] in gpus else []),
        )
    seen = set()
    for u in d.get("usb", []):
        if (u["path"], u["class"]) not in seen:
            seen.add((u["path"], u["class"]))
            chain("usb " + u["path"], f"USB {u['name']} ({u['speed_mbps']} Mbit/s)", u["driver"])
    for v in d.get("video", {}).get("v4l2", []):
        node(v["node"], f"{v['node']} {v['name'][:24]}", "node")
        drv = v["driver"] or "virtual"
        node("drv " + drv, drv, "drv")
        out.append(f'{q("drv " + drv)} -> {q(v["node"])};')
    a = d.get("audio", {})
    for c in a.get("cards", []):
        node(f"card{c['card']}", f"ALSA card {c['card']}: {c['id']}", "node")
        node("drv " + (c["driver"] or "virtual"), c["driver"] or "virtual", "drv")
        out.append(f'{q("drv " + (c["driver"] or "virtual"))} -> "card{c["card"]}";')
        if a.get("server") or a.get("pipewire_nodes"):
            node("server", a.get("server") or "PipeWire", "srv")
            out.append(f'"card{c["card"]}" -> "server";')
    return (
        'digraph hardware { rankdir=LR; ranksep=0.7; node [shape=box, style="rounded,filled", '
        'fontname="Liberation Sans", fontsize=10]; edge [color="#44576a"];\n'
        + "\n".join(dict.fromkeys(out))
        + "\n}\n"
    )
# BOOK:end


def to_svg(rep):
    if not shutil.which("dot"):
        return ""
    return subprocess.run(
        ["dot", "-Tsvg"], input=to_dot(rep), capture_output=True, text=True, timeout=30
    ).stdout
