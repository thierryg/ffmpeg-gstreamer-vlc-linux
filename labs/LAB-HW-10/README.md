# LAB-HW-10: Detect Intel Quick Sync Capabilities

## Objective

Find the Intel VPL runtime, list its codecs, and prove with an encode and a decode that it works.

## Prerequisites

- An Intel GPU of the 11th generation or later with `libmfx-gen1.2`, or an older one with `libmfx1`.
- `libvpl-dev`, `intel-media-va-driver`.

## Source code

- `examples/gpu-detection/vpl_caps.c`: `MFXLoad`, `MFXEnumImplementations`.
- `run.gpu.sh`.

## Procedure

1. Run:

```bash
tests/run.sh labs/LAB-HW-10/run.gpu.sh
```

2. Find a codec with `0 profile(s)`. The runtime knows its name, the hardware does not have it.
3. Remove the runtime path with `ONEVPL_SEARCH_PATH=/nowhere` and read the new message.
4. Compare the list with LAB-HW-08. The two APIs use the same engine.

## Expected results

```text
mfx-gen: API 2.14, hardware, vendor 0x8086, device a7a0/0
  decode VC1 : 3 profile(s)
  decode AV1 : 3 profile(s)
  decode VP8 : 4 profile(s)
  decode VP9 : 4 profile(s)
  decode AVC : 4 profile(s)
  decode VVC : 0 profile(s)
  decode MPG2: 3 profile(s)
  decode HEVC: 5 profile(s)
  decode JPEG: 1 profile(s)
  encode VP9 : 4 profile(s), bidirectional prediction no
  encode AVC : 6 profile(s), bidirectional prediction yes
  encode MPG2: 3 profile(s), bidirectional prediction yes
  encode HEVC: 5 profile(s), bidirectional prediction yes
  encode JPEG: 1 profile(s), bidirectional prediction no
hevc,Main,1280,50
PASS
```

## Validation

`ffprobe` shows a HEVC stream of 1280 pixels, and the script prints `PASS`.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| `Error creating a MFX session: -9` | No runtime for this GPU | Install `libmfx-gen1.2` or `libmfx1` |
| Works with VA-API, not with QSV | Runtime of the wrong generation | See the table of chapter 24 |
| Uses the wrong GPU | Several render nodes | `-init_hw_device qsv=q,child_device=/dev/dri/renderD128` |
