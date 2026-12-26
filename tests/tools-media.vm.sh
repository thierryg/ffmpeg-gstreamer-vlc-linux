#!/bin/bash
# Media Controller graph of the virtual camera vimc, raw input preserved, in SVG and PNG (virtual machine).
set -eu
modprobe vimc
M=$(for m in /dev/media*; do media-ctl -d $m -p 2>/dev/null | grep -q 'driver.*vimc' && echo $m; done | head -1)
media-ctl -d $M -p | head -40
python3 tools/pipeline-visualizer/mmviz.py media -o results/media $M
ls results/media
