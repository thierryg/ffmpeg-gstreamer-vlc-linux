"""Command line of mmdiag."""

import argparse
import json
import os
import sys
from pathlib import Path

from . import VERSION, analyze, output
from .anonymize import anonymize
from .collect import MODES, collect
from .runner import Runner

DEFAULTS = json.loads((Path(__file__).parent.parent / "config" / "default.json").read_text())
FORMATS = ("json", "yaml", "md", "html", "csv", "svg")


def main(argv=None):
    ap = argparse.ArgumentParser(
        prog="mmdiag", description="Read-only diagnostics of the Linux multimedia stack."
    )
    ap.add_argument("mode", nargs="?", default="standard", choices=list(MODES))
    ap.add_argument(
        "-f",
        "--format",
        default="md",
        help=f"comma-separated list of {', '.join(FORMATS)}, or all",
    )
    ap.add_argument(
        "-o",
        "--output",
        type=Path,
        help="directory of the files mmdiag.*; default: standard output",
    )
    ap.add_argument(
        "-c", "--config", type=Path, help="JSON file that overrides config/default.json"
    )
    ap.add_argument(
        "--no-anonymize", action="store_true", help="keep serial numbers, addresses and names"
    )
    ap.add_argument(
        "--query-cameras",
        action="store_true",
        help="open the video nodes to list formats (never streams; a camera light can switch on)",
    )
    ap.add_argument(
        "--no-acceleration-test", action="store_true", help="do not run the synthetic encodes"
    )
    ap.add_argument("--version", action="version", version=VERSION)
    a = ap.parse_args(argv)
    fmts = FORMATS if a.format == "all" else a.format.split(",")
    for f in fmts:
        if f not in FORMATS:
            ap.error(f"unknown format: {f}")
    if len(fmts) > 1 and not a.output:
        ap.error("several formats need --output DIRECTORY")
    cfg = {**DEFAULTS, **(json.loads(a.config.read_text()) if a.config else {})}
    if os.geteuid() == 0:
        print(
            "mmdiag: root is not necessary; permissions seen by root differ from those of the user",
            file=sys.stderr,
        )
    r = Runner(cfg["timeout_seconds"], cfg["disabled_commands"])
    data, opt = collect(
        r,
        a.mode,
        {
            "query_cameras": a.query_cameras or None,
            "test_acceleration": False if a.no_acceleration_test else None,
        },
    )
    rep = analyze.build_report(
        data, r.log, a.mode, cfg["thresholds"], VERSION, opt.get("keep_command_log")
    )
    if not a.no_anonymize:
        rep = anonymize(rep)
    svg = output.to_svg(rep) if {"svg", "html"} & set(fmts) else ""
    make = {
        "json": lambda: output.to_json(rep),
        "yaml": lambda: output.to_yaml(rep),
        "csv": lambda: output.to_csv(rep),
        "md": lambda: output.to_markdown(rep),
        "html": lambda: output.to_html(rep, svg),
        "svg": lambda: svg,
    }
    if not a.output:
        sys.stdout.write(make[fmts[0]]())
    else:
        a.output.mkdir(parents=True, exist_ok=True)
        for f in fmts:
            (a.output / f"mmdiag.{f}").write_text(make[f](), encoding="utf-8")
        if "svg" in fmts:  # machine-readable source of the graph
            (a.output / "mmdiag.dot").write_text(output.to_dot(rep), encoding="utf-8")
        print(f"mmdiag: {len(fmts)} files in {a.output}")
    return 1 if any(f["severity"] == "error" for f in rep["findings"]) else 0
