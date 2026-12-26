# LAB-HW-08: Enumerate VA-API Profiles and Entry Points

## Objective

Query a VA-API driver from C, read the limits of each profile, and compare the result with `vainfo`.

## Prerequisites

- The laboratory image, or a PC with `ffmpeg`, `libva-dev`, `vainfo`, `pkg-config`, `gcc`.
- Read and write access to the render node (group `render`). No root.

## Source code

- `examples/gpu-detection/va_enum.c`: `vaInitialize`, `vaQueryConfigProfiles`, `vaQueryConfigEntrypoints`, `vaGetConfigAttributes`, `vaQuerySurfaceAttributes`.
- `run.gpu.sh`.

## Procedure

1. Run:

```bash
tests/run.sh labs/LAB-HW-08/run.gpu.sh
```

2. Find the largest H.264 picture that the GPU decodes, then the largest that it encodes.
3. List the codecs that have `VLD` but no `EncSlice`.
4. Add `-f` to `va_enum` to print the surface formats. Which one is used for 10 bits?
5. Exercise: change the program so that it prints only the entry points of a profile given as an argument.

## Expected results

```text
/dev/dri/renderD128: VA-API 1.22, Intel iHD driver for Intel(R) Gen Graphics - 25.2.3 ()
...
H264High
  VLD         max 8192x8192 420 422 RGB32
  EncSlice    max 4096x4096 420 | rate control: CQP CBR VBR ICQ QVBR AVBR VCM | refs L0=8 L1=2
  FEI         max 4096x4096 420 | rate control: CQP | refs L0=8 L1=2
...
VP8Version0_3
  VLD         max 4096x4096 420 422 RGB32
AV1Profile0
  VLD         max 16384x16384 420 420/10
decoding profiles: vainfo 27, va_enum 27
PASS
```

## Validation

The number of profiles with `VLD` is the same in both programs, and the script prints `PASS`.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| `vaInitialize failed` | Driver absent, or wrong GPU | `LIBVA_DRIVER_NAME`, other render node |
| No H.264 in the list | Distribution without patented codecs | Install the complete driver package |
| Empty rate control | Decoding entry point | Normal: only encoders have it |
