# Hardware Compatibility

A table that says "this GPU supports HEVC" is true and useless. Which profile, which direction, with which driver, through which API, and did somebody look at the pictures? This chapter defines a compatibility record, a program that fills it, and the result for the two GPUs of the laboratory.

> [!IMPORTANT]
> Never infer a capability from the name of a GPU. The same silicon can work with VA-API and be invisible to Vulkan, or work with one version of FFmpeg and give wrong pictures with another. The result belongs to a **combination** of hardware, firmware, driver, library, and application.

## Five levels of evidence

| Level | Question | Source | Can be wrong because |
|---|---|---|---|
| 1. Theory | Does the chip contain the circuit? | Vendor documentation | A variant without the block, a feature disabled in the factory |
| 2. Driver | Does the installed driver announce it? | `vainfo`, `nvcaps`, `vk_video`, `v4l2-ctl` | Firmware missing, patents, a bug in the announcement |
| 3. Library | Was the library compiled with it? | `ffmpeg -encoders`, `-hwaccels` | The list is fixed: it does not depend on the machine |
| 4. Application | Is there an option or an element? | `gst-inspect-1.0`, menus | The element exists, the profile is refused |
| 5. Tested | Did a stream give correct pictures? | A run and a comparison | True only for this combination and this day |

```mermaid
---
title: What a "no" means at each level
---
flowchart TB
  T{Tested?}:::kernel -->|yes| OK[Supported: publish the versions]:::good
  T -->|no| A{Application offers it?}
  A -->|no| A1[Use another element or program]:::user
  A -->|yes| L{Library compiled with it?}
  L -->|no| L1[Other package or build option]:::user
  L -->|yes| D{Driver announces it?}
  D -->|no| D1["Driver, firmware, or package without the codec"]:::sec
  D -->|yes| H{Theory says yes?}
  H -->|no or unknown| H1[Read the vendor matrix]:::hw
  H -->|yes| B[Bug: reduce the case and report it]:::bad
```

The levels are independent. All the combinations exist in the results below: *library yes, driver no* (AV1 encoding), *theory yes, driver no* (Vulkan on Intel), *driver yes, tested no* (Vulkan decoding with FFmpeg 7.1).

## The compatibility record

Collect these fields for each device. Without them, a result cannot be reproduced.

| Group | Fields | Command |
|---|---|---|
| Identity | Vendor, model, PCI or USB identifiers, revision | `lspci -nn`, `lsusb`, `hwinventory.py` |
| Kernel | Version, driver, module options | `uname -r`, `lspci -k`, `modinfo` |
| Firmware | Name and version | `journalctl -k`, `/sys/kernel/debug/dri/*/gt*/uc/` |
| User space | Driver, API version | `vainfo`, `nvidia-smi`, `vulkaninfo --summary` |
| Codecs | Profile, level, bit depth, chroma, minimum and maximum size | `va_enum -f`, `nvcaps` |
| Rate | Frames per second at a given size, number of sessions | `bench.py --group streams` |
| Processing | Scaling, deinterlacing, tone mapping | `VAEntrypointVideoProc`, `ffmpeg -filters` |
| Compute | OpenCL, CUDA, Level Zero, Vulkan | `clinfo -l`, `vulkaninfo` |
| Memory | Formats and modifiers of the surfaces, DMA-BUF export and import | `va_enum -f`, `va_dmabuf` |
| Limits | What failed, with the message | The test log |

```mermaid
---
title: Data model of a compatibility report
---
classDiagram
  class Report {
    +schema
    +ffmpeg version
    +tested
  }
  class Gpu {
    +pci id
    +node
    +kernel driver, version
    +user driver, version
  }
  class Row {
    +api, codec, profile, bits
    +direction
    +max size
    +theory
    +driver
    +library
    +application
    +tested
    +detail
  }
  Report "1" --> "many" Gpu
  Gpu "1" --> "many" Row
```

## The capability detector

`tools/capability-detector/capdetect.py` fills the five columns.

```bash
python3 tools/capability-detector/capdetect.py -o out      # matrix.md, matrix.json, matrix.csv
python3 tools/capability-detector/capdetect.py --no-test   # levels 1 to 4 only
tests/run.sh tests/accel-tools.gpu.sh                      # in the laboratory
```

