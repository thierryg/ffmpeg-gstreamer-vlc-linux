# mmlog: multimedia log analyzer

Normalizes, classifies, and correlates the logs of the kernel, journald, ALSA, PipeWire, V4L2 tools, GStreamer, FFmpeg, VLC, and applications. Python 3.9 or later, no dependency. Described in [chapter 36](../../docs/36-log-analysis/README.md).

```bash
python3 mmlog.py samples/ffmpeg.log
python3 mmlog.py samples/kernel.log samples/usb-unplug.log@$(cat samples/usb-unplug.start)
python3 mmlog.py -s warning -f packet-loss -o md samples/rtp-loss.log
python3 mmlog.py -f list
```

`filters.json` contains the 16 filters: `match` (regular expression), `unless` (exceptions), `hint` (hypothesis), `next` (commands). The result is evidence and hypotheses, never a proven cause.

| Sample | Origin |
|---|---|
| `ffmpeg.log`, `gstreamer.log`, `vlc.log`, `rtp-loss.log` | `examples/logging/make-failures.sh`, in the container |
| `kernel.log`, `devices.log`, `usb-unplug.log` | `examples/logging/make-kernel-failures.sh`, in the virtual machine |

Tests: `python3 -m pytest tests`, and `tests/tools-logs.sh` at the root of the repository, which creates new failures.
