#!/bin/bash
# Needs an emulated USB sound card: VM_QEMU="-device qemu-xhci -audiodev none,id=a -device usb-audio,audiodev=a"
# A USB sound card is removed during playback. Kernel log and GStreamer log on one time axis.
set -eu
R=results/LAB-DBG-11; mkdir -p $R
bash examples/logging/make-kernel-failures.sh $R > /dev/null 2>&1
A="python3 tools/log-analyzer/mmlog.py"
echo "== 1. without a common time axis"; $A -f disconnection --limit 3 $R/usb-unplug.log | cut -c1-150
echo "== 2. with the start time"
$A -f disconnection --limit 12 $R/kernel.log $R/usb-unplug.log@"$(cat $R/usb-unplug.start)" | tee $R/report.txt | cut -c1-170
$A -o json $R/kernel.log $R/usb-unplug.log@"$(cat $R/usb-unplug.start)" > $R/report.json
jq -e '[.correlations[] | select(.earlier == "disconnection" and .seconds < 2)] | length > 0' $R/report.json
