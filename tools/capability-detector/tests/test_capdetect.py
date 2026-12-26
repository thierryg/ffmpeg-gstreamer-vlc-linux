import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import capdetect as c  # noqa: E402

VA = """/dev/dri/renderD128: VA-API 1.22, Example driver
H264High
  VLD         max 4096x4096 420 422
  EncSlice    max 4096x4096 420 | rate control: CQP CBR | refs L0=8 L1=2
HEVCMain10
  VLD         max 8192x8192 420 420/10
image formats for CPU access: NV12
"""
NV = """GPU 0: Example
  decode HEVC   10-bit 4:2:0  144x144 to 8192x8192, 1 engine(s)
  decode HEVC   10-bit 4:4:4  144x144 to 8192x8192, 1 engine(s)
NVENC: driver supports API 13.0, this program was built for 13.0
  encode H.264 max 4096x4096, B-frames 4, 10-bit 0, 4:4:4 1, lossless 1, look-ahead 1
  encode HEVC  max 8192x8192, B-frames 5, 10-bit 1, 4:4:4 1, lossless 1, look-ahead 1
"""
VK = """Example GPU
  queue family 3, 1 queue(s): transfer VIDEO DECODE, decode H.264, decode HEVC
llvmpipe (LLVM)
  queue family 0, 1 queue(s): graphics compute transfer
"""


def test_va():
    caps = c.parse_va_enum(VA)
    assert caps["H264High", "encode"][0] == "4096x4096"
    assert "420/10" in caps["HEVCMain10", "decode"][1]
    assert ("HEVCMain10", "encode") not in caps


def test_nvidia():
    caps = c.parse_nvcaps(NV)
    assert caps["HEVC", 10, "decode"] == "8192x8192"
    assert ("H.264", 10, "encode") not in caps and caps["HEVC", 10, "encode"] == "8192x8192"


def test_vulkan():
    assert c.parse_vk_video(VK) == {"Example GPU": {("H.264", "decode"), ("HEVC", "decode")}, "llvmpipe (LLVM)": set()}


@pytest.mark.parametrize("dev,codec,bits,way,want", [
    (("10de", "25bb"), "AV1", 8, "encode", "no"), (("10de", "25bb"), "AV1", 8, "decode", "yes"),
    (("8086", "a7a0"), "HEVC", 10, "encode", "yes"), (("1002", "744c"), "HEVC", 8, "decode", "?")])
def test_theory(dev, codec, bits, way, want):
    assert c.theory({"vendor": dev[0], "device": dev[1]}, codec, bits, way) == want


def test_psnr(tmp_path):
    a, b = tmp_path / "a", tmp_path / "b"
    a.write_bytes(bytes(1000)); b.write_bytes(bytes(1000))
    assert c.psnr(a, b, 8) == float("inf")
    b.write_bytes(bytes([5]) * 1000)
    assert 34 < c.psnr(a, b, 8) < 34.3
    b.write_bytes(b"short")
    assert c.psnr(a, b, 8) == -1


def test_missing_program():
    assert c.run(["no-such-program"])[0] == 127
