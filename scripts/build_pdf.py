#!/usr/bin/env python3
"""Build the Linux multimedia encyclopedia: Markdown sources -> one PDF.

    ./scripts/build_pdf.py               build pdf/linux-multimedia.pdf
    ./scripts/build_pdf.py --check       validate sources, links and diagrams only
    ./scripts/build_pdf.py --sync        refresh code listings, README outline and diagrams/
    ./scripts/build_pdf.py --deps        print the install command for this distribution
    ./scripts/build_pdf.py --only 07,08  build a draft with selected chapters

Requirements: Python 3.8+, WeasyPrint, markdown-it-py, Pygments, Pillow, Graphviz.
"""
import argparse
import base64
import datetime
import json
import os
import re
import shutil
import sys
import time
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "docs"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import mermaid_svg  # noqa: E402

DEPS = {
    "debian": "sudo apt install python3 weasyprint python3-markdown-it python3-pygments python3-pil graphviz fonts-liberation fonts-dejavu-core",
    "fedora": "sudo dnf install python3 weasyprint python3-markdown-it-py python3-pygments python3-pil graphviz liberation-fonts dejavu-sans-mono-fonts",
    "rhel": "sudo dnf install python3-pip pango graphviz liberation-fonts dejavu-sans-mono-fonts   # then the venv below",
    "arch": "sudo pacman -S python python-weasyprint python-markdown-it-py python-pygments graphviz ttf-liberation ttf-dejavu",
    "gentoo": "sudo emerge dev-python/weasyprint dev-python/markdown-it-py dev-python/pygments media-gfx/graphviz media-fonts/liberation-fonts media-fonts/dejavu",
    "suse": "sudo zypper install python3-pip pango graphviz liberation-fonts dejavu-fonts   # then the venv below",
    "alpine": "sudo apk add python3 weasyprint py3-markdown-it-py py3-pygments graphviz font-liberation font-dejavu",
}
VENV = ("python3 -m venv .venv && .venv/bin/pip install -r scripts/requirements.txt\n"
        "    .venv/bin/python scripts/build_pdf.py")


def distro_family():
    info = {}
    try:
        for ln in Path("/etc/os-release").read_text().splitlines():
            k, _, v = ln.partition("=")
            info[k] = v.strip().strip('"')
    except OSError:
        pass
    ids = [info.get("ID", "")] + info.get("ID_LIKE", "").split()
    alias = {"ubuntu": "debian", "linuxmint": "debian", "centos": "rhel", "rocky": "rhel", "almalinux": "rhel",
             "opensuse": "suse", "sles": "suse", "opensuse-leap": "suse", "opensuse-tumbleweed": "suse"}
    for i in ids:
        i = alias.get(i, i)
        if i in DEPS:
            return i
    return None


def print_deps():
    fam = distro_family()
    for k in ([fam] if fam else DEPS):
        print(f"[{k}]\n    {DEPS[k]}")
    print(f"[any distribution, virtual environment]\n    {VENV}")


def chapter_file(name):
    return SRC / name / "README.md"


INCLUDE = re.compile(r"^<!-- include (\S+) -->$", re.M)


def read_chapter(name):
    """Markdown of a chapter; '<!-- include PATH -->' inserts a file with its headings demoted.
    Relative links of the inserted file are rewritten to be relative to the chapter."""
    def inc(m):
        f = ROOT / m[1]
        base = os.path.relpath(f.parent, chapter_file(name).parent)
        parts = re.split(r"(^```.*?^```$)", f.read_text(encoding="utf-8"), flags=re.S | re.M)
        for i in range(0, len(parts), 2):
            parts[i] = re.sub(r"^#", "##", parts[i], flags=re.M)
            parts[i] = re.sub(r"(\]\()(?![a-z]+:|#)([^)]+\))", lambda k: f"{k[1]}{base}/{k[2]}", parts[i])
        return "".join(parts)
    return INCLUDE.sub(inc, chapter_file(name).read_text(encoding="utf-8"))


