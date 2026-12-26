#!/bin/bash
# Unit tests of the three tools, then the capability matrix with the real engines.
set -e
python3 -m pytest -q -p no:cacheprovider tools/capability-detector/tests tools/hardware-inventory/tests tools/benchmark-suite/tests
python3 tools/hardware-inventory/hwinventory.py --only cpu,gpu
python3 tools/capability-detector/capdetect.py -o results/capability-7.1
python3 tools/capability-detector/capdetect.py --ffmpeg ffmpeg9 --api nvidia vulkan -o results/capability-9.1
