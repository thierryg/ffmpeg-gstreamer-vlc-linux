# LAB-DBG-05: Trace V4L2 ioctls with strace

## Objective

Read the dialogue between a program and a camera driver, and recognize three failures by their error code. Time: 30 minutes.

## Prerequisites

- The laboratory image and KVM; the script runs as root inside the virtual machine only.
- [Chapter 30](../../docs/30-logging-and-tracing/README.md), section "strace".

## Source code

[`run.vm.sh`](run.vm.sh) uses the virtual camera `vivid`. The filter is in [`v4l2-strace.sh`](../../examples/tracing/v4l2-strace.sh).

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-05/run.vm.sh`.
2. In part 1, put the calls in order: open, capabilities, format, buffers, mapping, start, pictures.
3. Compare the number of buffers requested and obtained.
4. In parts 2 and 3, find the failing call and its `errno`.
5. In part 4, compare the size before and after `=>`.

## Expected results

```text
ioctl(4, VIDIOC_REQBUFS, {..., memory=V4L2_MEMORY_MMAP, count=256 => 64}) = 0
ioctl(4, VIDIOC_DQBUF, {type=V4L2_BUF_TYPE_VIDEO_CAPTURE}) = -1 EAGAIN
== 2. not a capture device (ENOTTY)
ioctl(3, VIDIOC_QUERYCAP, ...) = -1 ENOTTY (Inappropriate ioctl for device)
== 3. two programs (EBUSY)
Error opening input files: Device or resource busy
== 4. an unsupported size: no error, S_FMT returns another size
width=1000 height=700 ... => width=1280 height=720 ... = 0
```

`EAGAIN` is not a failure: FFmpeg opened the node with `O_NONBLOCK` and asks again. Part 4 is the trap of V4L2: success, with other values.

## Validation

- You name the call that returns `EBUSY`: `VIDIOC_S_FMT`.
- You explain why a program must read the structure again after `S_FMT`.

## Troubleshooting

| Symptom | Action |
|---|---|
| No line from strace | `-f` is missing: the capture runs in a thread |
| The trace is very slow | Add `--seccomp-bpf` |
| Structures shown as `0x7ffc...` | strace is too old, or compiled without the V4L2 decoder |
