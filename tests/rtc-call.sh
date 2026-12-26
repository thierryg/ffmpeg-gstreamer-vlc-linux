#!/bin/bash
# WebRTC call with aiortc, and forwarding by a Pion SFU. Installs python3-aiortc without root.
set -eu
export HOME=/tmp/h; mkdir -p $HOME
python3 -c 'import aiortc' 2>/dev/null || {
    python3 -m venv --system-site-packages $HOME/v && $HOME/v/bin/pip -q install aiortc; }
PY=$HOME/v/bin/python; [ -x $PY ] || PY=python3
$PY -c 'import aiortc, av; print("aiortc", aiortc.__version__, "PyAV", av.__version__)'
$PY examples/rtc/loopback_call.py --sdp --seconds 6
cd examples/rtc/sfu
go vet .; go run . -subscribers 3
