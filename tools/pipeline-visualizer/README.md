# mmviz: multimedia graphs

Draws GStreamer, FFmpeg, PipeWire, Media Controller, hardware, and network graphs as SVG and PNG, and keeps the raw input. Needs Python 3.9 or later and Graphviz. Described in [chapter 31](../../docs/31-pipeline-visualization/README.md).

```bash
python3 mmviz.py gst -o out --launch "videotestsrc num-buffers=5 ! x264enc ! fakesink"
python3 mmviz.py ffmpeg -o out graph.json           # ffmpeg -print_graphs_file graph.json -print_graphs_format json
python3 mmviz.py pipewire -o out                    # pw-dump of the current session
python3 mmviz.py diff -o out before.json after.json
python3 mmviz.py media -o out /dev/media0
python3 mmviz.py hardware -o out
```

`--engine` selects `dot`, `neato`, `fdp`, `sfdp`, `circo`, or `twopi`. A graph of PipeWire contains the names of applications and devices: read it before you publish it.

Tests: `python3 -m pytest tests`; `tests/tools-viz.sh` and `tests/tools-media.vm.sh` at the root of the repository.