def listing(path, tag):
    """A whole file, or the lines between 'BOOK:tag' and 'BOOK:end' markers."""
    t = (ROOT / path).read_text(encoding="utf-8")
    if not tag:
        return "".join(ln for ln in t.splitlines(True) if "BOOK:" not in ln)
    out, on = [], False
    for ln in t.splitlines(True):
        if f"BOOK:{tag}" in ln:
            on = True
        elif "BOOK:end" in ln:
            on = False
        elif on and "BOOK:" not in ln:
            out.append(ln)
    if not out:
        raise ValueError(f"{path}: no region BOOK:{tag}")
    return "".join(out)


def sync_outline():
    """Write the book outline (parts, chapters, sections) between the markers of README.md."""
    meta = json.loads((SRC / "book.json").read_text(encoding="utf-8"))

    def entry(name, label):
        text = re.sub(r"^```.*?^```$", "", read_chapter(name), flags=re.S | re.M)
        title = re.search(r"^# (.+)$", text, re.M)[1]
        secs = [s.replace("`", "") for s in re.findall(r"^## (.+)$", text, re.M)]
        line = f"- {label}. **[{title}](docs/{name}/README.md)**"
        return line + ("  \n  " + " · ".join(secs) if secs else "")
    out, n = [], 0
    main = [p for p in meta["parts"] if not p.get("appendix")]
    appendices = [c for p in meta["parts"] if p.get("appendix") for c in p["chapters"]]
    for i, part in enumerate(main):
        out += ["", f"### Part {'I II III IV V VI VII VIII IX X XI XII XIII'.split()[i]}. {part['title']}", "", part["intro"], ""]
        for c in part["chapters"]:
            n += 1
            if chapter_file(c).is_file():
                out.append(entry(c, n))
    out += ["", "### Appendices", ""]
    out += [entry(c, chr(65 + i)) for i, c in enumerate(appendices) if chapter_file(c).is_file()]
    out += ["- Index and list of figures (in the PDF)", ""]
    f = ROOT / "README.md"
    old = f.read_text(encoding="utf-8")
    new = re.sub(r"(<!-- outline -->\n).*?(<!-- /outline -->)", lambda m: m[1] + "\n".join(out) + "\n" + m[2],
                 old, flags=re.S)
    if new != old:
        f.write_text(new, encoding="utf-8")
        print("updated README.md")


def sync_listings():
    """Copy example files into the fenced blocks that name them with file=..."""
    for md in sorted([*SRC.glob("*/README.md"), *(ROOT / "labs").glob("*/README.md")]):
        old = md.read_text(encoding="utf-8")
        new = re.sub(r"(^```\w+ file=(\S+)(?: tag=(\S+))?\n)(.*?)(^```$)",
                     lambda m: m[1] + listing(m[2], m[3]) + m[5],
                     old, flags=re.S | re.M)
        if new != old:
            md.write_text(new, encoding="utf-8")
            print("updated", md.relative_to(ROOT))
    sync_outline()
    sync_diagrams()
    return 0



def sync_diagrams():
    """Export each Mermaid block as diagrams/<category>/<chapter>-<n>.mmd and .svg.
    The category comes from "diagrams" in book.json."""
    meta = json.loads((SRC / "book.json").read_text(encoding="utf-8"))
    keep = set()
    for name, cat in meta["diagrams"].items():
        if not chapter_file(name).is_file():
            continue
        for i, src in enumerate(re.findall(r"^```mermaid\n(.*?)^```$", read_chapter(name), re.S | re.M), 1):
            try:
                _, svg = mermaid_svg.render(src)
            except mermaid_svg.MermaidError as e:
                print(f"{name} diagram {i}: {e}")
                continue
            d = ROOT / "diagrams" / cat
            d.mkdir(parents=True, exist_ok=True)
            for ext, data in (("mmd", src), ("svg", svg)):
                f = d / f"{name}-{i:02}.{ext}"
                keep.add(f)
                if not f.is_file() or f.read_text(encoding="utf-8") != data:
                    f.write_text(data, encoding="utf-8")
    for f in (ROOT / "diagrams").glob("*/[0-9a-z]*-[0-9][0-9].*"):
        if f.suffix in (".mmd", ".svg") and f not in keep:
            f.unlink()