```mermaid
---
title: How one row is filled
---
sequenceDiagram
  participant D as capdetect.py
  participant S as sysfs
  participant C as va_enum, nvcaps, vk_video
  participant F as FFmpeg
  participant H as Codec engine
  D->>S: render nodes, PCI identifiers, driver
  D->>D: theory table for this generation
  D->>C: what does the driver announce?
  C-->>D: profile, depth, maximum size
  D->>F: lists of codecs; list of GStreamer elements
  D->>F: decode a small stream with the hardware
  F->>H: run
  H-->>F: frames
  F-->>D: raw pictures
  D->>D: PSNR against the software decoder
```

A test passes only if the pictures are right:

```python file=tools/capability-detector/capdetect.py tag=psnr
def psnr(ref, got, bits):
    """Average PSNR of two raw 4:2:0 files. Uses numpy when present."""
    a, b = Path(ref).read_bytes(), Path(got).read_bytes()
    if not a or len(a) != len(b):
        return -1.0
    if a == b:
        return float("inf")
    import numpy as np
    t = np.uint8 if bits == 8 else np.uint16
    e = np.mean((np.frombuffer(a, t).astype(np.float64) - np.frombuffer(b, t)) ** 2)
    return float(10 * np.log10((2 ** bits - 1) ** 2 / e))
```

- **Decoder**: the same stream is decoded by software. H.264, HEVC, VP8, VP9, and AV1 define the result exactly: a correct decoder is *bit-exact*. MPEG-2 and JPEG permit small differences of the inverse transform: the limit is 38 dB.
- **Encoder**: the stream is decoded by software and compared with the source. The limit is 28 dB: the goal is to detect garbage, not to judge the quality.

The test streams are short and simple: 1280×720 or less, `testsrc2`. A pass does not prove that an 8K stream with 16 reference frames works. For that, use the conformance streams of the ITU and of AOM, for example with Fluster.

## Results for the laboratory machine

Laptop, kernel 6.8.0 on the host, Debian 13 in the container. All the rows are in `tools/capability-detector/sample/`. In the tables, *yes* in the last column means that the test ran and that the pictures were correct.

### Intel Iris Xe, Raptor Lake-P (8086:a7a0)

Kernel driver `i915`; user-space driver iHD 25.2.3 (VA-API 1.22); runtime `libmfx-gen` API 2.14; Mesa 25.0.7; FFmpeg 7.1.6.

| Codec | Profile | Bits | Decode, maximum size | Decode tested | Encode, maximum size | Encode tested |
|---|---|--:|---|---|---|---|
| MPEG-2 | Main | 8 | 2048×2048 | **yes**, 64.2 dB | 2048×2048 | **yes**, 37.3 dB |
| H.264 | High | 8 | 8192×8192 | **yes**, bit-exact | 4096×4096 | **yes**, 39.6 dB |
| H.264 | High 10 | 10 | not announced | no | not announced | no |
| HEVC | Main | 8 | 16384×16384 | **yes**, bit-exact | 16384×12288 | **yes**, 39.4 dB |
| HEVC | Main 10 | 10 | 16384×16384 | **yes**, bit-exact | 16384×12288 | **yes**, 39.4 dB |
| VP8 | 0 | 8 | 4096×4096 | **yes**, bit-exact | not announced | no |
| VP9 | 0 | 8 | 16384×16384 | **yes**, bit-exact | 8192×8192 | **yes**, 39.1 dB |
| VP9 | 2 | 10 | 16384×16384 | **yes**, bit-exact | 8192×8192 | **yes**, 39.1 dB |
| AV1 | Main | 8 | 16384×16384 | **yes**, bit-exact | not announced | no |
| AV1 | Main 10 | 10 | 16384×16384 | **yes**, bit-exact | not announced | no |
| JPEG | Baseline | 8 | 16384×16384 | **yes**, 66.1 dB | 16384×16384 | **yes**, 37.0 dB |

Quick Sync gives the same answers with the same engine. Three limits come from the driver, not from FFmpeg:

- No H.264 at 10 bits, in either direction. Cameras that record "H.264 High 10" or 4:2:2 need the CPU.
- AV1 and VP8 are decoded and not encoded. FFmpeg lists `av1_vaapi`, `av1_qsv`, and `vp8_vaapi` in all cases.
- Vulkan Video: nothing. The Debian build of the Mesa driver announces no video queue for this GPU.

