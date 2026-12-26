"""Render a practical subset of Mermaid to SVG using only Python and Graphviz.

Supported: flowchart/graph, sequenceDiagram, stateDiagram-v2, classDiagram,
packet-beta, xychart-beta and timeline.  The same source blocks render natively
on GitHub/GitLab, so the Markdown stays readable there, and no browser,
Node.js or network access is needed to build the PDF.

An unsupported line raises MermaidError: a diagram is never silently truncated.
"""
import re
import subprocess
from html import escape

FONT = "Liberation Sans, Arimo, Arial, Helvetica, DejaVu Sans, sans-serif"
DOT_FONT = "Liberation Sans"
INK, MUTED, LINE = "#1b2733", "#5b6b7a", "#44576a"
# name: (fill, border)
PALETTE = {
    "default": ("#eef3f8", "#5d7a96"),
    "user": ("#fdf1dc", "#c58a1e"),
    "kernel": ("#e3eefb", "#2f6db3"),
    "hw": ("#e8e9ec", "#5e6673"),
    "good": ("#e2f4e8", "#2c8a4f"),
    "bad": ("#fce6e4", "#c0392b"),
    "sec": ("#efe6fa", "#7447b0"),
    "net": ("#dff3f4", "#1c8088"),
}


class MermaidError(ValueError):
    pass


# ------------------------------------------------------------------ helpers
def text_width(s, size):
    """Approximate Helvetica-metric width of a string."""
    w = 0.0
    for c in s:
        if c in "iljI.,:;'|!":
            w += 0.26
        elif c in "ftr()[]{}/\\- \"*":
            w += 0.33
        elif c in "mwMW@%":
            w += 0.87
        elif c.isupper() or c in "+=<>~&":
            w += 0.67
        else:
            w += 0.545
    return w * size


def split_br(s):
    return [p.strip() for p in re.split(r"<br\s*/?>|\\n", s)]


def unquote(s):
    s = s.strip()
    if len(s) >= 2 and s[0] == s[-1] == '"':
        s = s[1:-1]
    return s.replace("#quot;", '"').replace("#35;", "#").replace("#59;", ";")


def text(x, y, s, size=9, anchor="middle", fill=INK, weight="normal", style="normal"):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-family="{FONT}" font-size="{size}" '
            f'text-anchor="{anchor}" fill="{fill}" font-weight="{weight}" '
            f'font-style="{style}">{escape(s)}</text>')


def wrap(parts, limit):
    """Re-wrap label lines at word boundaries so that none exceeds limit characters."""
    out = []
    for p in parts:
        cur = ""
        for w in p.split(" "):
            if cur and len(cur) + 1 + len(w) > limit:
                out.append(cur)
                cur = w
            else:
                cur = f"{cur} {w}" if cur else w
        out.append(cur)
    return out


def svg_width(svg):
    return float(re.search(r'width="([\d.]+)pt"', svg)[1])


def fit(fn, lines, limits, target):
    """Render with progressively narrower labels until the drawing fits the page."""
    best = None
    for lim in limits:
        svg = fn(lines, lim)
        if best is None or svg_width(svg) < svg_width(best):
            best = svg
        if svg_width(best) <= target:
            break
    return best


def rect(x, y, w, h, fill, stroke, rx=3, extra=""):
    return (f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx}" '
            f'fill="{fill}" stroke="{stroke}" stroke-width="1" {extra}/>')


def line(x1, y1, x2, y2, stroke=LINE, width=1.0, dash=""):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return (f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
            f'stroke="{stroke}" stroke-width="{width}"{d}/>')


def svg_doc(w, h, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w:.0f}pt" height="{h:.0f}pt" '
            f'viewBox="0 0 {w:.1f} {h:.1f}">' + "".join(body) + "</svg>")


def run_dot(src):
    try:
        p = subprocess.run(["dot", "-Tsvg"], input=src.encode(), capture_output=True)
    except FileNotFoundError:
        raise MermaidError("Graphviz 'dot' was not found (run: build_pdf.py --deps)")
    if p.returncode:
        raise MermaidError("dot failed: " + p.stderr.decode()[:400] + "\n" + src)
    out = p.stdout.decode()
    out = out[out.index("<svg"):]
    return out.replace('font-family="Liberation Sans"', f'font-family="{FONT}"')


