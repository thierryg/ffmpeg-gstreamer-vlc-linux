import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bench as b  # noqa: E402


def test_median():
    m = b.median([{"fps": 100, "cpu_cores": 1}, {"fps": 110, "cpu_cores": 3}, {"fps": 400, "cpu_cores": 2}])
    assert m["fps"] == 110 and m["cpu_cores"] == 2 and m["spread_pct"] == 272.7


def test_measure_cpu_and_error():
    r = b.measure([[sys.executable, "-c", "sum(range(6000000))"]], 10, False)
    assert r["cpu_ms_per_frame"] > 1 and r["cpu_cores"] < 1.5
    assert "error" in b.measure([[sys.executable, "-c", "import sys; sys.exit('broken')"]], 1, False)


def test_report():
    row = {"group": "decode", "name": "x", "streams": 1, "fps": 50, "cpu_ms_per_frame": 2, "cpu_cores": .1,
           "spread_pct": 1, "gpu_video_pct": 60}
    t = b.report({"rows": [row], "frames": 1, "size": "1x1", "loop": 1, "repeat": 1, "ffmpeg": "f"})
    assert "video 60 %" in t


def test_scenarios_are_unique():
    names = [(s[0], s[1]) for s in b.SCENARIOS]
    assert len(names) == len(set(names))