### NVIDIA RTX A500 Laptop, GA107 (10de:25bb)

Kernel driver `nvidia` 580.196.07; NVENC API 13.0; 4 GiB of memory; FFmpeg 7.1.6.

| Codec | Profile | Bits | Decode, maximum size | Decode tested | Encode, maximum size | Encode tested |
|---|---|--:|---|---|---|---|
| MPEG-2 | Main | 8 | 4080×4080 | **yes**, 60.8 dB | — | — |
| H.264 | High | 8 | 4096×4096 | **yes**, bit-exact | 4096×4096 | **yes**, 40.4 dB |
| H.264 | High 10 | 10 | not announced | no | not announced | no |
| HEVC | Main | 8 | 8192×8192 | **yes**, bit-exact | 8192×8192 | **yes**, 40.5 dB |
| HEVC | Main 10 | 10 | 8192×8192 | **yes**, bit-exact | 8192×8192 | **yes**, 40.6 dB |
| VP8 | 0 | 8 | 4096×4096 | **yes**, bit-exact | — | — |
| VP9 | 0 | 8 | 8192×8192 | **yes**, bit-exact | — | — |
| VP9 | 2 | 10 | 8192×8192 | **yes**, bit-exact | — | — |
| AV1 | Main | 8 | 8192×8192 | **yes**, bit-exact | not announced | no |
| AV1 | Main 10 | 10 | 8192×8192 | **yes**, bit-exact | not announced | no |
| JPEG | Baseline | 8 | 32768×16384 | **yes**, 66.0 dB | — | — |

### Vulkan Video and the value of a repeated test

The Vulkan rows of the NVIDIA GPU need a separate table. The driver is the same in both columns. Only FFmpeg changes.

| Codec | Direction | FFmpeg 7.1.6 | FFmpeg 9.1 |
|---|---|---|---|
| H.264 8 bits | Decode | **Unstable: wrong pictures in some runs** | Bit-exact |
| HEVC 8 bits | Decode | **Unstable: wrong pictures in some runs** | Bit-exact |
| AV1 8 and 10 bits | Decode | Bit-exact in two runs | Bit-exact |
| H.264 | Encode | `Invalid argument` | 39.4 dB |
| HEVC 8, 10 bits | Encode | `Invalid argument` | 40.2 dB, 40.3 dB |

The first run of the detector said "H.264 good, HEVC wrong". The second said the opposite. A loop gave the explanation:

| Stream | FFmpeg 7.1, Vulkan | FFmpeg 7.1, NVDEC | FFmpeg 9.1, Vulkan | FFmpeg 9.1, NVDEC |
|---|---|---|---|---|
| H.264, 15 runs, first series | 9 wrong | 0 | 0 | 0 |
| H.264, 15 runs, second series | 10 wrong | 0 | 0 | 0 |
| HEVC, 8 runs | 1 wrong | 0 | 0 | 0 |

In addition, one HEVC run with FFmpeg 7.1 and Vulkan blocked and had to be stopped. The script is `tests/accel-vulkan-repeat.gpu.sh`.

The error is intermittent, which suggests a missing synchronization; the cause was not investigated further. Three lessons: exit status 0 does not mean correct pictures, one good run does not mean stable, and a compatibility table must name the version of the application.

### Virtual machine: V4L2 M2M

| Device | API | Codec | Profile | Decode | Encode | Resolution | Status |
|---|---|---|---|---|---|---|---|
| `vicodec` (kernel 6.12) | V4L2 stateful | FWHT | — | Yes | Yes | 640×480, 1280×720 | Tested with `v4l2-ctl` and `m2m_encode` |
| `vicodec` | FFmpeg `h264_v4l2m2m` | H.264 | — | No | No | — | Not available: this virtual codec has only FWHT |
| `vivid` → `vicodec` | DMA-BUF | FWHT | — | — | Yes | 1280×720 | Tested; identical to the version with a copy |

### Other capabilities