def q(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def dot_label(s, limit=99):
    return '"' + "\\n".join(p.replace("\\", "\\\\").replace('"', '\\"')
                            for p in wrap(split_br(s), limit)) + '"'


def dot_header(rankdir, extra=""):
    return (f'digraph G {{ rankdir={rankdir}; bgcolor="transparent"; pad=0.05; '
            f'nodesep=0.28; ranksep=0.38; {extra}\n'
            f'graph [fontname="{DOT_FONT}", fontsize=9, fontcolor="{MUTED}"];\n'
            f'node [fontname="{DOT_FONT}", fontsize=9, fontcolor="{INK}", margin="0.11,0.06", height=0.3];\n'
            f'edge [fontname="{DOT_FONT}", fontsize=8, fontcolor="{MUTED}", color="{LINE}", '
            f'arrowsize=0.65, penwidth=1];\n')


# ---------------------------------------------------------------- flowchart
NODE_RE = re.compile(
    r'\s*(?P<id>[A-Za-z_][\w]*)'
    r'(?P<body>\[\(.*?\)\]|\(\[.*?\]\)|\(\(.*?\)\)|\{\{.*?\}\}|\["[^"]*"\]|\("[^"]*"\)|\{"[^"]*"\}'
    r'|\[[^\]]*\]|\([^)]*\)|\{[^}]*\})?'
    r'(?::::(?P<cls>\w+))?\s*')
EDGE_RE = re.compile(r'(?P<op><-->|-->|---|-\.->|-\.-|==>|===|--x)(?:\|(?P<label>[^|]*)\|)?')
SHAPES = [("[(", ")]", "cylinder"), ("([", "])", "pill"), ("((", "))", "circle"),
          ("{{", "}}", "hexagon"), ("[", "]", "box"), ("(", ")", "round"), ("{", "}", "diamond")]


def flowchart(lines, limit=99):
    head = lines[0].split()
    rankdir = {"TD": "TB"}.get(head[1], head[1]) if len(head) > 1 else "TB"
    nodes, order, out, depth, clusters = {}, [], [], 0, 0
    placed = set()

    def node(m):
        nid = m["id"]
        n = nodes.setdefault(nid, {"label": nid, "shape": "box", "cls": "default"})
        if m["body"]:
            for a, b, shape in SHAPES:
                if m["body"].startswith(a) and m["body"].endswith(b):
                    n["label"], n["shape"] = unquote(m["body"][len(a):-len(b)]), shape
                    break
        if m["cls"]:
            if m["cls"] not in PALETTE:
                raise MermaidError(f"unknown class {m['cls']}")
            n["cls"] = m["cls"]
        if nid not in placed:
            placed.add(nid)
            out.append(f"@@{nid}@@")
        return nid

    for ln in lines[1:]:
        if re.match(r"(classDef|style|linkStyle|class|direction)\b", ln):
            continue
        if ln.startswith("subgraph"):
            rest = ln[8:].strip()
            m = re.match(r'(\w+)\s*\[(.*)\]$', rest)
            title = unquote(m[2]) if m else unquote(rest)
            clusters += 1
            depth += 1
            out.append(f'subgraph cluster_{clusters} {{ label={dot_label(title)}; labeljust=l; '
                       f'style="rounded,filled"; fillcolor="#f8fafc"; color="#b9c6d3"; margin=9;')
            continue
        if ln == "end":
            out.append("}")
            depth -= 1
            continue
        m = NODE_RE.match(ln)
        if not m:
            raise MermaidError(f"flowchart: cannot parse: {ln}")
        prev, pos = node(m), m.end()
        while pos < len(ln):
            e = EDGE_RE.match(ln, pos)
            if not e:
                raise MermaidError(f"flowchart: cannot parse edge at '{ln[pos:]}' in: {ln}")
            m = NODE_RE.match(ln, e.end())
            if not m:
                raise MermaidError(f"flowchart: missing target in: {ln}")
            cur, pos, op = node(m), m.end(), e["op"]
            at = []
            if e["label"]:
                at.append("label=" + dot_label(unquote(e["label"]), limit).replace('\\n', ' \\n ').replace('"', '" ', 1)[:-1] + ' "')
            if op.startswith("-."):
                at.append('style=dashed')
            if op.startswith("=="):
                at.append("penwidth=2.2")
            if op in ("---", "-.-", "==="):
                at.append("arrowhead=none")
            if op == "<-->":
                at.append("dir=both")
            if op == "--x":
                at.append(f'arrowhead=tee color="{PALETTE["bad"][1]}"')
            # edges are emitted at top level so they never move a node into a cluster
            order.append(f'{prev} -> {cur} [{" ".join(at)}];')
            prev = cur
    if depth:
        raise MermaidError("flowchart: unbalanced subgraph/end")

    def decl(nid):
        n = nodes[nid]
        fill, border = PALETTE[n["cls"]]
        shape, style = {"box": ("box", "filled"), "round": ("box", "filled,rounded"),
                        "pill": ("box", "filled,rounded"), "diamond": ("diamond", "filled"),
                        "cylinder": ("cylinder", "filled"), "circle": ("circle", "filled"),
                        "hexagon": ("hexagon", "filled")}[n["shape"]]
        extra = ' margin="0.02,0.02"' if shape in ("diamond", "hexagon") else ""
        return (f'{nid} [label={dot_label(n["label"], limit)} shape={shape} style="{style}" '
                f'fillcolor="{fill}" color="{border}"{extra}];')
    body = [decl(x[2:-2]) if x.startswith("@@") else x for x in out]
    tight = "nodesep=0.2; ranksep=0.24;" if limit < 99 else ""
    return run_dot(dot_header(rankdir, tight) + "\n".join(body + order) + "\n}")


# ------------------------------------------------------------ state diagram
def state_diagram(lines, limit=99):
    rankdir, names, edges, starts, notes = "TB", {}, [], 0, []

    def ref(s, is_src):
        nonlocal starts
        s = s.strip()
        if s == "[*]":
            starts += 1
            nid = f"__p{starts}"
            names[nid] = ("start" if is_src else "end", "")
            return nid
        if not re.fullmatch(r"\w+", s):
            raise MermaidError(f"state: bad state name '{s}'")
        names.setdefault(s, ("state", s))
        return s

    for ln in lines[1:]:
        if ln.startswith("direction"):
            rankdir = ln.split()[1]
            continue
        m = re.match(r'state\s+"(.*)"\s+as\s+(\w+)$', ln)
        if m:
            names[m[2]] = ("state", m[1])
            continue
        m = re.match(r"(\[\*\]|\w+)\s*-->\s*(\[\*\]|\w+)\s*(?::\s*(.*))?$", ln)
        if m:
            a, b = ref(m[1], True), ref(m[2], False)
            lab = "label=" + dot_label(" " + m[3] + " ", limit) if m[3] else ""
            edges.append(f"{a} -> {b} [{lab}];")
            continue
        m = re.match(r"(\w+)\s*:\s*(.*)$", ln)
        if m:
            old = names.get(m[1], ("state", m[1]))[1]
            names[m[1]] = ("state", old + "<br/>" + m[2])
            continue
        raise MermaidError(f"state: cannot parse: {ln}")
    out = []
    fill, border = PALETTE["kernel"]
    for nid, (kind, lab) in names.items():
        if kind == "start":
            out.append(f'{nid} [shape=circle width=0.14 height=0.14 fixedsize=true label="" style=filled fillcolor="{INK}"];')
        elif kind == "end":
            out.append(f'{nid} [shape=doublecircle width=0.12 height=0.12 fixedsize=true label="" style=filled fillcolor="{INK}"];')
        else:
            out.append(f'{nid} [shape=box style="rounded,filled" fillcolor="{fill}" color="{border}" label={dot_label(lab)}];')
    return run_dot(dot_header(rankdir, "nodesep=0.45; ranksep=0.45;") + "\n".join(out + edges) + "\n}")


# ------------------------------------------------------------ class diagram
REL_RE = re.compile(r'(\w+)\s*(?:"([^"]*)")?\s*(<\|--|<\|\.\.|\*--|o--|-->|<--|\.\.>|\.\.\|>|--\|>|--|\.\.)\s*'
                    r'(?:"([^"]*)")?\s*(\w+)\s*(?::\s*(.*))?$')


def class_diagram(lines):
    classes, rels, cur, rankdir = {}, [], None, "TB"
    for ln in lines[1:]:
        if cur:
            if ln == "}":
                cur = None
                continue
            m = re.match(r"<<(.*)>>$", ln)
            if m:
                classes[cur]["st"] = m[1]
            else:
                classes[cur]["m" if "(" in ln else "a"].append(ln)
            continue
        if ln.startswith("direction"):
            rankdir = ln.split()[1]
            continue
        m = re.match(r"class\s+(\w+)\s*(\{)?$", ln)
        if m:
            classes.setdefault(m[1], {"a": [], "m": [], "st": ""})
            cur = m[1] if m[2] else None
            continue
        m = REL_RE.match(ln)
        if m:
            for c in (m[1], m[5]):
                classes.setdefault(c, {"a": [], "m": [], "st": ""})
            rels.append(m.groups())
            continue
        raise MermaidError(f"class: cannot parse: {ln}")
    fill, border = PALETTE["kernel"]
    out = []
    for c, d in classes.items():
        st = f'<FONT POINT-SIZE="7.5" COLOR="{MUTED}">&#171;{escape(d["st"])}&#187;</FONT><BR/>' if d["st"] else ""
        rows = f'<TR><TD BGCOLOR="{fill}">{st}<B>{escape(c)}</B></TD></TR>'
        for part in ("a", "m"):
            if d[part]:
                rows += ('<TR><TD ALIGN="LEFT" BALIGN="LEFT" BGCOLOR="white"><FONT POINT-SIZE="8">'
                         + "<BR/>".join(escape(x) for x in d[part]) + "</FONT></TD></TR>")
        out.append(f'"{c}" [shape=plain margin=0 label=<<TABLE BORDER="0" CELLBORDER="1" CELLSPACING="0" '
                   f'CELLPADDING="4" COLOR="{border}">{rows}</TABLE>>];')
    sty = {"<|--": "dir=back arrowtail=empty", "<|..": "dir=back arrowtail=empty style=dashed",
           "*--": "dir=back arrowtail=diamond", "o--": "dir=back arrowtail=odiamond",
           "-->": "arrowhead=vee", "<--": "dir=back arrowtail=vee", "..>": "arrowhead=vee style=dashed",
           "..|>": "arrowhead=empty style=dashed", "--|>": "arrowhead=empty",
           "--": "arrowhead=none", "..": "arrowhead=none style=dashed"}
    for a, ca, op, cb, b, lab in rels:
        at = [sty[op]]
        if lab:
            at.append("label=" + dot_label(" " + lab + " "))
        if ca:
            at.append("taillabel=" + q(" " + ca + " "))
        if cb:
            at.append("headlabel=" + q(" " + cb + " "))
        out.append(f'"{a}" -> "{b}" [{" ".join(at)}];')
    return run_dot(dot_header(rankdir, "nodesep=0.4; ranksep=0.5;") + "\n".join(out) + "\n}")


# ---------------------------------------------------------------- sequence
MSG_RE = re.compile(r"(\w+)\s*(<<-->>|<<->>|-->>|->>|--x|-x|--\)|-\)|-->|->)\s*([+-]?)(\w+)\s*:\s*(.*)$")


def sequence(lines, limit=99):
    parts, items, stack, number = {}, [], [], False
    for ln in lines[1:]:
        m = re.match(r"(participant|actor)\s+(\w+)(?:\s+as\s+(.*))?$", ln)
        if m:
            parts[m[2]] = m[3] or m[2]
            continue
        if ln == "autonumber":
            number = True
            continue
        if re.match(r"(de)?activate\b", ln):
            continue
        m = MSG_RE.match(ln)
        if m:
            for p in (m[1], m[4]):
                parts.setdefault(p, p)
            items.append(("msg", m[1], m[2], m[4], wrap(split_br(m[5]), limit)))
            continue
        m = re.match(r"Note\s+(over|left of|right of)\s+(\w+)(?:\s*,\s*(\w+))?\s*:\s*(.*)$", ln, re.I)
        if m:
            items.append(("note", m[1].lower(), m[2], m[3] or m[2], wrap(split_br(m[4]), limit)))
            continue
        m = re.match(r"(loop|alt|opt|par|critical|break)\s*(.*)$", ln)
        if m:
            stack.append(m[1])
            items.append(("open", m[1], m[2]))
            continue
        m = re.match(r"(else|and|option)\s*(.*)$", ln)
        if m and stack:
            items.append(("else", m[2]))
            continue
        if ln == "end" and stack:
            stack.pop()
            items.append(("close",))
            continue
        raise MermaidError(f"sequence: cannot parse: {ln}")
    if stack:
        raise MermaidError("sequence: missing end")
    ids = list(parts)
    idx = {p: i for i, p in enumerate(ids)}
    heads = [split_br(parts[p]) for p in ids]
    bw = [max(max(text_width(t, 9.5) for t in h) + 18, 62) for h in heads]
    gap = [(bw[i] + bw[i + 1]) / 2 + 14 for i in range(len(ids) - 1)]
    n = 0
    for it in items:   # widen lifeline gaps until every label fits
        if it[0] == "msg":
            a, b = sorted((idx[it[1]], idx[it[3]]))
            need = max(text_width(t, 8.5) for t in it[4]) + (34 if number else 20)
            if a == b:
                if a < len(gap):
                    gap[a] = max(gap[a], need + 26)
                continue
        elif it[0] == "note" and it[1] == "over" and it[2] != it[3]:
            a, b = sorted((idx[it[2]], idx[it[3]]))
            need = max(text_width(t, 8.5) for t in it[4]) - 10
        else:
            continue
        have = sum(gap[a:b])
        if need > have:
            for i in range(a, b):
                gap[i] += (need - have) / (b - a)
    left = 14 + bw[0] / 2
    for it in items:
        if it[0] == "note":
            w = max(text_width(t, 8.5) for t in it[4]) + 14
            if it[1] == "left of" and idx[it[2]] == 0:
                left = max(left, w + 16)
            if it[1] == "over" and it[2] == it[3] and idx[it[2]] == 0:
                left = max(left, w / 2 + 8)
    xs = [left]
    for g in gap:
        xs.append(xs[-1] + g)
    width = xs[-1] + bw[-1] / 2 + 14
    for it in items:
        if it[0] == "msg" and it[1] == it[3]:
            width = max(width, xs[idx[it[1]]] + 34 + max(text_width(t, 8.5) for t in it[4]))
        if it[0] == "note":
            w = max(text_width(t, 8.5) for t in it[4]) + 14
            x = xs[idx[it[2]]]
            if it[1] == "right of":
                width = max(width, x + w + 16)
            if it[1] == "over" and it[2] == it[3]:
                width = max(width, x + w / 2 + 8)
    hh = max(len(h) for h in heads) * 11.5 + 11
    y, body, frames, back = hh + 12, [], [], []
    for it in items:
        if it[0] == "msg":
            _, a, op, b, ls = it
            xa, xb = xs[idx[a]], xs[idx[b]]
            dash = "4 3" if op.startswith("--") or op == "<<-->>" else ""
            n += 1
            bad = "x" in op
            col = PALETTE["bad"][1] if bad else LINE
            if a == b:
                for i, t in enumerate(ls):
                    body.append(text(xa + 28, y + 9 + i * 10.5, t, 8.5, "start"))
                h = max(len(ls) * 10.5, 12)
                body += [line(xa, y + 3, xa + 22, y + 3, col, 1, dash), line(xa + 22, y + 3, xa + 22, y + 3 + h, col, 1, dash),
                         line(xa + 22, y + 3 + h, xa + 6, y + 3 + h, col, 1, dash),
                         f'<polygon points="{xa:.1f},{y+3+h:.1f} {xa+7:.1f},{y+h-.2:.1f} {xa+7:.1f},{y+6.2+h:.1f}" fill="{col}"/>']
                if number:
                    body += number_dot(xa, y + 3, n)
                y += h + 15
                continue
            s = 1 if xb > xa else -1
            for i, t in enumerate(ls):
                xm, tw = (xa + xb) / 2 + (5 * s if number else 0), text_width(t, 8.5)
                body.append(f'<rect x="{xm-tw/2-1:.1f}" y="{y+.5+i*10.5:.1f}" width="{tw+2:.1f}" height="9.6" fill="white"/>')
                body.append(text(xm, y + 8 + i * 10.5, t, 8.5))
            y += len(ls) * 10.5 + 3
            if bad:
                e = xb - 22 * s
                body += [line(xa, y, e, y, col, 1, dash), line(e - 4, y - 4, e + 4, y + 4, col, 1.6), line(e - 4, y + 4, e + 4, y - 4, col, 1.6)]
            else:
                body += [line(xa, y, xb - 6 * s, y, col, 1, dash),
                         f'<polygon points="{xb:.1f},{y:.1f} {xb-7*s:.1f},{y-3.2:.1f} {xb-7*s:.1f},{y+3.2:.1f}" fill="{col}"/>']
                if op.startswith("<<"):
                    body.append(f'<polygon points="{xa:.1f},{y:.1f} {xa+7*s:.1f},{y-3.2:.1f} {xa+7*s:.1f},{y+3.2:.1f}" fill="{col}"/>')
            if number:
                body += number_dot(xa, y, n)
            y += 10
        elif it[0] == "note":
            _, pos, a, b, ls = it
            w = max(text_width(t, 8.5) for t in ls) + 14
            xa, xb = sorted((xs[idx[a]], xs[idx[b]]))
            if pos == "over":
                w = max(w, xb - xa + 30 if a != b else 0)
                x = (xa + xb) / 2 - w / 2
            else:
                x = xa + 7 if pos == "right of" else xa - w - 7
            h = len(ls) * 10.5 + 7
            body.append(rect(x, y, w, h, "#fff8dc", "#d3b85a", 2))
            for i, t in enumerate(ls):
                body.append(text(x + w / 2, y + 11 + i * 10.5, t, 8.5))
            y += h + 8
        elif it[0] == "open":
            frames.append((y, len(frames), []))
            w = text_width(it[1], 8) + 12
            d = 5 + 5 * (len(frames) - 1)
            body += [rect(d, y, w, 13, "#dde6ee", "#8fa3b5", 0), text(d + w / 2, y + 9.5, it[1], 8, weight="bold"),
                     text(d + w + 6, y + 9.5, f"[{it[2]}]" if it[2] else "", 8, "start", MUTED)]
            y += 19
        elif it[0] == "else":
            frames[-1][2].append(y)
            body.append(text(12 + 5 * (len(frames) - 1), y + 10, f"[{it[1]}]", 8, "start", MUTED))
            y += 16
        else:
            y0, d, elses = frames.pop()
            o = 5 + 5 * d
            back.append(rect(o, y0, width - 2 * o, y - y0, "none", "#8fa3b5", 0))
            for e in elses:
                back.append(line(o, e, width - o, e, "#8fa3b5", 0.8, "4 3"))
            y += 9
    top = []
    for i, x in enumerate(xs):
        back.insert(0, line(x, hh, x, y + 4, "#9fb0c0", 0.9, "3 3"))
        fill, border = PALETTE["kernel"]
        for y0 in (0.5, y + 4):
            top.append(rect(x - bw[i] / 2, y0, bw[i], hh - 1, fill, border))
            o = (hh - 1 - len(heads[i]) * 11.5) / 2
            for k, t in enumerate(heads[i]):
                top.append(text(x, y0 + o + 9 + k * 11.5, t, 9.5, weight="bold"))
    return svg_doc(width, y + hh + 5, back + top + body)


def number_dot(x, y, n):
    return [f'<circle cx="{x:.1f}" cy="{y:.1f}" r="5.6" fill="{INK}"/>',
            text(x, y + 2.4, str(n), 6.8, fill="white", weight="bold")]


# ------------------------------------------------------------------ packet
def packet(lines):
    fields, pos = [], 0
    for ln in lines[1:]:
        m = re.match(r'(\d+)(?:-(\d+))?\s*:\s*"(.*)"$', ln)
        if not m:
            raise MermaidError(f"packet: cannot parse: {ln}")
        a, b = int(m[1]), int(m[2] or m[1])
        if a != pos or b < a:
            raise MermaidError(f"packet: field '{m[3]}' starts at {a}, expected {pos}")
        fields.append((a, b, unquote(m[3])))
        pos = b + 1
    cw, rh, x0, y0 = 14.6, 23, 24, 16
    fills = ["#e3eefb", "#dff3f4", "#efe6fa", "#fdf1dc", "#e2f4e8", "#eef3f8"]
    body = []
    for b in range(32):
        if b % 8 in (0, 7) or b % 4 == 0:
            body.append(text(x0 + (b + .5) * cw, y0 - 5, str(b), 7, fill=MUTED))
    for i, (a, b, lab) in enumerate(fields):
        seg = []
        p = a
        while p <= b:
            e = min(b, p // 32 * 32 + 31)
            seg.append((p, e))
            p = e + 1
        mid = max(range(len(seg)), key=lambda k: seg[k][1] - seg[k][0])
        if len(seg) > 2:
            mid = len(seg) // 2
        for k, (p, e) in enumerate(seg):
            x, y, w = x0 + p % 32 * cw, y0 + p // 32 * rh, (e - p + 1) * cw
            body.append(rect(x, y, w, rh, fills[i % len(fills)], "#4d6a85", 0))
            if k == mid:
                size = 8.5
                ls = split_br(lab)
                while size > 5.5 and max(text_width(t, size) for t in ls) > w - 2:
                    size -= .5
                o = -(len(ls) - 1) * size * .55
                for j, t in enumerate(ls):
                    body.append(text(x + w / 2, y + rh / 2 + 3 + o + j * size * 1.1, t, size))
    rows = (pos + 31) // 32
    for r in range(rows):
        body.append(text(x0 - 5, y0 + r * rh + rh / 2 + 3, str(r * 4), 7, "end", MUTED))
    return svg_doc(x0 + 32 * cw + 6, y0 + rows * rh + 4, body)


# ----------------------------------------------------------------- xychart
def xychart(lines):
    xs, ylab, ymin, ymax, series = [], "", 0.0, None, []
    for ln in lines[1:]:
        m = re.match(r"x-axis\s+(?:\"([^\"]*)\"\s+)?\[(.*)\]$", ln)
        if m:
            xs = [unquote(s) for s in m[2].split(",")]
            continue
        m = re.match(r'y-axis\s+"([^"]*)"(?:\s+(-?[\d.]+)\s*-->\s*(-?[\d.]+))?$', ln)
        if m:
            ylab = m[1]
            if m[2]:
                ymin, ymax = float(m[2]), float(m[3])
            continue
        m = re.match(r"(bar|line)\s+\[(.*)\]$", ln)
        if m:
            series.append((m[1], [float(v) for v in m[2].split(",")]))
            continue
        if ln.startswith("title"):
            continue
        raise MermaidError(f"xychart: cannot parse: {ln}")
    if any(len(v) != len(xs) for _, v in series):
        raise MermaidError("xychart: series length differs from the x-axis")
    ymax = ymax or max(max(v) for _, v in series) * 1.1
    w, h, x0, y0 = 440, 170, 46, 14
    Y = lambda v: y0 + h - (v - ymin) / (ymax - ymin) * h
    body = []
    for i in range(6):
        v = ymin + (ymax - ymin) * i / 5
        body += [line(x0, Y(v), x0 + w, Y(v), "#dbe3ea", .7), text(x0 - 5, Y(v) + 2.5, f"{v:g}", 7.5, "end", MUTED)]
    body.append(f'<g transform="rotate(-90 9 {y0+h/2})">{text(9, y0 + h / 2 + 3, ylab, 8, fill=MUTED)}</g>')
    step = w / len(xs)
    nbar = sum(k == "bar" for k, _ in series) or 1
    cols, ib = ["#2f6db3", "#c0392b", "#2c8a4f", "#c58a1e"], 0
    skip = max(1, round(len(xs) / 20))
    for i, s in enumerate(xs):
        if i % skip == 0:
            for k, t in enumerate(split_br(s)):
                body.append(text(x0 + (i + .5) * step, y0 + h + 12 + 9 * k, t, 7.8))
    for j, (kind, vals) in enumerate(series):
        c = cols[j % 4]
        if kind == "bar":
            bwid = step * .62 / nbar
            for i, v in enumerate(vals):
                x = x0 + (i + .19) * step + ib * bwid
                body += [f'<rect x="{x:.1f}" y="{Y(v):.1f}" width="{bwid-1:.1f}" height="{max(0, y0+h-Y(v)):.1f}" fill="{c}"/>',
                         text(x + bwid / 2, Y(v) - 3, f"{v:g}", 7.3)]
            ib += 1
        else:
            pts = " ".join(f"{x0+(i+.5)*step:.1f},{Y(v):.1f}" for i, v in enumerate(vals))
            body.append(f'<polyline points="{pts}" fill="none" stroke="{c}" stroke-width="1.8"/>')
    body.append(line(x0, y0 + h, x0 + w, y0 + h))
    return svg_doc(x0 + w + 8, y0 + h + 14 + 9 * max(len(split_br(s)) for s in xs), body)


# ---------------------------------------------------------------- timeline
def timeline(lines):
    ev = []
    for ln in lines[1:]:
        if ln.startswith("title"):
            continue
        p = [s.strip() for s in ln.split(" : ")]
        if len(p) < 2:
            raise MermaidError(f"timeline: cannot parse: {ln}")
        ev.append((p[0], p[1:]))
    body, y = [], 6
    body.append("")
    for i, (when, what) in enumerate(ev):
        fill, border = list(PALETTE.values())[[2, 7, 6, 1, 5][i % 5]]
        h = max(20, len(what) * 11.5 + 8)
        body += [f'<circle cx="76" cy="{y+h/2:.1f}" r="4" fill="{border}"/>',
                 text(64, y + h / 2 + 3, when, 9.5, "end", weight="bold"),
                 rect(90, y, 380, h, fill, border)]
        for k, t in enumerate(what):
            body.append(text(99, y + (h - len(what) * 11.5) / 2 + 9 + k * 11.5, t, 8.8, "start"))
        y += h + 6
    body[0] = line(76, 6, 76, y - 6, "#9fb0c0", 1.5)
    return svg_doc(476, y, body)


RENDERERS = {"flowchart": flowchart, "graph": flowchart, "sequenceDiagram": sequence,
             "stateDiagram-v2": state_diagram, "classDiagram": class_diagram,
             "packet-beta": packet, "xychart-beta": xychart, "timeline": timeline}


def render(src):
    """Return (title, svg) for one Mermaid block."""
    title = ""
    m = re.match(r"\s*---\s*\n(.*?)\n---\s*\n", src, re.S)
    if m:
        t = re.search(r"^title:\s*(.*)$", m[1], re.M)
        title, src = unquote(t[1]) if t else "", src[m.end():]
    lines = [s.strip() for s in src.splitlines()]
    lines = [s for s in lines if s and not s.startswith("%%")]
    if not lines or lines[0].split()[0] not in RENDERERS:
        raise MermaidError(f"unsupported diagram: {lines[0] if lines else '(empty)'}")
    fn = RENDERERS[lines[0].split()[0]]
    if fn is sequence:
        return title, fit(fn, lines, (99, 44, 36, 30, 25, 21), 520)
    if fn in (flowchart, state_diagram):
        return title, fit(fn, lines, (99, 20, 16, 13), 560)
    return title, fn(lines)
