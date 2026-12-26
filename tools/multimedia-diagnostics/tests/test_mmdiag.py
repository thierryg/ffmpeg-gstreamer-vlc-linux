"""Tests of mmdiag: safety, robustness, privacy, output formats."""

import csv
import io
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from mmdiag import VERSION, analyze, output  # noqa: E402
from mmdiag.anonymize import anonymize  # noqa: E402
from mmdiag.cli import DEFAULTS, main  # noqa: E402
from mmdiag.collect import MODES, collect  # noqa: E402
from mmdiag.runner import Runner  # noqa: E402

TH = DEFAULTS["thresholds"]


def report(mode="quick"):
    r = Runner(20)
    data, opt = collect(r, mode, {})
    return analyze.build_report(data, r.log, mode, TH, VERSION, opt.get("keep_command_log"))


def test_no_shell_in_sources():
    for f in (ROOT / "mmdiag").glob("*.py"):
        t = f.read_text()
        assert "shell=True" not in t and "os.system" not in t and "os.popen" not in t


def test_runner_never_interprets(tmp_path):
    r = Runner(5)
    assert r.run("echo", "$(touch /tmp/x); `id`").strip() == "$(touch /tmp/x); `id`"
    assert r.run("command-that-does-not-exist") == "" and r.log[-1]["status"] == "missing"
    assert Runner(1).run("sleep", "5") == ""
    r = Runner(1)
    r.run("sleep", "5")
    assert r.log[-1]["status"] == "timeout"
    r.run("cat", "/etc/shadow")
    assert r.log[-1]["status"] == "denied"


def test_all_modes_have_collectors():
    assert set(MODES) == {
        "quick",
        "standard",
        "comprehensive",
        "hardware-only",
        "audio-only",
        "video-only",
        "acceleration-only",
        "streaming-only",
        "debug",
    }


def test_schema():
    import jsonschema

    schema = json.loads((ROOT / "schemas/report.schema.json").read_text())
    jsonschema.validate(report("quick"), schema)
    for f in (ROOT / "samples").glob("*.json"):
        jsonschema.validate(json.loads(f.read_text()), schema)


def fake():
    data = {
        "system": {"hostname": "studio-pc", "available_mib": 9000},
        "pci": [
            {"address": "0000:01:00.0", "name": "Codec card", "id": "1234:5678", "driver": ""}
        ],
        "usb": [
            {
                "path": "1-2",
                "interface": "1-2:1.0",
                "class": "video",
                "driver": "uvcvideo",
                "id": "a:b",
                "name": "Cam",
                "speed_mbps": "480",
                "serial": "ABC12345",
            }
        ],
        "video": {
            "v4l2": [
                {"node": "/dev/video0", "name": "Cam", "driver": "uvcvideo", "accessible": False}
            ],
            "media_controllers": [],
        },
        "network": {
            "interfaces": [{"name": "eth0", "mac": "02:42:ac:11:00:02"}],
            "udp": {},
            "rmem_max": 0,
        },
        "libraries": {"alsa": "1.2.6.1"},
        "kernel_messages": [
            "studio-pc kernel: usb serial ABC12345 at 192.168.1.20 firmware load failed"
        ],
    }
    return analyze.build_report(data, [], "quick", TH, VERSION)


def test_rules():
    areas = {(f["severity"], f["area"]) for f in fake()["findings"]}
    assert {
        ("error", "driver"),
        ("error", "permission"),
        ("error", "firmware"),
        ("info", "bandwidth"),
    } <= areas


def test_anonymize():
    t = json.dumps(anonymize(fake()))
    assert not re.search(r"ABC12345|studio-pc|02:42|192\.168", t)
    assert "1.2.6.1" in t


def test_outputs():
    rep = fake()
    assert json.loads(output.to_json(rep)) == rep
    try:
        import yaml

        assert yaml.safe_load(output.to_yaml(rep)) == rep
    except ImportError:
        pass
    assert len(re.findall(r"^## \d+\. ", output.to_markdown(rep), re.M)) == 17
    assert list(csv.reader(io.StringIO(output.to_csv(rep))))[0] == ["path", "value"]
    assert "<script" not in output.to_html(rep)
    assert "digraph" in output.to_dot(rep)


def test_command_line(tmp_path, capsys):
    main(["quick", "-f", "all", "-o", str(tmp_path)])
    assert {p.suffix for p in tmp_path.iterdir()} == {
        ".json",
        ".yaml",
        ".md",
        ".html",
        ".csv",
        ".svg",
        ".dot",
    }