def slugify(s):
    s = re.sub(r"<[^>]+>|[`*]", "", s).strip().lower()
    return re.sub(r"\s", "-", re.sub(r"[^\w\s-]", "", s))


class Book:
    ALERTS = {"NOTE": "Note", "TIP": "Tip", "IMPORTANT": "Key point", "WARNING": "Warning", "CAUTION": "Caution"}

    def __init__(self, only=None):
        from markdown_it import MarkdownIt
        self.meta = json.loads((SRC / "book.json").read_text(encoding="utf-8"))
        self.md = MarkdownIt("commonmark", {"html": True}).enable(["table", "strikethrough"])
        self.md.add_render_rule("fence", self.fence)
        self.only = only
        self.errors, self.warnings = [], []
        self.toc, self.figs, self.anchors, self.links = [], [], set(), []
        self.cur = ""
        self.chap = ""
        self.nfig = 0
        self.load_index()

    # -- index -----------------------------------------------------------
    # index.txt: one entry per line,  Entry[!Subentry] [= regex | see Other]
    def load_index(self):
        self.terms, self.see, self.hits, self.nix = [], [], {}, 0
        f = SRC / "index.txt"
        for ln in f.read_text(encoding="utf-8").splitlines() if f.is_file() else []:
            if not ln.strip() or ln.startswith("#"):
                continue
            if " see " in ln:
                a, _, b = ln.partition(" see ")
                self.see.append((a.strip(), b.strip()))
                continue
            name, _, rx = ln.partition(" = ")
            rx = rx.strip() or r"(?<![\w-])" + re.escape(name.split("!")[-1].strip()) + r"(?![\w-])"
            self.terms.append((name.strip(), re.compile(rx)))

    def mark(self, tok, sec, heading=False):
        """Insert an anchor before the first occurrence of each index term in a section."""
        from markdown_it.token import Token
        out = []
        for c in tok.children:
            if c.type in ("text", "code_inline"):
                for name, rx in self.terms:
                    if not rx.search(c.content):
                        continue
                    secs = self.hits.setdefault(name, {})
                    if sec in secs:
                        secs[sec][1] += 1
                        continue
                    self.nix += 1
                    secs[sec] = [f"ix{self.nix}", 100 if heading else 1]
                    a = Token("html_inline", "", 0)
                    a.content = f'<a id="ix{self.nix}"></a>'
                    out.append(a)
            out.append(c)
        tok.children = out

    def index_html(self, pages, start):
        """pages: anchor -> page number, from the rendered main document."""
        ent = {}
        for name, secs in self.hits.items():
            best = sorted(secs.values(), key=lambda v: (-v[1], pages.get(v[0], 0)))[:9]
            nums = {}
            for a, w in best:
                pg = pages[a]
                nums[pg] = (nums.get(pg, (a, False))[0], w >= 100 or nums.get(pg, (a, False))[1])
            refs = ", ".join(f'<a href="#{a}">{"<b>" if b else ""}{pg}{"</b>" if b else ""}</a>'
                             for pg, (a, b) in sorted(nums.items()))
            main, _, sub = name.partition("!")
            ent.setdefault(main, {"": "", "subs": []})
            if sub:
                ent[main]["subs"].append((sub, refs))
            else:
                ent[main][""] = refs
        for a, b in self.see:
            ent.setdefault(a, {"": "", "subs": []})[""] = f"<i>see</i> {escape(b)}"
        unused = [n for n, _ in self.terms if n not in self.hits]
        if unused:
            self.warnings.append("index terms without occurrence: " + ", ".join(unused))
        key = lambda x: re.sub(r"^\W+", "", x).lower()
        out, letter = [], ""
        for main in sorted(ent, key=key):
            k = key(main)[:1].upper()
            k = k if k.isalpha() else "0-9"
            if k != letter:
                letter = k
                out.append(f'<h3 class="ixl">{k}</h3>')
            refs = ent[main][""]
            out.append(f'<p class="ix">{escape(main)}{"  " + refs if refs else ""}</p>')
            for sub, refs in sorted(ent[main]["subs"], key=lambda x: key(x[0])):
                out.append(f'<p class="ix ixs">{escape(sub)}  {refs}</p>')
        css = (SRC / "style.css").read_text(encoding="utf-8")
        return (f'<!DOCTYPE html><html lang="en-US"><head><meta charset="utf-8"><style>{css}'
                f'@page :first {{ counter-reset: page {start} }}</style></head><body>'
                f'<section class="index"><h1 id="index" class="front">Index</h1>'
                f'<p class="ixnote">Bold numbers point to the section that treats the subject.</p>'
                f'<div class="ixcols">{"".join(out)}</div></section></body></html>')

    # -- figures and code ------------------------------------------------
    def figure(self, svg, caption, where):
        self.nfig += 1
        label = f"{self.chap}-{self.nfig}"
        fid = f"fig-{label}"
        if isinstance(svg, Path):       # PNG or JPEG: 150 dots per inch
            from PIL import Image
            with Image.open(svg) as im:
                w, h = im.size[0] * .48, im.size[1] * .48
            mime, data = ("png" if svg.suffix == ".png" else "jpeg"), svg.read_bytes()
            return self.figure_tag(w, h, mime, data, caption, where, fid, label)
        m = re.search(r'<svg[^>]*?width="([\d.]+)(pt|px)?"[^>]*?height="([\d.]+)', svg, re.S)
        if not m:
            self.errors.append(f"{where}: SVG has no width/height")
            return ""
        k = 0.75 if m[2] != "pt" else 1.0
        return self.figure_tag(float(m[1]) * k, float(m[3]) * k, "svg+xml", svg.encode(), caption, where, fid, label)

    def figure_tag(self, w, h, mime, raw, caption, where, fid, label):
        scale = min(1.0, 481 / w, 525 / h)
        if scale < 0.55 and mime == "svg+xml":
            self.warnings.append(f"{where}: figure scaled to {scale:.0%}: '{caption}'")
        if not caption:
            self.errors.append(f"{where}: figure without a title")
        self.figs.append((fid, label, caption))
        data = base64.b64encode(raw).decode()
        return (f'<figure id="{fid}"><img style="width:{w*scale:.1f}pt;height:{h*scale:.1f}pt" alt="{escape(caption)}" '
                f'src="data:image/{mime};base64,{data}"/>'
                f'<figcaption><b>Figure {label}.</b> {escape(caption)}</figcaption></figure>\n')

    def fence(self, tokens, idx, options, env):
        from pygments import highlight
        from pygments.formatters import HtmlFormatter
        from pygments.lexers import get_lexer_by_name
        t = tokens[idx]
        lang = (t.info.split() or ["text"])[0]
        where = f"{self.cur}:{(t.map or [0])[0] + 1}"
        if lang == "mermaid":
            try:
                title, svg = mermaid_svg.render(t.content)
            except mermaid_svg.MermaidError as e:
                self.errors.append(f"{where}: {e}")
                return ""
            return self.figure(svg, title, where)
        for n, ln in enumerate(t.content.splitlines(), 1):
            if len(ln) > 98:
                self.warnings.append(f"{where}+{n}: code line is {len(ln)} columns wide")
        try:
            lx = get_lexer_by_name({"conf": "ini", "spa": "text", "asound": "text"}.get(lang, lang), stripnl=False)
        except Exception:
            self.errors.append(f"{where}: unknown code language '{lang}'")
            return ""
        inc = re.search(r"\bfile=(\S+)(?: tag=(\S+))?", t.info)
        if inc:
            try:
                same = listing(inc[1], inc[2]) == t.content
            except (OSError, ValueError) as e:
                self.errors.append(f"{where}: {e}")
                same = True
            if not same:
                self.errors.append(f"{where}: listing differs from {inc[1]} (run --sync)")
        code = highlight(t.content, lx, HtmlFormatter(nowrap=True))
        rows = t.content.count("\n")
        keep = " keep" if rows <= 22 else ""
        return f'<pre class="code lang-{lang}{keep}"><code>{code}</code></pre>\n'

    # -- chapters ----------------------------------------------------------
    def chapter(self, path, label):
        self.cur, self.chap, self.nfig = path, label, 0
        cid = "ch-" + path
        self.anchors.add(cid)
        tokens = self.md.parse(read_chapter(path))
        n2 = n3 = 0
        first, sec = True, cid
        for i, t in enumerate(tokens):
            if t.type == "heading_open":
                inline = tokens[i + 1]
                title = self.md.renderer.renderInline(inline.children, self.md.options, {})
                lvl = int(t.tag[1])
                if lvl == 1:
                    if not first:
                        self.errors.append(f"{self.cur}: more than one H1")
                    first = False
                    t.attrSet("id", cid)
                    kind = "Appendix" if label.isalpha() else "Chapter"
                    t.meta["num"] = f'<span class="chapno">{kind} {label}</span>'
                    t.meta["run"] = escape(f"{label}  {re.sub('<[^>]+>', '', title)}")
                    self.toc.append((1, cid, label, title))
                    continue
                aid = f"{cid}--{slugify(inline.content)}"
                if lvl == 2:
                    h2 = aid
                elif aid in self.anchors:       # repeated sub-headings, such as "Validation" in laboratories
                    aid = f"{h2}--{slugify(inline.content)}"
                if aid in self.anchors:
                    self.errors.append(f"{self.cur}: duplicate heading '{inline.content}'")
                self.anchors.add(aid)
                t.attrSet("id", aid)
                if lvl == 2:
                    n2, n3 = n2 + 1, 0
                    num = f"{label}.{n2}"
                    self.toc.append((2, aid, num, title))
                elif lvl == 3:
                    n3 += 1
                    num = f"{label}.{n2}.{n3}"
                else:
                    continue
                t.meta["num"] = f'<span class="secno">{num}</span> '
                m = re.match(r"(LAB-\w+-\d+)", inline.content)
                if m and lvl == 2:
                    self.anchors.add(f"lab-{m[1]}")
                    t.meta["num"] = f'<a id="lab-{m[1]}"></a>' + t.meta["num"]
                sec = aid
                self.mark(inline, sec, True)
            elif t.type == "inline":
                self.inline(t, cid)
                if tokens[i - 1].type != "heading_open":
                    self.mark(t, sec)
        out = []
        r = self.md.renderer
        i = 0
        while i < len(tokens):
            t = tokens[i]
            if t.type == "heading_open" and "num" in t.meta:
                data = f' data-title="{t.meta["run"]}"' if "run" in t.meta else ""
                out.append(f'<{t.tag} id="{t.attrGet("id")}"{data}>{t.meta["num"]}')
                i += 1
                continue
            # an image alone in a paragraph becomes a numbered figure
            if (t.type == "paragraph_open" and len([c for c in tokens[i + 1].children if c.type != "html_inline"]) == 1
                    and tokens[i + 1].children[-1].type == "image"):
                img = tokens[i + 1].children[-1]
                p = (chapter_file(path).parent / img.attrGet("src")).resolve()
                where = f"{self.cur}:{t.map[0] + 1}"
                if p.is_file():
                    out.append(self.figure(p, img.content, where) if p.suffix != ".svg" else
                               self.figure(p.read_text(encoding="utf-8"), img.content, where))
                else:
                    self.errors.append(f"{where}: image not found: {p}")
                i += 3
                continue
            out.append(r.render([t], self.md.options, {}) if t.type != "inline"
                       else r.renderInline(t.children, self.md.options, {}))
            i += 1
        html = "".join(out)
        html = re.sub(r"<blockquote>\s*<p>\s*\[!(\w+)\]\s*(.*?)</blockquote>", self.alert, html, flags=re.S)
        return f'<section class="chapter">{html}</section>'

    def alert(self, m):
        if m[1] not in self.ALERTS:
            self.errors.append(f"{self.cur}: unknown alert {m[1]}")
            return m[0]
        return (f'<div class="alert {m[1].lower()}"><p class="alert-title">{self.ALERTS[m[1]]}</p>'
                f'<p>{m[2]}</div>')

    def inline(self, tok, cid):
        prev = ""
        for c in tok.children:
            if c.type == "text":
                m = re.fullmatch(r"(?:Chapter (\d+)|Appendix ([A-Z]))", c.content)
                if m and prev and prev in self.labels and self.labels[prev] != (m[1] or m[2]):
                    self.errors.append(f"{self.cur}: '{c.content}' should be {self.labels[prev]} for {prev}")
            prev = ""
            if c.type == "link_open":
                prev = Path((c.attrGet("href") or "").partition("#")[0]).parent.name
                href = c.attrGet("href")
                if re.match(r"[a-z]+:", href):
                    continue
                f, _, frag = href.partition("#")
                p = (chapter_file(self.cur).parent / f).resolve() if f else None
                if p and (p.name != "README.md" or p.parent.parent != SRC):    # a file of the repository
                    if not p.exists():
                        self.errors.append(f"{self.cur}: broken link {href}")
                    if p.parent.parent == ROOT / "labs" or p.parent == ROOT / "labs":
                        lab = p.name if p.is_dir() else p.parent.name
                        c.attrSet("href", f"#lab-{lab}")
                        self.links.append((self.cur, href, f"lab-{lab}"))
                    else:
                        c.attrSet("href", "#" + cid)
                    continue
                base = "ch-" + p.parent.name if p else cid
                target = f"{base}--{frag}" if frag else base
                self.links.append((self.cur, href, target))
                c.attrSet("href", "#" + target)
                c.attrSet("class", "xref")

    def html(self):
        m, body, n, app = self.meta, [], 0, 0
        listed = [f for p in m["parts"] for f in p["chapters"]]
        for f in sorted(p.parent.name for p in SRC.glob("*/README.md")):
            if f not in listed:
                self.errors.append(f"{f} is not listed in book.json")
        num = app_num = 0
        self.labels = {}
        for part in m["parts"]:
            for f in part["chapters"]:
                if part.get("appendix"):
                    app_num += 1
                    self.labels[f] = chr(64 + app_num)
                else:
                    num += 1
                    self.labels[f] = str(num)
        for pi, part in enumerate(m["parts"], 1):
            chunk = []
            for f in part["chapters"]:
                if part.get("appendix"):
                    app += 1
                    label = chr(64 + app)
                else:
                    n += 1
                    label = str(n)
                if self.only and not any(f.startswith(o) for o in self.only):
                    continue
                if not chapter_file(f).is_file():
                    self.errors.append(f"book.json lists a missing file: {f}")
                    continue
                if not chunk:
                    pid = f"part-{pi}"
                    self.toc.append((0, pid, "", part["title"]))
                chunk.append(self.chapter(f, label))
            if chunk:
                roman = ["", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII", "XIII"][pi]
                body.append(f'<section class="part"><p class="partno">Part {roman}</p>'
                            f'<h1 id="part-{pi}" class="parttitle">{escape(part["title"])}</h1>'
                            f'<p class="partintro">{escape(part["intro"])}</p></section>')
                body += chunk
        if not self.only:
            for cur, href, target in self.links:
                if target not in self.anchors:
                    self.errors.append(f"{cur}: broken link {href}")
        toc = "".join(f'<p class="t{lv}"><a href="#{a}"><span class="tn">{num}</span>{t}</a></p>'
                      for lv, a, num, t in self.toc)
        lof = "".join(f'<p class="tf"><a href="#{a}"><span class="tn">{lab}</span>{escape(c)}</a></p>'
                      for a, lab, c in self.figs)
        epoch = os.environ.get("SOURCE_DATE_EPOCH")
        day = datetime.datetime.fromtimestamp(int(epoch), datetime.timezone.utc) if epoch else datetime.datetime.now()
        date = f"{day:%B} {day.day}, {day.year}"
        cover = (SRC / "img" / "cover.svg").read_text(encoding="utf-8")
        cover = base64.b64encode(cover.encode()).decode()
        css = (SRC / "style.css").read_text(encoding="utf-8")
        from pygments.formatters import HtmlFormatter
        css += HtmlFormatter(style="tango").get_style_defs("pre.code")
        notice = "".join(f"<p>{x}</p>" for x in m["notice"])
        return f"""<!DOCTYPE html><html lang="en-US"><head><meta charset="utf-8">
<title>{escape(m['title'])}</title><meta name="author" content="{escape(m['author'])}">
<meta name="description" content="{escape(m['subtitle'])}"><meta name="keywords" content="{escape(m['keywords'])}">
<style>{css}</style></head><body>
<section class="cover"><img src="data:image/svg+xml;base64,{cover}" alt=""/>
<div class="ctext"><h1 class="ctitle">{escape(m['title'])}</h1><p class="csub">{escape(m['subtitle'])}</p></div>
<div class="cfoot"><p>{escape(m['author'])}</p><p>Edition {escape(m['edition'])}, {date}</p></div></section>
<section class="notice"><h2>About this document</h2>{notice}</section>
<section class="toc"><h1 id="toc" class="front">Contents</h1>{toc}</section>
{''.join(body)}
<section class="toc lof"><h1 id="lof" class="front">List of figures</h1>{lof}</section>
</body></html>"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--output", type=Path, default=ROOT / "pdf" / "linux-multimedia.pdf")
    ap.add_argument("--check", action="store_true", help="validate only, write nothing")
    ap.add_argument("--sync", action="store_true", help="refresh ```lang file=path listings from the files")
    ap.add_argument("--deps", action="store_true", help="show how to install the requirements")
    ap.add_argument("--only", help="comma-separated chapter prefixes, e.g. 07,08")
    ap.add_argument("--html", type=Path, help="also write the intermediate HTML")
    a = ap.parse_args()
    if a.sync:
        return sync_listings()
    if a.deps:
        return print_deps()
    missing = [] if shutil.which("dot") else ["graphviz (dot)"]
    for mod in ("markdown_it", "pygments", "PIL") + (() if a.check else ("weasyprint",)):
        try:
            __import__(mod)
        except (ImportError, OSError) as e:
            missing.append(f"{mod} ({e})")
    if missing:
        print("Missing requirements: " + ", ".join(missing) + "\n", file=sys.stderr)
        print_deps()
        return 2
    t0 = time.time()
    book = Book(a.only.split(",") if a.only else None)
    html = book.html()
    for w in book.warnings:
        print("warning:", w, file=sys.stderr)
    for e in book.errors:
        print("ERROR:", e, file=sys.stderr)
    print(f"{len([t for t in book.toc if t[0] == 1])} chapters, {len(book.figs)} figures, "
          f"{len(book.errors)} errors, {len(book.warnings)} warnings")
    if book.errors:
        return 1
    if a.html:
        a.html.write_text(html, encoding="utf-8")
    if a.check:
        return 0
    from weasyprint import HTML
    a.output.parent.mkdir(parents=True, exist_ok=True)
    doc = HTML(string=html, base_url=str(SRC)).render()
    if book.terms and not a.only:
        pages = {n: i for i, p in enumerate(doc.pages, 1) for n in p.anchors}
        idx = HTML(string=book.index_html(pages, len(doc.pages) + 1), base_url=str(SRC)).render()
        doc = doc.copy(doc.pages + idx.pages)
        for w in book.warnings[-1:]:
            if w.startswith("index"):
                print("warning:", w, file=sys.stderr)
    tmp = a.output.with_suffix(".tmp")
    doc.write_pdf(str(tmp))
    tmp.replace(a.output)
    print(f"{a.output}: {len(doc.pages)} pages, {a.output.stat().st_size / 1e6:.1f} MB, {time.time() - t0:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
