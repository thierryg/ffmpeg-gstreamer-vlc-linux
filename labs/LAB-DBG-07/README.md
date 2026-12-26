# LAB-DBG-07: Analyze kernel multimedia events with trace-cmd

## Objective

Follow each video buffer in the kernel, and compute where it spends its time. Time: 30 minutes.

## Prerequisites

- The laboratory image and KVM; the script runs as root inside the virtual machine only.
- [Chapter 30](../../docs/30-logging-and-tracing/README.md), section "ftrace and trace-cmd".

## Source code

[`run.vm.sh`](run.vm.sh) records the events `vb2` during a capture. [`buffers.py`](buffers.py) computes the durations from the text report.

## Procedure

1. Run `tests/run.sh labs/LAB-DBG-07/run.vm.sh`.
2. Follow the buffer 0: `vb2_qbuf`, `vb2_buf_queue`, `vb2_buf_done`, `vb2_dqbuf`.
3. Explain the 160 ms in the driver with the number of buffers and the rate.
4. Look at the time of the function `vivid_fillbuff`.
5. Change `--stream-count`, or add `--stream-mmap=8` for eight buffers, and predict the new value.

## Expected results

```text
frames 30
in the driver        min    0.01  median  159.87  max  162.06 ms
done, not yet read   min    0.02  median    0.06  max    0.32 ms
between two frames   min   37.34  median   39.99  max   42.68 ms
== 3. time in the driver function
 vivid-000-vid-c-407 ... ! 225.634 us |  vivid_fillbuff();
```

Four buffers at 25 fps: each one waits for its turn, 4 × 40 ms. The picture itself is recent. The driver works 0.23 ms per picture.

## Validation

- The median between two frames is 40 ms.
- Your prediction for eight buffers is about 320 ms.

## Troubleshooting

| Symptom | Action |
|---|---|
| No `vb2` event | The module `videobuf2` is not loaded: load the driver first |
| `tracefs` not mounted | `mount -t tracefs tracefs /sys/kernel/tracing` |
| Events lost | Increase the buffer: `trace-cmd record -b 8192` |
