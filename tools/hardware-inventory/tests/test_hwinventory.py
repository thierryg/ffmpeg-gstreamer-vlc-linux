import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hwinventory as h  # noqa: E402


def write(p, text=""):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)


def fake(root):
    """A machine with one USB camera."""
    usb = root / "sys/devices/pci0000:00/usb1/1-4"
    write(usb / "idVendor", "046d\n"); write(usb / "idProduct", "082d\n")
    write(usb / "product", "Example Webcam\n"); write(usb / "speed", "480\n"); write(usb / "serial", "SECRET\n")
    (root / "sys/bus/usb/drivers/uvcvideo").mkdir(parents=True)
    (usb / "subsystem").symlink_to(root / "sys/bus/usb")
    itf = usb / "1-4:1.0"
    write(itf / "bInterfaceClass", "0e\n")
    (itf / "driver").symlink_to(root / "sys/bus/usb/drivers/uvcvideo")
    v = itf / "video4linux/video0"
    write(v / "name", "Example Webcam\n"); write(v / "index", "0\n")
    (v / "device").symlink_to(itf)
    for d, t in ((root / "sys/class/video4linux/video0", v), (root / "sys/bus/usb/devices/1-4", usb)):
        d.parent.mkdir(parents=True, exist_ok=True)
        d.symlink_to(t)
    write(root / "proc/cpuinfo", "processor\t: 0\nmodel name\t: Example CPU\nflags\t\t: sse2 pni avx2\n")
    return h.Inventory(root)


def test_camera(tmp_path):
    d = fake(tmp_path).collect()
    v = d["video"][0]
    assert (v["driver"], v["bus"], v["id"], v["speed_mbit"]) == ("uvcvideo", "usb", "046d:082d", "480")
    assert d["usb"][0]["classes"] == ["video"] and d["cpu"][0]["simd"] == ["sse2", "sse3", "avx2"]
    assert "SECRET" not in json.dumps(d)


def test_formats(tmp_path):
    d = fake(tmp_path).collect()
    assert json.loads(h.render(d, "json"))["video"][0]["label"] == "Example Webcam"
    assert "## video" in h.render(d, "markdown") and "[video] /dev/video0" in h.render(d, "text")
    assert h.render(d, "csv").startswith("class,item,property,value")


def test_empty_machine(tmp_path):
    d = h.Inventory(tmp_path).collect()
    assert d["gpu"] == [] and d["audio"] == []
