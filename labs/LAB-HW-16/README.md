# LAB-HW-16: Build a Zero-Copy Camera-to-Encoder Pipeline

## Objective

Send the frames of a V4L2 camera to a V4L2 encoder without touching a pixel with the CPU, and compare with a version that copies.

## Prerequisites

- The laboratory with its virtual machine: the camera is `vivid`, the encoder is `vicodec`. No real camera is opened.
- [Chapter 28](../../docs/28-zero-copy-and-memory-management/README.md).

## Source code

- `examples/hardware-acceleration/zero-copy/cam2enc.c` and `v4l2.h`.
- `run.vm.sh`.

## Procedure

1. Run:

```bash
tests/run.sh labs/LAB-HW-16/run.vm.sh
```

2. Find in the source the line that gives the buffer back to the camera. What happens if it moves before the dequeue of the encoder?
3. Change the resolution to 1920×1080 and compare the time of the copies.
4. On a board with a real encoder, replace `V4L2_PIX_FMT_FWHT` by `V4L2_PIX_FMT_H264`.

## Expected results

```text
copy: 90 frames 1280x720, 717480 bytes encoded, CPU spent on copies: 0.225 ms per frame
zero-copy: 90 frames 1280x720, 717480 bytes encoded, CPU spent on copies: 0.000 ms per frame
PASS: both streams are identical
```

## Validation

The script prints `PASS: both streams are identical`: same pictures, same encoder, and no CPU copy in the second case.

## Troubleshooting

| Symptom | Cause | Action |
|---|---|---|
| `the layouts differ` | Different stride or height | Impose the format of the encoder on the camera |
| `VIDIOC_EXPBUF: ENOTTY` | The driver does not export | Import in the other direction: the encoder exports, the camera imports |
| `VIDIOC_QBUF: EINVAL` | The importer needs contiguous memory | Allocate with a CMA heap |
| Torn pictures | Buffer returned too early | Wait for the dequeue on the encoder |
