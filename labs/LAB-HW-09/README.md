# LAB-HW-09: Discover NVIDIA NVENC and NVDEC Capabilities

## Objective

Ask the NVIDIA driver what it decodes and encodes, then verify four of the answers with real encoders.

## Prerequisites

- An NVIDIA GPU with the vendor driver.
- In a container: `--gpus all` and `NVIDIA_DRIVER_CAPABILITIES` with `video`.
- `nv-codec-headers` (package `libffmpeg-nvenc-dev`). The Video Codec SDK is not needed.

## Source code

- `examples/gpu-detection/nvcaps.c`: `cuvidGetDecoderCaps`, `NvEncodeAPIGetMaxSupportedVersion`, `nvEncGetEncodeCaps`.
- `run.gpu.sh`.

## Procedure

1. Run:

```bash
tests/run.sh labs/LAB-HW-09/run.gpu.sh
```

2. Compare the API version of the driver with the version of the program.
3. Read the table: which codec is decoded but not encoded?
4. During an encode, run `nvidia-smi dmon -s u` on the host. The column `enc` moves, `sm` almost not.

## Expected results

```text
NVIDIA RTX A500 Laptop GPU, 580.196.07, 4096 MiB
GPU 0: NVIDIA RTX A500 Laptop GPU
  decode HEVC    8-bit 4:2:0  144x144 to 8192x8192, 1 engine(s)
  decode HEVC   10-bit 4:2:0  144x144 to 8192x8192, 1 engine(s)
  decode HEVC   12-bit 4:2:0  144x144 to 8192x8192, 1 engine(s)
  decode AV1     8-bit 4:2:0  128x128 to 8192x8192, 1 engine(s)
  decode AV1    10-bit 4:2:0  128x128 to 8192x8192, 1 engine(s)
NVENC: driver supports API 13.0, this program was built for 13.0
  encode H.264 max 4096x4096, B-frames 4, 10-bit 0, 4:4:4 1, lossless 1, look-ahead 1
  encode HEVC  max 8192x8192, B-frames 5, 10-bit 1, 4:4:4 1, lossless 1, look-ahead 1
h264_nvenc yuv420p: yes (announced: yes)
h264_nvenc p010le: no (announced: no)
hevc_nvenc p010le: yes (announced: yes)
av1_nvenc yuv420p: no (announced: no)
PASS
```

## Validation

For each of the four attempts, the result of the encoder is equal to the announced capability. The script prints `PASS`.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| `Cannot load libnvidia-encode.so.1` | Container without the capability `video` | `NVIDIA_DRIVER_CAPABILITIES=all` |
| `Required: 13.1 Found: 13.0` | Headers newer than the driver | Branch `sdk/13.0` of `nv-codec-headers` |
| `OpenEncodeSessionEx failed: out of memory` | Session limit or full video memory | `nvidia-smi`; close the other encoders |
