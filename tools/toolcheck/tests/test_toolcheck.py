"""python3 -m pytest tools/toolcheck/tests"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import toolcheck as tc  # noqa: E402

FIELDS = {"category", "name", "purpose", "debian", "fedora", "arch", "root", "chapter", "command", "status", "note"}


def test_data_is_complete():
    tools = tc.load()
    assert len(tools) > 250
    for t in tools:
        assert set(t) == FIELDS, t["name"]
        assert t["purpose"] and t["command"] and t["root"] in ("yes", "no", "partly")
        assert "|" not in "".join(t.values()), t["name"]
        assert t["debian"] != "-" or t["status"] != "ok", f"{t['name']}: no package and no explanation"
    assert len({(t["category"], t["name"]) for t in tools}) == len(tools)


def test_detection():
    base = dict(status="ok", debian="x", command="")
    assert tc.installed({**base, "name": "sh"}) is True
    assert tc.installed({**base, "name": "no-such-tool"}) is False
    assert tc.installed({**base, "name": "x", "status": "library", "command": 'python3 -c "import json"'}) is True
    assert tc.installed({**base, "name": "x", "status": "library", "command": "unknown"}) is None


def test_tables():
    md = tc.tables(tc.load(), {"21": "21-linux-hardware-discovery"})
    rows = [ln for ln in md.splitlines() if ln.startswith("| `")]
    assert len(rows) == len(tc.load())
    assert all(r.count("|") == 6 for r in rows)
