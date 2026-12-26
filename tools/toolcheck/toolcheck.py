#!/usr/bin/env python3
"""Check which Linux audio/video tools are installed, and print how to install the others.

    toolcheck.py                          summary by category
    toolcheck.py --missing                missing programs, with the install command
    toolcheck.py --category MIDI -v       every entry of the categories that contain "MIDI"
    toolcheck.py --search latency         look for a word in the names, purposes, and commands
    toolcheck.py --json                   machine-readable report
    toolcheck.py --family fedora          package names of another family (debian, fedora, arch)
    toolcheck.py --markdown FILE          rewrite the generated tables of the book (appendix B)

The data is tools.json, one tool per line. No program of the list is executed, and root is not needed.
Libraries, kernel modules, and Python packages are searched with pkg-config, modinfo, and importlib.
"""
import argparse
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

DATA = Path(__file__).resolve().parent / "tools.json"
FAMILIES = ("debian", "fedora", "arch")
INSTALL = {"debian": "sudo apt install", "fedora": "sudo dnf install", "arch": "sudo pacman -S --needed"}
SBIN = os.pathsep.join([os.environ.get("PATH", ""), "/usr/sbin", "/sbin", "/usr/local/sbin"])
MARK = {"obsolete": "obsolete", "absent": "not packaged", "name": "other name"}


def load():
    return json.loads(DATA.read_text(encoding="utf-8"))


def family():
    """debian, fedora, or arch, from /etc/os-release."""
    ids = ""
    try:
        for ln in Path("/etc/os-release").read_text(encoding="utf-8").splitlines():
            if ln.startswith(("ID=", "ID_LIKE=")):
                ids += " " + ln.split("=", 1)[1].strip('"')
    except OSError:
        pass
    for name, words in (("debian", ("debian", "ubuntu")), ("fedora", ("fedora", "rhel")), ("arch", ("arch",))):
        if any(w in ids.split() for w in words):
            return name
    return "debian"


def quiet(*cmd):
    try:
        return subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        return False


def installed(t):
    """True, False, or None when the presence cannot be tested."""
    cmd = t["command"]
    if t["status"] == "module":
        name = t["name"]
        if name.startswith("module-"):                      # part of the sound server
            return shutil.which("pipewire-pulse") is not None or shutil.which("pulseaudio") is not None
        if name == "ftrace":
            return Path("/sys/kernel/tracing").exists()
        return quiet("modinfo", name) if shutil.which("modinfo", path=SBIN) else None
    if t["status"] == "library":
        m = re.search(r"pkg-config --modversion (\S+)", cmd)
        if m:
            return quiet("pkg-config", "--exists", m[1]) if shutil.which("pkg-config") else None
        m = re.search(r'python3 -c "import (\w+)', cmd)
        return importlib.util.find_spec(m[1]) is not None if m else None
    if t["status"] in ("absent", "name", "obsolete") and t["debian"] == "-":
        return shutil.which(t["name"], path=SBIN) is not None or None
    return shutil.which(t["name"], path=SBIN) is not None


def report(tools, fam, a):
    state = {t["name"]: installed(t) for t in tools}
    if a.json:
        print(json.dumps([{**t, "installed": state[t["name"]]} for t in tools], indent=1, ensure_ascii=False))
        return
    if a.missing:
        miss = [t for t in tools if state[t["name"]] is False]
        for t in miss:
            print(f"{t['name']:<26} {t[fam]:<34} {t['purpose']}")
        pk = sorted({t[fam] for t in miss if t[fam] != "-" and ":" not in t[fam]})
        other = sorted({t[fam] for t in miss if ":" in t[fam]})
        print(f"\n{INSTALL[fam]} {' '.join(pk)}" if pk else "\nNothing to install.")
        if other:
            print("From another repository:", " ".join(other))
        return
    if a.verbose or a.search:
        for t in tools:
            s = {True: "yes", False: "no", None: "?"}[state[t["name"]]]
            print(f"{s:<4}{t['name']:<26} {t['purpose']}\n{'':<30} {t['command']}"
                  + (f"\n{'':<30} note: {t['note']}" if t["note"] else ""))
        return
    for c in dict.fromkeys(t["category"] for t in tools):
        v = [state[t["name"]] for t in tools if t["category"] == c]
        print(f"{c:<38} {v.count(True):>3} installed {v.count(False):>4} missing {v.count(None):>4} not testable")


def tables(tools, chapters):
    """Markdown: one section per category."""
    out = []
    for c in dict.fromkeys(t["category"] for t in tools):
        out += [f"### {c}", "", "| Tool | Function | Debian package | Useful command | Ch. |", "|---|---|---|---|:-:|"]
        for t in (t for t in tools if t["category"] == c):
            fn = t["purpose"]
            rem = "; ".join(x for x in (MARK.get(t["status"], ""), t["note"]) if x)
            fn += f" (*{rem}*)" if rem else ""
            root = {"yes": " †", "partly": " ‡", "no": ""}[t["root"]]
            pkg = f"`{t['debian']}`" if t["debian"] != "-" else "–"
            ch = t["chapter"]
            ref = f"[{ch}](../{chapters[ch]}/README.md)" if ch in chapters else ch
            out.append(f"| `{t['name']}`{root} | {fn} | {pkg} | `{t['command']}` | {ref} |")
        out.append("")
    return "\n".join(out)


def markdown(tools, path):
    docs = path.resolve().parent.parent
    ch = {}
    for d in docs.iterdir():
        m = re.match(r"(\d\d|[a-z])-", d.name)
        if m:
            ch[m[1].lstrip("0") if m[1].isdigit() else m[1].upper()] = d.name
    for part in json.loads((docs / "book.json").read_text(encoding="utf-8"))["parts"]:
        for name in part["chapters"]:           # chapters listed but not written yet
            k = name.split("-")[0]
            ch.setdefault(k.lstrip("0") if k.isdigit() else k.upper(), name)
    text = path.read_text(encoding="utf-8")
    new = re.sub(r"(<!-- toolcheck -->\n).*?(<!-- /toolcheck -->)", lambda m: m[1] + "\n" + tables(tools, ch) + "\n" + m[2],
                 text, flags=re.S)
    path.write_text(new, encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--missing", action="store_true")
    ap.add_argument("--category")
    ap.add_argument("--search")
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--family", choices=FAMILIES, default=family())
    ap.add_argument("--markdown", type=Path)
    a = ap.parse_args()
    tools = load()
    if a.markdown:
        return markdown(tools, a.markdown)
    if a.category:
        tools = [t for t in tools if a.category.lower() in t["category"].lower()]
    if a.search:
        w = a.search.lower()
        tools = [t for t in tools if w in " ".join((t["name"], t["purpose"], t["command"], t["note"])).lower()]
    if not tools:
        sys.exit("no tool matches")
    report(tools, a.family, a)


if __name__ == "__main__":
    main()
