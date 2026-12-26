#!/bin/bash
# Read-only inventory. In a container, /sys shows the hardware of the host: nothing is opened.
set -u; mkdir -p results/hw; O=results/hw
python3 examples/hardware-discovery/sysfs_inventory.py --json > $O/inventory.json
python3 examples/hardware-discovery/sysfs_inventory.py | tee $O/inventory.txt
echo; echo "--- lspci: multimedia, display and USB controllers"
lspci -nnk | grep -A3 -E '\[(03|04|0c03)' | tee $O/lspci.txt
echo "--- lsusb -t"; lsusb -t 2>/dev/null | tee $O/lsusb.txt
echo "--- the two methods must agree"
a=$(lspci | wc -l); b=$(python3 -c "import json;print(len(json.load(open('$O/inventory.json'))['pci']))")
echo "lspci: $a, sysfs: $b"; [ "$a" = "$b" ] && [ "$b" -gt 0 ] && echo PASS || { echo FAIL; exit 1; }