| Capability | Intel Iris Xe | NVIDIA RTX A500 |
|---|---|---|
| Scaling on the GPU | Tested (`va_scale`, `scale_vaapi`) | Tested (`scale_cuda`) |
| DMA-BUF export, import | Tested (`va_dmabuf`) | Not tested |
| OpenGL, EGL | Tested, surfaceless | Announced |
| Vulkan compute | Announced (Mesa ANV) | Announced |
| OpenCL | No runtime in the image | No runtime in the image |
| Encoding sessions | 8 at the same time tested | 8 at the same time tested |

## Devices that were not tested

No AMD GPU, Intel Arc, ARM board, or Jetson was available. The table gives the theory and the place where the driver announces it. Fill it with your own runs.

| Device | API | Codec, from the documentation | Kernel driver | Status |
|---|---|---|---|---|
| AMD VCN 3 (RX 6000) | VA-API | H.264, HEVC 10 bits; AV1 decode | `amdgpu` | Not tested |
| AMD VCN 4 (RX 7000) | VA-API, Vulkan | The same, with AV1 encode | `amdgpu` | Not tested |
| Intel Arc, Meteor Lake | VA-API, VPL | The same as Raptor Lake, with AV1 encode | `i915`, `xe` | Not tested |
| NVIDIA Ada (RTX 4000) | NVENC | The same as above, with AV1 encode | `nvidia` | Not tested |
| Raspberry Pi 4 | V4L2 stateful | H.264 1080p; HEVC decode by another driver | `bcm2835-codec` | Not tested |
| Raspberry Pi 5 | V4L2 stateless | HEVC decode only | `rpi-hevc-dec` | Not tested |
| Rockchip RK3588 | V4L2 stateless, MPP | H.264, HEVC, VP9, AV1 decode | `hantro`, `rkvdec` | Not tested |
| NVIDIA Jetson Orin | `nvv4l2` | H.264, HEVC, AV1 | Tegra | Not tested |

## Cameras and capture devices

The same discipline applies to a camera. The laboratory enumerated the devices of the host without opening a stream.

| Field | Example of a USB camera |
|---|---|
| Identity | 046d:082d, HD Pro Webcam C920 |
| Kernel driver | `uvcvideo`, USB at 480 Mbit/s |
| Nodes | Two: images and metadata |
| Formats | YUYV, MJPEG; H.264 on some revisions (documentation) |
| Real limit | YUYV 1080p at 5 frames per second: the bus, not the sensor |
| Memory | MMAP; DMA-BUF export from `vmalloc` memory, rarely usable by a GPU |
| Status | Enumerated, capture not tested |

Two cameras with the same product number can have different firmware and formats. Read them with `v4l2-ctl --list-formats-ext` on each unit. [Chapter 23](../23-video-device-enumeration/README.md) describes the enumeration.

## Using the matrix in a product

```mermaid
---
title: Selection of a codec path at run time
---
stateDiagram-v2
  [*] --> Announced: query the driver
  Announced --> Probe: profile, depth, size are listed
  Announced --> Software: not listed
  Probe --> Hardware: 10 frames decoded, pictures right
  Probe --> Software: error or time-out
  Hardware --> Software: error during the stream
  Software --> [*]
  Hardware --> [*]
```

1. **Query, then probe.** Encode or decode a few frames at the start of the application, with a time limit.
2. **Cache the answer** with a key that contains the GPU, the driver version, and your version. An update invalidates it.
3. **Fall back during the stream.** A stream can change its profile or its size in the middle. FFmpeg: return a software format from `get_format`. GStreamer: `decodebin3` selects by rank.
4. **Log the active path.** "Decoder: h264, VA-API, iHD 25.2.3" in the log saves hours.
5. **Keep a list of exclusions** for combinations that are known to be wrong, with the version that corrects them.
6. **Limit the software fallback.** Four 4K streams by software can stop a laptop: reduce the resolution or refuse the stream.

| Matrix cell | Decision of the program |
|---|---|
| Tested yes | Use the hardware |
| Driver yes, not tested | Probe, then decide |
| Driver no | Software, without a message for the user |
| Tested no, driver yes | Software, and a line in the log |
| Unknown | Software |

## Summary

- Compatibility is a property of a combination, never of a GPU alone.
- Separate five levels: theory, driver, library, application, tested.
- A test must compare the pictures, and repeat.
- On the Intel GPU, everything that the driver announced worked. On the NVIDIA GPU, the native API worked, and Vulkan decoding depended on the version of FFmpeg.
- Record versions and messages with each result, and keep the software path.
