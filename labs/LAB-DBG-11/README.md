# LAB-DBG-11: Correlate multimedia logs

## Objective

Remove a USB sound card during playback, and show in two logs that it is one event. Time: 30 minutes.

## Prerequisites

- The laboratory image and KVM; the script runs as root inside the virtual machine only.
- QEMU options for a USB sound card, given below.
- [Chapter 36](../../docs/36-log-analysis/README.md), section "Correlation".

## Source code

[`run.vm.sh`](run.vm.sh) uses [`make-kernel-failures.sh`](../../examples/logging/make-kernel-failures.sh) and [`mmlog.py`](../../tools/log-analyzer/mmlog.py).

## Procedure

1. Run the command:

   ```bash
   VM_QEMU="-device qemu-xhci -audiodev none,id=a -device usb-audio,audiodev=a" \
       tests/run.sh labs/LAB-DBG-11/run.vm.sh
   ```

2. In part 1, the times are relative: `+3.711`. The kernel log cannot be compared.
3. In part 2, the start time places both logs on one axis.
4. Read the relation, and open the two lines that it names.
5. Reduce the window to 0.01 second with `-w`: does the relation remain?

## Expected results

```text
  10:49:40.992  warning  alsa     disconnection  x1  The device has been disconnected.
  10:49:41.049  error    alsa     disconnection  x1  alsa-pause: pcm pause error: No such device
Problems
  disconnection  x22  the device left the bus: cable, power, hub, or driver removal
Possible relations (close in time, not proven)
  disconnection  disconnection  0.462 s  one event seen by two layers  usb-unplug.log:9, kernel.log:53
```

The delay was 0.1 to 0.5 s in our runs. GStreamer seems to be first, because the computed start is a little too early. The order of two close lines from different clocks proves nothing.

## Validation

- The report contains the relation, with a delay below 2 seconds.
- You name another experiment that would confirm the cause.

## Troubleshooting

| Symptom | Action |
|---|---|
| No USB card | The variable `VM_QEMU` is missing |
| The relation is absent | Wrong start time, or window too small |
| The script ends with a timeout | The host is loaded: increase `LAB_TIMEOUT` |
