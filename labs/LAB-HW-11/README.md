# LAB-HW-11: Hardware-accelerated FFmpeg pipeline

## Objective

Transcode a video completely on the GPU and prove it with ten checks. Time: 30 minutes.

## Prerequisites

- An Intel or NVIDIA GPU, and FFmpeg with `vaapi` or `cuda`. AMD GPUs with Mesa should work with the VA-API part after a change of the vendor test; this was not tested.
- [Chapter 25](../../docs/25-ffmpeg-hardware-acceleration/README.md).

## Source code

[`run.gpu.sh`](run.gpu.sh) contains the checks. The same chain in C is `examples/hardware-acceleration/ffmpeg-vaapi-transcode.c`.

## Procedure

1. Run the checks: `tests/run.sh labs/LAB-HW-11/run.gpu.sh`.
2. Read the function `one()`: find which log line proves each point.
3. Replace `scale_vaapi=1280:720:format=nv12` with `hwdownload,format=nv12,scale=1280:720,hwupload`. Run again.
4. Remove `-hwaccel_output_format vaapi` and restore the first filter. Run again.

## Expected results

```text
== Intel VA-API
  OK   1. device selected:   Intel iHD driver
  OK   3. hardware format:   pix_fmt: vaapi
  OK   4. memory domain:     no hwdownload, no hwupload
  OK   8. CPU:               62% of one core, 363 frames/s
  OK   10. output:           1200 frames, 0 decoding errors
== NVIDIA
  OK   9. GPU engines:       encoder 85%, decoder 100%
```

In step 3, point 4 fails and the CPU use increases. In step 4, FFmpeg stops, because `scale_vaapi` does not accept frames of the CPU.

## Validation

- All points are `OK` for at least one GPU. Point 9 on Intel needs `sudo intel_gpu_top` on the host.
- You can explain why point 1 alone proves nothing.

## Troubleshooting

| Symptom | Action |
|---|---|
| No section is displayed | No GPU is visible: `ls -l /dev/dri`, `nvidia-smi` |
| `No VA display found` | Install `intel-media-va-driver` (or `mesa-va-drivers`), check the group `render` |
| Point 9 shows 0% | The clip is too short for one sample per second: increase its duration |
